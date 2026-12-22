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

inline constexpr MuseEqualizerSettings museWarm{{0,0,0,1,1,0,-3,-1,1,0},1,0};
inline constexpr MuseEqualizerSettings museSpeech{{0,0,-2,-3,0,1,1,1,1,0},1,0};
inline constexpr MuseEqualizerSettings museFlat{};

inline bool operator==(const MuseEqualizerSettings& a, const MuseEqualizerSettings& b) {
  return a.enabled == b.enabled && a.loudness == b.loudness && a.bands == b.bands;
}

enum class MuseProfile : uint8_t { Balanced, Warm, Speech, Flat, Custom };

// Derive the label from the active DSP settings, including edits over Wi-Fi/USB.
// Bypass is flat even if the disabled sliders still hold a previous curve.
inline MuseProfile museProfile(const MuseEqualizerSettings& v) {
  if (v == museBalanced) return MuseProfile::Balanced;
  if (v == museWarm) return MuseProfile::Warm;
  if (v == museSpeech) return MuseProfile::Speech;
  if (!v.loudness && (!v.enabled || v.bands == museFlat.bands)) return MuseProfile::Flat;
  return MuseProfile::Custom;
}

inline bool museIsBalanced(const MuseEqualizerSettings& value) {
  return value == museBalanced;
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
  // The built-in speaker consumes (L+R)/2. Keep the jack and callers
  // without a confirmed speaker route stereo by default.
  void process(int32_t* stereo, size_t frames, bool monoSpeaker = false);

 private:
  template<bool Mono>
  void processChannels(int32_t* stereo, size_t frames);
  bool wasMono = false;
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
MuseEqualizerSettings museEqualizerCustom();
void museEqualizerPreview(const MuseEqualizerSettings& settings);
bool museEqualizerSave(const MuseEqualizerSettings& settings);
void museEqualizerSetVolume(uint8_t percent);
