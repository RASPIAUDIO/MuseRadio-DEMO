#if ENABLE_MUSE_LMS
#include "MuseMultiroom.h"
#include "MuseGroup.h"
#include "MuseGroupLink.h"
#include "MusePairing.h"
#include <WiFi.h>
#include <lwip/sockets.h>
#include <esp_random.h>
#include <atomic>
#include <mutex>

namespace {
std::mutex linkMutex;
char identity[44]{}, expected[20]{}, displayPin[7]{};
MusePairing::Prompt external;
std::atomic<bool> watch{}, receiving{}, cancelWindow{};
bool leaving{};

void forgetRequest() {
  std::lock_guard<std::mutex> lock(linkMutex);
  if(watch && !receiving) {
    cancelWindow=true;
    watch=false;
    displayPin[0]=expected[0]=0;
  }
}
}

namespace MuseGroupLink {
void ready(const char* clientId) {
  std::lock_guard<std::mutex> lock(linkMutex);
  snprintf(identity,sizeof identity,"%s",clientId);
  receiving=watch=leaving=false;
  displayPin[0]=expected[0]=0;
  external.clear();
}
void code(const char* digits) {
  std::lock_guard<std::mutex> lock(linkMutex);
  // Keep the existing Join group screen in charge of a pending invitation.
  // All other requests (including Music Assistant) go to the local UI only.
  external.clear();
  memset(displayPin,0,sizeof displayPin);
  if(!MusePairing::valid(digits)) return;
  if(watch && !receiving) memcpy(displayPin,digits,7);
  else external.show(digits,millis());
}
bool externalCode(char (&digits)[7]) {
  std::lock_guard<std::mutex> lock(linkMutex);
  return external.read(digits,millis());
}
bool watching() { return watch; }
bool takeCancel() { return cancelWindow.exchange(false); }
bool tick(const char* name,bool playing) {
  std::lock_guard<std::mutex> lock(linkMutex);
  if(!watch) return false;
  const bool matches=!strcmp(name,expected);
  // An unrelated Music Assistant session is never disconnected on Leave.
  if(matches && playing && !leaving) {
    receiving=true;
    displayPin[0]=0;
  } else if(receiving && (!matches || leaving || !playing)) {
    const bool disconnect=leaving && matches;
    receiving=watch=leaving=false;
    expected[0]=displayPin[0]=0;
    return disconnect;
  }
  return false;
}
}

namespace Multiroom {
namespace {
// Discovery is deliberately short-lived and IPv4 link-local in scope.
// Offers are broadcast. Requests go only to the selected host, naming its
// fresh invitation and the player's public Sendspin identity. Neither packet
// can start audio. That also requires a click and normal Sendspin pairing.
constexpr uint16_t port=48928;
int sock=-1;
uint32_t local{},mask{},invite{},started{},lastSend{},lastTick{};
bool localAttempt{};
void shutdownScan() {
  if(sock>=0) { ::close(sock); sock=-1; }
  invite=0;
}
void reset() {
  shutdownScan();
  forgetRequest();
  if(localAttempt && !MuseGroup::wakePaused()) MuseGroup::stop();
  localAttempt=false;
}
bool listenLocal() {
  shutdownScan();
  local=uint32_t(WiFi.localIP());
  mask=uint32_t(WiFi.subnetMask());
  if(!local || !mask) return false;
  sock=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
  if(sock<0) return false;
  sockaddr_in a{};
  a.sin_family=AF_INET;
  a.sin_port=htons(port);
  int yes=1;
  if(setsockopt(sock,SOL_SOCKET,SO_BROADCAST,&yes,sizeof yes) ||
     bind(sock,reinterpret_cast<sockaddr*>(&a),sizeof a)) {
    shutdownScan(); return false;
  }
  return true;
}
void sendTo(uint32_t ip,const char* text) {
  sockaddr_in a{};
  a.sin_family=AF_INET;
  a.sin_addr.s_addr=ip;
  a.sin_port=htons(port);
  sendto(sock,text,strlen(text),MSG_DONTWAIT,reinterpret_cast<sockaddr*>(&a),sizeof a);
}
void groupName(char* out,size_t len,uint32_t id) {
  snprintf(out,len,"Muse-%08lX",(unsigned long)id);
}
bool scan(Panel& p,uint32_t now) {
  bool changed=p.prune(now);
  if(now-lastSend>=850 && (p.page==Page::Create || p.page==Page::Request)) {
    lastSend=now;
    char buf[64];
    if(p.page==Page::Create) {
      snprintf(buf,sizeof buf,"MR57+%08lX",(unsigned long)invite);
      sendTo(local|~mask,buf);
    } else {
      { std::lock_guard<std::mutex> lock(linkMutex);
        snprintf(buf,sizeof buf,"MR57?%08lX%s",(unsigned long)p.chosen.invite,identity); }
      sendTo(p.chosen.ip,buf);
    }
  }
  if(!p.browsing()) return changed;
  for(int n=0;n<5;++n) {
    sockaddr_in a{};
    socklen_t len=sizeof a;
    char buf[65]{};
    const int size=recvfrom(sock,buf,sizeof buf-1,MSG_DONTWAIT,reinterpret_cast<sockaddr*>(&a),&len);
    if(size<0) break;
    Peer peer{};
    peer.ip=a.sin_addr.s_addr;
    if(peer.ip==local || (peer.ip&mask)!=(local&mask) || !(peer.ip&~mask) ||
       !(~peer.ip&~mask) || a.sin_port!=htons(port)) continue;
    const bool host=p.page==Page::Create;
    if(size!=(host?56:13) || memcmp(buf,host?"MR57?":"MR57+",5)) continue;
    if(host) {
      if(strspn(buf+13,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")!=43) continue;
      memcpy(peer.id,buf+13,43);
    }
    buf[13]=0;
    if(strspn(buf+5,"0123456789ABCDEF")!=8) continue;
    peer.invite=uint32_t(strtoul(buf+5,nullptr,16));
    if(!peer.invite || (host && peer.invite!=invite)) continue;
    peer.seen=now;
    changed|=p.observe(peer);
  }
  return changed;
}
}
void close(Panel& p) {
  reset();
  p={};
}

bool service(Panel& p,uint32_t now) {
  using namespace MuseGroup;
  const Action a=p.action;
  p.action=Action::None;
  if(a==Action::Cancel || !p.open()) { reset(); return true; }
  auto notice=[&](const char* msg) {
    reset(); p.set(Page::Notice,msg); p.label[0]=0; return true;
  };
  if(a==Action::Stop) { stop(); return true; }
  if(a==Action::Leave) {
    std::lock_guard<std::mutex> lock(linkMutex);
    leaving=receiving.load();
    return true;
  }
  if(a==Action::None && p.page!=Page::Main && uint32_t(now-lastTick)<80) return false;
  lastTick=now;
  if(p.page==Page::Notice) return false;
  if(p.page==Page::Active) {
    if(p.player?receiving.load():isRunning()) return false;
    return notice("Group ended");
  }
  if(p.page==Page::Main && !receiving && !isRunning()) {
    if(p.label[0]) { p.label[0]=0; return true; }
    return false;
  }
  if(receiving || (isRunning() && (!localAttempt || wakePaused()))) {
    shutdownScan();
    localAttempt=false;
    p.player=receiving.load();
    p.set(Page::Active);
    return true;
  }
  if(WiFi.status()!=WL_CONNECTED) return notice("Connect Wi-Fi first");
  if(a==Action::Host || a==Action::Search) {
    if(!listenLocal()) return notice("Discovery unavailable");
    started=now; lastSend=now-1000;
    if(a==Action::Host) {
      invite=esp_random()|1U;
      groupName(p.label,sizeof p.label,invite);
    } else {
      { std::lock_guard<std::mutex> lock(linkMutex);
        if(strlen(identity)==43) snprintf(p.label,sizeof p.label,"Muse-%.5s",identity); }
      if(!p.label[0]) return notice("Enable Sendspin first");
    }
  } else if(a==Action::Ask || a==Action::Accept) {
    if(now-p.chosen.seen>=4000) return notice("Invitation expired");
    started=now; lastSend=now-1000;
    if(a==Action::Ask) {
      std::lock_guard<std::mutex> lock(linkMutex);
      groupName(expected,sizeof expected,p.chosen.invite);
      displayPin[0]=0;
      leaving=false; watch=true;
    } else {
      shutdownScan();
      if(!startNearby(IPAddress(p.chosen.ip).toString().c_str(),p.chosen.id,p.label))
        return notice("Cannot start group");
      localAttempt=true;
    }
  } else if(a==Action::Submit) {
    if(!enterCode(p.pin)) return notice("Pairing expired");
    p.set(Page::Connect,"Checking code...");
  }
  if(p.pending() && now-started>=110000) return notice("Group timed out");
  if(sock>=0 && (local!=uint32_t(WiFi.localIP()) || mask!=uint32_t(WiFi.subnetMask())))
    return notice("Wi-Fi changed");
  if(localAttempt) {
    if(!isRunning()) return notice(description());
    if(p.page==Page::Connect && needsCode()) { p.set(Page::Digits); return true; }
    if(p.page==Page::Connect && strcmp(p.note,description())) {
      snprintf(p.note,sizeof p.note,"%s",description()); return true;
    }
  }
  bool changed=sock>=0 && scan(p,now);
  if(p.page==Page::Request) {
    std::lock_guard<std::mutex> lock(linkMutex);
    if(strcmp(displayPin,p.pin)) { memcpy(p.pin,displayPin,7); changed=true; }
  }
  return changed;
}
} // namespace Multiroom
#endif
