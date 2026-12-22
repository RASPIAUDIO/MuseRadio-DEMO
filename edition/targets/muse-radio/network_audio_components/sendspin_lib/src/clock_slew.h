#pragma once

#include "audio_utils.h"
#include <cstring>

namespace sendspin {

// For small clock corrections on an already running player. Once per 256
// frames, crossfade between two adjacent sampling positions over 16 frames.
// Process backwards: expansion uses the spare tail, contraction leaves the
// removed space at the front for TransferBuffer::decrease_buffer_length().
constexpr size_t SLEW_SLACK_FRAMES = 32;

inline int slew_pcm(uint8_t* pcm, size_t frames, size_t spare_frames,
                    size_t channels, size_t width, int64_t error_us) {
    if (!channels || width < 1 || width > 4 || frames < 256 ||
        error_us < -15000 || error_us > 15000 || (error_us > -2000 && error_us < 2000))
        return 0;
    const bool grow = error_us > 0;
    const size_t count = frames / 256;
    if (count > SLEW_SLACK_FRAMES || (grow && spare_frames < count)) return 0;
    const size_t stride = width * channels;
    uint8_t* src = pcm + frames * stride;
    uint8_t* dst = src + (grow ? count * stride : 0);
    for (size_t block = 0; block < count; ++block) {
        const size_t plain = block ? (grow ? 241 : 239) : 120;
        src -= plain * stride;
        dst -= plain * stride;
        if (src != dst) std::memmove(dst, src, plain * stride);
        for (int weight = 1; weight <= 16; ++weight) {
            src -= stride;
            dst -= stride;
            const uint8_t* shifted = grow ? src + stride : src - stride;
            for (size_t ch = 0; ch < stride; ch += width) {
                const int64_t a = unpack_audio_sample_to_q31(src + ch, width);
                const int64_t b = unpack_audio_sample_to_q31(shifted + ch, width);
                const int64_t mixed = (a * (16 - weight) + b * weight) / 16;
                pack_q31_as_audio_sample(static_cast<int32_t>(mixed), dst + ch, width);
            }
        }
        src = grow ? src + stride : src - stride;
    }
    const size_t prefix = static_cast<size_t>(src - pcm);
    if (src != dst) std::memmove(dst - prefix, pcm, prefix);
    return grow ? static_cast<int>(count) : -static_cast<int>(count);
}

}  // namespace sendspin
