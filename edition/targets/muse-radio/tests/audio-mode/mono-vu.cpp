// Host test for the production audio observer and mono display tap.
#include "AudioPlaybackMonitor.h"
#include <cassert>
#include <cmath>
#include <cstdio>

uint32_t clockMs=0;
bool audioModeAllows(AudioMode) { return true; }

static float measure(int32_t left,int32_t right) {
  clockMs+=101;
  int32_t pcm[2*AUDIO_SPECTRUM_SAMPLES];
  for (size_t i=0;i<AUDIO_SPECTRUM_SAMPLES;i++) {
    pcm[2*i]=left;
    pcm[2*i+1]=right;
  }
  museAudioWriteObserved(0,"PCM",48000,48000,pcm,AUDIO_SPECTRUM_SAMPLES,false);
  float level=0;
  assert(!audioPlaybackReadVu(AudioMode::UsbAudio,level));
  assert(audioPlaybackReadVu(AudioMode::Radio,level));
  assert(!audioPlaybackReadVu(AudioMode::Radio,level));
  for (size_t i=0;i<AUDIO_SPECTRUM_SAMPLES;i++) {
    assert(pcm[2*i]==left && pcm[2*i+1]==right);
  }
  return level;
}

int main() {
  audioPlaybackWatchSpectrum(true);
  constexpr int32_t amp=1<<29;
  assert(measure(0,0)==0);
  assert(measure(INT32_MIN,INT32_MIN)==1);
  const float both=measure(amp,amp),one=measure(amp,0);
  assert(both>0 && both<1 && one>0);
  assert(both==measure(amp,-amp));
  assert(one==measure(0,amp));
  assert(std::fabs((both-one)*39-3.0103f)<0.001f);
  std::puts("PASS mono VU: silence, full scale, L/R, phase, stereo PCM and source isolation");
}
