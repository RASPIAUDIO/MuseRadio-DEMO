#pragma once
#include <climits>
#ifdef ESP_PLATFORM
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#endif
#include <ArduinoJson.h>
#define RADIOFRANCE_MOUNTS_ONLY
#include "RadioFrance.h"
#undef RADIOFRANCE_MOUNTS_ONLY

namespace MnTracks {
struct Track {
  char song[128]{}, performer[80]{};
  unsigned ttl=45;
};
// With Bluetooth running the real board has about 30 KiB of internal RAM.
// The response and JSON tree use PSRAM. Leave headroom for audio and networking.
inline bool canFetch(size_t internal,size_t block,size_t psram) {
  return internal>=20*1024 && block>=4096 && psram>=256*1024;
}
#ifdef ESP_PLATFORM
class TrackAllocator final : public ArduinoJson::Allocator {
  static constexpr auto caps=MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT;
 public:
  void* allocate(size_t n) override { return heap_caps_malloc(n,caps); }
  void* reallocate(void* p,size_t n) override { return heap_caps_realloc(p,n,caps); }
  void deallocate(void* p) override { heap_caps_free(p); }
};
#endif
inline bool parse(const char* body,size_t len,const char* id,int now,Track& out) {
  using namespace ArduinoJson;
#ifdef ESP_PLATFORM
  TrackAllocator allocator;
  JsonDocument root(&allocator);
#else
  JsonDocument root;
#endif
  if(deserializeJson(root,body,len) || root.overflowed()) return false;
  const JsonVariantConst station=root["stationId"];
  if(station.is<int>() ? station.as<int>()!=atoi(id) : strcmp(station | "",id)) return false;
  JsonObjectConst song,show;
  const auto steps=root["steps"].as<JsonObjectConst>();
  for(JsonObjectConst level:root["levels"].as<JsonArrayConst>()) {
    const int pos=level["position"] | -1;
    if(pos<0) continue;
    const char* key=level["items"][size_t(pos)].as<const char*>();
    if(!key) continue;
    const auto p=steps[key].as<JsonObjectConst>();
    if(!*(p["title"] | "") || (p["start"] | 0)>now || (p["end"] | INT_MAX)<=now) continue;
    if(p["embedType"]=="song") song=p;
    else show=p; // The innermost active programme can itself be nested.
  }
  if(song && show && *(song["fatherStepId"] | "") &&
     strcmp(song["fatherStepId"] | "",show["stepId"] | "")) song=JsonObjectConst();
  const auto item=song?song:show;
  if(!item) return false;
  const char* who=item["authors"] | "";
  if(!*who) who=item[song?"composers":"titleConcept"] | "";
  strlcpy(out.song,item["title"] | "",sizeof out.song);
  strlcpy(out.performer,strcmp(out.song,who)?who:"",sizeof out.performer);
  const unsigned left=(item["end"] | INT_MAX)-now;
  if(left<out.ttl) out.ttl=left;
  return true;
}
#ifdef ESP_PLATFORM
inline std::atomic<int> status{},bytes{};
inline bool fetch(const char* id,Track& out) {
  status=-1; bytes=0;
  char url[80];
  snprintf(url,sizeof url,"https://api.radiofrance.fr/livemeta/pull/%s",id);
  constexpr int limit=32768;
  auto* buf=(char*)heap_caps_malloc(limit+1,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!buf) return false;
  esp_http_client_config_t cfg{};
  cfg.url=url; cfg.timeout_ms=6000; cfg.buffer_size=2048;
  cfg.crt_bundle_attach=esp_crt_bundle_attach;
  cfg.disable_auto_redirect=true;
  auto client=esp_http_client_init(&cfg);
  int n=0;
  if(client) {
    esp_http_client_set_header(client,"Accept-Encoding","identity");
    const auto rc=esp_http_client_open(client,0);
    status=rc==ESP_OK?-2:-int(rc);
    if(rc==ESP_OK && esp_http_client_fetch_headers(client)>=0 &&
       (status=esp_http_client_get_status_code(client))==200) {
      while(n<limit && !esp_http_client_is_complete_data_received(client)) {
        int chunk=esp_http_client_read(client,buf+n,std::min(2048,limit-n));
        if(chunk<=0) break;
        n+=chunk;
        delay(1);
      }
      bytes=n;
      if(!esp_http_client_is_complete_data_received(client)) n=0;
    }
    esp_http_client_cleanup(client);
  }
  bool ok=n>0 && n<=limit && parse(buf,n,id,int(time(nullptr)),out);
  free(buf);
  return ok;
}
#endif
}
