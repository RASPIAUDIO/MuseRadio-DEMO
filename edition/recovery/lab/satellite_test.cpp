#include "MuseSatellite.h"
#include "WakePolicy.h"
#include <cassert>
#include <vector>
#include <string>
using namespace MuseHA;
int main() {
  using namespace MuseWake;
  for(unsigned w=1;w<=3;w++) {
    assert(cutoff(w)>cutoff(w,1) && cutoff(w,1)>cutoff(w,2));
    auto c=pack(w,0,2,2,1);
    assert(keyword(c)==w && !action(c) && stop(c)==2 && level(c)==2 && verify(c));
  }
  assert(!valid(1,1,1,0,1) && !valid(0,0,1,1,1) && !valid(1,0,1,3));
  Timers t{};
  char line[35]{};
  t.update(0,"id","Pasta",121,true,0xfffffc18);
  assert(t.draw(1000,line,sizeof(line),true) && std::string(line)=="MIC 01:59 Pasta");
  t.update(1,"id","Pasta",60,false,1000);
  assert(t.draw(16000,line,sizeof(line),false) && std::string(line)=="II 01:00 Pasta");
  t.update(0,"id2","Tea",5,true,16000);
  assert(t.draw(17000,line,sizeof(line),false) && std::string(line)=="00:04 +1 Tea");
  assert(t.update(3,"id2","Tea",0,false,21000) && t.count()==1);
  assert(!t.update(2,"id","",0,false,22000) && !t.draw(0,line,sizeof(line),false));
  Preroll p{};
  for(int j=0;j<28800;j++) p.add(j);
  int16_t dest[24000];
  assert(p.copy(dest)==24000 && dest[0]==4800 && dest[23999]==28799);
  for(unsigned hz:{8000,16000,22050,44100,48000,96000}) {
    std::vector<int32_t> stereo(hz*2,1000000000);
    int16_t beep[3200]{};
    Overlay o{beep,3200};
    o.mix(hz,stereo.data(),hz,false);
    assert(o.done() && stereo[0]==1000000000 && stereo[hz/2]<101000000 && stereo[hz/2]>99000000 && stereo.back()==1000000000);
    for(unsigned i=1;i<hz/2;i++) assert(stereo[i]<=stereo[i-1]);
    for(unsigned i=hz/2+1;i<2*hz;++i) assert(stereo[i]>=stereo[i-1]);
    o={beep,3200}; o.mix(hz,stereo.data(),hz,true);
    for(int32_t x:stereo) assert(x==0);
  }
  const uint8_t sample[]={'R','I','F','F',40,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,1,0,1,0,128,62,0,0,0,125,0,0,2,0,16,0,'d','a','t','a',4,0,0,0,1,0,255,255};
  Wave w{dest,2};
  for(unsigned i=0;i<sizeof(sample);i++) assert(!w.wav(sample,i));
  assert(w.wav(sample,sizeof(sample)) && dest[0]==1 && dest[1]==-1 && w.n==2);
  assert(!w.wav(sample,sizeof(sample)));
  puts("PASS sensitivity, verification consent, preroll, timer events, clock wrap, duck/release, WAV bounds");
}
