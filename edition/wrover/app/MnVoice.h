#pragma once
// MnCast B65 bench. No audio transport, recording or persistent opt-in.
#include "MuseWake.h"
#include <freertos/idf_additions.h>
#include <esp_rom_gpio.h>
#include <soc/gpio_pins.h>
#include <soc/gpio_sig_map.h>
#include <soc/gpio_struct.h>
#include <esp_system.h>

namespace MnVoice {
enum Mode : unsigned { Off, Push, Jarvis };
static std::atomic<unsigned> mode{Off};
static unsigned until=0;
static std::atomic<unsigned> generation{0}, hits{0}, blocks{0}, empty{0}, peak{0}, slot{0}, fault{0};
static std::atomic<uint32_t> lastHit{0};
static std::atomic<unsigned> peaks[2]{}, transitions{0}, sent{0}, reason{0}, presses{0};
static std::atomic<bool> running{false};
static std::atomic<unsigned> probeFrames{0};
static bool checking=false;
static constexpr unsigned Probe=3;
static TaskHandle_t reader=nullptr;
// ESP32 classic I2S0 standard mode, matching the IDF data_in_sig.
// Keep the receiver clocked with the DAC but feed it zero without consent.
static void route(bool enabled) {
  esp_rom_gpio_connect_in_signal(enabled ? Board::DIN : GPIO_MATRIX_CONST_ZERO_INPUT,
                                 I2S0I_DATA_IN15_IDX,false);
}
static bool listening() { return running && (generation.load() & 3)==Jarvis; }
static void detect(unsigned epoch,unsigned event) {
  if(generation.load()!=epoch) return;
  if (!event) { reason=1; fault=epoch; return; }
  const auto now=millis();
  if (hits && now-lastHit.load()<2000) return;
  lastHit=now;
  ++hits;
}
static void capture(void*) {
  int16_t pcm[320], mono[160];
  unsigned previous=0, discard=0, channel=0, quiet=0;
  for (;;) {
    const unsigned key=generation.load();
    if (!(key & 3)) { delay(10); continue; }
    // Drop queued DMA data predating this press / local activation.
    if (previous!=key) { previous=key; discard=12; channel=0; quiet=0; }
    const size_t n=audio.readRawPCM16((uint8_t*)pcm,sizeof pcm,16000,2);
    if(key!=generation.load()) continue;
    if(n!=sizeof pcm) { ++empty; delay(2); continue; }
    if(discard) { --discard; continue; }
    if((key&3)==Probe) {
      // Internal ones should read as signed -1 on both slots. Never mix
      // this signal into the microphone counters or the speaker output.
      if(std::all_of(pcm,pcm+320,[](int16_t v){return v==-1;})) ++probeFrames;
      continue;
    }
    unsigned p[2]{};
    for(unsigned i=0;i<320;i++) p[i%2]=std::max(p[i%2],unsigned(abs(int(pcm[i]))));
    for(unsigned i=0;i<2;i++) if (p[i]>peaks[i]) peaks[i]=p[i];
    if(p[channel]<2 && p[channel^1]>p[channel]) channel^=1;
    // Sample just the input transitions. No waveform leaves the device.
    unsigned prev=GPIO.in1.val, edges=0;
    for(unsigned i=0;i<128;i++) {
      const unsigned in=GPIO.in1.val;
      edges+=((prev^in)>>(Board::DIN-32))&1;
      prev=in;
    }
    transitions+=edges;
    slot=channel;
    peak=p[channel];
    ++blocks;
#ifndef MN_BT_COMPACT
    if ((key&3)==Jarvis) {
      // Do not run neural inference on an absent microphone. After a second
      // of digital zero, stop feeding and restart the model on new sound.
      if(!p[channel]) {
        if(!running || ++quiet>=100) {
          if(running.exchange(false)) MuseWake::set(0,0,key);
          continue;
        }
      } else quiet=0;
      if(!running) {
        if(generation.load()!=key || fault) continue;
        MuseWake::set(3,MuseWake::Main,key);
        running=true;
      }
      // Protect the radio before the 36-frame queue saturates. Park the
      // worker even if the foreground loop is temporarily delayed.
      if(MuseWake::queued()>=24) {
        reason=2; fault=key; running=false; MuseWake::set(0,0,key);
        continue;
      }
      for(unsigned i=0;i<160;i++) mono[i]=pcm[2*i+channel];
      if (generation.load()==key) { MuseWake::feed(mono); ++sent; }
    }
#endif
  }
}
static void activate(unsigned next) {
  if ((generation.load()&3)==next) return;
  unsigned epoch=((generation.load()+4)&0x0ffffffc)|next;
  generation=epoch&~3u;
  if(next==Probe) esp_rom_gpio_connect_in_signal(GPIO_MATRIX_CONST_ONE_INPUT,I2S0I_DATA_IN15_IDX,false);
  else route(next!=Off);
  running=false;
#ifndef MN_BT_COMPACT
  MuseWake::set(0,0,epoch);
#endif
  if(next==Push) ++presses;
  peak=0;
  generation=epoch;
}
static bool select(int next,bool available) {
  const bool simulate=next==4;
  if(simulate) next=Push;
#ifdef MN_BT_COMPACT
  if(next==Jarvis) return false;
#endif
  if(next<0 || next>2 || (next && !available)) return false;
  if(next && !reader && xTaskCreatePinnedToCoreWithCaps(capture,"mic",8192,nullptr,4,&reader,0,
       MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)!=pdPASS) return false;
#ifndef MN_BT_COMPACT
  if(next==Jarvis && !MuseWake::start(detect)) return false;
#endif
  activate(Off);
  Board::pttMode(next==Push,simulate);
  checking=simulate;
  if(checking) probeFrames=0;
  if(next) {
    peaks[0]=0; peaks[1]=0; transitions=0; sent=0; reason=0;
  }
  mode=next;
  fault=0;
  until=millis()+(simulate?8000:120000);
  if(checking) activate(Probe);
  if (mode==Jarvis) activate(Jarvis);
  return true;
}
static void service(bool group) {
  if(!mode) return;
  if(group || fault || int32_t(millis()-until)>=0) {
    const unsigned error=fault.load();
    select(Off,true);
    fault=error;
    return;
  }
  if(checking && int32_t(until-millis())>7550) return;
  checking=false;
  if (mode==Push) activate(Board::talking()?Push:Off);
}
static const char* notice() {
  if (mode==Push) {
    if (!Board::talking()) return "Hold knob";
    static char meter[12];
    snprintf(meter,sizeof meter,"Peak %u%%",unsigned((100*peak.load()+16384)/32768));
    return meter;
  }
  if (mode==Jarvis) return hits && millis()-lastHit.load()<1500?"Detected":running?"Hey Jarvis":"Mic check";
  return nullptr;
}
static void status(cJSON *root) {
  auto* s=cJSON_AddObjectToObject(root,"voice");
  if(!s) return;
  cJSON_AddNumberToObject(s,"mode",mode);
  cJSON_AddNumberToObject(s,"rev",2);
  cJSON_AddNumberToObject(s,"reset",esp_reset_reason());
  cJSON_AddNumberToObject(s,"presses",presses);
  cJSON_AddNumberToObject(s,"probe",probeFrames);
  cJSON_AddNumberToObject(s,"max_l",peaks[0]);
  cJSON_AddNumberToObject(s,"max_r",peaks[1]);
  cJSON_AddNumberToObject(s,"edges",transitions);
  cJSON_AddNumberToObject(s,"sent",sent);
  cJSON_AddNumberToObject(s,"reason",reason);
#ifndef MN_BT_COMPACT
  cJSON_AddNumberToObject(s,"queue_max",MuseWake::queuePeak());
#else
  cJSON_AddBoolToObject(s,"wake_supported",false);
#endif
  cJSON_AddBoolToObject(s,"inference",listening());
  cJSON_AddBoolToObject(s,"capture",(generation.load()&3)==Push || (generation.load()&3)==Jarvis);
  cJSON_AddNumberToObject(s,"blocks",blocks);
  cJSON_AddNumberToObject(s,"empty",empty);
  cJSON_AddNumberToObject(s,"slot",slot);
  cJSON_AddNumberToObject(s,"peak",peak);
  cJSON_AddNumberToObject(s,"hits",hits);
#ifndef MN_BT_COMPACT
  cJSON_AddNumberToObject(s,"drops",MuseWake::drops());
  cJSON_AddNumberToObject(s,"processed",MuseWake::cancelled());
#endif
  cJSON_AddBoolToObject(s,"fault",bool(fault));
  cJSON_AddNumberToObject(s,"dma_block",heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA));
}
}
