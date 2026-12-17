#pragma once
#include <cstddef>
#include <cstdint>
#include <algorithm>

// One instance per USB mic reader. Only the playback side sets the duplex
// I2S clock. Keep fractional phase across USB packets, including short reads.
class MicRateAdapter {
    uint32_t inHz = 0, outHz = 0, phase = 0;
    int32_t prev[2] = {}, curr[2] = {};
    bool primed = false;

public:
    template<class Read>
    size_t read(uint8_t* dst, size_t bytes, uint32_t input, uint32_t output,
                uint8_t channels, Read readFrames) {
        if (!input || !output || !dst || (channels != 1 && channels != 2)) return 0;
        if (input != inHz || output != outHz) {
            inHz = input;
            outHz = output;
            phase = 0;
            primed = false;
        }
        const size_t stride = channels * sizeof(int16_t);
        const size_t total = bytes / stride;
        int32_t rx[512];
        size_t available = 0, next = 0, done = 0;
        while (done < total) {
            if (phase < inHz) {
                if (next == available) {
                    const uint64_t need = uint64_t(total - done) * inHz - phase;
                    const size_t count = std::min<size_t>(256, (need + outHz - 1) / outHz);
                    available = readFrames(rx, count);
                    if (!available || available > count) break;
                    next = 0;
                }
                for (unsigned c = 0; c < 2; ++c) {
                    const int32_t sample = rx[next * 2 + c] >> 16;
                    prev[c] = primed ? curr[c] : sample;
                    curr[c] = sample;
                }
                primed = true;
                ++next;
                phase += outHz;
                continue;
            }

            phase -= inHz;
            int32_t frame[2];
            for (unsigned c = 0; c < 2; ++c) {
                frame[c] = curr[c];
                if (phase) frame[c] += int32_t(int64_t(prev[c] - curr[c]) * phase / outHz);
            }
            if (channels == 1) frame[0] = (frame[0] + frame[1]) / 2;
            for (unsigned c = 0; c < channels; ++c) {
                const uint16_t value = uint16_t(frame[c]);
                dst[done * stride + 2*c] = uint8_t(value);
                dst[done * stride + 2*c + 1] = uint8_t(value >> 8);
            }
            ++done;
        }
        return done * stride;
    }
};
