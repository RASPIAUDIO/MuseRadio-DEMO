// Host regression for the same live-stream gates used by the S3 player.
// c++ -std=c++17 -Wall -Wextra b63_start.cpp -o /tmp/b63-start && /tmp/b63-start
#include "../../targets/muse-radio/libraries/ESP32-audioI2S/src/MuseStreamStart.h"
#include <initializer_list>
#include <cassert>
#include <cstdio>

int main() {
    using namespace MuseStreamStart;
    for (uint32_t t : {1000u, 0xfffffff0u}) {
        assert(ready(t, t, 0, false)); // Files, speech and non-live sources
        assert(ready(t, t, 24576, true));
        assert(!ready(t + 399, t, 24575, true));
        assert(ready(t + 400, t, 4096, true)); // Slow sender

        uint32_t first = 0;
        assert(!mediaReady(t, t, t - 10, first)); // Previous station
        assert(!mediaReady(t + 20, t, t + 20, first));
        assert(!mediaReady(t + 1819, t, t + 1819, first));
        assert(mediaReady(t + 1820, t, t + 1820, first));
        assert(!mediaReady(t + 2200, t, t + 1820, first)); // Stalled
        assert(!first);
        assert(!mediaReady(t + 2201, t, t + 2201, first));
        assert(!mediaReady(t + 7499, t, 0, first));
        assert(mediaReady(t + 7500, t, 0, first)); // Fallback
    }
    puts("PASS live startup, metadata pacing, fallback and time wrap");
}
