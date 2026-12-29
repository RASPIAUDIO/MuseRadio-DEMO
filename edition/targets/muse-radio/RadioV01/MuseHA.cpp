#if ENABLE_MUSE_LMS
#include "MuseHA.h"
#include "MuseGroup.h"
#include "MuseWake.h"
#include "sendspin_sink.h"
#include "MuseHAProto.h"
#include "MuseRadioButtons.h"
#if __has_include("MuseVersion.h")
#include "MuseVersion.h"
#define MUSE_HA_TEXT_(x) #x
#define MUSE_HA_TEXT(x) MUSE_HA_TEXT_(x)
#endif
#include "MuseHASpeech.h"
#include "MuseWakeSound.h"
#include "MuseDuplex.h"
#include <Arduino.h>
#include <WiFi.h>
#include "MuseAnnounce.h"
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
enum class Stage { Idle, Starting, Sending, Thinking, Speaking, Drain, Holding, AutoCapture, Pending, Broadcast };
std::atomic<Stage> phase{Stage::Idle};
std::atomic<bool> configured{false}, online{false}, subscribed{false}, abortRun{false};
std::atomic<uint32_t> pressedAt{0};
std::atomic<uint32_t> lastMicTx{0};
std::atomic<unsigned> presses{0};
std::atomic<uint32_t> lastMusic{0};
std::mutex audioLock, uiLock;
Speech* audio=nullptr;
// Local consent survives restart. Remote voice changes require confirmation on the radio.
constexpr unsigned defaults=MuseWake::pack(0,0,1);
std::atomic<unsigned> replies{0},followups{0};
std::atomic<bool> continuing{false};
std::atomic<unsigned> prefsWake{defaults},eventWake{0};
WakeSound cue{}; // audioLock, shared by the program and idle renderers
std::atomic<bool> cueActive{false};
std::atomic<unsigned> cueCount{0};
void startWakeSound() {
  cue={};
  cueActive=MuseWake::sound(prefsWake);
}
std::atomic<bool> armed{false}, sampling{false},automatic{false},screenOk{false};
unsigned epoch=1,mask=0;
Timers timers{};
Overlay overlay{};
std::atomic<bool> negotiated{false},quick{false},overlayClock{false},refresh{false};
std::atomic<unsigned> announced{0},failed{0},displayed{0},alarms{0};
Preroll* history=nullptr;
unsigned historyBytes=0,confidence=0;
const char* const phrases[]={"Off","Okay Nabu","Hey Mycroft","Hey Jarvis"};
const char* const ids[]={"","okay_nabu","hey_mycroft","hey_jarvis"};
void eraseHistory() { // audioLock
  if (history) {
    explicit_bzero(history,sizeof(*history));
    free(history); history=nullptr;
  }
}
bool willing(unsigned c) {
  return MuseWake::verify(c) && MuseWake::keyword(c) && !MuseWake::action(c);
}
uint32_t lastTurn=0;
MuseWake::Endpoint endpoint{};
struct LocalSamples {
  Mono converter{};
  int16_t block[160]{};
  unsigned n=0;
} local;
void wakeMask(unsigned next) { // audioLock held
  bool needHistory=(next&MuseWake::Main) && willing(prefsWake) && negotiated;
  if (!needHistory) eraseHistory();
  if (next==mask) return;
  if (needHistory && !history) {
    auto* p=heap_caps_malloc(sizeof(Preroll),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if (p) history=new(p) Preroll{};
  }
  mask=next;
  local={};
  ++epoch;
  MuseWake::set(MuseWake::keyword(prefsWake),mask,epoch,MuseWake::level(prefsWake));
  sampling=mask!=0;
}
void disarm() {
  armed=false; wakeMask(0); eventWake=0;
  if (automatic) abortRun=true;
}
void hit(unsigned stamp,unsigned event);
bool writeWake(unsigned value) { // audioLock serializes local, remote and VOL edits
  Preferences store;
  return store.begin(ns,false) && store.putUInt("wake",value)==sizeof(value);
}
void armLocal() {
  lastTurn=millis()-2000;
  armed=true;
}

char message[256]{};
uint32_t shownAt=0,showTime=5500;
char host[MDNS_NAME_BUF_LEN], mac[18];
bool advertised=false, running=false;
bool timerFinished=false;
void show(const char* line,unsigned duration=5500,bool finished=false) {
  std::lock_guard<std::mutex> guard(uiLock);
  snprintf(message,sizeof(message),"%s",line);
  for (auto& ch:message) if (ch && uint8_t(ch)<32) ch=' ';
  shownAt=millis(); showTime=duration; timerFinished=finished;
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
    phase=Stage::Idle; quick=false; historyBytes=0; overlay={}; overlayClock=false; cueActive=false;
    lastTurn=millis(); wakeMask(0); local={}; automatic=false; continuing=false;
    discardMic();
    audio->clear();
  }
  if (reason) show(reason);
}
}
bool enabled() { return configured; }
bool connected() { return online; }
bool active() { return phase!=Stage::Idle; }
bool verificationReady() { return negotiated && willing(prefsWake); }
unsigned announcementCount() { return announced; }
unsigned announcementErrors() { return failed; }
unsigned replyCount() { return replies; }
unsigned followCount() { return followups; }
unsigned displayCount() { return displayed; }
unsigned alarmCount() { return alarms; }
unsigned timerCount() { std::lock_guard<std::mutex> guard(uiLock); return timers.count(); }
bool capturing() { return (phase==Stage::Holding || phase==Stage::AutoCapture ||
      (quick && (phase==Stage::Starting || phase==Stage::Sending || phase==Stage::Pending))) && !abortRun && configured && subscribed && millis()-pressedAt<15000U; }
unsigned wakeConfig() { return prefsWake; }
unsigned wakeSounds() { return cueCount; }
bool setWakeSound(bool enabled) {
  std::lock_guard<std::mutex> guard(audioLock);
  const unsigned value=MuseWake::setSound(prefsWake,enabled);
  if (value==prefsWake) return true;
  if (!writeWake(value)) return false;
  prefsWake=value; // Sound alone never changes microphone consent or the model.
  return true;
}
bool wakeArmed() { return armed; }
bool wakeListening() { return sampling; }
bool micSending() {
  // Keep short Assist sends visible across a display refresh.
  const uint32_t sent = lastMicTx.load();
  return sent && uint32_t(millis() - sent) < 450;
}
bool wantsSamples() { return capturing() || sampling; }
bool saveWake(unsigned w,unsigned a,unsigned s,unsigned l,unsigned v,unsigned follow,WakeEdit edit) {
  if (!MuseWake::valid(w,a,s,l,v) || follow>1 || (follow && (!w || a))) return false;
  std::lock_guard<std::mutex> guard(audioLock);
  const bool enable=w && (edit==WakeEdit::Word ||
      (edit==WakeEdit::Options && armed && w==MuseWake::keyword(prefsWake)));
  const unsigned options=MuseWake::setSound(MuseWake::pack(w,a,s,l,v)|(follow<<17),MuseWake::sound(prefsWake));
  const unsigned value=MuseWake::setAutoStart(options,enable);
  if (enable && !MuseWake::start(hit)) return false;
  if (!writeWake(value)) return false;
  disarm();
  if (willing(prefsWake)!=willing(value) ||
      (willing(value) && MuseWake::keyword(value)!=MuseWake::keyword(prefsWake))) {
    negotiated=false; refresh=online.load();
  }
  prefsWake=value;
  if (enable) armLocal();
  else if (edit==WakeEdit::Remote) show("Wake mic OFF",1500);
  return true;
}
namespace {
void hit(unsigned stamp,unsigned event) {
  std::lock_guard<std::mutex> guard(audioLock);
  if (!armed || !mask || epoch!=stamp || !screenOk || MuseGroup::wakePaused() ||
      MuseDuplex::control.mode!=MuseDuplex::Mode::Off) return;
  if (!event) { disarm(); show("Wake failed   MIC OFF"); return; }
  if (!(mask&event)) return;
  if (event==MuseWake::Main && !active() && history && verificationReady() && subscribed && audio) {
    audio->mic=static_cast<int16_t*>(heap_caps_malloc(Speech::limit*sizeof(int16_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if (!audio->mic) { disarm(); show("Low memory   MIC OFF"); return; }
    audio->clear();
    audio->writeMic=history->copy(audio->mic);
    historyBytes=audio->writeMic*2;
    confidence=MuseWake::probability();
    auto converter=local.converter;
    wakeMask(0); local.converter=converter;
    automatic=true; abortRun=false; pressedAt=lastTurn=millis();
    quick=true; phase=Stage::Pending;
    startWakeSound();
    show("MIC ON   CHECK exits");
    return;
  }
  const bool reverse=local.converter.reverseRight;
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
  // Keep the channel polarity found during wake detection, never the
  // previous samples. Otherwise opposite-polarity mics cancel quiet words.
  local.converter.reverseRight=reverse;
  endpoint={};
  phase=Stage::AutoCapture;
  if (MuseWake::stop(prefsWake)) wakeMask(MuseWake::Stop);
  startWakeSound();
  show("MIC ON   Speak now   CHECK exits");
}
}
void toggleWake() {
  std::lock_guard<std::mutex> guard(audioLock);
  if (armed) {
    disarm();
    const unsigned value=MuseWake::setAutoStart(prefsWake,false);
    if (!writeWake(value)) { show("Mic off until reboot"); return; }
    prefsWake=value;
    show("Wake mic OFF",1500);
    return;
  }
  if (!MuseWake::keyword(prefsWake) || !screenOk || active() || MuseDuplex::control.mode!=MuseDuplex::Mode::Off) return;
  if (!MuseWake::start(hit)) { show("Low memory   MIC OFF"); return; }
  const unsigned value=MuseWake::setAutoStart(prefsWake,true);
  if (!writeWake(value)) { show("Save failed   MIC OFF"); return; }
  prefsWake=value;
  armLocal();
  show("Local wake mic ON",1500);
}
unsigned serviceWake(bool visible,bool audible) {
  screenOk=visible;
  if (!armed) return 0;
  std::unique_lock<std::mutex> guard(audioLock,std::try_to_lock);
  if (!guard) return 0;
  if (!armed) return 0;
  // Drop pending detections as well as stopping both models. Keep armed
  // and prefsWake intact so normal eligibility decides whether to resume.
  if (!visible || MuseGroup::wakePaused() || MuseDuplex::control.mode!=MuseDuplex::Mode::Off) {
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
  return (phase==Stage::Speaking || phase==Stage::Drain || overlayClock || cueActive) && millis()-lastMusic.load()>55;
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
bool triggerShortcut(unsigned index) {
  if (index>=4 || !online) return false;
  presses.fetch_or(1U<<index);
  return true;
}
void cancel() { abortRun=true; }
bool banner(char* line,size_t size,bool& listening,TimerGauge& gauge) {
  gauge={};
  std::lock_guard<std::mutex> guard(uiLock);
  unsigned elapsed=millis()-shownAt;
  listening=capturing();
  if (!message[0] || (!active() && elapsed>=showTime)) {
    // The status bar shows microphone activity. Keep preset names visible.
    return timers.draw(millis(),line,size,false,gauge);
  }
  if (timerFinished) gauge={TimerGauge::Finished,1000};
  const size_t n=strlen(message);
  size_t offset=n>32 && elapsed>1400 ? ((elapsed-1400)/140)%(n+8) : 0;
  if (offset>n-std::min(n,size_t(32))) offset=n-std::min(n,size_t(32));
  while (offset<n && (message[offset]&0xc0)==0x80) ++offset;
  snprintf(line,size,"%s",message+offset);
  return true;
}
void microphone(const uint8_t* stereo,size_t bytes,bool native48) {
  if (!wantsSamples()) return;
  std::unique_lock<std::mutex> guard(audioLock,std::try_to_lock);
  if (!guard) return;
  if (MuseDuplex::control.mode!=MuseDuplex::Mode::Off) return;
  if (phase==Stage::Holding && capturing()) { audio->capture(stereo,bytes,native48); return; }
  if (!armed || !screenOk || !wantsSamples()) return;
  local.converter.convert(stereo,bytes,[](int16_t sample) {
    if (history && negotiated && (mask&MuseWake::Main)) history->add(sample);
    local.block[local.n++]=sample;
    if (local.n!=160) return;
    local.n=0;
    if (mask) MuseWake::feed(local.block);
    if (!capturing() || (!quick && phase!=Stage::AutoCapture)) return;
    if (audio->writeMic+160>Speech::limit) { cancel(); return; }
    memcpy(audio->mic+audio->writeMic,local.block,sizeof(local.block));
    audio->writeMic+=160;
    if (quick) return;
    const bool cueEcho=!endpoint.started && cue.echo(local.block,endpoint.frames);
    switch (endpoint.update(local.block,cueEcho)) {
      case MuseWake::Endpoint::More: break;
      case MuseWake::Endpoint::Drop: cancel(); break;
      case MuseWake::Endpoint::Send:
        phase=Stage::Pending;
        show("Sending to Assist...");
        break;
    }
  }, (quick || phase==Stage::Idle || phase==Stage::AutoCapture) && MuseWake::trackPolarity(MuseWake::keyword(prefsWake.load())),native48);
}
bool render(uint32_t rate,int32_t* stereo,size_t frames,bool idle) {
  if (phase==Stage::Idle) return false;
  std::lock_guard<std::mutex> guard(audioLock);
  if (phase==Stage::Idle) return false;
  if (!idle) lastMusic=millis();
  else if (!needsClock() || (!cueActive && !overlayClock && !audio->queued())) return false;
  if (cueActive) {
    // Never replay a stale cue after cancellation, a stalled clock or a reply.
    if (capturing() && rate && frames && millis()-pressedAt<250) {
      if (!cue.time) ++cueCount;
      cue.render(rate,stereo,frames);
      if (cue.time>=WakeSound::length) cueActive=false;
      return true;
    }
    cueActive=false;
    if (idle && !overlayClock && !audio->queued()) return false;
  }
  if (phase==Stage::Broadcast) {
    if (overlay.done()) return false;
    overlay.mix(rate,stereo,frames,idle);
    return true;
  }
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
const char* const names[]={"Music Assistant player","Station 1","Station 2","Station 3","Station 4","Display message"};
const char* const prefs[]={"player","radio1","radio2","radio3","radio4","display_message"};
struct Session {
  Link link;
  char values[6][241]{};
  Announcement* job=nullptr;
  bool pendingBell=false,playingBell=false;
  char bellTitle[72]{},pendingMessage[241]{};
  void displayMessage() {
    show(pendingMessage,std::min(35000U,6000U+unsigned(strlen(pendingMessage))*140U));
    pendingMessage[0]=0;
    ++displayed;
  }
  int16_t bell[9600]{};
  ~Session() {
    if (job) {
      job->aborted=true;
      while (!job->done) delay(10);
      delete job;
    }
  }
  bool states=false, services=false, hello=false;
  bool expectReply=false,requested=false,hasReply=false,receivedAudio=false;
  unsigned rounds=0;
  char conversation[129]{};
  // Called after the last TTS samples leave the mixer, never on RUN_END alone.
  bool followUp() {
    std::lock_guard<std::mutex> guard(audioLock);
    if (!requested || !conversation[0] || rounds>=3 || !receivedAudio ||
        !MuseWake::follow(prefsWake) || !automatic || !armed || !screenOk ||
        !configured || !subscribed || abortRun || MuseDuplex::control.mode!=MuseDuplex::Mode::Off)
      return false;
    discardMic();
    audio->mic=static_cast<int16_t*>(heap_caps_malloc(Speech::limit*sizeof(int16_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if (!audio->mic) return false;
    const bool reverse=local.converter.reverseRight;
    wakeMask(0); local={}; endpoint={}; audio->clear();
    local.converter.reverseRight=reverse;
    quick=false; historyBytes=0; continuing=true;
    ++rounds; ++followups;
    pressedAt=lastTurn=millis();
    phase=Stage::AutoCapture;
    startWakeSound();
    show("MIC ON   Reply now   CHECK exits");
    return true;
  }
  void caption(const char* role,const char* line) {
    char out[256];
    int n=snprintf(out,sizeof(out),"%s  %s",role,line);
    if (n>=int(sizeof(out))) {
      size_t end=sizeof(out)-1;
      while (end && (out[end-1]&0xc0)==0x80) --end;
      if (end) {
        const auto lead=uint8_t(out[end-1]);
        const size_t width=lead>=0xf0?4:lead>=0xe0?3:lead>=0xc0?2:1;
        if (end-1+width>=sizeof(out)) out[end-1]=0;
      }
    }
    show(out,6500+unsigned(strlen(out))*140);
  }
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
    for (unsigned i=0;i<6;i++) {
      auto p=link.packet();
      p.text(1,prefs[i]); p.key(2,textKey+i); p.text(3,names[i]);
      if (i<5) p.number(7,1);
      p.number(9,240);
      if (!link.send(97,p)) return false;
    }
    return listRadioButtons(link) && link.send(19);
  }
  bool configure(Fields f) {
    uint32_t i=6;
    char value[241]{};
    while (f.next()) {
      if (f.field==1 && f.wire==5) i=f.number-textKey;
      if (f.field==2 && f.wire==2) {
        if (f.len>240 || memchr(f.data,0,f.len)) return false;
        f.copy(value,sizeof(value));
      }
    }
    if (!f.valid || i>=6) return false;
    if (i==5) {
      // Momentary text sink. Never put message content in flash or status JSON.
      strcpy(pendingMessage,value);
      if (!active() && !job && !pendingBell) {
        if (*value) displayMessage();
        else show("",0);
      }
      return textState(i);
    }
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
    if (phase==Stage::Broadcast || phase==Stage::Idle || phase==Stage::Holding || phase==Stage::AutoCapture || phase==Stage::Pending) return true;
    unsigned type=0;
    char line[256]{},id[sizeof(conversation)]{};
    bool more=false;
    while (f.next()) {
      if (f.field==1) type=f.number;
      if (f.field!=2 || f.wire!=2) continue;
      Fields item{f.data,f.len};
      bool text=false,context=false,follow=false;
      Fields value{};
      while (item.next()) {
        if (item.field==1) {
          text=item.equals("text") || item.equals("speech");
          context=item.equals("conversation_id");
          follow=item.equals("continue_conversation");
        }
        if (item.field==2 && item.wire==2) value=item;
      }
      if (!item.valid) return false;
      if (text && value.data) value.copy(line,sizeof(line));
      if (context && value.data && value.len<sizeof(id) && !memchr(value.data,0,value.len))
        value.copy(id,sizeof(id));
      if (follow && value.data) more=value.equals("1") || value.equals("true");
    }
    if (!f.valid) return false;
    switch (type) {
      case 13: release("Wake not confirmed"); break;
      case 0: release("Assist error"); break;
      case 12: case 4: case 5:
        if (phase==Stage::Sending) {
          stage(Stage::Thinking);
          show("Thinking...");
        }
        if (type==4 && line[0] && phase==Stage::Thinking && !hasReply) caption("You",line);
        break;
      case 6: case 7: case 8:
        if (phase==Stage::Sending) stage(Stage::Thinking);
        if (type==6) {
          requested=more;
          memcpy(conversation,id,sizeof(id));
        }
        if (line[0]) {
          if (!hasReply) ++replies;
          hasReply=true;
          caption("Assist",line);
        }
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
        p.text(2,host); p.text(3,mac); p.text(4,"2.0.31");
        p.text(6,"Muse Radio Squeezelite"); p.text(8,"raspiaudio.muse-squeezelite");
#ifdef MUSE_BUILD
        p.text(9,"B" MUSE_HA_TEXT(MUSE_BUILD));
#else
        p.text(9,"B31");
#endif
        p.number(10,80); p.text(12,"RaspiAudio"); p.text(13,"Muse Radio");
        p.number(17,7|8|16|128); // Voice, speaker, encrypted audio, timers, announcements, wake audio
        p.number(19,1);
        return link.send(10,p);
      case 11: return list();
      case 20:
        states=online=true;
        for (unsigned i=0;i<6;i++) if (!textState(i)) return false;
        return true;
      case 34: services=true; return true;
      case 62: radioButton(f); return true;
      case 99: return configure(f);
      case 89: {
        bool on=false,api=false,verify=false;
        while (f.next()) {
          if (f.field==1) on=f.number;
          // api.proto calls the subscription bit 1. aioesphomeapi 46.x sends the
          // device API_AUDIO feature bit (4). Both mean encrypted API audio.
          if (f.field==2) { api=(f.number & (1U|4U))!=0; verify=(f.number&8U)!=0; }
        }
        subscribed=f.valid && on && api;
        {
          std::lock_guard<std::mutex> guard(audioLock);
          if (negotiated!=(subscribed && verify && willing(prefsWake))) {
            negotiated=subscribed && verify && willing(prefsWake);
            wakeMask(0);
            if (quick) cancel();
          }
        }
        if (!subscribed && active() && phase!=Stage::Broadcast) cancel();
        return f.valid;
      }
      case 115: return timerEvent(f);
      case 119: return announce(f);
      case 121: {
        const auto c=prefsWake.load();
        if (willing(c)) {
          unsigned w=MuseWake::keyword(c);
          uint8_t bytes[80]; Packet word{bytes,sizeof(bytes)};
          word.text(1,ids[w]); word.text(2,phrases[w]); word.text(3,"en");
          p.bytes(1,word.p,word.n); p.text(2,ids[w]); p.number(3,1);
        }
        return link.send(122,p);
      }
      case 91:
        if (phase!=Stage::Starting) return true;
        while (f.next()) if ((f.field==1 || f.field==2) && f.number) {
          release("Assist unavailable");
          return true;
        }
        if (!f.valid) return false;
        stage(Stage::Sending);
        show(quick?"MIC ON   Speak now":"Processing...");
        return true;
      case 92: return event(f);
      case 106:
        if (phase!=Stage::Speaking) return true;
        while (f.next()) if (f.field==1 && f.wire==2) {
          std::lock_guard<std::mutex> guard(audioLock);
          if (!audio->receive(f.data,f.len)) return false;
          if (f.len) receivedAudio=true;
        }
        return f.valid;
      default: return true;
    }
  }
bool timerEvent(Fields f) {
    unsigned type=0,total=0,left=0; bool activeTimer=false;
    char id[65]{},name[49]{};
    while(f.next()) {
      if (f.field==1 && !f.wire) type=f.number;
      if (f.field==2 && f.wire==2 && f.len<sizeof(id)) f.copy(id,sizeof(id));
      if (f.field==3 && f.wire==2) f.copy(name,sizeof(name));
      if (f.field==4 && !f.wire) total=f.number;
      if (f.field==5 && !f.wire) left=f.number;
      if (f.field==6 && !f.wire) activeTimer=f.number;
    }
    if (!f.valid) return false;
    bool end;
    {
      std::lock_guard<std::mutex> guard(uiLock);
      end=timers.update(type,id,name,total,left,activeTimer,millis());
      if (!active()) showTime=0;
    }
    if (end) {
      pendingBell=true; ++alarms;
      snprintf(bellTitle,sizeof(bellTitle),"Time up!  %.45s",name);
    }
    return true;
  }
  bool acknowledge(bool ok) {
    if (ok) ++announced; else ++failed;
    auto p=link.packet(); p.number(1,ok); return link.send(120,p);
  }
  bool startOverlay(const int16_t* data,unsigned count,bool local) {
    std::lock_guard<std::mutex> guard(audioLock);
    if (active() || MuseDuplex::control.mode!=MuseDuplex::Mode::Off) return false;
    wakeMask(0); abortRun=false;
    overlay={data,count}; playingBell=local;
    stage(Stage::Broadcast); overlayClock=true;
    return true;
  }
  bool announce(Fields f) {
    if (job || active() || MuseDuplex::control.mode!=MuseDuplex::Mode::Off) return acknowledge(false);
    job=new(std::nothrow) Announcement{};
    if (!job) return acknowledge(false);
    char line[241]{};
    bool conversation=false;
    while(f.next()) {
      if (f.field==1 && f.wire==2 && f.len<sizeof(job->url) && !memchr(f.data,0,f.len)) f.copy(job->url,sizeof(job->url));
      if (f.field==2 && f.wire==2) f.copy(line,sizeof(line));
      if (f.field==3 && f.wire==2) job->chime=f.len>0;
      if (f.field==4 && !f.wire) conversation=f.number;
    }
    sockaddr_in peer{}; socklen_t len=sizeof(peer);
    if (!f.valid || conversation || !job->url[0] || getpeername(link.fd,(sockaddr*)&peer,&len)) {
      delete job; job=nullptr; return acknowledge(false);
    }
    job->peer=peer.sin_addr.s_addr;
    if (xTaskCreate(Announcement::worker,"ha-announce",7168,job,2,nullptr)!=pdPASS) {
      delete job; job=nullptr; return acknowledge(false);
    }
    show(*line?line:"Announcement",9000);
    return true;
  }
  bool tickAnnouncement() {
    if (phase==Stage::Broadcast) {
      bool done;
      { std::lock_guard<std::mutex> guard(audioLock); done=overlay.done(); }
      if (!done && !abortRun && millis()-since<35000) return true;
      release(nullptr);
      if (playingBell) { playingBell=false; return true; }
      delete job; job=nullptr;
      return acknowledge(done);
    }
    if (job && job->done) {
      if (job->ok && startOverlay(job->pcm,job->size,false)) return true;
      delete job; job=nullptr;
      if (!active()) show("Announcement unavailable");
      return acknowledge(false);
    }
    if (!job && !active()) {
      if (pendingBell && MuseDuplex::control.mode==MuseDuplex::Mode::Off) {
        Announcement::tone(bell);
        if (startOverlay(bell,9600,true)) { pendingBell=false; show(bellTitle,9000,true); }
      } else if (*pendingMessage && !pendingBell) displayMessage();
    }
    return true;
  }

  bool tick() {
    if (!tickAnnouncement()) return false;
    if (phase==Stage::Broadcast) return true;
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
      expectReply=requested=hasReply=receivedAudio=false;
      stage(Stage::Starting);
      if (!quick) show("Connecting to Assist...");
      auto p=link.packet(); p.number(1,1);
      if (continuing.exchange(false)) p.text(2,conversation);
      else rounds=0;
      conversation[0]=0;
      // Buffered automatic turns already have a local endpoint. A second
      // server VAD can discard words after a hesitation. Keep USE_VAD for
      // live verification and the existing push-to-talk path.
      const bool buffered=automatic && !quick;
      p.number(3,buffered ? 0 : 1);
      const uint8_t settings[]={8,uint8_t(buffered ? 0 : 2),16,24}; // suppression, AGC target
      p.bytes(4,settings,sizeof(settings));
      if (quick) {
        const auto c=prefsWake.load();
        if (!verificationReady() || abortRun) { release("Assist cancelled"); return true; }
        unsigned w=MuseWake::keyword(c);
        p.text(5,phrases[w]); p.text(6,ids[w]); p.number(7,historyBytes);
        float prob=confidence/255.f,threshold=MuseWake::cutoff(w,MuseWake::level(c))/255.f;
        p.var(8*8+5); p.raw(&prob,4); p.var(9*8+5); p.raw(&threshold,4);
      }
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
        unsigned n;
        int16_t block[320];
        {
          std::lock_guard<std::mutex> guard(audioLock);
          if (quick && !verificationReady()) { cancel(); break; }
          if (automatic && !quick) audio->readMic=endpoint.resumeAt(audio->readMic);
          n=std::min(320U,audio->writeMic-audio->readMic);
          if (n && !audio->take(block,n)) return false;
          if (n && automatic && !quick) {
            const int gain=int(endpoint.gain());
            for (unsigned j=0;j<n;++j) block[j]=int16_t(block[j]*gain);
          }
          if (!n && capturing()) break;
        }
        auto p=link.packet();
        if (!n) {
          p.number(2,1); // VoiceAssistantAudio.end, not a pipeline abort
          if (!link.send(106,p)) return false;
          discardMic();
          stage(Stage::Thinking);
          show("Thinking...");
          break;
        }
        if (abortRun) break;
        p.bytes(1,block,n*sizeof(*block));
        if (!link.send(106,p)) return false;
        lastMicTx=millis();
      }
    } else if (state==Stage::Drain) {
      bool empty;
      { std::lock_guard<std::mutex> guard(audioLock); empty=!audio->queued(); }
      if (empty && !followUp()) release(nullptr);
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
      if (!active() && refresh.exchange(false)) break; // re-negotiate changed wake capability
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
          mdns_txt_item_t txt[]={{"mac",id.c_str()},{"version","2.0.31"},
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
        online=false; subscribed=false; negotiated=false; presses=0;
        { std::lock_guard<std::mutex> guard(audioLock); wakeMask(0); }
        { std::lock_guard<std::mutex> guard(uiLock); timers={}; }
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
  if (MuseWake::valid(MuseWake::keyword(v),MuseWake::action(v),MuseWake::stop(v),MuseWake::level(v),MuseWake::verify(v))) {
    std::lock_guard<std::mutex> guard(audioLock);
    prefsWake=v;
    if (MuseWake::autoStart(v) && !armed) {
      if (MuseWake::start(hit)) armLocal();
      else show("Low memory   MIC OFF");
    }
  }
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
