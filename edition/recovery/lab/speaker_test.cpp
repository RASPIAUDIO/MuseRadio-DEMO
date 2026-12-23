// Run from edition with SettingsMenu.cpp and UiTheme.cpp. See B52.md.
#include "SettingsMenu.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#define MUSE_SPEAKER_HOST
constexpr int PA=46,GPIO_NUM_46=46,JACK_DETECT=10,LEDC_CHANNEL_6=6,LEDC_CHANNEL_7=7;
constexpr int LEDC_LOW_SPEED_MODE=1,LEDC_TIMER_3=3,LEDC_TIMER_7_BIT=7,LEDC_USE_XTAL_CLK=40;
constexpr int LEDC_LS_SIG_OUT6_IDX=66,LEDC_LS_SIG_OUT7_IDX=67,SIG_GPIO_OUT_IDX=0,ESP_OK=0;
struct ledc_timer_config_t{int speed_mode,timer_num,duty_resolution,freq_hz,clk_cfg;};
static int pin=0,routeId=0,jack=1,writes=0,stored=-1,delayCount=0,duties[8]={};
static bool failWrite=false,failSetup=false,insert=false;
static int loadStoredInt(const char*,int def,int,int){return stored<0?def:stored;}
static bool saveStoredInt(const char*,int value){if(failWrite)return false; stored=value; ++writes; return true;}
static int gpio_get_level(int p){assert(p==10);return jack;}
static void gpio_set_level(int p,int value){assert(p==46);pin=value;}
static void esp_rom_gpio_connect_out_signal(int p,int v,bool a,bool b){assert(p==46&&!a&&!b);routeId=v;}
static int ledc_timer_config(ledc_timer_config_t* c){
  assert(c->timer_num==3 && c->freq_hz==312500 && c->duty_resolution==7);
  return failSetup?1:0;
}
static int ledc_get_freq(int,int){return 312500;}
static int ledc_bind_channel_timer(int,int c,int t){assert((c==6||c==7)&&t==3);return 0;}
static int ledc_set_duty(int,int c,int v){duties[c]=v;return 0;}
static int ledc_update_duty(int,int){return 0;}
static void delayMicroseconds(int t){assert(t==5000 && pin && !routeId); ++delayCount;if(insert)jack=0;}
#include "MuseSpeakerDriver.h"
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
  assert(mode()==ClassD && pin && !routeId && !modulating() && writes==0);
  failSetup=true;
  assert(!save(ClassAB) && mode()==ClassD && !routeId && pin);
  failSetup=false; failWrite=true;
  assert(!save(ClassDLimit) && writes==0 && !routeId);
  failWrite=false;
  assert(!save(-1) && !save(3));
  assert(duties[6]==23 && duties[7]==43);
  for(int n=0;n<200;++n)for(int m:{0,1,2}) {
    power(false);
    assert(!routeId && !pin && !modulating());
    assert(save(m) && !routeId && !pin);
    const int count0=writes;
    assert(save(m) && count0==writes);
    selected=ClassD;
    begin();
    assert(mode()==m);
    int prev=delayCount;
    power(true);
    assert(delayCount-prev==(m==ClassAB));
    assert(modulating()==(m!=ClassD));
    assert(routeId==(m==0?66:m==2?67:0));
    jack=0; power(false); power(true);
    assert(!pin && !routeId && !modulating());
    jack=1; power(true);
    assert(save(ClassD) && pin && !routeId);
    assert(save(ClassAB) && routeId==66);
    assert(save(ClassDLimit) && routeId==67);
  }
  power(false); assert(save(ClassAB)); insert=true; power(true);
  assert(!pin && !routeId && !modulating());
  puts("PASS B52 menu, cancel, storage, default, errors and 600 amplifier cycles incl. mute, jack and AB start");
}