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
    assert(!autoStart(c)); // legacy and web configurations
    const auto saved=setAutoStart(c,true);
    assert(autoStart(saved)==(w!=0));
    assert(setAutoStart(saved,false)==c);
  }
  assert(!valid(4,0,0) && !valid(0,5,0) && !valid(1,1,3));
  assert(!valid(-1,0,0));
  for (unsigned v: {0u,1u}) {
    const auto cfg=pack(1,0,2,2,v);
    assert(!follow(cfg) && follow(cfg | (1u<<17)));
    assert(verify(cfg | (1u<<17))==v);
    const auto saved=setAutoStart(cfg | (1u<<17),true);
    assert(verify(saved)==v && level(saved)==2 && follow(saved) && autoStart(saved));
    assert(sound(saved) && sound(cfg)); // old records, either armed or disarmed
    const auto quiet=setSound(saved,false);
    assert(!sound(quiet) && autoStart(quiet) && verify(quiet)==v && follow(quiet));
    assert(setSound(quiet,true)==saved);
    assert(!sound(setAutoStart(quiet,false)) && !autoStart(setSound(cfg,false)));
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
  // Alternate rates in single-frame fragments. The rate converter must
  // flush stale samples while preserving the measured microphone polarity.
  MuseHA::Mono clocks{};
  for (int repeat=0;repeat<6;++repeat) {
    for (bool native : {true,false}) {
      unsigned count=0;
      const int16_t fixed=native ? 32767 : -32768;
      int16_t pair[2]={fixed,fixed};
      for (int i=0;i<(native ? 480 : 441);++i) {
        clocks.convert(reinterpret_cast<const uint8_t*>(pair),4,[&](int16_t sample) {
          if (++count>3) assert(sample==fixed);
        },true,native);
      }
      assert(count==160);
    }
  }
  Endpoint e{};
  auto step=[&](int amplitude, int offset=0) {
    int16_t block[160]{};
    for (unsigned i=0;i<160;i++) block[i]=int16_t(offset+(i%32<16?amplitude:-amplitude));
    return e.update(block);
  };
  auto more=[&](unsigned count,int amplitude,int offset=0) {
    while(count--) assert(step(amplitude,offset)==Endpoint::More);
  };
  auto finished=[&](unsigned floor) {
    unsigned ms=0;
    for(;;) {
      auto r=step(int(floor));
      ms+=10;
      if(r==Endpoint::Send) break;
      assert(r==Endpoint::More && ms<1500);
    }
    assert(ms>=1300 && ms<=1420);
  };
  for(int noise:{0,6,16,30}) {
    e={}; more(359,noise,550);
    assert(step(noise,550)==Endpoint::Drop);
  }
  for (unsigned v=0;v<=32768;v++) {
    e.peak=v;
    assert(e.gain()>=1 && e.gain()<=8);
    assert(e.gain()==1 || v*e.gain()<=16384);
  }
  e={}; more(15,0); more(7,80); assert(e.gain()==8);
  more(1,0,-32768); assert(e.gain()==1);
  // Strong playback tail, then isolated clicks. No cumulative starts.
  e={}; more(10,1100); more(9,4);
  for(unsigned i=0;i<17;i++){more(1,1800);more(19,5);}
  assert(step(5)==Endpoint::Drop);
  // A quiet short reply, followed by a quiet trailing syllable.
  e={}; more(30,6); more(8,38); assert(e.started);
  more(105,6); more(7,22); finished(6);
  // A word broken by one unvoiced gap with a raised noise floor.
  e={}; more(22,17);more(4,75);more(4,16);more(4,75);assert(e.started);
  finished(17);
  // A near-silent playback transition followed by a short request. Once
  // the speaker stops, a steady room floor must not extend it to timeout.
  e={}; more(25,0); more(16,510); finished(35);
  // A single loud impulse cannot raise the floor and hide the next word.
  e={}; more(24,0); more(10,38); more(1,2700); more(110,6); more(7,22); finished(6);
  // A normal syllable resumes after a raised floor without losing the tail.
  e={}; more(24,0); more(11,650); more(110,36); more(14,150); finished(36);
  // A fan or music in another room can interrupt every 1.35 s pause.
  // Never send steady noise; allow a stable fall after a distinct word.
  e={}; more(25,0); more(16,550);
  for(unsigned i=0;;i++) {
    auto r=step(i%40<6 ? 150 : 78);
    if (r==Endpoint::Send) { assert(i>=195); break; }
    assert(r==Endpoint::More && i<215);
  }
  e={};more(20,0);more(18,500);more(145,70);more(16,210);more(120,70);
  assert(e.started);
  // Return to speech after a one-second hesitation.
  e={}; more(18,3); more(45,200); more(110,3); more(18,88); finished(3);
  assert(e.nGaps==1);
  assert(e.gaps[0].first>=160*(18+45+22));
  assert(e.gaps[0].next<160*(18+45+110));
  for (unsigned i=0;i<e.frames*160;i+=320) {
    auto next=e.resumeAt(i);
    if (i==e.gaps[0].first) assert(next==e.gaps[0].next);
    else assert(next==i);
  }
  e={}; more(25,4); more(16,60); more(50,4); more(16,60); finished(4);
  assert(!e.nGaps);
  e={}; more(25,2); more(1174,3200); assert(step(3200)==Endpoint::Drop);
  // Silence and a saturated DC input both time out locally.
  e={};more(359,0,-32768);assert(step(0,-32768)==Endpoint::Drop);
  puts("PASS wake settings, polarity, short quiet turns, gaps, clicks, DC, noise and timeout");
}
