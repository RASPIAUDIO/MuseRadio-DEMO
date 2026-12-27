#pragma once
// Luxe voice. The encrypted transport is shared with Muse Radio. Only the
// spoken turn after a key press or a local wake event can leave the device.
#include "MuseHAProto.h"
#include "MuseHASpeech.h"
#include "MuseWake.h"
#include <freertos/idf_additions.h>
#include <esp_rom_gpio.h>
#include <soc/gpio_sig_map.h>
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

namespace Luxe {
using MuseHA::Packet;
using MuseHA::Fields;
enum State : unsigned { Idle, Hold, Auto, Pending, Start, Sending, Wait, Speaking, Drain };
static std::atomic<State> phase{Idle};
static std::atomic<bool> configured{},ready{},armed{},cancelled{},blocked{};
static std::atomic<unsigned> mode{},epoch{1},event{},hits{},presses{},level{},frames{},sent{},answered{},errors{},fault{},lastHit{},clipped{};
static std::atomic<uint32_t> since{},rearm{};
static std::atomic<unsigned> retries{},overloads{};
static std::atomic<unsigned> maxMixUs{},maxClearUs{},clearedSamples{};
static void peakTime(std::atomic<unsigned>& counter,uint32_t start) {
  const unsigned span=micros()-start;
  if(span>counter)counter=span;
}
static std::atomic<bool> lite{};
static std::atomic<uint32_t> lastProgram{};
static std::atomic<unsigned> sensitivity{};
static std::atomic<unsigned> windows{},pendingFrames{},floorLevel{},windowPeak{};
// A bounded, private history for the wake classifier only. It never feeds
// the Assist request. Under load analyse contiguous speech windows rather
// than repeatedly aborting inference midway through a word.
struct WakeHistory {
  // Two overlapping 1.8 s windows must fit when inference runs at half
  // the capture rate. Reserve for the 440 ms lead and queue jitter too.
  static constexpr unsigned size=416, lead=44;
  int16_t pcm[size][160];
  unsigned head=0,tail=0,until=0,avg=0,high=0,active=0,next=0;
  int32_t low=0;
  void reset() {
    head=tail=until=avg=high=active=next=0;
    low=0;
    pendingFrames=0;
  }
  void update(const int16_t* mono) {
    const unsigned depth=MuseWake::queued();
    if(depth>=10 && !lite.exchange(true)) ++overloads;
    if(!lite) {MuseWake::feed(mono);return;}
    // Reduce low-frequency speaker leakage for the detector only. The
    // command buffer and the music mix never go through this filter.
    unsigned sum=0;
    auto* out=pcm[head%size];
    for(unsigned i=0;i<160;i++) {
      const int y=int(mono[i])-(low>>8);
      low+=y*16;
      out[i]=int16_t(std::clamp(y,-32768,32767));
      sum+=unsigned(abs(y));
    }
    const unsigned energy=sum/160;
    if(!avg)avg=std::max(8u,energy);
    const bool above=energy>std::max(22u,avg*9/4) || energy>330;
    high=((high<<1)|unsigned(above))&0x3f;
    if(energy<avg) avg=(avg*15+energy)/16;
    else avg+=(std::min(energy,avg*4)-avg+24)/48;
    avg=std::max(8u,avg);
    floorLevel=avg;
    if(head-tail>=size-1) { // keep the newest history on prolonged overload
      tail=head-lead;until=head;active=next=0;++retries;
    }
    ++head;
    if(__builtin_popcount(high)>=3) {
      // Remember an onset during drain. Previously it was thrown away
      // whenever the worker was finishing the preceding window.
      if(!active) {active=1;until=head+136;++windows;}
      else if(head+80>until && !next && head-tail<200) next=head;
      high=0;
    }
    if(active) {
      const unsigned end=std::min(head,until);
      for(unsigned j=0;j<5 && tail<end && MuseWake::queued()<10;j++) {
        MuseWake::feed(pcm[tail%size]);++tail;
      }
      if(tail==until) {
        // A busy worker may need over 1.75 s to reach this boundary.
        // Keep a pending onset while its pre-roll is still in the ring.
        if(next && head-next<size-lead) {
          tail=std::max(tail,next>lead?next-lead:0u);
          until=next+136;
          ++windows;
        } else active=0;
        next=high=0;
      }
    }
    if(!active && head-tail>lead) tail=head-lead;
    pendingFrames=active?head-tail:0;
    if(pendingFrames>windowPeak)windowPeak=pendingFrames.load();
  }
};
static WakeHistory* history;
static std::mutex guard;
static MuseHA::Speech* speech;
static MuseWake::Endpoint endpoint;
static unsigned discard;
static uint8_t key[32];
static char host[32],mac[18];
static bool started=false,model=false,physical=false;
static bool capturing(State s) { return s==Hold || s==Auto; }
static void route(bool on) {
  esp_rom_gpio_connect_in_signal(on?Board::DIN:GPIO_MATRIX_CONST_ZERO_INPUT,I2S0I_DATA_IN15_IDX,false);
}
static void stage(State s) { since=millis(); phase=s; }
static void wake(bool on) { // guard held
  if (armed==on) return;
  auto gen=++epoch;
  armed=false;
  event=0;
  if(history)history->reset();
  route(on);
  if(model) MuseWake::set(3,on?MuseWake::Main:0,gen,sensitivity);
  discard=12;
  armed=on;
}
// A sample is owned by either the unsent tail or the transport block,
// never both. This also covers cancellation before the first packet.
static void clearMic(unsigned first,unsigned count) {
  if(!count)return;
  const uint32_t t=micros();
  explicit_bzero(speech->mic+first,count*sizeof(int16_t));
  clearedSamples+=count;
  peakTime(maxClearUs,t);
}
static void noMic() {
  route(false);
  if(speech && speech->mic) {
    clearMic(speech->readMic,speech->writeMic-speech->readMic);
    free(speech->mic);
    speech->mic=nullptr;
  }
}
static void finish(bool error=false) { // guard held
  if(error) ++errors;
  // HA can end the turn before consuming all the samples. Publish Idle
  // first so the decoder can resume while the remaining tail is scrubbed.
  // A new turn still has to take guard.
  stage(Idle);
  noMic();
  if(speech) speech->clear();
  cancelled=false;
  rearm=millis()+1000;
}
static void detect(unsigned gen,unsigned id) {
  if(gen!=epoch || !armed) return;
  if (!id) {fault=1;return;}
  if (!hits || millis()-lastHit>=2200) event=gen;
}
static bool beginTurn(bool automatic) { // guard held
  if (!ready || blocked || !mode || phase!=Idle || !speech) return false;
  wake(false);
  speech->clear();
  speech->mic=(int16_t*)heap_caps_malloc(MuseHA::Speech::limit*2,MALLOC_CAP_8BIT|MALLOC_CAP_SPIRAM);
  if(!speech->mic) {++errors;return false;}
  endpoint={};
  if(!automatic) ++presses;
  cancelled=false;
  // Flush any data which preceded the gesture or keyword.
  discard=12; ++epoch;
  route(true);
  stage(automatic?Auto:Hold);
  return true;
}
static void pending() {
  route(false);
  ++epoch;
  if(speech->writeMic<1600) finish(true);
  else stage(Pending);
}
static bool push(bool down) {
  std::lock_guard<std::mutex> l(guard);
  if(down) return beginTurn(false);
  if(phase!=Hold) return false;
  pending();
  return true;
}
static void capture(void*) {
  int16_t pcm[320],mono[160];
  for(;;) {
    const unsigned gen=epoch;
    if(!armed && !capturing(phase)) {delay(15);continue;}
    if(audio.readRawPCM16((uint8_t*)pcm,sizeof pcm,16000,2)!=sizeof pcm) {delay(2);continue;}
    std::lock_guard<std::mutex> lock(guard);
    if(gen!=epoch || blocked || (!armed && !capturing(phase))) continue;
    if(discard) {--discard;continue;}
    unsigned peaks[2]{};
    for(unsigned i=0;i<320;i++) peaks[i&1]=std::max(peaks[i&1],unsigned(abs(int(pcm[i]))));
    const unsigned ch=peaks[0]>=peaks[1]?0:1;
    level=peaks[ch]; ++frames;
    if(level>=32760) ++clipped;
    for(unsigned i=0;i<160;i++) mono[i]=pcm[2*i+ch];
    if(armed) {
      history->update(mono);
      continue;
    }
    if(!speech->mic || speech->writeMic+160>MuseHA::Speech::limit) {finish(true);continue;}
    memcpy(speech->mic+speech->writeMic,mono,sizeof mono);
    speech->writeMic+=160;
    const auto verdict=endpoint.update(mono);
    if(phase==Auto) {
      if(verdict==MuseWake::Endpoint::Send) pending();
      else if(verdict==MuseWake::Endpoint::Drop) finish();
    }
  }
}

#include "LuxeLink.inc"
struct Session {
  Link link;
  bool hello=false,expectAudio=false,hasAudio=false;
  bool handle(int id,Fields f) {
    if(!hello && id!=1) return false;
    auto p=link.packet();
    switch(id) {
      case 1:
        hello=true;
        p.number(1,1);p.number(2,10);p.text(3,"Muse Luxe");p.text(4,host);
        return link.send(2,p);
      case 3: return link.send(4);
      case 5: link.send(6);return false;
      case 7: return link.send(8);
      case 9:
        p.text(2,host);p.text(3,mac);p.text(4,"2.0." W_VERSION_STR);
        p.text(6,"Muse Luxe");p.text(8,"raspiaudio.muse-luxe");p.text(9,"B" W_VERSION_STR);
        p.number(10,80);p.text(12,"RaspiAudio");p.text(13,"Muse Luxe");
        p.number(17,7); // Assist + speaker + API audio
        p.number(19,1);
        return link.send(10,p);
      case 11:return link.send(19);
      case 89: {
        bool on=false,api=false;
        while(f.next()) {
          if(f.field==1) on=f.number;
          if(f.field==2) api=(f.number&5)!=0;
        }
        ready=f.valid && on && api;
        return f.valid;
      }
    }
    std::lock_guard<std::mutex> lock(guard);
    if(phase<Start) return true;
    if(id==91 && phase==Start) {
      while(f.next()) if((f.field==1 || f.field==2) && f.number) {finish(true);return true;}
      stage(Sending);
    } else if(id==92) {
      unsigned type=0;
      while(f.next()) if(f.field==1) type=f.number;
      if(type==0 || type==13) finish(true);
      else if(type==8) expectAudio=true;
      else if(type==98) stage(Speaking);
      else if(type==99) stage(Drain);
      else if(type==2 && !expectAudio && phase<Speaking) finish();
    } else if(id==106 && phase==Speaking) {
      while(f.next()) if(f.field==1 && f.wire==2 && f.len) {
        if(!speech->receive(f.data,f.len)) return false;
        hasAudio=true;
      }
    }
    return f.valid;
  }
  bool tick() {
    State s=phase;
    if(s==Idle) return true;
    const unsigned timeout=s==Start?6000:capturing(s)?15000:s==Drain?5000:s==Speaking?90000:30000;
    if(cancelled || !ready || blocked || uint32_t(millis()-since)>timeout) {
      std::lock_guard<std::mutex> lock(guard);
      const bool abort=phase>=Start;
      finish(!cancelled);
      return !abort; // close stale sessions rather than mix late replies into another turn
    }
    if(s==Pending) {
      expectAudio=hasAudio=false;
      stage(Start);
      auto p=link.packet();p.number(1,1);
      const uint8_t opts[]={8,2,16,24};
      p.bytes(4,opts,sizeof opts);
      return link.send(90,p);
    }
    if(s==Sending) for(unsigned i=0;i<4;i++) {
      if(cancelled || blocked || !configured) return false;
      int16_t block[320];
      const unsigned n=std::min(320U,speech->writeMic-speech->readMic);
      auto p=link.packet();
      if(!n) {
        p.number(2,1);
        if(!link.send(106,p)) return false;
        std::lock_guard<std::mutex> lock(guard);
        noMic();stage(Wait);
        break;
      }
      if(!speech->take(block,n)) return false;
      clearMic(speech->readMic-n,n);
      const int gain=endpoint.gain();
      for(unsigned j=0;j<n;j++) block[j]=std::clamp(int(block[j])*gain,-32768,32767);
      p.bytes(1,block,n*2);
      explicit_bzero(block,n*sizeof(int16_t));
      if(!link.send(106,p)) return false;
      sent+=n;
    }
    if(s==Drain) {
      std::lock_guard<std::mutex> lock(guard);
      if(!speech->queued()) {if(hasAudio) ++answered; finish(!hasAudio);}
    }
    return true;
  }
  void run() {
    timeval timeout{1,0};
    int one=1;
    setsockopt(link.fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof timeout);
    setsockopt(link.fd,SOL_SOCKET,SO_SNDTIMEO,&timeout,sizeof timeout);
    setsockopt(link.fd,IPPROTO_TCP,TCP_NODELAY,&one,sizeof one);
    if(!link.handshake(key)) return;
    uint32_t last=millis();
    while(configured && WiFi.status()==WL_CONNECTED && millis()-last<75000 && tick()) {
      fd_set set;FD_ZERO(&set);FD_SET(link.fd,&set);
      timeval t{0,phase==Idle?50000:5000};
      int n=select(link.fd+1,&set,nullptr,nullptr,&t);
      if(n<0) return;
      if(!n) continue;
      Fields f{};
      int id=link.receive(f);
      if(id<0 || !handle(id,f)) return;
      last=millis();
    }
  }
};

static void server(void*) {
  bool advertised=false;
  for(;;) {
    if(!configured || WiFi.status()!=WL_CONNECTED) {
      if(advertised) {mdns_service_remove("_esphomelib","_tcp");advertised=false;}
      delay(400);continue;
    }
    const int fd=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if(fd<0) {delay(1000);continue;}
    int one=1;
    setsockopt(fd,SOL_SOCKET,SO_REUSEADDR,&one,sizeof one);
    sockaddr_in a{};
    a.sin_family=AF_INET;a.sin_port=htons(6053);
    a.sin_addr.s_addr=uint32_t(WiFi.localIP());
    if(!bind(fd,(sockaddr*)&a,sizeof a) && !listen(fd,1)) {
      while(configured && WiFi.status()==WL_CONNECTED && a.sin_addr.s_addr==uint32_t(WiFi.localIP())) {
        if(!advertised) {
          String id=mac;id.replace(":","");id.toLowerCase();
          mdns_txt_item_t txt[]={{"mac",id.c_str()},{"version","2.0." W_VERSION_STR},{"platform","ESP32"},
            {"board","esp-wrover-kit"},{"api_encryption","Noise_NNpsk0_25519_ChaChaPoly_SHA256"},{"friendly_name","Muse Luxe"}};
          advertised=mdns_service_add(host,"_esphomelib","_tcp",6053,txt,6)==ESP_OK;
        }
        fd_set set; FD_ZERO(&set);FD_SET(fd,&set);timeval t{0,500000};
        const int n=select(fd+1,&set,nullptr,nullptr,&t);
        if(n<0) break;
        if(!n) continue;
        int client=accept(fd,nullptr,nullptr);
        if(client<0) continue;
        auto* mem=heap_caps_malloc(sizeof(Session),MALLOC_CAP_8BIT|MALLOC_CAP_SPIRAM);
        if(!mem) {close(client);continue;}
        auto* session=new(mem) Session{};
        session->link.fd=client;
        session->run();
        ready=false;
        {
          std::lock_guard<std::mutex> l(guard);
          if(phase!=Idle) finish(!cancelled && configured && !blocked);
        }
        session->~Session();free(mem);
        delay(150);
      }
    }
    close(fd);delay(500);
  }
}
static bool provision(unsigned m,bool save) {
  Preferences store;
  if(m>2 || !store.begin("luxe-ha",!save)) return false;
  if(!save) m=store.getUChar("mode",0);
  if(m>2) return false;
  if(m && !started) {
    if(store.getBytesLength("api")!=32) {
      if(!save || WiFi.status()!=WL_CONNECTED) return false;
      esp_fill_random(key,sizeof key);
      if(store.putBytes("api",key,sizeof key)!=sizeof key) return false;
    } else if(store.getBytes("api",key,sizeof key)!=sizeof key) return false;
    uint8_t bytes[6];
    WiFi.macAddress(bytes);
    snprintf(host,sizeof host,"muse-luxe-%02x%02x%02x",bytes[3],bytes[4],bytes[5]);
    WiFi.macAddress().toCharArray(mac,sizeof mac);
    static TaskHandle_t reader=nullptr;
    if(!speech) {
      auto* mem=heap_caps_malloc(sizeof(MuseHA::Speech),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
      if(!mem) return false;
      speech=new(mem) MuseHA::Speech{};
    }
    if(!reader && xTaskCreatePinnedToCoreWithCaps(capture,"mic",8192,nullptr,4,&reader,0,
       MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)!=pdPASS) return false;
    if(xTaskCreate(server,"assist",8192,nullptr,3,nullptr)!=pdPASS) return false;
    started=true;
  }
  if(m==2 && !model) {
    if(!history) {
      auto* mem=heap_caps_malloc(sizeof(WakeHistory),MALLOC_CAP_8BIT|MALLOC_CAP_SPIRAM);
      if(!mem)return false;
      history=new(mem) WakeHistory{};
    }
    if(!(model=MuseWake::start(detect)))return false;
  }
  if(save && store.putUChar("mode",m)!=1) return false;
  std::lock_guard<std::mutex> l(guard);
  wake(false);
  if(phase!=Idle) {cancelled=true; route(false);++epoch;}
  if(!m && history)explicit_bzero(history->pcm,sizeof history->pcm);
  fault=0;lite=false;mode=m;configured=m!=0;
  return true;
}
bool command(unsigned op,char* out) {
  if(op<=2) return provision(op,true);
  if(op==3 && configured) {
    size_t n=0;
    return !mbedtls_base64_encode((uint8_t*)out,45,&n,key,32) && n==44;
  }
  if(op==4 || op==5) return push(op==4);
  return false;
}
static void service(bool suspend) {
  blocked=suspend;
  if(physical && !Board::playHeld()) {push(false);physical=false;}
  if(!configured) return;
  std::lock_guard<std::mutex> l(guard);
  if(suspend && phase!=Idle) {cancelled=true;route(false);}
  // Use the existing high-sensitivity Jarvis policy only during playback.
  const uint32_t program=lastProgram;
  const unsigned target=program && millis()-program<350 ? 2 : 0;
  if(target!=sensitivity) {
    sensitivity=target;
    if(armed) MuseWake::set(3,MuseWake::Main,epoch,sensitivity);
  }
  if(event.exchange(0)==epoch && armed && !suspend) {
    lastHit=millis();++hits;
    if(!beginTurn(true)) {wake(false);rearm=millis()+1000;}
  }
  wake(mode==2 && !suspend && phase==Idle && !fault && int32_t(millis()-rearm)>=0);
}
static void mix(uint32_t rate,int32_t* pcm,size_t n) {
  // Capture, handoff and cleanup need no access to the reply ring.
  // In particular, do not serialize the decoder with PSRAM erasure.
  const auto current=phase.load();
  if(current==Idle) {lastProgram=millis();return;}
  if(current<Speaking) {memset(pcm,0,n*8);return;}
  const uint32_t t=micros();
  std::unique_lock<std::mutex> l(guard,std::defer_lock);
  if(current==Drain) {
    // At end of playback the server holds guard only to test whether
    // the ring is empty and release it. Do not block a DMA deadline.
    if(!l.try_lock()) {
      if(phase!=Idle) memset(pcm,0,n*8);
      return;
    }
  } else l.lock();
  if(phase>=Speaking) speech->output(rate,pcm,n);
  else if(phase!=Idle) memset(pcm,0,n*8);
  peakTime(maxMixUs,t);
}
static void info(cJSON* root) {
  auto* s=cJSON_AddObjectToObject(root,"assist");
  cJSON_AddNumberToObject(s,"mode",mode);
  cJSON_AddNumberToObject(s,"phase",phase.load());
  cJSON_AddBoolToObject(s,"ready",ready);
  cJSON_AddBoolToObject(s,"wake",armed);
  cJSON_AddNumberToObject(s,"ptt",presses);
  cJSON_AddNumberToObject(s,"frames",frames);
  cJSON_AddNumberToObject(s,"level",level);
  cJSON_AddNumberToObject(s,"clipped",clipped);
  cJSON_AddNumberToObject(s,"hits",hits);
  cJSON_AddNumberToObject(s,"sent",sent);
  cJSON_AddNumberToObject(s,"replies",answered);
  cJSON_AddNumberToObject(s,"errors",errors);
  cJSON_AddNumberToObject(s,"fault",fault);
  cJSON_AddNumberToObject(s,"drops",MuseWake::drops());
  cJSON_AddNumberToObject(s,"queue",MuseWake::queued());
  cJSON_AddNumberToObject(s,"queuePeak",MuseWake::queuePeak());
  cJSON_AddNumberToObject(s,"restarts",retries);
  cJSON_AddNumberToObject(s,"fallbacks",overloads);
  cJSON_AddBoolToObject(s,"lite",lite);
  cJSON_AddNumberToObject(s,"aec",MuseWake::cancelled());
  cJSON_AddNumberToObject(s,"score",MuseWake::probability());
  cJSON_AddNumberToObject(s,"windows",windows);
  cJSON_AddNumberToObject(s,"pending",pendingFrames);
  cJSON_AddNumberToObject(s,"windowPeak",windowPeak);
  cJSON_AddNumberToObject(s,"floor",floorLevel);
  cJSON_AddNumberToObject(s,"mix_us",maxMixUs);
  cJSON_AddNumberToObject(s,"clear_us",maxClearUs);
  cJSON_AddNumberToObject(s,"cleared",clearedSamples);
  cJSON_AddNumberToObject(s,"sensitivity",sensitivity);
}
}
