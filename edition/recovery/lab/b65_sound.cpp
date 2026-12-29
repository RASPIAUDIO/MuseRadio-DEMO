// Host test for the actual stereo renderer and local end-of-speech detector.
#include "MuseWakeSound.h"
#include "WakePolicy.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>

static void check(unsigned rate) {
  MuseHA::WakeSound cue;
  const size_t count=rate/10;
  std::vector<int32_t> stereo(count*2,123);
  for (size_t i=0;i<count;) {
    const size_t n=std::min(count-i,i%2 ? size_t(256) : size_t(117));
    cue.render(rate,stereo.data()+i*2,n);
    i+=n;
  }
  unsigned crossings=0;
  int32_t peak=0;
  for (size_t i=0;i<count;i++) {
    const int32_t s=stereo[i*2];
    assert(s==stereo[i*2+1]);
    peak=std::max(peak,std::abs(s));
    if (i && s>0 && stereo[i*2-2]<=0) ++crossings;
    if (!i || i>=rate*53/1000) assert(!s);
  }
  assert(peak>1950*65536 && peak<=2048*65536);
  assert(crossings==52);
}

// Inject a loud copy of the cue into the mic. It must not be sent as a
// command or mask a short quiet signal that overlaps it. Shift the echo
// in 1 ms steps to straddle different 10 ms mic block boundaries.
static void capture(int delayMs,bool speak) {
  MuseHA::WakeSound cue;
  int32_t stereo[960*2];
  cue.render(16000,stereo,960);
  int16_t block[160];
  MuseWake::Endpoint endpoint;
  for(unsigned n=0;n<400;++n) {
    for (int i=0;i<160;++i) {
      const int j=int(n)*160+i-delayMs*16;
      block[i]=(j>=0 && j<960) ? int16_t(stereo[j*2]/65536) : 0;
    }
    if (speak && n>=13 && n<23) {
      for (int i=0;i<160;++i) block[i]+=(i/20)%2 ? 80 : -80; // quiet 400 Hz, distinct from cue
    }
    const auto decision=endpoint.update(block,!endpoint.started && cue.echo(block,endpoint.frames));
    if (decision==MuseWake::Endpoint::More) continue;
    assert(decision==(speak ? MuseWake::Endpoint::Send : MuseWake::Endpoint::Drop));
    return;
  }
  assert(false);
}

int main() {
  for (unsigned rate : {8000,16000,22050,24000,32000,44100,48000,88200,96000,192000}) check(rate);
  for(int delay=0;delay<=300;++delay) {
    capture(delay,false);
    capture(delay,true);
  }
  puts("PASS ready tone, stereo, envelope, duration, silence and quiet speech");
}
