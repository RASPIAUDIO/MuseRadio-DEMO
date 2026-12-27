#if ENABLE_MUSE_NETWORK_AUDIO

#include "NetworkAudioService.h"
#ifdef MNCAST_BT
#include "MnBluetooth.h"
#endif
#if ENABLE_MUSE_LMS
#include "muse_lms.h"
#include "MuseHTTPClient.h"
#include <ArduinoJson.hpp>
#include "lwip/sockets.h"
#endif

#include <Audio.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include "airplay2_sink.h"
#include "sendspin_sink.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "mdns.h"
#include "nvs.h"

namespace {
constexpr size_t FRAME_BYTES = 2 * sizeof(int16_t);

Audio* audioOutput;
NetworkAudioHooks events;
std::atomic<bool> airPlay2Running{false};
// Both receivers use the same I2S output. A lease change must wait for an
// in-flight write or flush before the next receiver configures that output.
std::mutex networkOutputMutex;
std::atomic<unsigned> outputTransitions{0};
// Metadata and ownership checks must also run while the I2S writer waits for
// DMA. Take the output mutex first on operations that need both.
std::mutex networkSessionMutex;
std::mutex networkLinkMutex;
unsigned networkLinkUsers = 0;
wifi_ps_type_t savedPowerSave = WIFI_PS_NONE;

// Continuous PCM writes can reacquire an unlocked mutex before a control
// task runs. Announce a transition before waiting so writers yield to it.
class OutputTransition {
 public:
  OutputTransition() : lock(networkOutputMutex, std::defer_lock) {
    ++outputTransitions;
    lock.lock();
  }

  ~OutputTransition() {
    lock.unlock();
    --outputTransitions;
  }

 private:
  std::unique_lock<std::mutex> lock;
};

void networkLinkActive(AudioMode mode, bool active) {
  std::lock_guard<std::mutex> lock(networkLinkMutex);
  const unsigned bit = 1U << static_cast<unsigned>(mode);
  const unsigned users = active ? networkLinkUsers | bit : networkLinkUsers & ~bit;
  if (users == networkLinkUsers) return;
  const unsigned previous = networkLinkUsers;
  networkLinkUsers = users;
  if (!previous) {
    auto* sta = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    wifi_ps_type_t current;
    if (sta && esp_netif_get_default_netif() == sta &&
        esp_wifi_get_ps(&current) == ESP_OK && current != WIFI_PS_NONE &&
        esp_wifi_set_ps(WIFI_PS_NONE) == ESP_OK) {
      savedPowerSave = current;
      ESP_LOGI("network_audio", "Wi-Fi modem sleep suspended for %s", audioModeName(mode));
    }
  } else if (!users && savedPowerSave != WIFI_PS_NONE) {
    wifi_ps_type_t current;
    if (esp_wifi_get_ps(&current) == ESP_OK && current == WIFI_PS_NONE &&
        esp_wifi_set_ps(savedPowerSave) == ESP_OK) {
      ESP_LOGI("network_audio", "Wi-Fi modem sleep restored");
    }
    savedPowerSave = WIFI_PS_NONE;
  }
}

#if ENABLE_MUSE_LMS
static std::atomic<uint32_t> airStamp;
static std::atomic<bool> lmsLive;
static std::atomic<uint32_t> lmsDurationMs;   // 0: unknown or live
// Squeezelite counts from the start of the stream; after a seek LMS starts
// the stream mid-song. The server's position minus ours, from the status poll.
static std::atomic<int32_t> lmsOffsetMs;
// Resuming: the timer stays hidden until the seek's offset is known (or 10 s).
static std::atomic<bool> lmsResumePending{false};
static std::atomic<uint32_t> lmsResumeUntil{0};
static std::atomic<uint32_t> lmsHoldUntil{0};   // LMS output silent until then
#endif
class Stream {
 public:
  explicit Stream(AudioMode mode) : source(mode) {}

  uint32_t begin(uint32_t rate, uint8_t sampleBytes = 2) {
    if (rate != 44100 && rate != 48000) return 0;
    if (audioModeCurrent()!=source && audioModeCanActivate(source)) museLeaveSource(audioModeCurrent());
    OutputTransition output;
    std::lock_guard<std::mutex> sessionLock(networkSessionMutex);
    const uint32_t currentGeneration = audioModeTryActivate(source);
    if (!currentGeneration) return 0;
    if (++sequence == 0) ++sequence;
    generation = currentGeneration;
    epoch = sequence;
    sampleRate = rate;
#if ENABLE_MUSE_LMS
    bytesPerSample = sampleBytes;
#endif
    progress = {};
#if ENABLE_MUSE_LMS
    if (source==AudioMode::Lms) { lmsLive=false; lmsDurationMs=0; lmsOffsetMs=0; }
#endif
    queuedUntil = esp_timer_get_time();
    events.begin(source);
    return epoch;
  }

  bool owns(uint32_t id) {
    std::lock_guard<std::mutex> lock(networkSessionMutex);
    return ownsLocked(id);
  }

  void end(uint32_t id) {
    OutputTransition output;
    std::lock_guard<std::mutex> sessionLock(networkSessionMutex);
    if (!id || id != epoch) return;
    epoch = 0;
    progress = {};
    audioModeDeactivate(source);
    events.end(source);
  }

  void interrupt() {
    museLeaveSource(source);
    OutputTransition output;
    std::lock_guard<std::mutex> sessionLock(networkSessionMutex);
    if (!ownsLocked(epoch)) return;
    // The Sendspin service observes the revoked epoch and leaves its group.
    // The eventual end callback is ignored, even after a new stream starts.
    epoch = 0;
    progress = {};
    audioOutput->flushRawPCM();
    audioModeDeactivate(source);
    events.end(source);
  }

  size_t write(uint32_t id, const uint8_t* pcm, size_t bytes, uint32_t wait, uint32_t newRate = 0) {
    if (outputTransitions.load()) return 0;
    int64_t finish = 0;
    size_t written = 0;
    size_t frameBytes = FRAME_BYTES;
    {
      std::lock_guard<std::mutex> lock(networkOutputMutex);
      if (outputTransitions.load() || !owns(id)) return 0;
      if (newRate) {
#if ENABLE_MUSE_LMS
        if (newRate < 8000 || newRate > 96000) return 0;
#else
        if (newRate != 44100 && newRate != 48000) return 0;
#endif
        sampleRate = newRate;
      }
      // Bound the time between source ownership checks to one short PCM block.
#if ENABLE_MUSE_LMS
      frameBytes = 2 * bytesPerSample;
      const size_t chunk = std::min(bytes, size_t(256 * frameBytes));
      written = audioOutput->writeRawPCM(pcm, chunk, sampleRate, 2,
                                        static_cast<uint8_t>(source), wait, bytesPerSample);
#else
      const size_t chunk = std::min(bytes, size_t(256 * FRAME_BYTES));
      written = audioOutput->writeRawPCM16(pcm, chunk, sampleRate, 2,
                                           static_cast<uint8_t>(source), wait);
#endif
      if (written) {
        const int64_t now = esp_timer_get_time();
        const int64_t duration = (written / frameBytes) * 1000000LL / sampleRate;
        const int64_t capacity = audioOutput->rawPcmDmaFrames() * 1000000LL / sampleRate;
        finish = std::min(now + capacity, std::max(now, queuedUntil) + duration);
#if ENABLE_MUSE_LMS
        // The transmitter was already clocking silence when Sendspin started.
        // On a blocking write, the last frame sits within one descriptor of
        // the end of the DMA ring. Integrating from an empty queue otherwise
        // biases feedback by up to 7 descriptors and drifts at 44.1 kHz.
        if (source == AudioMode::Sendspin) {
          const int64_t descriptor = (audioOutput->rawPcmDmaFrames() / DMA_DESC_NUM) * 1000000LL / sampleRate;
          finish = std::max(finish, now + capacity - descriptor);
        }
#endif
        queuedUntil = finish;
      }
    }
    if (finish && source == AudioMode::Sendspin) {
      mn_sendspin_played(id, written / frameBytes, finish);
    }
    return written;
  }

  bool pipeline(uint32_t id, int64_t* now, uint32_t* delay) {
    std::lock_guard<std::mutex> lock(networkOutputMutex);
    if (!owns(id)) return false;
    *now = esp_timer_get_time();
    *delay = static_cast<uint32_t>(std::max(int64_t(0), queuedUntil - *now));
    return true;
  }

  void flush(uint32_t id) {
    OutputTransition output;
    if (!owns(id)) return;
    audioOutput->flushRawPCM();
    queuedUntil = esp_timer_get_time();
  }

  void volume(uint32_t id, uint8_t percent, bool muted, bool fallback = false) {
    std::lock_guard<std::mutex> lock(networkSessionMutex);
    if (ownsLocked(id)) events.volume(source, percent, muted, fallback);
  }

  void metadata(uint32_t id, const char* title, const char* artist, const char* station = nullptr) {
    std::lock_guard<std::mutex> lock(networkSessionMutex);
    if (ownsLocked(id)) events.metadata(source, title, artist, station);
  }

  void updateProgress(uint32_t id, bool known, uint32_t positionMs) {
    std::lock_guard<std::mutex> lock(networkSessionMutex);
    if (ownsLocked(id)) progress = {known, positionMs};
  }

  NetworkAudioProgress currentProgress() {
    std::lock_guard<std::mutex> lock(networkSessionMutex);
    return ownsLocked(epoch) ? progress : NetworkAudioProgress{};
  }

  bool artwork(uint32_t id, const void* image) {
    std::lock_guard<std::mutex> lock(networkSessionMutex);
    if (!ownsLocked(id)) return false;
    events.showArtwork(source, image);
    return true;
  }

 private:
  bool ownsLocked(uint32_t id) const {
    return id && id == epoch && audioModeAllows(source) &&
           audioModeGeneration() == generation;
  }

  const AudioMode source;
  uint32_t sequence = 0;
  uint32_t epoch = 0;
  uint32_t generation = 0;
  uint32_t sampleRate = 44100;
#if ENABLE_MUSE_LMS
  uint8_t bytesPerSample = 2;
#endif
  NetworkAudioProgress progress{};
  int64_t queuedUntil = 0;
};

#ifdef MNCAST_BT
Stream bluetooth(AudioMode::Bluetooth);
#endif
Stream airplay(AudioMode::AirPlay);
Stream sendspin(AudioMode::Sendspin);
#if ENABLE_MUSE_LMS
Stream lms(AudioMode::Lms);
#endif

const mn_airplay2_output_t airplayOutput{
    [](uint32_t rate) { return airplay.begin(rate); },
    [](uint32_t id) { return airplay.owns(id); },
    [](uint32_t id, const int16_t* pcm, size_t frames, uint32_t wait) {
      return airplay.write(id, reinterpret_cast<const uint8_t*>(pcm), frames * FRAME_BYTES, wait) / FRAME_BYTES;
    },
    [](uint32_t id) { airplay.end(id); },
    [](uint32_t id) { airplay.flush(id); },
    [](uint32_t id, int64_t* now, uint32_t* delay) { return airplay.pipeline(id, now, delay); },
    [](uint32_t id, float db) {
      if (!std::isfinite(db)) return;
      const float level = std::clamp((db + 30.0f) / 30.0f, 0.0f, 1.0f);
      airplay.volume(id, static_cast<uint8_t>(std::lround(level * 100)), db <= -144.0f);
    },
    [](uint32_t id, const char* artist, const char* album, const char* title, uint32_t pos, uint32_t duration) {
      if ((title && *title) || (artist && *artist)) airplay.metadata(id,title,artist && *artist ? artist : album);
#if ENABLE_MUSE_LMS
      if (duration || pos) {
        airplay.updateProgress(id,true,pos*1000u);
        airStamp.store(millis());
      }
#endif
    },
    [](uint32_t id, const uint8_t* data, size_t size) {
      if (!airplay.owns(id)) return;
      void* image = events.decodeArtwork(data, size);
      airplay.artwork(id, image);
      free(image);
    },
    [](uint32_t id, bool paused) {
      if (paused) airplay.flush(id);
    },
    [](bool active) { networkLinkActive(AudioMode::AirPlay, active); },
};

const mn_sendspin_output_t sendspinOutput{
    [](uint32_t rate, uint8_t depth, uint8_t channels) -> uint32_t {
      if (channels != 2 || (rate != 44100 && rate != 48000)) return 0;
      bool supported = depth == 16;
#if ENABLE_MUSE_LMS
      supported = supported || (depth == 24 && rate == 48000);
#endif
      if (!supported) return 0;
#ifdef MNCAST_BT
      // Only a valid stream/start can interrupt AirPlay. Discovery, pairing
      // and prefetched metadata must leave the current player untouched.
      // Cancel before taking the session/output locks. The AirPlay epoch is
      // retired synchronously so late RTSP cleanup cannot flush Sendspin.
      if (audioModeAllows(AudioMode::AirPlay)) networkAudioCancelPlayback(AudioMode::AirPlay);
#endif
      return sendspin.begin(rate, depth / 8);
    },
    [](uint32_t id, const uint8_t* pcm, size_t bytes, uint32_t wait) {
      return sendspin.write(id, pcm, bytes, wait);
    },
    [](uint32_t id) { sendspin.end(id); },
    [] {
#ifdef MNCAST_BT
      // Music Assistant cannot start a stream if we advertise "unavailable".
      if (airPlay2Running.load() && audioModeAllows(AudioMode::AirPlay)) return true;
#endif
      return audioModeCanActivate(AudioMode::Sendspin);
    },
    [](uint32_t id, uint8_t percent, bool muted) { sendspin.volume(id, percent, muted); },
    [](uint32_t id, const char* artist, const char* album, const char* title) { sendspin.metadata(id, title, artist && *artist ? artist : album); },
    [](const uint8_t* data, size_t size) { return events.decodeArtwork(data, size); },
    [](uint32_t id, void* image) { return sendspin.artwork(id, image); },
    [](void* image) { free(image); },
    [](uint32_t id) { return sendspin.owns(id); },
    [](uint32_t id, bool known, uint32_t positionMs) { sendspin.updateProgress(id, known, positionMs); },
    [](bool active) { networkLinkActive(AudioMode::Sendspin, active); },
};

}  // namespace

#if ENABLE_MUSE_LMS
#include "lms_metadata.inc"

void muse_lms_config(muse_lms_config_t *out) {
    *out = {1, "Muse Radio", ""};
    nvs_handle_t nvs;
    if (nvs_open("muse_audio", NVS_READONLY, &nvs) != ESP_OK) return;
    muse_lms_config_t stored;
    size_t size = sizeof stored;
    if (nvs_get_blob(nvs, "lms1", &stored, &size) == ESP_OK &&
        size == sizeof stored && stored.enabled <= 1 && stored.name[0] &&
        !stored.name[63] && !stored.server[63]) *out = stored;
    nvs_close(nvs);
}

bool muse_lms_save(const muse_lms_config_t *config) {
    nvs_handle_t nvs;
    if (nvs_open("muse_audio", NVS_READWRITE, &nvs) != ESP_OK) return false;
    bool ok = nvs_set_blob(nvs, "lms1", config, sizeof *config) == ESP_OK && nvs_commit(nvs) == ESP_OK;
    nvs_close(nvs);
    return ok;
}

uint32_t muse_lms_acquire(uint32_t rate) { return lms.begin(rate, 4); }
bool muse_lms_owns(uint32_t token) { return lms.owns(token); }
void networkAudioLmsHold(uint32_t ms) { lmsHoldUntil = (millis() + ms) | 1; }
void networkAudioLmsResuming(bool resuming) {
  lmsResumeUntil = resuming ? millis() + 10000 : millis();
  lmsResumePending = resuming;
}
bool networkAudioLmsPositionPending() {
  if (lmsResumePending && (int32_t)(millis() - lmsResumeUntil.load()) >= 0) lmsResumePending = false;
  return lmsResumePending.load();
}
size_t muse_lms_write(uint32_t token, const uint8_t* pcm, size_t bytes, uint32_t rate) {
  // Resuming: silence in place of the song's start, played before the seek.
  const uint32_t hold = lmsHoldUntil.load();
  if (hold && (int32_t)(millis() - hold) < 0) {
    static const uint8_t zeros[512] = {};
    return lms.write(token, zeros, bytes < sizeof zeros ? bytes : sizeof zeros, 12, rate);
  }
  return lms.write(token, pcm, bytes, 12, rate);
}
void muse_lms_release(uint32_t token) { lms.end(token); }
void muse_lms_volume(uint32_t token, uint8_t level) {
  lms.volume(token, level, level == 0);
}
void muse_lms_flush(uint32_t token) { lms.flush(token); }
uint32_t muse_lms_delay(uint32_t token) {
  int64_t now;
  uint32_t delay = 0;
  return lms.pipeline(token, &now, &delay) ? delay : 0;
}
#endif

size_t networkAudioWriteUsbPCM(Audio& audio, const uint8_t* data, size_t bytes, uint32_t rate, uint8_t channels)
{
  if (outputTransitions.load()) return bytes;
  std::lock_guard<std::mutex> lock(networkOutputMutex);
  if (outputTransitions.load() || !audioModeAllows(AudioMode::UsbAudio)) return bytes;
  const size_t chunk = std::min(bytes, size_t(256 * channels * sizeof(int16_t)));
  return audio.writeRawPCM16(data, chunk, rate, channels, static_cast<uint8_t>(AudioMode::UsbAudio));
}

bool networkAudioAirPlay2Enabled() {
  nvs_handle_t config;
  uint8_t enabled = true;
  if (nvs_open("muse_audio", NVS_READONLY, &config) == ESP_OK) {
    nvs_get_u8(config, "airplay2", &enabled);
    nvs_close(config);
  }
  return enabled != 0;
}
#ifdef MNCAST_BT
// Attach once before either radio task starts, including offline use.
void MnBt::attach(Audio& audio, const NetworkAudioHooks& hooks) {
  audioOutput=&audio;
  events=hooks;
}
uint32_t MnBt::acquire(unsigned rate) { return bluetooth.begin(rate); }
bool MnBt::owns(uint32_t id) { return bluetooth.owns(id); }
size_t MnBt::write(uint32_t id,const uint8_t* data,size_t n) { return bluetooth.write(id,data,n,25); }
void MnBt::release(uint32_t id) { if(bluetooth.owns(id)) bluetooth.interrupt(); }
void MnBt::song(uint32_t id,const char* title,const char* artist) { bluetooth.metadata(id,title,artist); }
void MnBt::level(uint32_t id,int percent) { bluetooth.volume(id,percent,false); }
#endif
void networkAudioBegin(Audio& audio, const char* name, const NetworkAudioHooks& hooks) {
#ifndef MNCAST_BT
  audioOutput = &audio;
  events = hooks;
#endif
  const auto mdnsStatus = mdns_init();
  if (mdnsStatus != ESP_OK && mdnsStatus != ESP_ERR_INVALID_STATE) {
    ESP_LOGW("network_audio", "mDNS initialization failed: %s", esp_err_to_name(mdnsStatus));
    return;
  }
  char hostname[MDNS_NAME_BUF_LEN]{};
  if (mdns_hostname_get(hostname) != ESP_OK || !hostname[0]) {
    uint8_t mac[6]{};
    const auto macStatus = esp_efuse_mac_get_default(mac);
    if (macStatus != ESP_OK) {
      ESP_LOGW("network_audio", "Device MAC unavailable: %s", esp_err_to_name(macStatus));
      return;
    }
    const unsigned suffix = unsigned(mac[0]) | (unsigned(mac[1]) << 8);
    std::snprintf(hostname, sizeof(hostname), "museradio-%04x", suffix);
    const auto hostnameStatus = mdns_hostname_set(hostname);
    if (hostnameStatus != ESP_OK) {
      ESP_LOGW("network_audio", "mDNS hostname setup failed: %s", esp_err_to_name(hostnameStatus));
      return;
    }
  }
  constexpr auto taskCaps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
  ESP_LOGI("network_audio", "Before receiver start: internal %u bytes, largest block %u bytes",
           static_cast<unsigned>(heap_caps_get_free_size(taskCaps)),
           static_cast<unsigned>(heap_caps_get_largest_free_block(taskCaps)));
  if (networkAudioAirPlay2Enabled()) {
    mn_airplay2_configure(&airplayOutput);
    airPlay2Running.store(mn_airplay2_start(name));
    if (!airPlay2Running.load()) ESP_LOGW("network_audio", "AirPlay 2 start failed; using legacy RAOP");
  }
  if (mn_sendspin_enabled(true) && !mn_sendspin_init(&sendspinOutput)) {
    ESP_LOGW("network_audio", "Sendspin task could not start; largest internal block %u bytes",
             static_cast<unsigned>(heap_caps_get_largest_free_block(taskCaps)));
  }
}

void networkAudioCancelPlayback(AudioMode source) {
#ifdef MNCAST_BT
  if(source==AudioMode::Bluetooth) { MnBt::cancel(); bluetooth.interrupt(); }
#endif
#if ENABLE_MUSE_LMS
  if (source == AudioMode::Lms) {
    lms.interrupt();
    muse_lms_cancel();
  }
#endif
  if (source == AudioMode::Sendspin) sendspin.interrupt();
  if (source == AudioMode::AirPlay && airPlay2Running.load()) mn_airplay2_cancel_playback();
}

bool networkAudioAirPlay2Running() {
  return airPlay2Running.load();
}

void networkAudioFlushSettings() {
  mn_airplay2_flush_settings();
}

void networkAudioDiagnostics(AudioMode source, NetworkAudioDiagnostics& d) {
#ifdef MNCAST_BT
  if(source==AudioMode::Bluetooth) { d={"SBC","A2DP","Bluetooth drops",MnBt::drops()}; return; }
#endif
#if ENABLE_MUSE_LMS
  if (source == AudioMode::Lms) {
    d = {muse_lms_codec(), muse_lms_paused() ? "Paused" : "SlimProto", "LMS underruns", muse_lms_underruns()};
    return;
  }
#endif
  if (source == AudioMode::AirPlay && airPlay2Running.load()) {
    const char* transport = nullptr;
    mn_airplay2_diagnostics(&d.codec, &d.sync, &transport, &d.events);
    d.counter = "AirPlay underruns";
  } else if (source == AudioMode::Sendspin) {
    bool synced = false;
    d.codec = mn_sendspin_diagnostics(&synced);
    d.sync = synced ? "Locked" : "Acquiring";
    d.counter = "Sendspin sync losses";
    d.events = mn_sendspin_sync_losses();
  }
}

#if ENABLE_MUSE_LMS
// Called only by the main loop. Share the existing modem sleep policy so
// handing off to another receiver cannot put its Wi-Fi link to sleep.
void networkAudioRadioLink(bool active) {
  static bool streaming = false;
  if (streaming == active) return;
  networkLinkActive(AudioMode::Radio, active);
  streaming = active;
}

bool networkAudioLmsLive() { return lmsLive.load(); }
uint32_t networkAudioLmsDurationMs() { return lmsDurationMs.load(); }
uint32_t networkAudioLmsPositionMs() {
  static uint32_t lastElapsed;
  const uint32_t elapsed = muse_lms_elapsed();
  if (elapsed + 1000 < lastElapsed) {   // a new stream: the poll will tell
    lmsOffsetMs = 0;
    if ((int32_t)(millis() - lmsResumeUntil.load()) < 0) lmsResumePending = true;
  }
  lastElapsed = elapsed;
  return elapsed + lmsOffsetMs.load();
}
NetworkAudioProgress networkAudioAirProgress() {
  auto p=airplay.currentProgress();
  if(p.known) p.positionMs+=millis()-airStamp.load();
  return p;
}
#endif
NetworkAudioProgress networkAudioSendspinProgress() {
  return sendspin.currentProgress();
}

bool networkAudioSetEnabled(AudioMode source, bool enabled) {
  const bool airplay = source == AudioMode::AirPlay;
  if (!airplay && source != AudioMode::Sendspin) return false;
  nvs_handle_t config;
  if (nvs_open(airplay ? "muse_audio" : "sendspin", NVS_READWRITE, &config) != ESP_OK) return false;
  const bool saved = nvs_set_u8(config, airplay ? "airplay2" : "web_enabled", enabled) == ESP_OK &&
                     nvs_commit(config) == ESP_OK;
  nvs_close(config);
  return saved;
}

char* networkAudioSendspinToken() {
  return mn_sendspin_web_token();
}

#endif
