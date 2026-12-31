// Muse S3 binding for the S31 Squeezelite core. Licensed under GPL-3.0-or-later.
#include "esp_pthread.h"
#include "esp_attr.h"
#include <string.h>
#include "esp_mac.h"
#include "esp_wifi.h"
#include "esp_timer.h"
#include "esp_freertos_hooks.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdatomic.h>
#include "muse_lms.h"
#include "gain_guard.h"
#include "lms_budget.h"
#include "mixer.h"
#include "squeezelite.h"

extern struct outputstate output;
extern struct buffer *outputbuf;
extern bool user_rates;
mutex_type slimp_mutex = PTHREAD_MUTEX_INITIALIZER;
u8_t custom_player_id = 101;
bool (*slimp_handler)(u8_t *, int);
void (*slimp_loop)(void);
void (*server_notify)(in_addr_t, u16_t, u16_t);

static atomic_uint lease, underruns, elapsed_ms, format_id;
static atomic_uint clip_count, limited_count, replay_gain, channel_mode;
static muse_lms_guard_t gain_guard;
static atomic_uint lms_ip, lms_port;
static char player_id[18];
static atomic_bool connected, paused, cancelled;
// Cache only commands received *between* sessions. Playback gains can be
// temporary (in particular the last step of a server-side pause/stop fade).
static int pending_mixer = -1;
static atomic_bool variable_mixer;
bool muse_lms_variable_volume(void) { return variable_mixer; }
_Static_assert(BYTES_PER_FRAME == 8, "Muse LMS expects Q31 stereo");
// Software staging only. The I2S driver owns its separate internal DMA buffers.
static EXT_RAM_BSS_ATTR ISAMPLE_T block[256 * 2];
static unsigned pending;
static char player_name[64] = "Muse Radio";
static char server[64];

void em_logprint(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
}
uint32_t _gettime_ms_(void) { return (uint32_t)(esp_timer_get_time() / 1000); }
int pthread_create_name(pthread_t *thread, pthread_attr_t *attr,
                        void *(*run)(void *), void *arg, char *name) {
    esp_pthread_cfg_t cfg = esp_pthread_get_default_config();
    cfg.thread_name = name;
    cfg.stack_alloc_caps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    // Priming the 896 KiB output ring can keep decode runnable for a
    // second. Leave core 0 available for 10 ms mic frames and local wake.
    // Keep playback and SlimProto mobile. Optional artwork can wait.
    if (!strcmp(name, "decode")) cfg.pin_to_core = 1;
    cfg.prio = 4;
    // Socket bursts fill a separate 384 KiB ring. They can yield to wake
    // (3) without lowering the priority of PCM output or the protocol.
    if (!strcmp(name, "stream")) cfg.prio = 2;
    if (!strcmp(name, "lms-art")) cfg.prio = 1;
    if (esp_pthread_set_cfg(&cfg) != ESP_OK) return ENOMEM;
    return pthread_create(thread, attr, run, arg);
}
static bool launch(char *name, void *(*run)(void *), size_t bytes) {
    pthread_t thread;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, bytes);
    int rc = pthread_create_name(&thread, &attr, run, NULL, name);
    pthread_attr_destroy(&attr);
    if (!rc) pthread_detach(thread);
    else printf("LMS task %s failed: %d\n", name, rc);
    return !rc;
}
void embedded_exit(int code) {
    printf("LMS task stopped (%d)\n", code);
    muse_lms_connection(false);
    pthread_exit(NULL);
}

void deregister_external(void) {}
void decode_restore(int external) { (void)external; }
void powering(bool on) { (void)on; } // Power commands only affect the virtual player.
uint32_t halSTORAGE_RebootCounterUpdate(int32_t value) { (void)value; return 0; }
u16_t get_RSSI(void) {
    wifi_ap_record_t ap;
    return esp_wifi_sta_get_ap_info(&ap) == ESP_OK ? (u16_t)ap.rssi : 0xffff;
}
u16_t get_plugged(void) { return 0; }
u16_t get_battery(void) { return 0; }
void set_name(char *name) { if (name) strlcpy(player_name, name, sizeof player_name); }

bool muse_lms_connected(void) { return connected; }
bool muse_lms_paused(void) { return paused; }
uint32_t muse_lms_underruns(void) { return underruns; }
uint32_t muse_lms_clips(void) { return atomic_load_explicit(&clip_count, memory_order_relaxed); }
uint32_t muse_lms_limited(void) { return atomic_load_explicit(&limited_count, memory_order_relaxed); }
uint32_t muse_lms_replay_gain(void) { return atomic_load_explicit(&replay_gain, memory_order_relaxed); }
uint8_t muse_lms_channels(void) { return atomic_load_explicit(&channel_mode, memory_order_relaxed); }
uint32_t muse_lms_elapsed(void) { return elapsed_ms; }
void muse_lms_starvation(void) { ++underruns; }
const char *muse_lms_codec(void) {
    switch (atomic_load(&format_id)) {
        case 'f': return "FLAC";
        case 'p': return "PCM";
        case 'm': return "MP3";
        case 'a': return "AAC";
        case 'l': return "ALAC";
        case 'o': return "Vorbis";
        case 'u': return "Opus";
        default: return "LMS";
    }
}
void muse_lms_cancel(void) {
    cancelled = true;
    if (connected) wake_controller();
}
bool muse_lms_revoked(void) {
    uint32_t token = lease;
    return cancelled || (token && !muse_lms_owns(token));
}
static void release_session(void) {
    paused = false;
    uint32_t token = atomic_exchange(&lease, 0);
    if (token) muse_lms_release(token);
}
void muse_lms_connection(bool active) {
    connected = active;
    if (active) {
        cancelled = false;
        // New server, no volume information yet. Unity PCM is not volume 100.
        set_volume(FIXED_ONE, FIXED_ONE);
    }
    else release_session();
}
bool muse_lms_command(char cmd, bool indefinite, char format) {
    if (cmd == 'q') {
        release_session();
        return true;
    }
    if (muse_lms_revoked()) return false;
    if (cmd == 's') {
        // Acquire on explicit PLAY only. Do not steal the DAC on HELO, volume,
        // heartbeat or packets belonging to a preempted session.
        if (!lease) {
            uint32_t id = muse_lms_acquire(44100);
            if (!id) { cancelled = true; return false; }
            elapsed_ms = 0;
            if (pending_mixer >= 0) muse_lms_volume(id, pending_mixer);
            pending_mixer = -1;
            lease = id;
        }
        format_id = format;
    }
    if (cmd == 'p' && indefinite) {
        paused = true;
        if (lease) muse_lms_flush(lease);
    }
    if (cmd == 'u') paused = false;
    return true;
}

bool test_open(const char *device, unsigned rates[], bool userdef) {
    (void)device; (void)userdef;
    rates[0] = 96000; rates[1] = 88200; rates[2] = 48000; rates[3] = 44100; rates[4] = 0;
    return true;
}
void set_volume(unsigned left, unsigned right) {
    // Initialization and LMS fixed output. Leave the local codec alone.
    variable_mixer = false;
    pending_mixer = -1;
    mutex_lock(outputbuf->mutex);
    output.gainL = left;
    output.gainR = right;
    mutex_unlock(outputbuf->mutex);
}
void muse_lms_set_mixer(uint32_t left, uint32_t right, uint32_t old_left, uint32_t old_right) {
    const muse_mixer_t mixer = muse_mixer_split(left, right, old_left > old_right ? old_left : old_right);
    const uint32_t token = lease;
    variable_mixer = true;
    if (!token) pending_mixer = mixer.level;
    // A repeated gain can be a real slider command after a local change.
    if (token && mixer.level) muse_lms_volume(token, mixer.level);
    mutex_lock(outputbuf->mutex);
    output.gainL = mixer.left;
    output.gainR = mixer.right;
    mutex_unlock(outputbuf->mutex);
    if (token && !mixer.level) muse_lms_volume(token, 0);
}

// Called under the Squeezelite output mutex. Never block on the DAC here.
static int stage(frames_t frames, bool silence, s32_t gainL, s32_t gainR, u8_t flags,
                 s32_t cross_in, s32_t cross_out, ISAMPLE_T **cross) {
    if (frames > 256 - pending) return 0;
    ISAMPLE_T *dst = block + 2 * pending;
    if (silence) memset(dst, 0, frames * BYTES_PER_FRAME);
    else {
        atomic_store_explicit(&replay_gain, output.current_replay_gain, memory_order_relaxed);
        atomic_store_explicit(&channel_mode, flags, memory_order_relaxed);
        unsigned clips = 0;
        if (output.fade == FADE_ACTIVE && output.fade_dir == FADE_CROSS && *cross)
            clips = _apply_cross(outputbuf, frames, cross_in, cross_out, cross);
        const muse_lms_counts_t counts = muse_lms_guard(&gain_guard, output.track_start_time,
                (const int32_t *)(const void *)outputbuf->readp, frames, flags, &gainL, &gainR);
        if (clips + counts.clips) atomic_fetch_add_explicit(&clip_count, clips + counts.clips, memory_order_relaxed);
        if (counts.limited) atomic_fetch_add_explicit(&limited_count, counts.limited, memory_order_relaxed);
        _apply_gain(outputbuf, frames, gainL, gainR, flags);
        memcpy(dst, outputbuf->readp, frames * BYTES_PER_FRAME);
    }
    pending += frames;
    return frames;
}

static void *play(void *unused) {
    for (;;) {
        uint32_t token = lease;
        if (!token || paused || !muse_lms_owns(token)) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        uint32_t delay = muse_lms_delay(token);
        pending = 0;
        mutex_lock(outputbuf->mutex);
        output.updated = gettime_ms();
        output.frames_played_dmp = output.frames_played;
        output.device_frames = (uint64_t)delay * output.current_sample_rate / 1000000;
        if (output.state > OUTPUT_STOPPED) _output_frames(256);
        unsigned rate = output.current_sample_rate;
        if (rate) elapsed_ms = (uint64_t)output.frames_played * 1000 / rate;
        mutex_unlock(outputbuf->mutex);
        if (!pending) { vTaskDelay(pdMS_TO_TICKS(4)); continue; }
        size_t pos = 0;
        while (pos < pending * BYTES_PER_FRAME && token == lease && !paused && muse_lms_owns(token)) {
            size_t n = muse_lms_write(token, (uint8_t*)block + pos, pending * BYTES_PER_FRAME - pos, rate);
            if (!n) vTaskDelay(1);
            pos += n;
        }
    }
    return NULL;
}
uint32_t muse_lms_host(void) { return connected ? lms_ip : 0; }
uint16_t muse_lms_http(void) { return connected ? lms_port : 0; }
void muse_lms_notify_stop(void) {
    if (connected && lms_ip && lms_port)
        muse_lms_stop_request(lms_ip, lms_port, player_id);
}
static void remember_server(in_addr_t ip, u16_t http, u16_t cli) {
    (void)cli;
    lms_ip = ip;
    lms_port = http;
}
static _Atomic uint32_t status_deferrals, art_deferrals;
bool muse_lms_memory_ready(bool artwork) {
    const unsigned caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    return muse_lms_budget(artwork, heap_caps_get_free_size(caps),
        heap_caps_get_largest_free_block(caps), heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
        heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
}
void muse_lms_defer_art(void) { ++art_deferrals; }
uint32_t muse_lms_deferred(bool artwork) {
    return artwork ? atomic_load(&art_deferrals) : atomic_load(&status_deferrals);
}
// Optional metadata must never delay SlimProto, the decoder or I2S.
static void *refresh(void *unused) {
    for (;;) {
        uint32_t token = lease;
        if (token && connected && lms_ip && lms_port && muse_lms_owns(token)) {
            if (muse_lms_memory_ready(false)) {
                muse_lms_refresh(token, lms_ip, lms_port, player_id);
            } else {
                ++status_deferrals;
            }
            vTaskDelay(pdMS_TO_TICKS(2500));
        } else vTaskDelay(pdMS_TO_TICKS(300));
    }
    return NULL;
}
static void *run(void *unused) {
    uint8_t mac[6];
    if (esp_read_mac(mac, ESP_MAC_WIFI_STA) != ESP_OK) return NULL;
    unsigned rates[MAX_SUPPORTED_SAMPLERATES] = {96000, 88200, 48000, 44100};
    // Lyrion can request the full uint8_t input threshold (255 KiB).
    stream_init(lWARN, 384 * 1024);
    output_init_common(lWARN, "muse", 896 * 1024, rates, 0);
    output.write_cb = stage;
    output.start_frames = 512;
    set_volume(FIXED_ONE, FIXED_ONE);
    extern bool pcm_check_header;
    pcm_check_header = true;
    decode_init(lWARN, "flac,pcm", "");
    if (!launch("lms-output", play, 6144)) return NULL;
    snprintf(player_id, sizeof player_id, MACSTR, MAC2STR(mac));
    server_notify = remember_server;
    launch("lms-art", refresh, 10240);
    slimproto(lWARN, server[0] ? server : NULL, mac, player_name, NULL, "Muse Radio S3", 96000);
    muse_lms_connection(false);
    return NULL;
}
// One sample per scheduler tick, not an exact run-time accounting trace.
// Counters have one writer per core. Publish once per second.
static TaskHandle_t idle_task[portNUM_PROCESSORS];
static atomic_int load_percent[portNUM_PROCESSORS];
static void IRAM_ATTR sample_cpu(void) {
    static uint32_t samples[portNUM_PROCESSORS], busy[portNUM_PROCESSORS];
    unsigned cpu = xPortGetCoreID();
    if (xTaskGetCurrentTaskHandle() != idle_task[cpu]) ++busy[cpu];
    if (++samples[cpu] >= configTICK_RATE_HZ) {
        atomic_store_explicit(&load_percent[cpu], (100 * busy[cpu] + samples[cpu]/2) / samples[cpu], memory_order_relaxed);
        samples[cpu] = busy[cpu] = 0;
    }
}
int muse_cpu_percent(unsigned core) {
    return core < portNUM_PROCESSORS ? atomic_load(&load_percent[core]) : -1;
}
void muse_lms_start(void) {
    for (unsigned i=0; i<portNUM_PROCESSORS; ++i) {
        load_percent[i] = -1;
        idle_task[i] = xTaskGetIdleTaskHandleForCore(i);
        if (idle_task[i]) esp_register_freertos_tick_hook_for_cpu(sample_cpu, i);
    }
    muse_lms_config_t cfg;
    muse_lms_config(&cfg);
    if (!cfg.enabled) return;
    strlcpy(player_name, cfg.name, sizeof player_name);
    strlcpy(server, cfg.server, sizeof server);
    if (heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) < 896 * 1024 ||
        heap_caps_get_free_size(MALLOC_CAP_SPIRAM) < 1792 * 1024) {
        printf("LMS disabled: insufficient PSRAM\n");
        return;
    }
    launch("slimproto", run, 12288);
}
