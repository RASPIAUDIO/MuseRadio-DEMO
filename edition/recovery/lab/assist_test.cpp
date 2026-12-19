// g++ -std=c++17 -Wall -Wextra -Werror -I../../targets/muse-radio/RadioV01 assist_test.cpp -o /tmp/assist && /tmp/assist
#include "MuseHAProto.h"
#include "MuseHASpeech.h"
#include <cassert>
#include <cstdio>
#include <cmath>
#include <array>
using namespace MuseHA;
int main() {
  uint8_t bytes[128];
  Packet p{bytes,sizeof(bytes)};
  p.key(1,0xdeadbeef); p.text(2,"station"); p.number(3,2300);
  Fields f{bytes,p.n};
  assert(f.next() && f.number==0xdeadbeef);
  assert(f.next() && f.equals("station"));
  assert(f.next() && f.number==2300);
  assert(!f.next() && f.valid);
  for(unsigned i=0;i<1000;i++) p.text(1,"overflow");
  assert(!p.valid && p.n<=sizeof(bytes));
  for (int bad=0;bad<2;bad++) {
    memset(bytes,255,sizeof(bytes));
    if (bad) { bytes[0]=10; bytes[1]=127; }
    Fields broken{bytes,sizeof(bytes)};
    assert(!broken.next() && !broken.valid);
  }
  Speech a{};
  static int16_t storage[Speech::limit];
  a.mic=storage;
  for (unsigned rate: {16000,22050,32000,44100,48000,88200,96000}) {
    a.clear();
    int16_t block[90], voice[16000];
    unsigned offset=0;
    for (unsigned ms=0;ms<1000;ms++) {
      const unsigned n=ms%10==9?45:44;
      for(unsigned j=0;j<n;j++,offset++)
        block[2*j]=block[2*j+1]=int16_t(20000*sin(2*M_PI*440*offset/44100));
      a.capture((uint8_t*)block,4*n);
      if (ms%10==9) assert(a.take(voice+16*(ms-9),160));
    }
    assert(offset==44100 && !a.take(block,1));
    assert(!a.receive((uint8_t*)voice,3));
    assert(a.receive((uint8_t*)voice,sizeof(voice)));
    assert(!a.receive((uint8_t*)voice,65536));
    int32_t prev=0,out[512];
    int hits=0;
    for (unsigned j=0;j<rate;) {
      unsigned n=std::min(256u,rate-j);
      a.output(rate,out,n); j+=n;
      for (unsigned k=0;k<n;k++) {
        assert(out[2*k]==out[2*k+1]);
        hits+=prev<=0 && out[k*2]>0;
        prev=out[k*2];
      }
    }
    assert(!a.queued() && std::abs(hits-440)<2);
    a.output(rate,out,256);
    for(auto x:out) assert(!x);
  }
  a.clear();
  int16_t pcm[882]={};
  for(unsigned ms=0;ms<15100;ms+=10) a.capture((uint8_t*)pcm,sizeof(pcm));
  assert(a.writeMic==240000 && a.readMic==0);
  assert(!a.take(pcm,Speech::limit+1));
  for(unsigned i=0;i<750;i++) assert(a.take(pcm,320));
  assert(!a.take(pcm,1));
  puts("PASS PTT 15 second capacity + exact end");
  puts("PASS ESPHome bounded fields + synthetic microphone 44.1k stereo to 16k mono + 7 return clocks");
}
