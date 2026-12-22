#pragma once
#include <stdint.h>

namespace MuseVolume {
constexpr int maximum = 100;
constexpr int oldMaximum = 31;
constexpr int fineLimit = 94;
constexpr int maxAnalog = 33; // Same ES8388 output limit as on r34.
constexpr int minAnalog = 3;

// Soft takeover for network controllers. A stored remote level cannot
// raise the output at handover. The knob remains usable even if a sender
// keeps reporting the same level. Catch up when the slider reaches the
// current level, then follow explicit changes on the normal 0..100 scale.
class ReceiverLevel {
 public:
  void begin(int localVolume) {
    limit = localVolume;
    last = -1;
    tracking = false;
  }

  int apply(int current, int requested, bool muted) {
    if (muted || requested <= 0) {
      if (current > 0) limit = current;
      last = -1;
      tracking = false;
      return 0;
    }
    if (requested > maximum) requested = maximum;
    if (requested == last) return current;
    if (last >= 0 && current != applied) {
      limit = current;
      tracking = false;
    }
    last = requested;
    if (requested <= limit) tracking = true;
    applied = tracking ? requested : limit;
    return applied;
  }

 private:
  int limit = 0, last = -1, applied = 0;
  bool tracking = false;
};

struct Gain {
  uint8_t analog;       // Output registers 46..49, 1.5 dB per step
  uint8_t attenuation;  // DAC registers 26/27, 0.5 dB per step
  bool muted;
};

// Upper six clicks keep the old spacing. Every old nonzero level maps
// exactly onto this curve, including the first one (now level 22).
constexpr int fromLegacy(int old) {
  return old <= 0 ? 0 : old >= oldMaximum ? maximum :
         old >= 25 ? fineLimit + old - 25 : fineLimit - 3 * (25 - old);
}

constexpr int halfDbFromMax(int level) {
  return level >= fineLimit ? 3 * (maximum - level) :
         3 * (maximum - fineLimit) + fineLimit - level;
}

// Reduce existing codec attenuation after the PCM filter. The measured
// 3.77 dB insertion loss rounds to eight 0.5 dB steps. Give the steps
// back over the last six clicks, keeping the previous ceiling and mute.
constexpr int deskTrim(int level) {
  return level <= 0 || level >= maximum ? 0 :
         level <= fineLimit ? 8 : 8 * (maximum - level) / (maximum - fineLimit);
}

constexpr Gain gain(int level, bool balancedSpeaker = false) {
  if (level <= 0) return {0, 0, true};
  const int loss = halfDbFromMax(level > maximum ? maximum : level) -
                   (balancedSpeaker ? deskTrim(level) : 0);
  const int coarse = loss / 3 > maxAnalog - minAnalog ? maxAnalog - minAnalog : loss / 3;
  return {static_cast<uint8_t>(maxAnalog - coarse),
          static_cast<uint8_t>(loss - 3 * coarse), false};
}

// Keep the existing loudness compensation at the same physical gain.
constexpr uint8_t loudnessPercent(int level) {
  if (level <= 0) return 0;
  if (level >= maximum) return 100;
  const int scaled = oldMaximum * 3 - halfDbFromMax(level);
  return scaled <= 0 ? 0 : static_cast<uint8_t>(scaled * 100 / (oldMaximum * 3));
}
} // namespace MuseVolume
