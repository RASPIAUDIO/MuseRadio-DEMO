// g++ -std=c++17 -I targets/muse-radio/RadioV01 recovery/lab/room_test.cpp
#include "MuseRoom.h"
#include "MuseRoomPanel.h"
#include <cassert>
#include <cstdio>
using namespace MuseRoom;
enum Fault { Good, Missing1, Missing2, Duplicate, Silent, NoStep, Clipped, Interference, Disagree, Few, SamePhase };
Status simulate(int rate,float low,float mid,Fault fault,Trim& trim) {
  Analysis a{};
  a.init(rate);
  int16_t block[9600]{};
  const int count=rate/10;
  for(int pass=0;pass<2;++pass) {
    for(int n=0;n<count;++n) {
      for(int c=0;c<2;++c) {
        float v=0;
        for(int i=0;i<tones;++i) {
          float d=desk[c][i]+(i<3?low:i<6?mid:0);
          if(fault==Disagree && c && i<3) d+=5;
          float shift=(fault==SamePhase?0:c*2.7f)+pass*.6f;
          v+=1200*std::pow(10.f,d/20)*std::cos(2*pi*hz[i]*n/rate+phase[i]+shift);
        }
        if(!pass && fault!=NoStep) v*=.5f;
        if(fault==Silent || fault==(c?Missing2:Missing1)) v=0;
        if(fault==Clipped && n==90) v=32760;
        if(fault==Interference) v+=800*std::sin(2*pi*260*n/rate);
        block[2*n+c]=fault==Duplicate && c ? block[2*n] : int16_t(std::lround(v));
      }
    }
    for(int i=0;i<(fault==Few?7:13);++i) a.accept(pass,block);
  }
  return a.decide(trim);
}
int main() {
  assert(!Trim::decode(0xff).on() && !Trim::decode(0x22).on());
  for(unsigned rate:{44100,48000}) {
    int16_t wave[4800]{};
    makePeriod(wave,rate);
    for(unsigned i=0;i<rate/10;++i) assert(std::abs(wave[i])<4096);
    Trim v;
    assert(simulate(rate,0,0,Good,v)==Status::Neutral && !v.on());
    assert(simulate(rate,-5,1,Good,v)==Status::Neutral && !v.on());
    assert(simulate(rate,3,0,Good,v)==Status::Ready && v.low==2 && !v.mid);
    assert(simulate(rate,0,3,Good,v)==Status::Ready && v.mid==2 && !v.low);
    assert(simulate(rate,6,6,Good,v)==Status::Ready && v.valid() && v.low+v.mid==3);
    for(auto fault:{Missing1,Missing2,Duplicate,Silent,NoStep,Clipped,Interference,Disagree,Few,SamePhase}) {
      auto state=simulate(rate,3,2,fault,v);
      assert((state==Status::Signal || state==Status::Unstable) && !v.on());
    }
  }
  using K=ListKey;
  Panel ui;
  auto check=[&] {
    ListView view;
    ui.draw(view);
    assert(view.rows<=7 && view.selected>=0 && view.selected<view.rows);
  };
  ui.enter({1,1});check();
  assert(ui.key(K::Select)==Request::Start);
  ui.update({Status::Running});check();
  assert(ui.key(K::Select)==Request::Cancel);
  ui.update({Status::Ready,{2,0}});check();
  assert(ui.key(K::Select)==Request::Compare && ui.after);
  assert(ui.key(K::Select)==Request::Compare && !ui.after);
  ui.key(K::Down);
  assert(ui.key(K::Select)==Request::Save);
  ui.enter({2,0});ui.key(K::Down);check();
  assert(ui.key(K::Select)==Request::Clear);
  ui.update({Status::Signal});check();
  assert(ui.key(K::Back)==Request::Cancel);
  std::puts("PASS stereo reference, both rates, bounded cuts, 10 invalid cases, consent and A/B menu");
}
