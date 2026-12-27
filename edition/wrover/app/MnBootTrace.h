#pragma once
#include "esp_attr.h"
#include "esp_rom_sys.h"
#include "esp_system.h"
#include "esp_heap_caps.h"
#include "AudioModeController.h"
#include "cJSON.h"

// RTC slow memory only. Never write NVS from the audio path or record content.
namespace MnBootTrace {
struct Entry { uint32_t sequence, ms, from, source, freeBytes, polls, seal; };
static RTC_NOINIT_ATTR volatile Entry history[2];
static Entry previous{};
static bool retained;
static uint32_t cpu0, cpu1, sequence, last;
static AudioMode mode=AudioMode::Radio, from=AudioMode::Radio;

static uint32_t check(const Entry& e) {
  return 0x4d4e7301u ^ e.sequence ^ e.ms ^ (e.from<<16) ^ (e.source<<24) ^ e.freeBytes ^ e.polls;
}
inline void begin() {
  cpu0=esp_rom_get_reset_reason(0);
  cpu1=esp_rom_get_reset_reason(1);
  for(auto& slot:history) {
    Entry e{slot.sequence,slot.ms,slot.from,slot.source,slot.freeBytes,slot.polls,slot.seal};
    if(esp_reset_reason()!=ESP_RST_POWERON && e.sequence>previous.sequence &&
       e.seal==check(e) && e.source<unsigned(AudioMode::Count) && e.from<unsigned(AudioMode::Count)) {
      previous=e;
      retained=true;
    }
    slot.sequence=0;
  }
  esp_rom_printf("MN boot idf=%u raw=%u/%u retained=%u ms=%u from=%u to=%u free=%u polls=%u\n",
    unsigned(esp_reset_reason()),cpu0,cpu1,unsigned(retained),previous.ms,previous.from,
    previous.source,previous.freeBytes,previous.polls);
}
inline void sample(uint32_t now,AudioMode current,unsigned polls) {
  if(current==mode && now-last<500) return;
  if(current!=mode) { from=mode; mode=current; }
  last=now;
  Entry e{++sequence,now,unsigned(from),unsigned(current),
    heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),polls,0};
  auto& slot=history[e.sequence&1];
  slot.sequence=0;
  slot.ms=now;
  slot.from=e.from;
  slot.source=e.source;
  slot.freeBytes=e.freeBytes;
  slot.polls=polls;
  slot.seal=check(e);
  slot.sequence=e.sequence;
}
inline void status(cJSON* root) {
  auto* o=cJSON_AddObjectToObject(root,"boot");
  if(!o) return;
  cJSON_AddNumberToObject(o,"idf",esp_reset_reason());
  cJSON_AddNumberToObject(o,"raw0",cpu0);
  cJSON_AddNumberToObject(o,"raw1",cpu1);
  if(!retained) return;
  cJSON_AddNumberToObject(o,"last_ms",previous.ms);
  cJSON_AddStringToObject(o,"from",audioModeName(AudioMode(previous.from)));
  cJSON_AddStringToObject(o,"source",audioModeName(AudioMode(previous.source)));
  cJSON_AddNumberToObject(o,"ram",previous.freeBytes);
  cJSON_AddNumberToObject(o,"track_polls",previous.polls);
}
}
