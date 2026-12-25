// g++ -std=c++17 -I RadioV01 multiroom_test.cpp RadioV01/{SettingsMenu,UiTheme}.cpp
#include "SettingsMenu.h"
#include "MusePairing.h"
#include <cassert>
#include <cstdio>

int main() {
  // An external Sendspin prompt never needs a local group invitation.
  MusePairing::Prompt prompt;
  char out[7]{};
  constexpr uint32_t first=0xfffffabcU;
  const char* invalid[]={"","123","1234567","12 456","A45678",nullptr};
  for (const char* input:invalid) {
    prompt.show(input,first);
    assert(!prompt.read(out,first));
  }
  prompt.show("001023",first);
  assert(prompt.read(out,first+119999U) && !strcmp(out,"001023"));
  assert(!prompt.read(out,first+120000U) && !out[0]);
  prompt.show("123456",11);
  prompt.show("987654",444);
  assert(prompt.read(out,445) && !strcmp(out,"987654"));
  prompt.clear();
  assert(!prompt.read(out,445) && !out[0]);
  puts("PASS Sendspin PIN validation, leading zeros, replacement, expiry across rollover and clear");

  using namespace Multiroom;
  SettingsMenu menu;
  ListView screen;
  auto& p=menu.multi;
  auto press=[&](ListKey k){ auto result=menu.key(k); menu.snapshot(screen); return result; };
  auto ok=[&](){ press(ListKey::Select); };
  auto down=[&](){ press(ListKey::Down); };
  auto enter=[&](){
    menu.open({});
    for(int i=0;i<10;i++) down();
    assert(!strcmp(screen.row[screen.selected].name,"Multiroom"));
    ok();
    assert(p.page==Page::Main && !strcmp(screen.row[0].name,"Share with..."));
  };
  Peer x{1,1,UINT32_MAX-1200,"next5"}, y{2,2,UINT32_MAX-500,"third"};
  enter();
  assert(p.discovery && !strcmp(screen.row[2].value,"On"));
  ok(); assert(p.page==Page::Nearby && p.action==Action::Scan);
  ok(); assert(p.page==Page::Nearby && p.action==Action::None);
  assert(p.observe(x) && p.observe(y)); down(); ok();
  assert(p.page==Page::Connect && p.action==Action::Share && p.chosen.ip==2);
  press(ListKey::Back); assert(p.action==Action::Cancel);
  down(); ok(); assert(p.action==Action::Channels);
  down(); ok(); assert(p.action==Action::Toggle);
  down(); ok(); assert(p.page==Page::Manual);
  ok(); assert(p.page==Page::Create && p.action==Action::Host);
  ok(); assert(p.page==Page::Create);
  assert(p.observe(x) && !p.observe(x) && p.observe(y));
  assert(p.prune(2900) && p.index==-1 && p.count==1);
  ok(); assert(p.page==Page::Create);
  down(); ok(); assert(p.action==Action::Accept && p.chosen.ip==2);
  p.set(Page::Digits);
  press(ListKey::Up); ok(); press(ListKey::Back);
  down(); ok(); ok();
  for(int n=1;n<5;n++) { for(int i=0;i<n;++i) down(); ok(); }
  assert(p.action==Action::Submit && !strcmp(p.pin,"001234"));
  p.set(Page::Active);
  assert(!p.pin[0]); ok(); assert(p.action==Action::Stop);
  enter(); down(); down(); down(); ok(); down(); ok();
  assert(p.action==Action::Search && p.page==Page::Find);
  for(unsigned i=1;i<=6;++i) assert(p.observe({i,i,5,{}})==(i<=5));
  down(); ok(); assert(p.action==Action::Ask && p.chosen.ip==2);
  strcpy(p.pin,"003040"); menu.snapshot(screen);
  assert(!strcmp(screen.row[1].value,p.pin));
  press(ListKey::Back); assert(p.action==Action::Cancel && !p.pin[0]);
  ok(); assert(press(ListKey::Home)==SettingsResult::Close && p.action==Action::Cancel);
  enter(); p.player=true; p.set(Page::Active); ok(); assert(p.action==Action::Leave);
  enter(); p.set(Page::Active); assert(press(ListKey::Home)==SettingsResult::Close && p.action==Action::None);
  puts("PASS Multiroom navigation, PIN, expiry, cancel, stop and leave");

  using namespace MuseNearby;
  assert(ticket("ABC12DEF")==0xabc12def && !ticket("ABC12DEG"));
  Offer invite{3,42,first};
  assert(invite.matches(3,42,first+4999) && !invite.matches(3,42,first+5000));
  assert(!invite.matches(4,42,first) && !invite.matches(3,43,first));
  const char id[]="0123456789abcdefghijklmnopqrstuvwxyz-AZ_123";
  assert(validId(id) && !validId("abc"));
  Guest selected;
  assert(!selected.allows(id,first,false));
  selected.set(id,first);
  assert(selected.allows(id,first+24999,false) && !selected.allows(id,first+25000,false));
  assert(selected.allows(id,first+25001,true) && !selected.allows("unrelated",first,true));
  puts("PASS discovery scope, ID, timeout, rollover and unrelated server exclusion");
  int32_t pcm[6]={INT32_MIN,INT32_MAX,65536,-65536,0,131072};
  assert(next(next(next(Route::Both)))==Route::Both);
  for(auto route:{Route::Both,Route::LeftRight,Route::RightLeft}) {
    int16_t ring[8]={};
    for(bool remote:{true,false}) {
      pack(ring,4,3,pcm,3,route,remote);
      for(int i=0;i<3;i++) {
        int j=(i+3)%4;
        int offset=route==Route::Both ? -1 : (remote==(route==Route::LeftRight));
        for(int ch=0;ch<2;ch++) assert(ring[2*j+ch]==(pcm[2*i+(offset<0?ch:offset)]>>16));
      }
      assert(!ring[4] && !ring[5]);
    }
  }
  puts("PASS mono, L/R, R/L, signed full scale and ring wrap");
}
