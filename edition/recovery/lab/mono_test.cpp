// Compare the B47 mono speaker path with filtering L and R then averaging.
// Build with -DMUSE_EQ_HOST_TEST -DENABLE_MUSE_LMS=1 and MuseEqualizer.cpp.
#include "MuseEqualizer.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <random>
#include <vector>

using Samples = std::vector<int32_t>;
constexpr size_t frames = 32768;

int main() {
  std::mt19937 rng(4711);
  Samples x(2 * frames);
  for (auto& sample : x) sample = static_cast<int32_t>(rng()) / 4;
  auto loud = museWarm;
  loud.loudness = 1;
  for (unsigned rate : {44100, 48000, 88200, 96000}) {
    double worst = 0;
    for (auto setting : {museBalanced, museWarm, museSpeech, loud}) {
      MuseEqualizer stereo, mono;
      stereo.configure(setting, rate, 36);
      mono.configure(setting, rate, 36);
      Samples ref = x, y = x;
      stereo.process(ref.data(), frames);
      for (size_t pos=0; pos<frames; pos+=257)
        mono.process(y.data()+2*pos, std::min(frames-pos, size_t(257)), true);
      double error = 0;
      for (size_t k=0; k<x.size(); k+=2) {
        assert(y[k] == y[k+1]);
        const double delta = (y[k] - (double(ref[k])+ref[k+1])/2) / 2147483648.;
        error += delta*delta;
      }
      worst = std::max(worst, std::sqrt(error/frames));
      // Mono history must not leak into either headphone channel.
      Samples headphones = x;
      mono.process(headphones.data(), frames, false);
      assert(headphones == ref);
      Samples roundtrip = x;
      mono.process(roundtrip.data(), frames, true);
      assert(roundtrip == y);
      Samples anti = x;
      for (size_t i=0; i<anti.size(); i+=2) anti[i+1] = -anti[i];
      mono.reset();
      mono.process(anti.data(), frames, true);
      assert(anti == Samples(2*frames));
      Samples left = x;
      for (size_t i=1; i<left.size(); i+=2) left[i]=0;
      mono.process(left.data(), frames, false);
      for (size_t i=1; i<left.size(); i+=2) assert(left[i]==0);
      // Equal input in both slots, including the integer limits, must
      // behave identically to the original two-channel processing.
      Samples dual = {INT32_MIN,INT32_MIN,INT32_MAX,INT32_MAX,0,0,1,1};
      Samples single = dual;
      mono.reset();
      stereo.reset();
      mono.process(single.data(), single.size()/2, true);
      stereo.process(dual.data(), dual.size()/2, false);
      assert(single==dual);
    }
    MuseEqualizer bypass;
    for (bool speaker : {false,true}) {
      Samples unchanged = x;
      bypass.configure(museFlat,rate,36);
      bypass.process(unchanged.data(), frames, speaker);
      assert(unchanged == x);
    }
    std::printf("PASS %u Hz mono and jack, worst RMS delta %.1f dBFS\n", rate, 20*std::log10(worst));
    assert(worst < 1e-5);
  }
}
