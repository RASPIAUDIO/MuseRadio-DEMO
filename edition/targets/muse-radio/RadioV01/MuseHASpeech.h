#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include "../network_audio_components/muse_wake/WakeDecimator.h"
namespace MuseHA {
// Caller serializes access. Time is tracked as fractional frames, including
// across host USB packets whose lengths alternate between 44 and 45 frames.
struct Mono {
  unsigned period=441;
  MuseWake::WakeDecimator decimator;
  // For selected wake models and automatic turns, sum coherently on boards
  // where the mic channels have opposite polarity. Use 50 ms windows and
  // hysteresis so a momentary null or silence does not flip the mix.
  unsigned window=0;
  int32_t energy=0, cross=0;
  bool reverseRight=false;
  void observe(int16_t l,int16_t r) {
    const int32_t a=int32_t(l)/64,b=int32_t(r)/64;
    energy+=a*a+b*b; // <= 2 * 512^2 * 2400, fits int32_t
    cross+=a*b;
    if (++window<5*period) return;
    if (energy>int32_t(5*period)) {
      if (cross < -energy/8) reverseRight=true;
      else if (cross > energy/8) reverseRight=false;
    }
    energy=cross=0; window=0;
  }
  template<class F> void convert(const uint8_t* in,size_t len,F sink,bool trackPolarity=false,bool native48=false) {
    const uint32_t next=native48 ? 480 : 441;
    if (period!=next) { period=next; decimator={}; window=0; energy=cross=0; }
    for (;len>=4;len-=4,in+=4) {
      int16_t l,r;
      memcpy(&l,in,2); memcpy(&r,in+2,2);
      if (trackPolarity) observe(l,r);
      const int32_t x=int32_t(l)+(trackPolarity && reverseRight ? -int32_t(r) : int32_t(r));
      int16_t sample;
      if (decimator.push(x,period,sample)) sink(sample);
    }
  }
};
struct Speech {
  static constexpr unsigned limit=15*16000; // maximum mono samples per utterance
  int16_t* mic=nullptr;
  int16_t reply[32768];
  unsigned writeMic=0, readMic=0, writeReply=0, readReply=0;
  Mono converter{};
  uint32_t up=0;
  void clear() {
    writeMic=readMic=writeReply=readReply=up=0;
    converter={};
  }
  void capture(const uint8_t* in,size_t len,bool native48=false) {
    converter.convert(in,len,[this](int16_t sample) {
      if (mic && writeMic<limit) mic[writeMic++]=sample;
    },false,native48);
  }
  bool take(int16_t* out,unsigned n) {
    if (!mic || writeMic-readMic<n) return false;
    memcpy(out,mic+readMic,n*sizeof(*mic));
    readMic+=n;
    return true;
  }
  bool receive(const uint8_t* data,size_t n) {
    if ((n&1) || n/2>32768-(writeReply-readReply)) return false;
    for (size_t i=0;i<n;i+=2) memcpy(&reply[writeReply++%32768],data+i,2);
    return true;
  }
  unsigned queued() const { return writeReply-readReply; }
  void output(uint32_t rate,int32_t* out,size_t n) {
    if (rate<8000 || rate>192000) { memset(out,0,n*8); return; }
    // Linear interpolation at the existing output clock. Leave gain and mute to ES8388.
    if (up>=rate) up=0;
    for (size_t i=0;i<n;++i) {
      int32_t sample=0;
      if (queued()) {
        const int32_t a=reply[readReply%32768], b=queued()>1?reply[(readReply+1)%32768]:a;
        sample=(a+int32_t(int64_t(b-a)*up/rate))*65536;
        up+=16000;
        while (up>=rate) { up-=rate; if (queued()) ++readReply; }
      }
      out[2*i]=out[2*i+1]=sample;
    }
  }
};
}
