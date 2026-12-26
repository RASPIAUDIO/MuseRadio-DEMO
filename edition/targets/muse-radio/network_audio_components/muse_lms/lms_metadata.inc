#include "lms_budget.h"

// Keep document nodes out of the default (internal) heap. Do not change
// cJSON hooks globally. Only this polling task uses this allocator.
struct LmsStatusAllocator : ArduinoJson::Allocator {
  void* allocate(size_t n) override { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
  void* reallocate(void* p, size_t n) override { return heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
  void deallocate(void* p) override { free(p); }
};

// Runs on a separate low priority task. Only query the connected LMS host.
// No credentials, third-party URLs or redirects are used for artwork.
static size_t readLmsResponse(const String& url, const char* request, uint8_t* output, size_t limit) {
  NetworkClient client;
  HTTPClient http;
  http.setConnectTimeout(850);
  http.setTimeout(1200);
  http.setReuse(false);
  http.useHTTP10(true);
  if (!http.begin(client, url)) return 0;
  if (request) http.addHeader("Content-Type", "application/json");
  const int code = request ? http.POST(String(request)) : http.GET();
  const int size = http.getSize();
  size_t n = 0;
  if (code == HTTP_CODE_OK && size > 0 && size_t(size) <= limit) {
    auto* stream = http.getStreamPtr();
    if (stream && stream->readBytes(output, size) == size_t(size)) n = size;
  }
  http.end();
  return n;
}

void muse_lms_stop_request(uint32_t ip, uint16_t port, const char* mac) {
  char addr[INET_ADDRSTRLEN], query[128];
  if (!inet_ntop(AF_INET, &ip, addr, sizeof(addr))) return;
  snprintf(query, sizeof(query),
    "{\"id\":2,\"method\":\"slim.request\",\"params\":[\"%s\",[\"stop\"]]}", mac);
  uint8_t response[256];
  readLmsResponse(String("http://") + addr + ":" + String(port) + "/jsonrpc.js", query, response, sizeof response);
}

void muse_lms_refresh(uint32_t token, uint32_t ip, uint16_t port, const char* mac) {
  static uint32_t previousToken;
  static String previousTrack;
  static LmsCoverRetry retry;
  char addr[INET_ADDRSTRLEN], query[164];
  if (!inet_ntop(AF_INET, &ip, addr, sizeof(addr))) return;
  const String root = String("http://") + addr + ":" + String(port);
  snprintf(query, sizeof(query),
    "{\"id\":1,\"method\":\"slim.request\",\"params\":[\"%s\",[\"status\",\"-\",1,\"tags:altNKc\"]]}", mac);
  constexpr size_t limit = 12 * 1024;
  auto* json = static_cast<uint8_t*>(heap_caps_malloc(limit+1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!json) return;
  size_t n = readLmsResponse(root+"/jsonrpc.js", query, json, limit);
  json[n] = 0;
  LmsStatusAllocator storage;
  ArduinoJson::JsonDocument reply(&storage);
  const bool valid=n && !ArduinoJson::deserializeJson(reply, static_cast<const uint8_t*>(json), n);
  free(json);
  if (!valid) return;
  auto result=reply["result"].as<ArduinoJson::JsonObjectConst>();
  // LMS may not resend audg after STOP. Reuse its saved slider from the
  // existing status request, only if neither the knob nor audg has spoken.
  auto slider = result["mixer volume"];
  if (muse_lms_variable_volume() && slider.is<double>()) {
    const double level = slider.as<double>();
    if (level >= -100 && level <= 100)
      lms.volume(token, level > 0 ? uint8_t(std::lround(level)) : 0, level <= 0, true);
  }
  auto item=result["playlist_loop"][0].as<ArduinoJson::JsonObjectConst>();
  auto field = [item](const char* key) { return item[key] | ""; };
  String title(field("title")), artist(field("artist")), album(field("album"));
  String stationName(field("remote_title")), artwork(field("artwork_url")), coverId(field("coverid"));
  const char* current=result["current_title"] | "";
  if (!title.length()) title=current;
  const double seconds=result["duration"].as<double>();
  const bool live=(result["remote"].as<bool>() || result["remote"].as<int>()!=0) && seconds<=0;
  if (!live) stationName="";
  if (live && !stationName.length() && *current &&
      title!=current && !strstr(current,"://")) stationName=current;
  // Some streams send their file name or address as the title
  // ("franceculture-hifi.aac"): one word with a short extension, or a URL.
  // Show the station's name instead.
  if (live && stationName.length() && title.indexOf(' ')<0) {
    const int ext=int(title.length())-title.lastIndexOf('.');
    if (title.indexOf("://")>=0 || (title.lastIndexOf('.')>0 && ext>=3 && ext<=5)) title="";
  }
  auto position=result["time"];
  if (position.is<double>() && !live) {
    // Only a real gap (a seek): small differences are network and buffer delay.
    const int32_t offset=int32_t(position.as<double>()*1000)-int32_t(muse_lms_elapsed());
    lmsOffsetMs=offset>2000 ? offset : 0;
    // Once the silent hold is over, the new stream plays: the offset is final.
    const uint32_t hold=lmsHoldUntil.load();
    if (offset>2000 && (!hold || (int32_t)(millis()-hold)>=0)) lmsResumePending=false;
  }
  reply.clear();
  if (!title.length() && stationName.length()) title=stationName;
  if (!title.length() || !lms.owns(token)) return;
  const String track = title + "\n" + artist + "\n" + album + "\n" + stationName +
                       "\n" + artwork + "\n" + coverId;
  lmsLive=live;
  lmsDurationMs=!live && seconds>0 ? uint32_t(seconds*1000) : 0;   // reply already freed
  if (token == previousToken && previousTrack == track) {
    if (!retry.ready(millis())) return;
  } else {
    previousToken=token;
    previousTrack=track;
    retry={};
    lms.metadata(token,title.c_str(),artist.length()?artist.c_str():album.c_str(),stationName.c_str());
    lms.artwork(token,nullptr);
  }
#if defined(MUSE_WROVER)
  // Neither the Luxe nor the monochrome MnCast display consumes cover art.
  // Keep the text, but skip the 128 KiB JPEG allocation and both requests.
  return;
#endif
  // Retry the same cover later without clearing a visible title or
  // counting low memory as a server failure. Always re-check the token.
  if (!muse_lms_memory_ready(true)) {
    muse_lms_defer_art();
    retry.defer(millis());
    return;
  }
  constexpr size_t maxArt = 128 * 1024;
  auto* jpeg = static_cast<uint8_t*>(heap_caps_malloc(maxArt, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!jpeg) { muse_lms_defer_art(); retry.defer(millis()); return; }
  size_t size = readLmsResponse(root+"/music/current/cover_150x150.jpg?player="+mac, nullptr, jpeg, maxArt);
  void* pixels = size && lms.owns(token) ? events.decodeArtwork(jpeg, size) : nullptr;
  // Only accept relative, image-specific LMS paths. Never fetch an arbitrary
  // stream-supplied host. The server handles external art via music/current.
  if (!pixels && lms.owns(token)) {
    String fallback;
    if (coverId.length()==8 && strspn(coverId.c_str(),"0123456789abcdefABCDEF")==8)
      fallback="/music/"+coverId+"/cover_150x150.jpg";
    if (artwork.startsWith(root+"/")) artwork.remove(0,root.length());
    if (artwork.length()<=768 && (artwork.startsWith("/imageproxy/") ||
        artwork.startsWith("/music/") || artwork.startsWith("/plugins/")) &&
        artwork.indexOf("..")<0 && artwork.indexOf('\\')<0 &&
        artwork.indexOf('\r')<0 && artwork.indexOf('\n')<0) fallback=artwork;
    if (!fallback.length() && live) fallback="/music/current/cover.jpg?player="+String(mac);
    if (fallback.length()) {
      size=readLmsResponse(root+fallback,nullptr,jpeg,maxArt);
      if (size && lms.owns(token)) pixels=events.decodeArtwork(jpeg,size);
    }
  }
  free(jpeg);
  if (pixels && lms.owns(token) && lms.artwork(token,pixels)) retry={};
  else if (!muse_lms_memory_ready(true)) {
    muse_lms_defer_art();
    retry.defer(millis());
  } else retry.failed(millis());
  free(pixels);
}
