// Run from targets/muse-radio:
// g++ -std=c++17 -Itests/audio-mode -IRadioV01 tests/audio-mode/handover.cpp RadioV01/AudioModeController.cpp -o /tmp/handover && /tmp/handover
#include "AudioModeController.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
uint32_t clockMs = 100;
using M = AudioMode;

static void checkRadioGuard() {
  assert(audioModeAllows(M::Radio) && !audioModeRadioReady());
  clockMs += 1499;
  assert(!audioModeRadioReady());
  ++clockMs;
  assert(audioModeRadioReady());
}

int main() {
  for (auto stream : {M::AirPlay, M::Sendspin}) {
    audioModeBegin();
    assert(audioModeSelectRadioOverUsb(false));  // CHECK from idle radio
    assert(audioModeAllows(M::UsbAudio));
    assert(audioModeTryActivate(stream));
    assert(audioModeDeactivate(stream) == M::UsbAudio);
    assert(audioModeSelectRadioOverUsb(true));
    checkRadioGuard();
    assert(audioModeSelectRadioOverUsb(false));
    assert(audioModeActivate(M::UsbAudio) == M::UsbAudio);
    assert(audioModeDeactivate(M::UsbAudio) == M::Radio);
    checkRadioGuard();
    assert(audioModeActivate(M::UsbAudio) == M::UsbAudio);
    for (int n = 0; n < 100; ++n) {
      assert(audioModeCanActivate(stream));
      assert(audioModeAllows(M::UsbAudio));
      auto id = audioModeTryActivate(stream);
      assert(id && audioModeAllows(stream));
      assert(audioModeActivate(M::UsbAudio) == stream);
      assert(audioModeDeactivate(M::UsbAudio) == stream);
      assert(audioModeActivate(M::UsbAudio) == stream);
      assert(audioModeGeneration() == id);
      assert(audioModeDeactivate(stream) == M::UsbAudio);
      assert(audioModeGeneration() != id);
      assert(audioModeSelectRadioOverUsb(true));
      checkRadioGuard();
      assert(audioModeTryActivate(stream));
      assert(audioModeDeactivate(stream) == M::Radio);
      checkRadioGuard();
      assert(audioModeUsbBypassed());
      assert(audioModeSelectRadioOverUsb(false));
      assert(audioModeAllows(M::UsbAudio));
    }
    assert(audioModeTryActivate(stream));
    assert(audioModeDeactivate(M::UsbAudio) == stream);
    assert(audioModeDeactivate(stream) == M::Radio);
    checkRadioGuard();
    assert(audioModeTryActivate(stream));
    assert(audioModeDeactivate(stream) == M::Radio);
    checkRadioGuard();
    assert(audioModeTryActivate(stream));
    assert(audioModeActivate(M::UsbAudio) == stream);
    assert(audioModeDeactivate(stream) == M::Radio);
    checkRadioGuard();
    assert(audioModeSelectRadioOverUsb(false));
    assert(audioModeAllows(M::UsbAudio));
    std::printf("%s: USB, radio, bypass, host stop/restart OK\n", audioModeName(stream));
  }
  audioModeBegin();
  assert(audioModeActivate(M::UsbAudio) == M::UsbAudio);
  assert(audioModeTryActivate(M::Sendspin));
  assert(audioModeTryActivate(M::AirPlay));
  assert(!audioModeCanActivate(M::Sendspin));
  assert(!audioModeTryActivate(M::Sendspin));
  assert(audioModeDeactivate(M::Sendspin) == M::AirPlay);
  assert(audioModeDeactivate(M::AirPlay) == M::UsbAudio);
  puts("Nested takeover and stale teardown OK");
}
