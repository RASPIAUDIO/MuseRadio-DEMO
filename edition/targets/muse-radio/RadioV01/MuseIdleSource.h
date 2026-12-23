#pragma once
#include "AudioModeController.h"

namespace MuseIdle {
// One poll every 250 ms. Only USB can consume the pre-mute signal flag.
// For network sources use fresh writes, not session state. In particular,
// cspot keeps the session active on pause and may resume without a new event.
struct Source {
  unsigned usbHold = 0;
  bool poll(AudioMode owner, bool pcm, bool usbSignal, bool radioStopped,
            bool lmsPage, bool lmsPaused) {
    if (owner != AudioMode::UsbAudio || lmsPage) usbHold = 0;
    else if (usbSignal) usbHold = 3;
    else if (usbHold) --usbHold;
#if !ENABLE_MUSE_LMS
    (void)lmsPaused;
#endif
    switch (owner) {
      case AudioMode::UsbAudio: return usbHold != 0;
      case AudioMode::Radio: return !lmsPage && !radioStopped && pcm;
#if ENABLE_MUSE_LMS
      case AudioMode::Lms: return !lmsPaused && pcm;
#endif
      case AudioMode::Spotify:
      case AudioMode::Sendspin:
      case AudioMode::AirPlay: return pcm;
      default: return false;
    }
  }
};
}
