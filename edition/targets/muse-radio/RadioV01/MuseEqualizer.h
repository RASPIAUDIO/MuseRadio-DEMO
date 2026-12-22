#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

inline constexpr std::array<unsigned, 10> museEqCenters{31, 62, 125, 250, 500, 1000, 2000, 4000, 8000, 16000};

struct MuseEqualizerSettings {
  std::array<int8_t, museEqCenters.size()> bands{};
  uint8_t enabled = 0;
  uint8_t loudness = 0;
};

inline constexpr MuseEqualizerSettings museBalanced{{0,0,0,-1,1,0,-3,0,3,0},1,0};

inline bool museIsBalanced(const MuseEqualizerSettings& value) {
  return value.enabled == 1 && !value.loudness && value.bands == museBalanced.bands;
}

// A saved bypass from B45 onward must survive upgrades. Older firmware
// did not distinguish a stock all-zero record from a deliberate reset.
inline MuseEqualizerSettings museStartupEq(const MuseEqualizerSettings& saved, bool explicitChoice) {
  const bool stock = !saved.enabled && !saved.loudness && saved.bands == MuseEqualizerSettings{}.bands;
  return !explicitChoice && stock ? museBalanced : saved;
}

void museEqualizerSpeakerRoute(bool speaker);
bool museEqualizerTrimRequested();

class MuseEqualizer {
 public:
  void configure(const MuseEqualizerSettings& settings, uint32_t rate, uint8_t volume);
  void reset();
  void process(int32_t* stereo, size_t frames);

 private:
  struct Step {
    float z1 = 0;
    float z2 = 0;
  };
  struct Bell {
    float g, gPlusK, a1, mix;
    size_t index;
  };
  std::array<Bell, museEqCenters.size()> active{};
  std::array<std::array<Step, museEqCenters.size()>, 2> memory{};
  size_t count = 0;
  float preamp = 1;
};

void museEqualizerLoad();
MuseEqualizerSettings museEqualizerSettings();
bool museEqualizerSave(const MuseEqualizerSettings& settings);
void museEqualizerSetVolume(uint8_t percent);
