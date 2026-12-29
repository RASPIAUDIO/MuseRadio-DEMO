#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace MuseHA {
// One soft 1 kHz listening cue. Time in Q20 milliseconds keeps the same
// pitch and duration across clock changes. No files, heap or timer task.
struct WakeSound {
  static constexpr uint32_t ms=1u<<20, length=52*ms;
  uint32_t time=0;
  // A delayed speaker echo can arrive after the 120 ms speech guard.
  // Test just the 1 kHz bin of a 10 ms / 16 kHz mic block. A tone must
  // account for >75% of AC energy to be ignored for onset detection.
  // Never gate the PCM sent to Assist, including speech over the cue.
  bool echo(const int16_t* block,unsigned elapsedBlocks) const {
    if (!time || elapsedBlocks>=40) return false;
    static constexpr int8_t sine[]={0,24,45,59,64,59,45,24,0,-24,-45,-59,-64,-59,-45,-24};
    int32_t i=0,q=0,sum=0;
    int64_t energy=0;
    for (unsigned n=0;n<160;++n) {
      const int32_t x=block[n];
      i+=x*sine[n&15];
      q+=x*sine[(n+4)&15];
      sum+=x;
      energy+=x*x;
    }
    // Scale = (3/4) * 64^2 / 2. Subtract the DC component.
    return int64_t(i)*i+int64_t(q)*q > 1536*(160*energy-int64_t(sum)*sum);
  }
  void render(uint32_t rate,int32_t* stereo,size_t frames) {
    static constexpr int16_t wave[]={
      0,400,784,1138,1448,1703,1892,2009,2048,2009,1892,1703,1448,1138,784,400,
      0,-400,-784,-1138,-1448,-1703,-1892,-2009,-2048,-2009,-1892,-1703,-1448,-1138,-784,-400
    };
    const uint32_t step=(1000*ms+rate/2)/rate;
    while (frames && time<length) {
      const unsigned index=(time>>15)&31, fract=(time>>7)&255;
      const int32_t sample=wave[index]+(wave[(index+1)&31]-wave[index])*int(fract)/256;
      // Eight milliseconds at each end. Peak 2048/32768 (-24 dBFS).
      const uint32_t edge=time<length-time ? time : length-time;
      const int32_t gain=edge<8*ms ? int32_t(edge>>7) : 65536;
      stereo[0]=stereo[1]=sample*gain;
      stereo+=2;
      --frames;
      time+=step;
    }
    if (frames) std::memset(stereo,0,frames*2*sizeof(*stereo));
  }
};
}
