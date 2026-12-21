// Included from RadioV01.ino after the playback label and cover stores.
// Network I/O and progressive image decoding never run on the I2S writer.
#pragma once
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "cJSON.h"

namespace radioMedia {
static bool radioMediaReady() {
  return audioModeRadioReady() && !MuseRadioTransport::state.stopped;
}
static std::mutex guard;
static uint32_t stationEpoch, artEpoch;
static bool fip;
static String origin, imageUrl;
static uint32_t nextPoll;
static bool fipHasTitle;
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
static void loadFip(uint32_t epoch) {
  constexpr size_t limit=32*1024;
  auto* json=(uint8_t*)heap_caps_malloc(limit+1,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!json) return;
  auto n=get("https://api.radiofrance.fr/livemeta/pull/7",json,limit);
  json[n]=0;
  auto* doc=n?cJSON_Parse((const char*)json):nullptr;
  free(json);
  if(!doc) return;
  auto field=cJSON_GetObjectItemCaseSensitive;
  auto* level=cJSON_GetArrayItem(field(doc,"levels"),0);
  auto* pos=field(level,"position");
  auto* key=cJSON_IsNumber(pos)?cJSON_GetArrayItem(field(level,"items"),pos->valueint):nullptr;
  auto* track=cJSON_IsString(key)?field(field(doc,"steps"),key->valuestring):nullptr;
  auto text=[&](const char* k){auto* v=field(track,k);return cJSON_IsString(v)?v->valuestring:"";};
  String title(text("title")),artist(text("authors")),url(text("visual"));
  cJSON_Delete(doc);
  if (!title.length()) return;
  if (!url.startsWith("https://www.radiofrance.fr/s3/") || !server(url).length()) url="";
  // Retain the canonical URL. Some Radio France images have no 120 px derivative.
  std::lock_guard<std::mutex> lock(guard);
  if (stationEpoch!=epoch || !radioMediaReady()) return;
  static uint32_t prior;
  static String priorTrack;
  String id=title+"\n"+artist+"\n"+url;
  if (prior!=epoch || id!=priorTrack) {
    fipHasTitle=true;
    prior=epoch;
    priorTrack=id;
    setPlaybackLabels(AudioMode::Radio,title.c_str(),artist.c_str(),false);
    setNetworkArtwork(AudioMode::Radio,nullptr);
    imageUrl=url;
    ++artEpoch;
  }
}
static void worker(void*) {
  uint32_t lastDone=0, lastAttempt=0, retryAt=0;
  unsigned attempts=0;
  for(;;) {
    ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(700));
    uint32_t epoch,token=0;
    bool poll=false;
    uint8_t* bytes=nullptr;
    size_t size=0;
    {
      std::lock_guard<std::mutex> lock(guard);
      epoch=stationEpoch;
      if (airBytes) {
        bytes=airBytes; airBytes=nullptr; size=airSize; token=airEpoch;
      } else if (fip && radioMediaReady() && (int32_t)(millis()-nextPoll)>=0) {
        poll=true;
        nextPoll=millis()+20000;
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
    bool needsClock=poll;
    if (!poll) {
      std::lock_guard<std::mutex> lock(guard);
      needsClock=lastDone!=artEpoch && imageUrl.startsWith("https://");
    }
    if (needsClock && time(nullptr)<1700000000) {
        static bool started;
        if (!started) { started=true; configTime(0,0,"pool.ntp.org"); }
        std::lock_guard<std::mutex> lock(guard);
        if (poll && epoch==stationEpoch) nextPoll=millis()+2500;
        continue;
    }
    if (poll) loadFip(epoch);
    String url;
    {
      std::lock_guard<std::mutex> lock(guard);
      if (epoch!=stationEpoch || lastDone==artEpoch || !imageUrl.length()) continue;
      url=imageUrl;
      token=artEpoch;
    }
    if (token!=lastAttempt) { lastAttempt=token; attempts=0; }
    if (attempts && (int32_t)(millis()-retryAt)<0) continue;
    constexpr size_t limit=128*1024;
    bytes=(uint8_t*)heap_caps_malloc(limit,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    String small=url;
    if (url.startsWith("https://www.radiofrance.fr/s3/"))
      small.replace("/400x400_","/120x120_");
    size=get(small,bytes,limit);
    void* pixels=size?decodeNetworkArtwork(bytes,size):nullptr;
    if (!pixels && small!=url) {
      // A stale task cannot display a previous station's thumbnail.
      bool current;
      { std::lock_guard<std::mutex> lock(guard); current=epoch==stationEpoch && token==artEpoch; }
      if (current) {
        size=get(url,bytes,limit);
        if (size) pixels=decodeNetworkArtwork(bytes,size);
      }
    }
    free(bytes);
    std::lock_guard<std::mutex> lock(guard);
    if (epoch==stationEpoch && token==artEpoch && radioMediaReady()) {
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
  fip=(origin=="https://icecast.radiofrance.fr" || origin=="http://icecast.radiofrance.fr" ||
       origin=="https://direct.fipradio.fr" || origin=="http://direct.fipradio.fr") &&
       (url.indexOf("/fip-hifi.")>=0 || url.indexOf("/fip-midfi.")>=0 || url.endsWith("/fip.mp3"));
  ++stationEpoch;
  ++artEpoch;
  fipHasTitle=false;
  nextPoll=millis()+1200;
  imageUrl="";
  setNetworkArtwork(AudioMode::Radio,nullptr);
  setPlaybackLabels(AudioMode::Radio,"","",false);
  if (fip) wake();
}
static void icyImage(String url) {
  if (!url.length() || url.length()>768) return;
  url.trim();
  std::lock_guard<std::mutex> lock(guard);
  if (fip || !origin.length() || server(url)!=origin || url==imageUrl) return;
  imageUrl=url;
  ++artEpoch;
  wake();
}
static void icyText(String text) {
  text.trim();
  std::lock_guard<std::mutex> lock(guard);
  if (fip && fipHasTitle) return;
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
