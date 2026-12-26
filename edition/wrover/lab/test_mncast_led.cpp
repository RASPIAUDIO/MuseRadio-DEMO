#include "../board/MnLight.h"
#include <cassert>
#include <initializer_list>
int main() {
  using namespace MnLight;
  for(auto state:{Idle, Setup, Radio, Airplay, Sendspin, Lms, Error, Update})
    for(unsigned t=0;t<3200;t+=5) assert(color(state,0,t)==0);
  assert(color(Idle,100,777)==0);
  assert(color(Setup,100,499)==0xff5000);
  assert(color(Setup,100,500)==0);
  assert(color(Setup,100,1000)==0xff5000);
  assert(color(Radio,10,0)==0x001a00);
  assert(color(Airplay,10,0)==0x00061a);
  assert(color(Sendspin,10,0)==0x12001a);
  assert(color(Lms,10,0)==0x001a1a);
  assert(color(Error,100,0)==0xff0000);
  assert(grb(0x123456)==0x341256);
  for(unsigned level=1;level<=100;level++){
    assert(color(Update,level,0)==0);
    assert(color(Update,level,800)>0);
    assert(color(Update,level,800)==color(Update,level,2400));
    for(unsigned t=0;t<=800;t++)
      assert(color(Update,level,t)==color(Update,level,1600-t));
    assert(color(Radio,level,0)>color(Radio,level-1,0));
  }
}
