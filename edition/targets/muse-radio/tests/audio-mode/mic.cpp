// Host test for the USB mic reader. No audio devices or recordings.
#include "MicRateAdapter.h"
#include <cassert>
#include <cmath>
#include <cstdio>

int main() {
    MicRateAdapter adapter;
    for (unsigned rate : {44100, 48000, 32000, 22050, 88200, 96000, 48000, 44100}) {
        unsigned consumed = 0, emitted = 0, crossings = 0;
        int previous = 0;
        auto read = [&](int32_t* input, size_t frames) {
            assert(frames && frames <= 256);
            frames = std::min(frames, size_t(13));
            for (size_t j = 0; j < frames; ++j) {
                int sample = int(15000 * std::sin(6.283185307179586 * 440 * consumed++ / rate));
                input[2*j] = sample * 65536;
                input[2*j+1] = -input[2*j];
            }
            return frames;
        };
        for (int p = 0; p < 1000; ++p) {
            const size_t count = (p%10 == 9) ? 45 : 44;
            uint8_t bytes[181] = {};
            bytes[count*4] = 123;
            assert(adapter.read(bytes,count*4,rate,44100,2,read)==count*4);
            assert(bytes[count*4] == 123);
            for (size_t j = 0; j < count; ++j) {
                const int a = int16_t(bytes[j*4] | (bytes[j*4+1] << 8));
                const int b = int16_t(bytes[j*4+2] | (bytes[j*4+3] << 8));
                assert(a == -b);
                if (previous <= 0 && a > 0) ++crossings;
                previous = a;
                ++emitted;
            }
        }
        assert(consumed == rate && emitted == 44100 && crossings == 440);
        std::printf("Mic %u -> %u Hz, %u Hz reference OK\n", consumed, emitted, crossings);
    }
    uint8_t silence[16];
    assert(!adapter.read(silence,16,48000,44100,2,[](int32_t*,size_t){return size_t(0);}));
}
