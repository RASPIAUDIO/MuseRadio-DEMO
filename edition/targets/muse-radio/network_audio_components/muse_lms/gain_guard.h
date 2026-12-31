// Q31 PCM and SlimProto Q16 gains. Called under the output mutex.
#pragma once
#include <stdint.h>

typedef struct {
    uint32_t track;
    uint32_t scale;
} muse_lms_guard_t;

typedef struct {
    uint32_t clips;
    uint32_t limited;
} muse_lms_counts_t;

// Keep the full requested boost on quiet tracks. If a peak would overload
// Q31, lower both channels by the same factor BEFORE applying gain. Hold
// that ceiling until the next track, avoiding a release cycle on each beat.
// Tracks with no boost normally take the constant-time return below.
static inline muse_lms_counts_t muse_lms_guard(muse_lms_guard_t *guard,
        uint32_t track, const int32_t *pcm, uint32_t frames, uint8_t channels,
        int32_t *left, int32_t *right) {
    const uint32_t unity = 65536;
    muse_lms_counts_t counts = {0, 0};
    if (guard->track != track || !guard->scale) {
        guard->track = track;
        guard->scale = unity;
    }
    // A selected mono channel is duplicated after gain. The other channel
    // must not change its level, even when the unused samples are full scale.
    const int32_t l = channels == 2 ? 0 : *left;
    const int32_t r = channels == 1 ? 0 : *right;
    if (l > -65536 && l <= 65536 && r > -65536 && r <= 65536 && guard->scale == unity)
        return counts;

    uint64_t peak = 0;
    uint32_t over = 0;
    for (uint32_t i = 0; i < frames * 2; ++i) {
        const int64_t product = (int64_t)pcm[i] * ((i & 1) ? r : l);
        if (product < -0x800000000000LL || product > 0x7fffffffffffLL) {
            ++over;
            const uint64_t magnitude = product < 0 ? -product : product;
            if (magnitude > peak) peak = magnitude;
        }
    }
    if (over && (l > 65536 || l < -65536 || r > 65536 || r < -65536)) {
        // Q31 * Q16 * Q16 fits in 63 magnitude bits. Floor the scale
        // towards zero to keep both polarities inside the DAC range.
        const uint32_t safe = (uint32_t)(INT64_MAX / peak);
        if (safe < guard->scale) guard->scale = safe;
    }
    if (guard->scale < unity) {
        *left = (int32_t)(((int64_t)*left * guard->scale) / unity);
        *right = (int32_t)(((int64_t)*right * guard->scale) / unity);
        counts.limited = over;
    } else {
        counts.clips = over;
    }
    return counts;
}
