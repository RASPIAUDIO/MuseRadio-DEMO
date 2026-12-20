#include "SettingsMenu.h"
#include <cassert>
#include <cstdio>
#include <cstring>
int main() {
  SettingsMenu menu;
  SettingsValues v;
  using K=ListKey;
  using R=SettingsResult;
  auto press=[&](K k){auto res=menu.key(k); ListView view{}; menu.snapshot(view);
    assert(view.rows<=7 && view.selected<view.rows);return res;};
  auto down=[&](int n){while(n--)press(K::Down);};
  auto select=[&](){return press(K::Select);};
  auto page=[&](int row){menu.open(v);down(row);return select();};
  assert(v.radioAfterLms==0 && v.startup==STARTUP_RADIO);
  page(0);assert(select()==R::Portal);
  page(1);down(1);select();down(9);assert(menu.values().brightness==4);select();
  page(2);select();down(5);assert(select()==R::Changed && menu.values().startup==3);
  page(3);down(10);assert(select()==R::Changed && sleepTimerMinutes(menu.values().sleepTimer)==90);
  assert(sleepTimerMinutes(0)==0 && screenTimeoutSeconds(0)==0);
  page(4);assert(select()==R::Diagnostics);
  for(int j=0;j<10;j++){page(4);down(3+j);select();down(30);assert(menu.values().gain[j]==12);
    for(int k=0;k<40;k++)press(K::Up);
    assert(menu.values().gain[j]==-12);select();}
  page(5);down(1);select();down(3);select();down(2);select();down(1);select();assert(menu.values().follow);
  press(K::Up);press(K::Up);select();for(int k=0;k<3;k++)press(K::Up);select();
  assert(!menu.values().follow && !menu.values().word);
  page(6);assert(select()==R::Update);down(1);assert(select()==R::None && select()==R::Restart);
  down(1);assert(select()==R::None && select()==R::ForgetWifi);
  page(7);assert(menu.inAbout());assert(press(K::Home)==R::Close);
  page(8);select();down(1);select();assert(menu.values().alarmOn);
  down(1);select();down(17);select();assert(menu.values().hour==0);
  down(1);select();press(K::Up);select();assert(menu.values().minute==59);
  down(2);select();down(101);select();assert(menu.values().preset==99);
  page(1);down(6);select();down(1);select();assert(menu.values().meters);
  page(2);down(2);select();down(1);select();assert(!menu.values().fade);
  puts("PASS 9 sections, alarm, meters, fade, 10 bands and limits, conversation, sleep, source, confirmation");
}
