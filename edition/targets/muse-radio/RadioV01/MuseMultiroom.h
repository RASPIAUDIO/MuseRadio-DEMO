#pragma once
#include "ListView.h"
#include "MuseNearby.h"
#include <stdio.h>
#include <string.h>

// The front panel never handles a persistent Sendspin credential. The only
// text entered with the knob is the one-time code on the second screen.
namespace Multiroom {
enum class Page : uint8_t { Closed, Main, Create, Find, Request, Connect, Digits, Active, Notice, Nearby, Manual };
enum class Action : uint8_t { None, Host, Search, Ask, Accept, Submit, Cancel, Stop, Leave,
                              Scan, Share, Toggle, Channels };
struct Peer {
  uint32_t ip{}, invite{}, seen{};
  char id[44]{}; // public client ID, unicast by the requesting player only
};
struct Panel {
  Page page{};
  Action action{};
  Peer list[5]{}, chosen{};
  int count{}, index{}, cursor{};
  bool player{}, discovery{true};
  MuseNearby::Route route{};
  char pin[7]{}, label[16]{}, note[36]{};
  bool open() const { return page!=Page::Closed; }
  bool browsing() const { return page==Page::Find || page==Page::Create || page==Page::Nearby; }
  bool pending() const { return browsing() || page==Page::Request || page==Page::Digits || page==Page::Connect; }
  void set(Page p,const char* text="") {
    page=p; index=cursor=0;
    if (!browsing()) count=0;
    memset(pin,0,sizeof pin);
    if (p==Page::Digits) memcpy(pin,"000000",6);
    snprintf(note,sizeof note,"%s",text);
  }
  // An expired selection must never silently become another player.
  bool prune(uint32_t now) {
    bool removed=false;
    for (int i=count-1;i>=0;--i) {
      if (uint32_t(now-list[i].seen)<4000) continue;
      for(int j=i+1;j<count;j++) list[j-1]=list[j];
      --count;
      if(index==i) index=-1;
      else if(index>i) --index;
      removed=true;
    }
    return removed;
  }
  bool observe(const Peer& p) {
    for(int i=0;i<count;i++) {
      if(list[i].ip!=p.ip) continue;
      bool same=list[i].invite==p.invite && !strcmp(list[i].id,p.id);
      if(!same && index==i) index=-1;
      list[i]=p;
      return !same;
    }
    if(count==5) return false;
    list[count++]=p;
    return true;
  }
  void key(ListKey k) {
    action=Action::None;
    if(k==ListKey::Home || k==ListKey::Back) {
      if(page==Page::Digits && cursor && k==ListKey::Back) { --cursor; return; }
      if(pending()) action=Action::Cancel;
      set(k==ListKey::Home || page==Page::Main || page==Page::Active ? Page::Closed : Page::Main);
      return;
    }
    if(k==ListKey::Down || k==ListKey::Up) {
      const int step=k==ListKey::Down?1:-1;
      if(page==Page::Digits) pin[cursor]='0'+(pin[cursor]-'0'+step+10)%10;
      else if(page==Page::Main || page==Page::Manual || page==Page::Active || browsing()) {
        const int n=page==Page::Main?4:page==Page::Manual?2:page==Page::Active?(player?1:2):count;
        if(index<0 && n) index=0;
        else if(index+step>=0 && index+step<n) index+=step;
      }
      return;
    }
    if(k!=ListKey::Select) return;
    if(page==Page::Main) {
      if(index==0) { action=Action::Scan; set(Page::Nearby); }
      else if(index==1) action=Action::Channels;
      else if(index==2) action=Action::Toggle;
      else set(Page::Manual);
    } else if(page==Page::Manual) {
      action=index?Action::Search:Action::Host;
      set(index?Page::Find:Page::Create);
    } else if(browsing() && index>=0 && index<count) {
      chosen=list[index];
      if(page==Page::Nearby) { action=Action::Share; set(Page::Connect); return; }
      action=page==Page::Find?Action::Ask:Action::Accept;
      set(page==Page::Find?Page::Request:Page::Connect);
    } else if(page==Page::Digits) {
      if(cursor<5) ++cursor;
      else action=Action::Submit;
    } else if(page==Page::Active) {
      if(!player && index==1) { action=Action::Channels; return; }
      action=player?Action::Leave:Action::Stop;
      set(Page::Notice,"Disconnecting...");
    } else if(page==Page::Notice) set(Page::Main);
  }
  void draw(ListView& v) const {
    auto add=[&](const char* name,const char* value="") {
      auto& r=v.row[v.rows++];
      snprintf(r.name,sizeof r.name,"%s",name);
      snprintf(r.value,sizeof r.value,"%s",value);
    };
    snprintf(v.title,sizeof v.title,"Multiroom");
    snprintf(v.position,sizeof v.position,"%s",label);
    v.positionAccent=true;
    switch(page) {
      case Page::Main:
        add("Share with..."); add("This / other",MuseNearby::label(route));
        add("Auto discovery",discovery?"On":"Off");
        add("Manual pairing"); v.selected=index;
        add(!discovery?"Hidden from quick share":label[0]?"Visible on this Wi-Fi":"Enable Sendspin to listen");
        break;
      case Page::Manual:
        add("Create group","Send"); add("Join group","Listen"); v.selected=index;
        add("For older Muse radios"); break;
      case Page::Nearby:
        add("Choose a speaker");
        if(!count) { add("Searching..."); add("Check Auto discovery"); }
        for(int i=0;i<count;i++) {
          char name[24]; snprintf(name,sizeof name,"Muse-%.5s",list[i].id);
          add(name,"Share");
        }
        if(count && index>=0) v.selected=index+1;
        break;
      case Page::Create:
      case Page::Find: {
        const bool host=page==Page::Create;
        add(host?"On other Muse: Join group":"Select a group");
        if(!count) add(host?"Waiting for request...":"Searching...");
        for(int i=0;i<count;i++) {
          char name[24];
          if(host) snprintf(name,sizeof name,"Muse-%.5s",list[i].id);
          else snprintf(name,sizeof name,"Muse-%08lX",(unsigned long)list[i].invite);
          add(name,host?"Accept":"Join");
        }
        if(count && index>=0) v.selected=index+1;
        break;
      }
      case Page::Request:
        if(pin[0]) { add("Enter on sending Muse"); add("Pairing code",pin); add("Keep this screen open"); }
        else { add("Waiting for host"); add("Accept on sending Muse"); }
        break;
      case Page::Connect: add(note[0]?note:"Connecting..."); add("3 to cancel"); break;
      case Page::Digits: {
        add("Code on other Muse");
        char digits[24]={};
        for(int i=0;i<6;i++) snprintf(digits+3*i,4,"%c%c%c",i==cursor?'[':' ',i<=cursor?pin[i]:'-',i==cursor?']':' ');
        add(digits); v.selected=1;
        add("Turn, click each digit"); add("3 to go back");
        break;
      }
      case Page::Active:
        add(player?"Leave group":"Stop sharing"); v.selected=index;
        if(!player) add("This / other",MuseNearby::label(route));
        add(player?"Listening": "Sharing"); add("Check to exit menu"); break;
      case Page::Notice: add(note); add("Click to return"); break;
      default: break;
    }
  }
};
bool service(Panel& panel,uint32_t now);
void background(bool online,uint32_t now);
void close(Panel& panel);
} // namespace Multiroom
