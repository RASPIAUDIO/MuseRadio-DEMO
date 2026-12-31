#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    uint8_t enabled;
    char name[64];
    char server[64];
} muse_lms_config_t;
void muse_lms_config(muse_lms_config_t *out);
bool muse_lms_save(const muse_lms_config_t *config);
void muse_lms_start(void);
void muse_lms_cancel(void);
void muse_lms_notify_stop(void);
void muse_lms_stop_request(uint32_t ip, uint16_t port, const char* mac);
uint32_t muse_lms_host(void);
uint16_t muse_lms_http(void);
bool muse_lms_connected(void);
bool muse_lms_paused(void);
bool muse_lms_variable_volume(void);
bool muse_lms_memory_ready(bool artwork);
void muse_lms_defer_art(void);
uint32_t muse_lms_deferred(bool artwork);
int muse_cpu_percent(unsigned core);
uint32_t muse_lms_underruns(void);
// LMS sample counters since boot. These do not measure analog/DSP clipping.
uint32_t muse_lms_clips(void);
uint32_t muse_lms_limited(void);
uint32_t muse_lms_replay_gain(void); // Raw Q16 request, 0 absent, 65536 unity.
uint8_t muse_lms_channels(void);     // 0 stereo, 1 left, 2 right, 3 combined.
uint32_t muse_lms_elapsed(void);
const char *muse_lms_codec(void);

// SlimProto thread owns session transitions. Audio worker only writes with a valid token.
uint32_t muse_lms_acquire(uint32_t rate);
bool muse_lms_owns(uint32_t token);
size_t muse_lms_write(uint32_t token, const uint8_t *pcm, size_t bytes, uint32_t rate);
void muse_lms_release(uint32_t token);
void muse_lms_volume(uint32_t token, uint8_t level);
void muse_lms_set_mixer(uint32_t left, uint32_t right, uint32_t old_left, uint32_t old_right);
void muse_lms_refresh(uint32_t token, uint32_t server_ip, uint16_t http_port, const char* mac);
void muse_lms_flush(uint32_t token);
uint32_t muse_lms_delay(uint32_t token);
bool muse_lms_command(char command, bool pause, char format);
bool muse_lms_revoked(void);
void muse_lms_connection(bool connected);
void muse_lms_starvation(void);
#ifdef __cplusplus
}
#endif
