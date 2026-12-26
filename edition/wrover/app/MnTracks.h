#pragma once
#include <climits>
#ifdef ESP_PLATFORM
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#endif
#include "cJSON.h"
#define RADIOFRANCE_MOUNTS_ONLY
#include "RadioFrance.h"
#undef RADIOFRANCE_MOUNTS_ONLY

namespace MnTracks {
struct Track {
  char song[128]{}, performer[80]{};
  unsigned ttl=45;
};
inline const char* field(const cJSON* object,const char* name) {
  auto* p=cJSON_GetObjectItemCaseSensitive(object,name);
  return cJSON_IsString(p)?p->valuestring:"";
}
inline int number(const cJSON* object,const char* name,int fallback) {
  auto* p=cJSON_GetObjectItemCaseSensitive(object,name);
  return cJSON_IsNumber(p)?p->valueint:fallback;
}
inline bool parse(const char* body,size_t len,const char* id,int now,Track& out) {
  auto* root=cJSON_ParseWithLength(body,len);
  if(!root) return false;
  const cJSON *song=nullptr,*show=nullptr,*level=nullptr;
  const auto* steps=cJSON_GetObjectItemCaseSensitive(root,"steps");
  auto* levels=cJSON_GetObjectItemCaseSensitive(root,"levels");
  if(number(root,"stationId",-1)==atoi(id) || !strcmp(field(root,"stationId"),id)){
    cJSON_ArrayForEach(level,levels) {
      auto* key=cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(level,"items"),number(level,"position",-1));
      if(!cJSON_IsString(key)) continue;
      auto* p=cJSON_GetObjectItemCaseSensitive(steps,key->valuestring);
      if(!*field(p,"title") || number(p,"start",0)>now || number(p,"end",INT_MAX)<=now) continue;
      if(!strcmp(field(p,"embedType"),"song")) song=p;
      else show=p; // The innermost active programme can itself be nested.
    }
  }
  if(song && show && *field(song,"fatherStepId") &&
     strcmp(field(song,"fatherStepId"),field(show,"stepId"))) song=nullptr;
  const auto* item=song?song:show;
  if(item) {
    const char* who=field(item,"authors");
    if(!*who) who=field(item,song?"composers":"titleConcept");
    strlcpy(out.song,field(item,"title"),sizeof out.song);
    if(strcmp(out.song,who)) strlcpy(out.performer,who,sizeof out.performer);
    unsigned left=number(item,"end",INT_MAX)-now;
    if(left<out.ttl) out.ttl=left;
  }
  cJSON_Delete(root);
  return item!=nullptr;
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
