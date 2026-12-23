#pragma once
#include <stddef.h>
#include <stdint.h>

// Screen policy only. The transport, mixer, clock and sleep timer own audio.
namespace MuseIdle {
enum Mode { Inactivity, Playback, Always, ModeCount };
constexpr uint32_t delayMs = 30000;

// USB hosts can keep the endpoint open and send zeroes, even indefinitely.
// Detect content on either channel before applying local volume / mute.
// Tolerate 16-bit dither around zero. Never retain any audio here.
inline bool hasSignal(const int16_t* samples, size_t count) {
  for (size_t i = 0; i < count; ++i)
    if (samples[i] > 2 || samples[i] < -2) return true;
  return false;
}

enum Decision { Keep, Wake, Dim };
struct Policy {
  bool sleeping = false;
  uint32_t lastBusy = 0;

  Decision tick(int mode, uint32_t now, uint32_t sinceInput, unsigned timeoutSeconds,
                bool playing, bool protectedView, bool forced, bool lit) {
    // Sleep mutes the radio without necessarily stopping the decoder.
    // Wait for input or a genuine stop/resume before waking from that mute.
    if (forced) {
      sleeping = playing;
      return Dim;
    }
    if (lit || !playing || protectedView) sleeping = false;
    if (protectedView) {
      lastBusy = now;
      return Wake;
    }
    if (mode == Always) return Keep;
    if (mode == Playback) {
      if (playing) {
        lastBusy = now;
        return sleeping ? Keep : Wake;
      }
      return sinceInput >= delayMs && now - lastBusy >= delayMs ? Dim : Keep;
    }
    return timeoutSeconds && sinceInput >= timeoutSeconds * 1000u ? Dim : Keep;
  }
};
}
