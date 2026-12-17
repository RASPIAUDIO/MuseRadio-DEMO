#pragma once
#include <math.h>
#include <stdint.h>

// SlimProto audg carries channel gains, not a percent. SqueezeESP32
// inherits Lyrion's SqueezePlay curve: -74 / -37 / 0 dB at 0 / 25 / 100.
// Read the common factor once. ReplayGain and crossfades are downstream.
typedef struct {
    uint32_t left, right;
    uint8_t level;
} muse_mixer_t;

static inline muse_mixer_t muse_mixer_split(uint32_t left, uint32_t right, uint32_t legacy) {
    const uint32_t unity = 65536;
    const uint32_t peak = left > right ? left : right;
    // Keep an actual digital mute, including while the codec is settling.
    muse_mixer_t result = {0, 0, 0};
    if (!peak) return result;
    result.left = ((uint64_t)left * unity + peak / 2) / peak;
    result.right = ((uint64_t)right * unity + peak / 2) / peak;
    const float db = 20.0f * log10f((float)peak / unity);
    const int level = (int)lroundf(db < -37.0f ? (db + 74.0f) * (25.0f / 37.0f)
                                             : 100.0f + db * (75.0f / 37.0f));
    result.level = level < 1 ? 1 : level > 100 ? 100 : level;
    // Lyrion rounds to 8 fractional bits above -30 dB. Level 40
    // becomes slightly smaller than 39, and three pairs collapse to
    // identical gains. The old audg field disambiguates these steps.
    if (peak == 8 * 256) result.level = 40;
    if (peak == 9 * 256 && legacy == 35) result.level = 42;
    if (peak == 11 * 256 && legacy == 38) result.level = 44;
    if (peak == 13 * 256 && legacy == 42) result.level = 47;
    return result;
}
