#if ENABLE_MUSE_LMS
#include "MuseHA.h"
#include "MuseWake.h"
#include "sendspin_sink.h"
#include "MuseHAProto.h"
#include "MuseHASpeech.h"
#include "MuseDuplex.h"
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <atomic>
#include <mutex>
#include <esp_heap_caps.h>
#include <esp_random.h>
#include <mbedtls/base64.h>
#include <mdns.h>
#include <lwip/sockets.h>
#include <netinet/tcp.h>
extern "C" {
#include <noise/protocol/buffer.h>
#include <noise/protocol/handshakestate.h>
#include <noise/protocol/cipherstate.h>
}
extern WebServer captiveServer;

namespace MuseHA {
namespace {
constexpr char ns[]="muse-ha";
constexpr int port=6053;
enum class Stage { Idle, Starting, Sending, Thinking, Speaking, Drain, Holding, AutoCapture, Pending };
std::atomic<Stage> phase{Stage::Idle};
std::atomic<bool> configured{false}, online{false}, subscribed{false}, abortRun{false};
std::atomic<uint32_t> pressedAt{0};
std::atomic<unsigned> presses{0};
std::atomic<uint32_t> lastMusic{0};
std::mutex audioLock, uiLock;
Speech* audio=nullptr;
// Wake configuration persists, consent does not. Only the VOL GPIO can arm.
constexpr unsigned defaults=MuseWake::pack(0,0,1);
std::atomic<unsigned> prefsWake{defaults},eventWake{0};
std::atomic<bool> armed{false}, sampling{false},automatic{false},screenOk{false};
unsigned epoch=1,mask=0;
uint32_t lastTurn=0;
MuseWake::Endpoint endpoint{};
struct LocalSamples {
  Mono converter{};
  int16_t block[160]{};
  unsigned n=0;
} local;
void wakeMask(unsigned next) { // audioLock held
  if (next==mask) return;
  mask=next;
  local={};
  ++epoch;
  MuseWake::set(MuseWake::keyword(prefsWake),mask,epoch);
  sampling=mask!=0;
}
void disarm() {
  armed=false; wakeMask(0); eventWake=0;
  if (automatic) abortRun=true;
}

char message[256]{};
uint32_t shownAt=0;
char host[MDNS_NAME_BUF_LEN], mac[18];
bool advertised=false, running=false;
void show(const char* line) {
  std::lock_guard<std::mutex> guard(uiLock);
  snprintf(message,sizeof(message),"%s",line);
  for (auto& ch:message) if (ch && uint8_t(ch)<32) ch=' ';
  shownAt=millis();
}
// Only allocate while needed. No files or background audio stream.
void discardMic() {
  if (!audio->mic) return;
  memset(audio->mic,0,audio->writeMic*sizeof(int16_t));
  heap_caps_free(audio->mic);
  audio->mic=nullptr;
  audio->writeMic=audio->readMic=0;
}
void release(const char* reason) {
  {
    std::lock_guard<std::mutex> guard(audioLock);
    phase=Stage::Idle;
    lastTurn=millis(); wakeMask(0); local={}; automatic=false;
    discardMic();
    audio->clear();
  }
  if (reason) show(reason);
}
}
bool enabled() { return configured; }
bool connected() { return online; }
bool active() { return phase!=Stage::Idle; }
bool capturing() { return (phase==Stage::Holding || phase==Stage::AutoCapture) && !abortRun && configured && subscribed && millis()-pressedAt<15000U; }
unsigned wakeConfig() { return prefsWake; }
bool wakeArmed() { return armed; }
bool wakeListening() { return sampling; }
bool wantsSamples() { return capturing() || sampling; }
bool saveWake(unsigned w,unsigned a,unsigned s) {
  if (!MuseWake::valid(w,a,s)) return false;
  const unsigned value=MuseWake::pack(w,a,s);
  Preferences store;
  if (!store.begin(ns,false) || store.putUInt("wake",value)!=sizeof(uint32_t)) return false;
  std::lock_guard<std::mutex> guard(audioLock);
  disarm(); prefsWake=value;
  show("Wake mic OFF");
  return true;
}
namespace {
void hit(unsigned stamp,unsigned event) {
  std::lock_guard<std::mutex> guard(audioLock);
  if (!armed || !mask || epoch!=stamp || !screenOk || MuseDuplex::control.mode!=MuseDuplex::Mode::Off) return;
  if (!event) { disarm(); show("Wake failed   MIC OFF"); return; }
  if (!(mask&event)) return;
  wakeMask(0);
  lastTurn=millis();
  if (event==MuseWake::Stop) {
    if (automatic && active()) {
      abortRun=true;
      if (phase!=Stage::AutoCapture) return; // Stop the reply only
    }
    eventWake=4;
    return;
  }
  if (active()) return;
  const auto action=MuseWake::action(prefsWake);
  if (action) { eventWake=action; return; }
  if (!configured || !audio || !subscribed) { show("Assist unavailable"); return; }
  audio->mic=static_cast<int16_t*>(heap_caps_malloc(Speech::limit*sizeof(int16_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
  if (!audio->mic) { disarm(); show("Not enough memory   MIC OFF"); return; }
  audio->clear();
  automatic=true; abortRun=false; pressedAt=millis();
  endpoint={};
  phase=Stage::AutoCapture;
  if (MuseWake::stop(prefsWake)) wakeMask(MuseWake::Stop);
  show("MIC ON   Speak now   CHECK exits");
}
}
void toggleWake() {
  std::lock_guard<std::mutex> guard(audioLock);
  if (armed) { disarm(); show("Wake mic OFF"); return; }
  if (!MuseWake::keyword(prefsWake) || !screenOk || active() || MuseDuplex::control.mode!=MuseDuplex::Mode::Off) return;
  if (!MuseWake::start(hit)) { show("Low memory   MIC OFF"); return; }
  lastTurn=millis()-2000;
  armed=true;
  show("Local wake mic ON");
}
unsigned serviceWake(bool visible,bool audible) {
  screenOk=visible;
  if (!armed) return 0;
  std::unique_lock<std::mutex> guard(audioLock,std::try_to_lock);
  if (!guard) return 0;
  if (!armed) return 0;
  if (!visible || MuseDuplex::control.mode!=MuseDuplex::Mode::Off) {
    wakeMask(0); eventWake=0;
    if (automatic) cancel();
    return 0;
  }
  const unsigned action=eventWake.exchange(0);
  const auto c=prefsWake.load();
  const bool ready=MuseWake::action(c) || (configured && subscribed);
  unsigned next=0;
  if (phase==Stage::Idle && millis()-lastTurn>=1600) {
    if (ready) next|=MuseWake::Main;
    if (audible && MuseWake::stop(c)==2) next|=MuseWake::Stop;
  } else if (automatic && !abortRun && MuseWake::stop(c) &&
           (phase==Stage::AutoCapture || phase==Stage::Speaking || phase==Stage::Drain)) next=MuseWake::Stop;
  wakeMask(next);
  guard.unlock();
  if (action==4 && mn_sendspin_pause()) return 0;
  return action;
}

bool needsClock() {
  return (phase==Stage::Speaking || phase==Stage::Drain) && millis()-lastMusic.load()>55;
}
void voiceDown() {
  std::lock_guard<std::mutex> guard(audioLock);
  if (!configured || !audio || active()) return;
  if (!subscribed) { show("Assist unavailable"); return; }
  if (MuseDuplex::control.mode!=MuseDuplex::Mode::Off) { show("Stop sharing first"); return; }
  audio->mic=static_cast<int16_t*>(heap_caps_malloc(Speech::limit*sizeof(int16_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
  if (!audio->mic) { show("Assist: not enough memory"); return; }
  abortRun=false;
  pressedAt=millis();
  show("MIC ON   Release to send");
  wakeMask(0); automatic=false;
  phase=Stage::Holding;
}
void voiceUp() {
  std::lock_guard<std::mutex> guard(audioLock);
  if (phase!=Stage::Holding) return;
  if (!capturing() || audio->writeMic<1600) { cancel(); return; }
  phase=Stage::Pending;
  show("Sending to Assist...");
}
bool stationHold(unsigned index,uint32_t duration) {
  if (index>=4 || duration<1000 || !online) return false;
  presses.fetch_or(1U<<index);
  return true;
}
void cancel() { abortRun=true; }
bool banner(char* line,size_t size,bool& listening) {
  std::lock_guard<std::mutex> guard(uiLock);
  unsigned elapsed=millis()-shownAt;
  listening=capturing();
  if (!message[0] || (!active() && elapsed>5500)) {
    if (!armed) return false;
    const char* words[]={"Off","Okay Nabu","Hey Mycroft","Hey Jarvis"};
    snprintf(line,size,"Wake %s   VOL 3s off",sampling?words[MuseWake::keyword(prefsWake)]:"paused");
    return true;
  }
  const size_t n=strlen(message);
  size_t offset=n>32 && elapsed>1400 ? ((elapsed-1400)/140)%(n+8) : 0;
  if (offset>n-std::min(n,size_t(32))) offset=n-std::min(n,size_t(32));
  while (offset<n && (message[offset]&0xc0)==0x80) ++offset;
  snprintf(line,size,"%s",message+offset);
  return true;
}
void microphone(const uint8_t* stereo,size_t bytes) {
  if (!wantsSamples()) return;
  std::unique_lock<std::mutex> guard(audioLock,std::try_to_lock);
  if (!guard) return;
  if (MuseDuplex::control.mode!=MuseDuplex::Mode::Off) return;
  if (phase==Stage::Holding && capturing()) { audio->capture(stereo,bytes); return; }
  if (!armed || !screenOk || !wantsSamples()) return;
  local.converter.convert(stereo,bytes,[](int16_t sample) {
    local.block[local.n++]=sample;
    if (local.n!=160) return;
    local.n=0;
    if (mask) MuseWake::feed(local.block);
    if (phase!=Stage::AutoCapture || !capturing()) return;
    if (audio->writeMic+160>Speech::limit) { cancel(); return; }
    memcpy(audio->mic+audio->writeMic,local.block,sizeof(local.block));
    audio->writeMic+=160;
    switch (endpoint.update(local.block)) {
      case MuseWake::Endpoint::More: break;
      case MuseWake::Endpoint::Drop: cancel(); break;
      case MuseWake::Endpoint::Send:
        phase=Stage::Pending;
        show("Sending to Assist...");
        break;
    }
  }, phase==Stage::Idle && MuseWake::trackPolarity(MuseWake::keyword(prefsWake.load())));
}
bool render(uint32_t rate,int32_t* stereo,size_t frames,bool idle) {
  if (phase==Stage::Idle) return false;
  std::lock_guard<std::mutex> guard(audioLock);
  if (phase==Stage::Idle) return false;
  if (!idle) lastMusic=millis();
  else if (!needsClock() || !audio->queued()) return false;
  if (phase==Stage::Speaking || phase==Stage::Drain) audio->output(rate,stereo,frames);
  else memset(stereo,0,frames*8);
  return true;
}

namespace {
// One encrypted Home Assistant connection. Never accept plaintext or a default key.
struct Link {
  int fd=-1;
  NoiseCipherState *tx=nullptr,*rx=nullptr;
  uint8_t in[8192],out[1216];
  ~Link() {
    if (tx) noise_cipherstate_free(tx);
    if (rx) noise_cipherstate_free(rx);
    if (fd>=0) close(fd);
  }
  bool transfer(uint8_t* p,size_t n,bool write) {
    const uint32_t at=millis();
    while (n && configured && millis()-at<1800) {
      int done=write ? ::send(fd,p,n,0) : ::recv(fd,p,n,0);
      if (done<=0) return false;
      p+=done; n-=done;
    }
    return !n;
  }
  int readFrame() {
    uint8_t h[3];
    if (!transfer(h,3,false)) return -1;
    if (h[0]!=1) {
      // HA's manual setup starts with a plaintext probe. Require encryption.
      if (!rx) {
        ::recv(fd,in,sizeof(in),MSG_DONTWAIT);
        reject("Bad indicator byte");
      }
      return -1;
    }
    unsigned n=h[1]*256+h[2];
    return n<=sizeof(in) && transfer(in,n,false)?int(n):-1;
  }
  bool sendFrame(unsigned n) {
    out[0]=1; out[1]=n>>8; out[2]=n;
    return transfer(out,n+3,true);
  }
  void reject(const char* reason) {
    out[3]=1;
    memcpy(out+4,reason,strlen(reason));
    sendFrame(strlen(reason)+1);
  }
  bool handshake(const uint8_t* key) {
    if (readFrame()!=0) return false;
    out[3]=1;
    memcpy(out+4,host,strlen(host)+1);
    // Name-only hello is compatible with API 1.10. DeviceInfo supplies the MAC.
    if (!sendFrame(strlen(host)+2)) return false;
    const int n=readFrame();
    if (n<2 || n>256 || in[0]!=0) return false;
    NoiseHandshakeState* hs=nullptr;
    if (noise_handshakestate_new_by_name(&hs,"Noise_NNpsk0_25519_ChaChaPoly_SHA256",NOISE_ROLE_RESPONDER)) return false;
    static constexpr char prologue[]="NoiseAPIInit\0";
    NoiseBuffer msg,reply,payload;
    uint8_t empty[16];
    noise_buffer_set_input(msg,in+1,n-1);
    noise_buffer_set_output(payload,empty,sizeof(empty));
    noise_buffer_set_output(reply,out+4,sizeof(out)-4);
    out[3]=0;
    bool ok=!noise_handshakestate_set_prologue(hs,prologue,sizeof(prologue)) &&
        !noise_handshakestate_set_pre_shared_key(hs,key,32) &&
        !noise_handshakestate_start(hs) &&
        !noise_handshakestate_read_message(hs,&msg,&payload) && !payload.size &&
        !noise_handshakestate_write_message(hs,&reply,nullptr) &&
        !noise_handshakestate_split(hs,&tx,&rx);
    noise_handshakestate_free(hs);
    if (!ok) reject("Handshake MAC failure");
    return ok && sendFrame(reply.size+1);
  }
  Packet packet() { return {out+7,sizeof(out)-7-16}; }
  bool send(unsigned id,Packet body={nullptr,0}) {
    if (!body.valid || body.n>sizeof(out)-23) return false;
    out[3]=id>>8; out[4]=id; out[5]=body.n>>8; out[6]=body.n;
    NoiseBuffer data;
    noise_buffer_set_inout(data,out+3,body.n+4,sizeof(out)-3);
    return !noise_cipherstate_encrypt(tx,&data) && sendFrame(data.size);
  }
  int receive(Fields& fields) {
    const int n=readFrame();
    if (n<20) return -1;
    NoiseBuffer data;
    noise_buffer_set_inout(data,in,n,n);
    if (noise_cipherstate_decrypt(rx,&data) || data.size!=size_t(4+in[2]*256+in[3])) return -1;
    fields={in+4,data.size-4};
    return in[0]*256+in[1];
  }
};

// Event entities leave automations in HA. Text entities optionally bind the same
// holds to Music Assistant radio URIs without a YAML automation.
constexpr uint32_t firstKey=0x28410100;
constexpr uint32_t textKey=0x28410200;
const char* const names[]={"Music Assistant player","Station 1","Station 2","Station 3","Station 4"};
const char* const prefs[]={"player","radio1","radio2","radio3","radio4"};
struct Session {
  Link link;
  char values[5][241]{};
  bool states=false, services=false, hello=false;
  bool expectReply=false;
  uint32_t since=0,lastPacket=0;
  bool textState(unsigned i) {
    auto p=link.packet();
    p.key(1,textKey+i); p.text(2,values[i]);
    return link.send(98,p);
  }
  bool list() {
    for (unsigned i=0;i<4;i++) {
      auto p=link.packet();
      char label[32];
      snprintf(label,sizeof(label),"shortcut_%u",i+1);
      p.text(1,label); p.key(2,firstKey+i);
      snprintf(label,sizeof(label),"Shortcut %s",i==3?"CHECK":names[i+1]+8);
      p.text(3,label); p.text(8,"button"); p.text(9,"hold");
      if (!link.send(107,p)) return false;
    }
    for (unsigned i=0;i<5;i++) {
      auto p=link.packet();
      p.text(1,prefs[i]); p.key(2,textKey+i); p.text(3,names[i]);
      p.number(7,1); p.number(9,240);
      if (!link.send(97,p)) return false;
    }
    return link.send(19);
  }
  bool configure(Fields f) {
    uint32_t i=5;
    char value[241]{};
    while (f.next()) {
      if (f.field==1 && f.wire==5) i=f.number-textKey;
      if (f.field==2 && f.wire==2) {
        if (f.len>240 || memchr(f.data,0,f.len)) return false;
        f.copy(value,sizeof(value));
      }
    }
    if (!f.valid || i>=5) return false;
    if (i==0 && value[0] && (strncmp(value,"media_player.",13) || !value[13] ||
        strspn(value+13,"abcdefghijklmnopqrstuvwxyz0123456789_")!=strlen(value+13))) return textState(i);
    if (strcmp(value,values[i])) {
      Preferences nvs;
      if (nvs.begin(ns,false) && nvs.putString(prefs[i],value)==strlen(value))
        strcpy(values[i],value);
    }
    return textState(i);
  }
  bool press(unsigned i) {
    if (states) {
      auto p=link.packet();
      p.key(1,firstKey+i); p.text(2,"hold");
      if (!link.send(108,p)) return false;
    }
    if (services && values[0][0] && values[i+1][0]) {
      auto p=link.packet();
      p.text(1,"media_player.play_media");
      p.pair("entity_id",values[0]); p.pair("media_content_type","radio");
      p.pair("media_content_id",values[i+1]); p.pair("enqueue","replace");
      show("Station sent to HA");
      return link.send(35,p);
    }
    show("HA shortcut sent");
    return true;
  }
  void stage(Stage next) { since=millis(); phase=next; }
  bool event(Fields f) {
    if (phase==Stage::Idle || phase==Stage::Holding || phase==Stage::AutoCapture || phase==Stage::Pending) return true;
    unsigned type=0;
    char line[256]{};
    while (f.next()) {
      if (f.field==1) type=f.number;
      if (f.field!=2 || f.wire!=2) continue;
      Fields item{f.data,f.len};
      bool text=false;
      Fields value{};
      while (item.next()) {
        if (item.field==1) text=item.equals("text") || item.equals("speech");
        if (item.field==2 && item.wire==2) value=item;
      }
      if (!item.valid) return false;
      if (text && value.data) value.copy(line,sizeof(line));
    }
    if (!f.valid) return false;
    switch (type) {
      case 0: release("Assist error"); break;
      case 12: case 4: case 5:
        if (phase==Stage::Sending) {
          stage(Stage::Thinking);
          show(line[0]?line:"Thinking...");
        }
        break;
      case 6: case 7: case 8:
        if (phase==Stage::Sending) stage(Stage::Thinking);
        if (line[0]) show(line);
        if (type==8) expectReply=true;
        break;
      case 2: // RUN_END can precede the first audio frame.
        if (phase!=Stage::Speaking && phase!=Stage::Drain) {
          if (expectReply) stage(Stage::Thinking);
          else release(nullptr);
        }
        break;
      case 98: stage(Stage::Speaking); break;
      case 99: stage(Stage::Drain); break;
    }
    return true;
  }
  bool handle(int id,Fields f) {
    auto p=link.packet();
    if (!hello && id!=1) return false;
    switch (id) {
      case 1:
        hello=true;
        p.number(1,1); p.number(2,10); p.text(3,"Muse Radio Squeezelite"); p.text(4,host);
        return link.send(2,p);
      case 3: return link.send(4);
      case 5: link.send(6); return false;
      case 7: return link.send(8);
      case 9:
        p.text(2,host); p.text(3,mac); p.text(4,"2.0.30");
        p.text(6,"Muse Radio Squeezelite"); p.text(8,"raspiaudio.muse-squeezelite");
        p.text(9,"B30"); p.number(10,80); p.text(12,"RaspiAudio"); p.text(13,"Muse Radio");
        p.number(17,7); // VOICE_ASSISTANT | SPEAKER | API_AUDIO
        p.number(19,1);
        return link.send(10,p);
      case 11: return list();
      case 20:
        states=online=true;
        for (unsigned i=0;i<5;i++) if (!textState(i)) return false;
        return true;
      case 34: services=true; return true;
      case 99: return configure(f);
      case 89: {
        bool on=false,api=false;
        while (f.next()) {
          if (f.field==1) on=f.number;
          // api.proto calls the subscription bit 1. aioesphomeapi 46.x sends the
          // device API_AUDIO feature bit (4). Both mean encrypted API audio.
          if (f.field==2) api=(f.number & (1U|4U))!=0;
        }
        subscribed=f.valid && on && api;
        if (!subscribed && active()) cancel();
        return f.valid;
      }
      case 121: return link.send(122);
      case 91:
        if (phase!=Stage::Starting) return true;
        while (f.next()) if ((f.field==1 || f.field==2) && f.number) {
          release("Assist unavailable");
          return true;
        }
        if (!f.valid) return false;
        stage(Stage::Sending);
        show("Processing...");
        return true;
      case 92: return event(f);
      case 106:
        if (phase!=Stage::Speaking) return true;
        while (f.next()) if (f.field==1 && f.wire==2) {
          std::lock_guard<std::mutex> guard(audioLock);
          if (!audio->receive(f.data,f.len)) return false;
        }
        return f.valid;
      default: return true;
    }
  }
  bool tick() {
    const unsigned pending=presses.exchange(0);
    for (unsigned i=0;i<4;++i) if ((pending>>i)&1U && !press(i)) return false;
    const auto request=phase.load();
    if (request==Stage::Holding || request==Stage::AutoCapture || request==Stage::Pending) {
      if (abortRun || !subscribed || MuseDuplex::control.mode!=MuseDuplex::Mode::Off ||
          (request!=Stage::Pending && millis()-pressedAt>=15000U)) {
        release(abortRun?"Assist cancelled":"Assist timed out");
        return true;
      }
      if (request!=Stage::Pending) return true;
      // Start HA only after release so pauses while holding cannot end this turn.
      expectReply=false;
      stage(Stage::Starting);
      show("Connecting to Assist...");
      auto p=link.packet(); p.number(1,1); p.number(3,1);
      const uint8_t settings[]={8,2,16,24}; // noise suppression 2, AGC 24 dBFS
      p.bytes(4,settings,sizeof(settings));
      if (!link.send(90,p)) return false;
    }
    const Stage state=phase.load();
    if (state==Stage::Idle || state==Stage::Holding || state==Stage::AutoCapture || state==Stage::Pending) return true;
    uint32_t elapsed=millis()-since;
    if (abortRun || elapsed>(state==Stage::Starting?6000U:state==Stage::Sending?15000U:
          state==Stage::Drain?4000U:state==Stage::Thinking?30000U:90000U)) {
      release(abortRun?"Assist cancelled":"Assist timed out");
      return link.send(90);
    }
    if (state==Stage::Sending) {
      // Bound the burst so cancel and server events are handled promptly.
      for (int i=0;i<4 && !abortRun;i++) {
        const unsigned n=std::min(320U,audio->writeMic-audio->readMic);
        auto p=link.packet();
        if (!n) {
          p.number(2,1); // VoiceAssistantAudio.end, not a pipeline abort
          if (!link.send(106,p)) return false;
          discardMic();
          stage(Stage::Thinking);
          show("Thinking...");
          break;
        }
        int16_t block[320];
        if (!audio->take(block,n)) return false;
        p.bytes(1,block,n*sizeof(*block));
        if (!link.send(106,p)) return false;
      }
    } else if (state==Stage::Drain) {
      bool empty;
      { std::lock_guard<std::mutex> guard(audioLock); empty=!audio->queued(); }
      if (empty) release(nullptr);
    }
    return true;
  }
  void run(const uint8_t* key) {
    timeval timeout{1,0};
    int one=1;
    setsockopt(link.fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof(timeout));
    setsockopt(link.fd,SOL_SOCKET,SO_SNDTIMEO,&timeout,sizeof(timeout));
    setsockopt(link.fd,IPPROTO_TCP,TCP_NODELAY,&one,sizeof(one));
    if (!link.handshake(key)) return;
    Preferences nvs;
    if (nvs.begin(ns,true)) {
      for (unsigned i=0;i<5;i++) nvs.getString(prefs[i],values[i],sizeof(values[i]));
      nvs.end();
    }
    lastPacket=millis();
    while (configured && WiFi.status()==WL_CONNECTED && millis()-lastPacket<75000 && tick()) {
      fd_set set;
      FD_ZERO(&set); FD_SET(link.fd,&set);
      timeval wait{0,active()?6000:60000};
      const int count=select(link.fd+1,&set,nullptr,nullptr,&wait);
      if (count<0) break;
      if (!count) continue;
      Fields f{};
      int id=link.receive(f);
      if (id<0 || !handle(id,f)) break;
      lastPacket=millis();
    }
  }
};

bool loadKey(uint8_t* key) {
  Preferences store;
  return store.begin(ns,true) && store.getBytesLength("api")==32 && store.getBytes("api",key,32)==32;
}
void server(void*) {
  uint8_t key[32]{};
  while (true) {
    if (!configured || WiFi.status()!=WL_CONNECTED || !loadKey(key)) {
      if (advertised) { mdns_service_remove("_esphomelib","_tcp"); advertised=false; }
      memset(key,0,sizeof(key));
      delay(500);
      continue;
    }
    const int listener=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if (listener<0) { delay(3000); continue; }
    int one=1;
    setsockopt(listener,SOL_SOCKET,SO_REUSEADDR,&one,sizeof(one));
    sockaddr_in addr{};
    addr.sin_family=AF_INET;
    addr.sin_port=htons(port);
    addr.sin_addr.s_addr=uint32_t(WiFi.localIP());
    if (!bind(listener,reinterpret_cast<sockaddr*>(&addr),sizeof(addr)) && !listen(listener,1)) {
      while (configured && WiFi.status()==WL_CONNECTED && addr.sin_addr.s_addr==uint32_t(WiFi.localIP())) {
        if (!advertised) {
          String id=mac;
          id.replace(":","");
          id.toLowerCase();
          mdns_txt_item_t txt[]={{"mac",id.c_str()},{"version","2.0.30"},
              {"platform","ESP32"},{"board","esp32-s3"},{"api_encryption","Noise_NNpsk0_25519_ChaChaPoly_SHA256"},
              {"friendly_name","Muse Radio"}};
          advertised=mdns_service_add(host,"_esphomelib","_tcp",port,txt,6)==ESP_OK;
        }
        fd_set set;
        FD_ZERO(&set); FD_SET(listener,&set);
        timeval t{0,500000};
        int count=select(listener+1,&set,nullptr,nullptr,&t);
        if (count<0) break;
        if (!count) continue;
        int fd=accept(listener,nullptr,nullptr);
        if (fd<0) continue;
        auto* mem=heap_caps_malloc(sizeof(Session),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
        if (!mem) { close(fd); continue; }
        auto* session=new(mem) Session{};
        session->link.fd=fd;
        session->run(key);
        online=false; subscribed=false; presses=0;
        if (phase!=Stage::Idle) release("Assist disconnected");
        session->~Session();
        free(mem);
        delay(100);
      }
    }
    close(listener);
    delay(500);
  }
}
}
void begin() {
  uint8_t key[32]{};
  Preferences prefs;
  unsigned v=prefs.begin(ns,true)?prefs.getUInt("wake",defaults):defaults;
  if (MuseWake::valid(MuseWake::keyword(v),MuseWake::action(v),MuseWake::stop(v))) prefsWake=v;
  configured=loadKey(key);
  memset(key,0,sizeof(key));
  if (!configured || running) return;
  uint8_t bytes[6];
  WiFi.macAddress(bytes);
  if (mdns_hostname_get(host)!=ESP_OK || !host[0])
    snprintf(host,sizeof(host),"muse-radio-%02x%02x%02x",bytes[3],bytes[4],bytes[5]);
  WiFi.macAddress().toCharArray(mac,sizeof(mac));
  if (!audio) {
    void* mem=heap_caps_malloc(sizeof(Speech),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if (mem) audio=new(mem) Speech{};
  }
  running=audio && xTaskCreate(server,"muse-ha",8192,nullptr,3,nullptr)==pdPASS;
  if (!running) { configured=false; show("HA low memory"); }
}
void settings() {
  auto& web=captiveServer;
  web.sendHeader("Cache-Control","no-store");
  if (web.client().remoteIP()!=IPAddress(127,0,0,1)) {
    web.send(403,"text/plain","Use System over USB to manage the encryption key.");
    return;
  }
  const String op=web.arg("action");
  if (op=="off") {
    Preferences store;
    if (store.begin(ns,false) && store.clear()) {
      std::lock_guard<std::mutex> guard(audioLock);
      disarm(); prefsWake=defaults; configured=false; cancel();
      web.send(200,"application/json","{}");
      return;
    }
  } else if (op=="pair") {
    uint8_t key[32]{};
    bool ok=loadKey(key);
    if (!ok) {
      esp_fill_random(key,sizeof(key));
      Preferences store;
      ok=store.begin(ns,false) && store.putBytes("api",key,32)==32;
    }
    unsigned char encoded[48]{};
    size_t written=0;
    if (ok && !mbedtls_base64_encode(encoded,sizeof(encoded),&written,key,sizeof(key))) {
      web.send(200,"application/json",String("{\"key\":\"")+(char*)encoded+"\"}");
      return;
    }
  }
  web.send(500,"text/plain","Could not update Home Assistant pairing");
}
}
#endif
