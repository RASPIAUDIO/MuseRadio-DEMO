#if defined(ENABLE_MUSE_LMS) && ENABLE_MUSE_LMS
#include <Arduino.h>
#include <WiFi.h>
// MuseHTTPClient.h picks Arduino's HTTPClient: cspot's bell ships a header with the same name.
#include "MuseHTTPClient.h"
#include <TFT_eSPI.h>
#include <atomic>
#include <mutex>
#include "esp_heap_caps.h"
#include <new>
#include "freertos/idf_additions.h"
#include "esp_mac.h"
#include "lwip/sockets.h"
#include "muse_lms.h"
#include "NetworkAudioService.h"
#include "LmsBrowserService.h"

extern void displayON(void);

namespace {
enum Command : uint8_t { C_KEY, C_HOME, C_RESUME, C_PAUSE, C_STOP, C_VOLUME, C_PREV, C_NEXT, C_PLAY_FROM };
struct Message {
  Command command;
  ListKey key;
  uint32_t generation;
};

constexpr uint32_t kIdleCloseMs = 30000;
constexpr uint32_t kPlayedCloseMs = 1200;
constexpr uint32_t kMarqueeDelayMs = 200;   // before a long name starts scrolling
constexpr size_t kMaxReply = 256 * 1024;

QueueHandle_t queue = nullptr;
TaskHandle_t task = nullptr;
LmsBrowser browser;
std::atomic<uint32_t> generation{0};
bool started = false;  // loop only
uint32_t activeGeneration = 0;  // browser task only
char playerId[18] = "";

std::atomic<bool> browserOpen{false};
std::atomic<int> lastSentVolume{-1};
std::atomic<int> pendingVolume{-1};   // latest knob level for the server
std::atomic<int> resumeSeconds{0};    // C_PLAY_FROM: where the song was left
std::atomic<bool> resumePaused{false};
std::atomic<uint32_t> lastInputMs{0};
std::atomic<uint8_t> pendingResult{(uint8_t)BrowserResult::None};
std::atomic<bool> repaint{true};

std::mutex viewMutex;
struct Views { ListView published, shown; };
Views* views=nullptr;    // lifetime of the browser task, no allocation per scroll
bool shownValid = false;
uint32_t closeAtMs = 0;     // loop only: close after "Playing"

void publish()
{
  ListView view;
  browser.snapshot(view);
  std::lock_guard<std::mutex> lock(viewMutex);
  if (activeGeneration == generation.load()) views->published = view;
}

void progress(void*) { publish(); }

// One JSON-RPC POST to the LMS the player is connected to. The reply goes to PSRAM.
char* transport(const char* body, void*)
{
  if (activeGeneration != generation.load()) return nullptr;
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

// One command for this player, e.g. "\"pause\",\"1\"". False when the server did not answer.
// Not tied to the browser: a browser closed meanwhile must not drop it.
bool playerCommand(const char* args)
{
  activeGeneration = generation.load();
  char body[160];
  snprintf(body, sizeof body, "{\"id\":3,\"method\":\"slim.request\",\"params\":[\"%s\",[%s]]}", playerId, args);
  char* reply = transport(body, nullptr);
  const bool answered = reply != nullptr;
  free(reply);
  return answered;
}

void run(void*)
{
  browser.begin(transport, progress, nullptr, playerId);
  Message message;
  for (;;) {
    if (xQueueReceive(queue, &message, portMAX_DELAY) != pdTRUE) continue;
    if (message.command == C_VOLUME) {
      // Not tied to the browser: closing it must not drop the level.
      // Knob turns arrive in bursts: send only the level it rests on.
      vTaskDelay(pdMS_TO_TICKS(60));
      const int level = pendingVolume.exchange(-1);
      if (level < 0 || !audioModeAllows(AudioMode::Lms)) continue;
      lastSentVolume.store(level);
      char args[32];
      snprintf(args, sizeof args, "\"mixer\",\"volume\",\"%d\"", level);
      playerCommand(args);
      continue;
    }
    if (message.command == C_PLAY_FROM) {
      // Back on Squeezelite: play the song that was stopped, from where it was.
      // Not tied to the browser either: it may open or close meanwhile.
      const int seconds = resumeSeconds.load();
      const char* steps[3] = {"\"play\"", nullptr, nullptr};
      char seek[32];
      snprintf(seek, sizeof seek, "\"time\",\"%d\"", seconds);
      if (seconds > 0) steps[1] = seek;
      if (resumePaused.load()) steps[2] = "\"pause\",\"1\"";
      // Silent until the seek has replaced the song's start.
      if (seconds > 0) {
        networkAudioLmsHold(10000);
        networkAudioLmsResuming(true);
      }
      for (const char* step : steps) {
        if (!step) continue;
        if (!playerCommand(step)) {   // no server: no silence, no "Resuming..."
          networkAudioLmsHold(0);
          networkAudioLmsResuming(false);
          break;
        }
        if (step == seek) networkAudioLmsHold(1200);   // the old buffer is flushed by then
        vTaskDelay(pdMS_TO_TICKS(700));   // let the stream start before seeking
      }
      continue;
    }
    if (message.generation != generation.load()) continue;
    activeGeneration = message.generation;
    switch (message.command) {
      case C_HOME:
        browser.home();
        break;
      case C_RESUME:
        // The Playing notification timed out on the previous screen. Reopen
        // the saved selection without consuming the next click.
        browser.resume();
        break;
      case C_PAUSE:
      case C_STOP:   // "pause" toggles, "pause 1" only pauses
        playerCommand(message.command == C_STOP ? "\"pause\",\"1\"" : "\"pause\"");
        continue;
      case C_PREV:
      case C_NEXT:
        playerCommand(message.command == C_NEXT ? "\"playlist\",\"index\",\"+1\"" : "\"playlist\",\"index\",\"-1\"");
        continue;
      case C_KEY: {
        const BrowserResult result = browser.key(message.key);
        std::lock_guard<std::mutex> lock(viewMutex);
        if (activeGeneration == generation.load() && result != BrowserResult::None)
          pendingResult = (uint8_t)result;
        break;
      }
    }
    publish();
  }
}

bool ensureTask()
{
  if (task) return true;
  if (!views) {
    auto* storage=heap_caps_malloc(sizeof(Views), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!storage) return false;
    views=new (storage) Views{};
  }
  uint8_t mac[6];
  if (esp_read_mac(mac, ESP_MAC_WIFI_STA) == ESP_OK)
    snprintf(playerId, sizeof playerId, MACSTR, MAC2STR(mac));
  queue = xQueueCreate(16, sizeof(Message));
  // HTTP and JSON parsing need a larger stack than the peripheral tasks.
  if (!queue || xTaskCreatePinnedToCoreWithCaps(run, "lms_browser", 8192, nullptr, 1, &task, 0,
                                                 MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
    printf("LMS browser: task start failed\n");
    if (queue) vQueueDelete(queue);
    queue = nullptr;
    task = nullptr;
    return false;
  }
  return true;
}

void send(Command command, ListKey key = ListKey::Up)
{
  if (!ensureTask()) return;
  Message message{command, key, generation.load()};
  xQueueSend(queue, &message, 0);
}
}  // namespace

bool lmsBrowserAvailable()
{
  return muse_lms_connected() && muse_lms_host() && muse_lms_http() && WiFi.status() == WL_CONNECTED;
}

void lmsBrowserOffline()
{
  if (!started) return;
  lmsBrowserClose();
  started = false;
  // Drop cached lists and deferred commands when a different server may follow.
  send(C_HOME);
}

bool lmsBrowserIsOpen() { return browserOpen.load(); }

void lmsBrowserOpen(bool home)
{
  if (!lmsBrowserAvailable() || !ensureTask()) return;
  lastInputMs = millis();
  displayON();
  const bool wasOpen = browserOpen.exchange(true);
  if (!wasOpen) {
    repaint = true;
    printf("LMS browser opened\n");
  }
  // The model belongs to the browser task: even a reopen only queues work.
  send(home || !started ? C_HOME : C_RESUME);
  started = true;
}

void lmsBrowserClose()
{
  if (!browserOpen.exchange(false)) return;
  {
    std::lock_guard<std::mutex> lock(viewMutex);
    ++generation;
    pendingResult = (uint8_t)BrowserResult::None;
    views->published = ListView{};
  }
  xQueueReset(queue);
  if (pendingVolume.load() >= 0) send(C_VOLUME);   // the reset dropped it
  printf("LMS browser closed\n");
  closeAtMs = 0;
}

void lmsListKey(ListKey key)
{
  if (!browserOpen.load()) return;
  lastInputMs = millis();
  displayON();
  send(C_KEY, key);
}

// Do not blank out every slider change for a fixed time after a turn.
// Suppress only an echo of the previous write while a newer step is queued.
bool lmsBrowserAcceptVolume(int level)
{
  if (lastSentVolume.exchange(-1) == level && pendingVolume.load() >= 0) return false;
  pendingVolume.store(-1);
  return true;
}

void lmsBrowserSetVolume(int level)
{
  if (!lmsBrowserAvailable()) return;
  if (pendingVolume.exchange(level) < 0) send(C_VOLUME);
}

void lmsBrowserRepaint() { repaint = true; }

void lmsBrowserPause()
{
  if (lmsBrowserAvailable()) send(C_STOP);
}

void lmsBrowserSkip(int direction)
{
  if (!lmsBrowserAvailable() || !ensureTask()) return;
  displayON();
  networkAudioLmsResuming(false);   // a new song: no longer the resumed one
  send(direction > 0 ? C_NEXT : C_PREV);
}

void lmsBrowserPlayFrom(int seconds, bool paused)
{
  if (!lmsBrowserAvailable()) return;
  resumeSeconds = seconds;
  resumePaused = paused;
  send(C_PLAY_FROM);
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

  ListView view;
  {
    std::lock_guard<std::mutex> lock(viewMutex);
    view = views->published;
  }
  auto& shown=views->shown;
  const bool full = repaint.exchange(false) || !shownValid;
  static uint32_t restingSince = 0;
  if (full || view.serial != shown.serial) restingSince = now;
  if (full || view.serial != shown.serial) {
    drawListView(tft, view, full ? nullptr : &shown);
    printf("LMS view rows=%d selected=%d total=%d message=%d\n",
           view.rows, view.selected, view.listSize, view.message[0] != 0);
    shown = view;
    shownValid = true;
  }
  // A name too long for its row starts scrolling after 0.2 s on it.
  if (now - restingSince >= kMarqueeDelayMs) drawListMarquee(tft, view, now - restingSince - kMarqueeDelayMs);
  return true;
}
#endif
