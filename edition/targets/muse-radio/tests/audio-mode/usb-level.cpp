// Run on a host with g++ -std=c++17 tests/audio-mode/usb-level.cpp
#include "../../components/espressif__usb_device_uac/tusb_uac/muse_usb_level.h"
#include <cassert>
#include <cstdio>

int main() {
    assert(muse_usb_db(0) == -50*256);
    assert(muse_usb_db(100) == 0);
    for (unsigned level=0; level<=100; ++level) {
        const auto db=muse_usb_db(level);
        assert(db % 32 == 0);
        if (level) assert(db > muse_usb_db(level-1));
        assert(muse_usb_percent(db) == level);
    }
    assert(muse_usb_percent(-32768)==0 && muse_usb_percent(100)==100);
    puts("PASS: UAC2 master range and all 101 volume steps");
}
