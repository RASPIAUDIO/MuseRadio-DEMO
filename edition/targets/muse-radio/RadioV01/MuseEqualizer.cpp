#if ENABLE_MUSE_NETWORK_AUDIO || defined(MUSE_EQ_HOST_TEST)

#include "MuseEqualizer.h"
#include "MuseTransition.h"
#if defined(ARDUINO_ARCH_ESP32) && !defined(MUSE_WROVER)
#include "MuseSpeaker.h"
#if ENABLE_MUSE_LMS
#include "MuseGroup.h"
#include <Audio.h>
extern Audio audio;
#endif
#include <cstring>
#endif

#include <algorithm>
#include <cmath>

static bool supportsEqRate(uint32_t rate) {
#if ENABLE_MUSE_LMS
  if (rate == 88200 || rate == 96000) return true;
#endif
  return rate == 44100 || rate == 48000;
}

void MuseEqualizer::configure(const MuseEqualizerSettings& settings, uint32_t rate, uint8_t volume) {
  count = 0;
  if (!supportsEqRate(rate)) return;
  constexpr float pi = 3.14159265358979f;
  constexpr float loudnessCurve[] = {6, 5, 4, 2, 1, 0, 0, 0, 1, 2};
  const float loudness = settings.loudness ? std::max(0.f, (60.f - volume) / 60.f) : 0.f;
  std::array<float, museEqCenters.size()> damping{};
  bool hasBoost = false;
  for (size_t i = 0; i < museEqCenters.size(); ++i) {
    const float gain = (settings.enabled ? settings.bands[i] : 0) + loudness * loudnessCurve[i];
    if (gain == 0) {
      for (auto& channel : memory) channel[i] = {};
      continue;
    }
    const float a = std::pow(10.f, gain / 40.f);
    const float g = std::tan(pi * museEqCenters[i] / rate);
    const float k = 1.f / (1.41421356f * a);
    // Same trapezoidal bell as the S31's PCM32 filter. Its state remains
    // numerically stable even at the lowest octave.
    damping[count] = k;
    active[count++] = {g, g + k, 1.f / (1.f + g * (g + k)), k * (a * a - 1.f), i};
    hasBoost |= gain > 0;
  }
  // Reserve headroom for the combined EQ response, sampled four times per octave.
  // Summing every slider's boost would attenuate unrelated octaves as well.
  float peak = 1.f;
  if (hasBoost) {
    for (float hz = 26.f; hz < rate * 0.49f; hz *= 1.189207115f) {
      const float warped = std::tan(pi * hz / rate);
      float response = 1.f;
      for (size_t i = 0; i < count; ++i) {
        const auto& bell = active[i];
        const float ratio = warped / bell.g;
        const float real = 1.f - ratio * ratio;
        const float inputPole = damping[i] * ratio;
        const float outputPole = (damping[i] + bell.mix) * ratio;
        response *= (real * real + outputPole * outputPole) /
                    (real * real + inputPole * inputPole);
      }
      peak = std::max(peak, response);
    }
  }
  preamp = peak > 1.f ? 0.98f / std::sqrt(peak) : 1.f;
}

void MuseEqualizer::reset() {
  memory = {};
}

void MuseEqualizer::process(int32_t* stereo, size_t frames, bool monoSpeaker) {
  if (!count || !frames) return;  // A bypassed buffer stays bit-exact.
  if (monoSpeaker != wasMono) {
    reset();  // Do not seed the jack with mono history, or vice versa.
    wasMono = monoSpeaker;
  }
  if (monoSpeaker) processChannels<true>(stereo, frames);
  else processChannels<false>(stereo, frames);
}

template<bool Mono>
void MuseEqualizer::processChannels(int32_t* stereo, size_t frames) {
  constexpr float scale = 2147483648.f;
  const float gain = preamp / scale;
  for (size_t channel = 0; channel < (Mono ? 1u : 2u); ++channel) {
    for (size_t frame = 0; frame < frames; ++frame) {
      auto& sample = stereo[2 * frame + channel];
      // Identical linear filters commute with averaging. Widen before
      // adding so neither full-scale nor anti-phase material can wrap.
      const int32_t input = Mono
          ? int32_t((int64_t(sample) + stereo[2 * frame + 1]) >> 1)
          : sample;
      float value = input * gain;
      for (size_t i = 0; i < count; ++i) {
        const auto& bell = active[i];
        auto& step = memory[channel][bell.index];
        const float hp = (value - bell.gPlusK * step.z1 - step.z2) * bell.a1;
        const float bp = bell.g * hp + step.z1;
        step.z1 += 2.f * bell.g * hp;
        step.z2 += 2.f * bell.g * bp;
        value += bell.mix * bp;
      }
      sample = value >= 1.f ? INT32_MAX : value <= -1.f ? INT32_MIN : static_cast<int32_t>(value * scale);
      // The ES8388 still receives two slots, with the original phase
      // inversion and volume handled by the codec downstream.
      if (Mono) stereo[2 * frame + 1] = sample;
    }
  }
}

#if !defined(MUSE_EQ_HOST_TEST) && !defined(MUSE_WROVER)
#include "AudioModeController.h"
#if ENABLE_MUSE_LMS
#include "MuseHA.h"
#include "MuseCalibration.h"
#endif
#include <atomic>
#include <mutex>
#include "nvs.h"

namespace {
std::mutex mutex;
MuseEqualizer filter;
MuseEqualizerSettings settings, lastCustom;
std::atomic<uint8_t> volume{100};
std::atomic<bool> enabled{false};
std::atomic<bool> balanced{false}, speakerRoute{false}, rateOk{false};
bool dirty = true;

bool valid(const MuseEqualizerSettings& value) {
  return value.enabled <= 1 && value.loudness <= 1 &&
         std::all_of(value.bands.begin(), value.bands.end(), [](int gain) { return gain >= -12 && gain <= 12; });
}

void set(const MuseEqualizerSettings& value) {
  std::lock_guard<std::mutex> lock(mutex);
  if (settings == value) return;  // Saving the live preview must not reset the running filter.
  settings = value;
  dirty = true;
  balanced.store(museIsBalanced(settings));
  enabled.store(settings.enabled || settings.loudness);
}
}

void museEqualizerSpeakerRoute(bool speaker) {
  speakerRoute.store(speaker);
}

bool museEqualizerTrimRequested() {
  return balanced.load() && speakerRoute.load() && rateOk.load();
}

void museEqualizerLoad() {
#if ENABLE_MUSE_LMS
  MuseRoom::load();
#endif
  set(museBalanced);
  nvs_handle_t config;
  if (nvs_open("muse_audio", NVS_READONLY, &config) != ESP_OK) return;
  MuseEqualizerSettings value{};
  size_t size = sizeof(value);
  const auto status = nvs_get_blob(config, "dsp_v1", &value, &size);
  uint8_t chosen = 0;
  nvs_get_u8(config, "dsp_user", &chosen);
  MuseEqualizerSettings custom{};
  size_t bytes = sizeof(custom);
  const auto customStatus = nvs_get_blob(config, "dsp_custom", &custom, &bytes);
  nvs_close(config);
  if (status == ESP_OK && size == sizeof(value) && valid(value))
    set(museStartupEq(value, chosen != 0));
  std::lock_guard<std::mutex> lock(mutex);
  // A B45 installation can already have an edited curve but no custom slot.
  if (museProfile(settings) == MuseProfile::Custom) lastCustom = settings;
  else if (customStatus == ESP_OK && bytes == sizeof(custom) && valid(custom)) lastCustom = custom;
  else lastCustom = museFlat;
}

MuseEqualizerSettings museEqualizerSettings() {
  std::lock_guard<std::mutex> lock(mutex);
  return settings;
}

MuseEqualizerSettings museEqualizerCustom() {
  std::lock_guard<std::mutex> lock(mutex);
  return lastCustom;
}

void museEqualizerPreview(const MuseEqualizerSettings& value) {
  if (valid(value)) set(value);
}

bool museEqualizerSave(const MuseEqualizerSettings& value) {
  if (!valid(value)) return false;
  nvs_handle_t config;
  if (nvs_open("muse_audio", NVS_READWRITE, &config) != ESP_OK) return false;
  const auto custom = museProfile(value) == MuseProfile::Custom ? value : museEqualizerCustom();
  const bool saved = (museProfile(custom) != MuseProfile::Custom ||
                      nvs_set_blob(config, "dsp_custom", &custom, sizeof(custom)) == ESP_OK) &&
                     nvs_set_blob(config, "dsp_v1", &value, sizeof(value)) == ESP_OK &&
                     nvs_set_u8(config, "dsp_user", 1) == ESP_OK && nvs_commit(config) == ESP_OK;
  nvs_close(config);
  if (saved) {
    set(value);
    std::lock_guard<std::mutex> lock(mutex);
    lastCustom = custom;
  }
  return saved;
}

void museEqualizerSetVolume(uint8_t percent) {
  volume.store(std::min<uint8_t>(percent, 100));
}

static void equalizeProgram(uint8_t source, uint32_t rate, int32_t* pcm, size_t frames) {
  const bool supported = supportsEqRate(rate);
  if (rateOk.load() != supported) rateOk.store(supported);
  if (!enabled.load()) return;
  std::lock_guard<std::mutex> lock(mutex);
  static uint32_t previousRate = 0;
  static uint32_t previousGeneration = 0;
  static uint8_t previousVolume = 100;
  const auto generation = audioModeGeneration();
  if (!audioModeAllows(static_cast<AudioMode>(source))) return;
  const bool monoSpeaker = speakerRoute.load();
#if ENABLE_MUSE_LMS
  // Keep the user's EQ, Balanced analog compensation and headroom intact.
  // Apply only cuts, only on the built-in speaker. Flat remains a bypass.
  static MuseEqualizer placement;
  static int previousTrim = 0;
  const auto trim = monoSpeaker ? MuseRoom::effective() : MuseRoom::Trim{};
  if (!supported || previousTrim!=trim.packed() || dirty || rate!=previousRate || generation!=previousGeneration) {
    placement.reset();
    previousTrim=trim.packed();
    if(trim.on() && supported) {
      auto curve=museFlat;
      curve.enabled=1;
      curve.bands[3]=-int(trim.low);
      curve.bands[4]=-int(trim.mid);
      placement.configure(curve,rate,100);
    }
  }
#endif
  if (!supported || (balanced.load() && !monoSpeaker)) {
    dirty = true;
    return;
  }
  const uint8_t level = settings.loudness ? volume.load() : 100;
  if (dirty || rate != previousRate || generation != previousGeneration) {
    filter.reset();
    dirty = true;
  }
  if (dirty || level != previousVolume) {
    filter.configure(settings, rate, level);
    previousRate = rate;
    previousGeneration = generation;
    previousVolume = level;
    dirty = false;
  }
  filter.process(pcm, frames, monoSpeaker);
#if ENABLE_MUSE_LMS
  if(trim.on()) placement.process(pcm,frames,true);
#endif
}

void museAudioProcessOutput(uint8_t source, uint32_t rate, int32_t* pcm, size_t frames) {
  // Keep the program EQ running under announcements, including its headroom.
#if ENABLE_MUSE_LMS && defined(ARDUINO_ARCH_ESP32)
  MuseGroup::process(source,rate,pcm,frames,audio.rawPcmDmaFrames()-DMA_FRAME_NUM);
#endif
  equalizeProgram(source, rate, pcm, frames);
#if ENABLE_MUSE_LMS
  static MuseMix::Envelope envelope;
  const uint32_t now=millis();
  MuseMix::lastProgram=now;
  MuseMix::lastSource=source;
  if (MuseMix::tone.load()) {
    MuseMix::bell(rate,pcm,frames);
    return;
  }
  if (MuseRoom::render(rate,pcm,frames)) return;
  if (!source) {
    for(size_t j=0;j<frames*2;j+=8) {
      if(pcm[j]>65536 || pcm[j]<-65536 || pcm[j+1]>65536 || pcm[j+1]<-65536) {
        MuseMix::lastRadioSignal=now;
        break;
      }
    }
  }
  envelope.process(source,rate,pcm,frames,MuseMix::enabled.load(),MuseMix::leaving.load()==source);
  MuseHA::render(rate, pcm, frames);
#endif
#if defined(ARDUINO_ARCH_ESP32)
  // During the Class D wake interval an experimental mode can briefly
  // have full gain. Keep decoding and the sample clock running silently.
  if (MuseSpeaker::settling()) std::memset(pcm,0,frames*2*sizeof(*pcm));
#endif
}
#endif
#endif
