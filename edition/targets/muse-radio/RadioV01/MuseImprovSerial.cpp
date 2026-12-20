#if ENABLE_MUSE_NETWORK_AUDIO && ENABLE_USB_DEBUG_CDC

#include "MuseImprovSerial.h"
#include "DebugLog.h"

#include <Arduino.h>
#include <WiFi.h>
#include <array>
#include <atomic>
#include <cstring>
#include <initializer_list>
#include "improv_parser.h"
#include "serial_settings.h"
#include "usb_device_uac.h"

extern "C" void uac_device_debug_cdc_console_byte(uint8_t byte);

namespace {
constexpr uint8_t WifiSettings = 1;
constexpr uint8_t CurrentState = 2;
constexpr uint8_t DeviceInfo = 3;
constexpr uint8_t WifiNetworks = 4;
constexpr uint8_t Ready = 2;
constexpr uint8_t Provisioning = 3;
constexpr uint8_t Provisioned = 4;
constexpr uint32_t ConnectTimeout = 24000;

struct Request {
  std::array<uint8_t, 255> data;
  uint16_t length = 0;
  bool valid = false;
};

improv_parser_t parser{};
std::array<Request, 4> requests{};
size_t receiveHead = 0;
size_t receiveCount = 0;
portMUX_TYPE receiveMux = portMUX_INITIALIZER_UNLOCKED;
std::atomic<uint32_t> lastFrame{0};
std::atomic<unsigned> ipEvents{0};
std::atomic<bool> inProgress{false}, provisioning{false};
MuseSaveWifi saveCredentials = nullptr;
const char* version = "2.0";
struct {
  bool active = false;
  bool wasOnline = false;
  unsigned ipEvent = 0;
  uint32_t deadline = 0;
  char ssid[33]{};
  char password[65]{};
} joining;
bool scanning = false;
uint32_t lastScanReply = 0;
uint32_t restartAt = 0;

void erase(void* memory, size_t length) {
  volatile uint8_t* bytes = static_cast<uint8_t*>(memory);
  while (length--) *bytes++ = 0;
}

void received(const uint8_t* data, size_t length, bool valid) {
#if ENABLE_MUSE_LMS
  museUsbConsole(false);
#endif
  lastFrame.store(millis());
  portENTER_CRITICAL(&receiveMux);
  if (receiveCount < requests.size()) {
    auto& request = requests[(receiveHead + receiveCount++) % requests.size()];
    request.valid = valid && length <= request.data.size();
    if (request.valid) {
      request.length = length;
      memcpy(request.data.data(), data, length);
    }
  }
  portEXIT_CRITICAL(&receiveMux);
}

bool pop(Request& output) {
  portENTER_CRITICAL(&receiveMux);
  const bool waiting = receiveCount != 0;
  if (waiting) {
    auto& request = requests[receiveHead];
    output = request;
    erase(&request, sizeof(request));
    receiveHead = (receiveHead + 1) % requests.size();
    --receiveCount;
  }
  portEXIT_CRITICAL(&receiveMux);
  return waiting;
}

void forwardText() {
  uint8_t text[8];
  const size_t count = improv_parser_read(&parser, text, sizeof(text));
  for (size_t i = 0; i < count; ++i) uac_device_debug_cdc_console_byte(text[i]);
}

void packet(uint8_t type, const uint8_t* data, size_t length) {
  uint8_t out[267] = {'\n', 'I', 'M', 'P', 'R', 'O', 'V', 1, type, static_cast<uint8_t>(length)};
  memcpy(out + 10, data, length);
  uint8_t checksum = 0;
  for (size_t i = 1; i < length + 10; ++i) checksum += out[i];
  out[length + 10] = checksum;
  out[length + 11] = '\n';
  const size_t size = length + 12;
  size_t sent = 0;
#if ENABLE_MUSE_LMS
  constexpr unsigned maxAttempts = 50;
#else
  constexpr unsigned maxAttempts = 12;
#endif
  for (unsigned attempt = 0; sent < size && attempt < maxAttempts; ++attempt) {
    if (!uac_device_debug_cdc_connected()) return;
    size_t written = 0;
    uac_device_debug_cdc_write(out + sent, size - sent, &written);
    sent += written;
    if (sent < size) delay(4);
  }
}

void error(uint8_t reason) { packet(2, &reason, 1); }
void state(uint8_t value) { packet(1, &value, 1); }

void result(uint8_t cmd, std::initializer_list<const char*> strings) {
  uint8_t body[255] = {cmd, 0};
  size_t used = 2;
  for (const char* text : strings) {
    const size_t length = strlen(text);
    if (used + length + 1 > sizeof(body)) { error(255); return; }
    body[used++] = length;
    memcpy(body + used, text, length);
    used += length;
  }
  body[1] = used - 2;
  packet(4, body, used);
}

bool online() { return WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(); }

void reportProvisioned(uint8_t command) {
  const String url = String("http://") + WiFi.localIP().toString() + "/";
  state(Provisioned);
  result(command, {url.c_str()});
}

void reportNetworks(int count) {
  for (int i = 0; i < count && i < 32; ++i) {
    const String ssid = WiFi.SSID(i);
    if (ssid.isEmpty()) continue;
    bool duplicate = false;
    for (int prior = 0; prior < i; ++prior) duplicate |= WiFi.SSID(prior) == ssid;
    if (duplicate) continue;
    char strength[12];
    snprintf(strength, sizeof(strength), "%ld", static_cast<long>(WiFi.RSSI(i)));
    result(WifiNetworks, {ssid.c_str(), strength, WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "NO" : "YES"});
  }
  result(WifiNetworks, {});
  lastScanReply = millis();
}

void requestScan() {
  if (scanning) return;
  const int count = WiFi.scanComplete();
  if (count >= 0 && (!lastScanReply || millis() - lastScanReply < 30000)) {
    reportNetworks(count);
  } else if (count == WIFI_SCAN_RUNNING) {
    scanning = true;
  } else {
    const int started = WiFi.scanNetworks(true, true);
    if (started == WIFI_SCAN_RUNNING) scanning = true;
    else reportNetworks(started);
  }
}

void startWifi(const uint8_t* data, size_t length) {
  if (joining.active || restartAt) { error(255); return; }
  if (length < 3) { error(1); return; }
  const size_t ssidLength = data[0];
  if (!ssidLength || ssidLength > 32 || ssidLength + 2 > length) { error(1); return; }
  const uint8_t* password = data + ssidLength + 2;
  const size_t passwordLength = data[ssidLength + 1];
  if (passwordLength > 64 || ssidLength + passwordLength + 2 != length ||
      memchr(data + 1, 0, ssidLength) || memchr(password, 0, passwordLength)) { error(1); return; }
  memcpy(joining.ssid, data + 1, ssidLength);
  memcpy(joining.password, password, passwordLength);
  provisioning=true;
  joining.ipEvent = ipEvents.load();
  joining.wasOnline = online();
  joining.deadline = millis() + ConnectTimeout;
  joining.active = true;
  state(Provisioning);
  // Keep the software AP alive until the new network succeeds and is saved.
  WiFi.disconnect(false, false);
  WiFi.begin(joining.ssid, joining.password);
}

void command(const Request& request) {
  const auto* data = request.data.data();
  if (!request.valid || request.length < 2 || data[1] != request.length - 2) { error(1); return; }
  if (data[0] == SERIAL_SETTINGS_RPC) {
    serial_settings_handle(data, request.length, packet, "muse-s3", 80);
    return;
  }
  error(0);
  if (data[0] == WifiSettings) { startWifi(data + 2, data[1]); return; }
  if (data[1]) { error(1); return; }
  switch (data[0]) {
    case CurrentState:
      if (joining.active) state(Provisioning);
      else if (online()) reportProvisioned(CurrentState);
      else state(Ready);
      break;
    case DeviceInfo:
      result(DeviceInfo, {"Muse Radio", version, "ESP32-S3", "Muse Radio"});
      break;
    case WifiNetworks:
      requestScan();
      break;
    default:
      error(2);
  }
}
}

extern "C" void muse_usb_cdc_receive(uint8_t byte) {
  const auto now = millis();
  improv_parser_expire(&parser, now);
  forwardText();
  improv_parser_feed(&parser, byte, now, received);
  forwardText();
}

bool museImprovJoining() { return provisioning.load(); }

bool museImprovQuiet() {
  const uint32_t latest = lastFrame.load();
  return serial_settings_active() || inProgress.load() || (latest && millis() - latest < 1800);
}

void museImprovBegin(MuseSaveWifi save, const char* firmwareVersion) {
  saveCredentials = save;
  version = firmwareVersion;
  WiFi.onEvent([](arduino_event_id_t) { ++ipEvents; }, ARDUINO_EVENT_WIFI_STA_GOT_IP);
}

void museImprovService() {
  if (!saveCredentials) return;
  Request request{};
  if (pop(request)) {
    inProgress.store(true);
    command(request);
    erase(&request, sizeof(request));
  }
  if (scanning) {
    const int count = WiFi.scanComplete();
    if (count != WIFI_SCAN_RUNNING) {
      reportNetworks(count);
      scanning = false;
    }
  }
  if (joining.active) {
    if (ipEvents.load() != joining.ipEvent && online() && WiFi.SSID() == joining.ssid) {
      if (saveCredentials(joining.ssid, joining.password)) {
        reportProvisioned(WifiSettings);
        restartAt = millis() + 1800;
      } else {
        error(255);
        WiFi.disconnect(false, false);
        state(Ready);
        if (joining.wasOnline) restartAt = millis() + 1800;
      }
      erase(&joining, sizeof(joining));
    } else if (static_cast<int32_t>(millis() - joining.deadline) >= 0) {
      WiFi.disconnect(false, false);
      error(3);
      state(Ready);
      if (joining.wasOnline) restartAt = millis() + 1800;
      erase(&joining, sizeof(joining));
    }
  }
  if (!joining.active && !restartAt) provisioning=false;
  if (!scanning && !joining.active && !restartAt) inProgress.store(false);
  if (restartAt && static_cast<int32_t>(millis() - restartAt) >= 0) ESP.restart();
}

#endif
