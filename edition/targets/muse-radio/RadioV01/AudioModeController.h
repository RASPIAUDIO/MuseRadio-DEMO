#pragma once

#include <Arduino.h>

enum class AudioMode : uint8_t {
  Radio = 0,
  AirPlay,
  Spotify,
  UsbAudio,
  Sendspin,
#if ENABLE_MUSE_LMS
  Lms,
#endif
#ifdef MNCAST_BT
  Bluetooth,
#endif
  Count,
};

void audioModeBegin(uint32_t radioResumeGuardMs = 1500);
AudioMode audioModeActivate(AudioMode mode);
AudioMode audioModeDeactivate(AudioMode mode);
// Interruptible session ownership. A fresh acquisition is required after preemption.
// Read-only eligibility for receiver advertisements. Acquisition rechecks it.
bool audioModeCanActivate(AudioMode mode);
uint32_t audioModeTryActivate(AudioMode mode);
uint32_t audioModeGeneration();
AudioMode audioModeCurrent();
bool audioModeAllows(AudioMode mode);
bool audioModeRadioReady();
// Keep tracking USB packets while the listener has explicitly selected radio.
bool audioModeSelectRadioOverUsb(bool preferRadio);
bool audioModeUsbBypassed();
const char* audioModeName(AudioMode mode);

// Request a short fade before taking the output lock. A no-op in host fixtures.
void museLeaveSource(AudioMode expected);
