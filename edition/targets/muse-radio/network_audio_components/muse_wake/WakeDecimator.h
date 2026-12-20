#pragma once
#include <cstdint>

namespace MuseWake {
// Identical, causal anti-alias filters for speaker and microphone. Input is
// the sum of two signed 16-bit channels. The binomial FIR has unity DC gain.
// Accumulators fit int32_t even for opposite-polarity full-scale channels.
struct WakeDecimator {
  int32_t a=0,b=0,c=0,d=0,e=0,f=0,sum=0;
  unsigned phase=0;
  bool push(int32_t x,unsigned period,int16_t& sample) {
    const int32_t y=((x+f)+6*(a+e)+15*(b+d)+20*c)/64;
    f=e; e=d; d=c; c=b; b=a; a=x;
    // 441 or 480 input frames span 160 output samples. Split the frame
    // crossing a boundary so the effective delay stays constant.
    phase+=160;
    if (phase<period) { sum+=160*y; return false; }
    phase-=period;
    sum+=(160-int32_t(phase))*y;
    sample=int16_t(sum/int32_t(2*period));
    sum=int32_t(phase)*y;
    return true;
  }
};
}
