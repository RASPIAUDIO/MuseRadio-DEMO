#include "../app/MnBtPolicy.h"
#include "AudioModeController.h"
#include <cassert>
#include <cstdio>
#include <thread>
#include <limits>
#include <algorithm>
static uint32_t now;
uint32_t millis(){ return now; }
using namespace MnBt;
int main() {
  using M=AudioMode;
  Queue ring{};
  uint8_t bytes[2048]{};
  assert(rateFor(1)==48000 && rateFor(2)==44100 && !rateFor(4) && !rateFor(3));
  for(int n=0;n<=100;++n) assert(toPercent(toRaw(n))==n);
  ring.push(0,0,bytes,1024); ring.push(1,0,bytes,11);
  assert(!ring.peek());
  assert(!due(UINT32_MAX-2,20) && due(20,20));
  // Test bytes rather than callback counts. A short tail gets a bounded
  // wait, even across a clock wrap. A later stream cannot fill this one.
  ring.push(1,UINT32_MAX-39,bytes,512);
  assert(!ring.primed(1,44100,99) && ring.primed(1,44100,100));
  ring.push(2,100,bytes,1024);
  assert(!ring.primed(2,44100,100));
  ring.pop(); ring.pop();
  for(unsigned i=0;i<24;i++) ring.push(2,0,bytes,1024);
  assert(ring.primed(2,44100,1) && !ring.primed(2,48000,1));
  ring.push(2,0,bytes,1536);
  assert(ring.primed(2,48000,1));
  while(ring.peek()) ring.pop();
  for(unsigned i=0;i<capacity*3/4;++i) ring.push(3,10,bytes,128);
  assert(ring.primed(3,48000,10));
  while(ring.peek()) ring.pop();
  for(unsigned i=0;i<capacity/2;++i) ring.push(1,UINT32_MAX-20,bytes,2048);
  ring.push(1,1,bytes,4);
  assert(ring.lost==1);
  while(auto* b=ring.peek()){
    assert(canConsume(*b,1,20));
    assert(!canConsume(*b,2,20));
    assert(!canConsume(*b,1,500));
    ring.pop();
  }
  std::thread producer([&]{
    for(uint32_t n=1;n<=40000;++n) {
      while(ring.head-ring.tail>=capacity) std::this_thread::yield();
      ring.push(n,0,reinterpret_cast<uint8_t*>(&n),4);
    }
  });
  for(uint32_t n=1;n<=40000;++n) {
    while(!ring.peek()) std::this_thread::yield();
    auto* b=ring.peek();
    uint32_t v=0; memcpy(&v,b->bytes,4);
    assert(v==n && b->ticket==n && b->size==4);
    ring.pop();
  }
  producer.join();
  puts("PASS PCM ordering, full queue, ticket invalidation, time wrap, rates, volume roundtrip");
  Block block{};
  block.size=8;
  assert(!hasSignal(block));
  block.bytes[0]=3; assert(!hasSignal(block));
  block.bytes[6]=0xfc; block.bytes[7]=0xff; assert(hasSignal(block));
  audioModeBegin(1500);
  assert(!strcmp(audioModeName(M::Bluetooth),"bluetooth"));
  for(auto other:{M::AirPlay,M::Sendspin,M::Lms}) for(int run=0;run<100;++run) {
    assert(audioModeRadioReady());
    auto id=audioModeTryActivate(M::Bluetooth);
    assert(id && audioModeAllows(M::Bluetooth));
    assert(!audioModeRadioReady());
    assert(audioModeTryActivate(other) && id!=audioModeGeneration());
    assert(!audioModeTryActivate(M::Bluetooth));
    assert(audioModeDeactivate(M::Bluetooth)==other);
    assert(audioModeDeactivate(other)==M::Radio);
    now+=1499; assert(!audioModeRadioReady()); ++now;
    assert(audioModeRadioReady());
    assert(audioModeTryActivate(M::Bluetooth));
    assert(audioModeDeactivate(M::Bluetooth)==M::Radio);
    now+=1500;
  }
  puts("PASS 300 Bluetooth preemptions, delayed release, radio resume");
  for(auto next:{M::Bluetooth,M::Sendspin}) for(int n=0;n<100;n++) {
    auto before=audioModeTryActivate(M::AirPlay);
    assert(before && !audioModeCanActivate(next));
    // Both MnCast receivers retire the AirPlay epoch before acquiring I2S.
    assert(audioModeDeactivate(M::AirPlay)==M::Radio && !audioModeRadioReady());
    auto token=audioModeTryActivate(next);
    assert(token && token!=before && audioModeAllows(next));
    assert(audioModeDeactivate(M::AirPlay)==next && audioModeGeneration()==token);
    if(next==M::Sendspin) {
      auto back=audioModeTryActivate(M::AirPlay);
      assert(back && back!=token && audioModeAllows(M::AirPlay));
      assert(audioModeDeactivate(next)==M::AirPlay && audioModeGeneration()==back);
      assert(audioModeDeactivate(M::AirPlay)==M::Radio);
    } else assert(audioModeDeactivate(next)==M::Radio);
    assert(!audioModeRadioReady());
    now+=1500;
    assert(audioModeRadioReady());
  }
  puts("PASS 100 AirPlay to A2DP and 100 AirPlay to Sendspin cycles with delayed end events");
}
