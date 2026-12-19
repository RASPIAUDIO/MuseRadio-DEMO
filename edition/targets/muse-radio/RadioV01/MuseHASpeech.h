#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
namespace MuseHA {
// Caller serializes access. Time is tracked as fractional frames, including
// across host USB packets whose lengths alternate between 44 and 45 frames.
struct Speech {
  static constexpr unsigned limit=15*16000; // maximum mono samples per utterance
  int16_t* mic=nullptr;
  int16_t reply[32768];
  unsigned writeMic=0, readMic=0, writeReply=0, readReply=0;
  uint32_t down=0, up=0, sumFrames=0;
  int32_t sum=0;
  void clear() {
    writeMic=readMic=writeReply=readReply=down=up=sumFrames=0;
    sum=0;
  }
  void capture(const uint8_t* in,size_t len) {
    for (;len>=4;len-=4,in+=4) {
      int16_t l,r;
      memcpy(&l,in,2); memcpy(&r,in+2,2);
      sum+=int32_t(l)+r;
      ++sumFrames;
      down+=16000;
      if (down>=44100) {
        down-=44100;
        if (mic && writeMic<limit) mic[writeMic++]=sum/int32_t(2*sumFrames);
        sum=0; sumFrames=0;
      }
    }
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
