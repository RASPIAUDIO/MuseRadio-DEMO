#include "AudioPlaybackMonitor.h"
#if ENABLE_MUSE_LMS && !defined(MUSE_WROVER)
#include "MuseWake.h"
#endif

#include "freertos/FreeRTOS.h"

namespace {
constexpr uint32_t DISPLAY_HOLD_MS = 850;
#if __has_include("MusePanel.h")
// The consumer frees a single slot at 15 Hz. Allow for block boundaries.
constexpr uint32_t CAPTURE_INTERVAL_MS = 30;
#else
constexpr uint32_t CAPTURE_INTERVAL_MS = 100;
#endif
constexpr size_t SOURCE_COUNT = static_cast<size_t>(AudioMode::Count);

struct SourceStatus {
  const char* codec;
  uint32_t inputRate;
  uint32_t outputRate;
  uint32_t shortWrites;
  uint32_t lastPcmAt;
  bool hasPcm;
  bool shortWrite;
};

portMUX_TYPE monitorMux = portMUX_INITIALIZER_UNLOCKED;
SourceStatus sources[SOURCE_COUNT] = {};
bool captureEnabled = false;
AudioMode captureSource = AudioMode::Radio;
uint32_t captureStartedAt = 0;
uint32_t captureRate = 0;
size_t captureCount = AUDIO_SPECTRUM_SAMPLES;
bool captureReady = false;
int16_t capturedPcm[AUDIO_SPECTRUM_SAMPLES][2];
}

void museAudioWriteObserved(uint8_t source, const char* codec, uint32_t inputRate,
                            uint32_t outputRate, const int32_t* pcm, size_t frames,
                            bool incomplete) {
  const AudioMode mode = static_cast<AudioMode>(source);
  if (source >= SOURCE_COUNT || !audioModeAllows(mode)) return;
#if ENABLE_MUSE_LMS && !defined(MUSE_WROVER)
  MuseWake::reference(source,outputRate,pcm,frames);
#endif

  const uint32_t now = millis();
  portENTER_CRITICAL(&monitorMux);
  auto& state = sources[source];
  if (incomplete && !state.shortWrite) ++state.shortWrites;
  state.shortWrite = incomplete;
  if (frames) {
    state.codec = codec;
    state.inputRate = inputRate;
    state.outputRate = outputRate;
    state.lastPcmAt = now;
    state.hasPcm = true;
  }

  if (frames && captureEnabled) {
    const bool newFormat = captureRate != outputRate || captureSource != mode;
    if (newFormat || (captureCount == AUDIO_SPECTRUM_SAMPLES && !captureReady &&
                      now - captureStartedAt >= CAPTURE_INTERVAL_MS)) {
      captureSource = mode;
      captureRate = outputRate;
      captureStartedAt = now;
      captureCount = 0;
      captureReady = false;
    }
    for (size_t frame = 0; frame < frames && captureCount < AUDIO_SPECTRUM_SAMPLES; ++frame) {
      const int32_t left = pcm[2 * frame] >> 16;
      const int32_t right = pcm[2 * frame + 1] >> 16;
      capturedPcm[captureCount][0]=left;
      capturedPcm[captureCount++][1]=right;
      captureReady = captureCount == AUDIO_SPECTRUM_SAMPLES;
    }
  }
  portEXIT_CRITICAL(&monitorMux);
}

#if ENABLE_MUSE_LMS
uint32_t museRadioLastWriteMs() {
  portENTER_CRITICAL(&monitorMux);
  const auto stamp = sources[static_cast<size_t>(AudioMode::Radio)].lastPcmAt;
  portEXIT_CRITICAL(&monitorMux);
  return stamp;
}
#endif

AudioPlaybackSnapshot audioPlaybackSnapshot(AudioMode mode, uint32_t now) {
  const size_t index = static_cast<size_t>(mode);
  if (index >= SOURCE_COUNT) return {};
  portENTER_CRITICAL(&monitorMux);
  const auto status = sources[index];
  portEXIT_CRITICAL(&monitorMux);
  // A new block may arrive between the caller sampling millis() and this snapshot.
  // Distinguish that small race from an old stamp, including across millis() wrap.
  const uint32_t age = now - status.lastPcmAt;
  const bool receiving = status.hasPcm &&
      (age <= DISPLAY_HOLD_MS || status.lastPcmAt - now <= 10u);
  return {receiving ? status.codec : nullptr, receiving ? status.inputRate : 0,
          receiving ? status.outputRate : 0, status.shortWrites, receiving};
}

void audioPlaybackWatchSpectrum(bool enabled) {
  portENTER_CRITICAL(&monitorMux);
  if (captureEnabled != enabled) {
    captureEnabled = enabled;
    captureRate = 0;
    captureCount = AUDIO_SPECTRUM_SAMPLES;
    captureReady = false;
  }
  portEXIT_CRITICAL(&monitorMux);
}

uint32_t audioPlaybackReadSpectrum(AudioMode mode, float* fftInput) {
  int16_t samples[AUDIO_SPECTRUM_SAMPLES];
  portENTER_CRITICAL(&monitorMux);
  const uint32_t rate = captureReady && mode == captureSource ? captureRate : 0;
  if (rate) {
    for (size_t i = 0; i < AUDIO_SPECTRUM_SAMPLES; ++i) samples[i] = (int32_t(capturedPcm[i][0])+capturedPcm[i][1])/2;
    captureReady = false;
  }
  portEXIT_CRITICAL(&monitorMux);
  if (rate) {
    for (size_t i = 0; i < AUDIO_SPECTRUM_SAMPLES; ++i) {
      fftInput[2 * i] = samples[i] / 32768.0f;
      fftInput[2 * i + 1] = 0;
    }
  }
  return rate;
}

#include <cmath>
bool audioPlaybackReadVu(AudioMode mode, float& level) {
  int16_t block[AUDIO_SPECTRUM_SAMPLES][2];
  portENTER_CRITICAL(&monitorMux);
  const bool ready=captureReady && mode==captureSource;
  if (ready) {
    for(size_t i=0;i<AUDIO_SPECTRUM_SAMPLES;i++) {
      block[i][0]=capturedPcm[i][0];
      block[i][1]=capturedPcm[i][1];
    }
    captureReady=false;
  }
  portEXIT_CRITICAL(&monitorMux);
  if (!ready) return false;
  // Combine power before converting to dB. Opposite phases must not cancel.
  float power=0;
  for (const auto& sample:block) {
    const float left=sample[0]/32768.f, right=sample[1]/32768.f;
    power+=left*left+right*right;
  }
  const float db=10*log10f(power/(2*AUDIO_SPECTRUM_SAMPLES)+1e-10f);
  level=fminf(1.f,fmaxf(0.f,(db+42.f)/39.f));
  return true;
}
