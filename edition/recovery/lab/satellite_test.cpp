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
  TimerGauge gauge;
  auto draw=[&](uint32_t now,bool mic=false) {
    return t.draw(now,line,sizeof(line),mic,gauge);
  };
  t.update(0,"id","Pasta",121,121,true,0xfffffc18);
  assert(draw(0xfffffc18) && gauge.state==TimerGauge::Running && !gauge.permille);
  assert(draw(1000,true) && std::string(line)=="MIC 01:59 Pasta" && gauge.permille==16);
  t.update(1,"id","Pasta",0,60,false,1000);
  assert(draw(16000) && std::string(line)=="II 01:00 Pasta");
  assert(gauge.state==TimerGauge::Paused && gauge.permille==504);
  t.update(0,"id2","Tea",5,5,true,16000);
  assert(draw(17000) && std::string(line)=="00:04 +1 Tea");
  assert(gauge.state==TimerGauge::Running && gauge.permille==200);
  assert(draw(17500) && gauge.permille==300);
  assert(draw(21300) && gauge.permille==1000 && t.count()==2);
  assert(t.update(3,"id2","Tea",5,0,false,21400) && t.count()==1);
  assert(draw(21500) && gauge.permille==504 && gauge.state==TimerGauge::Paused);
  t.update(1,"id","Pasta",120,60,true,22000);
  assert(draw(52000) && gauge.permille==750 && gauge.state==TimerGauge::Running);
  assert(!t.update(2,"id","",0,0,false,53000) && !draw(53000) && gauge.state==TimerGauge::Hidden);
  t.update(0,"a","Rice",0,90,true,0);
  assert(draw(5000) && gauge.state==TimerGauge::Hidden && std::string(line)=="01:25 Rice");
  t.update(1,"a","Rice",60,90,true,6000);
  assert(draw(6000) && gauge.permille==0); // inconsistent extension cannot underflow
  t.update(1,"a","Rice",UINT32_MAX,UINT32_MAX/2,false,6000);
  assert(draw(8000) && gauge.permille==500);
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
  puts("PASS sensitivity, verification consent, preroll, timer events, elapsed gauge, clock wrap, duck/release, WAV bounds");
}
