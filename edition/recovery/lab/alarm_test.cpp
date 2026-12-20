#include "MuseAlarm.h"
#include "MuseTransition.h"
#include <cassert>
#include <cstdio>
#include <algorithm>
#include <functional>
int main() {
  using A=MuseAlarm;
  SettingsValues v;
  tm local{};
  local.tm_hour=7;
  local.tm_wday=1;
  A alarm;
  auto step=[&](uint32_t t, bool online=false, bool pcm=false,A::Command cmd=A::None){
    alarm.tick(v,local,t,online,pcm,cmd);
  };
  v.alarmOn=1;
  step(1);
  assert(alarm.state==A::Idle);
  local.tm_year=126;
  v.days=2;
  step(2);
  assert(alarm.state==A::Idle);
  v.days=1; v.preset=3;
  const uint32_t start=0xffff0000u;
  step(start);
  assert(alarm.state==A::Chime && alarm.level(v,start)==1);
  int previous=0;
  for(unsigned ms=0;ms<36000;ms+=100) {
    int gain=alarm.level(v,start+ms);
    assert(gain>=previous && gain<=34); previous=gain;
  }
  assert(previous==34);
  step(start+40000,false,false,A::Nap);
  assert(alarm.state==A::Snoozed);
  step(start+579999);
  assert(alarm.state==A::Snoozed);
  step(start+580000,true);
  assert(alarm.state==A::Connecting);
  step(start+587999,true);
  assert(alarm.state==A::Connecting);
  step(start+588000,true);
  assert(alarm.state==A::Chime);
  step(600000,true,true,A::Stop);
  step(600100,true,true);
  assert(alarm.state==A::Idle); // repeated minute
  ++local.tm_yday; step(610000,true);step(611000,true,true);
  assert(alarm.state==A::Playing);
  step(614000,true,false);
  assert(alarm.state==A::Chime);
  step(2410000);
  assert(alarm.state==A::Idle);
  ++local.tm_yday; v.preset=0; step(2411000,true);
  assert(alarm.state==A::Chime);
  v.alarmOn=0; step(2412000);
  assert(alarm.state==A::Idle);
  ++local.tm_yday;local.tm_wday=6;v.days=2;v.alarmOn=1;
  step(2412100);
  assert(alarm.state==A::Chime);
  static int32_t pcm[2*96000];
  for(int rate:{44100,48000,88200,96000}) {
    MuseMix::toneFrames=0;
    MuseMix::bell(rate,pcm,rate);
    assert(pcm[0]==0 && pcm[(rate-1)*2]==0);
    for(int i=0;i<rate;i++) assert(pcm[2*i]==pcm[2*i+1]);
    assert(*std::max_element(pcm,pcm+2*rate)>600000000);
    // DMA chunks can span the attack, release, second note and quiet tail.
    int32_t block[256*2];
    MuseMix::toneFrames=0;
    for(int offset=0;offset<rate;offset+=256) {
      const int count=std::min(256,rate-offset);
      MuseMix::bell(rate,block,count);
      assert(std::equal(block,block+2*count,pcm+2*offset));
    }
    for (int note:{0,1}) {
      const int start=note*rate*42/100;
      int rising=0;
      for (int frame=start+1;frame<start+rate*30/100;frame++)
        rising+=pcm[2*frame]>0 && pcm[2*frame-2]<=0;
      assert(std::abs(rising-(note?264:198))<=1);
    }
    MuseMix::Envelope e;
    const int n=rate/20;
    auto run=[&](int source,bool on,bool down){
      std::fill_n(pcm,2*n,1000000000);
      e.process(source,rate,pcm,n,on,down);
    };
    run(0,true,false);run(0,true,true);
    assert(pcm[0]>990000000 && pcm[2*n-1]==0 && std::is_sorted(pcm,pcm+2*n,std::greater<int>()));
    run(3,true,false);
    assert(!pcm[0] && pcm[2*n-1]>990000000 && std::is_sorted(pcm,pcm+2*n));
    run(0,false,false);assert(pcm[0]==1000000000);
  }
  puts("PASS clock validity, days, timeouts, starvation, chime, ramp, snooze rollover, stop, 4 PCM rates");
}
