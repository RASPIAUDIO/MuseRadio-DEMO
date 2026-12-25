// Included from RadioV01.ino after the playback label and cover stores.
// Network I/O and progressive image decoding never run on the I2S writer.
#pragma once
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "cJSON.h"
#include "RadioFrance.h"
#include <MuseStreamStart.h>

namespace radioMedia {
static bool radioMediaReady() {
  return audioModeRadioReady() && !MuseRadioTransport::state.stopped;
}
static std::mutex guard;
static uint32_t stationEpoch, artEpoch;
static const char* pullId;
static std::atomic<const char*> stationBadge{nullptr};
static String origin, imageUrl, programmeImage, currentTitle, currentArtist;
static uint32_t nextPoll,validUntil;
static uint32_t stationOpened, firstPcm;
static bool mediaPending;
static TaskHandle_t task;
static uint8_t* airBytes;
static size_t airSize;
static uint32_t airEpoch;
static std::atomic<uint32_t> airAt{},airPos{},airDuration{};

static size_t get(const String& url, uint8_t* dst, size_t limit) {
  if (!dst || !url.length() || !radioMediaReady()) return 0;
  esp_http_client_config_t config{};
  config.url=url.c_str();
  config.timeout_ms=3000;
  config.disable_auto_redirect=true;
  config.crt_bundle_attach=esp_crt_bundle_attach;
  config.buffer_size=2048;
  auto h=esp_http_client_init(&config);
  if (!h) return 0;
  size_t n=0;
  esp_http_client_set_header(h,"Accept-Encoding","identity");
  if (esp_http_client_open(h,0)==ESP_OK) {
    auto len=esp_http_client_fetch_headers(h);
    if (esp_http_client_get_status_code(h)==200 && len>=0 && size_t(len)<=limit) {
      while(n<limit && radioMediaReady()) {
        int got=esp_http_client_read(h,(char*)dst+n,limit-n);
        if (got<=0) break;
        n+=got;
        if (esp_http_client_is_complete_data_received(h)) break;
      }
      if (!esp_http_client_is_complete_data_received(h)) n=0;
    }
  }
  esp_http_client_cleanup(h);
  return n;
}
static String server(String url) {
  int split=url.indexOf("://");
  if (split<0 || (!url.startsWith("http://") && !url.startsWith("https://"))) return "";
  int end=url.indexOf('/',split+3);
  if(end<0 || url.indexOf('@')>=0 || url.indexOf('\\')>=0 ||
     url.indexOf('\r')>=0 || url.indexOf('\n')>=0) return "";
  return url.substring(0,end);
}
// Use PSRAM for the JSON tree as well as the response. A two-level France
// Musique programme contains many more strings than a single FIP track.
struct MediaAllocator : ArduinoJson::Allocator {
  void* allocate(size_t n) override { return heap_caps_malloc(n,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT); }
  void* reallocate(void* p, size_t n) override { return heap_caps_realloc(p,n,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT); }
  void deallocate(void* p) override { free(p); }
};

static void clearMetadata() { // guard held
  currentTitle="";
  currentArtist="";
  imageUrl="";
  programmeImage="";
  ++artEpoch;
  setNetworkArtwork(AudioMode::Radio,nullptr);
  setPlaybackLabels(AudioMode::Radio,"","",false);
}
static void loadMetadata(uint32_t epoch,const char* station) {
  constexpr size_t limit=32*1024;
  auto* json=(uint8_t*)heap_caps_malloc(limit,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if (!json) return;
  auto n=get(String("https://api.radiofrance.fr/livemeta/pull/")+station,json,limit);
  MediaAllocator memory;
  ArduinoJson::JsonDocument doc(&memory);
  bool ok=n && !ArduinoJson::deserializeJson(doc,reinterpret_cast<const char*>(json),n);
  free(json);
  if (!ok) return; // Brief network failure: keep the current entry until its deadline.
  auto selected=RadioFrance::select(doc.as<ArduinoJson::JsonObjectConst>(),station,time(nullptr));
  std::lock_guard<std::mutex> lock(guard);
  if (epoch!=stationEpoch || !radioMediaReady()) return;
  if (!*selected.title) {
    if (currentTitle.length()) clearMetadata();
    return;
  }
  validUntil=millis()+selected.ttl*1000;
  if (selected.ttl<=20) nextPoll=validUntil+300;
  if (currentTitle==selected.title && currentArtist==selected.artist &&
      imageUrl==selected.image && programmeImage==selected.programme) return;
  currentTitle=selected.title;
  currentArtist=selected.artist;
  imageUrl=selected.image;
  programmeImage=selected.programme;
  ++artEpoch;
  setNetworkArtwork(AudioMode::Radio,nullptr);
  setPlaybackLabels(AudioMode::Radio,currentTitle.c_str(),currentArtist.c_str(),false);
}
static void worker(void*) {
  uint32_t lastDone=0, lastAttempt=0, retryAt=0;
  unsigned attempts=0;
  for(;;) {
    ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(700));
    uint32_t epoch,token=0;
    const char* station=nullptr;
    uint8_t* bytes=nullptr;
    size_t size=0;
    {
      std::lock_guard<std::mutex> lock(guard);
      epoch=stationEpoch;
      if (airBytes) {
        bytes=airBytes; airBytes=nullptr; size=airSize; token=airEpoch;
      } else if (radioMediaReady()) {
        auto now=millis();
        if (mediaPending) {
          if (!MuseStreamStart::mediaReady(now,stationOpened,museRadioLastWriteMs(),firstPcm)) continue;
          mediaPending=false;
        }
        if (pullId) {
          if (currentTitle.length() && (int32_t)(now-validUntil)>=0) clearMetadata();
          if ((int32_t)(now-nextPoll)>=0) {
            station=pullId;
            nextPoll=now+20000;
          }
        }
      }
    }
    if (bytes) {
      void* pixels=decodeNetworkArtwork(bytes,size);
      free(bytes);
      std::lock_guard<std::mutex> lock(guard);
      if (token==airEpoch) setNetworkArtwork(AudioMode::AirPlay,pixels);
      free(pixels);
      continue;
    }
    if (!radioMediaReady()) continue;
    bool needsClock=station!=nullptr;
    if (!station) {
      std::lock_guard<std::mutex> lock(guard);
      needsClock=lastDone!=artEpoch && imageUrl.startsWith("https://");
    }
    if (needsClock && time(nullptr)<1700000000) {
        static bool started;
        if (!started) { started=true; configTime(0,0,"pool.ntp.org"); }
        std::lock_guard<std::mutex> lock(guard);
        if (station && epoch==stationEpoch) nextPoll=millis()+2500;
        continue;
    }
    if (station) loadMetadata(epoch,station);
    String url,backup;
    {
      std::lock_guard<std::mutex> lock(guard);
      if (epoch!=stationEpoch || lastDone==artEpoch || (!imageUrl.length() && !programmeImage.length())) continue;
      url=imageUrl;
      backup=programmeImage;
      token=artEpoch;
    }
    if (token!=lastAttempt) { lastAttempt=token; attempts=0; }
    if (attempts && (int32_t)(millis()-retryAt)<0) continue;
    constexpr size_t limit=128*1024;
    bytes=(uint8_t*)heap_caps_malloc(limit,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    auto current=[&](){ // guard held
      return epoch==stationEpoch && token==artEpoch && radioMediaReady() &&
          (!currentTitle.length() || (int32_t)(millis()-validUntil)<0);
    };
    auto fetch=[&](const String& address)->void* {
      {
        std::lock_guard<std::mutex> lock(guard);
        if (!bytes || airBytes || !current()) return nullptr;
      }
      size=get(address,bytes,limit);
      return size ? decodeNetworkArtwork(bytes,size) : nullptr;
    };
    auto picture=[&](const String& src)->void* {
      if (!src.length()) return nullptr;
      if (RadioFrance::uuid(src.c_str()))
        return fetch(String("https://www.radiofrance.fr/pikapi/images/")+src+"/120x120?webp=false");
      if (src.startsWith("https://www.radiofrance.fr/s3/") && src.indexOf("/400x400_")>=0) {
        String small=src;
        small.replace("/400x400_","/120x120_");
        if (auto* p=fetch(small)) return p;
        small.replace("/120x120_","/200x200_");
        if (auto* p=fetch(small)) return p;
      }
      return fetch(src);
    };
    void* pixels=picture(url);
    if (!pixels) pixels=picture(backup);
    free(bytes);
    std::lock_guard<std::mutex> lock(guard);
    if (current() && !airBytes) {
      if (pixels) setNetworkArtwork(AudioMode::Radio,pixels);
      if (pixels || ++attempts>=3) lastDone=token;
      else retryAt=millis()+5000*attempts;
    }
    free(pixels);
  }
}
static void wake() {
  if (!task) xTaskCreatePinnedToCoreWithCaps(worker,"media",14336,nullptr,1,&task,0,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if (task) xTaskNotifyGive(task);
}
static void stationStart(const char* link) {
  std::lock_guard<std::mutex> lock(guard);
  String url(link);
  origin=server(url);
  const auto rf=RadioFrance::identify(url.c_str());
  pullId=rf.id;
  stationBadge.store(rf.badge);
  ++stationEpoch;
  stationOpened=millis();
  firstPcm=0;
  mediaPending=true;
  nextPoll=stationOpened+1200;
  clearMetadata();
  if (pullId) wake();
}
static void icyImage(String url) {
  if (!url.length() || url.length()>768) return;
  url.trim();
  std::lock_guard<std::mutex> lock(guard);
  if (pullId || !origin.length() || server(url)!=origin || url==imageUrl) return;
  imageUrl=url;
  ++artEpoch;
  wake();
}
static void icyText(String text) {
  text.trim();
  std::lock_guard<std::mutex> lock(guard);
  if (pullId && currentTitle.length()) return;
  String artist;
  int sep=text.indexOf(" - ");
  if (sep>0 && sep+3<(int)text.length()) { artist=text.substring(0,sep); text.remove(0,sep+3); }
  setPlaybackLabels(AudioMode::Radio,text.c_str(),artist.c_str(),false);
}
}
void museRaopPicture(const uint8_t* bytes,int size) {
  using namespace radioMedia;
  std::lock_guard<std::mutex> lock(guard);
  free(airBytes); airBytes=nullptr; ++airEpoch;
  setNetworkArtwork(AudioMode::AirPlay,nullptr);
  if(!bytes || size<=0 || size>128*1024) return;
  airBytes=(uint8_t*)heap_caps_malloc(size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!airBytes) return;
  memcpy(airBytes,bytes,size);
  airSize=size;
  wake();
}
void museRaopPosition(int position,int total) {
  radioMedia::airAt=millis();
  radioMedia::airPos=position>0?position:0;
  radioMedia::airDuration=total>0?total:0;
}
