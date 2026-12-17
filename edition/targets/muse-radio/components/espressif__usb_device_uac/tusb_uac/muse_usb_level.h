#pragma once
#include <math.h>
#include <stdint.h>

// Windows endpoint taper measured over the advertised -50..0 dB range.
// On the wire use 1/8 dB steps in signed Q8.8. The codec uses MuseVolume.
static inline int16_t muse_usb_db(unsigned level) {
    const float floor_gain = 0.0372759372f; // 10^(-50/35)
    if (level >= 100) return 0;
    if (!level) return -12800;
    return (int16_t)(32 * lroundf(280.f * log10f(floor_gain + (1.f - floor_gain) * level / 100.f)));
}
static inline unsigned muse_usb_percent(int16_t db) {
    const float floor_gain = 0.0372759372f;
    if (db >= 0) return 100;
    if (db <= -12800) return 0;
    return (unsigned)lroundf(100.f * (powf(10.f, db / (256.f * 35.f)) - floor_gain) / (1.f - floor_gain));
}
