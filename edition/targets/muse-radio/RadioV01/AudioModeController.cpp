#include "AudioModeController.h"

#include <atomic>
#include "freertos/FreeRTOS.h"

namespace {
portMUX_TYPE s_modeMux = portMUX_INITIALIZER_UNLOCKED;
std::atomic<uint32_t> s_activeMask(0);
std::atomic<AudioMode> s_currentMode(AudioMode::Radio);
std::atomic<uint32_t> s_generation(1);
std::atomic<uint32_t> s_radioResumeAtMs(0);
uint32_t s_radioResumeGuardMs = 1500;
std::atomic<bool> s_bypassUsb(false);
AudioMode s_sessionMode = AudioMode::Radio;
bool s_restoreRadio = false;
// Set by CHECK only until the host sends its first block. It is not a fake
// active endpoint. Real USB stop events still return to radio as before.
bool s_waitForUsb = false;

bool isReceiver(AudioMode mode)
{
#if ENABLE_MUSE_LMS
  if (mode == AudioMode::Lms) return true;
#endif
#ifdef MNCAST_BT
  if (mode == AudioMode::Bluetooth) return true;
#endif
  return mode == AudioMode::AirPlay || mode == AudioMode::Sendspin;
}

uint32_t modeBit(AudioMode mode)
{
  if (mode == AudioMode::Radio) return 0;
  return 1UL << static_cast<uint8_t>(mode);
}

AudioMode chooseMode(uint32_t activeMask)
{
  // Receiver sessions own the output until teardown. USB activity continues
  // to be tracked while its PCM is discarded.
  if (activeMask & modeBit(AudioMode::AirPlay)) return AudioMode::AirPlay;
  if (activeMask & modeBit(AudioMode::Sendspin)) return AudioMode::Sendspin;
#if ENABLE_MUSE_LMS
  if (activeMask & modeBit(AudioMode::Lms)) return AudioMode::Lms;
#endif
#ifdef MNCAST_BT
  if (activeMask & modeBit(AudioMode::Bluetooth)) return AudioMode::Bluetooth;
#endif
  if (!s_bypassUsb.load(std::memory_order_relaxed) && (s_waitForUsb || (activeMask & modeBit(AudioMode::UsbAudio)))) return AudioMode::UsbAudio;
  if (activeMask & modeBit(AudioMode::Spotify)) return AudioMode::Spotify;
  return AudioMode::Radio;
}

AudioMode updateModeLocked(uint32_t activeMask)
{
  const AudioMode previous = s_currentMode.load(std::memory_order_relaxed);
  AudioMode next = chooseMode(activeMask);
  if (!isReceiver(previous) && isReceiver(next)) {
    s_restoreRadio = previous == AudioMode::Radio;
  } else if (isReceiver(previous) && !isReceiver(next)) {
    // If the host opened its endpoint during a radio interruption, resume
    // the station anyway. CHECK can still select that newly active USB source.
    if (s_restoreRadio && next == AudioMode::UsbAudio) {
      s_bypassUsb.store(true, std::memory_order_release);
      next = chooseMode(activeMask);
    }
    s_restoreRadio = false;
  }
  if (next != previous) {
    // A preempted network session loses its generation permanently. Release
    // its active bit now so it cannot block radio while its teardown runs.
    if (previous != AudioMode::Radio && previous == s_sessionMode) {
      activeMask &= ~modeBit(previous);
      s_sessionMode = AudioMode::Radio;
    }
    s_generation.fetch_add(1, std::memory_order_release);
    s_currentMode.store(next, std::memory_order_release);
  }
  s_activeMask.store(activeMask, std::memory_order_relaxed);
  if (next != AudioMode::Radio) {
    s_radioResumeAtMs.store(0, std::memory_order_release);
  } else if (previous != AudioMode::Radio) {
    s_radioResumeAtMs.store(millis() + s_radioResumeGuardMs, std::memory_order_release);
  }
  return next;
}
} // namespace

void audioModeBegin(uint32_t radioResumeGuardMs)
{
  portENTER_CRITICAL(&s_modeMux);
  s_bypassUsb.store(false, std::memory_order_relaxed);
  s_restoreRadio = false;
  s_waitForUsb = false;
  s_radioResumeGuardMs = radioResumeGuardMs;
  s_activeMask.store(0, std::memory_order_relaxed);
  s_sessionMode = AudioMode::Radio;
  s_currentMode.store(AudioMode::Radio, std::memory_order_relaxed);
  s_generation.fetch_add(1, std::memory_order_relaxed);
  s_radioResumeAtMs.store(0, std::memory_order_relaxed);
  portEXIT_CRITICAL(&s_modeMux);
}

bool audioModeUsbBypassed()
{
  return s_bypassUsb.load(std::memory_order_acquire);
}

bool audioModeSelectRadioOverUsb(bool preferRadio)
{
  portENTER_CRITICAL(&s_modeMux);
  const uint32_t mask = s_activeMask.load(std::memory_order_relaxed);
  const AudioMode previous = s_currentMode.load(std::memory_order_relaxed);
  s_waitForUsb = !preferRadio && !(mask & modeBit(AudioMode::UsbAudio));
  // A preset pressed in ordinary radio mode should not disable future USB playback.
  if (!preferRadio || previous == AudioMode::UsbAudio) {
    s_bypassUsb.store(preferRadio, std::memory_order_release);
  }
  const AudioMode next = updateModeLocked(mask);
  portEXIT_CRITICAL(&s_modeMux);
  return next != previous;
}

AudioMode audioModeActivate(AudioMode mode)
{
  if (mode == AudioMode::Radio) return audioModeCurrent();
  portENTER_CRITICAL(&s_modeMux);
  if (mode == AudioMode::UsbAudio) s_waitForUsb = false;
  const uint32_t activeMask = s_activeMask.load(std::memory_order_relaxed) | modeBit(mode);
  const AudioMode current = updateModeLocked(activeMask);
  portEXIT_CRITICAL(&s_modeMux);
  return current;
}

bool audioModeCanActivate(AudioMode mode)
{
  if (mode == AudioMode::Radio || mode >= AudioMode::Count) return false;
  portENTER_CRITICAL(&s_modeMux);
  const bool allowed = chooseMode(s_activeMask.load(std::memory_order_relaxed) | modeBit(mode)) == mode;
  portEXIT_CRITICAL(&s_modeMux);
  return allowed;
}

uint32_t audioModeTryActivate(AudioMode mode)
{
  if (mode == AudioMode::Radio || mode >= AudioMode::Count) return 0;
  portENTER_CRITICAL(&s_modeMux);
  const uint32_t mask = s_activeMask.load(std::memory_order_relaxed) | modeBit(mode);
  uint32_t generation = 0;
  if (chooseMode(mask) == mode) {
    updateModeLocked(mask);
    s_sessionMode = mode;
    generation = s_generation.load(std::memory_order_relaxed);
  }
  portEXIT_CRITICAL(&s_modeMux);
  return generation;
}

uint32_t audioModeGeneration()
{
  return s_generation.load(std::memory_order_acquire);
}

AudioMode audioModeDeactivate(AudioMode mode)
{
  if (mode == AudioMode::Radio) return audioModeCurrent();
  portENTER_CRITICAL(&s_modeMux);
  const uint32_t activeMask = s_activeMask.load(std::memory_order_relaxed) & ~modeBit(mode);
  const AudioMode current = updateModeLocked(activeMask);
  portEXIT_CRITICAL(&s_modeMux);
  return current;
}

AudioMode audioModeCurrent()
{
  return s_currentMode.load(std::memory_order_acquire);
}

bool audioModeAllows(AudioMode mode)
{
  return audioModeCurrent() == mode;
}

bool audioModeRadioReady()
{
  if (!audioModeAllows(AudioMode::Radio)) return false;
  const uint32_t resumeAtMs = s_radioResumeAtMs.load(std::memory_order_acquire);
  return resumeAtMs == 0 || (int32_t)(millis() - resumeAtMs) >= 0;
}

const char* audioModeName(AudioMode mode)
{
  switch (mode) {
    case AudioMode::Radio: return "radio";
    case AudioMode::AirPlay: return "airplay";
    case AudioMode::Spotify: return "spotify";
    case AudioMode::UsbAudio: return "usb-audio";
    case AudioMode::Sendspin: return "sendspin";
#if ENABLE_MUSE_LMS
    case AudioMode::Lms: return "squeezelite";
#endif
#ifdef MNCAST_BT
    case AudioMode::Bluetooth: return "bluetooth";
#endif
    case AudioMode::Count: return "unknown";
    default: return "unknown";
  }
}

#ifdef ARDUINO
#include "MuseTransition.h"
#endif
void museLeaveSource(AudioMode expected) {
#ifdef ARDUINO
  if (!MuseMix::enabled || MuseMix::tone || audioModeCurrent()!=expected ||
      MuseMix::lastSource!=int(expected) || millis()-MuseMix::lastProgram.load()>80) return;
  int idle=-1;
  if (!MuseMix::leaving.compare_exchange_strong(idle,int(expected))) return;
  delay(52);
  MuseMix::leaving=-1;
#else
  (void)expected;
#endif
}
