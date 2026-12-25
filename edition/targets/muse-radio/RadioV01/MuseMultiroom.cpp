#if ENABLE_MUSE_LMS
#include "MuseMultiroom.h"
#include "MuseGroup.h"
#include "MuseGroupLink.h"
#include "MusePairing.h"
#include <WiFi.h>
#include <lwip/sockets.h>
#include <esp_random.h>
#include <nvs.h>
#include "AudioModeController.h"
#include <atomic>
#include <mutex>

namespace {
std::mutex linkMutex;
char identity[44]{}, expected[20]{}, displayPin[7]{};
MusePairing::Prompt external;
std::atomic<bool> watch{}, receiving{}, cancelWindow{};
bool leaving{};
std::atomic<bool> automatic{true};
MuseNearby::Guest selected;
constexpr uint16_t speakerPort=48930;
void forgetGuest() {
  selected={};
  receiving=watch=leaving=false;
}

void forgetRequest() {
  std::lock_guard<std::mutex> lock(linkMutex);
  if(watch && !receiving && !selected.id[0]) {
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
  forgetGuest();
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
  if(watch && !receiving && !selected.id[0]) memcpy(displayPin,digits,7);
  else external.show(digits,millis());
}
bool externalCode(char (&digits)[7]) {
  std::lock_guard<std::mutex> lock(linkMutex);
  return external.read(digits,millis());
}
bool watching() { return watch; }
bool listening() { return receiving; }
bool discoverable() { return automatic; }
bool guest(const char* id) {
  std::lock_guard<std::mutex> lock(linkMutex);
  return automatic && !leaving && selected.allows(id,millis(),receiving);
}
bool takeCancel() { return cancelWindow.exchange(false); }
bool tick(const char* name,const char* id,bool paired,bool playing) {
  std::lock_guard<std::mutex> lock(linkMutex);
  if(!watch) return false;
  const bool quick=selected.id[0];
  const bool matches=quick?!strcmp(selected.id,id):paired && !strcmp(name,expected);
  if(quick && (!automatic || (!receiving && !selected.pending(millis())))) {
    forgetGuest();
    return matches;
  }
  // An unrelated Music Assistant session is never disconnected on Leave.
  if(matches && playing && !leaving) {
    receiving=true;
    displayPin[0]=0;
  } else if(receiving && (!matches || leaving || !playing)) {
    const bool disconnect=leaving && matches;
    forgetGuest();
    expected[0]=displayPin[0]=0;
    return disconnect;
  }
  return false;
}

// Separate socket in the outbound server task. A dropped reply is safe to
// retry. Do not send audio to an address that now belongs to another device.
bool invitePlayer(uint32_t ip,uint32_t ticket,const char* playerId,const char* serverId) {
  if(!MuseNearby::validId(serverId)) return false;
  int fd=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
  if(fd<0) return false;
  sockaddr_in dest{};
  dest.sin_family=AF_INET;
  dest.sin_port=htons(speakerPort);
  dest.sin_addr.s_addr=ip;
  char request[57];
  snprintf(request,sizeof request,"MR60!%08lX%s",(unsigned long)ticket,serverId);
  bool ok=false;
  for(int n=0;n<40 && !ok;n++) {
    if(n%8==0) sendto(fd,request,56,MSG_DONTWAIT,reinterpret_cast<sockaddr*>(&dest),sizeof dest);
    vTaskDelay(pdMS_TO_TICKS(50));
    char reply[58]{};
    sockaddr_in peer{}; socklen_t len=sizeof peer;
    ok=recvfrom(fd,reply,sizeof reply-1,MSG_DONTWAIT,reinterpret_cast<sockaddr*>(&peer),&len)==56 &&
       peer.sin_addr.s_addr==ip && peer.sin_port==dest.sin_port &&
       !memcmp(reply,"MR60=",5) && MuseNearby::ticket(reply+5)==ticket && !strcmp(reply+13,playerId);
  }
  ::close(fd);
  return ok;
}
}

namespace Multiroom {
namespace {
// Manual compatibility path for older radios.
// Offers are broadcast. Requests go only to the selected host, naming its
// fresh invitation and the player's public Sendspin identity. Neither packet
// can start audio. That also requires a click and normal Sendspin pairing.
constexpr uint16_t port=48928;
int sock=-1;
uint32_t local{},mask{},invite{},started{},lastSend{},lastTick{};
bool localAttempt{};
int listener=-1;
MuseNearby::Offer offers[5]{};
void stopListener() {
  if(listener<0) return;
  ::close(listener); listener=-1;
  for(auto& o:offers) o={};
}
void loadSettings() {
  nvs_handle_t h{};
  if(nvs_open("muse_multi",NVS_READONLY,&h)!=ESP_OK) return;
  uint8_t value{};
  if(nvs_get_u8(h,"visible",&value)==ESP_OK) automatic=value!=0;
  if(nvs_get_u8(h,"channels",&value)==ESP_OK && value<=2)
    MuseGroup::setRoute(MuseNearby::Route(value));
  nvs_close(h);
}
bool save(const char* key,uint8_t value) {
  nvs_handle_t h{};
  if(nvs_open("muse_multi",NVS_READWRITE,&h)!=ESP_OK) return false;
  bool ok=nvs_set_u8(h,key,value)==ESP_OK && nvs_commit(h)==ESP_OK;
  nvs_close(h);
  return ok;
}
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
void sendTo(uint32_t ip,const char* text,uint16_t target=port) {
  sockaddr_in a{};
  a.sin_family=AF_INET;
  a.sin_addr.s_addr=ip;
  a.sin_port=htons(target);
  sendto(sock,text,strlen(text),MSG_DONTWAIT,reinterpret_cast<sockaddr*>(&a),sizeof a);
}
void groupName(char* out,size_t len,uint32_t id) {
  snprintf(out,len,"Muse-%08lX",(unsigned long)id);
}
bool scan(Panel& p,uint32_t now) {
  bool changed=p.prune(now);
  if(now-lastSend>=850 && (p.page==Page::Create || p.page==Page::Request || p.page==Page::Nearby)) {
    lastSend=now;
    char buf[64];
    if(p.page==Page::Nearby) {
      sendTo(local|~mask,"MR60?",speakerPort);
    } else if(p.page==Page::Create) {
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
       !(~peer.ip&~mask) || a.sin_port!=htons(p.page==Page::Nearby?speakerPort:port)) continue;
    if(p.page==Page::Nearby) {
      if(size!=56 || memcmp(buf,"MR60+",5) || !MuseNearby::validId(buf+13)) continue;
      peer.invite=MuseNearby::ticket(buf+5);
      if(!peer.invite) continue;
      memcpy(peer.id,buf+13,44);
      peer.seen=now;
      changed|=p.observe(peer);
      continue;
    }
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

// Passive while the menu is closed. No polling of neighbours, server or
// audio FIFO at boot. Only the radio whose user opens Share with... scans.
void background(bool online,uint32_t now) {
  static bool loaded=false;
  static uint32_t last{},addr{},netmask{},retry{};
  if(!loaded) { loadSettings(); loaded=true; }
  if(uint32_t(now-last)<160) return;
  last=now;
  if(!automatic || !online || sock>=0 || MuseGroup::isRunning() ||
     WiFi.status()!=WL_CONNECTED || receiving || audioModeCurrent()==AudioMode::Sendspin) {
    stopListener(); return;
  }
  uint32_t ip=uint32_t(WiFi.localIP()), subnet=uint32_t(WiFi.subnetMask());
  if(ip!=addr || subnet!=netmask) { stopListener(); addr=ip; netmask=subnet; }
  if(!ip || !subnet) return;
  {
    std::lock_guard<std::mutex> lock(linkMutex);
    if(!identity[0] || (watch && !selected.id[0])) { stopListener(); return; }
  }
  if(listener<0) {
    if(retry && uint32_t(now-retry)<3000) return;
    retry=now;
    listener=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    if(listener<0) return;
    sockaddr_in lan{};
    lan.sin_family=AF_INET; lan.sin_port=htons(speakerPort);
    // INADDR_ANY receives subnet broadcasts. Validate the STA subnet below.
    if(bind(listener,reinterpret_cast<sockaddr*>(&lan),sizeof lan)) { stopListener(); return; }
    retry=0;
  }
  for(int n=0;n<4;++n) {
    sockaddr_in peer{}; socklen_t len=sizeof peer;
    char msg[58]{};
    int size=recvfrom(listener,msg,sizeof msg-1,MSG_DONTWAIT,reinterpret_cast<sockaddr*>(&peer),&len);
    if(size<0) break;
    uint32_t from=peer.sin_addr.s_addr;
    if(from==addr || (from&netmask)!=(addr&netmask) || !(from&~netmask) || !(~from&~netmask) ||
       !peer.sin_port || uint8_t(from)>=224 || !uint8_t(from) || uint8_t(from)==127) continue;
    bool query=size==5 && !memcmp(msg,"MR60?",5) && peer.sin_port==htons(port);
    if(!query && (size!=56 || memcmp(msg,"MR60!",5) || !MuseNearby::validId(msg+13))) continue;
    auto* offer=&offers[0];
    for(auto& o:offers) {
      if(o.ip==from) { offer=&o; break; }
      if(!o.ip || uint32_t(now-o.seen)>uint32_t(now-offer->seen)) offer=&o;
    }
    char reply[57];
    {
      std::lock_guard<std::mutex> lock(linkMutex);
      if(!identity[0] || MuseGroup::isRunning() || receiving || (watch && !selected.id[0])) continue;
      if(query) {
        if(watch) continue;
        if(!offer->matches(from,offer->nonce,now)) *offer={from,esp_random()|1U,now};
        offer->seen=now;
      } else {
        if(!offer->matches(from,MuseNearby::ticket(msg+5),now)) continue;
        if(watch && strcmp(selected.id,msg+13)) continue;
        if(!watch) {
          selected.set(msg+13,now);
          watch=true; leaving=false;
        }
      }
      snprintf(reply,sizeof reply,"MR60%c%08lX%s",query?'+':'=',(unsigned long)offer->nonce,identity);
    }
    sendto(listener,reply,56,MSG_DONTWAIT,reinterpret_cast<sockaddr*>(&peer),len);
  }
}

bool service(Panel& p,uint32_t now) {
  using namespace MuseGroup;
  const Action a=p.action;
  p.action=Action::None;
  p.discovery=automatic;
  p.route=route();
  if(a==Action::Cancel || !p.open()) { reset(); return true; }
  auto notice=[&](const char* msg) {
    reset(); p.set(Page::Notice,msg); p.label[0]=0; return true;
  };
  if(a==Action::Stop) { stop(); return true; }
  if(a==Action::Toggle) {
    if(!save("visible",!p.discovery)) return notice("Cannot save setting");
    automatic=p.discovery=!p.discovery;
    if(!p.discovery) stopListener();
    return true;
  }
  if(a==Action::Channels) {
    auto next=MuseNearby::next(p.route);
    if(!save("channels",uint8_t(next))) return notice("Cannot save setting");
    setRoute(next); p.route=next;
    return true;
  }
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
  if((p.page==Page::Main || p.page==Page::Manual) && !receiving && !isRunning()) {
    std::lock_guard<std::mutex> lock(linkMutex);
    char label[16]{};
    if(identity[0]) snprintf(label,sizeof label,"Muse-%.5s",identity);
    if(!strcmp(p.label,label)) return false;
    snprintf(p.label,sizeof p.label,"%s",label); return true;
  }
  if(receiving || (isRunning() && (!localAttempt || wakePaused()))) {
    shutdownScan();
    localAttempt=false;
    p.player=receiving.load();
    p.set(Page::Active);
    return true;
  }
  if(WiFi.status()!=WL_CONNECTED) return notice("Connect Wi-Fi first");
  if(a==Action::Host || a==Action::Search || a==Action::Scan) {
    if(watch) return notice("Speaker busy");
    stopListener();
    if(!listenLocal()) return notice("Discovery unavailable");
    started=now; lastSend=now-1000;
    if(a==Action::Host) {
      invite=esp_random()|1U;
      groupName(p.label,sizeof p.label,invite);
    } else if(a==Action::Search) {
      { std::lock_guard<std::mutex> lock(linkMutex);
        if(strlen(identity)==43) snprintf(p.label,sizeof p.label,"Muse-%.5s",identity); }
      if(!p.label[0]) return notice("Enable Sendspin first");
    }
  } else if(a==Action::Ask || a==Action::Accept || a==Action::Share) {
    if(now-p.chosen.seen>=4000) return notice("Invitation expired");
    started=now; lastSend=now-1000;
    if(a==Action::Ask) {
      std::lock_guard<std::mutex> lock(linkMutex);
      groupName(expected,sizeof expected,p.chosen.invite);
      displayPin[0]=0;
      leaving=false; watch=true;
    } else {
      shutdownScan();
      const bool quick=a==Action::Share;
      const char* name=p.label[0]?p.label:"Muse Radio";
      if(!startNearby(IPAddress(p.chosen.ip).toString().c_str(),p.chosen.id,name,quick?p.chosen.invite:0))
        return notice("Cannot start group");
      if(quick) snprintf(p.label,sizeof p.label,"Muse-%.5s",p.chosen.id);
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
