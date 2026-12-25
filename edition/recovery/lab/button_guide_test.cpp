// Build and run with recovery/lab/button_guide_test.sh from edition.
#include "SettingsMenu.h"
#include "MuseTourView.h"
#include "MuseUpdateHint.h"
#include <cassert>
#include <cstring>
#include <cstdio>

int main() {
  using namespace MuseTour;
  using K=ListKey;
  using R=SettingsResult;
  assert(nextMarker(-1,false,true)==-1); // existing setup
  assert(nextMarker(-1,false,false)==-1); // temporary network failure
  int marker=nextMarker(-1,true,false);
  assert(marker==Pending);
  assert(nextMarker(marker,false,false)==Pending);
  assert(nextMarker(marker,true,false)==Pending);
  assert(nextMarker(marker,false,true)==Seen);
  assert(nextMarker(Seen,false,true)==Seen);
  assert(nextMarker(Seen,true,false)==Seen);

  SettingsMenu menu;
  SettingsValues initial;
  initial.brightness=1;
  initial.word=3;
  auto open=[&] {
    menu.open(initial);
    for(int i=0;i<20;i++) menu.key(K::Down);
    ListView view;
    menu.snapshot(view);
    assert(view.selected>=0 && !strcmp(view.row[view.selected].name,"Button guide"));
    assert(menu.key(K::Select)==R::None && menu.tour.page==Stations);
  };
  TFT_eSPI panel;
  for(int n=0;n<Count;n++) {
    open();
    for(int i=0;i<n;i++) assert(menu.key(K::Select)==R::None);
    assert(menu.tour.page==n);
    const auto &c=cards[n];
    for(const char* line:{c.title,c.one,c.two,c.three}) assert(panel.textWidth(line,2)<=156);
    for(int i=0;i<12;i++){
      View(panel).draw(n,i,i==0);
      TFT_eSPI fresh;
      View(fresh).draw(n,i,true);
      assert(!memcmp(panel.screen,fresh.screen,sizeof(panel.screen)));
    }
    assert(menu.key(K::Home)==R::Close && !menu.tour.active());
    assert(menu.values().brightness==1 && menu.values().word==3);
  }
  open();
  for(int i=0;i<20;i++) assert(menu.key(K::Down)==R::None);
  assert(menu.tour.page==Count-1);
  assert(menu.key(K::Back)==R::None && menu.tour.page==Count-2);
  assert(menu.key(K::Down)==R::None && menu.key(K::Select)==R::Close);
  open();
  assert(menu.key(K::Up)==R::None && menu.tour.page==0);
  assert(menu.key(K::Back)==R::Close);
  menu.open(initial);
  for(int i=0;i<6;i++) menu.key(K::Down);
  assert(menu.key(K::Select)==R::None && menu.key(K::Select)==R::Update);

  for(unsigned version : {60u,999999u}) for(bool review : {false,true}) {
    TFT_eSPI banner;
    MuseHint::banner(banner,review,version,45);
    const int bg=review?MuseHint::orange:MuseHint::blue;
    for(int y=218;y<240;y++) for(int x=288;x<292;x++) assert(banner.screen[y][x]==bg);
    MuseHint::pointer(banner,review,false);
    assert(banner.screen[233][293]==bg && banner.screen[234][309]==TFT_BLACK);
  }
  puts("PASS provisioning, six tips, navigation, incremental TFT, System and OTA hints");
}
