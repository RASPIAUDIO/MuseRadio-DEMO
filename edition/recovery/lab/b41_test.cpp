// g++ -std=c++17 -Wall -Wextra -Werror b41_test.cpp -o /tmp/b41 && /tmp/b41
#include "../../targets/muse-radio/RadioV01/MuseRadioButtons.h"
#include "../../targets/muse-radio/RadioV01/MuseRemote.h"
#include "../../targets/muse-radio/network_audio_components/muse_lms/lms_budget.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using namespace MuseRadioTransport;
using namespace MuseRemote;
using namespace MuseHA;
State MuseRadioTransport::state;

struct TestLink {
  unsigned n=0;
  uint8_t bytes[128]{};
  Packet packet() {return {bytes,sizeof bytes};}
  bool send(unsigned id, Packet p) {
    assert(p.valid && id==61);
    Fields f{p.p,p.n};
    assert(f.next() && f.field==1 && f.equals(n?"radio_resume":"radio_stop"));
    assert(f.next() && f.field==2 && f.wire==5 && f.number==radioKey+n);
    assert(f.next() && f.field==3 && f.equals(n?"Radio resume":"Radio stop"));
    assert(f.next() && f.field==5 && f.equals(n?"mdi:play":"mdi:stop"));
    assert(!f.next() && f.valid);
    ++n;
    return true;
  }
};
void press(uint32_t key, bool active, bool change) {
  uint8_t bytes[16];
  Packet p{bytes,sizeof bytes};
  p.key(1,key);
  radioButton({p.p,p.n});
  assert(state.service(active)==change);
}
int main() {
  TestLink link;
  assert(listRadioButtons(link) && link.n==2);
  assert(compatibleMapSize(44) && compatibleMapSize(48) && !compatibleMapSize(43));
  Map map{};
  assert(map.assign(10,0x00ffd02f) && map.assign(11,0xfe011ee1));
  assert(map.lookup(0x00ffd02f)==Key::Favorite);
  for(unsigned i=0;i<10000;++i) {
    const uint32_t start=0xffffff00u+i*3300;
    Decoder ir;
    assert(!radioToggle(ir.frame(start,0x00ff609f,false)));
    for(unsigned j=1;j<=10;++j) assert(!radioToggle(ir.frame(start+110*j,repeatCode,true)));
    assert(radioToggle(ir.poll(start+1350)));
    assert(!radioToggle(ir.poll(start+1500)));
    state.request(Request::Toggle);
    assert(state.service(true) && state.stopped);
    press(radioKey,true,false); // idempotent
    press(radioKey+1,false,false); // another receiver or alarm
    assert(!state.service(true) && state.stopped);
    press(radioKey+1,true,true);
    press(radioKey+1,true,false);
    press(radioKey+2,true,false);
    press(radioKey,false,false);
    assert(!state.stopped);
    assert(radioToggle(ir.frame(start+1700,0xfe011ee1,false,map.lookup(0xfe011ee1))));
    assert(!radioToggle(ir.frame(start+1800,repeatCode,true)));
    ir.poll(start+2100);
    ir.frame(start+2200,0x00ff609f,false);
    auto tap=ir.poll(start+2500);
    assert(tap.key==Key::Ok && !radioToggle(tap));
    press(radioKey,true,true);
    state.tune();
    assert(!state.stopped);
    LmsCoverRetry art{};
    for(int k=0;k<8;++k) {
      art.defer(start);
      assert(!art.ready(start+4499) && art.ready(start+4500) && !art.attempts);
    }
    for (unsigned delay:{4500u,15000u,60000u}) {
      art.failed(start);
      assert(!art.ready(start+delay-1) && art.ready(start+delay));
    }
    art.failed(start);
    assert(!art.pending);
  }
  for(unsigned size:{0u,1u,2u,3u,4u,6u}) {
    uint8_t msg[]={13,0,3,65,40,0};
    radioButton({msg,size});
    assert(!state.service(true) && !state.stopped);
  }
  uint8_t subDevice[]={13,0,3,65,40,16,1};
  radioButton({subDevice,sizeof subDevice});
  assert(!state.service(true));
  assert(!muse_lms_budget(false,24576,6000,1000000,200000));
  assert(!muse_lms_budget(false,45000,4000,1000000,200000));
  assert(muse_lms_budget(false,45000,5000,300000,24000));
  assert(!muse_lms_budget(true,45000,5000,300000,24000));
  assert(!muse_lms_budget(true,45000,5000,1000000,120000));
  assert(muse_lms_budget(true,45000,5000,1000000,160000));
  assert(muse_outside_largest(0,0)==0 && muse_outside_largest(40000,10000)==75);
  puts("PASS 10000 HA/IR cycles, old map, timers, memory guards and artwork backoff");
}
