// g++ -std=c++17 -Wall -Wextra -Werror remote_test.cpp -o /tmp/muse-ir && /tmp/muse-ir
#include "../../targets/muse-radio/RadioV01/MuseRemote.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using namespace MuseRemote;

struct Symbol { int duration0,level0,duration1,level1; };

static uint32_t pulse(uint32_t word,int jitter){
  Symbol s[34]={{9000+jitter,0,4500-jitter,1}};
  for(int n=31;n>=0;--n){
    const int delta = n%2 ? jitter : -jitter;
    s[32-n]={560+delta,0,((word>>n)&1 ? 1690 : 560)-delta,1};
  }
  s[33]={560,0,0,0};
  assert(!nec(s,33));
  return nec(s,34);
}

int main(){
  for(int jitter=-240;jitter<=240;jitter+=20){
    for(auto raw:{0x00ff609fu,0x00ff807fu,0x00ff02fdu,0x123412edu,0x1234c03fu,
                  0x1234d02fu,0x123450afu,0x123440bfu,0x123420dfu,0x1234a05fu,0x1234906fu}){
      assert(pulse(raw,jitter)==raw);
      assert(!pulse(raw^1,jitter));
    }
  }
  Symbol burst[]={{9000,0,2250,1},{560,0,0,0}};
  assert(nec(burst,2)==repeatCode);
  burst[1].level0=1;
  assert(!nec(burst,2));

  for(auto initial:{0u,0xffffff00u}){
    for(bool full:{false,true}){
      Decoder d;
      auto frame=[&](uint32_t t,uint32_t code,bool rep=false){
        return d.frame(initial+t,rep&&!full?repeatCode:code,rep&&!full);
      };
      assert(d.frame(initial,0xffffffff,true).key==Key::None);
      assert(frame(100,0x00ff609f).key==Key::None);
      for(int n=1;n<=19;n++){
        assert(d.poll(initial+100+n*110).key==Key::None);
        assert(frame(100+n*110,0x00ff609f,true).key==Key::None);
      }
      Event hold=d.poll(initial+2500);
      assert(hold.key==Key::Ok && hold.duration==19*110);
      assert(d.poll(initial+2600).key==Key::None);
      assert(frame(2700,0x00ff609f).key==Key::None);
      Event tap=d.poll(initial+3000);
      assert(tap.key==Key::Ok && tap.duration==0);
      for(auto key:{Key::Mute,Key::Home,Key::Back,Key::Favorite}){
        assert(frame(3200,uint16_t(key)).key==key);
        for(int i=1;i<=12;++i)assert(frame(3200+110*i,uint16_t(key),true).key==Key::None);
        assert(d.poll(initial+5000).key==Key::None);
      }
      for(auto key:{Key::Louder,Key::Quieter,Key::Left,Key::Right,Key::Up,Key::Down}){
        int count=0;
        assert(frame(5500,uint16_t(key)).key==key);
        for(int i=1;i<=12;++i)count+=frame(5500+i*110,uint16_t(key),true).key==key;
        assert(count==5);
        assert(d.poll(initial+7300).key==Key::None);
      }
      assert(frame(8000,0x22dd).key==Key::None);
      assert(frame(8200,0x609f).key==Key::None);
      d.cancel();
      assert(d.poll(initial+8500).key==Key::None);
    }
  }
  puts("PASS NEC command/complement, jitter, repeats, hold/release, wrap, cancellation");
}
