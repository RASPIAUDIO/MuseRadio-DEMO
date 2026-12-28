#pragma once

#include <stddef.h>
#include <stdint.h>

#include "AudioModeController.h"

#if ENABLE_MUSE_LMS
uint32_t museRadioGaps();
#ifdef MNCAST_BT
uint32_t museBtTxMissed();
#endif
uint32_t museRadioMissedBuffers();
uint32_t museRadioFillBytes();
uint32_t museRadioLongestIntervalMs();
uint32_t museRadioLastWriteMs();
#endif

struct AudioPlaybackSnapshot {
  const char* codec;
  uint32_t inputRate;
  uint32_t outputRate;
  uint32_t shortWrites;
  bool receivingPcm;
};

constexpr size_t AUDIO_SPECTRUM_SAMPLES = 256;

AudioPlaybackSnapshot audioPlaybackSnapshot(AudioMode mode, uint32_t now);
void audioPlaybackWatchSpectrum(bool enabled);
uint32_t audioPlaybackReadSpectrum(AudioMode mode, float* fftInput);

void museAudioWriteObserved(uint8_t source, const char* codec, uint32_t inputRate,
                            uint32_t outputRate, const int32_t* pcm, size_t frames,
                            bool incomplete);

bool audioPlaybackReadVu(AudioMode mode, float& level);
