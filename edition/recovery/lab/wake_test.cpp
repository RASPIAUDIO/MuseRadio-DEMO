// Host test. See network_audio_components/muse_wake/README.md
#include "WakePolicy.h"
#include "MuseHASpeech.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using namespace MuseWake;
int main() {
  for(unsigned w=0;w<4;w++) for(unsigned a=0;a<5;a++) for(unsigned s=0;s<3;s++) {
    auto c=pack(w,a,s);
    assert(valid(w,a,s) && keyword(c)==w && action(c)==a && stop(c)==s);
  }
  assert(!valid(4,0,0) && !valid(0,5,0) && !valid(1,1,3));
  assert(!valid(-1,0,0));
  for (unsigned v: {0u,1u}) {
    const auto cfg=pack(1,0,2,2,v);
    assert(!follow(cfg) && follow(cfg | (1u<<17)));
    assert(verify(cfg | (1u<<17))==v);
  }
  assert(cutoff(4)==128 && cutoff(3)==247 && cutoff(2)==190 && cutoff(1)==232);
  static_assert(trackPolarity(1) && trackPolarity(3) && !trackPolarity(0) && !trackPolarity(2));
  for (auto v: {cutoff(1),cutoff(2),cutoff(3),cutoff(4)}) {
    Scores scores{};
    for(int i=0;i<30;i++) assert(!scores.push(v-1,v));
    for(int i=0;i<4;i++) assert(!scores.push(v,v));
    assert(scores.push(v,v));
    assert(!scores.push(0,v));
  }
  MuseHA::Mono mono{};
  int16_t last=0;
  auto feedPair=[&](int16_t l,int16_t r,bool track) {
    int16_t pair[]={l,r};
    for(int i=0;i<4410;i++)
      mono.convert(reinterpret_cast<const uint8_t*>(pair),4,[&](int16_t v){last=v;},track);
  };
  feedPair(512,-512,true); assert(last==512 && mono.reverseRight);
  feedPair(0,0,true); assert(!last && mono.reverseRight);
  feedPair(512,-512,false); assert(!last);
  feedPair(512,512,true); assert(last==512 && !mono.reverseRight);
  feedPair(-32768,32767,true); assert(last==-32767);
  feedPair(32767,-32768,true); assert(last==32767);
  feedPair(1024,0,true); assert(last==512);
  int16_t block[160]{};
  Endpoint e{};
  for(int i=0;i<359;i++) assert(e.update(block)==Endpoint::More);
  assert(e.update(block)==Endpoint::Drop);
  e={};
  for(auto& x:block)x=-320;
  for(int i=0;i<120;i++) assert(e.update(block)==Endpoint::More);
  for(auto& x:block)x=0;
  for(int i=0;i<89;i++) assert(e.update(block)==Endpoint::More);
  assert(e.update(block)==Endpoint::Send);
  e={};
  for(auto& x:block)x=-32768;
  for(int i=0;i<1199;i++) assert(e.update(block)==Endpoint::More);
  assert(e.update(block)==Endpoint::Drop);
  puts("PASS 60 configurations, invalid inputs, scores, silence, endpoint, sustained noise");
}
