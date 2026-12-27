#pragma once
#include <stdint.h>
#include <stdbool.h>

// Worker-local. RTSP pause can last indefinitely. Valid digital silence
// advances played_blocks, unlike locally generated underrun/anchor padding.
typedef struct {
    uint32_t epoch, packets, blocks;
    int64_t since;
    bool started;
#ifdef MNCAST_BT
    int64_t last_render;
#endif
} airplay_idle_t;

static inline bool airplay_expired(airplay_idle_t *s, int64_t now, uint32_t epoch,
                                   bool paused, uint32_t packets, uint32_t blocks) {
    if (!epoch || paused || epoch != s->epoch) {
        *s = (airplay_idle_t){.epoch=epoch, .packets=packets, .blocks=blocks, .since=now};
#ifdef MNCAST_BT
        s->last_render = now;
#endif
        return false;
    }
#ifdef MNCAST_BT
    // Incoming packets can be discarded indefinitely without rendering any
    // source PCM. Preserve pause/prebuffer and the existing short idle timers.
    if (blocks != s->blocks) s->last_render = now;
    if (now - s->last_render >= 15000000LL) return true;
#endif
    if (blocks != s->blocks || packets != s->packets) {
        if (blocks != s->blocks) s->started = true;
        s->blocks = blocks;
        s->packets = packets;
        s->since = now;
        return false;
    }
    return now - s->since >= (s->started ? 5000000LL : 12000000LL);
}
