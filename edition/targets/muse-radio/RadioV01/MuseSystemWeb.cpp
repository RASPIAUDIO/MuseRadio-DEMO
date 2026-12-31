#if ENABLE_MUSE_NETWORK_AUDIO

#include "MuseSystemWeb.h"
#if ENABLE_MUSE_LMS
#include "muse_lms.h"
#include "lms_budget.h"
#include "MuseDuplex.h"
#include "MuseGroup.h"
#include "MuseHA.h"
#include "MuseWake.h"
#include "MuseRemote.h"
#include "MuseStartup.h"
#include "MuseSpeaker.h"
#include <Preferences.h>
#include <mutex>
#include "LmsBrowserService.h"
#include "esp_heap_caps.h"
#endif

#include <Arduino.h>
#include <WebServer.h>
#include <WiFi.h>
#include <atomic>
#include <cstdlib>
#include <memory>
#include "AudioPlaybackMonitor.h"
#include "AirPlayService.h"
#include "MuseEqualizer.h"
#ifdef MUSE_PACKED_SYSTEM_PAGE
#if !ENABLE_MUSE_LMS
#error The packed System page requires the Squeezelite build
#endif
#include "miniz.h"
#include "MusePackedPage.h"
#else
#include "MuseSystemPage.h"
#endif
#include "NetworkAudioService.h"
#include "UsbAudioService.h"
#include "cJSON.h"
#include "mdns.h"
#include "sendspin_sink.h"

extern WebServer captiveServer;
#if ENABLE_MUSE_LMS
extern void museNowPlaying(cJSON*,AudioMode);
#endif
#if ENABLE_MUSE_LMS
namespace MuseRemote {
static std::mutex guard;
static Map bindings;
static Learning learn;
bool readFrame(uint32_t raw,Key& mapped) {
  std::lock_guard<std::mutex> lock(guard);
  // Take the timestamp after locking. A request may have started learning
  // on the other core between the RMT sample and lock acquisition.
  if (learn.consume(millis(),raw)) return true;
  if (raw && raw!=repeatCode) mapped=bindings.lookup(raw);
  return false;
}
}
#endif
namespace {
WebServer& web = captiveServer;
bool listening = false;
std::atomic<uint32_t> restartAt{0};
String localHost;

bool allow(bool modification = false) {
  if (web.client().remoteIP() == IPAddress(127, 0, 0, 1)) {
    web.sendHeader("Cache-Control", "no-store");
    return true;
  }
  if (WiFi.status() != WL_CONNECTED) {
    web.send(503, "text/plain", "Connect the radio to Wi-Fi first.");
    return false;
  }
  String host = web.hostHeader();
  if (host.endsWith(":80")) host.remove(host.length() - 3);
  if (host != WiFi.localIP().toString() && (localHost.isEmpty() || !host.equalsIgnoreCase(localHost))) {
    web.send(403, "text/plain", "Open the radio's local address.");
    return false;
  }
  if (modification && web.header("X-Muse-Settings") != "1") {
    web.send(403, "text/plain", "Open System to make this change.");
    return false;
  }
  web.sendHeader("Cache-Control", "no-store");
  return true;
}

void json(cJSON* document) {
#if ENABLE_MUSE_LMS
  // Adapt #593 locally, without changing global hooks for Sendspin or AirPlay.
  // Reserve internal memory for Wi-Fi, DMA and the USB endpoints.
  constexpr size_t capacity = 6144;
  char* data = document ? (char*)heap_caps_malloc(capacity, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) : nullptr;
  if (!data && document && heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) > 32768 + capacity)
    data = (char*)heap_caps_malloc(capacity, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (data && !cJSON_PrintPreallocated(document, data, capacity, false)) { free(data); data = nullptr; }
#else
  char* data = document ? cJSON_PrintUnformatted(document) : nullptr;
#endif
  cJSON_Delete(document);
  if (data) {
    web.send(200, "application/json", data);
    free(data);
  } else {
    web.send(503, "text/plain", "Settings are temporarily unavailable.");
  }
}

void saved(bool success) {
  if (success) web.send(200, "application/json", "{\"ok\":true}");
  else web.send(500, "text/plain", "Could not save settings.");
}

bool parseSwitch(const char* key, uint8_t& value) {
  const String input = web.arg(key);
  if (input != "0" && input != "1") return false;
  value = input[0] == '1';
  return true;
}

#if ENABLE_MUSE_LMS
extern "C" uint32_t muse_usb_status(unsigned);
#endif
void audioStatus(cJSON* output) {
  const auto source = audioModeCurrent();
  const auto pcm = audioPlaybackSnapshot(source, millis());
  NetworkAudioDiagnostics d{pcm.codec, nullptr, nullptr, 0};
  if (source == AudioMode::AirPlay && !networkAudioAirPlay2Running()) {
    d = {airPlayStreamCodec(), airPlayTimingLocked() ? "Locked" : airPlayActive() ? "Acquiring" : nullptr,
         "AirPlay queue drops", airPlayQueueDrops()};
  } else if (source == AudioMode::UsbAudio) {
    d = {pcm.receivingPcm ? "PCM" : nullptr, nullptr, "USB underruns", usbAudioUnderruns()};
  } else if (source == AudioMode::Spotify && pcm.receivingPcm) {
    d.codec = "Vorbis";
  } else {
    networkAudioDiagnostics(source, d);
  }
  cJSON_AddStringToObject(output, "source", audioModeName(source));
#if ENABLE_MUSE_LMS
  cJSON_AddNumberToObject(output, "volume", museOutputVolume());
  museNowPlaying(output,source);
  if (source == AudioMode::UsbAudio) {
    cJSON_AddNumberToObject(output,"usb_control_sent",muse_usb_status(0));
    cJSON_AddNumberToObject(output,"usb_control_done",muse_usb_status(1));
    cJSON_AddNumberToObject(output,"usb_control_reads",muse_usb_status(2));
  }
#endif
#if ENABLE_MUSE_LMS
  if (source == AudioMode::Radio) {
    d.counter = "Radio DMA gaps";
    d.events = museRadioGaps();
    cJSON_AddNumberToObject(output, "radio_missing_buffers", museRadioMissedBuffers());
    cJSON_AddNumberToObject(output, "radio_buffer_bytes", pcm.receivingPcm ? museRadioFillBytes() : 0);
    cJSON_AddNumberToObject(output, "radio_max_interval_ms", museRadioLongestIntervalMs());
  }
#endif
  if (d.codec) cJSON_AddStringToObject(output, "codec", d.codec);
  if (d.sync) cJSON_AddStringToObject(output, "sync", d.sync);
  cJSON_AddNumberToObject(output, "input_rate", pcm.inputRate);
  cJSON_AddNumberToObject(output, "output_rate", pcm.outputRate);
  cJSON_AddNumberToObject(output, "short_writes", pcm.shortWrites);
  if (d.counter) cJSON_AddStringToObject(output, "buffer_label", d.counter);
  cJSON_AddNumberToObject(output, "buffer_events", d.events);
}

#if ENABLE_MUSE_LMS
void irStatus(cJSON* obj) {
  if (!obj) return;
  using namespace MuseRemote;
  Learning state;
  Map current;
  {
    std::lock_guard<std::mutex> lock(guard);
    learn.tick(millis()); state=learn; current=bindings;
  }
  cJSON_AddBoolToObject(obj,"learning",state.active);
  cJSON_AddNumberToObject(obj,"pending",state.code);
  auto* codes=cJSON_AddArrayToObject(obj,"codes");
  if (codes) for (auto c:current.codes) cJSON_AddItemToArray(codes,cJSON_CreateNumber(c));
}
void remoteSettings() {
  if (!allow(true)) return;
  using namespace MuseRemote;
  const String op=web.arg("action"),slot=web.arg("slot"),code=web.arg("code");
  bool ok=false,write=false;
  Map next;
  {
    std::lock_guard<std::mutex> lock(guard);
    learn.tick(millis());
    next=bindings;
    if (op=="learn") { learn.begin(millis()); ok=true; }
    else if (op=="cancel") { learn.cancel(); ok=true; }
    else if (op=="reset") { next={}; write=true; }
    else if (slot.length() && slot.length()<=2 && slot==String(slot.toInt()) &&
             (op=="clear" || (op=="save" && learn.code && code==String(learn.code))))
      write=next.assign(slot.toInt(),op=="clear"?0:learn.code);
  }
  if (!ok && !write) { web.send(400,"text/plain","Select an action and learn a fresh key first."); return; }
  if (write) {
    // Only the web task writes flash. No flash operations on the IR task's PSRAM stack.
    Preferences store;
    ok=store.begin("muse-ir",false) && store.putBytes("map1",&next,sizeof(next))==sizeof(next);
    if (ok) {
      std::lock_guard<std::mutex> lock(guard);
      bindings=next; learn.cancel();
    }
  }
  saved(ok);
}
void saveWake() {
  if (!allow(true)) return;
  if (museUiBusy()) { web.send(409,"text/plain","Exit the radio menu first."); return; }
  if (web.hasArg("sound")) {
    const String sound=web.arg("sound");
    if (web.args()!=1 || (sound!="0" && sound!="1")) {
      web.send(400,"text/plain","Invalid wake sound");
      return;
    }
    saved(MuseHA::setWakeSound(sound=="1"));
    return;
  }
  const String w=web.arg("word"),a=web.arg("action"),s=web.arg("stop");
  const unsigned old=MuseHA::wakeConfig();
  const String l=web.hasArg("level")?web.arg("level"):String(MuseWake::level(old));
  // Older clients cannot consent to sharing a keyword.
  const String v=web.hasArg("verify")?web.arg("verify"):String("0");
  const String f=web.hasArg("follow")?web.arg("follow"):String("0");
  if ((f!="0" && f!="1") || (f=="1" && (w=="0" || a!="0")) || l.length()!=1 || v.length()!=1 || w.length()!=1 || a.length()!=1 || s.length()!=1 ||
      !MuseWake::valid(w[0]-'0',a[0]-'0',s[0]-'0',l[0]-'0',v[0]-'0')) {
    web.send(400,"text/plain","Invalid wake settings");
    return;
  }
  saved(MuseHA::saveWake(w[0]-'0',a[0]-'0',s[0]-'0',l[0]-'0',v[0]-'0',f[0]-'0'));
}
void savePlayer() {
  if (!allow(true)) return;
  muse_lms_config_t cfg{};
  String name = web.arg("name"), server = web.arg("server");
  name.trim(); server.trim();
  if (!parseSwitch("enabled", cfg.enabled) || name.isEmpty() || name.length() >= sizeof cfg.name ||
      server.length() >= sizeof cfg.server || strspn(server.c_str(),
        "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ.-") != server.length()) {
    web.send(400, "text/plain", "Enter a player name and an optional server hostname or IPv4 address.");
    return;
  }
  for (char c : name) {
    if ((uint8_t)c < 32 || c == ',') {
      web.send(400, "text/plain", "Remove control characters and commas from the player name.");
      return;
    }
  }
  name.toCharArray(cfg.name, sizeof cfg.name);
  server.toCharArray(cfg.server, sizeof cfg.server);
  saved(muse_lms_save(&cfg));
}

void playerStatus(cJSON* obj) {
  if (!obj) return;
  muse_lms_config_t cfg;
  muse_lms_config(&cfg);
  cJSON_AddBoolToObject(obj, "enabled", cfg.enabled);
  cJSON_AddStringToObject(obj, "name", cfg.name);
  cJSON_AddStringToObject(obj, "server", cfg.server);
  cJSON_AddBoolToObject(obj, "connected", muse_lms_connected());
  cJSON_AddBoolToObject(obj, "browser_available", lmsBrowserAvailable());
  cJSON_AddBoolToObject(obj, "page", lmsPageVisible());
  cJSON_AddBoolToObject(obj, "browsing", lmsBrowserIsOpen());
  cJSON_AddBoolToObject(obj, "paused", muse_lms_paused());
  cJSON_AddNumberToObject(obj, "underruns", muse_lms_underruns());
  cJSON_AddNumberToObject(obj, "clips", muse_lms_clips());
  cJSON_AddNumberToObject(obj, "limited", muse_lms_limited());
  cJSON_AddNumberToObject(obj, "replay_gain_q16", muse_lms_replay_gain());
  cJSON_AddNumberToObject(obj, "output_channels", muse_lms_channels());
  cJSON_AddNumberToObject(obj, "mic_blocks", usbMicSignalBlocks());
  cJSON_AddStringToObject(obj, "host", IPAddress(muse_lms_host()).toString().c_str());
  cJSON_AddNumberToObject(obj, "http_port", muse_lms_http());
  cJSON_AddStringToObject(obj, "ip", WiFi.localIP().toString().c_str());
  cJSON_AddNumberToObject(obj, "rssi", WiFi.RSSI());
  constexpr unsigned caps=MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
  multi_heap_info_t info{};
  heap_caps_get_info(&info,caps);
  cJSON_AddNumberToObject(obj, "ram", info.total_free_bytes);
  cJSON_AddNumberToObject(obj, "ram_min", info.minimum_free_bytes);
  cJSON_AddNumberToObject(obj, "ram_block", info.largest_free_block);
  cJSON_AddNumberToObject(obj, "ram_outside_pct", muse_outside_largest(info.total_free_bytes,info.largest_free_block));
  cJSON_AddNumberToObject(obj, "metadata_deferred", muse_lms_deferred(false));
  cJSON_AddNumberToObject(obj, "artwork_deferred", muse_lms_deferred(true));
  cJSON_AddNumberToObject(obj, "psram", heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
  cJSON_AddNumberToObject(obj, "cpu0", muse_cpu_percent(0));
  cJSON_AddNumberToObject(obj, "cpu1", muse_cpu_percent(1));
  cJSON_AddNumberToObject(obj, "elapsed_ms", muse_lms_elapsed());
  cJSON_AddNumberToObject(obj, "uptime", millis()/1000);
}
#endif

void status() {
  if (!allow()) return;
  cJSON* root = cJSON_CreateObject();
#if ENABLE_MUSE_LMS
  if (!root) { web.send(503, "text/plain", "Settings are temporarily unavailable."); return; }
  playerStatus(cJSON_AddObjectToObject(root, "lms"));
  irStatus(cJSON_AddObjectToObject(root,"ir"));
  museUiStatus(cJSON_AddObjectToObject(root,"display"));
  if (auto* ha=cJSON_AddObjectToObject(root,"ha")) {
    const unsigned config=MuseHA::wakeConfig();
    cJSON_AddNumberToObject(ha,"word",MuseWake::keyword(config));
    cJSON_AddNumberToObject(ha,"action",MuseWake::action(config));
    cJSON_AddNumberToObject(ha,"stop",MuseWake::stop(config));
    cJSON_AddNumberToObject(ha,"level",MuseWake::level(config));
    cJSON_AddBoolToObject(ha,"verify",MuseWake::verify(config));
    cJSON_AddBoolToObject(ha,"follow",MuseWake::follow(config));
    cJSON_AddBoolToObject(ha,"wakeSound",MuseWake::sound(config));
    cJSON_AddNumberToObject(ha,"wakeSounds",MuseHA::wakeSounds());
    cJSON_AddNumberToObject(ha,"replies",MuseHA::replyCount());
    cJSON_AddNumberToObject(ha,"followups",MuseHA::followCount());
    cJSON_AddBoolToObject(ha,"verifyReady",MuseHA::verificationReady());
    cJSON_AddNumberToObject(ha,"timers",MuseHA::timerCount());
    cJSON_AddNumberToObject(ha,"alarms",MuseHA::alarmCount());
    cJSON_AddNumberToObject(ha,"announcements",MuseHA::announcementCount());
    cJSON_AddNumberToObject(ha,"announceErrors",MuseHA::announcementErrors());
    cJSON_AddNumberToObject(ha,"messages",MuseHA::displayCount());
    cJSON_AddNumberToObject(ha,"wakeDrops",MuseWake::drops());
    cJSON_AddNumberToObject(ha,"wakeQueuePeak",MuseWake::queuePeak());
    cJSON_AddNumberToObject(ha,"wakeQueued",MuseWake::queued());
    cJSON_AddNumberToObject(ha,"aecLag",MuseWake::echoLag());
    cJSON_AddNumberToObject(ha,"aecMatch",MuseWake::coherence());
    cJSON_AddNumberToObject(ha,"aecBlocks",MuseWake::cancelled());
    cJSON_AddNumberToObject(ha,"aecResync",MuseWake::resyncs());
    cJSON_AddNumberToObject(ha,"aecReduction",MuseWake::suppression());
    cJSON_AddBoolToObject(ha,"armed",MuseHA::wakeArmed());
    cJSON_AddBoolToObject(ha,"detecting",MuseHA::wakeListening());
    cJSON_AddBoolToObject(ha,"enabled",MuseHA::enabled());
    cJSON_AddBoolToObject(ha,"connected",MuseHA::connected());
    cJSON_AddBoolToObject(ha,"listening",MuseHA::capturing());
    cJSON_AddBoolToObject(ha,"usb",web.client().remoteIP()==IPAddress(127,0,0,1));
  }
  if (auto* input=cJSON_AddObjectToObject(root,"duplex")) {
    auto& d=MuseDuplex::control;
    cJSON_AddStringToObject(input,"source",d.input());
    cJSON_AddBoolToObject(input,"ready",d.paired.load());
    cJSON_AddBoolToObject(input,"streaming",d.streaming && d.frames.load());
    cJSON_AddNumberToObject(input,"frames",d.frames.load());
    cJSON_AddNumberToObject(input,"drops",d.dropped.load());
  }
#endif
  const std::unique_ptr<char, decltype(&free)> data(mn_sendspin_status_json(), &free);
  cJSON* sendspin = data ? cJSON_Parse(data.get()) : nullptr;
#if ENABLE_MUSE_LMS
  MuseGroup::status(root);
#endif
  cJSON_AddItemToObject(root, "sendspin", sendspin ? sendspin : cJSON_CreateObject());
  cJSON_AddBoolToObject(root, "airplay2_enabled", networkAudioAirPlay2Enabled());
  audioStatus(cJSON_AddObjectToObject(root, "audio"));
#if ENABLE_MUSE_LMS
  cJSON_AddNumberToObject(root,"speaker_mode",MuseSpeaker::mode());
  cJSON_AddBoolToObject(root,"speaker_pwm",MuseSpeaker::modulating());
  cJSON_AddBoolToObject(root,"speaker_starting",MuseSpeaker::settling());
  cJSON_AddBoolToObject(root,"speaker_error",MuseSpeaker::failed());
#endif
  const auto eq = museEqualizerSettings();
  auto* dsp = cJSON_AddObjectToObject(root, "dsp");
  cJSON_AddBoolToObject(dsp, "enabled", eq.enabled);
  cJSON_AddBoolToObject(dsp, "loudness", eq.loudness);
  auto* bands = cJSON_AddArrayToObject(dsp, "bands");
  for (const int gain : eq.bands) cJSON_AddItemToArray(bands, cJSON_CreateNumber(gain));
  json(root);
}

void saveAirPlay() {
  if (!allow(true)) return;
  uint8_t enabled;
  if (!parseSwitch("enabled", enabled)) {
    web.send(400, "text/plain", "Invalid AirPlay setting.");
    return;
  }
  saved(networkAudioSetEnabled(AudioMode::AirPlay, enabled));
}

void saveSendspin() {
  if (!allow(true)) return;
#if ENABLE_MUSE_LMS
  if (web.hasArg("duplex")) {
    if (web.arg("duplex")!="off") {
      web.send(403,"text/plain","Select an input on the radio.");
      return;
    }
    MuseDuplex::control.stop();
    web.send(200,"application/json","{}");
    return;
  }
#endif
  uint8_t enabled;
  const String name = web.arg("name");
  if (!parseSwitch("enabled", enabled) || !name.length() || name.length() > 63) {
    web.send(400, "text/plain", "Enter a Sendspin name of 1–63 bytes.");
    return;
  }
#if ENABLE_MUSE_LMS
  if (!enabled) MuseDuplex::control.stop();
#endif
  saved(mn_sendspin_web_config(enabled, name.c_str(), false));
}

#if ENABLE_MUSE_LMS
void groupPlayer() {
  if (!allow(true)) return;
  if (web.arg("stop")=="1") MuseGroup::stop();
  else if (!MuseGroup::start(web.arg("peer").c_str(),web.arg("token").c_str())) {
    web.send(409, "text/plain", "Check the other Muse's local IPv4, group state and available memory.");
    return;
  }
  saved(true);
}
#endif

void pairingToken() {
  if (!allow(true)) return;
  const std::unique_ptr<char, decltype(&free)> token(networkAudioSendspinToken(), &free);
  if (!token) {
    web.send(409, "text/plain", "Enable Sendspin and restart the radio first.");
    return;
  }
  auto* result = cJSON_CreateObject();
  cJSON_AddStringToObject(result, "token", token.get());
  json(result);
}

void forgetPairings() {
  if (!allow(true)) return;
  const std::unique_ptr<char, decltype(&free)> info(mn_sendspin_status_json(), &free);
  auto* document = info ? cJSON_Parse(info.get()) : nullptr;
  const char* name = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(document, "name"));
  const bool enabled = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(document, "enabled"));
#if ENABLE_MUSE_LMS
  MuseDuplex::control.stop();
#endif
  const bool success = name && mn_sendspin_web_config(enabled, name, true);
  cJSON_Delete(document);
  saved(success);
}

void saveSound() {
  if (!allow(true)) return;
  if (museUiBusy()) { web.send(409,"text/plain","Exit the radio menu first."); return; }
  MuseEqualizerSettings settings{};
  if (!parseSwitch("enabled", settings.enabled) || !parseSwitch("loudness", settings.loudness)) {
    web.send(400, "text/plain", "Invalid sound settings.");
    return;
  }
  for (size_t i = 0; i < settings.bands.size(); ++i) {
    const String gain = web.arg(String("b") + i);
    char* end;
    const long db = strtol(gain.c_str(), &end, 10);
    if (!gain.length() || *end || db < -12 || db > 12) {
      web.send(400, "text/plain", "Band gains must be integers between -12 and 12 dB.");
      return;
    }
    settings.bands[i] = static_cast<int8_t>(db);
  }
  saved(museEqualizerSave(settings));
}
}

bool museAllowPresetChange() { return allow(true); }

void museSystemWebPage() {
  if (!allow()) return;
  if (web.arg("presets") == "1") return serveRadioPresets();
#ifdef MUSE_PACKED_SYSTEM_PAGE
  // Both HTTP and the USB settings bridge expect plain HTML. Keep the S3
  // ROM inflater and its complete output off the stack and out of DMA RAM.
  struct Page {
    tinfl_decompressor inflater;
    mz_uint8 html[musePageBytes];
  };
  const std::unique_ptr<Page, decltype(&heap_caps_free)> page(
      static_cast<Page*>(heap_caps_malloc(sizeof(Page), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)),
      &heap_caps_free);
  if (!page) {
    web.send(503, "text/plain", "Settings are temporarily unavailable.");
    return;
  }
  tinfl_init(&page->inflater);
  size_t in = sizeof(musePageZ), out = sizeof(page->html);
  const auto status = tinfl_decompress(&page->inflater, musePageZ, &in, page->html, page->html,
      &out, TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
  if (status != TINFL_STATUS_DONE || in != sizeof(musePageZ) || out != musePageBytes ||
      page->html[musePageBytes - 1] != 0) {
    web.send(500, "text/plain", "Could not load settings.");
    return;
  }
  const char* museSystemPage = reinterpret_cast<const char*>(page->html);
#endif
  web.send_P(200, PSTR("text/html; charset=utf-8"), museSystemPage);
}

void museSystemWebRegister() {
  static bool registered = false;
  if (!registered) {
    const char* headers[] = {"X-Muse-Settings"};
    web.collectHeaders(headers, 1);
    web.on("/system", HTTP_GET, museSystemWebPage);
    web.on("/api/system", HTTP_GET, status);
#if ENABLE_MUSE_LMS
    web.on("/advanced", HTTP_GET, museSystemWebPage);
    web.on("/api/lms", HTTP_POST, savePlayer);
    web.on("/api/speaker", HTTP_POST, []{
      if (!allow(true)) return;
      if (museUiBusy()) { web.send(409,"text/plain","Exit the radio menu first."); return; }
      const String value=web.arg("mode");
      if (web.args()!=1 || value.length()!=1 || !MuseSpeaker::valid(int(value[0])-'0')) {
        web.send(400,"text/plain","Invalid speaker mode."); return;
      }
      saved(MuseSpeaker::save(value[0]-'0'));
    });
    web.on("/api/startup-image", HTTP_POST, []{
      if (!allow(true)) return;
      if (museUiBusy()) { web.send(409, "text/plain", "Exit the radio menu first."); return; }
      MuseStartup::handle(web);
    });
    web.on("/api/display", HTTP_POST, []{
      if(!allow(true)) return;
      if(museUiBusy()) { web.send(409,"text/plain","Exit the radio menu first."); return; }
      if (web.hasArg("alarm")) {
        const auto cmd=web.arg("alarm");
        if ((cmd!="stop" && cmd!="snooze") || !museAlarmAction(cmd=="snooze")) {
          web.send(409,"text/plain","No matching active alarm."); return;
        }
        saved(true); return;
      }
      int indexes[20];
      int count=9;
      for(int j=9;j<19;j++) if(web.hasArg(String("s")+j)) count=19;
      if(web.hasArg("s19")) count=20;
      for(int j=0;j<count;j++) {
        const auto v=web.arg(String("s")+j);
        if (!v.length() || v.length()>2 || strspn(v.c_str(),"0123456789")!=v.length()) {
          web.send(400,"text/plain","Missing or invalid choice."); return;
        }
        indexes[j]=v.toInt();
      }
      if (!museUiApply(indexes,count)) { web.send(400,"text/plain","Invalid setting or storage failure."); return; }
      saved(true);
    });
    web.on("/api/wake", HTTP_POST, saveWake);
    web.on("/api/remote", HTTP_POST, remoteSettings);
    {
      Preferences store;
      MuseRemote::Map current{};
      const size_t bytes=store.begin("muse-ir",true) ? store.getBytesLength("map1") : 0;
      if (MuseRemote::compatibleMapSize(bytes) && store.getBytes("map1",&current,bytes)==bytes) {
        std::lock_guard<std::mutex> lock(MuseRemote::guard);
        MuseRemote::bindings=current;
      }
    }
    web.on("/api/homeassistant", HTTP_POST, MuseHA::settings);
#endif
    web.on("/api/airplay", HTTP_POST, saveAirPlay);
    web.on("/api/sendspin", HTTP_POST, saveSendspin);
    web.on("/api/sendspin/token", HTTP_POST, pairingToken);
#if ENABLE_MUSE_LMS
    web.on("/api/group", HTTP_POST, groupPlayer);
#endif
    web.on("/api/sendspin/forget", HTTP_POST, forgetPairings);
    web.on("/api/sound", HTTP_POST, saveSound);
    web.on("/api/restart", HTTP_POST, [] {
      if (!allow(true)) return;
      saved(true);
      restartAt = millis() + 500;
    });
    registered = true;
  }
}

void museSystemWebBegin() {
  if (listening) return;
  museSystemWebRegister();
  char name[MDNS_NAME_BUF_LEN]{};
  if (mdns_hostname_get(name) == ESP_OK && name[0]) localHost = String(name) + ".local";
  web.begin();
  listening = true;
}

void museSystemWebStop() {
  if (!listening) return;
  web.stop();
  listening = false;
}

void museSystemWebService() {
#if ENABLE_MUSE_LMS
  MuseStartup::expire();
#endif
  if (listening) web.handleClient();
  const uint32_t due = restartAt.load();
  if (due && static_cast<int32_t>(millis() - due) >= 0) ESP.restart();
}

#endif
