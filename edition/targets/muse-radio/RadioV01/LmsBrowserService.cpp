#if defined(ENABLE_MUSE_LMS) && ENABLE_MUSE_LMS
#include <Arduino.h>
// MuseHTTPClient.h picks Arduino's HTTPClient: cspot's bell ships a header with the same name.
#include "MuseHTTPClient.h"
#include <TFT_eSPI.h>
#include <atomic>
#include <mutex>
#include "esp_heap_caps.h"
#include "esp_mac.h"
#include "lwip/sockets.h"
#include "muse_lms.h"
#include "LmsBrowserService.h"

extern void displayON(void);

namespace {
enum Command : uint8_t { C_KEY, C_HOME, C_RESUME, C_PAUSE };
struct Message {
  Command command;
  BrowserKey key;
};

constexpr uint32_t kIdleCloseMs = 30000;
constexpr uint32_t kPlayedCloseMs = 1200;
constexpr size_t kMaxReply = 256 * 1024;

QueueHandle_t queue = nullptr;
TaskHandle_t task = nullptr;
LmsBrowser browser;
char playerId[18] = "";

std::atomic<bool> browserOpen{false};
std::atomic<uint32_t> lastInputMs{0};
std::atomic<uint8_t> pendingResult{(uint8_t)BrowserResult::None};
std::atomic<bool> repaint{true};

std::mutex viewMutex;
BrowserView published;      // written by the task
BrowserView shown;          // on screen (loop only)
bool shownValid = false;
uint32_t closeAtMs = 0;     // loop only: close after "Playing"

void publish()
{
  BrowserView view;
  browser.snapshot(view);
  std::lock_guard<std::mutex> lock(viewMutex);
  published = view;
}

void progress(void*) { publish(); }

// One JSON-RPC POST to the LMS the player is connected to. The reply goes to PSRAM.
char* transport(const char* body, void*)
{
  const uint32_t ip = muse_lms_host();
  const uint16_t port = muse_lms_http();
  char addr[INET_ADDRSTRLEN];
  if (!ip || !port || !inet_ntop(AF_INET, &ip, addr, sizeof addr)) return nullptr;
  char url[48];
  snprintf(url, sizeof url, "http://%s:%u/jsonrpc.js", addr, (unsigned)port);

  NetworkClient client;
  HTTPClient http;
  http.setConnectTimeout(1500);
  http.setTimeout(6000);
  http.setReuse(false);
  http.useHTTP10(true);
  if (!http.begin(client, url)) return nullptr;
  http.addHeader("Content-Type", "application/json");
  const int code = http.POST(reinterpret_cast<uint8_t*>(const_cast<char*>(body)), strlen(body));
  const int size = http.getSize();
  char* reply = nullptr;
  if (code == HTTP_CODE_OK && size > 0 && size_t(size) < kMaxReply) {
    reply = static_cast<char*>(heap_caps_malloc(size + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    auto* stream = http.getStreamPtr();
    if (reply && stream && stream->readBytes(reply, size) == size_t(size)) {
      reply[size] = 0;
    } else {
      free(reply);
      reply = nullptr;
    }
  }
  http.end();
  if (!reply) printf("LMS browser: request failed (HTTP %d, %d bytes)\n", code, size);
  return reply;
}

void run(void*)
{
  browser.begin(transport, progress, nullptr, playerId);
  Message message;
  for (;;) {
    if (xQueueReceive(queue, &message, portMAX_DELAY) != pdTRUE) continue;
    switch (message.command) {
      case C_HOME:
        browser.home();
        break;
      case C_RESUME:   // republish what was shown before
        break;
      case C_PAUSE: {
        char body[128];
        snprintf(body, sizeof body,
          "{\"id\":3,\"method\":\"slim.request\",\"params\":[\"%s\",[\"pause\"]]}", playerId);
        free(transport(body, nullptr));
        continue;
      }
      case C_KEY: {
        const BrowserResult result = browser.key(message.key);
        if (result != BrowserResult::None) pendingResult = (uint8_t)result;
        break;
      }
    }
    publish();
  }
}

bool ensureTask()
{
  if (task) return true;
  uint8_t mac[6];
  if (esp_read_mac(mac, ESP_MAC_WIFI_STA) == ESP_OK)
    snprintf(playerId, sizeof playerId, MACSTR, MAC2STR(mac));
  queue = xQueueCreate(16, sizeof(Message));
  // HTTP and JSON parsing need a larger stack than the peripheral tasks.
  if (!queue || xTaskCreatePinnedToCore(run, "lms_browser", 8192, nullptr, 1, &task, 0) != pdPASS) {
    printf("LMS browser: task start failed\n");
    task = nullptr;
    return false;
  }
  return true;
}

void send(Command command, BrowserKey key = BrowserKey::Up)
{
  if (!ensureTask()) return;
  Message message{command, key};
  xQueueSend(queue, &message, 0);
}
}  // namespace

bool lmsBrowserIsOpen() { return browserOpen.load(); }

void lmsBrowserOpen(bool home)
{
  lastInputMs = millis();
  displayON();
  const bool wasOpen = browserOpen.exchange(true);
  if (!wasOpen) {
    repaint = true;
    printf("LMS browser opened\n");
  }
  // The model belongs to the browser task: even a reopen only queues work.
  static bool started = false;
  send(home || !started ? C_HOME : C_RESUME);
  started = true;
}

void lmsBrowserClose()
{
  if (browserOpen.exchange(false)) printf("LMS browser closed\n");
  closeAtMs = 0;
}

void lmsBrowserKey(BrowserKey key)
{
  if (!browserOpen.load()) return;
  lastInputMs = millis();
  displayON();
  send(C_KEY, key);
}

void lmsBrowserPauseToggle()
{
  displayON();
  send(C_PAUSE);
}

bool lmsBrowserService(TFT_eSPI& tft)
{
  if (!browserOpen.load()) {
    shownValid = false;
    return false;
  }
  const uint32_t now = millis();
  switch ((BrowserResult)pendingResult.exchange((uint8_t)BrowserResult::None)) {
    case BrowserResult::Played:
      closeAtMs = now + kPlayedCloseMs;   // show "Playing" briefly
      break;
    case BrowserResult::NowPlaying:
    case BrowserResult::Top:
      lmsBrowserClose();
      return false;
    default:
      break;
  }
  if ((closeAtMs && (int32_t)(now - closeAtMs) >= 0) ||
      (!closeAtMs && now - lastInputMs.load() >= kIdleCloseMs)) {
    lmsBrowserClose();
    return false;
  }

  BrowserView view;
  {
    std::lock_guard<std::mutex> lock(viewMutex);
    view = published;
  }
  const bool full = repaint.exchange(false) || !shownValid;
  if (full || view.serial != shown.serial) {
    drawBrowserView(tft, view, full ? nullptr : &shown);
    shown = view;
    shownValid = true;
  }
  return true;
}
#endif
