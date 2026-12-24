// Timing, persistence, route changes and menu navigation. See B54.md and B55.md.
#include "SettingsMenu.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#define MUSE_SPEAKER_HOST
constexpr int PA=46,GPIO_NUM_46=46,JACK_DETECT=10,SIG_GPIO_OUT_IDX=0;
static int pin=0,routeId=0,jack=1,writes=0,stored=-1;
static bool failWrite=false,failSetup=false,failTimer=false;
static int64_t stamp=0,nextEvent=0;
static int64_t esp_timer_get_time(){return stamp;}
static int loadStoredInt(const char*,int def,int,int){return stored<0?def:stored;}
static bool saveStoredInt(const char*,int value){if(failWrite)return false; stored=value; ++writes; return true;}
static int gpio_get_level(int p){assert(p==10);return jack;}
static void gpio_set_level(int p,int value){assert(p==46);pin=value;}
static void esp_rom_gpio_connect_out_signal(int p,int v,bool a,bool b){assert(p==46&&!a&&!b);routeId=v;}
namespace MuseSpeaker {
static int pwmSignal=0;
static bool makeTimer() {return !failTimer;}
static void cancelTimer() {nextEvent=0;}
static bool armTimer(int64_t delay) {
  if (nextEvent || failTimer) return false;
  nextEvent=stamp+delay;
  return true;
}
static bool prepare(int m) {assert(!pin&&!routeId);pwmSignal=m+66;return !failSetup;}
}
#include "MuseSpeakerDriver.h"
static void tick(int late=0) {
  assert(nextEvent);
  stamp=nextEvent+late;
  nextEvent=0;
  MuseSpeaker::advance(nullptr);
}
static void finish(int m) {
  using namespace MuseSpeaker;
  if (m!=ClassD) {
    assert(!pin && !routeId && settling() && nextEvent-stamp==300000);
    power(true);
    tick();
    assert(pin && !routeId && settling() && nextEvent-stamp==(m==ClassAB?4000:320000));
    tick();
  }
  assert(pin && !settling() && !failed() && !nextEvent);
  assert(modulating()==(m!=ClassD) && routeId==(m==ClassD?0:m+66));
}
int main() {
  using namespace MuseSpeaker;
  using K=ListKey;
  using R=SettingsResult;
  SettingsMenu menu;
  auto open=[&](int initial) {
    SettingsValues s{};
    assert(s.speakerMode==ClassD);
    s.speakerMode=initial;
    menu.open(s);
    for (int i=0;i<4;i++) menu.key(K::Down);
    menu.key(K::Select);
    for (int i=0;i<4;i++) menu.key(K::Down);
    ListView view;
    menu.snapshot(view);
    assert(!strcmp(view.title,"Audio") && view.listSize==16);
    bool found=false;
    for (const auto& row:view.row)
      if (!strcmp(row.name,"Amp mode")) {
        assert(!strcmp(row.value,label(normalize(initial))));
        found=true;
      }
    assert(found);
    menu.key(K::Select);
    assert(menu.editingSpeaker());
  };
  open(99);
  assert(menu.values().speakerMode==ClassD);
  menu.key(K::Down);
  assert(menu.values().speakerMode==ClassDLimit);
  assert(menu.key(K::Back)==R::None && menu.values().speakerMode==ClassD);
  open(ClassD); menu.key(K::Down); menu.key(K::Down);
  assert(menu.key(K::Select)==R::Changed && menu.values().speakerMode==ClassDLimit);
  assert(menu.values().sound==museBalanced);
  open(ClassDLimit); menu.key(K::Up); menu.key(K::Up);
  assert(menu.key(K::Home)==R::Close && menu.values().speakerMode==ClassDLimit);
  open(ClassD); menu.key(K::Up);
  assert(menu.key(K::Select)==R::Changed && menu.values().speakerMode==ClassAB);
  begin(); power(true);
  assert(takeNotice()==-1);
  assert(mode()==ClassD && pin && !routeId && !modulating() && writes==0);
  failTimer=true;
  assert(!save(ClassAB) && mode()==ClassD && !routeId && pin);
  failTimer=false; failWrite=true;
  assert(!save(ClassDLimit) && writes==0 && !routeId);
  failWrite=false;
  assert(!save(-1) && !save(3));
  assert(takeNotice()==-1);
  assert(highTicks(0)==2 && periodTicks(0)==11);
  assert(highTicks(2)==3 && periodTicks(2)==9);
  for(int n=0;n<200;++n)for(int m:{0,1,2}) {
    power(false);
    assert(!routeId && !pin && !modulating());
    takeNotice();
    const bool changed=mode()!=m;
    assert(save(m) && !routeId && !pin);
    assert(takeNotice()==(changed?m:-1));
    const int count0=writes;
    assert(save(m) && count0==writes);
    selected=ClassD;
    begin();
    assert(mode()==m && takeNotice()==-1);
    power(true);finish(m);
    jack=0; power(false); power(true);
    assert(!pin && !routeId && !modulating());
    jack=1; power(true);finish(m);
    assert(save(ClassD)); finish(ClassD);
    assert(save(ClassAB));finish(ClassAB);
    assert(save(ClassDLimit));finish(ClassDLimit);
  }
  for(int m:{0,2}) {
    power(false); assert(save(m));power(true);
    power(false); advance(nullptr);
    assert(!pin && !routeId && !nextEvent && !settling());
    power(true);tick();jack=0;tick();
    assert(!pin && !routeId && !nextEvent && !settling());
    jack=1;power(true);tick();power(false);advance(nullptr);
    assert(!pin && !routeId && !nextEvent && !settling());
    power(true);tick();assert(save(ClassD));advance(nullptr);finish(ClassD);
  }
  assert(save(ClassAB));tick();tick(6500);finish(ClassAB);
  power(false);power(true);
  for(int i=0;i<3;i++){tick();tick(10000);}
  assert(failed() && !pin && !modulating() && !settling());
  assert(save(ClassAB));finish(ClassAB);
  failSetup=true;
  assert(!save(ClassDLimit) && failed() && !pin && !modulating());
  assert(takeNotice()==-1);
  failSetup=false;
  assert(save(ClassD));finish(ClassD);
  assert(save(ClassAB));tick();assert(save(ClassDLimit));advance(nullptr);finish(ClassDLimit);
  assert(takeNotice()==ClassDLimit && takeNotice()==-1);
  open(ClassDLimit);
  menu.key(K::Up);
  assert(takeNotice()==-1);
  assert(menu.key(K::Select)==R::Changed);
  assert(save(menu.values().speakerMode) && takeNotice()==ClassD);
  assert(save(ClassD) && takeNotice()==-1);
  puts("PASS B55 change-only reminder, menu, default, storage, errors, cancelled and late starts, 600 amplifier cycles incl. mute and jack");
}
