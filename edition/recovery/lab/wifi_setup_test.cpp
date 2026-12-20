#include "MuseWifiSetup.h"
#include <cassert>
#include <cstdio>

int main() {
  using namespace MuseWifi;
  Edge buttons;
  assert(buttons.poll(Dial,1)==Released && buttons.poll(Dial,51)==Released);
  buttons.poll(Released,60); buttons.poll(Released,105);
  assert(buttons.poll(Dial,110)==Released && buttons.poll(Dial,147)==Dial);
  assert(buttons.poll(Dial,1000)==Released);
  Setup f;
  uint32_t now=0;
  auto press=[&](int k,int steps=0){return f.input(k,steps,++now);};
  assert(press(Dial)==Action::Scan);
  f.add("",false);f.add("Home",false);f.add("Home",false);f.add("Open",true);
  assert(f.count==2);
  f.scanned();
  press(Dial);
  assert(!strcmp(f.ssid,"Home"));
  assert(press(Check)==Action::None && f.message);
  for(unsigned j=0;j<95;j++) {
    for(unsigned k=0;k<j;k++) assert(Setup::keys[j]!=Setup::keys[k]);
    press(Dial,j?1:0);
    assert(f.password[0]==Setup::keys[j]); press(Erase);
  }
  press(Group);assert(f.cursor==0);
  for(int j=0;j<3;j++) press(Group);
  press(Dial);assert(!strcmp(f.password," "));press(Erase);
  for(int j=0;j<65;j++) press(Dial);
  assert(strlen(f.password)==64 && !f.validPassword());
  press(Back);
  for(auto c:f.password) assert(!c);
  press(Dial,1); assert(f.open && press(Check)==Action::Connect);
  assert(press(Back)==Action::Cancel);
  press(Back); press(Group);
  assert(f.page==Page::Name && !f.open);
  assert(press(Check)==Action::None && f.message);
  for(int j=0;j<33;j++) press(Dial);
  assert(strlen(f.ssid)==32); press(Check);
  assert(f.hidden && f.validPassword());
  press(Dial);
  assert(!f.validPassword());
  for(int j=0;j<63;j++) press(Dial);
  assert(f.validPassword() && press(Check)==Action::Connect);
  f.failed("Try again");
  assert(f.page==Page::Password && strlen(f.password)==64);
  press(Erase);
  assert(f.validPassword() && press(Check)==Action::Connect);
  f.saved();
  for(auto c:f.password) assert(!c);
  f.welcome();
  assert(press(Check)==Action::Exit);
  press(Dial); f.scanned(); press(Dial);
  assert(f.page==Page::Name);
  f.lastInput=0xffffff00;
  assert(!f.expired(f.lastInput+179999) && f.expired(f.lastInput+180000));
  press(Back); assert(press(Erase)==Action::Scan); press(Back);
  assert(!f.active());
  puts("PASS Wi-Fi controls, deduplication, 95 symbols, limits, retries, erase, hidden/open, timeout and exit");
}
