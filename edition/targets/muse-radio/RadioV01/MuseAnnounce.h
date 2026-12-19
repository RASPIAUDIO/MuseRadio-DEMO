#pragma once
#include "MuseSatellite.h"
#include <esp_http_client.h>
#include <esp_crt_bundle.h>
#include <esp_heap_caps.h>
#include <esp_mp3_dec.h>
#include <lwip/netdb.h>
#include <atomic>
#include <cmath>

namespace MuseHA {
// A single job, owned by the worker until done, then by the API task. Keep
// downloads off the input, audio and API tasks. Never log signed HA URLs.
struct Announcement {
  char url[1536]{};
  bool chime=false,ok=false;
  std::atomic<bool> done{false},aborted{false};
  uint32_t peer=0;
  static constexpr unsigned limit=16000*30, maxBytes=1024*1024;
  int16_t* pcm=nullptr;
  unsigned size=0;
  ~Announcement() { free(pcm); }
  static void tone(int16_t* p) {
    for (unsigned i=0;i<9600;i++) {
      unsigned j=i%4800;
      float env=std::min(j,160U)/160.f*(4800-j)/4800.f;
      p[i]=int16_t(12500*env*sinf((i<4800?660:880)*6.2831853f*j/16000));
    }
  }
  bool mp3(Wave& w,uint8_t* d,unsigned len) {
    if (len>=10 && !memcmp(d,"ID3",3)) {
      unsigned tag=0;
      for (unsigned i=6;i<10;i++) tag=(tag<<7)|(d[i]&127);
      if (tag>=len-10) return false;
      d+=tag+10; len-=tag+10;
    }
    void* decoder=nullptr;
    auto* buf=(uint8_t*)heap_caps_malloc(4608,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if (!buf || esp_mp3_dec_open(nullptr,0,&decoder)!=ESP_AUDIO_ERR_OK) { free(buf); return false; }
    bool ok=true;
    while(len>=4 && !aborted) {
      if (!memcmp(d,"TAG",3)) break;
      esp_audio_dec_in_raw_t raw{}; raw.buffer=d; raw.len=len;
      esp_audio_dec_out_frame_t frame{}; frame.buffer=buf; frame.len=4608;
      esp_audio_dec_info_t info{};
      auto result=esp_mp3_dec_decode(decoder,&raw,&frame,&info);
      if (result!=ESP_AUDIO_ERR_OK || !raw.consumed || raw.consumed>len ||
          (frame.decoded_size && (info.bits_per_sample!=16 || frame.decoded_size>4608 ||
           !w.append(buf,frame.decoded_size,info.sample_rate,info.channel)))) { ok=false; break; }
      len-=raw.consumed; d+=raw.consumed;
    }
    esp_mp3_dec_close(decoder);
    free(buf);
    return ok && w.n && !aborted;
  }
  bool fetch() {
    // Limit plain HTTP to the already authenticated satellite API peer.
    bool tls=!strncmp(url,"https://",8);
    if (!tls && strncmp(url,"http://",7)) return false;
    const char* authority=url+(tls?8:7);
    size_t n=strcspn(authority,":/");
    if (!n || n>=128 || strchr(authority,'@') || strpbrk(url,"\r\n ") || !strchr(authority,'/')) return false;
    char host[128]{}; memcpy(host,authority,n);
    addrinfo hints{},*res=nullptr;
    hints.ai_family=AF_INET;
    if (getaddrinfo(host,nullptr,&hints,&res)!=0 || !res) return false;
    bool same=((sockaddr_in*)res->ai_addr)->sin_addr.s_addr==peer;
    freeaddrinfo(res);
    if (!same) return false;
    auto* data=(uint8_t*)heap_caps_malloc(maxBytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if (!data) return false;
    esp_http_client_config_t cfg{};
    cfg.url=url; cfg.timeout_ms=4000; cfg.disable_auto_redirect=true;
    if (tls) cfg.crt_bundle_attach=esp_crt_bundle_attach;
    auto http=esp_http_client_init(&cfg);
    unsigned used=0; bool complete=false;
    uint32_t started=millis();
    if (http && esp_http_client_open(http,0)==ESP_OK) {
      int64_t bytes=esp_http_client_fetch_headers(http);
      if (esp_http_client_get_status_code(http)==200 && bytes<=maxBytes) {
        while (!aborted && millis()-started<14000U && used<maxBytes) {
          int got=esp_http_client_read(http,(char*)data+used,std::min(4096U,maxBytes-used));
          if (got<=0) break;
          used+=got;
          if (bytes>0 && used==bytes) break;
        }
        complete=esp_http_client_is_complete_data_received(http);
      }
    }
    if (http) esp_http_client_cleanup(http);
    if (complete && !aborted && used>=12) {
      unsigned prefix=chime?10400:0;
      pcm=(int16_t*)heap_caps_calloc(prefix+limit,2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
      if (pcm) {
        if (chime) tone(pcm);
        Wave wav{pcm+prefix,limit};
        bool valid=!memcmp(data,"RIFF",4)?wav.wav(data,used):mp3(wav,data,used);
        if (valid && wav.n) size=prefix+wav.n;
      }
    }
    free(data);
    return size>0;
  }
  static void worker(void* arg) {
    auto* job=static_cast<Announcement*>(arg);
    job->ok=job->fetch();
    job->done=true;
    vTaskDelete(nullptr);
  }
};
}
