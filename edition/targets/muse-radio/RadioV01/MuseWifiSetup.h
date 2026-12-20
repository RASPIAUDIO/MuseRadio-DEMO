#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// The radio owns this model only while the setup portal is visible.
// Network discovery and connection are asynchronous and outside this class.
namespace MuseWifi {
enum class Page { Welcome, Scanning, List, Name, Password, Joining, Saved };
enum class Action { None, Scan, Connect, Cancel, Exit };
enum Key { Released=-1, Back=0, Erase=1, Group=2, Check=3, Dial=4 };
struct Network { char name[33]; bool open; };

struct Edge {
  int previous=Released;
  uint32_t since=0;
  bool armed=false;
  int poll(int physical,uint32_t now) {
    if (previous!=physical) { previous=physical; since=now; return Released; }
    if (now-since<35) return Released;
    if (physical==Released) { armed=true; return Released; }
    if (!armed) return Released;
    armed=false;
    return physical;
  }
};

struct Setup {
  Page page=Page::Welcome;
  static constexpr char keys[] =
    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"
    " !\"#$%&'()*+,-./:;<=>?@[\\]^_\x60{|}~";
  static constexpr int keyCount=sizeof(keys)-1;
  static_assert(keyCount==95,"Include every printable ASCII character");
  static constexpr int maxNetworks=32;
  Network networks[maxNetworks]{};
  int count=0, selected=0, cursor=0;
  bool hidden=false, open=false;
  char ssid[33]{}, password[65]{};
  const char* message=nullptr;
  uint32_t lastInput=0;

  void wipe() {
    volatile char* p=password;
    for (unsigned j=0;j<sizeof(password);++j) p[j]=0;
  }
  void welcome() {
    wipe();
    ssid[0]=0;
    message=nullptr;
    page=Page::Welcome;
    count=selected=cursor=0;
    open=hidden=false;
  }
  void add(const char* name,bool unprotected) {
    if (!name || !*name || strlen(name)>32 || count==maxNetworks) return;
    for(int j=0;j<count;++j) if (!strcmp(networks[j].name,name)) return;
    strcpy(networks[count].name,name);
    networks[count++].open=unprotected;
  }
  void scanned() { page=Page::List; selected=0; }
  void edit(Page target) {
    page=target;
    cursor=0;
    message=nullptr;
  }
  void failed(const char* reason) {
    page=Page::Password;
    message=reason;
  }
  void saved() { wipe(); page=Page::Saved; }
  static int wrap(int value,int n) { return ((value%n)+n)%n; }
  bool typing() const { return page==Page::Password || page==Page::Name; }
  bool active() const { return page!=Page::Welcome; }
  bool expired(uint32_t now) const { return active() && page!=Page::Saved && now-lastInput>=180000; }
  const char* group() const {
    return cursor<26?"abc":cursor<52?"ABC":cursor<62?"123":"#+=";
  }
  bool validPassword() const {
    const size_t n=strlen(password);
    if (!n) return open || hidden;
    if (n<8 || n>64) return false;
    if (n==64 && strspn(password,"0123456789abcdefABCDEF")!=64) return false;
    return true;
  }
  Action input(int key,int steps,uint32_t now) {
    if (key==Released && !steps) return Action::None;
    lastInput=now;
    message=nullptr;
    if (page==Page::Welcome) {
      if (key==Check) return Action::Exit;
      if (key==Dial) { page=Page::Scanning; return Action::Scan; }
      return Action::None;
    }
    if (page==Page::Saved) return Action::None;
    if (page==Page::Joining) {
      if (key==Back) { failed("Cancelled. Edit or try again."); return Action::Cancel; }
      return Action::None;
    }
    if (page==Page::List || page==Page::Scanning) {
      if (key==Back) { welcome(); return Action::None; }
      if (page==Page::Scanning) return Action::None;
      selected=wrap(selected+steps,count+1);
      if (key==Erase) { count=0; page=Page::Scanning; return Action::Scan; }
      if (key==Dial || key==Check || key==Group) {
        wipe();
        hidden=(selected==count || key==Group);
        open=!hidden && networks[selected].open;
        strcpy(ssid,hidden?"":networks[selected].name);
        edit(hidden?Page::Name:Page::Password);
      }
      return Action::None;
    }
    const bool name=page==Page::Name;
    char* value=name?ssid:password;
    const size_t n=strlen(value);
    cursor=wrap(cursor+steps,keyCount);
    if (key==Back) {
      wipe();
      if (!name && hidden) edit(Page::Name);
      else { edit(Page::List); ssid[0]=0; }
    } else if (key==Group) {
      cursor=cursor<26?26:cursor<52?52:cursor<62?62:0;
    } else if (key==Erase && n) {
      value[n-1]=0;
    } else if (key==Dial && !(open && !name)) {
      if (n<(name?32u:64u)) { value[n]=keys[cursor]; value[n+1]=0; }
      else message="Full. Press 2 to delete.";
    } else if (key==Check) {
      if (name) {
        if (n) edit(Page::Password);
        else message="Enter a network name first.";
      } else if (!validPassword()) {
        message=n==64?"64 characters must be hex.":"Use at least 8 characters.";
      } else {
        page=Page::Joining;
        return Action::Connect;
      }
    }
    return Action::None;
  }
};
}
