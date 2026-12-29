#include "Portal.h"
#ifdef MNCAST_BT
#include "MnBluetooth.h"
#endif
#include "PortalPage.h"
#include "Updates.h"
#include "MuseWroverProfile.h"
#include "MuseGroupLink.h"

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include "esp_ota_ops.h"
#include <atomic>
#include <initializer_list>
#include <cstring>

#include "improv_parser.h"
#include "serial_settings.h"

// The USB connector on both boards terminates at the UART bridge. The
// esp32-wrover serial profile proxies the same page through HTTP loopback.
namespace Portal {
namespace {
WebServer web(80);
const char* model;
const char* firmware;
bool ap = false, scanning = false;
improv_parser_t parser{};
std::atomic<unsigned> ipEvents{0};
uint32_t retryAt = 0, setupAt = 0;
constexpr uint32_t joinTimeout = 24000;
constexpr uint8_t wifiSettings = 1, currentState = 2, deviceInfo = 3, wifiNetworks = 4;
constexpr uint8_t ready = 2, provisioning = 3, provisioned = 4;
struct Credentials {
  char ssid[33];
  char pass[65];
};
struct Join {
  Credentials config;
  bool active, serial, started;
  unsigned ipEvent;
  uint32_t startAt, timeout;
} pending{};

bool due(uint32_t when) { return int32_t(millis() - when) >= 0; }
bool connected() {
  return WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress();
}

void clear(void* ptr, size_t count) {
  volatile uint8_t* p = static_cast<uint8_t*>(ptr);
  while (count--) *p++ = 0;
}

void setupAP() {
  if (ap) return;
  String mac = WiFi.macAddress();
  mac.replace(":", "");
  String ssid = String(MUSE_WROVER_LUXE ? "MuseLuxe-" : MUSE_WROVER_PROTO ? "MuseProto-" : "MnCast-") + mac.substring(8);
  ap = WiFi.softAP(ssid.c_str(), "museradio", 6, false, 2);
}

// The driver only stores candidate credentials in RAM. Commit to our own
// profile after getting an IP. A failed provision reconnects the old profile.
void connectSaved() {
  Credentials c{};
  Preferences pref;
  if (pref.begin("mw64", true)) {
    pref.getString("ssid", c.ssid, sizeof c.ssid);
    pref.getString("pass", c.pass, sizeof c.pass);
    pref.end();
  }
  if (c.ssid[0]) WiFi.begin(c.ssid, c.pass);
  else setupAP();
  clear(&c, sizeof c);
  retryAt = millis() + 30000;
}

bool store() {
  Preferences pref;
  if (!pref.begin("mw64", false)) return false;
  const auto& c = pending.config;
  bool ok = c.pass[0] ? pref.putString("pass", c.pass) == strlen(c.pass)
                      : (!pref.isKey("pass") || pref.remove("pass"));
  if (ok) ok = pref.putString("ssid", c.ssid) == strlen(c.ssid);
  pref.end();
  return ok;
}

bool requestJoin(const uint8_t* ssid, size_t n, const uint8_t* pass, size_t m, bool serial) {
  if (pending.active || scanning || n == 0 || n > 32 || m > 64 ||
      memchr(ssid, 0, n) || memchr(pass, 0, m)) return false;
  memcpy(pending.config.ssid, ssid, n);
  memcpy(pending.config.pass, pass, m);
  pending.serial = serial;
  pending.active = true;
  pending.startAt = millis() + (serial ? 0 : 350);
  return true;
}

void packet(uint8_t type, const uint8_t* data, size_t n) {
  uint8_t out[267] = {'\n','I','M','P','R','O','V',1,type,uint8_t(n)};
  memcpy(out + 10, data, n);
  uint8_t checksum = 0;
  for (size_t i = 1; i < n + 10; ++i) checksum += out[i];
  out[n + 10] = checksum;
  out[n + 11] = '\n';
  Serial.write(out, n + 12);
}

void state(uint8_t v) { packet(1, &v, 1); }
void error(uint8_t v) { packet(2, &v, 1); }
void result(uint8_t command, std::initializer_list<const char*> args) {
  uint8_t payload[255] = {command,0};
  size_t used = 2;
  for (auto value : args) {
    size_t n = strlen(value);
    if (used + n + 1 > sizeof payload) { error(255); return; }
    payload[used++] = n;
    memcpy(payload + used, value, n);
    used += n;
  }
  payload[1] = used - 2;
  packet(4, payload, used);
}
void provision(uint8_t command) {
  const String url = String("http://") + WiFi.localIP().toString() + "/";
  state(provisioned);
  result(command, {url.c_str()});
}
void networks(int count) {
  for (int i = 0; i < count && i < 32; ++i) {
    String ssid = WiFi.SSID(i);
    if (!ssid.length()) continue;
    bool duplicate = false;
    for (int j = 0; j < i; ++j) duplicate |= ssid == WiFi.SSID(j);
    if (!duplicate)
      result(wifiNetworks, {ssid.c_str(),String(WiFi.RSSI(i)).c_str(),
                            WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "NO" : "YES"});
  }
  WiFi.scanDelete();
  result(wifiNetworks, {});
  scanning = false;
}

void command(const uint8_t* data, size_t n, bool valid) {
  if (!valid || n < 2 || data[1] != n - 2) { error(1); return; }
  if (*data == SERIAL_SETTINGS_RPC) {
    serial_settings_handle(data, n, packet, "esp32-wrover", 80);
    return;
  }
  error(0);
  if (*data == wifiSettings) {
    if (n < 5 || size_t(data[2]) + 4 > n) { error(1); return; }
    size_t s = data[2], p = data[3 + s];
    if (s + p + 4 != n || !requestJoin(data + 3, s, data + 4 + s, p, true)) error(1);
    else state(provisioning);
    return;
  }
  if (n != 2) { error(1); return; }
  switch (*data) {
    case currentState:
      if (pending.active) state(provisioning);
      else if (connected()) provision(currentState);
      else state(ready);
      break;
    case deviceInfo: result(deviceInfo, {model,firmware,"ESP32",model}); break;
    case wifiNetworks: {
      if (pending.active || scanning) { error(255); return; }
      int count = WiFi.scanNetworks(true);
      if (count == WIFI_SCAN_RUNNING) scanning = true;
      else networks(count);
      break;
    }
    default: error(2);
  }
}

void serviceNetwork() {
  if (scanning) {
    int count = WiFi.scanComplete();
    if (count != WIFI_SCAN_RUNNING) networks(count);
  }
  if (pending.active) {
    if (!pending.started) {
      if (!due(pending.startAt)) return;
      pending.ipEvent = ipEvents.load();
      pending.started = true;
      pending.timeout = millis() + joinTimeout;
      WiFi.disconnect(false, false);
      WiFi.begin(pending.config.ssid, pending.config.pass);
      return;
    }
    bool joined = pending.ipEvent != ipEvents.load() && connected() &&
                  WiFi.SSID() == pending.config.ssid;
    if (!joined && !due(pending.timeout)) return;
    bool saved = joined && store();
    if (pending.serial) {
      if (saved) provision(wifiSettings);
      else { error(joined ? 255 : 3); state(ready); }
    }
    clear(&pending, sizeof pending);
    if (!saved) {
      WiFi.disconnect(false, false);
      connectSaved();
      return;
    }
  }
  if (connected()) {
    if (ap) {
      WiFi.softAPdisconnect(true);
      ap = false;
    }
    setupAt = millis() + 60000;
    retryAt = millis() + 30000;
  } else if (!scanning) {
    if (!ap && due(setupAt)) {
      setupAP();
      setupAt = millis() + 60000;
    }
    if (due(retryAt)) connectSaved();
  }
}

bool allowed(bool write = false) {
  web.sendHeader("Cache-Control", "no-store");
  String host = web.hostHeader();
  if (host.endsWith(":80")) host.remove(host.length() - 3);
  const bool local = web.client().remoteIP() == IPAddress(127,0,0,1);
  if ((!local && !(connected() && host == WiFi.localIP().toString()) &&
       !(ap && host == WiFi.softAPIP().toString())) ||
      (write && web.header("X-Muse-Settings") != "1")) {
    web.send(403,"text/plain","Open the radio settings at its local address.");
    return false;
  }
  return true;
}

void page() {
  if (allowed()) web.send_P(200, "text/html; charset=utf-8", settingsPage);
}
void info() {
  if (!allowed()) return;
  cJSON* root = cJSON_CreateObject();
  if (root) {
    cJSON_AddStringToObject(root, "firmware", firmware);
    cJSON_AddStringToObject(root, "model", model);
    auto* net = cJSON_AddObjectToObject(root, "network");
    cJSON_AddBoolToObject(net,"connected",connected());
    cJSON_AddBoolToObject(net,"setup",ap);
    cJSON_AddBoolToObject(net,"joining",pending.active);
    cJSON_AddStringToObject(net,"ip",WiFi.localIP().toString().c_str());
    status(root);
    Updates::status(root);
  }
  char* data = root ? cJSON_PrintUnformatted(root) : nullptr;
  cJSON_Delete(root);
  if (!data) { web.send(503, "text/plain", "Try again."); return; }
  web.send(200, "application/json", data);
  cJSON_free(data);
}
int number(const char* key) {
  String v = web.arg(key);
  if (v.isEmpty() || v.length() > 3 || v.length() != strspn(v.c_str(),"0123456789")) return -1;
  return v.toInt();
}
void change(const String& action) {
  if (!allowed(true)) return;
  bool ok = false;
  if (action=="update-check" || action=="update-install") {
    if(ap || !connected() || pending.active || scanning) {
      web.send(409,"text/plain","Connect to Wi-Fi first.");
      return;
    }
    ok=action=="update-check" ? Updates::check() : Updates::install(web.arg("version"));
  } else if (action == "lab-recovery") {
    // Test fixture only. Do not expose a reboot control on the LAN or
    // change the boot selector of an existing WROVER installation.
    if (web.client().remoteIP()!=IPAddress(127,0,0,1) || web.hostHeader()!="127.0.0.1" ||
        !serial_settings_active()) {
      web.send(403,"text/plain","Isolated serial bench only.");
      return;
    }
    const auto* app=esp_ota_get_running_partition();
    const auto* factory=esp_partition_find_first(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_FACTORY,"factory");
    const auto* data=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_OTA,"otadata");
    Preferences plan;
    ok=app && app->subtype==ESP_PARTITION_SUBTYPE_APP_OTA_0 && app->address==0xb0000 &&
       app->size==0x350000 && !strcmp(app->label,"player") &&
       data && data->address==0xd000 && data->size==8192 &&
       factory && factory->address==0x10000 && factory->size==0xa0000 &&
       plan.begin("lab_ota",true) && plan.getString("board")==BOARD_ID &&
       plan.getBytesLength("pin")==32 && plan.getUInt("length",0)>=4096 &&
       plan.getUInt("length",0)<=app->size && esp_ota_set_boot_partition(factory)==ESP_OK;
#ifdef MNCAST_VOICE
  } else if (action == "voice") {
    if (web.client().remoteIP()!=IPAddress(127,0,0,1) || web.hostHeader()!="127.0.0.1" ||
        !serial_settings_active()) {
      web.send(403,"text/plain","Local USB only.");
      return;
    }
    ok = voice(number("mode"));
#endif
#ifdef MNCAST_BT
  } else if(action=="bluetooth") {
    const String cmd=web.arg("command");
    ok=!updating() && (cmd=="auto-on" ? bluetoothAuto(true) :
                      cmd=="auto-off" ? bluetoothAuto(false) : MnBt::command(cmd.c_str()));
#endif
  } else if (action == "pairing") {
    // Wi-Fi requests, including ones with forged request headers, must
    // never receive the display code. Require the physical UART proxy.
    if (web.client().remoteIP() != IPAddress(127,0,0,1) ||
        web.hostHeader() != "127.0.0.1" || !serial_settings_active()) {
      web.send(403,"text/plain","Open settings over USB to see a pairing code.");
      return;
    }
    char digits[7]{};
    if (!MuseGroupLink::externalCode(digits) || digits[6] || strspn(digits,"0123456789") != 6) {
      web.send(409,"text/plain","Request pairing in Music Assistant first.");
    } else {
      char response[24];
      snprintf(response,sizeof response,"{\"pin\":\"%s\"}",digits);
      web.send(200,"application/json",response);
      clear(response,sizeof response);
    }
    clear(digits,sizeof digits);
    return;
  } else if (action == "group") {
    const String cmd = web.arg("command");
    const int index = number("index");
    if (cmd == "scan" || cmd == "cancel" || cmd == "stop") ok = group(cmd.c_str(), 0, "");
    else if (cmd == "share") {
      // Discovery prunes stale entries. Require the exact name that the
      // user saw and let the player reject moved or ambiguous rows.
      const String peer = web.arg("peer");
      ok = index >= 0 && index <= 4 && peer.length() && peer.length() <= 15 &&
           peer.length() == strlen(peer.c_str()) && group(cmd.c_str(), index, peer.c_str());
    } else if (index >= 0 && ((cmd == "discover" && index <= 1) ||
                            (cmd == "route" && index <= 2)))
      ok = group(cmd.c_str(), index, "");
  } else if (action == "sound" && web.hasArg("led")) {
#if MUSE_WROVER_MNCAST || MUSE_WROVER_LUXE
    ok = !web.hasArg("volume") && !web.hasArg("profile") && !web.hasArg("optical")
         && brightness(number("led"));
#endif
  } else if (action == "sound" && web.hasArg("optical")) {
    // Both routes must reject mixed writes, even on a board without optics.
#if MUSE_WROVER_MNCAST
    const String output = web.arg("optical");
    ok = !web.hasArg("volume") && !web.hasArg("profile") && output.length() == 1 &&
         (output == "0" || output == "1") && optical(output == "1");
#endif
  } else if (action == "sound" && web.hasArg("profile")) {
    int id = number("profile");
    ok = id >= 0 && !web.hasArg("volume") && profile(id);
  } else if (action == "sound") {
    int v = number("volume");
    ok = v >= 0 && v <= 100 && sound(v);
  } else if (action == "pick" && web.hasArg("active")) {
    int v = number("active");
    ok = (v == 0 || v == 1) && play(v == 1);
  } else if (action == "pick") {
    int row = number("preset");
    ok = row >= 0 && tune(row);
  } else if (action == "save") {
    int row = number("preset");
    String name = web.arg("name"), url = web.arg("url");
    name.trim();
    url.trim();
    ok = row >= 0 && name.length() && name.length() <= 48 && url.length() <= 256 &&
         name.length() == strlen(name.c_str()) &&
         url.length() == strlen(url.c_str()) && (url.startsWith("http://") || url.startsWith("https://")) &&
         !strpbrk(url.c_str()," \r\n\t") && !strpbrk(name.c_str(),"\r\n\t") &&
         save(row, name.c_str(), url.c_str());
  } else if (action == "lms") {
    int v = number("enabled");
    String host = web.arg("server");
    host.trim();
    ok = (v == 0 || v == 1) && host.length() < 64 &&
         host.length() == strspn(host.c_str(),"0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ.-") &&
         lms(v == 1, host.c_str());
  } else if (action == "wifi") {
    String s = web.arg("ssid"), p = web.arg("pass");
    ok = requestJoin(reinterpret_cast<const uint8_t*>(s.c_str()), s.length(),
                     reinterpret_cast<const uint8_t*>(p.c_str()), p.length(), false);
    if (p.length()) clear(p.begin(), p.length());
  }
  if (ok) web.send(200, "application/json", "{\"ok\":true}");
  else web.send(400, "text/plain", "Check the settings and try again.");
}
} // namespace

#if MUSE_WROVER_MNCAST
bool beginTrackFetch() {
#if W_OTA_ENABLED
  if(!Updates::https.claim()) return false;
  if(updating()) {
    Updates::https.release();
    return false;
  }
#endif
  return true;
}
void endTrackFetch() {
#if W_OTA_ENABLED
  Updates::https.release();
#endif
}
#endif

bool updating() {
#if W_OTA_ENABLED
  auto p=Updates::phase.load();
  return p==Updates::Phase::Checking || p==Updates::Phase::Restarting;
#else
  return false;
#endif
}
void updateKnob(uint32_t captured,bool cancel) {
#if MUSE_WROVER_MNCAST && W_OTA_ENABLED
  if(Updates::phase.load()!=Updates::Phase::Available) return;
  const bool online=!ap && !pending.active && !scanning && connected();
  const uint32_t now=millis();
  Updates::prompt.tick(now,online);
  const auto version=Updates::prompt.input(now,captured,cancel);
  if(version && !Updates::install(String(version))) {
    Updates::prompt.show(MnUpdate::Interrupted,W_VERSION);
  }
#endif
}
void begin(const char* label, const char* version) {
  model = label;
  firmware = version;
  Updates::begin();
  WiFi.persistent(false);
  WiFi.onEvent([](arduino_event_id_t) { ++ipEvents; }, ARDUINO_EVENT_WIFI_STA_GOT_IP);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  setupAt = millis() + joinTimeout;
  connectSaved();
  const char* headers[] = {"X-Muse-Settings"};
  web.collectHeaders(headers, 1);
  for (auto route : {"/", "/system", "/setup"}) web.on(route, HTTP_GET, page);
  web.on("/api/system", HTTP_GET, info);
  web.on("/api/sound", HTTP_POST, [] { change("sound"); });
  web.on("/radio/pick", HTTP_POST, [] { change("pick"); });
  web.on("/radio/save", HTTP_POST, [] { change("save"); });
  web.on("/api/lms", HTTP_POST, [] { change("lms"); });
  web.on("/wifi/save", HTTP_POST, [] { change("wifi"); });
  // These aliases are part of the existing esp32-wrover UART allowlist.
  web.on("/status.json", HTTP_GET, info);
  web.on("/config.json", HTTP_POST, [] { change(web.arg("action")); });
  web.on("/connect.json", HTTP_POST, [] { change("wifi"); });
  web.begin();
}

void service() {
  improv_parser_expire(&parser, millis());
  for (int n = 0; n < 384 && Serial.available() > 0; ++n) {
    int b = Serial.read();
    if (b < 0) break;
    improv_parser_feed(&parser, uint8_t(b), millis(), command);
  }
  serviceNetwork();
  web.handleClient();
#if MUSE_WROVER_MNCAST && W_OTA_ENABLED
  Updates::service(!ap && !pending.active && !scanning && connected());
#else
  Updates::service(false);
#endif
}
} // namespace Portal
