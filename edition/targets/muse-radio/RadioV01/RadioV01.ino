#include "Arduino.h"
#include <atomic>
#include <PubSubClient.h>
#include <Audio.h>
#include <LittleFS.h>
#include <WiFi.h>
#include <WiFiMulti.h>
#include <DNSServer.h>
#include <WebServer.h>
#include <Wire.h>
#include <TFT_eSPI.h>
#include "MuseGraphics.h"
#include <SPI.h>
#include "Free_Fonts.h"
#include <ESP32Encoder.h>
#include <PNGdec.h>
#include <ImprovWiFiLibrary.h>
#include "esp_wifi.h"
#include "qrcodeR.h"
#include <Arduino_ESP32_OTA.h>
#include "root_ca.h"
//#include "USB.h"
//#include <IRremoteESP8266.h>
#include <IRrecv.h>
#include "MuseRemote.h"
#include "MuseRadioTransport.h"
MuseRadioTransport::State MuseRadioTransport::state;
#if ENABLE_MUSE_LMS
#include "MuseDuplex.h"
#include "MuseHA.h"
#include "MuseMicIcon.h"
#include "MuseWake.h"
#include "cJSON.h"
#endif
#include <freertos/queue.h>
#include <esp32-hal-rmt.h>
//#include <IRutils.h>
#include <FS.h>
#include <SD_MMC.h>
#include "lwip/apps/sntp.h"
#if ENABLE_SPOTIFY_CONNECT || ENABLE_AIRPLAY
#include "MuseHTTPClient.h"
#else
#include <HTTPClient.h>
#endif
#include <ArduinoJson.h>
#include "SpotifyConnect.h"
#include "AirPlayService.h"
#include "UsbAudioService.h"
#include "UsbDisplayService.h"
#include "DebugLog.h"
#include "AudioModeController.h"
#include "PlaybackDisplay.h"
#include "RadioStationUpdates.h"
#include "SettingsMenu.h"
#include "MuseTourView.h"
#include "MuseIdleSource.h"
#include "MuseAlarm.h"
#include "MuseWifiView.h"
#include "MuseJoin.h"
#include "MuseGestures.h"
#include "MuseTransition.h"
#include "RadioStreamHealth.h"
#include "UiTheme.h"
#if ENABLE_MUSE_NETWORK_AUDIO
#include "MuseEqualizer.h"
#include "MuseImprovSerial.h"
#include "MuseSystemWeb.h"
#include "MuseStartup.h"
#include "NetworkAudioService.h"
#if ENABLE_MUSE_LMS
#include "muse_lms.h"
#include "cJSON.h"
#include "LmsBrowserService.h"
#include "MuseGroupLink.h"
// CHECK cycles through Radio, USB (if connected) and Squeezelite (if available).
// It shows the LMS playback screen; the lower knob opens the browser over it.
static std::atomic<bool> lmsPageSelected{false};
static std::atomic<int> statusSource{-1};   // the AudioMode named in the status bar
static bool stationScreenShown = false;   // the station list frame is on screen
#endif
#include "usb_device_uac.h"
#include <memory>
#include <mutex>
#endif
#include "esp32s3/rom/tjpgd.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "MuseVolume.h"
#if ENABLE_MUSE_NETWORK_AUDIO
#include "freertos/idf_additions.h"
#endif

#ifndef ENABLE_LEGACY_FACTORY_I2S
#define ENABLE_LEGACY_FACTORY_I2S 0
#endif

#ifndef ENABLE_USB_AUDIO
#define ENABLE_USB_AUDIO 0
#endif

#ifndef ENABLE_USB_DISPLAY
#define ENABLE_USB_DISPLAY 0
#endif

#ifndef ENABLE_USB_DEBUG_CDC
#define ENABLE_USB_DEBUG_CDC 0
#endif

// The native USB-OTG CDC object is USBSerial. In USB-Serial/JTAG mode the
// Arduino core exposes the console as Serial instead, even with CDC on boot.
#if !defined(ARDUINO_USB_MODE) || ARDUINO_USB_MODE != 0 || \
    !defined(ARDUINO_USB_CDC_ON_BOOT) || !ARDUINO_USB_CDC_ON_BOOT
#define USBSerial Serial
#endif

#if ENABLE_MUSE_LMS
#include <new>
// PNGdec holds a 47 KiB workspace. Keep internal RAM for Wi-Fi and USB DMA.
static PNG* musePng;
#else
PNG png;
#endif
#define MAX_IMAGE_WDITH 320 // Adjust for your images




#ifndef MUSE_FIRMWARE_VERSION
#define MUSE_FIRMWARE_VERSION "V2.0-rc2"
#endif

#ifndef MUSE_IMPROV_VERSION
#define MUSE_IMPROV_VERSION "1.7"
#endif

#if ENABLE_MUSE_NETWORK_AUDIO
#undef MUSE_FIRMWARE_VERSION
#undef MUSE_IMPROV_VERSION
#if ENABLE_MUSE_LMS
#define MUSE_FIRMWARE_VERSION "Squeeze-b22"
#define MUSE_IMPROV_VERSION "2.0-squeezelite-beta22"
#else
#undef MUSE_FIRMWARE_VERSION
#undef MUSE_IMPROV_VERSION
#define MUSE_FIRMWARE_VERSION "V2.0-r35"
#define MUSE_IMPROV_VERSION "2.0-network-preview-r35"
#endif
#endif

#define version MUSE_FIRMWARE_VERSION

#define I2S_DOUT        17
#define I2S_BCLK        5
#define I2S_LRC         16
#define I2S_DIN         4
#define I2S_MCLK        0
#define I2CN (i2c_port_t)0
#define SDA 18
#define SCL 11
#define JACK_DETECT     GPIO_NUM_10
#define USB_DETECT      GPIO_NUM_21
#define EN_4G           GPIO_NUM_38
#define IR              GPIO_NUM_47
#define BAT_GAUGE_PIN   13
#define ENC_A2          6
#define ENC_B2          7
#define ENC_A1          42
#define ENC_B1          3
//Digital buttons
#define CLICK2      GPIO_NUM_45
#define CLICK1      GPIO_NUM_48
#define PA GPIO_NUM_46
#if ENABLE_MUSE_LMS
#include "MuseSpeaker.h"
#endif
#define backLight   GPIO_NUM_41

#define MAX_WAIT_TIME 10000

//Analog Buttons
#define KEYs_ADC        1
#define Mute_key        1
#define OK_key          4
#define LEFT_key        5
#define VolP_key        2
#define VolM_key        0
#define RIGHT_key       3

#define sw0             0
#define sw1             1
#define sw2             2
#define sw3             3
#define ADC_BUTTON_DEBUG 0
#define ADC_BUTTON_THRESHOLD 250
#define ADC_SETTINGS_HOLD_MS MuseGestures::settingsMs
#define CAPTIVE_IDLE_RETURN_MS 60000
static const int ADC_BUTTON_REFERENCE[] = {1863, 2355, 486, 930};
static const int ADC_BUTTON_COUNT = sizeof(ADC_BUTTON_REFERENCE) / sizeof(ADC_BUTTON_REFERENCE[0]);

static char const OTA_FILE_LOCATION[] = "https://raw.githubusercontent.com/RASPIAUDIO/ota/main/RadioLast.ota";

TaskHandle_t radioH, keybH, batteryH, jackH, remoteH, displayONOFFH, improvWiFiInitH;
static TaskHandle_t captivePortalTaskH = nullptr;
static volatile bool captivePortalTaskActive = false;
static volatile bool captivePortalApReady = false;
static volatile bool captivePortalApFailed = false;


Arduino_ESP32_OTA ota;
Arduino_ESP32_OTA::Error ota_err = Arduino_ESP32_OTA::Error::None;




WiFiClient espClient;

time_t now;
struct tm timeinfo;
char timeStr[60];
Audio audio;
SemaphoreHandle_t codecMutex = nullptr;
static void audioEvent(Audio::msg_t msg);
void settings(void);
int button_get_level(int nb);
static void debugAdcButtonsTick();
static int readAdcButtonIndex(int *rawOut, int *diffOut);
WiFiMulti wifiMulti;              //////////////////////////////////////
constexpr int maxVol = MuseVolume::maximum;
constexpr int pos360 = maxVol;
constexpr char volumePath[] = "/volume100";
int vol = 0; // Stay muted until the stored level is loaded.
int Pvol;
uint8_t mode = '1';
uint8_t ssid[80];
uint8_t pwd[80];

// ---- Multi WiFi credentials support ----
#define WIFI_JSON_PATH "/wifi.json"
#define USB_DISPLAY_PROFILE_PATH "/usb_display"
#define WIFI_MAX_NETWORKS 10
#define RADIO_PRESET_MAX 99
#define RADIO_NAME_MAX 48
#define RADIO_URL_MAX 192
#define RADIO_CATALOG_PATH "/radio_catalog.csv"
#define RADIO_NAME_PATH "/nameS"
#define RADIO_LINK_PATH "/linkS"
struct WifiCred { char ssid[33]; char pwd[65]; };
struct CachedRadioPreset {
  char name[RADIO_NAME_MAX];
  char url[RADIO_URL_MAX];
};
static CachedRadioPreset *radioPresetCache = nullptr;
static int radioPresetCacheCount = 0;
static bool radioPresetCacheInPsram = false;
static bool reloadRadioPresetCache();

static bool commitTempFile(const String &tempPath, const char *targetPath)
{
  const String backupPath = String(targetPath) + ".bak";
  LittleFS.remove(backupPath);
  const bool hadTarget = LittleFS.exists(targetPath);
  if (hadTarget && !LittleFS.rename(targetPath, backupPath)) {
    LittleFS.remove(tempPath);
    return false;
  }
  if (!LittleFS.rename(tempPath, targetPath)) {
    if (hadTarget) LittleFS.rename(backupPath, targetPath);
    LittleFS.remove(tempPath);
    return false;
  }
  if (hadTarget) LittleFS.remove(backupPath);
  return true;
}

static bool writeTextAtomically(const char *path, const String &content)
{
  const String tempPath = String(path) + ".tmp";
  LittleFS.remove(tempPath);
  File f = LittleFS.open(tempPath, FILE_WRITE);
  if (!f) return false;
  const size_t written = f.write((const uint8_t *)content.c_str(), content.length());
  f.flush();
  f.close();
  if (written != content.length()) {
    LittleFS.remove(tempPath);
    return false;
  }
  return commitTempFile(tempPath, path);
}

static bool stageTextFile(const String &tempPath, const String &content)
{
  LittleFS.remove(tempPath);
  File f = LittleFS.open(tempPath, FILE_WRITE);
  if (!f) return false;
  const size_t written = f.write((const uint8_t *)content.c_str(), content.length());
  f.flush();
  f.close();
  if (written == content.length()) return true;
  LittleFS.remove(tempPath);
  return false;
}

static bool writeTextPairAtomically(const char *firstPath, const String &firstContent,
                                    const char *secondPath, const String &secondContent)
{
  const String firstTemp = String(firstPath) + ".tmp";
  const String secondTemp = String(secondPath) + ".tmp";
  const String firstBackup = String(firstPath) + ".bak";
  const String secondBackup = String(secondPath) + ".bak";
  if (!stageTextFile(firstTemp, firstContent) || !stageTextFile(secondTemp, secondContent)) {
    LittleFS.remove(firstTemp);
    LittleFS.remove(secondTemp);
    return false;
  }

  LittleFS.remove(firstBackup);
  LittleFS.remove(secondBackup);
  const bool hadFirst = LittleFS.exists(firstPath);
  const bool hadSecond = LittleFS.exists(secondPath);
  if (hadFirst && !LittleFS.rename(firstPath, firstBackup)) goto rollback_staged;
  if (hadSecond && !LittleFS.rename(secondPath, secondBackup)) {
    if (hadFirst) LittleFS.rename(firstBackup, firstPath);
    goto rollback_staged;
  }
  if (!LittleFS.rename(firstTemp, firstPath)) goto rollback_backups;
  if (!LittleFS.rename(secondTemp, secondPath)) {
    LittleFS.remove(firstPath);
    goto rollback_backups;
  }

  if (hadFirst) LittleFS.remove(firstBackup);
  if (hadSecond) LittleFS.remove(secondBackup);
  return true;

rollback_backups:
  LittleFS.remove(firstPath);
  LittleFS.remove(secondPath);
  if (hadFirst) LittleFS.rename(firstBackup, firstPath);
  if (hadSecond) LittleFS.rename(secondBackup, secondPath);
rollback_staged:
  LittleFS.remove(firstTemp);
  LittleFS.remove(secondTemp);
  return false;
}

static void recoverAtomicFile(const char *path)
{
  const String tempPath = String(path) + ".tmp";
  const String backupPath = String(path) + ".bak";
  LittleFS.remove(tempPath);
  if (!LittleFS.exists(path) && LittleFS.exists(backupPath)) {
    LittleFS.rename(backupPath, path);
  } else if (LittleFS.exists(path)) {
    LittleFS.remove(backupPath);
  }
}

static void recoverAtomicPair(const char *firstPath, const char *secondPath)
{
  const String firstTemp = String(firstPath) + ".tmp";
  const String secondTemp = String(secondPath) + ".tmp";
  const String firstBackup = String(firstPath) + ".bak";
  const String secondBackup = String(secondPath) + ".bak";
  LittleFS.remove(firstTemp);
  LittleFS.remove(secondTemp);

  const bool pairIncomplete = !LittleFS.exists(firstPath) || !LittleFS.exists(secondPath);
  const bool hasBackup = LittleFS.exists(firstBackup) || LittleFS.exists(secondBackup);
  if (pairIncomplete && hasBackup) {
    LittleFS.remove(firstPath);
    LittleFS.remove(secondPath);
    if (LittleFS.exists(firstBackup)) LittleFS.rename(firstBackup, firstPath);
    if (LittleFS.exists(secondBackup)) LittleFS.rename(secondBackup, secondPath);
  } else {
    LittleFS.remove(firstBackup);
    LittleFS.remove(secondBackup);
  }
}

static void recoverStoredFiles()
{
  recoverAtomicFile(WIFI_JSON_PATH);
  recoverAtomicFile(RADIO_CATALOG_PATH);
  recoverAtomicFile(USB_DISPLAY_PROFILE_PATH);
  recoverAtomicFile("/station");
  recoverAtomicFile("/alarm36");
  recoverAtomicFile("/idlemode");
  recoverAtomicFile("/volume");
  recoverAtomicFile(volumePath);
  recoverAtomicPair(RADIO_NAME_PATH, RADIO_LINK_PATH);
}

static int loadStoredInt(const char *path, int fallback, int minimum, int maximum)
{
  File f = LittleFS.open(path, FILE_READ);
  if (!f) return fallback;
  String value = f.readString();
  f.close();
  value.trim();
  if (!value.length()) return fallback;
  char *end = nullptr;
  const long parsed = strtol(value.c_str(), &end, 10);
  if (end == value.c_str() || *end != 0 || parsed < minimum || parsed > maximum) return fallback;
  return (int)parsed;
}

static bool saveStoredInt(const char *path, int value)
{
  return writeTextAtomically(path, String(value));
}

#if ENABLE_MUSE_LMS
#include "MuseSpeakerDriver.h"
#else
namespace MuseSpeaker {
static void power(bool enable) { gpio_set_level(PA,enable); }
}
#endif

// Load stored WiFi credentials from LittleFS JSON into an array.
// Returns count loaded. Backward-compatible: if only /ssid and /pwd exist,
// migrate them into JSON on first run.
int loadWifiList(WifiCred list[], int maxItems)
{
  int count = 0;
  File f = LittleFS.open(WIFI_JSON_PATH, FILE_READ);
  if (f) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, f);
    f.close();
    JsonArray networks = doc["networks"].as<JsonArray>();
    if (!err && !networks.isNull()) {
      for (JsonObject obj : networks) {
        if (count >= maxItems) break;
        const char* s = obj["ssid"] | "";
        const char* p = obj["pwd"] | "";
        const size_t ssidLength = strlen(s);
        const size_t passwordLength = strlen(p);
        if (ssidLength == 0 || ssidLength > 32 || passwordLength > 64) continue;
        bool duplicate = false;
        for (int i = 0; i < count; i++) {
          if (strcmp(list[i].ssid, s) == 0) {
            duplicate = true;
            break;
          }
        }
        if (duplicate) continue;
        strncpy(list[count].ssid, s, sizeof(list[count].ssid));
        list[count].ssid[sizeof(list[count].ssid)-1] = 0;
        strncpy(list[count].pwd, p, sizeof(list[count].pwd));
        list[count].pwd[sizeof(list[count].pwd)-1] = 0;
        count++;
      }
      return count;
    }
  }

  // Backward-compat: migrate single /ssid + /pwd if present
  File sFile = LittleFS.open("/ssid", FILE_READ);
  File pFile = LittleFS.open("/pwd", FILE_READ);
  if (sFile && pFile) {
    size_t sn = sFile.readBytes((char*)ssid, sizeof(ssid)-1); ((char*)ssid)[sn] = 0;
    size_t pn = pFile.readBytes((char*)pwd, sizeof(pwd)-1); ((char*)pwd)[pn] = 0;
    sFile.close(); pFile.close();
    if (sn > 0 && sn <= 32 && pn <= 64) {
      strncpy(list[0].ssid, (char*)ssid, sizeof(list[0].ssid)); list[0].ssid[sizeof(list[0].ssid)-1]=0;
      strncpy(list[0].pwd, (char*)pwd, sizeof(list[0].pwd)); list[0].pwd[sizeof(list[0].pwd)-1]=0;
      count = 1;
    }
  }
  return count;
}

bool saveWifiList(const WifiCred list[], int count)
{
  JsonDocument doc;
  JsonArray arr = doc["networks"].to<JsonArray>();
  for (int i = 0; i < count; i++) {
    JsonObject o = arr.add<JsonObject>();
    o["ssid"] = list[i].ssid;
    o["pwd"]  = list[i].pwd;
  }
  String json;
  json.reserve(2048);
  if (serializeJson(doc, json) == 0) return false;
  return writeTextAtomically(WIFI_JSON_PATH, json);
}

int indexOfSsid(const WifiCred list[], int count, const char* target)
{
  for (int i = 0; i < count; i++) if (strcmp(list[i].ssid, target) == 0) return i;
  return -1;
}

// Adds new credential or updates password if SSID already exists.
int addOrUpdateWifi(WifiCred list[], int count, const char* s, const char* p)
{
  int idx = indexOfSsid(list, count, s);
  if (idx >= 0) {
    strncpy(list[idx].pwd, p, sizeof(list[idx].pwd));
    list[idx].pwd[sizeof(list[idx].pwd)-1] = 0;
    return count;
  }
  if (count < WIFI_MAX_NETWORKS) {
    strncpy(list[count].ssid, s, sizeof(list[count].ssid));
    list[count].ssid[sizeof(list[count].ssid)-1] = 0;
    strncpy(list[count].pwd, p, sizeof(list[count].pwd));
    list[count].pwd[sizeof(list[count].pwd)-1] = 0;
    return count + 1;
  }
  return count; // full, ignore
}

bool removeWifiByIndex(WifiCred list[], int &count, int idx)
{
  if (idx < 0 || idx >= count) return false;
  for (int i = idx; i < count - 1; i++) list[i] = list[i+1];
  count--;
  return true;
}

void wifiMultiFromList(WiFiMulti &wm, const WifiCred list[], int count)
{
  for (int i = 0; i < count; i++) {
    wm.addAP(list[i].ssid, list[i].pwd);
  }
}
char qrData[120];
char c[2];
int PL;
int PPL = -1;
File ln;
char b[8];
char s[80];
bool started = false;
uint32_t lastModTime;
bool modSta = false;
bool jackON = false;
bool Bvalid = false;
bool BOTA = false;
bool BSettings = false;
int toDisplay = 0;
int toDisplayP;
bool Bdonate = false;



// Screen timeout: displayON() marks activity; after the timeout chosen in
// Settings for the power source the displayONOFF task dims the backlight to
// the idle clock (loop() draws it) or turns it off.
enum ScreenState : int { SCREEN_ON, SCREEN_CLOCK, SCREEN_OFF };
static std::atomic<uint32_t> screenActivityMs{0};
static std::atomic<int> screenState{SCREEN_ON};
static std::atomic<bool> screenForceIdle{false};    // the sleep timer ran out
static std::atomic<bool> displayPlaying{false};
static std::atomic<bool> clockDrawn{false};
static SettingsValues uiSettings;                    // loaded in setup()
static bool firstTourPending=false;
static MuseAlarm alarmClock;
static std::atomic<int> alarmGain{-1}, storeFavorite{-1};
static std::atomic<bool> alarmSounding{false};
static std::atomic<MuseAlarm::Command> alarmRequest{MuseAlarm::None};
static uint32_t favoriteUntil=0;
static int favoriteSlot=-1;
static SettingsValues storedSettings;                // what LittleFS holds
// Legacy keys keep their own files. All fields with a null path form a
// single, versioned record. An interrupted write cannot split hour and enable.
struct StoredSetting { const char* path; int SettingsValues::*field; int max; };
static const StoredSetting kStoredSettings[] = {
  {"/scroffb", &SettingsValues::screenOffBattery, kScreenTimeoutCount - 1},
  {"/scroffu", &SettingsValues::screenOffUsb, kScreenTimeoutCount - 1},
  {"/theme", &SettingsValues::theme, kUiThemeCount - 1},
  {"/bright", &SettingsValues::brightness, kBrightnessCount - 1},
  {"/clock", &SettingsValues::clock, 1},
  {"/radiolms", &SettingsValues::radioAfterLms, 1},
  {"/tz", &SettingsValues::timeZone, kTimeZoneCount - 1},
  {"/startup", &SettingsValues::startup, kStartupSourceCount - 1},
  {nullptr, &SettingsValues::alarmOn, 1},
  {nullptr, &SettingsValues::hour, 23},
  {nullptr, &SettingsValues::minute, 59},
  {nullptr, &SettingsValues::days, 2},
  {nullptr, &SettingsValues::preset, 99},
  {nullptr, &SettingsValues::target, 99},
  {nullptr, &SettingsValues::ramp, 4},
  {nullptr, &SettingsValues::snooze, 3},
  {nullptr, &SettingsValues::meters, 1},
  {nullptr, &SettingsValues::fade, 1},
  {"/idlemode", &SettingsValues::idleMode, MuseIdle::ModeCount - 1},
};
static void loadAlarmRecord() {
  File f=LittleFS.open("/alarm36",FILE_READ);
  if (!f || f.size()>64) return;
  const String raw=f.readString();
  const char* cursor=raw.c_str();
  SettingsValues next=uiSettings;
  for (const auto& field:kStoredSettings) if (!field.path) {
    if (*cursor<'0' || *cursor>'9') return;
    char* end=nullptr;
    const long n=strtol(cursor,&end,10);
    if (*end!=',' || n<0 || n>field.max) return;
    next.*field.field=int(n);
    cursor=end+1;
  }
  if (!*cursor) uiSettings=next;
}
static std::atomic<bool> settingsMenuOpen{false};
#if ENABLE_MUSE_LMS
static std::atomic<bool> ampNoticeVisible{false};
static std::atomic<bool> sendspinCodeVisible{false};
static char sendspinDigits[7]{}; // display task only, never exported
static bool sendspinCompact=false;
#endif
constexpr int kClockBacklightPercent = 6;

// PWM on the backlight. Anything that sets the pin up again as a plain output
// (TFT_eSPI's init does) detaches it from LEDC: attach again then.
static void backlightPercent(int percent)
{
  const uint32_t duty = percent <= 0 ? 0 : percent >= 100 ? 255 : uint32_t(percent * 255 + 50) / 100;
  if (ledcWrite(backLight, duty)) return;
  if (ledcAttach(backLight, 20000, 8) && ledcWrite(backLight, duty)) return;
  gpio_set_direction(backLight, GPIO_MODE_OUTPUT);
  gpio_set_level(backLight, duty > 0);
}
static void applyTimeZone()
{
  setenv("TZ", timeZonePosix(uiSettings.timeZone), 1);
  tzset();
}
static void backlightOn() { backlightPercent(brightnessPercent(uiSettings.brightness)); }
static bool screenLit() { return screenState.load() == SCREEN_ON; }

void displayON(void)
{
  screenActivityMs.store(millis());
  screenState.store(SCREEN_ON);
  backlightOn();
}

// For an input: true when the screen was idle. The press that wakes the
// screen does nothing else.
static bool wakeScreenForInput()
{
  const bool idle = !screenLit();
  displayON();
  return idle;
}

#define ES8388_ADDR 0x10
///////////////////////////////////////////////////////////////////////
// Write ES8388 register (using I2c)
///////////////////////////////////////////////////////////////////////
uint8_t ES8388_Write_Reg(uint8_t reg, uint8_t val)
{
  if (codecMutex) xSemaphoreTakeRecursive(codecMutex, portMAX_DELAY);
  uint8_t buf[2], res;
  buf[0] = reg;
  buf[1] = val;
  Wire.beginTransmission(ES8388_ADDR);
  Wire.write(buf, 2);
  res = Wire.endTransmission();
  if (codecMutex) xSemaphoreGiveRecursive(codecMutex);
  return res;
}

bool ES8388_Read_Reg(uint8_t reg, uint8_t *val)
{
  if (!val) return false;
  if (codecMutex) xSemaphoreTakeRecursive(codecMutex, portMAX_DELAY);
  bool success = false;
  Wire.beginTransmission(ES8388_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) == 0 &&
      Wire.requestFrom((uint16_t)ES8388_ADDR, (uint8_t)1, true) == 1) {
    *val = Wire.read();
    success = true;
  }
  if (codecMutex) xSemaphoreGiveRecursive(codecMutex);
  return success;
}

void ES8388_Dump_ADC_Regs()
{
#if ENABLE_USB_MIC
  debugPrintf("ES8388 codec/ADC regs:");
  for (uint8_t reg = 0x00; reg <= 0x16; reg++) {
    uint8_t val = 0;
    if (ES8388_Read_Reg(reg, &val)) {
      debugPrintf(" %02X=%02X", reg, val);
    } else {
      debugPrintf(" %02X=??", reg);
    }
  }
  debugPrintf("\n");
  uint8_t adcPower = 0;
  uint8_t adcControl6 = 0;
  if (ES8388_Read_Reg(0x03, &adcPower) && ES8388_Read_Reg(0x0e, &adcControl6)) {
    debugPrintf("ES8388 mic bias=%s phaseL=%s phaseR=%s hpfL=%s hpfR=%s\n",
                (adcPower & 0x08) ? "off" : "on",
                (adcControl6 & 0x80) ? "inverted" : "normal",
                (adcControl6 & 0x40) ? "inverted" : "normal",
                (adcControl6 & 0x20) ? "on" : "off",
                (adcControl6 & 0x10) ? "on" : "off");
  }
#endif
}

static const uint8_t MIC_PROFILE_NATURAL = 0;
static const uint8_t MIC_PROFILE_VOICE = 1;
static const uint8_t MIC_PROFILE_GATE = 2;
static const uint8_t MIC_PROFILE_MUSE_VOICE = 3;
static const uint8_t MIC_PROFILE_SOFT_GATE = 4;
static const uint8_t MIC_PROFILE_AUTO_LEVEL = 5;
static constexpr uint8_t MIC_I2S_WORD_LENGTH = 0x10; // I2S, 32-bit words to match the shared ESP32 slots.

static uint8_t currentMicProfile = MIC_PROFILE_NATURAL;
static uint8_t currentMicPgaGain = 7; // ES8388 ADC PGA index: 7 = +21 dB, 8 = +24 dB.
static uint8_t currentMicAdcPower = 0x00; // Bias on, ADC/input/bias generators on.
static uint8_t currentMicAdcControl2 = 0xfc;
static uint8_t currentMicAdcControl3 = 0x02;
static uint8_t currentMicAdcFormat = MIC_I2S_WORD_LENGTH;
static uint8_t currentMicAdcControl6 = 0x30; // HPF L/R on, no phase inversion.

const char* ES8388_MicProfileName(uint8_t profile)
{
  switch (profile) {
    case MIC_PROFILE_NATURAL: return "natural";
    case MIC_PROFILE_VOICE: return "voice";
    case MIC_PROFILE_GATE: return "gate";
    case MIC_PROFILE_MUSE_VOICE: return "muse-voice";
    case MIC_PROFILE_SOFT_GATE: return "softgate";
    case MIC_PROFILE_AUTO_LEVEL: return "auto";
    default: return "unknown";
  }
}

void ES8388_SetMicPgaGain(uint8_t gainIndex)
{
#if ENABLE_USB_MIC
  if (gainIndex > 8) gainIndex = 8;
  currentMicPgaGain = gainIndex;
  ES8388_Write_Reg(0x09, (uint8_t)((gainIndex << 4) | gainIndex));
  debugPrintf("ES8388 mic PGA gain index=%u (~+%u dB)\n",
              (unsigned)gainIndex,
              (unsigned)(gainIndex * 3));
#else
  (void)gainIndex;
#endif
}

void ES8388_SetMicAdcPower(uint8_t value)
{
#if ENABLE_USB_MIC
  currentMicAdcPower = value;
  ES8388_Write_Reg(0x03, value);
  debugPrintf("ES8388 ADCPOWER=0x%02X mic_bias=%s adcL=%s adcR=%s ainL=%s ainR=%s\n",
              value,
              (value & 0x08) ? "off" : "on",
              (value & 0x20) ? "off" : "on",
              (value & 0x10) ? "off" : "on",
              (value & 0x80) ? "off" : "on",
              (value & 0x40) ? "off" : "on");
#else
  (void)value;
#endif
}

void ES8388_SetMicRoute(uint8_t adcControl2, uint8_t adcControl3, const char* name)
{
#if ENABLE_USB_MIC
  currentMicAdcControl2 = adcControl2;
  currentMicAdcControl3 = adcControl3;
  ES8388_Write_Reg(0x0a, adcControl2);
  ES8388_Write_Reg(0x0b, adcControl3);
  debugPrintf("ES8388 mic route=%s ADCCONTROL2=0x%02X ADCCONTROL3=0x%02X\n",
              name ? name : "custom",
              adcControl2,
              adcControl3);
#else
  (void)adcControl2;
  (void)adcControl3;
  (void)name;
#endif
}

void ES8388_SetMicAdcFormat(uint8_t value, const char* name)
{
#if ENABLE_USB_MIC
  currentMicAdcFormat = value;
  ES8388_Write_Reg(0x0c, value);
  debugPrintf("ES8388 ADC format=%s ADCCONTROL4=0x%02X\n", name ? name : "custom", value);
#else
  (void)value;
  (void)name;
#endif
}

void ES8388_SetMicPhaseHpf(uint8_t value, const char* name)
{
#if ENABLE_USB_MIC
  currentMicAdcControl6 = value;
  ES8388_Write_Reg(0x0e, value);
  debugPrintf("ES8388 ADC phase/HPF=%s ADCCONTROL6=0x%02X\n", name ? name : "custom", value);
#else
  (void)value;
  (void)name;
#endif
}

void ES8388_ApplyMicHardwareClean()
{
#if ENABLE_USB_MIC
  ES8388_SetMicAdcPower(0x00); // Bias on. Use `mic bias off` to try 0x09.
  ES8388_SetMicPgaGain(currentMicPgaGain);
  ES8388_SetMicRoute(0xfc, 0x02, "muse differential stereo");
  ES8388_SetMicAdcFormat(MIC_I2S_WORD_LENGTH, "32-bit i2s");
  ES8388_Write_Reg(0x0d, 0x02); // MCLK/LRCK = 256.
  ES8388_SetMicPhaseHpf(0x30, "normal phase, hpf on");
  ES8388_Write_Reg(0x10, 0x00);
  ES8388_Write_Reg(0x11, 0x00);
  debugPrintf("ES8388 mic hardware=clean muse-radio baseline\n");
#endif
}

void ES8388_ApplyMicHardwareMuseLibrary()
{
#if ENABLE_USB_MIC
  currentMicPgaGain = 8;
  ES8388_ApplyMicHardwareClean();
  ES8388_SetMicAdcFormat(0x0c, "muse 16-bit i2s");
  ES8388_SetMicPgaGain(8);
  ES8388_ApplyMicProcessingProfile(MIC_PROFILE_MUSE_VOICE);
  debugPrintf("ES8388 mic hardware=exact Muse_library S3 baseline\n");
#endif
}

void ES8388_ApplyMicHardwarePrevious()
{
#if ENABLE_USB_MIC
  ES8388_SetMicAdcPower(0x00);
  ES8388_SetMicPgaGain(currentMicPgaGain);
  ES8388_SetMicRoute(0xfc, 0x02, "previous differential stereo");
  ES8388_SetMicAdcFormat(0x10, "previous 32-bit slot");
  ES8388_Write_Reg(0x0d, 0x02);
  ES8388_SetMicPhaseHpf(0x70, "previous right inverted, hpf on");
  ES8388_Write_Reg(0x10, 0x00);
  ES8388_Write_Reg(0x11, 0x00);
  debugPrintf("ES8388 mic hardware=previous baseline\n");
#endif
}

void ES8388_ApplyMicProcessingProfile(uint8_t profile)
{
#if ENABLE_USB_MIC
  currentMicProfile = profile;
  ES8388_SetMicPgaGain(currentMicPgaGain);

  switch (profile) {
    case MIC_PROFILE_NATURAL:
      // Natural capture: fixed analog gain, high-pass filters on, no ALC pumping
      // and no noise gate muting. This is the default USB microphone profile.
      ES8388_Write_Reg(0x12, 0x38); // ALC off, ALC gain bounds left at datasheet default.
      ES8388_Write_Reg(0x13, 0xb0); // Datasheet default; ignored while ALC is off.
      ES8388_Write_Reg(0x14, 0x32); // Datasheet default; ignored while ALC is off.
      ES8388_Write_Reg(0x15, 0x06); // Default ALC mode/window; ignored while ALC is off.
      ES8388_Write_Reg(0x16, 0x00); // Noise gate disabled.
      break;

    case MIC_PROFILE_VOICE:
      // Gentle voice control: stereo ALC, lower target, slower ramps, no noise gate.
      ES8388_Write_Reg(0x12, 0xe2); // ALC stereo, max PGA +17.5 dB, min 0 dB.
      ES8388_Write_Reg(0x13, 0x54); // Target about -9 dBFS, hold around tens of ms.
      ES8388_Write_Reg(0x14, 0x66); // Slower decay/attack than the previous fast profile.
      ES8388_Write_Reg(0x15, 0x0f); // Larger peak detector window, zero-cross off.
      ES8388_Write_Reg(0x16, 0x00); // Noise gate disabled.
      break;

    case MIC_PROFILE_GATE:
      // Diagnostic only: close to the old aggressive profile, useful for A/B testing.
      ES8388_Write_Reg(0x12, 0xe2);
      ES8388_Write_Reg(0x13, 0xa0);
      ES8388_Write_Reg(0x14, 0x12);
      ES8388_Write_Reg(0x15, 0x06);
      ES8388_Write_Reg(0x16, 0xc3);
      break;

    case MIC_PROFILE_MUSE_VOICE:
      // Profile used by Muse_library for Muse Radio S3 voice examples.
      ES8388_Write_Reg(0x12, 0xf8);
      ES8388_Write_Reg(0x13, 0x30);
      ES8388_Write_Reg(0x14, 0x57);
      ES8388_Write_Reg(0x15, 0x06);
      ES8388_Write_Reg(0x16, 0x89);
      break;

    case MIC_PROFILE_SOFT_GATE:
      // Light codec gate: low threshold and hold-gain behavior, not the old
      // aggressive mute gate. Keep USB soft gate enabled for the final cleanup.
      ES8388_Write_Reg(0x12, 0xe2);
      ES8388_Write_Reg(0x13, 0x54);
      ES8388_Write_Reg(0x14, 0x66);
      ES8388_Write_Reg(0x15, 0x06);
      ES8388_Write_Reg(0x16, 0x5b);
      break;

    case MIC_PROFILE_AUTO_LEVEL:
      // Default capture profile: light ALC to lift quiet speech and tame loud
      // speech, with slow ramps and no codec noise gate.
      ES8388_Write_Reg(0x12, 0xe2);
      ES8388_Write_Reg(0x13, 0x64);
      ES8388_Write_Reg(0x14, 0x77);
      ES8388_Write_Reg(0x15, 0x0f);
      ES8388_Write_Reg(0x16, 0x00);
      break;
  }

  debugPrintf("ES8388 mic profile=%s\n", ES8388_MicProfileName(profile));
  ES8388_Dump_ADC_Regs();
#else
  (void)profile;
#endif
}

bool parseDebugByte(String text, uint8_t *out)
{
  if (!out) return false;
  text.trim();
  if (!text.length()) return false;
  char *endPtr = nullptr;
  const long value = strtol(text.c_str(), &endPtr, 0);
  if (endPtr == text.c_str() || value < 0 || value > 255) return false;
  *out = (uint8_t)value;
  return true;
}

static std::atomic<bool> checkTapPending{false};
#if ENABLE_MUSE_LMS
static std::atomic<bool> duplexMenuPending{false};
// The keypad stack lives in PSRAM. Only loop() may persist the mic change
// because NVS can disable the flash cache. Sign encodes the requested state.
static std::atomic<int> wakeButtonRequest{0};
static std::atomic<MuseGestures::Hint> buttonHint{MuseGestures::Hint::None};
static std::atomic<int> usbKnobTest{0}, serialPreset{0};
#endif

void printMicDebugHelp()
{
  debugPrintf("USB debug commands:\n");
  debugPrintf("  mic clean     -> Muse Radio differential baseline, ALC off, gate off\n");
  debugPrintf("  mic muse      -> exact Muse_library S3 codec profile\n");
  debugPrintf("  mic previous  -> previous 32-bit/right-inverted baseline\n");
  debugPrintf("  mic natural   -> fixed gain, ALC off, noise gate off\n");
  debugPrintf("  mic auto      -> light auto-level control, no codec gate\n");
  debugPrintf("  mic voice     -> gentle ALC, no noise gate\n");
  debugPrintf("  mic musevoice -> Muse_library ALC profile\n");
  debugPrintf("  mic softgate  -> gentle ALC + light codec gate\n");
  debugPrintf("  mic gate      -> old aggressive gate profile for comparison\n");
  debugPrintf("  mic usbgate on|off|<open> <close> -> light USB idle gate\n");
  debugPrintf("  mic gain 0..8 -> set ES8388 ADC PGA index, current default 7\n");
  debugPrintf("  mic bias on|off -> set ADCPOWER 0x00 or 0x09\n");
  debugPrintf("  mic route diff|line1|line2 -> input mux test\n");
  debugPrintf("  mic fmt 16|32 -> ADC serial word length test\n");
  debugPrintf("  mic phase normal|invr|invl|invboth -> ADC polarity test\n");
  debugPrintf("  mic hpf on|off -> ADC high-pass filter test\n");
  debugPrintf("  mic reg <reg> <value> -> raw ES8388 write, decimal or 0xNN\n");
  debugPrintf("  mic regs      -> dump ES8388 registers 00..16\n");
  debugPrintf("  bootloader    -> reboot to ESP32-S3 bootloader\n");
#if ENABLE_MUSE_NETWORK_AUDIO
  debugPrintf("  sendspin token | on | off, airplay2 on | off\n");
#if ENABLE_MUSE_LMS
  debugPrintf("  volume + | - | mute, preset 1 | 2 | 3 -> test front panel controls\n");
#endif
  debugPrintf("  source toggle -> switch USB/radio like CHECK\n");
#endif
}

#if ENABLE_MUSE_NETWORK_AUDIO
enum class NetworkConsole : uint8_t { None, Token, SendspinOn, SendspinOff, AirPlay2On, AirPlay2Off };
static std::atomic<NetworkConsole> networkConsoleAction{NetworkConsole::None};

static void serviceNetworkConsole()
{
  networkAudioFlushSettings();
  const auto action = networkConsoleAction.exchange(NetworkConsole::None);
  if (action == NetworkConsole::None) return;
  if (action == NetworkConsole::Token) {
    // Reply directly on the requesting USB console. The token must not enter the log ring.
    std::unique_ptr<char, decltype(&free)> token(networkAudioSendspinToken(), &free);
    if (!token) {
      debugPrintf("Sendspin token unavailable. Connect the Muse to Wi-Fi and enable Sendspin.\n");
      return;
    }
    const size_t length = strlen(token.get());
    size_t sent = 0;
    for (unsigned attempt = 0; sent < length && attempt < 20; ++attempt) {
      size_t count = 0;
      const auto* bytes = reinterpret_cast<const uint8_t*>(token.get()) + sent;
      if (uac_device_debug_cdc_write(bytes, length - sent, &count) != ESP_OK) break;
      sent += count;
      if (sent < length) delay(5);
    }
    size_t count = 0;
    const uint8_t newline[] = {'\r', '\n'};
    uac_device_debug_cdc_write(newline, sizeof(newline), &count);
    return;
  }
  const bool airplay = action == NetworkConsole::AirPlay2On || action == NetworkConsole::AirPlay2Off;
  const bool enable = action == NetworkConsole::AirPlay2On || action == NetworkConsole::SendspinOn;
  const auto source = airplay ? AudioMode::AirPlay : AudioMode::Sendspin;
  if (networkAudioSetEnabled(source, enable)) {
    debugPrintf("%s %s saved. Restart the radio to apply.\n",
                airplay ? "AirPlay 2" : "Sendspin", enable ? "enabled" : "disabled");
  } else {
    debugPrintf("Audio setting save failed.\n");
  }
}
#endif

extern "C" void muse_usb_debug_command(const char *command)
{
  if (!command) return;
  String cmd(command);
  cmd.trim();
  cmd.toLowerCase();
  if (!cmd.length()) return;

#if ENABLE_MUSE_NETWORK_AUDIO
  // Same main-loop path as a short CHECK press, including the portal guard.
#if ENABLE_MUSE_LMS
  if (cmd == "preset 1" || cmd == "preset 2" || cmd == "preset 3") {
    serialPreset.store(cmd[7]-'0');
    return;
  }
  if (cmd == "volume +" || cmd == "volume -" || cmd == "volume mute") {
    usbKnobTest.store(cmd == "volume mute" ? 2 : cmd == "volume +" ? 1 : -1);
    return;
  }
#endif
  if (cmd == "source toggle") { checkTapPending.store(true); return; }
  if (cmd == "sendspin token") { networkConsoleAction.store(NetworkConsole::Token); return; }
  if (cmd == "sendspin on") { networkConsoleAction.store(NetworkConsole::SendspinOn); return; }
  if (cmd == "sendspin off") { networkConsoleAction.store(NetworkConsole::SendspinOff); return; }
  if (cmd == "airplay2 on") { networkConsoleAction.store(NetworkConsole::AirPlay2On); return; }
  if (cmd == "airplay2 off") { networkConsoleAction.store(NetworkConsole::AirPlay2Off); return; }
#endif

#if ENABLE_MUSE_LMS
  museUsbConsole(true);
#endif
  if (cmd == "help" || cmd == "mic help") {
    printMicDebugHelp();
  } else if (cmd == "mic clean" || cmd == "mic hw clean" || cmd == "mic radio clean") {
    currentMicPgaGain = 7;
    ES8388_ApplyMicHardwareClean();
    ES8388_ApplyMicProcessingProfile(MIC_PROFILE_NATURAL);
    ES8388_Dump_ADC_Regs();
  } else if (cmd == "mic muse" || cmd == "mic radio" || cmd == "mic hw muse") {
    ES8388_ApplyMicHardwareMuseLibrary();
    ES8388_Dump_ADC_Regs();
  } else if (cmd == "mic previous" || cmd == "mic old" || cmd == "mic hw previous") {
    ES8388_ApplyMicHardwarePrevious();
    ES8388_Dump_ADC_Regs();
  } else if (cmd == "mic natural" || cmd == "mic profile natural" || cmd == "mic alc off") {
    ES8388_ApplyMicProcessingProfile(MIC_PROFILE_NATURAL);
  } else if (cmd == "mic auto" || cmd == "mic autolevel" || cmd == "mic alc auto") {
    ES8388_ApplyMicProcessingProfile(MIC_PROFILE_AUTO_LEVEL);
  } else if (cmd == "mic voice" || cmd == "mic profile voice" || cmd == "mic alc gentle") {
    ES8388_ApplyMicProcessingProfile(MIC_PROFILE_VOICE);
  } else if (cmd == "mic musevoice" || cmd == "mic muse voice" || cmd == "mic profile muse") {
    ES8388_ApplyMicProcessingProfile(MIC_PROFILE_MUSE_VOICE);
  } else if (cmd == "mic softgate" || cmd == "mic soft gate" || cmd == "mic profile softgate") {
    usbAudioSetMicNoiseGate(true);
    ES8388_ApplyMicProcessingProfile(MIC_PROFILE_SOFT_GATE);
  } else if (cmd == "mic gate" || cmd == "mic profile gate") {
    ES8388_ApplyMicProcessingProfile(MIC_PROFILE_GATE);
  } else if (cmd == "mic usbgate on" || cmd == "mic usb gate on") {
    usbAudioSetMicNoiseGate(true);
  } else if (cmd == "mic usbgate off" || cmd == "mic usb gate off") {
    usbAudioSetMicNoiseGate(false);
  } else if (cmd.startsWith("mic usbgate ")) {
    String args = cmd.substring(12);
    args.trim();
    const int split = args.indexOf(' ');
    if (split > 0) {
      const int openThreshold = args.substring(0, split).toInt();
      const int closeThreshold = args.substring(split + 1).toInt();
      usbAudioSetMicNoiseGateThresholds((uint16_t)openThreshold, (uint16_t)closeThreshold);
      usbAudioSetMicNoiseGate(true);
    } else {
      debugPrintf("Usage: mic usbgate <open> <close>, example: mic usbgate 500 220\n");
    }
  } else if (cmd == "mic bias on") {
    ES8388_SetMicAdcPower(0x00);
    ES8388_Dump_ADC_Regs();
  } else if (cmd == "mic bias off") {
    ES8388_SetMicAdcPower(0x09);
    ES8388_Dump_ADC_Regs();
  } else if (cmd == "mic route diff" || cmd == "mic route differential") {
    ES8388_SetMicRoute(0xfc, 0x02, "muse differential stereo");
    ES8388_Dump_ADC_Regs();
  } else if (cmd == "mic route line1" || cmd == "mic route lin1") {
    ES8388_SetMicRoute(0x00, 0x02, "single-ended line1");
    ES8388_Dump_ADC_Regs();
  } else if (cmd == "mic route line2" || cmd == "mic route lin2") {
    ES8388_SetMicRoute(0x50, 0x02, "single-ended line2");
    ES8388_Dump_ADC_Regs();
  } else if (cmd == "mic fmt 16" || cmd == "mic format 16") {
    ES8388_SetMicAdcFormat(0x0c, "muse 16-bit i2s");
    ES8388_Dump_ADC_Regs();
  } else if (cmd == "mic fmt 32" || cmd == "mic format 32") {
    ES8388_SetMicAdcFormat(0x10, "32-bit slot");
    ES8388_Dump_ADC_Regs();
  } else if (cmd == "mic phase normal") {
    ES8388_SetMicPhaseHpf(0x30, "normal phase, hpf on");
    ES8388_Dump_ADC_Regs();
  } else if (cmd == "mic phase invr" || cmd == "mic phase invert-r" || cmd == "mic phase right") {
    ES8388_SetMicPhaseHpf(0x70, "right inverted, hpf on");
    ES8388_Dump_ADC_Regs();
  } else if (cmd == "mic phase invl" || cmd == "mic phase invert-l" || cmd == "mic phase left") {
    ES8388_SetMicPhaseHpf(0xb0, "left inverted, hpf on");
    ES8388_Dump_ADC_Regs();
  } else if (cmd == "mic phase invboth" || cmd == "mic phase invert-both") {
    ES8388_SetMicPhaseHpf(0xf0, "both inverted, hpf on");
    ES8388_Dump_ADC_Regs();
  } else if (cmd == "mic hpf on") {
    ES8388_SetMicPhaseHpf((uint8_t)((currentMicAdcControl6 & 0xc0) | 0x30), "hpf on");
    ES8388_Dump_ADC_Regs();
  } else if (cmd == "mic hpf off") {
    ES8388_SetMicPhaseHpf((uint8_t)(currentMicAdcControl6 & 0xc0), "hpf off");
    ES8388_Dump_ADC_Regs();
  } else if (cmd == "mic regs" || cmd == "mic status") {
    debugPrintf("ES8388 mic profile=%s pga_index=%u adc_power=0x%02X route=0x%02X/0x%02X fmt=0x%02X phase_hpf=0x%02X\n",
                ES8388_MicProfileName(currentMicProfile),
                (unsigned)currentMicPgaGain,
                currentMicAdcPower,
                currentMicAdcControl2,
                currentMicAdcControl3,
                currentMicAdcFormat,
                currentMicAdcControl6);
    ES8388_Dump_ADC_Regs();
  } else if (cmd.startsWith("mic gain ")) {
    int gain = cmd.substring(9).toInt();
    if (gain < 0) gain = 0;
    if (gain > 8) gain = 8;
    ES8388_SetMicPgaGain((uint8_t)gain);
    ES8388_Dump_ADC_Regs();
  } else if (cmd.startsWith("mic reg ")) {
    const int split = cmd.indexOf(' ', 8);
    if (split > 0) {
      uint8_t reg = 0;
      uint8_t val = 0;
      if (parseDebugByte(cmd.substring(8, split), &reg) && parseDebugByte(cmd.substring(split + 1), &val)) {
        ES8388_Write_Reg(reg, val);
        debugPrintf("ES8388 raw write reg 0x%02X = 0x%02X\n", reg, val);
        ES8388_Dump_ADC_Regs();
      } else {
        debugPrintf("Usage: mic reg <reg> <value>, example: mic reg 0x03 0x09\n");
      }
    } else {
      debugPrintf("Usage: mic reg <reg> <value>, example: mic reg 0x03 0x09\n");
    }
  } else {
    debugPrintf("Unknown USB debug command: %s\n", command);
    printMicDebugHelp();
  }
}

//////////////////////////////////////////////////////////////////
//
// init CODEC chip ES8388 (via I2C)
//
////////////////////////////////////////////////////////////////////
//
#if ENABLE_MUSE_LMS
static bool museDoubleSpeed;
void museCodecSpeed(uint32_t rate)
{
  const bool fast = rate > 50000;
  if (fast == museDoubleSpeed || !codecMutex) return;
  xSemaphoreTakeRecursive(codecMutex, portMAX_DELAY);
  // SameFs=1, MCLK=256*Fs. Both converters change speed together.
  const uint8_t speed = fast ? 0x22 : 0x02;
  const auto adc = ES8388_Write_Reg(13, speed);
  const auto dac = ES8388_Write_Reg(24, speed);
  if (!adc && !dac) museDoubleSpeed = fast;
  else printf("ES8388 speed change failed ADC=%d DAC=%d\n", adc, dac);
  xSemaphoreGiveRecursive(codecMutex);
}
#endif
int ES8388_Init(void)
{
  if (codecMutex) xSemaphoreTakeRecursive(codecMutex, portMAX_DELAY);
  // provides MCLK
  //    PIN_FUNC_SELECT(PERIPHS_IO_MUX_GPIO0_U, FUNC_GPIO0_CLK_OUT1);
  //    WRITE_PERI_REG(PIN_CTRL, READ_PERI_REG(PIN_CTRL)& 0xFFFFFFF0);
  int st;
  st = 0;
  // reset
  st += ES8388_Write_Reg(0, 0x80);
  st += ES8388_Write_Reg(0, 0x00);
  // mute
  st += ES8388_Write_Reg(25, 0x04);
  st += ES8388_Write_Reg(1, 0x50);
  //powerup
  st += ES8388_Write_Reg(2, 0x00);
  // slave mode
  st += ES8388_Write_Reg(8, 0x00);
  // DAC powerdown
  st += ES8388_Write_Reg(4, 0xC0);
  // vmidsel/500k ADC/DAC idem
  st += ES8388_Write_Reg(0, 0x12);

  st += ES8388_Write_Reg(1, 0x00);
#if ENABLE_MUSE_LMS
  // The driver transmits 32-bit I2S slots. The DAC reads their top 24 bits.
  museDoubleSpeed = false;
  st += ES8388_Write_Reg(23, 0x00);
#else
  // i2s 16 bits
  st += ES8388_Write_Reg(23, 0x18);
#endif
  // sample freq 256
  st += ES8388_Write_Reg(24, 0x02);
  // LIN2/RIN2 for mixer
  st += ES8388_Write_Reg(38, 0x09);
  // left DAC to left mixer
  st += ES8388_Write_Reg(39, 0x80);
  // right DAC to right mixer
  st += ES8388_Write_Reg(42, 0x80);
  // DACLRC ADCLRC idem
  st += ES8388_Write_Reg(43, 0x80);
  st += ES8388_Write_Reg(45, 0x00);
  // DAC volume max
  st += ES8388_Write_Reg(27, 0x00);
  st += ES8388_Write_Reg(26, 0x00);


  //mono (L+R)/2
  st += ES8388_Write_Reg(29, 0x20);

  // DAC power-up LOUT1/ROUT1 ET 2 enabled
  st += ES8388_Write_Reg(4, 0x3C);

  // DAC R phase inversion
  st += ES8388_Write_Reg(28, 0x10);


  // ADC poweroff
  ES8388_Write_Reg(3, 0xFF);


  // Muse Radio S3 baseline from Muse_library: two differential microphone pairs,
  // 32-bit shared I2S slots, HPF enabled, no polarity inversion.
  ES8388_ApplyMicHardwareClean();

  // ADC Volume LADC volume = 0dB
  ES8388_Write_Reg(16, 0x00);

  // ADC Volume RADC volume = 0dB
  ES8388_Write_Reg(17, 0x00);

  ES8388_ApplyMicProcessingProfile(MIC_PROFILE_NATURAL);
  ES8388_Write_Reg( 0x02, 0x55); // Start up DLL, STM and digital block for recording.

  // ES8388_Write_Reg(3, 0x09);
  ES8388_Write_Reg(3, 0x00);

  // reset power DAC and ADC
  st += ES8388_Write_Reg(2 , 0xF0);
  st += ES8388_Write_Reg(2 , 0x00);

#if ENABLE_USB_MIC
  st += ES8388_Write_Reg(0x0f, 0x20); // ADC digital output unmuted, with the reset ramp settings.
#endif
  // unmute
  st += ES8388_Write_Reg(25, 0x00);
  // amp validation
  MuseSpeaker::power(false); // wait for the output route and mute state
  st += ES8388_Write_Reg(46, 15);
  st += ES8388_Write_Reg(47, 15);
  st += ES8388_Write_Reg(48, 33);
  st += ES8388_Write_Reg(49, 33);
  ES8388_Dump_ADC_Regs();
  if (codecMutex) xSemaphoreGiveRecursive(codecMutex);
  return st;

}


int delay1 = 10;
int delay2 = 500;

int station = 0;
int previousStation;
int MS;
#if ENABLE_MUSE_LMS
static std::atomic<bool> connected{false};
#else
bool connected = true;
#endif
static volatile bool spotifyPlaybackActive = false;
static String spotifyTrackTitle;
static String spotifyTrackArtist;
static String spotifyTrackCoverUrl;
static volatile bool airPlayPlaybackActive = false;
static volatile bool airPlayVolumeUpdateFromRemote = false;
static String airPlayTrackTitle;
static String airPlayTrackArtist;
static volatile bool usbAudioVolumeUpdateFromHost = false;
static volatile bool usbDisplayPlaybackActive = false;
static volatile uint8_t localUiDisplayOverrideMask = 0;
static bool littleFsMounted = false;
static bool usbDisplayProfileEnabled = true;
static RTC_NOINIT_ATTR uint32_t usbDisplayProfileRtcMagic;
static RTC_NOINIT_ATTR uint8_t usbDisplayProfileRtcValue;

static const uint8_t LOCAL_UI_CAPTIVE_PORTAL = 0x01;
static const uint8_t LOCAL_UI_SPOTIFY = 0x02;
static const uint8_t LOCAL_UI_AIRPLAY = 0x04;
static const uint32_t USB_DISPLAY_PROFILE_RTC_MAGIC = 0x4d555344;

extern TFT_eSPI tft;

static void setLocalUiDisplayOverride(uint8_t owner, bool enabled);
static void wakeTftBacklight();

extern "C" bool muse_usb_display_profile_enabled(void)
{
  return usbDisplayProfileEnabled;
}

static void loadUsbDisplayProfilePreference()
{
  usbDisplayProfileEnabled = true;
#if ENABLE_USB_DISPLAY
  if (usbDisplayProfileRtcMagic == USB_DISPLAY_PROFILE_RTC_MAGIC) {
    usbDisplayProfileEnabled = usbDisplayProfileRtcValue != 0;
    return;
  }
  if (!littleFsMounted) return;
  File f = LittleFS.open(USB_DISPLAY_PROFILE_PATH, FILE_READ);
  if (!f) return;
  const int value = f.read();
  f.close();
  usbDisplayProfileEnabled = value != '0';
#endif
}

static void saveUsbDisplayProfilePreference(bool enabled)
{
  usbDisplayProfileEnabled = enabled;
#if ENABLE_USB_DISPLAY
  usbDisplayProfileRtcMagic = USB_DISPLAY_PROFILE_RTC_MAGIC;
  usbDisplayProfileRtcValue = enabled ? 1 : 0;
  if (littleFsMounted) {
    writeTextAtomically(USB_DISPLAY_PROFILE_PATH, enabled ? "1" : "0");
  }
#endif
}

static void drawUsbDisplayProfileToggleScreen(bool enabled)
{
  wakeTftBacklight();
  setLocalUiDisplayOverride(LOCAL_UI_CAPTIVE_PORTAL, true);
  tft.setRotation(1);
#if MUSE_LVGL
  MusePanel::message("USB display",enabled?"Enabled":"Disabled","Restarting USB profile...");
#else
  tft.fillScreen(TFT_BLACK);
  tft.setTextDatum(TC_DATUM);
  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  tft.drawString("USB display", 160, 70, 4);
  tft.setTextColor(enabled ? TFT_GREEN : TFT_YELLOW, TFT_BLACK);
  tft.drawString(enabled ? "enabled" : "disabled", 160, 112, 4);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("Restarting USB profile...", 160, 158, 2);
#endif
}

static void toggleUsbDisplayProfileAndRestart()
{
#if ENABLE_USB_DISPLAY
  const bool nextEnabled = !usbDisplayProfileEnabled;
  saveUsbDisplayProfilePreference(nextEnabled);
  debugPrintf("[usb-display] profile toggle: %s\n", nextEnabled ? "enabled" : "disabled");
  drawUsbDisplayProfileToggleScreen(nextEnabled);
  delay(900);
  esp_restart();
#endif
}

static void setLocalUiDisplayOverride(uint8_t owner, bool enabled)
{
  uint8_t mask = localUiDisplayOverrideMask;
  if (enabled) mask |= owner;
  else mask &= (uint8_t)~owner;
  localUiDisplayOverrideMask = mask;
  usbDisplaySetLocalUiOverride(mask != 0);
}

static bool localUiDisplayOverrideActive()
{
  return localUiDisplayOverrideMask != 0;
}
#if ENABLE_SPOTIFY_CONNECT || ENABLE_MUSE_NETWORK_AUDIO
static const int SPOTIFY_COVER_SIZE = PLAYBACK_ART_SIZE;
#endif
#if ENABLE_SPOTIFY_CONNECT
static const int SPOTIFY_COVER_X = PLAYBACK_ART_X;
static const int SPOTIFY_COVER_Y = PLAYBACK_ART_Y;
static const size_t SPOTIFY_COVER_JPEG_MAX = 64 * 1024;
static const uint32_t SPOTIFY_COVER_DELAY_MS = 8000;
struct SpotifyCoverRequest {
  char url[128];
  uint32_t generation;
};
static String spotifyCoverPendingUrl;
static volatile uint32_t spotifyCoverRequestDueMs = 0;
static QueueHandle_t spotifyCoverQueue = nullptr;
static TaskHandle_t spotifyCoverTaskH = nullptr;
static uint16_t* spotifyCoverPixels = nullptr;
static std::atomic<uint32_t> spotifyCoverGeneration{0};
static std::atomic<bool> spotifyCoverPixelsReady{false};
static std::atomic<bool> spotifyCoverNeedsDraw{false};
#endif
char* linkS;
char mes[200];
uint32_t sampleRate;
int iMes ;
int32_t V;
int32_t PV;
int32_t S;
int32_t VS;
uint32_t volumeShownAt;
bool CLICK1E    = false;
bool CLICK2E    = false;
bool Mute_keyE    = false;
bool muteB = false;
bool muteON = false;
#define Mute_keyB muteB
#define Mute_keyON muteON
#define CLICK1ON muteON
#define CLICK1B muteB
static QueueHandle_t remoteEvents = nullptr;
bool OK_keyE = false;
bool VALB = false;
#define CLICK2B VALB
#define OK_keyB VALB
bool jaugeB = false;
static std::atomic<uint32_t> adcButtonEvents{0};
static bool volumeSavePending = false;
static uint32_t volumeChangedAtMs = 0;

static void scheduleVolumeSave()
{
  volumeSavePending = true;
  volumeChangedAtMs = millis();
}

#define MAX_IMAGE_WDITH 320
#define TFT_GREY 0x5AEB
#define TFT_STATION uiAccent()

TFT_eSPI tft = TFT_eSPI();

static void drawRestartingScreen()
{
#if MUSE_LVGL
  MusePanel::message("Muse Radio","Restarting...","Please wait");
#else
  tft.fillScreen(TFT_BLACK);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(uiAccent(), TFT_BLACK);
  tft.drawString("Restarting...", 160, 120, 4);
#endif
}

DNSServer captiveDns;
WebServer captiveServer(80);

ESP32Encoder volEncoder;
ESP32Encoder staEncoder;


static void forceTftPowerOn()
{
#ifdef TFT_BL
  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, !TFT_BACKLIGHT_ON);   // setup() lights it once the logo is drawn
#endif
#if defined(TFT_RST) && (TFT_RST >= 0)
  pinMode(TFT_RST, OUTPUT);
  digitalWrite(TFT_RST, HIGH);
  delay(5);
  digitalWrite(TFT_RST, LOW);
  delay(20);
  digitalWrite(TFT_RST, HIGH);
  delay(150);
#endif
}

static void wakeTftBacklight()
{
  displayON();
}




////////////////////////////////////////////////////////////////////////
//
// manages volume (via vol xOUT1, vol DAC, and vol xIN2)
//
////////////////////////////////////////////////////////////////////////

#if ENABLE_MUSE_NETWORK_AUDIO
static std::atomic<bool> deskGainApplied{false};
static bool useDeskGain() {
  return museEqualizerTrimRequested() && alarmGain.load() < 0
#if ENABLE_MUSE_LMS
    && !MuseHA::active()
#endif
    ;
}
#endif

void ES8388vol_Set(uint8_t volx)
{
  if (codecMutex) xSemaphoreTakeRecursive(codecMutex, portMAX_DELAY);
#if ENABLE_MUSE_NETWORK_AUDIO
  museEqualizerSpeakerRoute(!jackON && alarmGain.load() < 0);
  const bool desk = useDeskGain();
  deskGainApplied.store(desk);
  const auto gain = MuseVolume::gain(volx, desk);
#else
  const auto gain = MuseVolume::gain(volx);
#endif
  const uint8_t codecVol = gain.analog;
  static uint8_t previousAnalog = 0;
  // Apply extra attenuation before raising the analog gain, and remove
  // attenuation only after lowering it. Unmute once both channels are set.
  if (gain.muted) ES8388_Write_Reg(25, 0x04);
  if (codecVol > previousAnalog) {
    ES8388_Write_Reg(26, gain.attenuation);
    ES8388_Write_Reg(27, gain.attenuation);
  }
  audio.setVolume(MuseVolume::oldMaximum);
  if (jackON == true)
  {
    // LOUT2/ROUT2
    ES8388_Write_Reg(46, 0);
    ES8388_Write_Reg(47, 0);
    ES8388_Write_Reg(48, codecVol);
    ES8388_Write_Reg(49, codecVol);
  }
  else
  {
    // ROUT1/LOUT1
    ES8388_Write_Reg(48, 0);
    ES8388_Write_Reg(49, 0);
    ES8388_Write_Reg(46, codecVol);
    ES8388_Write_Reg(47, codecVol);
  }
  if (codecVol <= previousAnalog) {
    ES8388_Write_Reg(26, gain.attenuation);
    ES8388_Write_Reg(27, gain.attenuation);
  }
  previousAnalog = codecVol;
  if (!gain.muted) ES8388_Write_Reg(25, 0x00);

  if (codecMutex) xSemaphoreGiveRecursive(codecMutex);
}
//////////////////////////////////////////////////////////////////////////
// Print the header for a display screen
//////////////////////////////////////////////////////////////////////////
void headerS(const char *string, uint16_t color)
{
  tft.fillScreen(color);
  tft.setTextSize(1);
  tft.setTextColor(TFT_WHITE, TFT_BLUE);
  tft.fillRect(0, 0, 320, 36, TFT_BLUE);
  tft.setTextDatum(TC_DATUM);
  tft.drawString(string, 160, 10, 4);
}
void headerL(const char *string1, const char *string2, uint16_t color)
{
  tft.fillScreen(color);
  tft.setTextSize(1);
  tft.setTextColor(TFT_WHITE
                   , TFT_BLUE);
  tft.fillRect(0, 0, 320, 60, TFT_BLUE);
  tft.setTextDatum(TC_DATUM);
  tft.drawString(string1, 160, 10, 4);
  tft.drawString(string2, 160, 40, 2);
}

////////////////////////////////////////////////////////////////////////
// Draw the WiFi password and wrap it on two lines if needed
////////////////////////////////////////////////////////////////////////
static const byte CAPTIVE_DNS_PORT = 53;
static const char *CAPTIVE_PORTAL_URL = "http://192.168.4.1";
static const char *CAPTIVE_AP_PASSWORD = "museradio";
static IPAddress captivePortalIP(192, 168, 4, 1);
static String captiveApName;
static int captiveScanCount = 0;
// Why the saved network was not joined at boot, for the portal: the last
// reason the Wi-Fi stack or the router gave. Empty when nothing failed.
static MuseJoin::Report wifiJoinReport;
static char wifiFailText[80] = "";
static char manualWifiError[56] = "";

struct BootJoin {
  bool ready() const {
    return WiFi.status()==WL_CONNECTED && WiFi.localIP()!=IPAddress();
  }
  bool scanAndJoin(uint32_t timeout) {
    wifiMulti.run(timeout);
    return ready();
  }
  void resetAttempt() {
    if (ready()) return;
    WiFi.disconnect(false,false);
    // WiFiMulti can leave an asynchronous scan running after an empty scan.
    const auto start=millis();
    delay(500);
    while (WiFi.scanComplete()==WIFI_SCAN_RUNNING && millis()-start<3500) delay(50);
    if (WiFi.scanComplete()==WIFI_SCAN_RUNNING) esp_wifi_scan_stop();
    WiFi.scanDelete();
  }
  bool direct(const WifiCred& net,uint32_t timeout) {
    WiFi.begin(net.ssid,net.pwd);
    const auto start=millis();
    while (!ready() && millis()-start<timeout) delay(100);
    return ready() && WiFi.SSID()==net.ssid;
  }
};
static std::atomic<bool> portalJoined{false};
static bool captiveRestartPending = false;
static uint32_t captiveRestartAtMs = 0;
static bool captiveReturnToRadioEnabled = false;
static MuseWifi::Setup wifiSetup;

static String htmlEscape(const String &value)
{
  String escaped;
  escaped.reserve(value.length());
  for (size_t i = 0; i < value.length(); i++) {
    char ch = value[i];
    switch (ch) {
      case '&': escaped += F("&amp;"); break;
      case '<': escaped += F("&lt;"); break;
      case '>': escaped += F("&gt;"); break;
      case '"': escaped += F("&quot;"); break;
      case '\'': escaped += F("&#39;"); break;
      default: escaped += ch; break;
    }
  }
  return escaped;
}

static String wifiQrEscape(const String &value)
{
  String escaped;
  escaped.reserve(value.length());
  for (size_t i = 0; i < value.length(); i++) {
    char ch = value[i];
    if (ch == '\\' || ch == ';' || ch == ',' || ch == ':' || ch == '"') escaped += '\\';
    escaped += ch;
  }
  return escaped;
}

static String captiveWifiQrPayload()
{
  String payload = F("WIFI:T:WPA;S:");
  payload += wifiQrEscape(captiveApName);
  payload += F(";P:");
  payload += wifiQrEscape(CAPTIVE_AP_PASSWORD);
  payload += F(";H:false;;");
  return payload;
}

static const char DEFAULT_RADIO_PRESETS[] =
  "RFI|http://rfimonde-96k.ice.infomaniak.ch/rfimonde-96k.mp3\n"
  "France Culture|http://icecast.radiofrance.fr/franceculture-hifi.aac\n"
  "FIP|http://icecast.radiofrance.fr/fip-hifi.aac\n"
  "RTL|https://icecast.rtl.fr/rtl-1-44-128\n"
  "RMC|https://audio.bfmtv.com/rmcradio_128.mp3\n"
  "France Info|http://icecast.radiofrance.fr/franceinfo-hifi.aac\n"
  "Radio Classique|http://radioclassique.ice.infomaniak.ch/radioclassique-high.mp3\n"
  "France Musique|http://icecast.radiofrance.fr/francemusique-hifi.aac\n"
  "Radio Crooner|http://croonerradio.ice.infomaniak.ch/croonerradio-hifi.mp3\n"
  "Europe 1|https://europe1.lmn.fm/europe1.mp3\n"
  "Sud Radio|http://start-sud.ice.infomaniak.ch/start-sud-high.mp3\n"
  "France Inter|http://icecast.radiofrance.fr/franceinter-hifi.aac\n"
  "Frequence Jazz|http://broadcast.infomaniak.ch/frequencejazz-high.mp3\n"
  "Le Mouv|http://icecast.radiofrance.fr/mouv-midfi.mp3\n"
  "Suisse Premiere|http://stream.srg-ssr.ch/m/la-1ere/mp3_128\n"
  "RTBF|https://radio.rtbf.be/lapremiere/mp3-160/rv\n"
  "BFM Business|https://audio.bfmtv.com/bfmbusiness_128.mp3\n"
  "Rires et Chansons|https://streaming.nrjaudio.fm/ou8o8xgk7oiu\n";

static const char DEFAULT_RADIO_CATALOG[] =
  "France Inter|General|FR|http://icecast.radiofrance.fr/franceinter-hifi.aac\n"
  "France Info|News|FR|http://icecast.radiofrance.fr/franceinfo-hifi.aac\n"
  "France Culture|Culture|FR|http://icecast.radiofrance.fr/franceculture-hifi.aac\n"
  "France Musique|Classical|FR|http://icecast.radiofrance.fr/francemusique-hifi.aac\n"
  "FIP|Music|FR|http://icecast.radiofrance.fr/fip-hifi.aac\n"
  "FIP Jazz|Jazz|FR|http://icecast.radiofrance.fr/fipjazz-midfi.mp3\n"
  "FIP Groove|Funk|FR|http://icecast.radiofrance.fr/fipgroove-midfi.mp3\n"
  "FIP Rock|Rock|FR|http://icecast.radiofrance.fr/fiprock-midfi.mp3\n"
  "Mouv|Hip-hop|FR|http://icecast.radiofrance.fr/mouv-midfi.mp3\n"
  "RFI Monde|News|FR|http://rfimonde-96k.ice.infomaniak.ch/rfimonde-96k.mp3\n"
  "RTL|Talk|FR|https://icecast.rtl.fr/rtl-1-44-128\n"
  "Europe 1|Talk|FR|https://europe1.lmn.fm/europe1.mp3\n"
  "RMC|Talk|FR|https://audio.bfmtv.com/rmcradio_128.mp3\n"
  "Sud Radio|Talk|FR|http://start-sud.ice.infomaniak.ch/start-sud-high.mp3\n"
  "BFM Business|News|FR|https://audio.bfmtv.com/bfmbusiness_128.mp3\n"
  "Radio Classique|Classical|FR|http://radioclassique.ice.infomaniak.ch/radioclassique-high.mp3\n"
  "Frequence Jazz|Jazz|FR|http://broadcast.infomaniak.ch/frequencejazz-high.mp3\n"
  "TSF Jazz|Jazz|FR|http://tsfjazz.ice.infomaniak.ch/tsfjazz-high.mp3\n"
  "Radio Nova|Eclectic|FR|http://novazz.ice.infomaniak.ch/novazz-128.mp3\n"
  "Radio Meuh|Eclectic|FR|http://radiomeuh.ice.infomaniak.ch/radiomeuh-128.mp3\n"
  "Radio Crooner|Jazz|FR|http://croonerradio.ice.infomaniak.ch/croonerradio-hifi.mp3\n"
  "Rires et Chansons|Comedy|FR|https://streaming.nrjaudio.fm/ou8o8xgk7oiu\n"
  "Nostalgie|Oldies|FR|https://streaming.nrjaudio.fm/oug7girb92oc\n"
  "Cherie FM|Pop|FR|https://streaming.nrjaudio.fm/ou2n2epw5hs7\n"
  "NRJ|Pop|FR|https://streaming.nrjaudio.fm/oumvmk8fnozc\n"
  "RTL2|Rock|FR|https://icecast.rtl2.fr/rtl2-1-44-128\n"
  "Fun Radio|Dance|FR|https://icecast.funradio.fr/fun-1-44-128\n"
  "Oui FM|Rock|FR|http://ouifm.ice.infomaniak.ch/ouifm-high.mp3\n"
  "Skyrock|Hip-hop|FR|http://icecast.skyrock.net/s/natio_mp3_128k\n"
  "Latina|Latin|FR|http://start-latina.ice.infomaniak.ch/start-latina-high.mp3\n"
  "FG Radio|Electro|FR|http://radiofg.impek.com/fg\n"
  "Jazz Radio|Jazz|FR|http://jazzradio.ice.infomaniak.ch/jazzradio-high.mp3\n"
  "Classic and Jazz|Classical|FR|http://jazz-wr01.ice.infomaniak.ch/jazz-wr01-128.mp3\n"
  "Suisse La Premiere|General|CH|http://stream.srg-ssr.ch/m/la-1ere/mp3_128\n"
  "RTS Espace 2|Classical|CH|http://stream.srg-ssr.ch/m/espace-2/mp3_128\n"
  "Couleur 3|Rock|CH|http://stream.srg-ssr.ch/m/couleur3/mp3_128\n"
  "RTBF La Premiere|General|BE|https://radio.rtbf.be/lapremiere/mp3-160/rv\n"
  "RTBF Classic 21|Rock|BE|https://radio.rtbf.be/c21/mp3-160/rv\n"
  "RTBF Musiq3|Classical|BE|https://radio.rtbf.be/musiq3/mp3-320/rv\n"
  "BBC World Service|News|UK|http://stream.live.vc.bbcmedia.co.uk/bbc_world_service\n"
  "BBC Radio 4|Talk|UK|http://as-hls-ww-live.akamaized.net/pool_55057080/live/ww/bbc_radio_fourfm/bbc_radio_fourfm.isml/bbc_radio_fourfm-audio%3d128000.norewind.m3u8\n"
  "BBC Radio 6 Music|Alternative|UK|http://as-hls-ww-live.akamaized.net/pool_81827798/live/ww/bbc_6music/bbc_6music.isml/bbc_6music-audio%3d128000.norewind.m3u8\n"
  "NPR News|News|US|https://npr-ice.streamguys1.com/live.mp3\n"
  "KEXP|Alternative|US|https://kexp.streamguys1.com/kexp160.aac\n"
  "KCRW|Eclectic|US|https://streams.kcrw.com/kcrw_mp3\n"
  "WNYC FM|Talk|US|https://fm939.wnyc.org/wnycfm\n"
  "SomaFM Groove Salad|Ambient|US|https://ice2.somafm.com/groovesalad-128-mp3\n"
  "SomaFM Drone Zone|Ambient|US|https://ice2.somafm.com/dronezone-128-mp3\n"
  "SomaFM Secret Agent|Lounge|US|https://ice2.somafm.com/secretagent-128-mp3\n"
  "Radio Paradise Main|Eclectic|US|https://stream.radioparadise.com/mp3-128\n"
  "Radio Paradise Mellow|Eclectic|US|https://stream.radioparadise.com/mellow-128\n"
  "Radio Paradise Rock|Rock|US|https://stream.radioparadise.com/rock-128\n";

static bool fileMissingOrEmpty(const char *path)
{
  File f = LittleFS.open(path, FILE_READ);
  if (!f) return true;
  bool empty = (f.size() == 0);
  f.close();
  return empty;
}

static bool writeDefaultPresets()
{
  String data = DEFAULT_RADIO_PRESETS;
  String nameContent;
  String linkContent;
  nameContent.reserve(512);
  linkContent.reserve(1024);
  int start = 0;
  int written = 0;
  while (start < (int)data.length() && written < RADIO_PRESET_MAX) {
    int end = data.indexOf('\n', start);
    if (end < 0) end = data.length();
    String line = data.substring(start, end);
    line.trim();
    int sep = line.indexOf('|');
    if (sep > 0) {
      String name = line.substring(0, sep);
      String url = line.substring(sep + 1);
      name.trim();
      url.trim();
      if (url.length()) {
        nameContent += name;
        nameContent += '\n';
        linkContent += url;
        linkContent += '\n';
        written++;
      }
    }
    start = end + 1;
  }

  return written > 0 && writeTextPairAtomically(
    RADIO_NAME_PATH, nameContent, RADIO_LINK_PATH, linkContent);
}

static bool writeDefaultCatalog()
{
  return writeTextAtomically(RADIO_CATALOG_PATH, String(DEFAULT_RADIO_CATALOG));
}

static void repairStationUrlPrefixes()
{
  File in = LittleFS.open(RADIO_LINK_PATH, FILE_READ);
  if (!in) return;

  String content;
  content.reserve(in.size() + 8);
  bool changed = false;
  while (in.available()) {
    String line = in.readStringUntil('\n');
    line.trim();
    if (line.startsWith("ttp://")) {
      line = "h" + line;
      changed = true;
    }
    content += line;
    content += '\n';
  }
  in.close();

  if (changed) {
    writeTextAtomically(RADIO_LINK_PATH, content);
  }
}

// An OTA keeps the original filesystem. Refresh only exact factory entries,
// including former RFI / France Culture paths, without rewriting custom links.
static void updateFactoryStreams()
{
  using RadioStationUpdates::View;
  for (const char* path : {RADIO_LINK_PATH, RADIO_CATALOG_PATH}) {
    const bool catalogue = strcmp(path,RADIO_CATALOG_PATH)==0;
    File in=LittleFS.open(path,FILE_READ);
    if (!in) continue;
    size_t size=in.size();
    String content=in.readString();
    in.close();
    if (content.length()!=size) continue;
    String names;
    if (!catalogue) {
      File nameFile=LittleFS.open(RADIO_NAME_PATH,FILE_READ);
      if (!nameFile) continue;
      auto nameSize=nameFile.size();
      names=nameFile.readString();
      nameFile.close();
      if (names.length()!=nameSize) continue;
    }
    String result;
    int changes=RadioStationUpdates::rewrite(View(content.c_str(),size),catalogue,
        View(names.c_str(),names.length()),[&](View span) {
          return result.concat(span.data(),span.size());
        });
    if (changes==0) continue;
    bool ok=changes>0 && (catalogue ? writeTextAtomically(path,result)
        : writeTextPairAtomically(RADIO_NAME_PATH,names,RADIO_LINK_PATH,result));
    printf("Factory streams %s changes=%d saved=%d\n",path,changes,int(ok));
  }
}

static void ensureLocalRadioData()
{
  if (fileMissingOrEmpty(RADIO_NAME_PATH) || fileMissingOrEmpty(RADIO_LINK_PATH)) {
    writeDefaultPresets();
  }
  repairStationUrlPrefixes();
  if (fileMissingOrEmpty(RADIO_CATALOG_PATH)) {
    writeDefaultCatalog();
  }
  updateFactoryStreams();
}

static bool isValidRadioUrl(const String &url)
{
  return url.startsWith("http://") || url.startsWith("https://");
}

static int loadStationPresets(String names[], String urls[], int maxItems)
{
  File nameFile = LittleFS.open(RADIO_NAME_PATH, FILE_READ);
  File linkFile = LittleFS.open(RADIO_LINK_PATH, FILE_READ);
  if (!nameFile || !linkFile) {
    if (nameFile) nameFile.close();
    if (linkFile) linkFile.close();
    return 0;
  }

  int slot = 0;
  int highestUsedSlot = 0;
  while (slot < maxItems && (nameFile.available() || linkFile.available())) {
    names[slot] = nameFile.available() ? nameFile.readStringUntil('\n') : "";
    urls[slot] = linkFile.available() ? linkFile.readStringUntil('\n') : "";
    names[slot].trim();
    urls[slot].trim();
    if (urls[slot].length() > 0) {
      if (names[slot].length() == 0) names[slot] = "Preset " + String(slot + 1);
      highestUsedSlot = slot + 1;
    }
    slot++;
  }

  nameFile.close();
  linkFile.close();
  return highestUsedSlot;
}

static bool saveRadioPresetCache(int count)
{
  if (radioPresetCache == nullptr) return false;
  if (count < 0) count = 0;
  if (count > RADIO_PRESET_MAX) count = RADIO_PRESET_MAX;
  while (count > 0 && radioPresetCache[count - 1].url[0] == '\0') count--;
  if (count <= 0) return false;

  String nameContent;
  String linkContent;
  nameContent.reserve(count * 24);
  linkContent.reserve(count * 96);

  for (int i = 0; i < count; i++) {
    CachedRadioPreset &preset = radioPresetCache[i];
    if (preset.url[0] == '\0') {
      nameContent += '\n';
      linkContent += '\n';
    } else {
      if (preset.name[0] == '\0') {
        snprintf(preset.name, sizeof(preset.name), "Preset %d", i + 1);
      }
      nameContent += preset.name;
      nameContent += '\n';
      linkContent += preset.url;
      linkContent += '\n';
    }
  }
  const bool saved = writeTextPairAtomically(
    RADIO_NAME_PATH, nameContent, RADIO_LINK_PATH, linkContent);
  if (saved) radioPresetCacheCount = count;
  return saved;
}

static bool setStationPreset(int slotIndex, String name, String url)
{
  name.trim();
  url.trim();
  if (slotIndex < 0 || slotIndex >= RADIO_PRESET_MAX || name.indexOf('\n') >= 0 ||
      name.indexOf('\r') >= 0 || url.indexOf('\n') >= 0 || url.indexOf('\r') >= 0) return false;
  if (!name.length() || !isValidRadioUrl(url)) return false;
  if (name.length() >= RADIO_NAME_MAX) name = name.substring(0, RADIO_NAME_MAX - 1);
  if (url.length() >= RADIO_URL_MAX) return false;

  if (!reloadRadioPresetCache() && radioPresetCache == nullptr) return false;
  int count = radioPresetCacheCount;
  if (slotIndex >= count) count = slotIndex + 1;
  name.toCharArray(radioPresetCache[slotIndex].name,
                   sizeof(radioPresetCache[slotIndex].name));
  url.toCharArray(radioPresetCache[slotIndex].url,
                  sizeof(radioPresetCache[slotIndex].url));
  bool saved = saveRadioPresetCache(count);
  if (!saved) reloadRadioPresetCache();
  printf("Radio preset save slot=%d count=%d ok=%d\n", slotIndex + 1, count, saved ? 1 : 0);
  return saved;
}

static bool clearStationPreset(int slotIndex)
{
  if (slotIndex < 0 || slotIndex >= RADIO_PRESET_MAX) return false;
  if (!reloadRadioPresetCache() && radioPresetCache == nullptr) return false;
  int count = radioPresetCacheCount;
  if (slotIndex >= count) return false;
  memset(&radioPresetCache[slotIndex], 0, sizeof(radioPresetCache[slotIndex]));
  bool saved = saveRadioPresetCache(count);
  if (!saved) {
    if (!writeDefaultPresets()) {
      reloadRadioPresetCache();
      return false;
    }
    saved = reloadRadioPresetCache();
  }
  printf("Radio preset clear slot=%d count=%d ok=%d\n", slotIndex + 1, count, saved ? 1 : 0);
  return saved;
}

static bool splitCatalogLine(const String &line, String &name, String &category, String &country, String &url)
{
  int p1 = line.indexOf('|');
  int p2 = (p1 >= 0) ? line.indexOf('|', p1 + 1) : -1;
  int p3 = (p2 >= 0) ? line.indexOf('|', p2 + 1) : -1;
  if (p1 <= 0 || p2 <= p1 || p3 <= p2) return false;
  name = line.substring(0, p1);
  category = line.substring(p1 + 1, p2);
  country = line.substring(p2 + 1, p3);
  url = line.substring(p3 + 1);
  name.trim();
  category.trim();
  country.trim();
  url.trim();
  return name.length() && url.length();
}

static bool saveWifiCredential(const char *newSsid, const char *newPassword)
{
  if (newSsid == nullptr || newSsid[0] == 0 || strlen(newSsid) > 32) return false;
  if (newPassword == nullptr) newPassword = "";
  if (strlen(newPassword) > 64) return false;

  WifiCred list[WIFI_MAX_NETWORKS];
  int count = loadWifiList(list, WIFI_MAX_NETWORKS);
  const bool isNewNetwork = indexOfSsid(list, count, newSsid) < 0;
  const int previousCount = count;
  count = addOrUpdateWifi(list, count, newSsid, newPassword);
  if (isNewNetwork && count == previousCount) return false;
  return saveWifiList(list, count);
}

static void appendPortalMessage(String &html)
{
  String saved = captiveServer.arg("saved");
  if (!saved.length()) return;
  html += F("<div class='notice'>");
  if (saved == "wifi") html += F("Wi-Fi saved. Restart the radio when you are done.");
  else if (saved == "forget") html += F("Network forgotten. Restart the radio when you are done.");
  else if (saved == "radio") html += F("Radio preset saved locally.");
  else if (saved == "clear") html += F("Radio preset removed.");
  else if (saved == "defaults") html += F("Default local presets restored.");
  else html += F("Saved.");
  html += F("</div>");
}

static void appendCatalogOptions(String &html)
{
  File catalog = LittleFS.open(RADIO_CATALOG_PATH, FILE_READ);
  if (!catalog) return;

  int count = 0;
  while (catalog.available() && count < 120) {
    String line = catalog.readStringUntil('\n');
    line.trim();
    String name, category, country, url;
    if (splitCatalogLine(line, name, category, country, url)) {
      String value = name + "|" + url;
      html += F("<option data-cat='");
      html += htmlEscape(category);
      html += F("' value='");
      html += htmlEscape(value);
      html += F("'>");
      html += htmlEscape(name);
      html += F(" - ");
      html += htmlEscape(category);
      html += F(" (");
      html += htmlEscape(country);
      html += F(")</option>");
      count++;
    }
  }
  catalog.close();
}

static void appendRadioSettings(String &html)
{
  int presetCount = radioPresetCacheCount;
  int nextSlot = 1;
  while (nextSlot <= RADIO_PRESET_MAX && radioPresetCache != nullptr &&
         radioPresetCache[nextSlot - 1].url[0] != '\0') nextSlot++;
  if (nextSlot > RADIO_PRESET_MAX) nextSlot = RADIO_PRESET_MAX;
  html += F("<div class='quickSlots wide'>");
  for (int i = 0; i < 3; ++i) {
    html += F("<button type='button' class='slotKey' data-slot='");
    html += String(i + 1);
    html += F("'><b>");
    html += String(i + 1);
    html += F("</b> ");
    html += (radioPresetCache && radioPresetCache[i].url[0]) ?
        htmlEscape(String(radioPresetCache[i].name)) : String("Empty");
    html += F("</button>");
  }
  html += F("</div>");

  html += F("<section id='radio' class='panel'><h2>Add radio</h2>");
  html += F("<form method='POST' action='/radio/pick'><div class='row'><div><label for='slot_pick'>Preset</label><input id='slot_pick' name='slot' type='number' required min='1' max='99' value='");
  html += String(nextSlot);
  html += F("'></div><div><label for='cat'>Theme</label><select id='cat'><option value=''>All</option><option>News</option><option>Talk</option><option>General</option><option>Culture</option><option>Music</option><option>Pop</option><option>Rock</option><option>Jazz</option><option>Classical</option><option>Electro</option><option>Ambient</option><option>Eclectic</option></select></div></div>");
  html += F("<label for='search'>Search</label><input id='search' placeholder='Name, theme, country'><label for='catalog'>Local catalog</label><select id='catalog' name='catalog' size='9'>");
  appendCatalogOptions(html);
  html += F("</select><button type='submit'>Put selected radio in preset</button></form>");
  html += F("<form method='POST' action='/radio/save'><h2 style='margin-top:18px'>Manual radio</h2><div class='row'><div><label for='slot_manual'>Preset</label><input id='slot_manual' name='slot' type='number' required min='1' max='99' value='");
  html += String(nextSlot);
  html += F("'></div><div><label for='radio_name'>Name</label><input id='radio_name' name='name' maxlength='47'></div></div><label for='radio_url'>Stream URL</label><input id='radio_url' name='url' maxlength='191' placeholder='https://...'><button type='submit'>Save manual radio</button></form>");
  html += F("</section>");

  html += F("<section class='panel wide'><h2>Current presets</h2>");
  bool hasPreset = false;
  for (int i = 0; i < presetCount; i++) {
    if (radioPresetCache[i].url[0] != '\0') {
      hasPreset = true;
      break;
    }
  }
  if (!hasPreset) {
    html += F("<p class='muted'>No preset yet.</p>");
  } else {
    html += F("<table><thead><tr><th class='slot'>#</th><th>Radio</th><th class='actions'></th></tr></thead><tbody>");
    for (int i = 0; i < presetCount; i++) {
      if (radioPresetCache[i].url[0] == '\0') continue;
      html += F("<tr><td class='slot'>");
      html += String(i + 1);
      html += F("</td><td><strong>");
      html += htmlEscape(String(radioPresetCache[i].name));
      html += F("</strong><div class='url'>");
      html += htmlEscape(String(radioPresetCache[i].url));
      html += F("</div></td><td class='actions'><form method='POST' action='/radio/clear'><input type='hidden' name='slot' value='");
      html += String(i + 1);
      html += F("'><button class='small danger' type='submit'>Clear</button></form></td></tr>");
    }
    html += F("</tbody></table>");
  }
  html += F("<form method='POST' action='/radio/defaults'><button class='ghost' type='submit'>Restore default presets</button></form>");
  html += F("</section>");
}

#if ENABLE_MUSE_NETWORK_AUDIO
void serveRadioPresets()
{
  String html;
  if (!html.reserve(18000) || !radioPresetCache) {
    captiveServer.send(503, "text/plain", "Preset storage unavailable");
    return;
  }
  appendRadioSettings(html);
  captiveServer.send(200, "text/html; charset=utf-8", html);
}
#endif

static String captivePortalPage()
{
  bool wifiOnly = false;
#if ENABLE_MUSE_NETWORK_AUDIO
  wifiOnly = captiveServer.client().remoteIP() == IPAddress(127, 0, 0, 1);
#endif
  if (!wifiOnly) {
    ensureLocalRadioData();
    reloadRadioPresetCache();
  }
  String html;
  html.reserve(22000);
  html += F("<!doctype html><html><head><meta charset='utf-8'>");
  html += F("<meta name='viewport' content='width=device-width,initial-scale=1'>");
  html += F("<title>Muse Radio Settings</title>");
  html += F("<style>");
  html += F(":root{color-scheme:light;}body{margin:0;font-family:Arial,sans-serif;background:#eef2f7;color:#172033;}main{max-width:980px;margin:0 auto;padding:22px 14px 40px;}h1{font-size:30px;margin:0 0 4px;}h2{font-size:20px;margin:0 0 14px}.lead{margin:0 0 18px;color:#475569}.grid{display:grid;grid-template-columns:1fr;gap:14px}.panel{background:#fff;border:1px solid #d8dee8;border-radius:8px;padding:16px;box-shadow:0 1px 2px #0001}label{display:block;margin:12px 0 5px;font-weight:700;color:#263244}select,input,button{box-sizing:border-box;font-size:16px;border-radius:7px;padding:10px}select,input{width:100%;border:1px solid #aeb8c6;background:#fff;color:#111827}button{border:0;background:#166534;color:white;font-weight:700;cursor:pointer}.ghost{background:#e2e8f0;color:#172033}.danger{background:#b42318}.small{font-size:13px;padding:7px 9px;margin:0}.row{display:flex;gap:8px;align-items:end}.row>*{flex:1}.muted{color:#64748b;font-size:13px}.notice{background:#d1fae5;color:#064e3b;border:1px solid #86efac;border-radius:8px;padding:10px;margin:12px 0}table{width:100%;border-collapse:collapse;font-size:14px}td,th{border-bottom:1px solid #e2e8f0;padding:8px;text-align:left;vertical-align:top}.slot{width:42px;color:#475569}.url{color:#64748b;font-size:12px;word-break:break-all}.actions{width:84px}.restart{margin-top:14px;width:100%;background:#0f172a}.tabs{display:flex;gap:8px;margin:16px 0}.tabs a{flex:1;text-align:center;text-decoration:none;background:#dbeafe;color:#1e3a8a;border-radius:8px;padding:10px;font-weight:700}@media(min-width:760px){.grid{grid-template-columns:1fr 1fr}.wide{grid-column:1/-1}}");
  html += F(".pass{display:flex;align-items:center;gap:6px}.pass input{min-width:0}.pass button{display:grid;place-items:center;min-width:44px;min-height:44px}.pass button[aria-pressed=false] .slash{display:none}.quickSlots{display:flex;flex-wrap:wrap;gap:8px}.quickSlots button{flex:1;overflow-wrap:anywhere}.slotKey[aria-pressed=true]{outline:3px solid #65b7ff}</style></head><body><main>");
  if (wifiOnly) html += F("<h1>Wi-Fi</h1><p class='lead'>Manage networks here. To edit stations, open System &rarr; Radio Settings.</p>");
  else html += F("<h1>Muse Radio Settings</h1><p class='lead'>Manage Wi-Fi networks and the local radio presets stored on the Muse.</p>");
  appendPortalMessage(html);
  if (wifiFailText[0]) {
    html += F("<div class='notice' style='background:#fee2e2;color:#7f1d1d;border-color:#fca5a5'>Not connected at start-up: ");
    html += htmlEscape(String(wifiFailText));
    html += F("</div>");
  }
  if (!wifiOnly) html += F("<div class='tabs'><a href='#wifi'>Wi-Fi</a><a href='#radio'>Radio presets</a></div>");
  html += wifiOnly ? F("<div>") : F("<div class='grid'>");

  html += F("<section id='wifi' class='panel'><h2>Wi-Fi networks</h2>");
  html += F("<form method='POST' action='/wifi/save'><label for='ssid'>Scanned network</label><select id='ssid' name='ssid'>");
  if (captiveScanCount <= 0) {
    html += F("<option value=''>No scanned network - type SSID below</option>");
  } else {
    for (int i = 0; i < captiveScanCount; i++) {
      String ssidName = WiFi.SSID(i);
      if (!ssidName.length()) continue;
      String escaped = htmlEscape(ssidName);
      html += F("<option value='");
      html += escaped;
      html += F("'>");
      html += escaped;
      html += F(" (");
      html += String(WiFi.RSSI(i));
      html += F(" dBm");
      if (WiFi.encryptionType(i) == WIFI_AUTH_OPEN) html += F(", open");
      html += F(")</option>");
    }
  }
  html += F("</select><label for='ssid_manual'>Manual SSID / hidden network</label><input id='ssid_manual' name='ssid_manual' maxlength='32' placeholder='Type SSID here if scan is empty or incomplete'>");
  html += F("<label for='pwd'>Password</label><div class='pass'><input id='pwd' name='pwd' maxlength='64' type='password' autocomplete='current-password'>"
            "<button id='showPwd' type='button' class='ghost' aria-controls='pwd' aria-label='Show password' aria-pressed='false' title='Show password'>"
            "<svg aria-hidden='true' width='22' height='22' viewBox='0 0 24 24' fill='none' stroke='currentColor' stroke-width='2' stroke-linecap='round'>"
            "<path d='M2 12Q12 -3 22 12Q12 27 2 12Z'/><circle cx='12' cy='12' r='3'/><path class='slash' d='M3 3L21 21'/></svg></button></div>"
            "<script>(()=>{const b=document.getElementById('showPwd'),p=document.getElementById('pwd');function show(on){p.type=on?'text':'password';b.setAttribute('aria-pressed',String(on));b.title=on?'Hide password':'Show password';b.setAttribute('aria-label',b.title)}b.onclick=()=>show(p.type==='password');p.form.addEventListener('submit',()=>show(false));document.addEventListener('visibilitychange',()=>{if(document.hidden)show(false)})})()</script>");
  html += F("<div class='row'><button type='submit'>Save network</button><a href='/rescan'><button class='ghost' type='button'>Scan again</button></a></div></form>");

  WifiCred wifiList[WIFI_MAX_NETWORKS];
  int wifiCount = loadWifiList(wifiList, WIFI_MAX_NETWORKS);
  html += F("<h2 style='margin-top:18px'>Saved networks</h2>");
  if (wifiCount == 0) {
    html += F("<p class='muted'>No saved network yet.</p>");
  } else {
    html += F("<table><tbody>");
    for (int i = 0; i < wifiCount; i++) {
      html += F("<tr><td>");
      html += htmlEscape(String(wifiList[i].ssid));
      html += F("</td><td class='actions'><form method='POST' action='/wifi/forget'><input type='hidden' name='idx' value='");
      html += String(i);
      html += F("'><button class='small danger' type='submit'>Forget</button></form></td></tr>");
    }
    html += F("</tbody></table>");
  }
  html += F("</section>");

  if (!wifiOnly) appendRadioSettings(html);
  html += F("</div>");
  html += F("<form method='POST' action='/restart'><button class='restart' type='submit'>Restart radio</button></form>");
  if (!wifiOnly) html += F("<script>document.querySelectorAll('.slotKey').forEach(b=>b.onclick=()=>{document.getElementById('slot_pick').value=document.getElementById('slot_manual').value=b.dataset.slot;document.querySelectorAll('.slotKey').forEach(k=>k.setAttribute('aria-pressed',String(b===k)))});function f(){const q=document.getElementById('search').value.toLowerCase(),c=document.getElementById('cat').value;for(const o of document.getElementById('catalog').options){const t=o.text.toLowerCase();o.hidden=(c&&o.dataset.cat!==c)||(q&&!t.includes(q));}}document.getElementById('search').oninput=f;document.getElementById('cat').onchange=f;</script>");
  html += F("</main></body></html>");
  return html;
}

static void captiveHandleRoot()
{
  captiveServer.sendHeader("Cache-Control", "no-store");
  captiveServer.send(200, "text/html", captivePortalPage());
}

static void captiveHandleRescan()
{
  WiFi.scanDelete();
  captiveScanCount = WiFi.scanNetworks(false, true);
  captiveServer.sendHeader("Location", "/setup", true);
  captiveServer.send(302, "text/plain", "");
}

static void portalRedirect(const char *tag)
{
  const bool radioChange = !strcmp(tag, "radio") || !strcmp(tag, "clear") || !strcmp(tag, "defaults");
  if (radioChange) {
    MS = maxStation() - 1;
    if (captiveServer.arg("panel") == "system") {
      captiveServer.send(200, "text/plain", "Saved");
      return;
    }
  }
  String location = "/setup";
  if (tag && tag[0]) {
    location += "?saved=";
    location += tag;
  }
  captiveServer.sendHeader("Location", location, true);
  captiveServer.send(303, "text/plain", "");
}

static void captiveHandleSave()
{
  String selectedSsid = captiveServer.arg("ssid");
  String manualSsid = captiveServer.arg("ssid_manual");
  String password = captiveServer.arg("pwd");
  selectedSsid.trim();
  manualSsid.trim();

  String finalSsid = manualSsid.length() ? manualSsid : selectedSsid;
  if (!finalSsid.length() || finalSsid.length() > 32 || password.length() > 64) {
    captiveServer.send(400, "text/html", F("<!doctype html><meta name='viewport' content='width=device-width,initial-scale=1'><body><h1>Invalid WiFi data</h1><p>SSID must be 1-32 chars and password 0-64 chars.</p><a href='/'>Back</a></body>"));
    return;
  }

  if (!saveWifiCredential(finalSsid.c_str(), password.c_str())) {
    captiveServer.send(507, "text/html", F("<!doctype html><meta name='viewport' content='width=device-width,initial-scale=1'><body><h1>WiFi not saved</h1><p>Storage failed or the 10-network limit was reached. Forget one network and retry.</p><a href='/'>Back</a></body>"));
    return;
  }
  printf("Portal WiFi saved ssid=%s\n", finalSsid.c_str());
  captiveServer.send(200, "text/html", F("<!doctype html><meta name='viewport' content='width=device-width,initial-scale=1'><body><h1>WiFi saved</h1><p>The radio will restart and connect automatically.</p></body>"));
  captiveRestartPending = true;
  captiveRestartAtMs = millis() + 1500;
}

static void captiveHandleWifiForget()
{
  int idx = captiveServer.arg("idx").toInt();
  WifiCred list[WIFI_MAX_NETWORKS];
  int count = loadWifiList(list, WIFI_MAX_NETWORKS);
  if (!removeWifiByIndex(list, count, idx) || !saveWifiList(list, count)) {
    captiveServer.send(500, "text/html", F("<!doctype html><meta name='viewport' content='width=device-width,initial-scale=1'><body><h1>Network not forgotten</h1><a href='/'>Back</a></body>"));
    return;
  }
  portalRedirect("forget");
}

static void captiveHandleRadioManual()
{
  int slot = captiveServer.arg("slot").toInt() - 1;
  String name = captiveServer.arg("name");
  String url = captiveServer.arg("url");
  if (!setStationPreset(slot, name, url)) {
    captiveServer.send(400, "text/html", F("<!doctype html><meta name='viewport' content='width=device-width,initial-scale=1'><body><h1>Invalid radio</h1><p>Use a name and an http/https stream URL shorter than 191 chars.</p><a href='/'>Back</a></body>"));
    return;
  }
  portalRedirect("radio");
}

static void captiveHandleRadioPick()
{
  int slot = captiveServer.arg("slot").toInt() - 1;
  String selected = captiveServer.arg("catalog");
  int sep = selected.indexOf('|');
  if (sep <= 0) {
    captiveServer.send(400, "text/html", F("<!doctype html><meta name='viewport' content='width=device-width,initial-scale=1'><body><h1>No radio selected</h1><a href='/'>Back</a></body>"));
    return;
  }
  String name = selected.substring(0, sep);
  String url = selected.substring(sep + 1);
  if (!setStationPreset(slot, name, url)) {
    captiveServer.send(400, "text/html", F("<!doctype html><meta name='viewport' content='width=device-width,initial-scale=1'><body><h1>Cannot save radio</h1><a href='/'>Back</a></body>"));
    return;
  }
  portalRedirect("radio");
}

static void captiveHandleRadioClear()
{
  int slot = captiveServer.arg("slot").toInt() - 1;
  if (!clearStationPreset(slot)) {
    captiveServer.send(400, "text/html", F("<!doctype html><meta name='viewport' content='width=device-width,initial-scale=1'><body><h1>Cannot clear preset</h1><a href='/'>Back</a></body>"));
    return;
  }
  portalRedirect("clear");
}

static void captiveHandleRadioDefaults()
{
  if (!writeDefaultPresets() || !reloadRadioPresetCache()) {
    captiveServer.send(500, "text/html", F("<!doctype html><meta name='viewport' content='width=device-width,initial-scale=1'><body><h1>Cannot restore presets</h1><a href='/'>Back</a></body>"));
    return;
  }
  portalRedirect("defaults");
}

static void captiveHandleRestart()
{
  captiveRestartPending = true;
  captiveRestartAtMs = millis() + 250;
  captiveServer.send(200, "text/html", F("<!doctype html><meta name='viewport' content='width=device-width,initial-scale=1'><body><h1>Restarting</h1><p>The radio will reboot now.</p></body>"));
}

static void captiveHandleNotFound()
{
  if (captivePortalApReady) {
    captiveServer.sendHeader("Location", CAPTIVE_PORTAL_URL, true);
    captiveServer.send(302, "text/plain", "");
  } else {
    captiveServer.send(404, "text/plain", "Page not found");
  }
}

static void registerSetupRoutes()
{
  static bool registered = false;
  if (registered) return;
  registered = true;
  captiveServer.on("/", HTTP_GET, [] {
#if ENABLE_MUSE_NETWORK_AUDIO
    if (!captivePortalApReady) return museSystemWebPage();
#endif
    captiveHandleRoot();
  });
  const auto route = [](const char* path, HTTPMethod method, void (*handler)()) {
    captiveServer.on(path, method, [handler] {
      if (captivePortalApReady || captiveServer.client().remoteIP() == IPAddress(127, 0, 0, 1)) handler();
      else captiveServer.send(404, "text/plain", "Page not found");
    });
  };
  route("/setup", HTTP_GET, captiveHandleRoot);
  route("/rescan", HTTP_GET, captiveHandleRescan);
  route("/wifi/save", HTTP_POST, captiveHandleSave);
  route("/wifi/forget", HTTP_POST, captiveHandleWifiForget);
  route("/save", HTTP_POST, captiveHandleSave);
  const auto presetRoute = [](const char *path, void (*handler)()) {
    captiveServer.on(path, HTTP_POST, [handler] {
      if (captivePortalApReady) return handler();
#if ENABLE_MUSE_NETWORK_AUDIO
      if (museAllowPresetChange()) handler();
#else
      captiveServer.send(404, "text/plain", "Page not found");
#endif
    });
  };
  presetRoute("/radio/save", captiveHandleRadioManual);
  presetRoute("/radio/pick", captiveHandleRadioPick);
  presetRoute("/radio/clear", captiveHandleRadioClear);
  presetRoute("/radio/defaults", captiveHandleRadioDefaults);
  route("/restart", HTTP_POST, captiveHandleRestart);
  route("/generate_204", HTTP_GET, captiveHandleRoot);
  route("/hotspot-detect.html", HTTP_GET, captiveHandleRoot);
  route("/connecttest.txt", HTTP_GET, captiveHandleRoot);
  route("/ncsi.txt", HTTP_GET, captiveHandleRoot);
  route("/fwlink", HTTP_GET, captiveHandleRoot);
  captiveServer.onNotFound(captiveHandleNotFound);
}

static std::atomic<int> batteryPercent{-1};
static std::atomic<bool> batteryOnUsb{false};
static std::atomic<bool> statusBarDirty{true};
static std::atomic<bool> footerDirty{true};
static void drawPortalBattery();

static void drawCaptivePortalScreen()
{
  wakeTftBacklight();
  tft.setRotation(1);
#if MUSE_LVGL
  const auto payload=captiveWifiQrPayload();
  MusePanel::portal(captiveApName.c_str(),CAPTIVE_AP_PASSWORD,wifiFailText,
                    captiveReturnToRadioEnabled,batteryPercent.load(),batteryOnUsb.load(),payload.c_str());
#else
  tft.setTextSize(1);
  tft.setTextPadding(0);
  MuseWifi::View<TFT_eSPI> view{tft};
  view.start(captiveApName.c_str(),CAPTIVE_AP_PASSWORD,wifiFailText,captiveReturnToRadioEnabled);
  drawPortalBattery();
  QRCode code;
  const String payload=captiveWifiQrPayload();
  uint8_t bits[qrcode_getBufferSize(4)];
  qrcode_initText(&code,bits,4,0,payload.c_str());
  for (int y=0;y<code.size;y++)
    for(int x=0;x<code.size;x++)
      if(qrcode_getModule(&code,x,y)) tft.fillRect(21+3*x,45+3*y,3,3,TFT_BLACK);
#endif
}

static void drawWifiPage(bool reveal) {
  if (!wifiSetup.active()) { drawCaptivePortalScreen(); return; }
#if MUSE_LVGL
  MusePanel::manual(wifiSetup,reveal);
#else
  // Release the full-screen buffer before station playback starts.
  TFT_eSprite frame(&tft);
  if (psramFound() && frame.createSprite(320,240)) {
    MuseWifi::View<TFT_eSprite> view{frame};
    view.manual(wifiSetup,reveal);
    frame.pushSprite(0,0);
    frame.fillSprite(0); // discard transient password pixels before freeing
    frame.deleteSprite();
  } else {
    MuseWifi::View<TFT_eSPI> view{tft};
    view.manual(wifiSetup,reveal);
  }
#endif
}

static void drawWifiHint(unsigned frame) {
#if MUSE_LVGL
  if(!wifiSetup.active())MusePanel::portal(nullptr,nullptr,nullptr,false,0,false,nullptr,frame+1);
#else
  const bool welcome=!wifiSetup.active();
  if (!welcome && wifiSetup.page!=MuseWifi::Page::List) return;
  TFT_eSprite hint(&tft);
  if (!hint.createSprite(48,54)) return; // the words remain even without animation
  MuseWifi::View<TFT_eSprite> view{hint};
  view.motion(welcome,frame);
  hint.pushSprite(welcome?257:253,welcome?63:32);
  hint.deleteSprite();
#endif
}

static void startWifiCaptivePortal()
{
#if ENABLE_MUSE_NETWORK_AUDIO
  museSystemWebStop();
#endif
  captivePortalApReady = false;
  captivePortalApFailed = false;
  setLocalUiDisplayOverride(LOCAL_UI_CAPTIVE_PORTAL, true);
  backlightOn();
  forceTftPowerOn();
  tft.init();
  ensureLocalRadioData();
  WiFi.persistent(false);
  WiFi.disconnect(true, false);
  WiFi.mode(WIFI_OFF);
  delay(250);
  WiFi.mode(WIFI_AP_STA);
  esp_wifi_set_ps(WIFI_PS_NONE);
  delay(400);

  String mac = WiFi.macAddress();
  mac.replace(":", "");
  if (mac.length() < 4) mac = "0000";
  captiveApName = "MuseRadio-" + mac.substring(mac.length() - 4);
  captiveRestartPending = false;
  captiveRestartAtMs = 0;
  wifiSetup.welcome();

  WiFi.softAPdisconnect(true);
  delay(100);
  WiFi.mode(WIFI_AP_STA);
  delay(100);
  WiFi.softAPConfig(captivePortalIP, captivePortalIP, IPAddress(255, 255, 255, 0));
  bool apStarted = WiFi.softAP(captiveApName.c_str(), CAPTIVE_AP_PASSWORD, 6, false, 4);
  if (!apStarted) {
    debugPrintf("Captive portal AP_STA start failed, retrying AP-only heap=%u internal=%u psram=%u\n",
                ESP.getFreeHeap(),
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    WiFi.mode(WIFI_OFF);
    delay(300);
    WiFi.mode(WIFI_AP);
    delay(300);
    WiFi.softAPdisconnect(true);
    delay(100);
    WiFi.softAPConfig(captivePortalIP, captivePortalIP, IPAddress(255, 255, 255, 0));
    apStarted = WiFi.softAP(captiveApName.c_str(), CAPTIVE_AP_PASSWORD, 6, false, 4);
    if (apStarted) {
      WiFi.mode(WIFI_AP_STA);
      esp_wifi_set_ps(WIFI_PS_NONE);
      delay(200);
    }
  }
  if (apStarted) {
    drawCaptivePortalScreen();
    captiveDns.start(CAPTIVE_DNS_PORT, "*", captivePortalIP);
    registerSetupRoutes();
    captiveServer.begin();
    debugPrintf("Captive portal started: %s\n", CAPTIVE_PORTAL_URL);
  } else {
    // The local path still works if no software access point can be created.
    WiFi.mode(WIFI_STA);
    wifiSetup.page=MuseWifi::Page::Scanning;
    wifiSetup.lastInput=millis();
    drawWifiPage(false);
  }
  captivePortalApReady=true;
  captiveScanCount=0;
  WiFi.scanNetworks(true,true);
  bool scanning=true;
  uint32_t lastPortalClientMs = millis();
  // Retry saved networks asynchronously when the startup portal is idle.
  // Only in the portal that opened because the boot join failed; not in the
  // one opened from the settings menu. Static: the menu path runs on loop()'s stack.
  static WifiCred savedWifi[WIFI_MAX_NETWORKS];
  int savedWifiCount = captiveReturnToRadioEnabled ? 0 : loadWifiList(savedWifi, WIFI_MAX_NETWORKS);
  unsigned nextSaved=0;
  bool joining=false;
  uint32_t lastSavedScanMs = millis();
  MuseWifi::Edge buttons;
  int64_t dial=staEncoder.getCount();
  uint32_t joinAt=0, hintStarted=millis(), hintAt=0;
  unsigned phase=0;
  bool revealed=false;
  bool starting=false;
  while (true) {
    if (apStarted) {
      captiveDns.processNextRequest();
      captiveServer.handleClient();
    }
    debugAdcButtonsTick();
    debugLogService();
    bool usbJoining=false;
#if ENABLE_MUSE_NETWORK_AUDIO && ENABLE_USB_DEBUG_CDC
    // Settings runs on loop() itself. The startup portal has its own task.
    if (captiveReturnToRadioEnabled) museImprovService();
    usbJoining=museImprovJoining();
#endif
    const auto now=millis();
    if (scanning && WiFi.scanComplete()!=WIFI_SCAN_RUNNING) {
      captiveScanCount=WiFi.scanComplete();
      scanning=false;
    }
    if (!captiveRestartPending) {
      using namespace MuseWifi;
      const auto previous=wifiSetup.page;
      const auto current=staEncoder.getCount();
      const int movement=int((current-dial)/2);
      dial+=2*movement;
      const int key=buttons.poll(!gpio_get_level(CLICK2)?int(Dial):readAdcButtonIndex(nullptr,nullptr),now);
      bool dirty=false;
      if (usbJoining || wifiSetup.expired(now)) {
        if (previous==Page::Joining) wifiJoinReport.finish();
        if (!usbJoining && previous==Page::Joining) WiFi.disconnect(false,false);
        wifiSetup.welcome();
        starting=false;
      } else {
        const auto action=wifiSetup.input(key,movement,now);
        dirty=wifiSetup.active() && (key!=Released || movement);
        if (action==Action::Exit && captiveReturnToRadioEnabled) {
          captiveRestartPending=true;
          captiveRestartAtMs=now+250;
        } else if (action==Action::Scan) {
          if (joining) { WiFi.disconnect(false,false); joining=false; }
          if (!scanning && (previous==Page::List || WiFi.scanComplete()<0)) {
            captiveScanCount=0;
            WiFi.scanNetworks(true,true);
            scanning=true;
          }
        } else if (action==Action::Connect) {
          // Forget no credentials. Wait for the previous association to clear.
          WiFi.disconnect(false,false);
          starting=true;
          joinAt=now;
        } else if (action==Action::Cancel) {
          wifiJoinReport.finish();
          starting=false;
          WiFi.disconnect(false,false);
        }
        if (wifiSetup.page==Page::Scanning && !scanning) {
          for (int j=0;j<captiveScanCount && wifiSetup.count<Setup::maxNetworks;j++)
            wifiSetup.add(WiFi.SSID(j).c_str(),WiFi.encryptionType(j)==WIFI_AUTH_OPEN);
          wifiSetup.scanned();
        }
        if (wifiSetup.page==Page::Joining) {
          if (starting && now-joinAt>=200 && WiFi.status()!=WL_CONNECTED) {
            wifiJoinReport.start();
            WiFi.begin(wifiSetup.ssid,wifiSetup.password);
            starting=false;
          } else if (!starting && WiFi.status()==WL_CONNECTED &&
                     WiFi.localIP()!=IPAddress() && WiFi.SSID()==wifiSetup.ssid) {
            wifiJoinReport.finish();
            if (saveWifiCredential(wifiSetup.ssid,wifiSetup.password)) {
              wifiSetup.saved();
              captiveRestartPending=true;
              captiveRestartAtMs=now+1800;
            } else {
              WiFi.disconnect(false,false);
              wifiSetup.failed("Not saved. Check network limit.");
            }
          } else if (now-joinAt>=18000) {
            MuseJoin::format(manualWifiError,sizeof manualWifiError,wifiJoinReport.finish());
            WiFi.disconnect(false,false);
            starting=false;
            wifiSetup.failed(manualWifiError);
          }
        }
      }
      if (!apStarted && !wifiSetup.active() && !usbJoining) {
        wifiSetup.page=Page::List;
        wifiSetup.lastInput=now;
      }
      const bool reveal=wifiSetup.page==Page::Password && !gpio_get_level(CLICK1);
      if (dirty || previous!=wifiSetup.page || reveal!=revealed) {
        revealed=reveal;
        drawWifiPage(reveal);
        if (previous!=wifiSetup.page) { hintStarted=now;phase=0; }
        hintAt=now;
      }
      if ((!wifiSetup.active() || wifiSetup.page==Page::List) &&
          (dirty || previous!=wifiSetup.page || (now-hintStarted<12000 && now-hintAt>=230))) {
        drawWifiHint(phase++);
        hintAt=now;
      }
      if (wifiSetup.active() || usbJoining || WiFi.softAPgetStationNum()>0) lastPortalClientMs=now;
      if (captiveReturnToRadioEnabled && now-lastPortalClientMs>=CAPTIVE_IDLE_RETURN_MS) {
        captiveRestartPending=true;
        captiveRestartAtMs=now+250;
      }
    }
    if (savedWifiCount > 0 && !captiveRestartPending && !wifiSetup.active() && !usbJoining && !scanning) {
      const auto now=millis();
      if (WiFi.softAPgetStationNum()) {
        lastSavedScanMs=now; // never interrupt an active setup
      } else if (WiFi.status()==WL_CONNECTED && WiFi.localIP()!=IPAddress()) {
        captiveDns.stop();
        captiveServer.stop();
        WiFi.softAPdisconnect(false);
        WiFi.mode(WIFI_STA);
        captivePortalApReady=false;
        setLocalUiDisplayOverride(LOCAL_UI_CAPTIVE_PORTAL,false);
        wifiFailText[0]=0;
        portalJoined=true;
        return;
      } else if (!joining && now-lastSavedScanMs>=30000) {
        const auto& net=savedWifi[nextSaved++ % savedWifiCount];
        WiFi.begin(net.ssid,net.pwd);
        lastSavedScanMs=now;
        joining=true;
      } else if (joining && now-lastSavedScanMs>15000) {
        WiFi.disconnect(false,false);
        joining=false;
      }
    }
    if (captiveRestartPending && (int32_t)(millis() - captiveRestartAtMs) >= 0) {
      wifiSetup.wipe();
      drawRestartingScreen();
      delay(1000);
      esp_restart();
    }
    delay(10);
  }
}

static void captivePortalTask(void*)
{
  captivePortalTaskActive = true;
  startWifiCaptivePortal();
  captivePortalTaskActive = false;
  captivePortalTaskH = nullptr;
  vTaskDelete(nullptr);
}

static void startWifiCaptivePortalBackground()
{
  if (captivePortalTaskH || captivePortalTaskActive) return;
  captiveReturnToRadioEnabled = false;
  captivePortalApReady = false;
  captivePortalApFailed = false;
  const BaseType_t rc = xTaskCreatePinnedToCore(captivePortalTask, "wifi_portal", 12288,
                                                nullptr, 2, &captivePortalTaskH, 1);
  if (rc != pdPASS) {
    captivePortalTaskH = nullptr;
    debugPrintf("Captive portal task create failed rc=%ld\n", (long)rc);
  }
}

static void waitCaptivePortalStartup(uint32_t timeoutMs)
{
  const uint32_t startMs = millis();
  while (!captivePortalApReady && !captivePortalApFailed &&
         (int32_t)(millis() - startMs) < (int32_t)timeoutMs) {
    debugLogService();
    delay(20);
  }
  if (captivePortalApReady) {
    debugPrintf("Captive portal AP ready; continuing remaining services\n");
  } else if (captivePortalApFailed) {
    debugPrintf("Captive portal AP failed before remaining services\n");
  } else {
    debugPrintf("Captive portal AP startup wait timed out; continuing remaining services\n");
  }
}

////////////////////////////////////////////////////////////////////////////////////////
// to change the volume
////////////////////////////////////////////////////////////////////////////////////////
#if ENABLE_MUSE_LMS
static std::atomic<uint8_t> appliedVolume{0};
uint8_t museOutputVolume() { return appliedVolume.load(); }
static MuseVolume::ReceiverLevel receiverLevel;
// Only settled, audible LMS levels may replace the saved fallback.
static std::atomic<int> lmsLevel{0};
static MuseVolume::LmsLevel lmsGain;
static bool lmsGainActive = false;
static std::mutex lmsGainMutex;   // SlimProto and status callbacks vs. front panel
static std::atomic<bool> receiverHasLevel{false};
#endif

void refreshVolume(void)
{
#if ENABLE_MUSE_NETWORK_AUDIO
  museEqualizerSetVolume(MuseVolume::loudnessPercent(vol));
#endif
  const int overrideGain=alarmGain.load();
  const int outputVolume=overrideGain<0 ? vol : overrideGain;
  if (gpio_get_level(JACK_DETECT) == 1)
  {
    MuseSpeaker::power(outputVolume!=0);
  }
  ES8388vol_Set(outputVolume);
#if ENABLE_MUSE_LMS
  appliedVolume.store(vol);
#endif
#if ENABLE_USB_AUDIO
#if !ENABLE_MUSE_LMS
  if (audioModeAllows(AudioMode::UsbAudio) && !usbAudioVolumeUpdateFromHost)
  {
    usbAudioSetLocalVolume((uint8_t)vol, (uint8_t)maxVol);
    usbAudioSetLocalMute(muteON || vol == 0);
  }
#endif
#endif
  if (audioModeAllows(AudioMode::Spotify))
  {
    spotifyConnectSetLocalVolume((uint8_t)vol, (uint8_t)maxVol);
  }
  if (audioModeAllows(AudioMode::AirPlay) && !airPlayVolumeUpdateFromRemote)
  {
    airPlaySetLocalVolume((uint8_t)vol, (uint8_t)maxVol);
  }
}

static void initAudioHardware()
{
  static bool initialized = false;
  if (initialized) return;
  initialized = true;

  Wire.setPins(SDA, SCL);
  Wire.begin();
  const uint8_t codecStatus = ES8388_Init();
  if (codecStatus == 0) printf("Codec init OK\n"); else printf("Codec init failed\n");

  Audio::audio_info_callback = audioEvent;
  audio.setPinout(I2S_BCLK, I2S_LRC, I2S_DOUT, I2S_MCLK, I2S_DIN);
  // The ES8388 controls loudness. Keep the software playback gain unchanged.
  audio.setVolumeSteps(MuseVolume::oldMaximum + 1);
  audio.setVolume(MuseVolume::oldMaximum);

  if (gpio_get_level(JACK_DETECT) == 0)
  {
    printf("Jack ON\n");
    MuseSpeaker::power(false);
    ES8388_Write_Reg(29, 0x00);
    ES8388_Write_Reg(28, 0x04);
    ES8388_Write_Reg(4, 0x0C);
    jackON = true;
    refreshVolume();
  }
  else
  {
    printf("Jack OFF\n");
    // Enable only after the output route is known.
    ES8388_Write_Reg(29, 0x20);
    ES8388_Write_Reg(28, 0x14);
    ES8388_Write_Reg(4, 0x30);
    jackON = false;
    refreshVolume();
  }
}

static String spotifyMetadataLine(const char* text, uint8_t wantedLine)
{
  if (!text) return "";

  const char* lineStart = text;
  uint8_t currentLine = 0;
  for (const char* p = text; ; ++p)
  {
    if (*p == '\n' || *p == '\0')
    {
      if (currentLine == wantedLine)
      {
        String out;
        out.reserve((uint16_t)(p - lineStart + 1));
        for (const char* q = lineStart; q < p; ++q)
        {
          out += *q;
        }
        out.trim();
        return out;
      }

      if (*p == '\0') break;
      currentLine++;
      lineStart = p + 1;
    }
  }

  return "";
}

static void requestSpotifyCover(const String& url);
static void scheduleSpotifyCover(const String& url);

static void updateSpotifyTrackMetadata(const char* text)
{
  String previousCoverUrl = spotifyTrackCoverUrl;
  spotifyTrackTitle = spotifyMetadataLine(text, 0);
  spotifyTrackArtist = spotifyMetadataLine(text, 1);
  spotifyTrackCoverUrl = spotifyMetadataLine(text, 2);
  Serial.printf("[spotify] cover metadata: %s\n",
                spotifyTrackCoverUrl.length() > 0 ? spotifyTrackCoverUrl.c_str() : "(none)");
  if (spotifyTrackCoverUrl != previousCoverUrl)
  {
    scheduleSpotifyCover(spotifyTrackCoverUrl);
  }
}

static void clearSpotifyTrackMetadata()
{
  spotifyTrackTitle = "";
  spotifyTrackArtist = "";
  spotifyTrackCoverUrl = "";
#if ENABLE_SPOTIFY_CONNECT
  spotifyCoverPendingUrl = "";
  spotifyCoverRequestDueMs = 0;
  requestSpotifyCover("");
#endif
}

#if ENABLE_SPOTIFY_CONNECT
static bool downloadSpotifyCoverJpeg(const char* url, uint8_t** outData, size_t* outLen)
{
  *outData = nullptr;
  *outLen = 0;

  if (!url || !url[0] || WiFi.status() != WL_CONNECTED) return false;

  String requestUrl(url);
  if (requestUrl.startsWith("https://i.scdn.co/"))
  {
    requestUrl.replace("https://", "http://");
  }
  requestUrl.replace("00001e02", "00004851");
  requestUrl.replace("0000b273", "00004851");
  requestUrl.replace("000082c1", "00004851");
  Serial.printf("[spotify] cover request: %s\n", requestUrl.c_str());

  WiFiClient client;

  HTTPClient http;
  http.setTimeout(8000);
  http.setReuse(false);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);

  if (!http.begin(client, requestUrl))
  {
    Serial.println("[spotify] cover http begin failed");
    return false;
  }

  const int httpCode = http.GET();
  Serial.printf("[spotify] cover http code=%d len=%d\n", httpCode, http.getSize());
  if (httpCode != HTTP_CODE_OK)
  {
    Serial.printf("[spotify] cover http code=%d\n", httpCode);
    http.end();
    return false;
  }

  const int contentLength = http.getSize();
  if (contentLength <= 0 || (size_t)contentLength > SPOTIFY_COVER_JPEG_MAX)
  {
    Serial.printf("[spotify] cover invalid size=%d\n", contentLength);
    http.end();
    return false;
  }

  uint8_t* data = (uint8_t*)heap_caps_malloc((size_t)contentLength, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!data)
  {
    data = (uint8_t*)malloc((size_t)contentLength);
  }
  if (!data)
  {
    Serial.println("[spotify] cover jpeg alloc failed");
    http.end();
    return false;
  }

  WiFiClient* stream = http.getStreamPtr();
  int totalRead = 0;
  uint32_t lastProgressMs = millis();

  while (totalRead < contentLength)
  {
    if ((int32_t)(millis() - lastProgressMs) > 10000)
    {
      Serial.println("[spotify] cover download timeout");
      free(data);
      http.end();
      return false;
    }

    int available = stream->available();
    if (available <= 0)
    {
      delay(5);
      continue;
    }

    int chunk = contentLength - totalRead;
    if (chunk > available) chunk = available;
    if (chunk > 1024) chunk = 1024;

    const int readNow = stream->readBytes(data + totalRead, chunk);
    if (readNow > 0)
    {
      totalRead += readNow;
      lastProgressMs = millis();
    }
    else
    {
      delay(5);
    }
  }

  http.end();
  *outData = data;
  *outLen = (size_t)totalRead;
  Serial.printf("[spotify] cover downloaded %u bytes\n", (unsigned)*outLen);
  return true;
}

#endif

// AirPlay, LMS and Sendspin also use this decoder.
#if ENABLE_SPOTIFY_CONNECT || ENABLE_MUSE_NETWORK_AUDIO
struct SpotifyJpegDecodeContext
{
  const uint8_t* data;
  size_t len;
  size_t pos;
  uint16_t* tempPixels;
  uint16_t tempWidth;
  uint16_t tempHeight;
};

static UINT spotifyJpegInput(JDEC* decoder, BYTE* buffer, UINT byteCount)
{
  SpotifyJpegDecodeContext* ctx = (SpotifyJpegDecodeContext*)decoder->device;
  if (!ctx) return 0;

  const size_t remaining = ctx->len - ctx->pos;
  UINT toRead = byteCount;
  if (toRead > remaining) toRead = (UINT)remaining;

  if (buffer && toRead > 0)
  {
    memcpy(buffer, ctx->data + ctx->pos, toRead);
  }
  ctx->pos += toRead;
  return toRead;
}

static UINT spotifyJpegOutput(JDEC* decoder, void* bitmap, JRECT* rect)
{
  SpotifyJpegDecodeContext* ctx = (SpotifyJpegDecodeContext*)decoder->device;
  if (!ctx || !bitmap || !rect) return 0;

  const uint16_t blockWidth = rect->right - rect->left + 1;
  const uint16_t blockHeight = rect->bottom - rect->top + 1;
  const uint8_t* src = (const uint8_t*)bitmap;

  for (uint16_t y = 0; y < blockHeight; y++)
  {
    const uint16_t dstY = rect->top + y;
    if (dstY >= ctx->tempHeight) continue;

    for (uint16_t x = 0; x < blockWidth; x++)
    {
      const uint16_t dstX = rect->left + x;
      if (dstX >= ctx->tempWidth) continue;

      const size_t srcIndex = ((size_t)y * blockWidth + x) * 3;
      const uint8_t r = src[srcIndex + 0];
      const uint8_t g = src[srcIndex + 1];
      const uint8_t b = src[srcIndex + 2];
      uint16_t color = ((uint16_t)(r & 0xF8) << 8) |
                       ((uint16_t)(g & 0xFC) << 3) |
                       (uint16_t)(b >> 3);
      color = (uint16_t)((color << 8) | (color >> 8));
      ctx->tempPixels[(size_t)dstY * ctx->tempWidth + dstX] = color;
    }
  }

  return 1;
}

static uint8_t spotifyJpegScaleFor(uint16_t width, uint16_t height)
{
  uint16_t maxDim = width > height ? width : height;
  uint8_t scale = 0;
  while (scale < 3 && ((maxDim + (1U << scale) - 1) >> scale) > 220U)
  {
    scale++;
  }
  return scale;
}

static bool decodeSpotifyCoverJpeg(const uint8_t* jpegData, size_t jpegLen, uint16_t* scaledPixels)
{
#if ENABLE_MUSE_LMS
  extern bool museDecodePicture(const uint8_t*,size_t,uint16_t*,unsigned);
  if (jpegLen<4 || !jpegData || !scaledPixels) return false;
  if (jpegData[0]!=0xff || jpegData[1]!=0xd8) {
    return museDecodePicture(jpegData,jpegLen,scaledPixels,PLAYBACK_ART_SIZE);
  }
#endif
  constexpr size_t WORK_POOL_SIZE = 8192;
#if ENABLE_MUSE_LMS
  void* workPool = heap_caps_malloc(WORK_POOL_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
  void* workPool = heap_caps_malloc(WORK_POOL_SIZE, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
#endif
  if (!workPool)
  {
    workPool = malloc(WORK_POOL_SIZE);
  }
  if (!workPool)
  {
    Serial.println("[spotify] cover work pool alloc failed");
    return false;
  }

  SpotifyJpegDecodeContext ctx = {};
  ctx.data = jpegData;
  ctx.len = jpegLen;

  JDEC decoder = {};
  JRESULT result = jd_prepare(&decoder, spotifyJpegInput, workPool, WORK_POOL_SIZE, &ctx);
  if (result != JDR_OK)
  {
    free(workPool);
#if ENABLE_MUSE_LMS
    return museDecodePicture(jpegData,jpegLen,scaledPixels,PLAYBACK_ART_SIZE);
#endif
    return false;
  }

  const uint8_t scale = spotifyJpegScaleFor(decoder.width, decoder.height);
  ctx.tempWidth = (decoder.width + (1U << scale) - 1U) >> scale;
  ctx.tempHeight = (decoder.height + (1U << scale) - 1U) >> scale;

  const size_t tempPixelsCount = (size_t)ctx.tempWidth * ctx.tempHeight;
  if (tempPixelsCount == 0 || tempPixelsCount > (220U * 220U))
  {
    Serial.printf("[spotify] cover temp size rejected %ux%u\n", ctx.tempWidth, ctx.tempHeight);
    free(workPool);
    return false;
  }

  ctx.tempPixels = (uint16_t*)heap_caps_malloc(tempPixelsCount * sizeof(uint16_t),
                                               MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!ctx.tempPixels)
  {
    ctx.tempPixels = (uint16_t*)malloc(tempPixelsCount * sizeof(uint16_t));
  }
  if (!ctx.tempPixels)
  {
    Serial.println("[spotify] cover temp pixels alloc failed");
    free(workPool);
    return false;
  }
  memset(ctx.tempPixels, 0, tempPixelsCount * sizeof(uint16_t));

  result = jd_decomp(&decoder, spotifyJpegOutput, scale);
  free(workPool);

  if (result != JDR_OK)
  {
    Serial.printf("[spotify] cover jpeg decode failed=%d\n", (int)result);
    free(ctx.tempPixels);
    return false;
  }

  for (int y = 0; y < SPOTIFY_COVER_SIZE; y++)
  {
    const uint32_t srcY = ((uint32_t)y * ctx.tempHeight) / SPOTIFY_COVER_SIZE;
    for (int x = 0; x < SPOTIFY_COVER_SIZE; x++)
    {
      const uint32_t srcX = ((uint32_t)x * ctx.tempWidth) / SPOTIFY_COVER_SIZE;
      scaledPixels[y * SPOTIFY_COVER_SIZE + x] =
        ctx.tempPixels[srcY * ctx.tempWidth + srcX];
    }
  }

  Serial.printf("[spotify] cover decoded %ux%u scale=%u -> %dx%d\n",
                decoder.width, decoder.height, scale, SPOTIFY_COVER_SIZE, SPOTIFY_COVER_SIZE);
  free(ctx.tempPixels);
  return true;
}

#endif

#if ENABLE_SPOTIFY_CONNECT
static void spotifyCoverTask(void*)
{
  SpotifyCoverRequest req = {};
  while (true)
  {
    if (xQueueReceive(spotifyCoverQueue, &req, portMAX_DELAY) != pdTRUE) continue;

    SpotifyCoverRequest latest = {};
    while (xQueueReceive(spotifyCoverQueue, &latest, 0) == pdTRUE)
    {
      req = latest;
    }

    uint16_t* scaledPixels = (uint16_t*)heap_caps_malloc(
      SPOTIFY_COVER_SIZE * SPOTIFY_COVER_SIZE * sizeof(uint16_t),
      MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!scaledPixels)
    {
      scaledPixels = (uint16_t*)malloc(SPOTIFY_COVER_SIZE * SPOTIFY_COVER_SIZE * sizeof(uint16_t));
    }

    uint8_t* jpegData = nullptr;
    size_t jpegLen = 0;
    bool ok = scaledPixels &&
              downloadSpotifyCoverJpeg(req.url, &jpegData, &jpegLen) &&
              decodeSpotifyCoverJpeg(jpegData, jpegLen, scaledPixels);

    if (jpegData) free(jpegData);

    if (ok && req.generation == spotifyCoverGeneration)
    {
      if (!spotifyCoverPixels)
      {
        spotifyCoverPixels = (uint16_t*)heap_caps_malloc(
          SPOTIFY_COVER_SIZE * SPOTIFY_COVER_SIZE * sizeof(uint16_t),
          MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!spotifyCoverPixels)
        {
          spotifyCoverPixels = (uint16_t*)malloc(SPOTIFY_COVER_SIZE * SPOTIFY_COVER_SIZE * sizeof(uint16_t));
        }
      }

      if (spotifyCoverPixels)
      {
        memcpy(spotifyCoverPixels, scaledPixels, SPOTIFY_COVER_SIZE * SPOTIFY_COVER_SIZE * sizeof(uint16_t));
        spotifyCoverPixelsReady = true;
        spotifyCoverNeedsDraw = true;
      }
      else
      {
        ok = false;
      }
    }

    if (!ok && req.generation == spotifyCoverGeneration)
    {
      spotifyCoverPixelsReady = false;
      spotifyCoverNeedsDraw = true;
      Serial.println("[spotify] cover unavailable");
    }

    if (scaledPixels) free(scaledPixels);
  }
}

static void requestSpotifyCover(const String& url)
{
  spotifyCoverGeneration++;
  spotifyCoverPixelsReady = false;
  spotifyCoverNeedsDraw = true;

  if (url.length() == 0)
  {
    Serial.println("[spotify] cover request cleared");
    return;
  }

  if (!spotifyCoverQueue)
  {
    spotifyCoverQueue = xQueueCreate(1, sizeof(SpotifyCoverRequest));
  }
  if (!spotifyCoverQueue)
  {
    Serial.println("[spotify] cover queue create failed");
    return;
  }

  if (!spotifyCoverTaskH)
  {
    const BaseType_t rc = xTaskCreatePinnedToCore(
      spotifyCoverTask, "spotifyCover", 12288, nullptr, 1, &spotifyCoverTaskH, 0);
    if (rc != pdPASS)
    {
      Serial.printf("[spotify] cover task create failed rc=%ld\n", (long)rc);
      spotifyCoverTaskH = nullptr;
      return;
    }
  }

  SpotifyCoverRequest req = {};
  url.toCharArray(req.url, sizeof(req.url));
  req.generation = spotifyCoverGeneration;
  Serial.printf("[spotify] cover queued gen=%lu url=%s\n",
                (unsigned long)req.generation, req.url);
  xQueueOverwrite(spotifyCoverQueue, &req);
}

static void scheduleSpotifyCover(const String& url)
{
  spotifyCoverPendingUrl = "";
  spotifyCoverRequestDueMs = 0;

  if (url.length() == 0)
  {
    requestSpotifyCover("");
    return;
  }

  ++spotifyCoverGeneration; // Invalidate an in-flight download for the old track immediately.
  spotifyCoverPixelsReady = false;
  spotifyCoverNeedsDraw = true;
  spotifyCoverPendingUrl = url;
  spotifyCoverRequestDueMs = millis() + SPOTIFY_COVER_DELAY_MS;
  Serial.printf("[spotify] cover scheduled in %lu ms\n",
                (unsigned long)SPOTIFY_COVER_DELAY_MS);
}

#if ENABLE_MUSE_LMS
static std::atomic<uint32_t> spotifyCoverSent{0};
#endif
static void drawSpotifyCover()
{
  if (spotifyCoverPixelsReady && spotifyCoverPixels)
  {
    const bool oldSwap = tft.getSwapBytes();
    tft.setSwapBytes(false);
    tft.pushImage(SPOTIFY_COVER_X, SPOTIFY_COVER_Y, SPOTIFY_COVER_SIZE, SPOTIFY_COVER_SIZE, spotifyCoverPixels);
    tft.setSwapBytes(oldSwap);
#if ENABLE_MUSE_LMS
    spotifyCoverSent=spotifyCoverGeneration.load();
#endif
    tft.drawRect(SPOTIFY_COVER_X, SPOTIFY_COVER_Y, SPOTIFY_COVER_SIZE, SPOTIFY_COVER_SIZE, TFT_GREY);
  }
}

static void serviceSpotifyCoverDisplay(bool visible)
{
  if (spotifyCoverPendingUrl.length() > 0 &&
      spotifyPlaybackActive &&
      spotifyCoverRequestDueMs != 0 &&
      (int32_t)(millis() - spotifyCoverRequestDueMs) >= 0)
  {
    String url = spotifyCoverPendingUrl;
    spotifyCoverPendingUrl = "";
    spotifyCoverRequestDueMs = 0;
    requestSpotifyCover(url);
  }

  if (visible && spotifyCoverNeedsDraw.exchange(false)) drawSpotifyCover();
}
#else
static void requestSpotifyCover(const String&) {}
static void scheduleSpotifyCover(const String&) {}
static void serviceSpotifyCoverDisplay(bool) {}
#endif

static portMUX_TYPE playbackLabelsLock = portMUX_INITIALIZER_UNLOCKED;
// What the radio stream says about itself: its slogan (ICY description) and
// bitrate, shown when it sends no title. Cleared at each station start.
static char radioSlogan[64];
static uint32_t radioKbps = 0;
static void setRadioStreamInfo(const char* slogan, uint32_t kbps)
{
  portENTER_CRITICAL(&playbackLabelsLock);
  if (slogan) snprintf(radioSlogan, sizeof radioSlogan, "%s", slogan);
  if (kbps != UINT32_MAX) radioKbps = kbps;
  portEXIT_CRITICAL(&playbackLabelsLock);
}
static PlaybackLabels playbackSources[static_cast<size_t>(AudioMode::Count)];
static std::atomic<bool> audioInfoToggle{false};
static bool audioInfoVisible = false;
static uint32_t emptyPresetAt = 0;

static void storePlaybackLabels(AudioMode mode, const char* title, const char* subtitle, bool cover, const char* stationName)
{
  PlaybackLabels labels{};
  auto copy=[](char* dest,size_t capacity,const char* src) {
    if (!src) return;
    size_t n=strnlen(src,capacity);
    if (n==capacity) {
      --n;
      while (n && (uint8_t(src[n]) & 0xc0)==0x80) --n;
    }
    memcpy(dest,src,n);
    dest[n]=0;
  };
  copy(labels.title,sizeof(labels.title),title);
  copy(labels.subtitle,sizeof(labels.subtitle),subtitle);
  copy(labels.station,sizeof(labels.station),stationName);
  labels.cover = cover;
  portENTER_CRITICAL(&playbackLabelsLock);
  playbackSources[static_cast<size_t>(mode)] = labels;
  portEXIT_CRITICAL(&playbackLabelsLock);
}

static void setPlaybackLabels(AudioMode mode, const char* title, const char* subtitle, bool cover)
{
  storePlaybackLabels(mode,title,subtitle,cover,nullptr);
}

static void drawSpotifyStatus(const char* line)
{
  const bool paused = line && strcmp(line, "Spotify paused") == 0;
  setPlaybackLabels(AudioMode::Spotify,
      spotifyTrackTitle.length() ? spotifyTrackTitle.c_str() : (line && *line ? line : spotifyConnectDeviceName()),
      paused ? "Paused" : spotifyTrackArtist.c_str(), spotifyTrackCoverUrl.length() > 0);
}

static void updateAirPlayMetadata(const char* text)
{
  airPlayTrackTitle = spotifyMetadataLine(text, 0);
  airPlayTrackArtist = spotifyMetadataLine(text, 1);
}

static void clearAirPlayMetadata()
{
  airPlayTrackTitle = "";
  airPlayTrackArtist = "";
}

static void drawAirPlayStatus(const char* line)
{
  setPlaybackLabels(AudioMode::AirPlay,
      airPlayTrackTitle.length() ? airPlayTrackTitle.c_str() : (line && *line ? line : airPlayDeviceName()),
      airPlayTrackArtist.c_str(), false);
}

#if !ENABLE_USB_DISPLAY
static void drawUsbAudioStatus(const char* line)
{
  setPlaybackLabels(AudioMode::UsbAudio, line && *line ? line : usbAudioDeviceName(), "", false);
}
#endif

#if ENABLE_MUSE_NETWORK_AUDIO
struct NetworkCover {
  std::unique_ptr<uint16_t, decltype(&free)> pixels{nullptr, &free};
  AudioMode source = AudioMode::Radio;
  bool dirty = false;
};
static std::mutex networkCoverMutex;
static NetworkCover networkCover;

static void setNetworkArtwork(AudioMode source, const void* image)
{
  constexpr size_t elements = PLAYBACK_ART_SIZE * PLAYBACK_ART_SIZE;
  std::lock_guard<std::mutex> lock(networkCoverMutex);
  if (!image) {
    if (networkCover.source == source) {
      networkCover.pixels.reset();
      networkCover.dirty = true;
    }
    return;
  }
  if (!networkCover.pixels) {
    networkCover.pixels.reset(static_cast<uint16_t*>(heap_caps_malloc(elements * sizeof(uint16_t),
           MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)));
  }
  if (networkCover.pixels) {
    memcpy(networkCover.pixels.get(), image, elements * sizeof(uint16_t));
    networkCover.source = source;
    networkCover.dirty = true;
  }
}

static void* decodeNetworkArtwork(const uint8_t* jpeg, size_t length)
{
  if (!jpeg || length > (ENABLE_MUSE_LMS ? 128 : 64) * 1024) return nullptr;
  constexpr size_t bytes = PLAYBACK_ART_SIZE * PLAYBACK_ART_SIZE * sizeof(uint16_t);
  auto* pixels = static_cast<uint16_t*>(heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (pixels && !decodeSpotifyCoverJpeg(jpeg, length, pixels)) {
    free(pixels);
    pixels = nullptr;
  }
  return pixels;
}

#if ENABLE_MUSE_LMS
#include "RadioMedia.h"
void museNowPlaying(cJSON* obj, AudioMode mode) {
  portENTER_CRITICAL(&playbackLabelsLock);
  const PlaybackLabels labels = playbackSources[static_cast<size_t>(mode)];
  portEXIT_CRITICAL(&playbackLabelsLock);
  if (mode==AudioMode::Radio) {
    cJSON_AddBoolToObject(obj,"stopped",MuseRadioTransport::state.stopped.load());
    cJSON_AddNumberToObject(obj,"preset",station+1);
    cJSON_AddStringToObject(obj,"station",Rname(station));
    if (MuseRadioTransport::state.stopped) {
      cJSON_AddBoolToObject(obj,"cover",false);
      cJSON_AddBoolToObject(obj,"cover_sent",false);
      return;
    }
  } else if (labels.station[0]) cJSON_AddStringToObject(obj,"station",labels.station);
  if (labels.title[0]) cJSON_AddStringToObject(obj,"title",labels.title);
  if (labels.subtitle[0]) cJSON_AddStringToObject(obj,"artist",labels.subtitle);
  bool covered=false, sent=false;
  {
    std::lock_guard<std::mutex> lock(networkCoverMutex);
    covered=networkCover.source==mode && networkCover.pixels;
    sent=covered && !networkCover.dirty;  // Cleared only after the TFT push.
  }
#if ENABLE_SPOTIFY_CONNECT
  if (mode==AudioMode::Spotify) {
    covered=labels.cover && spotifyCoverPixelsReady;
    sent=covered && spotifyCoverSent.load()==spotifyCoverGeneration;
  }
#endif
  cJSON_AddBoolToObject(obj,"cover",covered);
  cJSON_AddBoolToObject(obj,"cover_sent",sent);
}
#endif

#if ENABLE_MUSE_LMS
static void applyLmsLevel(int level)
{
  if (level == vol && muteON == (level == 0)) return;
  if (!level && !muteON) Pvol = vol;
  vol = level;
  muteON = !level;
  V = PV = level * pos360 / maxVol;
  volEncoder.setCount(V);
  refreshVolume();
  toDisplay = 3;
}

// Run after handling the dial so that a turn always interrupts an upward ramp.
// Never sleep or perform filesystem I/O in the audio callbacks.
static void serviceLmsLevel()
{
  if (!audioModeAllows(AudioMode::Lms)) return;
  int save = 0;
  {
    std::lock_guard<std::mutex> guard(lmsGainMutex);
    if (!lmsGainActive || !audioModeAllows(AudioMode::Lms)) return;
    const uint32_t now = millis();
    if (volEncoder.getCount() != PV) return;
    applyLmsLevel(lmsGain.step(vol, now));
    if (muse_lms_variable_volume() && vol != lmsLevel.load() &&
        lmsGain.canSave(vol, now, muse_lms_paused())) save = vol;
  }
  if (save && saveStoredInt("/lmsvol", save)) lmsLevel.store(save);
}
#endif

static void setNetworkVolume(AudioMode source, uint8_t percent, bool muted, bool fallback)
{
  if (!audioModeAllows(source)) return;
#if ENABLE_MUSE_LMS
  if (source == AudioMode::Lms) {
    std::lock_guard<std::mutex> guard(lmsGainMutex);
    if (fallback && lmsGain.hasCommand()) return;
    const int level = muted ? 0 : percent;
    if (!fallback && !lmsBrowserAcceptVolume(level)) return;
    const uint32_t now = millis();
    lmsGain.request(level, now);
    // Reduce before releasing PCM on a new stream. Increases run in loop().
    if (level < vol) applyLmsLevel(lmsGain.step(vol, now));
    return;
  }
#else
  (void)fallback;
#endif
  const int networkVolume = (std::min<unsigned>(percent, 100) * maxVol + 50) / 100;
#if ENABLE_MUSE_LMS
  const int nextVolume = receiverLevel.apply(vol, networkVolume, muted);
  if (nextVolume == vol && muteON == (nextVolume == 0)) return;
  if (!nextVolume && !muteON) Pvol = vol;
  vol = nextVolume;
#else
  if (muted && !muteON) Pvol = vol;
  vol = muted ? 0 : networkVolume;
#endif
  muteON = muted || vol == 0;
  V = PV = vol * pos360 / maxVol;
  volEncoder.setCount(V);
  refreshVolume();
#if !ENABLE_MUSE_LMS
  if (!muteON) scheduleVolumeSave();
#endif
  toDisplay = 3;
}

// Accessed under networkSessionMutex. Preserve one local level even if
// AirPlay takes over from an already active Sendspin stream.
static bool localLevelSaved = false;
static int localLevel = 0, localPreviousLevel = 0;
static bool localMute = false;
static const NetworkAudioHooks networkAudioHooks{
  [](AudioMode source) {
    if (!localLevelSaved) {
      localLevel = vol;
      localPreviousLevel = Pvol;
      localMute = muteON;
      localLevelSaved = true;
    }
#if ENABLE_MUSE_LMS
    receiverHasLevel.store(true);
    {
      std::lock_guard<std::mutex> guard(lmsGainMutex);
      lmsGainActive = source == AudioMode::Lms;
      if (lmsGainActive) {
        // Fixed output sends unity PCM. Use the local knob until we have a
        // variable mixer, even if a different LMS previously saved a level.
        const int fallback = muse_lms_variable_volume() ? lmsLevel.load() : 0;
        vol = lmsGain.begin(muteON ? 0 : vol, fallback, millis());
        V = PV = vol * pos360 / maxVol;
        volEncoder.setCount(V);
      } else {
        receiverLevel.begin(muteON ? 0 : vol);
      }
    }
#endif
    audio.stopSong();
    connected = false;
    setNetworkArtwork(source, nullptr);
    setPlaybackLabels(source, "", "", false);
    refreshVolume();
    toDisplay = 2;
  },
  [](AudioMode source) {
    setNetworkArtwork(source, nullptr);
    setPlaybackLabels(source, "", "", false);
    const AudioMode next = audioModeCurrent();
#if ENABLE_MUSE_LMS
    if (next == AudioMode::Lms) return;
    if (source == AudioMode::Lms) {
      std::lock_guard<std::mutex> guard(lmsGainMutex);
      lmsGainActive = false;
    }
#endif
    if (next == AudioMode::AirPlay || next == AudioMode::Sendspin || !localLevelSaved) return;
    localLevelSaved = false;
    vol = localLevel;
    Pvol = localPreviousLevel;
    muteON = localMute;
    V = PV = vol * pos360 / maxVol;
    volEncoder.setCount(V);
    refreshVolume();
#if ENABLE_MUSE_LMS
    receiverHasLevel.store(false);
#else
    scheduleVolumeSave();
#endif
    connected = false;
    toDisplay = 2;
  },
  setNetworkVolume,
  [](AudioMode source, const char* title, const char* artist, const char* stationName) {
    storePlaybackLabels(source, title, artist, false, stationName);
  },
  decodeNetworkArtwork,
  setNetworkArtwork,
};
#endif

#if MUSE_LVGL
static bool animateSpectrum;
#endif
static void servicePlaybackDisplay(bool canDraw)
{
#if MUSE_LVGL
  animateSpectrum = false;
#endif
  static bool repaint = true;
  const bool infoToggle = audioInfoToggle.exchange(false);
  // Another screen took the body (stations, browser, settings, clock): the
  // diagnostics close. Left open unseen, they would swallow every press.
  if (!canDraw) audioInfoVisible = false;
  else if (infoToggle) {
    audioInfoVisible = !audioInfoVisible;
    displayON();
    repaint = true;
  }
  audioPlaybackWatchSpectrum(canDraw && !audioInfoVisible && screenLit());
  if (!canDraw) {
    repaint = true;
    serviceSpotifyCoverDisplay(false);
    return;
  }
  if (repaint) {
    // Another screen (station select, browser, info) used the body.
    stationScreenShown = false;
    tft.setRotation(1);
#if !MUSE_LVGL
    tft.fillRect(0, STATUS_BAR_H, 320, BODY_BOTTOM - STATUS_BAR_H, TFT_BLACK);
#endif
  }

  const uint32_t now = millis();
#if ENABLE_MUSE_LMS
  AudioMode source = audioModeCurrent();
  // Between two LMS tracks (next, seek) the stream stops for a moment: keep
  // the song's screen meanwhile, not the plain page.
  static uint32_t lmsPlayedAt = 0;
  if (source == AudioMode::Lms) lmsPlayedAt = now;
  const bool lmsGap = lmsPlayedAt && now - lmsPlayedAt < 3000 &&
                      (source == AudioMode::Radio || source == AudioMode::UsbAudio);
  // On the Squeezelite page with LMS stopped, the local source stays silent
  // (USB standby) and the screen shows the Squeezelite source instead.
  // Resuming a song also shows the plain Squeezelite page, until the seek is
  // done: no song start, gap and song again.
  const bool lmsResuming = networkAudioLmsPositionPending();
  const bool lmsIdle = lmsResuming ||
                       (!lmsGap && lmsPageSelected && (source == AudioMode::Radio || source == AudioMode::UsbAudio));
  if (lmsIdle || lmsGap) source = AudioMode::Lms;
#else
  const AudioMode source = audioModeCurrent();
#endif
  portENTER_CRITICAL(&playbackLabelsLock);
  const PlaybackLabels labels = playbackSources[static_cast<size_t>(source)];
  portEXIT_CRITICAL(&playbackLabelsLock);
  const auto output = audioPlaybackSnapshot(source, now);
#if MUSE_LVGL
  animateSpectrum = screenLit() && !audioInfoVisible && output.receivingPcm && !MuseMix::analog;
#if ENABLE_MUSE_LMS
  // Eight 192-frame descriptors cover just 32 ms at 48 kHz. Defer a bar
  // refresh before that queue empties. Retry on the next display tick.
  if (animateSpectrum && !repaint && source == AudioMode::Radio && output.outputRate >= 44100 &&
      !MuseRadioTransport::state.stopped &&
      int32_t(now - museRadioLastWriteMs()) > 28) {
    return;
  }
#endif
#endif
  PlaybackDisplayData data{source, labels.title, labels.subtitle, output.codec, nullptr, nullptr, 0,
                           output, audioInfoVisible, false};
  switch (source) {
    case AudioMode::Radio:
#if ENABLE_MUSE_LMS
      data.bufferLabel = "Radio DMA gaps";
      data.bufferEvents = museRadioGaps();
      data.stationBadge = radioMedia::stationBadge.load();
#endif
#if !ENABLE_MUSE_LMS
      if (!labels.title[0]) data.title = Rname(station);
      if (labels.title[0] && !labels.subtitle[0]) data.subtitle = Rname(station);
#endif
      break;
    case AudioMode::AirPlay:
      if (!labels.title[0]) data.title = airPlayDeviceName();
      data.codec = airPlayStreamCodec();
      data.sync = airPlayTimingLocked() ? "Locked" : airPlayActive() ? "Acquiring" : nullptr;
#if ENABLE_MUSE_LMS
      if (networkAudioAirPlay2Running()) {
        auto prog=networkAudioAirProgress();
        data.progressKnown=prog.known;
        data.positionMs=prog.positionMs;
      } else if (radioMedia::airDuration.load()) {
        data.progressKnown=true;
        data.durationMs=radioMedia::airDuration.load();
        data.positionMs=std::min<uint32_t>(radioMedia::airDuration.load(),
          radioMedia::airPos.load()+(output.receivingPcm ? now-radioMedia::airAt.load() : 0));
      }
#endif
      data.bufferLabel = "AirPlay queue drops";
      data.bufferEvents = airPlayQueueDrops();
      break;
    case AudioMode::Spotify:
      if (!labels.title[0]) data.title = spotifyConnectDeviceName();
      if (output.receivingPcm) data.codec = "Vorbis";
#if ENABLE_SPOTIFY_CONNECT
      data.hasCover = labels.cover && spotifyCoverPixelsReady && !audioInfoVisible;
#endif
      break;
    case AudioMode::UsbAudio:
      if (!labels.title[0]) data.title = usbAudioDeviceName();
      if (output.receivingPcm) {
        data.codec = "PCM";
#if ENABLE_MUSE_LMS
        data.subtitle = output.inputRate==44100 ? "PCM 44.1 kHz  Stereo" : output.inputRate==48000 ? "PCM 48 kHz  Stereo" : "PCM Stereo";
#endif
      }
      else data.subtitle = "Waiting for USB audio";
      data.bufferLabel = "USB underruns";
      data.bufferEvents = usbAudioUnderruns();
      break;
    case AudioMode::Sendspin:
      if (!labels.title[0]) data.title = "Music Assistant";
#if ENABLE_MUSE_NETWORK_AUDIO
      {
        const auto progress = networkAudioSendspinProgress();
        data.progressKnown = progress.known;
        data.positionMs = progress.positionMs;
      }
#endif
      break;
#if ENABLE_MUSE_LMS
    case AudioMode::Lms:
      if (!labels.title[0]) data.title = "Squeezelite";
      if (muse_lms_paused()) data.subtitle = "Paused";
      data.codec = muse_lms_codec();
      data.sync = muse_lms_paused() ? "Paused" : "SlimProto";
      data.bufferLabel = "Underruns";
      data.bufferEvents = muse_lms_underruns();
      if (audioInfoVisible) {
        data.lmsClips = muse_lms_clips();
        data.lmsLimited = muse_lms_limited();
        data.lmsChannels = muse_lms_channels();
      }
      data.progressKnown = !networkAudioLmsLive();
      data.positionMs = networkAudioLmsPositionMs();
      data.hideTime = networkAudioLmsPositionPending();   // resuming: the time is not right yet
      data.durationMs = networkAudioLmsDurationMs();
      break;
#endif
    case AudioMode::Count:
      return;
  }
#if ENABLE_MUSE_NETWORK_AUDIO
  bool networkArt = false;
#if ENABLE_MUSE_LMS
  if (source == AudioMode::Lms || source == AudioMode::AirPlay || source == AudioMode::Radio) {
    std::lock_guard<std::mutex> lock(networkCoverMutex);
    networkArt = !audioInfoVisible && networkCover.source == source && networkCover.pixels;
    data.hasCover = networkArt;
  }
#endif
  if (source == AudioMode::AirPlay || source == AudioMode::Sendspin) {
    NetworkAudioDiagnostics d{};
    if (source == AudioMode::Sendspin || networkAudioAirPlay2Running()) {
      networkAudioDiagnostics(source, d);
      data.codec = d.codec;
      data.sync = d.sync;
      data.bufferLabel = d.counter;
      data.bufferEvents = d.events;
      std::lock_guard<std::mutex> lock(networkCoverMutex);
      networkArt = !audioInfoVisible && networkCover.source == source && networkCover.pixels;
      data.hasCover = networkArt;
    }
  }
#endif
  if (muteON) data.transport = PlaybackTransport::Muted;
#if ENABLE_MUSE_LMS
  if (source == AudioMode::Lms && muse_lms_paused()) data.transport = PlaybackTransport::Paused;
  if (lmsIdle) {
    data.transport = PlaybackTransport::Normal;
    data.title = "Squeezelite";
    data.subtitle = lmsResuming ? "Resuming..." : "Turn the knob to browse";
    data.codec = nullptr;
    data.progressKnown = false;
    data.hideTime = true;
    data.hasCover = false;   // the LMS logo square
    networkArt = false;
  }
#endif
  #if ENABLE_MUSE_LMS
  // A station: its name on the first small line, the artist or presenter
  // below, the song or programme large. With no title: the station large,
  // and its slogan or format below.
  char trackLine[sizeof(labels.title)+sizeof(labels.subtitle)+4];
  char streamInfo[64];
  const char* stationName = source==AudioMode::Radio ? Rname(station) : labels.station;
  if (stationName[0] && (source==AudioMode::Radio ||
      (source==AudioMode::Lms && !lmsIdle && !muse_lms_paused()))) {
    const char* title = strcmp(stationName,labels.title)==0 ? "" : labels.title;
    const char* artist = strcmp(stationName,labels.subtitle)==0 ? "" : labels.subtitle;
    if (!*title) {
      title = stationName;
      artist = "";
      if (source==AudioMode::Radio) {
        portENTER_CRITICAL(&playbackLabelsLock);
        if (radioSlogan[0]) snprintf(streamInfo, sizeof streamInfo, "%s", radioSlogan);
        else if (radioKbps && data.codec) snprintf(streamInfo, sizeof streamInfo, "%s %u kbps", data.codec, (unsigned)radioKbps);
        else snprintf(streamInfo, sizeof streamInfo, "%s", data.codec ? data.codec : "");
        portEXIT_CRITICAL(&playbackLabelsLock);
        artist = streamInfo;
      }
    }
    // The display splits at the first " - ": keep it out of the name.
    snprintf(trackLine,sizeof(trackLine),"%s",stationName);
    for (char* dash = strstr(trackLine," - "); dash; dash = strstr(dash," - ")) dash[1] = '/';
    const size_t used = strlen(trackLine);
    if (*artist) snprintf(trackLine+used,sizeof(trackLine)-used," - %s",artist);
    data.title=title;
    data.subtitle=trackLine;
  }
  #endif
#if ENABLE_MUSE_LMS
  if (source==AudioMode::Radio && !lmsIdle && MuseRadioTransport::state.stopped) {
    data.title=Rname(station);
    data.subtitle="Radio stopped";
    data.transport=PlaybackTransport::Stopped;
    data.output.receivingPcm=false;  // Clear the bars immediately, even during PCM monitor hold.
    data.hideTime=true;
    data.hasCover=false;
    data.codec=nullptr;
    networkArt=false;
  }
#endif
  // A new source: its icon and name for a second, then the artwork.
  static AudioMode iconSource = AudioMode::Count;
  static uint32_t iconSince = 0;
  if (source != iconSource) {
    iconSource = source;
    iconSince = now;
  }
  if (now - iconSince < 1000) {
    data.hasCover = false;
#if ENABLE_MUSE_NETWORK_AUDIO
    networkArt = false;
#endif
  }
  if (jaugeB) data.volumePercent = (vol * 100 + maxVol / 2) / maxVol;
  statusSource = static_cast<int>(source);
  const bool refreshed = drawPlaybackDisplay(tft, data, now, repaint);
#if ENABLE_MUSE_NETWORK_AUDIO
  if (networkArt) {
    std::lock_guard<std::mutex> lock(networkCoverMutex);
    if (networkCover.source == source && networkCover.pixels && (refreshed || networkCover.dirty)) {
      const bool swap = tft.getSwapBytes();
      tft.setSwapBytes(false);
      tft.pushImage(PLAYBACK_ART_X, PLAYBACK_ART_Y, PLAYBACK_ART_SIZE, PLAYBACK_ART_SIZE, networkCover.pixels.get());
      tft.setSwapBytes(swap);
      networkCover.dirty = false;
    }
  }
#endif
#if ENABLE_SPOTIFY_CONNECT
  if (refreshed && data.hasCover && source == AudioMode::Spotify) spotifyCoverNeedsDraw = true;
#endif
  repaint = false;
  serviceSpotifyCoverDisplay(source == AudioMode::Spotify && data.hasCover);
}

static void refreshAudioModeUi(const char* status = nullptr)
{
  const AudioMode current = audioModeCurrent();
  setLocalUiDisplayOverride(LOCAL_UI_SPOTIFY, current == AudioMode::Spotify);
  setLocalUiDisplayOverride(LOCAL_UI_AIRPLAY, current == AudioMode::AirPlay);
  debugPrintf("Audio mode=%s status=%s\n", audioModeName(current), status ? status : "");

  if (usbDisplayPlaybackActive || usbDisplayActive()) return;
  switch (current) {
    case AudioMode::UsbAudio:
#if !ENABLE_USB_DISPLAY
#if ENABLE_MUSE_LMS
      // The departing receiver's message (for example "Radio resumes")
      // is not the title of the active USB input.
      drawUsbAudioStatus(usbAudioDeviceName());
#else
      drawUsbAudioStatus(status ? status : usbAudioDeviceName());
#endif
#endif
      break;
    case AudioMode::Spotify:
      drawSpotifyStatus(status ? status : spotifyConnectDeviceName());
      break;
    case AudioMode::AirPlay:
      drawAirPlayStatus(status ? status : airPlayDeviceName());
      break;
#if ENABLE_MUSE_LMS
    case AudioMode::Lms:
#endif
    case AudioMode::Radio:
    case AudioMode::Sendspin:
      toDisplay = 2;
      break;
    case AudioMode::Count:
      break;
  }
}

static void handleUsbAudioEvent(UsbAudioEvent event, uint32_t value, const char* text)
{
  switch (event)
  {
    case UsbAudioEvent::Ready:
      printf("[usb-audio] ready: %s\n", text ? text : usbAudioDeviceName());
      break;
    case UsbAudioEvent::Active:
      if (audioModeActivate(AudioMode::UsbAudio) != AudioMode::UsbAudio) break;
      audio.stopSong();
      connected = false;
      refreshVolume();
      refreshAudioModeUi(text ? text : usbAudioDeviceName());
      break;
    case UsbAudioEvent::Inactive: {
      const bool wasPlaying = audioModeAllows(AudioMode::UsbAudio);
      audioModeDeactivate(AudioMode::UsbAudio);
      // A host pause while listening to radio must not restart that station.
      if (!wasPlaying) break;
      connected = false;
      refreshVolume();
      refreshAudioModeUi(text ? text : "Radio resumes...");
      break;
    }
    case UsbAudioEvent::Volume:
#if ENABLE_MUSE_LMS
    case UsbAudioEvent::Mute:
      break; // Read the latest pair in the main loop, not in the USB task.
#else
    {
      if (!audioModeAllows(AudioMode::UsbAudio)) break;
      int newVol = (int)((value * maxVol + 50UL) / 100UL);
      if (newVol < 0) newVol = 0;
      if (newVol > maxVol) newVol = maxVol;
      if (newVol != vol || (newVol > 0 && muteON) || (newVol == 0 && !muteON))
      {
        usbAudioVolumeUpdateFromHost = true;
        if (newVol == 0 && !muteON) {
          Pvol = vol;
          muteON = true;
        } else if (newVol > 0 && muteON) {
          muteON = false;
        }
        vol = newVol;
        V = vol * pos360 / maxVol;
        PV = V;
        volEncoder.setCount(V);
        refreshVolume();
        usbAudioVolumeUpdateFromHost = false;
        scheduleVolumeSave();
        toDisplay = 3;
      }
      break;
    }
    case UsbAudioEvent::Mute:
      if (!audioModeAllows(AudioMode::UsbAudio)) break;
      if (value && !muteON)
      {
        usbAudioVolumeUpdateFromHost = true;
        Pvol = vol;
        vol = 0;
        muteON = true;
        V = 0;
        PV = V;
        volEncoder.setCount(V);
        refreshVolume();
        usbAudioVolumeUpdateFromHost = false;
        scheduleVolumeSave();
        toDisplay = 1;
      }
      else if (!value && muteON)
      {
        usbAudioVolumeUpdateFromHost = true;
        vol = Pvol;
        muteON = false;
        V = vol * pos360 / maxVol;
        PV = V;
        volEncoder.setCount(V);
        refreshVolume();
        usbAudioVolumeUpdateFromHost = false;
        scheduleVolumeSave();
        toDisplay = 2;
      }
      break;
#endif
    default:
      break;
  }
}

static void handleUsbDisplayEvent(UsbDisplayEvent event, uint32_t value, const char* text)
{
  switch (event)
  {
    case UsbDisplayEvent::Ready:
      printf("[usb-display] ready: %s\n", text ? text : usbDisplayDeviceName());
      break;
    case UsbDisplayEvent::Active:
      usbDisplayPlaybackActive = true;
      displayON();
      break;
    case UsbDisplayEvent::Inactive:
      usbDisplayPlaybackActive = false;
      displayON();
      refreshAudioModeUi(text);
      break;
    case UsbDisplayEvent::Dropped:
      if ((value % 25) == 1)
      {
        printf("[usb-display] dropped frames=%lu\n", (unsigned long)value);
      }
      break;
    default:
      break;
  }
}

static void handleAirPlayEvent(AirPlayEvent event, uint32_t value, const char* text)
{
  switch (event)
  {
    case AirPlayEvent::Ready:
      printf("[airplay] ready: %s\n", text ? text : airPlayDeviceName());
      break;
    case AirPlayEvent::Active:
      airPlayPlaybackActive = true;
      if (audioModeActivate(AudioMode::AirPlay) == AudioMode::AirPlay) {
        audio.stopSong();
        connected = false;
      }
      refreshVolume();
      refreshAudioModeUi(text ? text : airPlayDeviceName());
      break;
    case AirPlayEvent::Inactive:
      airPlayPlaybackActive = false;
      audioModeDeactivate(AudioMode::AirPlay);
      connected = false;
      clearAirPlayMetadata();
#if ENABLE_MUSE_LMS
      museRaopPicture(nullptr,0);
      museRaopPosition(0,0);
      setPlaybackLabels(AudioMode::AirPlay,"","",false);
#endif
      refreshVolume();
      refreshAudioModeUi(text ? text : "Radio resumes...");
      break;
    case AirPlayEvent::Metadata:
      updateAirPlayMetadata(text);
      if (audioModeAllows(AudioMode::AirPlay)) {
        setLocalUiDisplayOverride(LOCAL_UI_AIRPLAY, true);
        drawAirPlayStatus(nullptr);
      }
      break;
    case AirPlayEvent::Volume:
    {
      if (!audioModeAllows(AudioMode::AirPlay)) break;
      int newVol = (int)((value * maxVol + 32767UL) / 65535UL);
      if (newVol < 0) newVol = 0;
      if (newVol > maxVol) newVol = maxVol;
      if (newVol != vol)
      {
        airPlayVolumeUpdateFromRemote = true;
        vol = newVol;
        V = vol * pos360 / maxVol;
        PV = V;
        volEncoder.setCount(V);
        refreshVolume();
        airPlayVolumeUpdateFromRemote = false;
        scheduleVolumeSave();
        toDisplay = 3;
      }
      break;
    }
    default:
      break;
  }
}

static void handleSpotifyConnectEvent(SpotifyConnectEvent event, uint32_t value, const char* text)
{
  switch (event)
  {
    case SpotifyConnectEvent::Ready:
      printf("[spotify] ready: %s\n", text ? text : spotifyConnectDeviceName());
      break;
    case SpotifyConnectEvent::Active:
      spotifyPlaybackActive = true;
      if (audioModeActivate(AudioMode::Spotify) == AudioMode::Spotify) {
        audio.stopSong();
        connected = false;
      }
      refreshVolume();
      refreshAudioModeUi(text ? text : spotifyConnectDeviceName());
      break;
    case SpotifyConnectEvent::Paused:
      spotifyPlaybackActive = true;
      audioModeActivate(AudioMode::Spotify);
      if (audioModeAllows(AudioMode::Spotify)) {
        refreshVolume();
        refreshAudioModeUi(text ? text : "Spotify paused");
      }
      break;
    case SpotifyConnectEvent::Inactive:
      spotifyPlaybackActive = false;
      audioModeDeactivate(AudioMode::Spotify);
      connected = false;
      clearSpotifyTrackMetadata();
      refreshVolume();
      refreshAudioModeUi(text ? text : "Radio resumes...");
      break;
    case SpotifyConnectEvent::Track:
      updateSpotifyTrackMetadata(text);
      if (audioModeAllows(AudioMode::Spotify)) {
        setLocalUiDisplayOverride(LOCAL_UI_SPOTIFY, true);
        drawSpotifyStatus(nullptr);
      }
      break;
    case SpotifyConnectEvent::Volume:
    {
      if (!audioModeAllows(AudioMode::Spotify)) break;
      int newVol = (int)((value * maxVol + 32767UL) / 65535UL);
      if (newVol < 0) newVol = 0;
      if (newVol > maxVol) newVol = maxVol;
      if (newVol != vol)
      {
        vol = newVol;
        V = vol * pos360 / maxVol;
        PV = V;
        volEncoder.setCount(V);
        refreshVolume();
        scheduleVolumeSave();
        toDisplay = 3;
      }
      break;
    }
    default:
      break;
  }
}

int16_t xpos = 0;
int16_t ypos = 0;

//=========================================v==========================================
//                                      pngDraw
//====================================================================================
// This next function will be called during decoding of the png file to
// render each image line to the TFT.  If you use a different TFT library
// you will need to adapt this function to suit.
// Callback function to draw pixels to the display
void pngDraw(PNGDRAW *pDraw) {
  uint16_t lineBuffer[MAX_IMAGE_WDITH];
#if ENABLE_MUSE_LMS
  PNG& png = *musePng;  // Callback only runs inside drawImage after allocation.
#endif
  png.getLineAsRGB565(pDraw, lineBuffer, PNG_RGB565_BIG_ENDIAN, 0xffffffff);
  tft.pushImage(xpos, ypos + pDraw->y, pDraw->iWidth, 1, lineBuffer);
}

void drawImage(char* f, int x, int y)
{
  xpos = x; ypos = y;
#if ENABLE_MUSE_LMS
  if (!musePng) {
    auto* workspace = heap_caps_calloc(1, sizeof(PNG), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!workspace) { printf("PNG workspace unavailable\n"); return; }
    musePng = new (workspace) PNG();
  }
  PNG& png = *musePng;
#endif
  int16_t rc = png.open(f, pngOpen, pngClose, pngRead, pngSeek, pngDraw);
  printf("%s\n", f);
  //  printf("image specs: (%d x %d), %d bpp, pixel type: %d\n", png.getWidth(), png.getHeight(), png.getBpp(), png.getPixelType());
  if (rc == PNG_SUCCESS) {
    tft.startWrite();
    printf("image specs: (%d x %d), %d bpp, pixel type: %d\n", png.getWidth(), png.getHeight(), png.getBpp(), png.getPixelType());
    rc = png.decode(NULL, 0);
    png.close();
    tft.endWrite();
    delay(10);
  }
  printf("drawImage end\n");

}
//////////////////////////////////////////////////////////////////////
//adc buttons
//////////////////////////////////////////////////////////////////////

int button_get_level(int nb)
{
#define maxB 3
  static uint32_t lastAdcDebugMs = 0;
  if ((nb > maxB) || (nb < 0))return -1;
  int adcValue = 0;
  for (int i = 0; i < 4; i++) {
    adcValue += analogRead(KEYs_ADC);
    delayMicroseconds(60);
  }
  adcValue /= 4;

  int nearest = -1;
  int bestDiff = 4096;
  for (int i = 0; i < ADC_BUTTON_COUNT; i++) {
    int diff = abs(ADC_BUTTON_REFERENCE[i] - adcValue);
    if (diff < bestDiff) {
      bestDiff = diff;
      nearest = i;
    }
  }

  if (adcValue < 3300 && (millis() - lastAdcDebugMs) > 250) {
    lastAdcDebugMs = millis();
    printf("ADC keys raw=%d nearest=sw%d diff=%d\n", adcValue, nearest, bestDiff);
  }

  return (nearest == nb && bestDiff < ADC_BUTTON_THRESHOLD) ? 0 : 1;
}

static void initAdcButtons()
{
  pinMode(KEYs_ADC, INPUT);
  analogReadResolution(12);
  analogSetPinAttenuation(KEYs_ADC, ADC_11db);
  analogRead(KEYs_ADC);
}

static int readAdcButtonsRaw()
{
  int adcValue = 0;
  for (int i = 0; i < 8; i++) {
    adcValue += analogRead(KEYs_ADC);
    delayMicroseconds(60);
  }
  return adcValue / 8;
}

static int nearestAdcButton(int adcValue, int *bestDiff)
{
  int nearest = -1;
  int diffBest = 4096;
  for (int i = 0; i < ADC_BUTTON_COUNT; i++) {
    int diff = abs(ADC_BUTTON_REFERENCE[i] - adcValue);
    if (diff < diffBest) {
      diffBest = diff;
      nearest = i;
    }
  }
  if (bestDiff) *bestDiff = diffBest;
  return nearest;
}

static void debugAdcButtonsTick()
{
#if ADC_BUTTON_DEBUG
  static uint32_t lastAdcDebugMs = 0;
  if ((millis() - lastAdcDebugMs) < 250) return;
  lastAdcDebugMs = millis();
  int adcValue = readAdcButtonsRaw();
  int bestDiff = 0;
  int nearest = nearestAdcButton(adcValue, &bestDiff);
  printf("ADCDBG raw=%d nearest_button=%d diff=%d refs=%d,%d,%d,%d\n",
         adcValue,
         nearest + 1,
         bestDiff,
         ADC_BUTTON_REFERENCE[0],
         ADC_BUTTON_REFERENCE[1],
         ADC_BUTTON_REFERENCE[2],
         ADC_BUTTON_REFERENCE[3]);
#endif
}

static int readAdcButtonIndex(int *rawOut = nullptr, int *diffOut = nullptr)
{
  int adcValue = readAdcButtonsRaw();
  int bestDiff = 0;
  int nearest = nearestAdcButton(adcValue, &bestDiff);
  if (rawOut) *rawOut = adcValue;
  if (diffOut) *diffOut = bestDiff;
  return (nearest >= 0 && bestDiff < ADC_BUTTON_THRESHOLD) ? nearest : -1;
}

static void pushAdcButtonEvent(int index)
{
  if (index < 0 || index >= ADC_BUTTON_COUNT) return;
  adcButtonEvents.fetch_or(1UL << index);
}

static bool consumeAdcButtonEvent(int index)
{
  if (index < 0 || index >= ADC_BUTTON_COUNT) return false;
  uint32_t mask = (1UL << index);
  return (adcButtonEvents.fetch_and(~mask) & mask) != 0;
}

///////////////////////////////////////////////////////////////////////
// task managing buttons
//
/////////://///////////////////////////////////////////////////////////
static void keyb(void* pdata)
{
  int adcHeldButton = -1;
  int candidate = -1;
  uint32_t candidateSince = 0;
  uint32_t adcPressedAtMs = 0;
#if ENABLE_MUSE_LMS
  bool presetDeferred=false;
#endif
  bool adcLongPressSent = false;
  uint32_t volumePressedAt = 0;
  bool volumeWaking = false, stationWaking = false;

  while (1)
  {
    if (captivePortalApReady) {
      // The portal owns the physical controls. Do not also trigger PTT,
      // preset, mute or USB display actions while entering a password.
      adcHeldButton=candidate=-1;
#if ENABLE_MUSE_LMS
      presetDeferred=false;
      buttonHint=MuseGestures::Hint::None;
#endif
      CLICK2E=CLICK2B=CLICK1E=CLICK1B=false;
      delay(30);
      continue;
    }
    int adcRaw = 0;
    int adcDiff = 0;
    int adcButton = readAdcButtonIndex(&adcRaw, &adcDiff);
    const uint32_t now = millis();
    if (candidate != adcButton) {
      candidate = adcButton;
      candidateSince = now;
    }
    if (candidate != adcHeldButton && now - candidateSince >= 25) {
#if ENABLE_MUSE_LMS
      if (presetDeferred) {
        if (candidate==-1) {
          const auto held=candidateSince-adcPressedAtMs;
          if (alarmSounding) pushAdcButtonEvent(adcHeldButton);
          else if (held>=MuseGestures::favoriteMs && audioModeCurrent()==AudioMode::Radio)
            storeFavorite=adcHeldButton;
          else pushAdcButtonEvent(adcHeldButton);
        }
        presetDeferred=false;
      }
#endif
      if (adcHeldButton == sw3 && candidate == -1 && !adcLongPressSent &&
          !captivePortalApReady && !BSettings) {
#if ENABLE_MUSE_LMS
        if (alarmSounding || settingsMenuOpen.load()) checkTapPending.store(true);
        else if (MuseDuplex::control.mode!=MuseDuplex::Mode::Off) {
          MuseDuplex::control.stop();
        } else if (MuseHA::active()) {
          MuseHA::cancel();
        } else
#endif
        checkTapPending.store(true);
      }
      const bool waking = candidate >= 0 && wakeScreenForInput();
      adcHeldButton = candidate;
      adcPressedAtMs = candidateSince;
      adcLongPressSent = waking;
      if (!waking && adcButton >= sw0 && adcButton <= sw2) {
#if ENABLE_MUSE_LMS
        presetDeferred=!settingsMenuOpen.load() && audioModeCurrent()==AudioMode::Radio && MuseDuplex::control.mode==MuseDuplex::Mode::Off &&
            !captivePortalApReady && !BSettings && !Bdonate && !lmsBrowserIsOpen() && !modSta;
        if (!presetDeferred)
#endif
          pushAdcButtonEvent(adcButton);
        printf("ADC preset event button=%d raw=%d diff=%d\n",
               adcButton + 1, adcRaw, adcDiff);
      }
    } else if (adcButton == sw3 && adcHeldButton == sw3 && !adcLongPressSent &&
               (millis() - adcPressedAtMs) >= ADC_SETTINGS_HOLD_MS) {
      adcLongPressSent = true;
#if ENABLE_MUSE_LMS
      if (alarmSounding) {
        checkTapPending.store(true);
        continue;
      }
      MuseDuplex::control.stop();
      MuseHA::cancel();
#endif
      pushAdcButtonEvent(sw3);
      printf("ADC settings event: check button held %u ms\n",
             (unsigned)ADC_SETTINGS_HOLD_MS);
    }

    //   printf("CLICK1 = %d   CLICK2 = %d\n", gpio_get_level(CLICK1), gpio_get_level(CLICK2));
    // A configured wake word reserves the single VOL hold for its local mic gate.
    const bool volumePressed = gpio_get_level(CLICK1) == 0;
    if (volumePressed && !CLICK1B && !CLICK1E) {
      CLICK1E = true;
      volumeWaking = wakeScreenForInput();
      volumePressedAt = millis();
    } else if (!volumePressed && CLICK1E) {
      if (volumeWaking) { CLICK1E=false; continue; }
      CLICK1E = false;
      if (!BSettings && !settingsMenuOpen.load() && !Bdonate && !modSta && !captivePortalApReady &&
          !(usbDisplayPlaybackActive || usbDisplayActive()) &&
          millis() - volumePressedAt >= 600) {
#if ENABLE_MUSE_LMS
        const auto gesture=MuseGestures::volume(millis()-volumePressedAt,(MuseHA::wakeConfig()&15)!=0);
        if (gesture==MuseGestures::Volume::Mic &&
            (MuseHA::wakeArmed() || (!audioInfoVisible && !lmsBrowserIsOpen()))) {
          const int word=int(MuseHA::wakeConfig()&15);
          wakeButtonRequest.store(MuseHA::wakeArmed() ? -word : word);
        }
        if (gesture==MuseGestures::Volume::Info) audioInfoToggle.store(true);
#else
        if (millis()-volumePressedAt>=1200) audioInfoToggle.store(true);
#endif
      } else {
        CLICK1B = true;
      }
    }

#if ENABLE_MUSE_LMS
    buttonHint=MuseGestures::hint(adcButton==sw3 && adcHeldButton==sw3 && !adcLongPressSent,now-adcPressedAtMs,
        presetDeferred && adcButton==adcHeldButton ? adcHeldButton : -1,
        CLICK1E && !volumeWaking && !settingsMenuOpen && !modSta && !BSettings,millis()-volumePressedAt,
        (MuseHA::wakeConfig()&15)!=0,MuseHA::wakeArmed());
#endif
    if ((gpio_get_level(CLICK2) == 0) && (CLICK2B == false)) CLICK2E = true;
    if ((gpio_get_level(CLICK2) == 1) && (CLICK2E == true)) {
      CLICK2B = true;
      CLICK2E = false;
    }

    delay(30);
  }
}


static bool reloadRadioPresetCache()
{
  if (radioPresetCache == nullptr) {
    radioPresetCache = (CachedRadioPreset *)heap_caps_calloc(
      RADIO_PRESET_MAX, sizeof(CachedRadioPreset), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    radioPresetCacheInPsram = (radioPresetCache != nullptr);
    if (radioPresetCache == nullptr) {
      radioPresetCache = (CachedRadioPreset *)heap_caps_calloc(
        RADIO_PRESET_MAX, sizeof(CachedRadioPreset), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    }
  }
  if (radioPresetCache == nullptr) return false;
  memset(radioPresetCache, 0, RADIO_PRESET_MAX * sizeof(CachedRadioPreset));

  File nameFile = LittleFS.open(RADIO_NAME_PATH, FILE_READ);
  File linkFile = LittleFS.open(RADIO_LINK_PATH, FILE_READ);
  if (!nameFile || !linkFile) {
    if (nameFile) nameFile.close();
    if (linkFile) linkFile.close();
    radioPresetCacheCount = 0;
    return false;
  }

  int slot = 0;
  int highestUsedSlot = 0;
  while (slot < RADIO_PRESET_MAX && (nameFile.available() || linkFile.available())) {
    String name = nameFile.available() ? nameFile.readStringUntil('\n') : "";
    String url = linkFile.available() ? linkFile.readStringUntil('\n') : "";
    name.trim();
    url.trim();
    if (url.length() > 0 && isValidRadioUrl(url) && url.length() < RADIO_URL_MAX) {
      if (!name.length()) name = "Preset " + String(slot + 1);
      if (name.length() >= RADIO_NAME_MAX) name = name.substring(0, RADIO_NAME_MAX - 1);
      name.toCharArray(radioPresetCache[slot].name, sizeof(radioPresetCache[slot].name));
      url.toCharArray(radioPresetCache[slot].url, sizeof(radioPresetCache[slot].url));
      highestUsedSlot = slot + 1;
    }
    slot++;
  }
  nameFile.close();
  linkFile.close();
  radioPresetCacheCount = highestUsedSlot;
  printf("Radio cache loaded: %d slots (%s)\n", radioPresetCacheCount,
         radioPresetCacheInPsram ? "PSRAM" : "internal RAM");
  return radioPresetCacheCount > 0;
}

char* Rlink(int st)
{
  static char empty[1] = {0};
  if (radioPresetCache == nullptr || st < 0 || st >= RADIO_PRESET_MAX) return empty;
  return radioPresetCache[st].url;
}

char* Rname(int st)
{
  static char fallback[RADIO_NAME_MAX];
  if (radioPresetCache != nullptr && st >= 0 && st < RADIO_PRESET_MAX &&
      radioPresetCache[st].name[0]) {
    return radioPresetCache[st].name;
  }
  snprintf(fallback, sizeof(fallback), "Preset %d", st + 1);
  return fallback;
}

int maxStation(void)
{
  return radioPresetCacheCount;
}

static bool stationSlotHasUrl(int slot)
{
  return Rlink(slot)[0] != 0;
}

static int normalizeStationSlot(int slot, int direction, int maxSlots)
{
  if (maxSlots <= 0) return 0;
  if (direction == 0) direction = 1;
  while (slot < 0) slot += maxSlots;
  while (slot >= maxSlots) slot -= maxSlots;

  for (int i = 0; i < maxSlots; i++) {
    if (stationSlotHasUrl(slot)) return slot;
    slot += (direction > 0) ? 1 : -1;
    if (slot < 0) slot = maxSlots - 1;
    if (slot >= maxSlots) slot = 0;
  }
  return 0;
}

static void deleteTaskIfRunning(TaskHandle_t &taskHandle)
{
  if (taskHandle != NULL) {
    vTaskDelete(taskHandle);
    taskHandle = NULL;
  }
}

static void startPeripheralTask(TaskFunction_t entry, const char* name, TaskHandle_t& task)
{
  constexpr unsigned stackBytes = 5000;
#if ENABLE_MUSE_NETWORK_AUDIO
  // The button, battery, jack, IR and backlight tasks do not access flash storage.
  // Keep their stack sizes while leaving internal RAM for Wi-Fi and audio.
  const auto stackCaps = (psramFound() ? MALLOC_CAP_SPIRAM : MALLOC_CAP_INTERNAL) | MALLOC_CAP_8BIT;
  // RMT delivers decoded events via a queue. Keep direct UI/codec GPIO users
  // with the Arduino loop. Do not compete with USB and the decoder at p5.
  const bool irReader = strcmp(name,"remote")==0;
  const auto status = xTaskCreatePinnedToCoreWithCaps(entry, name, stackBytes, nullptr,
                                                     irReader ? 3 : 5, &task, irReader ? 0 : 1, stackCaps);
#else
  const auto status = xTaskCreatePinnedToCore(entry, name, stackBytes, nullptr, 5, &task, 1);
#endif
  if (status != pdPASS) printf("Failed to start %s task\n", name);
}

static void deletePeripheralTask(TaskHandle_t& task)
{
#if ENABLE_MUSE_NETWORK_AUDIO
  if (task) {
    vTaskDeleteWithCaps(task);
    task = nullptr;
  }
#else
  deleteTaskIfRunning(task);
#endif
}

static void stopRuntimeTasksForSettings()
{
  deleteTaskIfRunning(radioH);
  deletePeripheralTask(keybH);
  deletePeripheralTask(batteryH);
  deletePeripheralTask(jackH);
  if (remoteH) {
    deletePeripheralTask(remoteH);
    rmtDeinit(IR);
  }
  deletePeripheralTask(displayONOFFH);
}

static void enterSettingsFromButton()
{
  printf("ADC action CHECK: open settings portal\n");
  BSettings = true;
  toDisplay = 0;
  displayON();
  audio.stopSong();
  connected = false;
  stopRuntimeTasksForSettings();
  captiveReturnToRadioEnabled = true;
  settings();
}

static void selectUsbOrRadio(bool radio)
{
#if ENABLE_USB_AUDIO
  const auto leaving=audioModeCurrent();
  if ((radio && leaving==AudioMode::UsbAudio) || (!radio && leaving==AudioMode::Radio)) museLeaveSource(leaving);
  if (!audioModeSelectRadioOverUsb(radio)) return;
  if (radio) MuseRadioTransport::state.tune();
  displayON();
  if (audioModeAllows(AudioMode::UsbAudio)) audio.stopSong();
  connected = false;
  modSta = false;
  CLICK2B = false;
  staEncoder.setCount(station * 2);
  S = VS = station * 2;
  displayON();
  refreshVolume();
  refreshAudioModeUi();
#endif
}

static void selectSavedStation(int presetIndex)
{
  if (presetIndex < 0 || presetIndex > MS) return;
  displayON();
  if (!stationSlotHasUrl(presetIndex)) {
    wakeTftBacklight();
    tft.setRotation(1);
#if MUSE_LVGL
    MusePanel::message("Favourites",("Preset " + String(presetIndex+1) + " empty").c_str(),"Hold the button to save a station",true);
    statusBarDirty=true;
    footerDirty=true;
#else
    tft.fillRect(80, 90, 240, 60, TFT_BLACK);
    tft.setTextDatum(TC_DATUM);
    tft.setTextColor(TFT_RED, TFT_BLACK);
    tft.drawString(("Preset " + String(presetIndex + 1) + " empty").c_str(), 180, 105, 4);
#endif
    emptyPresetAt = millis();
    printf("ADC preset %d ignored: empty\n", presetIndex + 1);
    return;
  }

#if ENABLE_MUSE_LMS
  const auto currentMode = audioModeCurrent();
  if (currentMode == AudioMode::Lms || currentMode == AudioMode::Sendspin || currentMode == AudioMode::AirPlay) {
    if (currentMode == AudioMode::AirPlay && !networkAudioAirPlay2Running()) airPlayDisconnect();
    else networkAudioCancelPlayback(currentMode);
  }
#endif
#if ENABLE_MUSE_LMS
  lmsBrowserClose();
  lmsPageSelected = false;
#endif
  station = presetIndex;
  MuseRadioTransport::state.tune();
  selectUsbOrRadio(true);
  S = presetIndex * 2;
  VS = S;
  staEncoder.setCount(S);
  modSta = false;
  CLICK2B = false;
  toDisplay = 2;
  if (!alarmSounding && !saveStoredInt("/station", station)) {
    printf("Failed to persist direct preset %d\n", presetIndex + 1);
  }
  printf("ADC direct preset=%d name=%s\n", presetIndex + 1, Rname(presetIndex));
}

static void selectRadioPresetDirect(int presetIndex)
{
  if (presetIndex >= 0 && presetIndex < 3) selectSavedStation(presetIndex);
}

static void drawStationSelectScreen()
{
  toDisplay = 0;
  jaugeB = false;   // toDisplay no longer counts the volume bar down: hide it now
  wakeTftBacklight();
#if MUSE_LVGL
  stationScreenShown=true;
#else
  // A vertical scroller: the choice in the middle between accent lines, two
  // stations on each side, smaller and dimmer the further they are.
  const uint16_t azure = uiAccent();
  constexpr int mid = 112;   // centre of the choice
  static const int8_t rowY[5] = {-56, -40, -12, 24, 46};   // text tops of ranks -2..2
  static const uint8_t rowFont[5] = {1, 2, 4, 2, 1};
  static const uint16_t rowColor[5] = {0x4208, 0x8410, TFT_WHITE, 0x8410, 0x4208};
  tft.setRotation(1);
  tft.setTextDatum(TC_DATUM);
  if (!stationScreenShown) {   // the frame once; each turn only redraws the names
    tft.fillRect(0, STATUS_BAR_H, 320, BODY_BOTTOM - STATUS_BAR_H, TFT_BLACK);
    tft.setTextColor(azure, TFT_BLACK);
    tft.drawString("Radio select", 160, STATUS_BAR_H + 6, 2);
    tft.drawFastHLine(40, mid - 19, 240, azure);
    tft.drawFastHLine(40, mid + 18, 240, azure);
    tft.setTextColor(0x4208, TFT_BLACK);
    tft.drawString("Turn: choose   Press: play", 160, BODY_BOTTOM - 18, 2);
    stationScreenShown = true;
  }
#endif
  const int slot = S / 2;
  // The slots at ranks -2..2, nearest first; -1 once a side runs into a
  // station already shown (fewer than five stations).
  int ranks[5] = {-1, -1, slot, -1, -1};
  int at[2] = {slot, slot};
  bool open[2] = {true, true};
  for (int k = 1; k <= 2; k++) {
    for (int s = 0; s < 2; s++) {
      if (!open[s]) continue;
      const int side = s ? 1 : -1;
      at[s] = normalizeStationSlot(at[s] + side, side, MS + 1);
      if (std::find(ranks, ranks + 5, at[s]) != ranks + 5) open[s] = false;
      else ranks[2 + side * k] = at[s];
    }
  }
#if MUSE_LVGL
  char titles[5][RADIO_NAME_MAX]{};
  const char* names[5]{};
  for(int j=0;j<5;j++){
    names[j]=titles[j];
    if(j==2&&!stationSlotHasUrl(slot))snprintf(titles[j],sizeof titles[j],"Preset %d empty",slot+1);
    else if(ranks[j]>=0&&stationSlotHasUrl(ranks[j]))snprintf(titles[j],sizeof titles[j],"%s",Rname(ranks[j]));
  }
  MusePanel::station(names,slot,MS+1);
#else
  // Each name is drawn over the old one with a padded background: no flash.
  tft.setTextPadding(296);
  for (int r = 0; r < 5; r++) {
    const int y = mid + rowY[r];
    if (r == 2 && !stationSlotHasUrl(slot)) {
      tft.setTextColor(TFT_RED, TFT_BLACK);
      tft.drawString(("Preset " + String(slot + 1) + " empty").c_str(), 160, y, 4);
    } else if (ranks[r] >= 0 && stationSlotHasUrl(ranks[r])) {
      tft.setTextColor(rowColor[r], TFT_BLACK);
      tft.drawString(Rname(ranks[r]), 160, y, rowFont[r]);
    } else {
      tft.fillRect(12, y, 296, tft.fontHeight(rowFont[r]), TFT_BLACK);
    }
  }
  tft.setTextPadding(0);
#endif
}

/////////////////////////////////////////////////////////////////////
// play station task (core 0)
//
/////////////////////////////////////////////////////////////////////
#if ENABLE_MUSE_LMS
static std::atomic<bool> stopLiveRadio{false};
#endif
static void playRadio(void* data)
{
#if ENABLE_MUSE_LMS
  RadioStreamHealth health;
#endif
  while (started == false) delay(100);
  while (1)
  {
    if (!audioModeRadioReady())
    {
#if ENABLE_MUSE_LMS
      health = {};
#endif
      vTaskDelay(20 / portTICK_PERIOD_MS);
      continue;
    }
#if ENABLE_MUSE_LMS
    if (MuseRadioTransport::state.stopped) {
      health = {};
      if (connected) { audio.stopSong(); connected=false; }
      vTaskDelay(pdMS_TO_TICKS(40));
      continue;
    }
    // Close a live stream from its owner task. Unmute reconnects at the live edge.
    if (stopLiveRadio) {
      if ((!muteON && !muteB) || station!=previousStation) stopLiveRadio=false;
      else {
        health = {};
        if (connected) { audio.stopSong(); connected=false; }
        vTaskDelay(pdMS_TO_TICKS(40));
        continue;
      }
    }
    if (station != previousStation) health = {};
    if (!connected && health.waiting(millis())) {
      vTaskDelay(pdMS_TO_TICKS(40));
      continue;
    }
#endif
    // printf("st %d prev %d\n",station,previousStation);
    if ((station != previousStation) || (connected == false))
    {
      printf("station no %d %s\n", station, Rname(station));
      delay(500);
      if (!audioModeRadioReady() || MuseRadioTransport::state.stopped) continue; // CHECK may have restored USB.
      audio.stopSong();
      connected = false;
      //delay(100);
      linkS = Rlink(station);
      if (!linkS || linkS[0] == 0) {
        printf("station no %d empty, skipping\n", station);
        station = normalizeStationSlot(station, 1, maxStation());
        previousStation = -1;
        vTaskDelay(50 / portTICK_PERIOD_MS);
        continue;
      }
#if ENABLE_MUSE_LMS
      radioMedia::stationStart(linkS);
      setRadioStreamInfo("", 0);
#else
      setPlaybackLabels(AudioMode::Radio, "", "", false);
#endif
      const int requestedStation = station;
      if (!audioModeRadioReady() || MuseRadioTransport::state.stopped) continue;
#if ENABLE_MUSE_LMS
      // Other source owners can invalidate this attempt while DNS or TCP blocks.
      connected = true;
      health.opened(millis(), museRadioLastWriteMs());
      const bool opened = audio.connecttohost(linkS);
#else
      audio.connecttohost(linkS);
#endif
      previousStation = requestedStation;
      if (!audioModeRadioReady()) {
        connected = false;
        continue;
      }
#if ENABLE_MUSE_LMS
      if (MuseRadioTransport::state.stopped) {
        audio.stopSong();
        connected=false;
        continue;
      }
      if (!opened) {
        connected = false;
        const auto wait = health.retry(millis());
        printf("[radio-retry] open failed, retry in %lu ms\n", (unsigned long)wait);
        continue;
      }
#endif
      refreshVolume();
      //    staEncoder.setCount(station);
      if (connected == false) delay(50);
      toDisplay = 2;
    }
    if (audioModeRadioReady() && !MuseRadioTransport::state.stopped) audio.loop();
#if ENABLE_MUSE_LMS
    // A redirect, HTTP error or EOF can stop the decoder after a successful
    // connect. A stalled socket can also stay open without producing PCM.
    const uint32_t now = millis();
    if (connected && station == previousStation && audioModeRadioReady() &&
        !stopLiveRadio && !MuseRadioTransport::state.stopped && health.due(now)) {
      const bool running = audio.isRunning();
      if (!running || health.stalled(now, museRadioLastWriteMs())) {
        connected = false;
        const auto wait = health.retry(now);
        printf("[radio-retry] %s, retry in %lu ms\n",
               running ? "no PCM" : "decoder stopped", (unsigned long)wait);
      }
    }
#endif
    vTaskDelay(1);
  }
}
///////////////////////////////////////////////////////////////////
// Task managing the audio jack
//////////////////////////////////////////////////////////////////
static void jack(void* data)
{
  while (true)
  {
    //printf("----------------- %d\n",gpio_get_level(JACK_DETECT));

    if (gpio_get_level(JACK_DETECT) == 0)
    {

      if (jackON == false)
      {
        printf("Jack ON\n");
        if (codecMutex) xSemaphoreTakeRecursive(codecMutex, portMAX_DELAY);
        MuseSpeaker::power(false);          // amp off
        ES8388_Write_Reg(29, 0x00);     // stereo
        ES8388_Write_Reg(28, 0x08);     // no phase inversion + click free power up/down
        ES8388_Write_Reg(4, 0x0C);     // Rout2/Lout2
        jackON = true;
        refreshVolume();
        if (codecMutex) xSemaphoreGiveRecursive(codecMutex);
      }
    }
    else
    {
      if (jackON == true)
      {
        printf("Jack OFF\n");
        if (codecMutex) xSemaphoreTakeRecursive(codecMutex, portMAX_DELAY);
        // refreshVolume restores the speaker only after routing the codec.
        ES8388_Write_Reg(29, 0x20);     // mono (L+R)/2
        ES8388_Write_Reg(28, 0x18);     // Right DAC phase inversion + click free power up/down
        ES8388_Write_Reg(4, 0x30);      // Rout1/Lout1
        jackON = false;
        refreshVolume();
        if (codecMutex) xSemaphoreGiveRecursive(codecMutex);
      }
    }
    delay(1000);
  }
}

////////////////////////////////////////////////////////////////////
// Status bar (Wi-Fi strength, firmware version, battery) and button hints.
// Drawn by loop() only; the battery task just measures.
////////////////////////////////////////////////////////////////////

static int wifiBars()
{
  if (WiFi.status() != WL_CONNECTED) return -1;
  const int rssi = WiFi.RSSI();
  return rssi > -60 ? 3 : rssi > -70 ? 2 : rssi > -80 ? 1 : 0;
}

static void drawWifiIcon(int bars)
{
  constexpr int x = 13, y = 16;   // centre of the arcs, at the dot
  constexpr uint16_t on = TFT_WHITE, off = 0x4208;
  tft.fillRect(0, 0, 31, STATUS_BAR_H - 1, TFT_BLACK);
  if (mode == '0') {
    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.drawString("4G", 8, 4, 2);
    return;
  }
  tft.fillCircle(x, y, 1, bars >= 0 ? on : off);
  for (int i = 0; i < 3; i++) {
    const int r = 4 + i * 3;
    tft.drawArc(x, y, r, r - 2, 135, 225, bars > i ? on : off, TFT_BLACK);
  }
}

// Three cells. light: black on the white settings portal.
static void drawBatteryIcon(int percent, bool usb, bool light = false)
{
  constexpr int bx = 282, by = 6, bw = 24, bh = 12;
  const uint16_t bg = light ? TFT_WHITE : TFT_BLACK, fg = light ? TFT_BLACK : TFT_WHITE;
  tft.fillRect(bx - 4, 0, 320 - bx + 4, STATUS_BAR_H - 1, bg);
  tft.drawRoundRect(bx, by, bw, bh, 2, fg);
  tft.fillRoundRect(bx + bw, by + 3, 3, bh - 6, 1, fg);
  if (usb) {
    // Lightning: orange while charging, green once full.
    const uint16_t c = percent >= 95 ? TFT_GREEN : 0xFD20;
    const int cx = bx + bw / 2, cy = by + bh / 2;
    tft.fillTriangle(cx - 5, cy, cx + 1, cy, cx + 1, cy + 3, c);
    tft.fillTriangle(cx - 1, cy, cx - 1, cy - 3, cx + 5, cy, c);
    return;
  }
  if (percent < 0) return;
  const int cells = percent <= 0 ? 0 : std::min(3, (percent + 32) / 33);
  const bool low = percent <= 15;
  if (low) {   // almost empty: the whole battery turns red
    tft.drawRoundRect(bx, by, bw, bh, 2, TFT_RED);
    tft.fillRoundRect(bx + bw, by + 3, 3, bh - 6, 1, TFT_RED);
  }
  const uint16_t c = low ? TFT_RED : fg;
  for (int i = 0; i < cells; i++) tft.fillRoundRect(bx + 2 + i * 7, by + 2, 6, bh - 4, 1, c);
}

static void drawPortalBattery()
{
  drawBatteryIcon(batteryPercent.load(), batteryOnUsb.load(), false);
}

// The current source, centred in the status bar.
static void drawStatusSource(int source)
{
  tft.fillRect(60, 0, 200, STATUS_BAR_H - 1, TFT_BLACK);
#if ENABLE_MUSE_LMS
  if (sendspinCompact) {
    char label[24];
    snprintf(label,sizeof label,"Sendspin PIN  %s",sendspinDigits);
    tft.setTextDatum(TC_DATUM);
    tft.setTextColor(TFT_YELLOW,TFT_BLACK);
    tft.drawString(label,160,4,2);
    return;
  }
#endif
  if (source < 0) return;
  tft.setTextDatum(TC_DATUM);
  tft.setTextColor(uiAccent(), TFT_BLACK);
  tft.drawString(playbackSourceLabel(static_cast<AudioMode>(source)), 160, 4, 2);
}

static void drawStatusBar(bool force)
{
#if MUSE_LVGL
  static int lastVol=-1,lastSource=-1;
  static auto lastMic=MuseMicIcon::State::Off;
  static uint32_t checkedAt=0;
  static int lastLevel=-2,lastBars=-3;
  static bool lastUsb=false;
  const auto& duplex=MuseDuplex::control;
  const auto mic=MuseMicIcon::select(MuseHA::wakeListening(),duplex.mode==MuseDuplex::Mode::Mic,
        duplex.streaming,duplex.frames.load(),MuseHA::micSending(),usbMicInUse());
  const int source=statusSource.load(), percent=batteryPercent.load(), volume=vol;
  const bool usb=batteryOnUsb.load();
  if(!force && source==lastSource && mic==lastMic && volume==lastVol && millis()-checkedAt<2000)return;
  checkedAt=millis();
  const int bars=mode=='0'?-2:wifiBars();
  if(!force && source==lastSource && mic==lastMic && volume==lastVol &&
       bars==lastBars && percent==lastLevel && usb==lastUsb)return;
  char pin[28]{};
  if(sendspinCompact)snprintf(pin,sizeof pin,"Sendspin PIN %s",sendspinDigits);
  const char* label=sendspinCompact?pin:source<0?"":playbackSourceLabel(static_cast<AudioMode>(source));
  MusePanel::bar(bars,percent,usb,int(mic),label,(volume*100+maxVol/2)/maxVol);
  lastMic=mic;lastVol=volume;lastSource=source;lastBars=bars;lastLevel=percent;lastUsb=usb;
#else
  static uint32_t checkedAt = 0;
  static int shownBars = -2, shownBattery = -2, shownSource = -2;
  const int source = statusSource.load();
  if (force) {
    tft.setRotation(1);
    tft.fillRect(0, 0, 320, STATUS_BAR_H, TFT_BLACK);
    tft.drawFastHLine(0, STATUS_BAR_H - 1, 320, 0x2104);
  }
  if (force || source != shownSource) drawStatusSource(source);
  shownSource = source;
#if ENABLE_MUSE_LMS
  // Sampling and sharing can change faster than the Wi-Fi/battery poll.
  static auto lastMic = MuseMicIcon::State::Off;
  const auto& duplex = MuseDuplex::control;
  const auto mic = MuseMicIcon::select(MuseHA::wakeListening(),
      duplex.mode == MuseDuplex::Mode::Mic, duplex.streaming, duplex.frames.load(),
      MuseHA::micSending(), usbMicInUse());
  if (force || mic != lastMic) MuseMicIcon::draw(tft, mic, 33, 1);
  lastMic = mic;
#endif
  if (!force && millis() - checkedAt < 2000) return;
  checkedAt = millis();
  const int bars = wifiBars();
  const int percent = batteryPercent.load();
  const bool usb = batteryOnUsb.load();
  const int battery = usb ? (percent >= 95 ? 101 : 100) :
                      percent <= 0 ? percent : std::min(3, (percent + 32) / 33) * 2 + (percent <= 15);
  if (force || bars != shownBars) drawWifiIcon(bars);
  if (force || battery != shownBattery) drawBatteryIcon(percent, usb);
  shownBars = bars;
  shownBattery = battery;
#endif
}

// What buttons 1, 2, 3 do, above each of them: the presets they play, or
// the browser moves. CHECK is the tick in the status bar.
enum FooterHints : int { HINTS_PRESETS, HINTS_BROWSER, HINTS_SETTINGS, HINTS_LMS };
static void drawFooterHints(int mode)
{
  static const char* const labels[][3] = {{"", "", ""}, {"Home", "Playing", "Back"}, {"Exit", "Select", "Back"},
                                          {"Menu", "Previous", "Next"}};
#if MUSE_LVGL
  char items[3][RADIO_NAME_MAX]{};
  for(int i=0;i<3;i++)snprintf(items[i],sizeof items[i],"%s",mode==HINTS_PRESETS?Rname(i):labels[mode][i]);
  MusePanel::hints(items[0],items[1],items[2],mode==HINTS_PRESETS&&statusSource==int(AudioMode::Radio)?station:-1);
#else
  tft.setRotation(1);
  tft.fillRect(0, BODY_BOTTOM, 320, 240 - BODY_BOTTOM, TFT_BLACK);
  tft.setTextDatum(TC_DATUM);
  tft.setTextColor(0x8410, TFT_BLACK);
  for (int i = 0; i < 3; i++) {
    String name = mode != HINTS_PRESETS ? String(labels[mode][i]) : String(Rname(i));
    if (name.length() > 16) name = name.substring(0, 15) + ".";
    tft.drawString(name.length() ? name : String("Preset ") + (i + 1), 63 + i * 97, FOOTER_Y + 6, 1);
  }
#endif
}

////////////////////////////////////////////////////////////////////
// Task measuring the battery
////////////////////////////////////////////////////////////////////
static void battery(void* data)
{
#define nominalVal 2700
#define alertVal  350
#define zeroVal   2000

  int adcValue;

  while (true)
  {
    adcValue = analogRead(BAT_GAUGE_PIN) - zeroVal;
    /*
       printf("adcValue = %d\n", adcValue);
       tft.fillRect(140, 50, 30, 20, TFT_BLACK);
       tft.setCursor(140, 50);
       tft.println(adcValue);
    */
    batteryPercent.store(std::max(0, std::min(100, adcValue * 100 / (nominalVal - zeroVal))));
    batteryOnUsb.store(gpio_get_level(USB_DETECT) == 1);
    delay(5000);
  }
}
//////////////////////////////////////////////////////////////////////
// Task monitoring the IR remote
////////////////////////////////////////////////////////////////////////
static void enqueueRemote(const MuseRemote::Event& event)
{
  if (event.key != MuseRemote::Key::None) xQueueSend(remoteEvents, &event, 0);
}

static void remote(void*)
{
  // Static internal storage remains valid while the hardware capture is armed.
  static rmt_data_t symbols[48];
  static size_t count;
  MuseRemote::Decoder decoder;
  bool armed = false;
  for (;;) {
    const uint32_t now = millis();
    const bool ready=armed && rmtReceiveCompleted(IR);
    const uint32_t raw=ready?MuseRemote::nec(symbols,count):0;
    MuseRemote::Key mapped=MuseRemote::Key::None;
#if ENABLE_MUSE_NETWORK_AUDIO && ENABLE_MUSE_LMS
    if (MuseRemote::readFrame(raw,mapped)) decoder.cancel();
    else
#endif
    {
      enqueueRemote(decoder.poll(now));
      if (raw) enqueueRemote(decoder.frame(now,raw,raw==MuseRemote::repeatCode,mapped));
      else if (ready) decoder.cancel();
    }
    if (ready) armed=false;
    if (!armed) {
      count = RMT_SYMBOLS_OF(symbols);
      armed = rmtReadAsync(IR, symbols, &count);
    }
    delay(10);
  }
}

// Task managing display on/off
////////////////////////////////////////////////////////////////////////
static void displayONOFF(void* data)
{
  (void)data;
  MuseIdle::Policy policy;
  MuseIdle::Source activity;
  while (true)
  {
    // Poll only the current output owner. A connected client, an idle
    // session, a charging cable or microphone capture is not playback.
    const auto source = audioModeCurrent();
    bool lmsPage = false, lmsPaused = false;
#if ENABLE_MUSE_LMS
    lmsPage = lmsPageSelected.load();
    lmsPaused = source == AudioMode::Lms && muse_lms_paused();
#endif
    const bool playing = activity.poll(source, audioPlaybackSnapshot(source, millis()).receivingPcm,
        usbAudioTakeSignal(), MuseRadioTransport::state.stopped.load(), lmsPage, lmsPaused);
    displayPlaying = playing;
    const int mode = uiSettings.idleMode;
    const int seconds = screenTimeoutSeconds(batteryOnUsb.load() ? uiSettings.screenOffUsb
                                                                  : uiSettings.screenOffBattery);
    // Menus close themselves after 30 s; keep them lit until then.
    bool menu = settingsMenuOpen.load() || captivePortalApReady;
#if ENABLE_MUSE_LMS
    menu = menu || ampNoticeVisible.load() || sendspinCodeVisible.load() || lmsBrowserIsOpen() || MuseHA::active() || MuseDuplex::control.mode!=MuseDuplex::Mode::Off;
#ifdef MUSE_RECOVERY_B
    menu = menu || museUpdateOwnsDial();
#endif
#endif
#if ENABLE_MUSE_LMS
    if (mode == MuseIdle::Playback)
      menu = menu || alarmSounding.load() || MuseHA::timerCount() != 0;
#endif
    const bool forced = screenForceIdle.exchange(false);
    if (menu && !forced) screenActivityMs.store(millis());
    const auto input = screenActivityMs.load();
    const uint32_t now = millis();
    const auto decision = policy.tick(mode, now, now - input, seconds, playing, menu, forced, screenLit());
    int state = SCREEN_ON;
    const int next = uiSettings.clock ? SCREEN_CLOCK : SCREEN_OFF;
    if (decision == MuseIdle::Wake && mode == MuseIdle::Playback && !screenLit()) displayON();
    if (decision == MuseIdle::Dim && (forced || input == screenActivityMs.load()) &&
        screenState.compare_exchange_strong(state, next)) {
      printf("Screen %s (%s)\n", next == SCREEN_CLOCK ? "clock" : "off",
             forced ? "sleep" : mode == MuseIdle::Playback ? "playback idle" : "inactivity");
    }
    state = screenState.load();
    // Asserted every pass: brightness changes apply at once.
    if (state == SCREEN_ON) backlightOn();
    else backlightPercent(state == SCREEN_CLOCK ? kClockBacklightPercent : 0);
    delay(250);
  }
}
////////////////////////////////////////////////////////////////////
// retrieve display after interrupting Settings or Donate
////////////////////////////////////////////////////////////////////
void retrieveDisplay(void)
{

  // Black screen: loop() draws the status bar and the button hints.
  tft.setRotation(1);
  tft.fillScreen(TFT_BLACK);
  statusBarDirty = true;
  footerDirty = true;

  // restart battery display and display on/off
  startPeripheralTask(battery, "battery", batteryH);
  startPeripheralTask(displayONOFF, "displayONOFF", displayONOFFH);
  // write station name
  tft.setRotation(1);
#if MUSE_LVGL
  MusePanel::message("Radio",Rname(station),"Connecting...");
#else
  tft.fillRect(80, 90, 240, 60, TFT_BLACK);
  tft.setTextColor(TFT_STATION);
  tft.setTextDatum(TC_DATUM);
  tft.drawString(Rname(station), 180, 105, 4);
#endif
  jaugeB = false; // The playback renderer restores all controls together.

}



// Both the first boot and the Settings entry use one nonblocking editor.
void settings(void) { startWifiCaptivePortal(); }

// init WiFi credentials using Improv
////////////////////////////////////////////////////////////////////////
ImprovWiFi improvSerial(&USBSerial);

void WiFiConnected(const char *ssid, const char *password)
{
  //  printf("%s   %s\n", ssid, password);
  saveWifiCredential(ssid, password);
  stopRuntimeTasksForSettings();
  drawRestartingScreen();

  delay(1000);
  esp_restart();
  /*
    backlightOn();
    tft.fillScreen(TFT_NAVY);
    tft.setTextDatum(TC_DATUM);
    tft.setTextColor(TFT_GREEN);
    tft.drawString("Settings modified!", 150, 85, 4);
    tft.setTextColor(TFT_RED);
    tft.drawString("Please, restart!", 150, 125, 4);
    tft.setTextColor(TFT_YELLOW);
    tft.drawString("(power switch => OFF/ON)", 150, 155, 2);
    for(;;);
  */
}
static void improvWiFiInit(void* data)
{
  improvSerial.setDeviceInfo(ImprovTypes::ChipFamily::CF_ESP32_S3, "Radio", MUSE_IMPROV_VERSION, "Raspiaudio Radio");
  improvSerial.onImprovConnected(WiFiConnected);
  delay(500);
  while (true)
  {
    improvSerial.handleSerial();
    vTaskDelay(10 / portTICK_PERIOD_MS); // Use FreeRTOS delay
  }
}

//////////////////////////////////////////////////////////////////////////////////////////////////
// .ota bin loading
//////////////////////////////////////////////////////////////////////////////////////////////////
void loadLastOTA(void)
{
  delay(1000);
  // Configure custom Root CA
  tft.fillRect(0, 0, 320, 240, TFT_BLACK);
  tft.setTextColor(TFT_RED);
  tft.setTextDatum(TC_DATUM);
  tft.drawString("Loading last binary...", 180, 105, 4);
  ota.setCACert(root_ca);
  printf("6\n");
  printf("Initializing OTA storage\n");
  if ((ota_err = ota.begin()) != Arduino_ESP32_OTA::Error::None)
  {
    printf  ("Arduino_ESP_OTA::begin() failed with error code: %d\n", (int)ota_err);
    return;
  }
  printf("7\n");

  printf("Starting download to flash ...\n");
  int const ota_download = ota.download(OTA_FILE_LOCATION);
  if (ota_download <= 0)
  {
    printf  ("Arduino_ESP_OTA::download failed with error code: %d\n ", ota_download);
    return;
  }
  printf  ("%d bytes stored \n", ota_download);


  printf("Verify update integrity and apply ...\n");
  if ((ota_err = ota.update()) != Arduino_ESP32_OTA::Error::None)
  {
    printf  ("ota.update() failed with error code: %d\n ", (int)ota_err);
    return;
  }

  printf("Performing a reset after which the bootloader will start the new firmware.\n");
  drawRestartingScreen();
  delay(2000); // Make sure the serial message gets out before the reset.
  ota.reset();
}

/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
void setup() {
  debugLogInit();
  extern void startOnlineServices();

#if ENABLE_MUSE_NETWORK_AUDIO
  // Prefer PSRAM for general allocations. DMA and internal-task requests still
  // use the internal heap through their explicit memory capabilities.
  if (psramFound()) heap_caps_malloc_extmem_enable(0);
#endif
#if !ENABLE_USB_AUDIO
  USBSerial.begin(115200);
#endif
  debugPrintf("Boot reset_reason=%d heap=%u internal=%u psram=%u\n",
              (int)esp_reset_reason(),
              (unsigned)ESP.getFreeHeap(),
              (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
              (unsigned)ESP.getFreePsram());
  debugPrintf("PSRAM: %s, size=%u, free=%u\n",
              psramFound() ? "yes" : "no",
              (unsigned)ESP.getPsramSize(),
              (unsigned)ESP.getFreePsram());

  codecMutex = xSemaphoreCreateRecursiveMutex();
  if (codecMutex == nullptr) {
    debugPrintf("Codec mutex allocation failed; restarting.\n");
    delay(2000);
    ESP.restart();
  }
  audioModeBegin(1500);
#if ENABLE_USB_AUDIO
  usbAudioStartUsbDebugOnly();
#endif

#if !ENABLE_USB_AUDIO
  // Start the Improv Wi-Fi over Serial task immediately
  xTaskCreatePinnedToCore(improvWiFiInit, "improvWiFiInit", 5000, NULL, 5, &improvWiFiInitH, 1);

  // Small delay to ensure Improv Serial is ready
  vTaskDelay(100 / portTICK_PERIOD_MS);
#endif

  /////////////////////////////////////////////////////
  // Little FS init
  /////////////////////////////////////////////////////
  littleFsMounted = LittleFS.begin(false);
  if (!littleFsMounted) {
    debugPrintf("LittleFS initialisation failed; preserving data and restarting.\n");
    delay(5000);
    ESP.restart();
  }
  debugPrintf("LittleFS: used=%u total=%u bytes\n",
              (unsigned)LittleFS.usedBytes(), (unsigned)LittleFS.totalBytes());
  recoverStoredFiles();
  loadUsbDisplayProfilePreference();
  ensureLocalRadioData();
  if (!reloadRadioPresetCache()) {
    debugPrintf("No valid local radio preset; restoring defaults.\n");
    if (!writeDefaultPresets() || !reloadRadioPresetCache()) {
      debugPrintf("Radio preset storage failed; restarting.\n");
      delay(5000);
      ESP.restart();
    }
  }

  //////////////////////////////////////////////////
  //Encoders init
  //////////////////////////////////////////////////
  ESP32Encoder::useInternalWeakPullResistors = puType::up;
  volEncoder.attachHalfQuad(ENC_B1, ENC_A1);
  staEncoder.attachHalfQuad(ENC_A2, ENC_B2);

  ///////////////////////////////////////////////////////
  // init gpios
  ///////////////////////////////////////////////////////
  //gpio_reset_pin
  gpio_reset_pin(CLICK1);
  gpio_reset_pin(CLICK2);
  gpio_reset_pin(JACK_DETECT);
  gpio_reset_pin(USB_DETECT);
  gpio_pullup_dis(USB_DETECT);
  gpio_pulldown_dis(USB_DETECT);
  gpio_reset_pin(EN_4G);
  gpio_reset_pin(PA);
  gpio_reset_pin(backLight);

  //gpio_set_direction
  gpio_set_direction(CLICK1, GPIO_MODE_INPUT);
  gpio_set_direction(CLICK2, GPIO_MODE_INPUT);
  gpio_set_direction(JACK_DETECT, GPIO_MODE_INPUT);
  gpio_set_direction(USB_DETECT, GPIO_MODE_INPUT);

  gpio_set_direction(EN_4G, GPIO_MODE_OUTPUT);
  gpio_set_direction(PA, GPIO_MODE_OUTPUT);
  gpio_set_direction(backLight, GPIO_MODE_OUTPUT);
  gpio_set_level(backLight, 0);   // dark until the logo is drawn: no snow from the panel's memory

  //gpio_set_pull_mode
  gpio_set_pull_mode(CLICK1, GPIO_PULLUP_ONLY);
  gpio_set_pull_mode(CLICK2, GPIO_PULLUP_ONLY);
  gpio_set_pull_mode(JACK_DETECT, GPIO_PULLUP_ONLY);

  gpio_set_pull_mode(EN_4G, GPIO_PULLUP_ONLY);
  initAdcButtons();

  //////////////////////////////////////////////////////
  // request to load the last version
  //////////////////////////////////////////////////////
  delay(100);
  BOTA = false;
  if (gpio_get_level(CLICK1) == 0) BOTA = true;

  ///////////////////////////////////////////////////////
  // to run the Factory Test
  //////////////////////////////////////////////////////
  if (gpio_get_level(CLICK2) == 0) FactoryTest();

  forceTftPowerOn();
  tft.init();
  backlightPercent(0);   // init lights the panel before anything is drawn



  // Radio & more is Wi-Fi only. The legacy /mode file is intentionally ignored.
  mode = '1';
  //////////////////////////////////////////////////////
  //Screen init
  //////////////////////////////////////////////////////
  debugPrintf("screen init...\n");
  //  tft.init();
  tft.setRotation(1);
#if MUSE_LVGL
  if (!MusePanel::begin(tft)) {
    debugPrintf("LVGL allocation failed\n");
    tft.fillScreen(TFT_BLACK);
    tft.setTextColor(TFT_WHITE,TFT_BLACK);
    tft.drawString("Display unavailable. Restart Muse.",8,100,2);
  }
#endif
#if ENABLE_MUSE_LMS
  if (auto* startup = MuseStartup::load()) {
    const bool swap = tft.getSwapBytes();
    tft.setSwapBytes(false);
    tft.pushImage(0, 0, 320, 240, startup);
    tft.setSwapBytes(swap);
    free(startup);
    debugPrintf("Custom startup image 320x240\n");
  } else
#endif
  {
#if MUSE_LVGL
    MusePanel::logo(version);
#else
    tft.fillScreen(TFT_WHITE);
    drawImage("/Raspiaudio.png", 0, 0);
    tft.setTextColor(TFT_WHITE);
    tft.drawString(version, 308 - tft.textWidth(version, 2), 220, 2);
#endif
  }
  backlightOn();
  delay(2000);

  bool usbAudioStartedEarly = false;
#if ENABLE_USB_AUDIO
  debugPrintf("Starting USB audio/debug before WiFi portal\n");
  initAudioHardware();
#if ENABLE_USB_DISPLAY
  usbDisplayBegin(tft, handleUsbDisplayEvent);
#endif
  usbAudioBegin(audio, handleUsbAudioEvent);
  usbAudioStartedEarly = true;
#endif

  {
    debugPrintf("WiFi\n");
    gpio_set_level(EN_4G, 0);
  }
  ////////////////////////////////////////////////
  // WiFi init
  ////////////////////////////////////////////////
  started = false;
  bool wifiSetupPortalNeeded = false;
#if ENABLE_MUSE_NETWORK_AUDIO
  // Leave internal DMA-capable memory available for concurrent audio services.
  WiFi.useStaticBuffers(false);
#else
  WiFi.useStaticBuffers(true);
#endif
  WiFi.persistent(false);
#if ENABLE_MUSE_NETWORK_AUDIO && ENABLE_USB_DEBUG_CDC
  museImprovBegin(saveWifiCredential, MUSE_IMPROV_VERSION);
#endif
#if ENABLE_MUSE_NETWORK_AUDIO
  registerSetupRoutes();
  museSystemWebRegister();
#endif
  WifiCred wifiList[WIFI_MAX_NETWORKS];
  int wifiCount = loadWifiList(wifiList, WIFI_MAX_NETWORKS);
  if (wifiCount == 0) {
    debugPrintf("No WiFi credentials; starting background portal and continuing USB services\n");
    wifiSetupPortalNeeded = true;
  } else {
    WiFi.mode(WIFI_STA);
    wifiMultiFromList(wifiMulti, wifiList, wifiCount);
  }
  WiFi.onEvent([](arduino_event_id_t, arduino_event_info_t info) {
    wifiJoinReport.disconnected(info.wifi_sta_disconnected.reason);
  }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  BootJoin bootJoin;
  wifiJoinReport.start();
  const bool wifiJoined = !wifiSetupPortalNeeded && MuseJoin::join(bootJoin,wifiList,wifiCount);
  const int joinReason=wifiJoinReport.finish();
  // Arm before provisioning and consume only after Wi-Fi actually joins.
  // Existing owners with saved networks can replay the guide from Settings.
  const int tourMarker=loadStoredInt("/btnGuide",-1,1,2);
  const int nextTourMarker=MuseTour::nextMarker(tourMarker,wifiCount==0,wifiJoined);
  if(nextTourMarker!=tourMarker && saveStoredInt("/btnGuide",nextTourMarker))
    firstTourPending=nextTourMarker==MuseTour::Seen;
  if (!wifiSetupPortalNeeded && !wifiJoined) {
    MuseJoin::format(wifiFailText,sizeof wifiFailText,joinReason);
    debugPrintf("WiFi failed: %s\n", wifiFailText);
  }
  if (wifiJoined) {
#if !ENABLE_USB_AUDIO
    USBSerial.print("WiFi connected: ");
    USBSerial.print(WiFi.SSID());
    USBSerial.print(" ");
    USBSerial.println(WiFi.RSSI());
#else
    debugPrintf("WiFi connected: %s %d\n", WiFi.SSID().c_str(), WiFi.RSSI());
#endif
    started = true;
    // For the idle clock. Central European time, summer time included.
    configTzTime(timeZonePosix(uiSettings.timeZone), "pool.ntp.org", "time.google.com");

    ////////////////////////////////////////////////////////////////
    //last version .ota loading
    ////////////////////////////////////////////////////////////////
    if (BOTA == true)loadLastOTA();

    fetchStationList();


  }
  else {
    if (!wifiSetupPortalNeeded) {
      debugPrintf("WiFi not connected (status %d); starting background portal, retrying the saved networks\n",
                  (int)WiFi.status());
      wifiSetupPortalNeeded = true;
    }
  }

  if (wifiSetupPortalNeeded) {
    startWifiCaptivePortalBackground();
    waitCaptivePortalStartup(6000);
  }

  //  delay(2000);
  ///////////////////////////////////////////////////////////////
  // Audio init
  //////////////////////////////////////////////////////////////
  initAudioHardware();
  usbDisplayBegin(tft, handleUsbDisplayEvent);
#if ENABLE_USB_AUDIO
  if (!usbAudioStartedEarly) {
    usbAudioBegin(audio, handleUsbAudioEvent);
  }
#else
  (void)usbAudioStartedEarly;
#endif

  ///////////////////////////////////////////////////////////////
  // recovering params (station & vol)
  ///////////////////////////////////////////////////////////////

  station = loadStoredInt("/station", 0, 0, RADIO_PRESET_MAX - 1);
  for (const auto& s : kStoredSettings) if(s.path) uiSettings.*s.field = loadStoredInt(s.path, uiSettings.*s.field, 0, s.max);
  loadAlarmRecord();
  storedSettings = uiSettings;
  MuseMix::enabled=uiSettings.fade;
  MuseMix::analog=uiSettings.meters;
  applyTimeZone();
  uiSetTheme(uiSettings.theme);
#if ENABLE_MUSE_LMS
  lmsLevel = loadStoredInt("/lmsvol", 0, 0, maxVol);
#endif
  vol = loadStoredInt(volumePath, -1, 0, maxVol);
  if (vol < 0) {
    // Older firmware can still read /volume on rollback.
    vol = MuseVolume::fromLegacy(loadStoredInt("/volume", 15, 0, MuseVolume::oldMaximum));
  }
#if ENABLE_MUSE_NETWORK_AUDIO
  museEqualizerLoad();
#if ENABLE_MUSE_LMS
  MuseSpeaker::begin();
#endif
#endif
  MS = maxStation() - 1;
  if (MS < 0) {
    writeDefaultPresets();
    reloadRadioPresetCache();
    MS = maxStation() - 1;
  }
  if (station < 0 || station > MS || !stationSlotHasUrl(station)) {
    station = normalizeStationSlot(0, 1, MS + 1);
    saveStoredInt("/station", station);
  }
  previousStation = -1;
  printf("station = %d    vol = %d\n", station, vol);
  // volume encoder init
  V = vol * pos360 / maxVol;
  volEncoder.setCount(V);
  PV = V;
  refreshVolume();
  if (started && WiFi.status() == WL_CONNECTED) {
    startOnlineServices();
  } else {
    debugPrintf("WiFi offline; delaying Spotify/AirPlay until credentials are configured\n");
  }
  // station encoder init
  staEncoder.setCount(station * 2);
  S = VS = station * 2;

  ////////////////////////////////////////////////////////////////
  // draw "wallpaper screen" and internet
  ////////////////////////////////////////////////////////////////
  if (!(wifiSetupPortalNeeded && captivePortalApReady)) {
    // Black screen: loop() draws the status bar and the button hints.
    tft.setRotation(1);
    tft.fillScreen(TFT_BLACK);
    statusBarDirty = true;
    footerDirty = true;
  }
  toDisplay = 0;
  displayON();
  Bdonate = false;
  /////////////////////////////////////////////////////////////////////////
  // Starting tasks
  /////////////////////////////////////////////////////////////////////////
  // Task playing radio station (core 0)
  xTaskCreatePinnedToCore(playRadio, "radio", 5000, NULL, 5, &radioH, 0);
  // Task managing buttons  (core 1)
  startPeripheralTask(keyb, "keyb", keybH);
  // Task monitoring the battery
  startPeripheralTask(battery, "battery", batteryH);
  // Task managing the jack switch
  startPeripheralTask(jack, "jack", jackH);
  // Task managing the IR remote
  remoteEvents = xQueueCreate(8, sizeof(MuseRemote::Event));
  if (remoteEvents && rmtInit(IR, RMT_RX_MODE, RMT_MEM_NUM_BLOCKS_1, 1000000) &&
      rmtSetRxMaxThreshold(IR, 12000)) {
    startPeripheralTask(remote, "remote", remoteH);
  } else Serial.println("IR receiver unavailable");
  // Task managing display turn on:turn off
  startPeripheralTask(displayONOFF, "displayONOFF", displayONOFFH);
}


// ---- Settings menu: CHECK held for 1.2 s------------------------------------
// A list over the body like the LMS browser. The lower knob moves and a click
// selects; buttons 1/2/3 are Exit/Select/Back, a CHECK tap exits.
static SettingsMenu settingsMenu;
static bool settingsRepaint = false;
static uint32_t settingsInputMs = 0;
constexpr uint32_t kSettingsIdleCloseMs = 30000;

// Writes only the values that differ from what is stored: each LittleFS
// write blocks the loop (and the screen) for a noticeable time.
// Returns how many values differ; with check, writes nothing.
static int saveUiSettings(bool check = false)
{
  int differ = 0;
  bool changedRecord=false;
  for (const auto& s : kStoredSettings) {
    const int value = uiSettings.*s.field;
    if (value == storedSettings.*s.field) continue;
    differ++;
    if (!s.path) changedRecord=true;
    else if (!check && saveStoredInt(s.path, value)) storedSettings.*s.field = value;
  }
  if (!check && changedRecord) {
    String record;
    if (!record.reserve(64)) return differ;
    for (const auto& item:kStoredSettings) if (!item.path) {
      record+=String(uiSettings.*item.field);
      record+=',';
    }
    if (writeTextAtomically("/alarm36",record))
      for (const auto& item:kStoredSettings) if (!item.path) storedSettings.*item.field=uiSettings.*item.field;
  }
  return differ;
}

// "Saving..." in the menu's title bar while a value is written, and a
// moment after, so a fast save still shows.
static void drawSettingsMenu();
static uint32_t savingShownUntil = 0;
static void saveUiSettingsShown()
{
  if (!saveUiSettings(true)) return;
  if (settingsMenuOpen.load()) {
    settingsMenu.setStatus("Saving...");
    drawSettingsMenu();
    savingShownUntil = millis() + 600;
  }
  saveUiSettings();
}

// "Last used" for the start-up source: what CHECK last selected.
static void rememberSource(int startupSource)
{
  if (loadStoredInt("/lastsrc", -1, 0, kStartupSourceCount - 1) != startupSource)
    saveStoredInt("/lastsrc", startupSource);
}

static uint32_t sleepAtMs = 0;   // the sleep timer, 0 = off

// Removes every stored network, then restarts into the Wi-Fi setup portal.
static void forgetWifiAndRestart()
{
  printf("Forget Wi-Fi: removing stored networks\n");
  for (const char* path : {WIFI_JSON_PATH, WIFI_JSON_PATH ".bak", WIFI_JSON_PATH ".tmp", "/ssid", "/pwd"})
    LittleFS.remove(path);
  WiFi.disconnect(true, true);   // the driver's own copy too
  drawRestartingScreen();
  delay(1000);
  esp_restart();
}

static void resetStationKnob()
{
  staEncoder.setCount(station * 2);
  S = VS = station * 2;
  CLICK2B = false;
}

#if ENABLE_MUSE_LMS
// Preview in RAM while turning the dial. Coalesce successive steps into one
// NVS save and flush immediately on confirmation or any exit from Settings.
static MuseEqualizerSettings savedSound;
static bool soundPending = false;
static uint32_t soundChangedAt = 0;

static void saveMenuSound()
{
  if (!soundPending) return;
  soundPending = false;
  if (museEqualizerSave(uiSettings.sound)) {
    savedSound = uiSettings.sound;
    return;
  }
  museEqualizerPreview(savedSound);
  uiSettings.sound = savedSound;
  uiSettings.custom = museEqualizerCustom();
  settingsMenu.restoreSound(savedSound, uiSettings.custom);
  settingsMenu.setStatus("Save failed");
  savingShownUntil = millis() + 1800;
  printf("Sound profile save failed\n");
}
#endif

#if ENABLE_MUSE_LMS
// A server pairing request is independent of audio ownership. Keep the
// controls working and leave interactive pages visible, using their header.
static bool serviceSendspinCode(bool roomForCard)
{
  static bool card=false;
  char digits[7];
  const bool active=MuseGroupLink::externalCode(digits);
  const bool changed=memcmp(digits,sendspinDigits,sizeof digits)!=0;
  if (changed) {
    memcpy(sendspinDigits,digits,sizeof digits);
    sendspinCodeVisible.store(active);
    if (active) displayON();
  }
  const bool compact=active && !roomForCard;
  if (compact!=sendspinCompact || (compact && changed)) statusBarDirty=true;
  sendspinCompact=compact;
  if (!active || !roomForCard) {
    // The usual playback renderer repaints on return from a covered frame.
    card=false;
    return false;
  }
  if (card && !changed) return true;
  card=true;
  const uint16_t bg=0x10E4;
#if MUSE_LVGL
  MusePanel::pin(sendspinDigits);
#else
  tft.setRotation(1);
  tft.fillRect(0,STATUS_BAR_H,320,218-STATUS_BAR_H,TFT_BLACK);
  tft.fillRoundRect(7,30,306,182,12,bg);
  tft.setTextDatum(MC_DATUM);
  tft.setTextPadding(0);
  tft.setTextColor(TFT_CYAN,bg);
  tft.drawString("Sendspin pairing",160,54,4);
  tft.setTextColor(TFT_WHITE,bg);
  tft.drawString("Enter this code in Music Assistant",160,83,2);
  tft.setTextSize(2);
  tft.drawString(sendspinDigits,160,132,4);
  tft.setTextSize(1);
  tft.setTextColor(TFT_CYAN,bg);
  tft.drawString("Only if you requested pairing",160,187,2);
#endif
  return true;
}

// A physical power cycle is a user action. Never reset or pause audio here.
static bool serviceAmpNotice(bool available)
{
  static int pending=-1;
  static uint32_t shownAt=0;
  const int change=MuseSpeaker::takeNotice();
  if (MuseSpeaker::valid(change)) {
    pending=change;
    ampNoticeVisible=false;
    displayON();
  }
  if (!available) {
    ampNoticeVisible=false;
    return false;
  }
  if (pending<0) {
    if (ampNoticeVisible && millis()-shownAt>=12000U) ampNoticeVisible=false;
    return ampNoticeVisible.load();
  }

  const int mode=pending;
  pending=-1;
  shownAt=millis();
  ampNoticeVisible=true;
  displayON();
  settingsRepaint=true;
  const uint16_t bg=0x10E4;
#if MUSE_LVGL
  MusePanel::notice(MuseSpeaker::label(mode),mode==MuseSpeaker::ClassD?"Default":"Experimental");
#else
  tft.setRotation(1);
  tft.fillRect(0,STATUS_BAR_H,320,218-STATUS_BAR_H,TFT_BLACK);
  tft.fillRoundRect(7,30,306,182,12,bg);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_CYAN,bg);
  tft.drawString(MuseSpeaker::label(mode),160,51,4);
  tft.setTextColor(TFT_WHITE,bg);
  tft.drawString(mode==MuseSpeaker::ClassD ? "Default" : "* Experimental",160,75,2);
  tft.drawFastHLine(29,91,262,0x3250);
  tft.drawString("Use the rear ON/OFF switch",160,109,2);
  tft.setTextColor(TFT_YELLOW,bg);
  tft.drawString("Switch OFF",160,135,4);
  tft.drawString("Wait 5 seconds",160,164,4);
  tft.setTextColor(TFT_WHITE,bg);
  tft.drawString("Switch back ON",160,193,4);
  tft.setTextDatum(TL_DATUM);
#endif
  return true;
}
#endif

static void openSettingsMenu()
{
#if ENABLE_MUSE_LMS
  ampNoticeVisible=false;
  lmsBrowserClose();
#endif
  modSta = false;
  audioInfoVisible = false;
  resetStationKnob();
  checkTapPending.store(false);
#if ENABLE_MUSE_LMS
  uiSettings.speakerMode=MuseSpeaker::mode();
  savedSound = uiSettings.sound = museEqualizerSettings();
  uiSettings.custom = museEqualizerCustom();
  soundPending = false;
  const unsigned c=MuseHA::wakeConfig();
  uiSettings.word=MuseWake::keyword(c);
  uiSettings.sensitivity=MuseWake::level(c);
  uiSettings.follow=MuseWake::follow(c);
  uiSettings.wakeSound=MuseWake::sound(c);
  uiSettings.action=MuseWake::action(c);
  uiSettings.armed=MuseHA::wakeArmed();
  uiSettings.ha=MuseHA::connected();
  uiSettings.paired=MuseDuplex::control.paired.load();
#endif
  settingsMenu.open(uiSettings);
#if ENABLE_MUSE_LMS
  settingsMenu.setUsbConnected(muse_usb_host_connected());
#endif
#if ENABLE_MUSE_LMS
  settingsMenu.room.kept=MuseRoom::saved();
#endif
  settingsInputMs = millis();
  settingsRepaint = true;
  settingsMenuOpen.store(true);
  displayON();
  printf("Settings menu opened\n");
}

static void closeSettingsMenu()
{
#if ENABLE_MUSE_LMS
  Multiroom::close(settingsMenu.multi);
  MuseRoom::cancel();
  saveMenuSound();
#endif
  if (!settingsMenuOpen.exchange(false)) return;
  saveUiSettings();
  resetStationKnob();
  tft.setRotation(1);
  tft.fillRect(0, STATUS_BAR_H, 320, BODY_BOTTOM - STATUS_BAR_H, TFT_BLACK);
  statusBarDirty = true;
  footerDirty = true;
  printf("Settings menu closed\n");
}

static void applyScreenSettings(int previousSleep)
{
  if (strcmp(getenv("TZ") ? getenv("TZ") : "", timeZonePosix(uiSettings.timeZone))) applyTimeZone();
  MuseMix::enabled=uiSettings.fade;
  MuseMix::analog=uiSettings.meters;
  if (uiSettings.sleepTimer != previousSleep) {
    const int minutes = sleepTimerMinutes(uiSettings.sleepTimer);
    sleepAtMs = minutes ? millis() + uint32_t(minutes) * 60000 : 0;
    if (!sleepAtMs) sleepAtMs = minutes ? 1 : 0;
    printf("Sleep timer: %d min\n", minutes);
  }
  if (uiSettings.theme != uiTheme()) {
    uiSetTheme(uiSettings.theme);
    settingsRepaint = true;
    statusBarDirty = true;
  }
}

#if ENABLE_MUSE_LMS
// Both the embedded page and the USB bridge call the same loop-owned routes.
// Keep their index order identical to kStoredSettings. Sleep never persists.
bool museUiBusy() { return settingsMenuOpen.load(); }
void museUiStatus(cJSON* obj)
{
  if (!obj) return;
  cJSON_AddBoolToObject(obj,"menu",museUiBusy());
  cJSON_AddBoolToObject(obj,"usb_host",muse_usb_host_connected());
#if MUSE_LVGL
  cJSON_AddNumberToObject(obj,"lvgl_peak",MusePanel::peak());
  cJSON_AddNumberToObject(obj,"lvgl_stack",MusePanel::stackFree());
  cJSON_AddNumberToObject(obj,"lvgl_frames",MusePanel::frames());
  cJSON_AddNumberToObject(obj,"lvgl_fft",MusePanel::fftFrames());
  cJSON_AddNumberToObject(obj,"lvgl_spectrum",MusePanel::spectrumFrames());
  cJSON_AddNumberToObject(obj,"lvgl_busy_us",MusePanel::busyUs());
  cJSON_AddNumberToObject(obj,"lvgl_max_us",MusePanel::maxUs());
  cJSON_AddNumberToObject(obj,"lvgl_misses",MusePanel::misses());
#endif
  const int screen = screenState.load();
  cJSON_AddStringToObject(obj,"screen",screen == SCREEN_ON ? "on" : screen == SCREEN_CLOCK ? "clock" : "off");
  cJSON_AddBoolToObject(obj,"playing",displayPlaying.load());
  cJSON_AddBoolToObject(obj,"clock_drawn",clockDrawn.load());
  auto a=cJSON_AddArrayToObject(obj,"choices");
  int j=0;
  for(const auto& item:kStoredSettings) {
    if(j++==8) cJSON_AddItemToArray(a,cJSON_CreateNumber(uiSettings.sleepTimer));
    cJSON_AddItemToArray(a,cJSON_CreateNumber(uiSettings.*item.field));
  }
  time_t epoch=time(nullptr);
  tm localNow{};
  localtime_r(&epoch,&localNow);
  char stamp[32]="Waiting for network time";
  if(localNow.tm_year>=124) strftime(stamp,sizeof stamp,"%a %H:%M:%S",&localNow);
  cJSON_AddStringToObject(obj,"time",stamp);
  cJSON_AddStringToObject(obj,"alarm",MuseAlarm::label(alarmClock.state));
  cJSON_AddNumberToObject(obj,"gain",alarmGain.load());
  cJSON_AddNumberToObject(obj,"chimeFrames",MuseMix::toneFrames.load());
  cJSON_AddNumberToObject(obj,"snoozeLeft",alarmClock.state==MuseAlarm::Snoozed ?
      std::max<int32_t>(0,int32_t(alarmClock.deadline-millis()))/1000:0);
  const int32_t remain=(int32_t)(sleepAtMs-millis());
  cJSON_AddNumberToObject(obj,"remaining",sleepAtMs && remain>0 ? (remain+999)/1000:0);
}
bool museAlarmAction(bool nap) {
  if (nap ? !alarmClock.ringing() : alarmClock.state==MuseAlarm::Idle) return false;
  alarmRequest=nap?MuseAlarm::Nap:MuseAlarm::Stop;
  return true;
}
bool museUiApply(const int* values,int count)
{
  if(museUiBusy() || (count!=9 && count!=19 && count!=1+int(sizeof(kStoredSettings)/sizeof(kStoredSettings[0])))) return false;
  auto next=uiSettings;
  int j=0;
  for(const auto& item:kStoredSettings) {
    if (j==8) ++j;
    if (j>=count) break;
    if (values[j]<0 || values[j]>item.max) return false;
    next.*item.field=values[j++];
  }
  if(values[8]<0 || values[8]>=kSleepTimerCount) return false;
  next.sleepTimer=values[8];
  const int oldSleep=uiSettings.sleepTimer;
  uiSettings=next;
  applyScreenSettings(oldSleep);
  displayON();
  statusBarDirty=true; footerDirty=true;
  saveUiSettings();
  return saveUiSettings(true)==0;
}
#endif

#if ENABLE_MUSE_LMS
static void calibrationAction() {
  using namespace MuseRoom;
  auto& page=settingsMenu.room;
  switch(page.request) {
    case Request::Start:
      saveMenuSound();
      if (!gpio_get_level(JACK_DETECT) || jackON) settingsMenu.roomReport({Status::Jack});
      else if (!uiSettings.sound.enabled && !uiSettings.sound.loudness) settingsMenu.roomReport({Status::Bypass});
      else settingsMenu.roomReport(start(audio.museClock(),muteON ? 0 : vol));
      break;
    case Request::Compare:
      preview(page.after ? page.report.proposed : page.kept);
      break;
    case Request::Save:
    case Request::Clear: {
      const auto next=page.request==Request::Clear ? Trim{} : page.report.proposed;
      if(persist(next)) {
        page.enter(saved());
        settingsMenu.setStatus(next.on()?"Applied":"Removed");
        savingShownUntil=millis()+1800;
      } else {
        cancel();
        settingsMenu.roomReport({Status::SaveError});
      }
      break;
    }
    case Request::Cancel: cancel(); break;
    case Request::None: break;
  }
}
#endif

static void settingsMenuKey(ListKey key)
{
  settingsInputMs = millis();
  displayON();
  if(settingsMenu.tour.active()) {
    if(settingsMenu.key(key)==SettingsResult::Close) closeSettingsMenu();
    return;
  }
#if ENABLE_MUSE_LMS
  if (ampNoticeVisible.exchange(false) && key==ListKey::Select) return;
  const bool wasMulti=settingsMenu.multi.open();
  const bool confirmSpeaker=key==ListKey::Select && settingsMenu.editingSpeaker();
  const bool confirmWord = key==ListKey::Select && settingsMenu.editingWakeWord();
  const bool editWakeSound = settingsMenu.editingWakeSound();
#endif
  const SettingsResult result = settingsMenu.key(key);
  if(settingsMenu.tour.active()) { settingsRepaint=true; return; }
#if ENABLE_MUSE_LMS
  if (wasMulti || settingsMenu.multi.open()) {
    Multiroom::service(settingsMenu.multi,millis());
    if (result==SettingsResult::None) return;
  }
  if (confirmSpeaker && result==SettingsResult::Changed &&
      !MuseSpeaker::save(settingsMenu.values().speakerMode)) {
    settingsMenu.restoreSpeaker(MuseSpeaker::mode());
    uiSettings.speakerMode=MuseSpeaker::mode();
    settingsMenu.setStatus("Save failed");
    savingShownUntil=millis()+1800;
    settingsRepaint=true;
    return;
  }
  if(result==SettingsResult::Calibration) {calibrationAction();return;}
  if(settingsMenu.room.open && result==SettingsResult::None) return;
#endif
  const int previousSleep = uiSettings.sleepTimer;
#if ENABLE_MUSE_LMS
  const auto nextSound = settingsMenu.values().sound;
  if (!(uiSettings.sound == nextSound)) {
    museEqualizerPreview(nextSound);
    soundPending = !(savedSound == nextSound);
    soundChangedAt = millis();
  }
#endif
  uiSettings = settingsMenu.values();   // values apply while they change
  applyScreenSettings(previousSleep);
  switch (result) {
    case SettingsResult::Share:
#if ENABLE_MUSE_LMS
      if (MuseDuplex::control.paired.load() && !MuseHA::active()) {
        closeSettingsMenu();
        duplexMenuPending=true;
        break;
      }
#endif
      settingsMenu.setStatus("Unavailable");
      savingShownUntil=millis()+1800;
      break;
    case SettingsResult::Shortcut1: case SettingsResult::Shortcut2:
    case SettingsResult::Shortcut3: case SettingsResult::ShortcutCheck:
#if ENABLE_MUSE_LMS
      if (MuseHA::triggerShortcut(unsigned(result)-unsigned(SettingsResult::Shortcut1))) {
        closeSettingsMenu();
        break;
      }
#endif
      settingsMenu.setStatus("HA offline");
      savingShownUntil=millis()+1800;
      break;
    case SettingsResult::Diagnostics:
      closeSettingsMenu();
      audioInfoToggle.store(true);
      break;
    case SettingsResult::Update:
      closeSettingsMenu();
#ifdef MUSE_RECOVERY_B
      museUpdateCheck();
#endif
      break;
    case SettingsResult::Changed:
#if ENABLE_MUSE_LMS
    {
      saveMenuSound();
      const auto c=MuseHA::wakeConfig();
      if (editWakeSound) {
        if (uiSettings.wakeSound!=MuseWake::sound(c) && !MuseHA::setWakeSound(uiSettings.wakeSound)) {
          uiSettings.wakeSound=MuseWake::sound(c);
          settingsMenu.restoreWakeSound(uiSettings.wakeSound);
          settingsMenu.setStatus("Save failed");
          savingShownUntil=millis()+1800;
        }
      } else if(confirmWord || uiSettings.word!=MuseWake::keyword(c) || uiSettings.sensitivity!=MuseWake::level(c) ||
         uiSettings.follow!=MuseWake::follow(c)) {
        bool ok=MuseHA::saveWake(uiSettings.word,MuseWake::action(c),MuseWake::stop(c),uiSettings.sensitivity,
                                 uiSettings.word && MuseWake::verify(c),uiSettings.follow,
                                 confirmWord ? MuseHA::WakeEdit::Word : MuseHA::WakeEdit::Options);
        settingsMenu.setMic(MuseHA::wakeArmed());
        settingsMenu.setStatus(!ok?"Save failed":MuseHA::wakeArmed()?"Wake mic on":"Wake mic off");
        savingShownUntil=millis()+1800;
      }
    }
#endif
      saveUiSettingsShown();
      break;
    case SettingsResult::Close:
      closeSettingsMenu();
      break;
    case SettingsResult::Restart:
      printf("Settings: restart\n");
      drawRestartingScreen();
      delay(1000);
      esp_restart();
      break;
    case SettingsResult::ForgetWifi:
      forgetWifiAndRestart();
      break;
    case SettingsResult::Portal:
      closeSettingsMenu();
#if ENABLE_MUSE_LMS
      lmsPageSelected = false;
#endif
      enterSettingsFromButton();
      break;
    default:
      break;
  }
}

// Called early in loop(): takes the knob and the buttons while the menu is open.
static bool serviceSettingsMenuInput(int remoteStep)
{
#if ENABLE_MUSE_LMS
  Multiroom::background(!BSettings && !captivePortalApReady,millis());
#endif
  if (!settingsMenuOpen.load()) return false;
#if ENABLE_MUSE_LMS
  settingsMenu.setUsbConnected(muse_usb_host_connected());
  if (soundPending && (BSettings || captivePortalApReady || millis() - soundChangedAt >= 750))
    saveMenuSound();
  if(settingsMenu.room.report.state==MuseRoom::Status::Running) {
    if(jackON || !gpio_get_level(JACK_DETECT)) MuseRoom::interrupt(MuseRoom::Status::Jack);
    auto report=MuseRoom::poll(muteON ? 0 : vol);
    settingsMenu.roomReport(report);
  }
  if(BSettings || captivePortalApReady) {
    MuseRoom::cancel();
    Multiroom::close(settingsMenu.multi);
  } else if(settingsMenu.multi.open() && Multiroom::service(settingsMenu.multi,millis())) {
    settingsMenu.refreshMultiroom();
  }
#endif
  if (BSettings || captivePortalApReady) {
    settingsMenuOpen.store(false);
    return false;
  }
  if (millis() - settingsInputMs >= (settingsMenu.multi.pending()?120000U:
                                     settingsMenu.tour.active()?60000U:kSettingsIdleCloseMs)) {
    closeSettingsMenu();
    return false;
  }
  const int64_t count = staEncoder.getCount();
  int steps = (int)((count - station * 2) / 2);
  if (steps) staEncoder.setCount(count - (int64_t)steps * 2);
  steps += remoteStep;
  for (; steps > 0 && settingsMenuOpen.load(); steps--) settingsMenuKey(ListKey::Down);
  for (; steps < 0 && settingsMenuOpen.load(); steps++) settingsMenuKey(ListKey::Up);
  static const ListKey buttons[3] = {ListKey::Home, ListKey::Select, ListKey::Back};
  for (int i = 0; i < 3; i++)
    if (consumeAdcButtonEvent(i) && settingsMenuOpen.load()) settingsMenuKey(buttons[i]);
  if (CLICK2B) {
    CLICK2B = false;
    if (settingsMenuOpen.load()) settingsMenuKey(ListKey::Select);
  }
  if (checkTapPending.exchange(false) && settingsMenuOpen.load()) settingsMenuKey(ListKey::Home);
  return settingsMenuOpen.load() || BSettings;
}

static void fillAboutPage()
{
  char value[40];
  int line = 0;
  settingsMenu.setAboutLine(line++, "Firmware", MUSE_FIRMWARE_VERSION);
  snprintf(value, sizeof value, "%s", WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString().c_str() : "not connected");
  settingsMenu.setAboutLine(line++, "IP address", value);
  snprintf(value, sizeof value, "%.14s %d dBm", WiFi.SSID().c_str(), (int)WiFi.RSSI());
  settingsMenu.setAboutLine(line++, "Wi-Fi", WiFi.status() == WL_CONNECTED ? value : "-");
  snprintf(value, sizeof value, "%d %%%s", batteryPercent.load(), batteryOnUsb.load() ? ", USB power" : "");
  settingsMenu.setAboutLine(line++, "Battery", value);
  snprintf(value, sizeof value, "%u / %u KB",
           unsigned(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
           unsigned(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024));
  settingsMenu.setAboutLine(line++, "Free RAM / PSRAM", value);
  const uint32_t minutes = millis() / 60000;
  snprintf(value, sizeof value, "%ud %02u:%02u", unsigned(minutes / 1440), unsigned(minutes / 60 % 24), unsigned(minutes % 60));
  char cpu[40];
  snprintf(cpu,sizeof cpu,"%u MHz, %s",unsigned(ESP.getCpuFreqMHz()),value);
  settingsMenu.setAboutLine(line++, "CPU / uptime", cpu);
#if ENABLE_MUSE_LMS
  const uint32_t lms = muse_lms_host();
  if (lms) snprintf(value, sizeof value, "%u.%u.%u.%u", unsigned(lms & 255), unsigned(lms >> 8 & 255),
                    unsigned(lms >> 16 & 255), unsigned(lms >> 24));
  settingsMenu.setAboutLine(line++, "LMS server", lms ? value : "not connected");
#endif
}

// The idle clock: the whole screen, under a dim backlight, while the screen
// timeout is in its clock state. Returns true while it covers the screen;
// the screen is cleared for a full repaint when it goes.
static bool serviceIdleClock(bool allowed)
{
  static bool shown = false;
  static int shownMinute = -1;
  if (!allowed || screenState.load() != SCREEN_CLOCK) {
    if (shown) {
      shown = false;
      tft.setRotation(1);
      tft.fillScreen(TFT_BLACK);
      statusBarDirty = true;
      footerDirty = true;
      settingsRepaint = true;
      stationScreenShown = false;
      if (modSta) drawStationSelectScreen();
#if ENABLE_MUSE_LMS
      lmsBrowserRepaint();
#endif
    }
    return false;
  }
  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  const bool valid = t.tm_year >= 2024 - 1900;
  const int minute = valid ? t.tm_hour * 60 + t.tm_min : -2;
  if (shown && minute == shownMinute) return true;
  tft.setRotation(1);
  if (!shown) tft.fillScreen(TFT_BLACK);
  shown = true;
  shownMinute = minute;
  char text[40];
  if (valid) snprintf(text, sizeof text, "%02d:%02d", t.tm_hour, t.tm_min);
  else snprintf(text, sizeof text, "--:--");
#if MUSE_LVGL
  char digits[12];snprintf(digits,sizeof digits,"%.10s",text);
#else
  tft.setTextDatum(MC_DATUM);
  tft.setTextPadding(300);
  tft.setTextColor(uiAccent(), TFT_BLACK);
  tft.drawString(text, 160, 96, 8);
#endif
  static const char* const days[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
  static const char* const months[] = {"January", "February", "March", "April", "May", "June", "July",
                                       "August", "September", "October", "November", "December"};
  if (valid) snprintf(text, sizeof text, "%s %d %s", days[t.tm_wday], t.tm_mday, months[t.tm_mon]);
  else snprintf(text, sizeof text, "Waiting for the time");
#if MUSE_LVGL
  const int source=statusSource.load();
  MusePanel::clock(digits,text,source>=0?playbackSourceLabel(static_cast<AudioMode>(source)):"");
#else
  tft.setTextColor(0x8410, TFT_BLACK);
  tft.drawString(text, 160, 160, 4);
  const int source = statusSource.load();
  tft.setTextColor(0x4208, TFT_BLACK);
  tft.drawString(source >= 0 ? playbackSourceLabel(static_cast<AudioMode>(source)) : "", 160, 208, 2);
  tft.setTextPadding(0);
#endif
  return true;
}

// The start-up source from Settings, applied once the radio runs. Squeezelite
// waits up to a minute for the LMS connection.
static void serviceStartupSource()
{
  static int pending = -1;
  static uint32_t since = 0;
  if (pending == -2) return;
  if (pending == -1) {
    pending = uiSettings.startup == STARTUP_LAST ? loadStoredInt("/lastsrc", STARTUP_RADIO, 0, kStartupSourceCount - 1)
                                                 : uiSettings.startup;
    since = millis();
    printf("Start-up source: %s\n", startupSourceName(pending));
  }
  if (pending == STARTUP_USB) {
#if ENABLE_USB_AUDIO
#if ENABLE_MUSE_LMS
    // Keep /startup and /lastsrc intact when booting on battery or a charger.
    if (muse_usb_host_connected()) selectUsbOrRadio(false);
#else
    selectUsbOrRadio(false);
#endif
#endif
  } else if (pending == STARTUP_SQUEEZELITE) {
#if ENABLE_MUSE_LMS
    if (!lmsBrowserAvailable()) {
      if (millis() - since < 60000) return;
      printf("Start-up source: no LMS, staying on the radio\n");
    } else {
#if ENABLE_USB_AUDIO
      selectUsbOrRadio(false);   // USB standby under the page, as with CHECK
#endif
      lmsPageSelected = true;
    }
#endif
  }
  pending = -2;
}

// The sleep timer ran out: stop the sound and let the screen go idle.
static void sleepTimerExpired()
{
  printf("Sleep timer: done\n");
  uiSettings.sleepTimer = 0;
  closeSettingsMenu();
#if ENABLE_MUSE_LMS
  lmsBrowserClose();
  if (audioModeCurrent() == AudioMode::Lms) lmsBrowserPause();
#endif
  if (!muteON) muteB = true;
  screenForceIdle.store(true);
}

static void drawSettingsMenu()
{
  if(settingsMenu.tour.active()) {
    static int lastPage=MuseTour::Closed;
    static uint32_t lastFrame=0;
    const uint32_t frame=millis()/300;
    const int page=settingsMenu.tour.page;
    const bool full=settingsRepaint || lastPage!=page;
#if MUSE_LVGL
    if(full||frame!=lastFrame)MusePanel::guide(page,frame%12,full);
#else
    if(full || frame!=lastFrame) MuseTour::View(tft).draw(page,frame%12,full);
#endif
    lastFrame=frame;
    lastPage=page;
    settingsRepaint=false;
    return;
  }
  static ListView shown;
  static uint32_t aboutAt = 0;
  // Live readings, once a second: often enough, and calm to look at.
  if (!settingsMenu.inAbout()) aboutAt = 0;
  else if (!aboutAt || millis() - aboutAt >= 1000) {
    aboutAt = millis() | 1;
    fillAboutPage();
  }
  if (savingShownUntil && (int32_t)(millis() - savingShownUntil) >= 0) {
    savingShownUntil = 0;
    settingsMenu.setStatus("");
  }
  ListView view;
  settingsMenu.snapshot(view);
  const bool full = settingsRepaint;
  if (!full && view.serial == shown.serial) return;
  settingsRepaint = false;
  drawListView(tft, view, full ? nullptr : &shown);
  shown = view;
}

#if ENABLE_MUSE_LMS
// A local volume change while LMS plays: tell the server, so its level and
// the next stream's level stay the radio's.
static void reportLmsVolume()
{
  if (audioModeCurrent() != AudioMode::Lms) return;
  std::lock_guard<std::mutex> guard(lmsGainMutex);
  if (!lmsGainActive || !audioModeAllows(AudioMode::Lms)) return;
  const int level = muteON ? 0 : vol;
  lmsGain.fromDial(level, millis());
  if (muse_lms_variable_volume()) lmsBrowserSetVolume(level);
}

bool lmsPageVisible() {
  return lmsBrowserAvailable() && (lmsPageSelected || audioModeCurrent() == AudioMode::Lms);
}
static bool radioAfterLms = false;
static uint32_t lmsLostAt = 0;   // LMS went away while its page showed

// The LMS song left with CHECK: played again from there on the way back.
static bool lmsResumeValid = false, lmsResumePaused = false;
static int lmsResumeSeconds = 0;

// The LMS page is the browser, or LMS's playback screen while LMS plays.
// There the lower knob and the remote arrows browse; a click selects, or
// toggles play/pause on the playback screen. Returns true on the LMS page.
static bool serviceLmsPageInput(int remoteStep)
{
  static int64_t base = 0;
  static bool wasPage = false;
  const auto mode = audioModeCurrent();
  if (mode == AudioMode::Lms && !radioAfterLms) lmsResumeValid = false;   // LMS plays something itself
  if (radioAfterLms && mode != AudioMode::Lms) {
    radioAfterLms = false;
    if (started && WiFi.status() == WL_CONNECTED) selectUsbOrRadio(true);
  }
  if (mode == AudioMode::AirPlay || mode == AudioMode::Spotify || mode == AudioMode::Sendspin) {
    lmsBrowserClose();   // another receiver took over
    lmsPageSelected = false;
  }
  const bool page = lmsPageVisible() && !BSettings && !captivePortalApReady && !settingsMenuOpen.load();
  if (!page) {
    if (wasPage) {
      // Give the knob back to the station list where it was.
      staEncoder.setCount(station * 2);
      S = VS = station * 2;
      CLICK2B = false;
    }
    wasPage = false;
    return false;
  }
  const int64_t count = staEncoder.getCount();
  if (!wasPage) {
    base = count;
    CLICK2B = false;
  }
  wasPage = true;
  int steps = (int)((count - base) / 2);
  base += (int64_t)steps * 2;
  steps += remoteStep;
  const bool click = CLICK2B;
  CLICK2B = false;
  if (!lmsBrowserIsOpen()) {
    // The lower knob pauses LMS. VOL and IR mute always remain mute.
    if (steps || (click && mode != AudioMode::Lms)) {
      lmsPageSelected = true;
      lmsBrowserOpen(false);
    }
    else if (click) lmsBrowserPauseToggle();
    return true;
  }
  for (; steps > 0; steps--) lmsListKey(ListKey::Down);
  for (; steps < 0; steps++) lmsListKey(ListKey::Up);
  if (click) lmsListKey(ListKey::Select);
  return true;
}
#endif

// Only loop() dispatches IR events. The decoder task never draws or writes storage.
static MuseRemote::Key readRemote()
{
  using MuseRemote::Key;
  MuseRemote::Event event;
  while (remoteEvents && xQueueReceive(remoteEvents, &event, 0) == pdTRUE) {
    if (millis() - event.started - event.duration > 700) continue;
    if (BSettings || captivePortalApReady || Bdonate || usbDisplayActive() || usbDisplayPlaybackActive)
      return Key::None;
    if (wakeScreenForInput()) return Key::None;
    displayON();
#ifdef MUSE_RECOVERY_B
    if (museUpdateRemote(event)) return Key::None;
#endif
    const Key key = event.key;
    if (settingsMenuOpen.load()) {
      if (key==Key::Ok) settingsMenuKey(ListKey::Select);
      else if (key==Key::Back) settingsMenuKey(ListKey::Back);
      else if (key==Key::Home) settingsMenuKey(ListKey::Home);
      else return key;
      return Key::None;
    }
#if ENABLE_MUSE_LMS
    if (MuseRemote::radioToggle(event) && audioModeCurrent()==AudioMode::Radio &&
        !modSta && !audioInfoVisible && !lmsPageVisible() && !alarmSounding) {
      MuseRadioTransport::state.request(MuseRadioTransport::Request::Toggle);
      return Key::None;
    }
#endif
    if (key == Key::Mute) muteB = true;
    else if (key == Key::Back && modSta) {
      modSta = false;
      S = VS = station * 2;
      staEncoder.setCount(S);
      CLICK2B = false;
      toDisplay = 2;
    } else if (key == Key::Back && audioInfoVisible) {
      audioInfoToggle.store(true);
#if ENABLE_MUSE_LMS
    } else if (lmsBrowserIsOpen() && key == Key::Back) {
      lmsListKey(ListKey::Back);
    } else if (lmsBrowserIsOpen() && key == Key::Home) {
      lmsListKey(ListKey::Home);
    } else if (lmsBrowserIsOpen() && key == Key::Favorite) {
      lmsBrowserClose();
#endif
    } else if (key == Key::Home) {
      checkTapPending.store(true);
    } else if (key == Key::Favorite) {
      // Only recall existing presets. Never overwrite or delete a station.
      for (int n = 0; n < 3; ++n) {
        const int index = ((station >= 0 && station < 3 ? station + 1 : 0) + n) % 3;
        if (stationSlotHasUrl(index)) { selectRadioPresetDirect(index); break; }
      }
    } else if (key == Key::Ok) {
      if (modSta) selectSavedStation(S / 2);
#if ENABLE_MUSE_LMS
      else if (lmsPageVisible()) CLICK2B = true;
#endif
      else audioInfoToggle.store(true);
    } else {
      return key;
    }
    break;
  }
  return Key::None;
}

#if ENABLE_MUSE_LMS
// Use the playback footer, never a hidden or web-only confirmation.
// Only the physical ADC button path can open the input selector.
static bool duplexFooter(bool visible) {
  using namespace MuseDuplex;
  static int previous=0;
  static uint32_t lastDraw=0;
  if (!visible || lmsBrowserIsOpen() || audioInfoVisible) {
    if (control.mode!=Mode::Off) control.stop();
    if (MuseHA::active()) MuseHA::cancel();
    if (previous && visible && audioInfoVisible) {
      tft.fillRect(0,218,320,BODY_BOTTOM-218,TFT_BLACK);
      footerDirty=true;
    }
    previous=0;
    return false;
  }
  if (alarmSounding || favoriteUntil || alarmClock.state==MuseAlarm::Snoozed) {
    const int bannerId=alarmSounding ? 50 : favoriteUntil ? 51+favoriteSlot : 55;
    // Do not repeatedly blank a static acknowledgement while it is visible.
    if (bannerId==previous && millis()-lastDraw<500) return true;
    char text[44];
    if (alarmSounding) snprintf(text,sizeof text,"Alarm %s   1 Snooze   3 Stop",MuseAlarm::label(alarmClock.state));
    else if (favoriteUntil && favoriteSlot) snprintf(text,sizeof text,"Saved to preset %d",favoriteSlot);
    else if (favoriteUntil) snprintf(text,sizeof text,"Save failed");
    else {
      const auto seconds=(alarmClock.deadline-millis()+999)/1000;
      snprintf(text,sizeof text,"Snooze %02u:%02u    3 Stop",unsigned(seconds/60),unsigned(seconds%60));
    }
#if MUSE_LVGL
    MusePanel::timer(text,-1,0xFCE0,false);
#else
    tft.fillRect(0,218,320,22,0xFCE0);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(TFT_BLACK,0xFCE0);
    tft.drawString(text,160,229,2);
    tft.setTextDatum(TL_DATUM);
#endif
    previous=bannerId;
    lastDraw=millis();
    return true;
  }
  const auto hint=buttonHint.load();
  if (hint!=MuseGestures::Hint::None && control.mode==Mode::Off && !MuseHA::active()
#ifdef MUSE_RECOVERY_B
      && !museUpdateOwnsDial()
#endif
      ) {
    const int id=30+int(hint);
    if (previous!=id || millis()-lastDraw>=350) {
#if MUSE_LVGL
      MusePanel::timer(MuseGestures::text(hint),-1,0x0864,false);
#else
      tft.fillRect(0,218,320,22,0x0864);
      tft.setTextDatum(MC_DATUM);
      tft.setTextColor(TFT_WHITE,0x0864);
      tft.drawString(MuseGestures::text(hint),160,229,2);
      tft.setTextDatum(TL_DATUM);
#endif
      previous=id;
      lastDraw=millis();
    }
    return true;
  }
  char line[35]{};
  bool listening=false;
  MuseHA::TimerGauge gauge;
  if (control.mode==Mode::Off && MuseHA::banner(line,sizeof(line),listening,gauge)) {
    static char lastLine[sizeof(line)]{};
    static MuseHA::TimerGauge lastGauge{};
    const bool changed=strcmp(line,lastLine) || lastGauge.state!=gauge.state ||
                       lastGauge.permille!=gauge.permille;
    // Keep the periodic repair for screens redrawn by a different owner.
    if (previous!=10+int(listening) || millis()-lastDraw>=(changed?180U:950U)) {
      memcpy(lastLine,line,sizeof(line)); lastGauge=gauge;
      if (previous<10) displayON();
      uint16_t color=listening ? TFT_RED : TFT_NAVY;
      using Gauge = MuseHA::TimerGauge;
#if MUSE_LVGL
      const uint16_t ink=gauge.state==Gauge::Finished?0x370F:gauge.state==Gauge::Paused?0xFDC6:0x2E9F;
      MusePanel::timer(line,gauge.state==Gauge::Hidden?-1:int(gauge.permille),ink,listening);
#else
      // Compose each timer frame before sending it to the LCD. If the
      // small sprite cannot be allocated, keep the ordinary text banner.
      static TFT_eSprite timerStrip(&tft);
      if (gauge.state!=Gauge::Hidden && (timerStrip.created() || timerStrip.createSprite(320,22))) {
        timerStrip.fillSprite(0x0864);
        timerStrip.setTextDatum(MC_DATUM);
        timerStrip.setTextColor(TFT_WHITE,0x0864);
        timerStrip.drawString(line,160,9,2);
        constexpr int width=308;
        const unsigned filled=width*gauge.permille/1000;
        const uint16_t ink=gauge.state==Gauge::Finished ? 0x370F :
                           gauge.state==Gauge::Paused ? 0xFDC6 : 0x2E9F;
        timerStrip.fillRect(6,17,width,4,0x324B);
        if (filled) timerStrip.fillRect(6,17,filled,4,ink);
        timerStrip.pushSprite(0,218);
      } else {
        tft.fillRect(0,218,320,22,color);
        tft.setTextDatum(MC_DATUM);
        tft.setTextColor(TFT_WHITE,color);
        tft.drawString(line,160,229,2);
        tft.setTextDatum(TL_DATUM);
      }
#endif
      previous=10+int(listening);
      lastDraw=millis();
    }
    return MuseHA::active() || !MuseHA::wakeArmed();
  }
  const Mode m=control.mode.load();
  const bool live=control.streaming && control.frames.load();
  const int state=static_cast<int>(m)+(live?4:0);
  if (!state && previous) {
    // Temporary banners extend two pixels above the footer.
    tft.fillRect(0,218,320,BODY_BOTTOM-218,TFT_BLACK);
    footerDirty=true;
    previous=0;
  }
  if (state && (state!=previous || millis()-lastDraw>=500)) {
    const bool menu=m==Mode::Menu;
    const uint16_t bg=m==Mode::Off ? TFT_BLACK : (live ? TFT_RED : TFT_ORANGE);
#if !MUSE_LVGL
    tft.fillRect(0,218,320,22,bg);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(live?TFT_WHITE:(state?TFT_BLACK:TFT_LIGHTGREY),bg);
#endif
    const char* text=menu ? "Share: 1 USB PC   2 MIC   3 Cancel" :
        m==Mode::Usb ? (live ? "LIVE USB to MA   CHECK: stop" : "USB armed   CHECK: stop") :
        m==Mode::Mic ? (live ? "LIVE MIC to MA   CHECK: stop" : "MIC armed   CHECK: stop") :
        "Hold CHECK for Settings";
#if MUSE_LVGL
    MusePanel::timer(text,-1,bg,live);
#else
    tft.drawString(text,160,229,2);
    tft.setTextDatum(TL_DATUM);
#endif
    lastDraw=millis();
    previous=state;
  }
  return m!=Mode::Off;
}
#endif

// "Return to radio": LMS, AirPlay, Spotify or Sendspin stopped or
// was switched off, or the USB cable was pulled, and only the silent USB
// standby is left: play the radio instead.
static void serviceRadioFallback()
{
  static AudioMode lastMode = AudioMode::Radio;
  const AudioMode mode = audioModeCurrent();
  const bool usbPower = batteryOnUsb.load();
  static bool lastUsbPower = usbPower;   // the first reading, not an unplug
  // A receiver's stream also stops between two tracks (next, seek): act only
  // if, 3 s later, nothing has taken the speakers again.
  static const char* stopped = nullptr;
  static uint32_t stoppedAt = 0;
  const char* ended = nullptr;
  if (mode == AudioMode::UsbAudio && !usbAudioActive()) {
    if (lastMode != AudioMode::UsbAudio && lastMode != AudioMode::Radio) {
      stopped = audioModeName(lastMode);
      stoppedAt = millis();
    } else if (lastUsbPower && !usbPower) {
      ended = "USB";
    }
    if (stopped && millis() - stoppedAt >= 3000) {
      ended = stopped;
      stopped = nullptr;
    }
  } else {
    stopped = nullptr;
  }
#if ENABLE_MUSE_LMS
  // LMS lost while its page showed: 10 s later, so a short drop changes nothing.
  if (lmsLostAt && millis() - lmsLostAt > 10000) {
    lmsLostAt = 0;
    if (mode == AudioMode::UsbAudio) ended = "LMS";
  }
#endif
  lastMode = mode;
  lastUsbPower = usbPower;
  if (!ended || !uiSettings.radioAfterLms || settingsMenuOpen.load() || BSettings || captivePortalApReady ||
      !started || WiFi.status() != WL_CONNECTED) return;
#if ENABLE_MUSE_LMS
  if (lmsBrowserIsOpen()) return;   // the listener is choosing what plays next
  lmsPageSelected = false;
#endif
  printf("%s ended: back to the radio\n", ended);
  selectUsbOrRadio(true);
  toDisplay = 2;
}

#if ENABLE_MUSE_LMS
static void serviceAlarmClock() {
  const uint32_t now=millis();
  const int slot=storeFavorite.exchange(-1);
  if(slot>=0 && slot<3 && audioModeCurrent()==AudioMode::Radio && !alarmSounding &&
      !settingsMenuOpen && !captivePortalApReady && !modSta && stationSlotHasUrl(station)) {
    const String name(Rname(station)), url(Rlink(station));
    favoriteSlot=(slot==station || setStationPreset(slot,name,url)) ? slot+1 : 0;
    MS=maxStation()-1;
    favoriteUntil=now+1800;
    footerDirty=true;
  }
  if (favoriteUntil && int32_t(now-favoriteUntil)>=0) { favoriteUntil=0; footerDirty=true; }
  if (!uiSettings.alarmOn && !storedSettings.alarmOn && alarmClock.state==MuseAlarm::Idle) return;
  auto cmd=alarmRequest.exchange(MuseAlarm::None);
  if (alarmClock.ringing()) {
    if (consumeAdcButtonEvent(0)) cmd=MuseAlarm::Nap;
    if (checkTapPending.exchange(false)) cmd=MuseAlarm::Stop;
    if (consumeAdcButtonEvent(2)) cmd=MuseAlarm::Stop;
    consumeAdcButtonEvent(1);
    displayON();
  } else if (alarmClock.state==MuseAlarm::Snoozed && !settingsMenuOpen && consumeAdcButtonEvent(2)) {
    cmd=MuseAlarm::Stop;
  }

  const time_t epoch=time(nullptr);
  tm localNow{};
  localtime_r(&epoch,&localNow);
  // Editing hours or minutes must not fire an intermediate selection.
  const SettingsValues& schedule=storedSettings;
  const int pick=schedule.preset-1;
  const bool available=pick>=0 && pick<=MS && stationSlotHasUrl(pick) && WiFi.status()==WL_CONNECTED;
  const uint32_t signal=MuseMix::lastRadioSignal.load();
  const bool fresh=audioModeCurrent()==AudioMode::Radio && station==pick && signal &&
                   int32_t(signal-alarmClock.started)>0 && now-signal<400;
  const auto old=alarmClock.state;
  const bool wasRinging=alarmClock.ringing();
  alarmClock.tick(schedule,localNow,now,available,fresh,cmd);
  static int previousStation=-1;
  static bool fromUsb=false, wasStopped=false;
  const bool ringing=alarmClock.ringing();
  if (old!=alarmClock.state) {
    printf("Alarm: %s\n",MuseAlarm::label(alarmClock.state));
    footerDirty=true;
    displayON();
  }
  const int level=alarmClock.state==MuseAlarm::Snoozed ? 0 : alarmClock.level(uiSettings,now);
  if (!ringing) MuseMix::tone=false;
  if (alarmGain.exchange(level)!=level) {
    const int value=level<0 ? vol : level;
    if (gpio_get_level(JACK_DETECT)==1) MuseSpeaker::power(value>0);
    ES8388vol_Set(value);
  }
  alarmSounding=ringing;
  if (!wasRinging && ringing) {
    closeSettingsMenu();
    lmsBrowserClose();
    audioInfoVisible=false;
    if (MuseDuplex::control.mode!=MuseDuplex::Mode::Off) MuseDuplex::control.stop();
    if (MuseHA::active()) MuseHA::cancel();
    sleepAtMs=0;
    uiSettings.sleepTimer=0;
    screenForceIdle=false;
    if (alarmClock.state==MuseAlarm::Connecting) {
      previousStation=station;
      fromUsb=audioModeCurrent()==AudioMode::UsbAudio;
      wasStopped=MuseRadioTransport::state.stopped;
      stopLiveRadio=false;
      selectSavedStation(pick);
    }
  }
  if (alarmClock.state==MuseAlarm::Chime && !MuseMix::tone) {
    MuseMix::toneFrames=0;
    MuseMix::tone=true;
  }
  if (wasRinging && !ringing && previousStation>=0) {
    station=previousStation;
    S=VS=station*2;
    staEncoder.setCount(S);
    previousStation=-1;
    MuseRadioTransport::state.stopped=wasStopped;
    if (fromUsb) selectUsbOrRadio(false);
    if (muteON) stopLiveRadio=true;
    toDisplay=2;
  }
}
#endif

void startOnlineServices() {
#if ENABLE_SPOTIFY_CONNECT
    spotifyConnectBegin(audio, handleSpotifyConnectEvent);
#endif
#if ENABLE_MUSE_NETWORK_AUDIO
    networkAudioBegin(audio, airPlayDeviceName(), networkAudioHooks);
#if ENABLE_MUSE_LMS
    muse_lms_start();
    MuseHA::begin();
#endif
    if (!networkAudioAirPlay2Running()) airPlayBegin(audio, handleAirPlayEvent);
    museSystemWebBegin();
#else
    airPlayBegin(audio, handleAirPlayEvent);
#endif
}

void loop() {
#if MUSE_LVGL
  const uint32_t cycleBegan = micros();
#endif

  debugLogService();
#if ENABLE_MUSE_NETWORK_AUDIO
  // Profile saves (Wi-Fi/USB) run outside this task. Update the codec
  // here without moving the knob, writing a volume preference or changing
  // a remote controller. Never make I2C calls from the PCM callback.
  if (deskGainApplied.load() != useDeskGain()) {
    const int overrideGain = alarmGain.load();
    ES8388vol_Set(overrideGain < 0 ? vol : overrideGain);
  }
  if(portalJoined.exchange(false)) {
    if (WiFi.status()==WL_CONNECTED) {
      configTzTime(timeZonePosix(uiSettings.timeZone),"pool.ntp.org","time.google.com");
      startOnlineServices();
      started=true;
      tft.fillScreen(TFT_BLACK);
      statusBarDirty=true; footerDirty=true; displayON(); toDisplay=2;
      if(audioModeCurrent()==AudioMode::Radio) selectUsbOrRadio(true);
      Serial.println("Saved Wi-Fi restored");
    } else startWifiCaptivePortalBackground();
  }
  serviceNetworkConsole();
#if ENABLE_MUSE_LMS
  if (MuseRadioTransport::state.service(started && audioModeCurrent()==AudioMode::Radio &&
      !lmsPageSelected && !alarmSounding && !captivePortalApReady && !BSettings && !Bdonate)) {
    displayON();
    toDisplay=2;
    printf("[radio] %s\n",MuseRadioTransport::state.stopped ? "stop" : "resume");
  }
  networkAudioRadioLink(connected && !MuseRadioTransport::state.stopped && !stopLiveRadio && !BSettings && audioModeRadioReady());
#endif
  museSystemWebService();
  if (!captivePortalApReady && captiveRestartPending &&
      static_cast<int32_t>(millis() - captiveRestartAtMs) >= 0) esp_restart();
#if ENABLE_USB_DEBUG_CDC
  museImprovService();
#endif
#endif

#if ENABLE_MUSE_LMS
  const int micRequest=wakeButtonRequest.exchange(0);
  if (micRequest && int(MuseHA::wakeConfig()&15)==abs(micRequest) &&
      MuseHA::wakeArmed()!=(micRequest>0) &&
      (micRequest<0 || (!settingsMenuOpen && !captivePortalApReady && !BSettings &&
                       !Bdonate && !modSta && !audioInfoVisible && !lmsBrowserIsOpen()))) {
    MuseHA::toggleWake();
  }
  if (duplexMenuPending.exchange(false) && !settingsMenuOpen.load() && !MuseHA::active() && !BSettings && !Bdonate && !captivePortalApReady &&
      !lmsBrowserIsOpen() && !audioInfoVisible && !modSta && !emptyPresetAt) {
    adcButtonEvents.fetch_and(~7UL);
    MuseDuplex::control.menu(millis());
  }
  // Check before consuming buttons so presets work on the first offline tap.
  if (lmsBrowserAvailable()) lmsLostAt = 0;
  else {
    if (lmsPageSelected) lmsLostAt = millis() | 1;
    lmsPageSelected = false;
    radioAfterLms = false;
    lmsBrowserOffline();
  }
#endif
#if ENABLE_MUSE_LMS
  const auto wakeAction=MuseHA::serviceWake(!alarmSounding && !settingsMenuOpen.load() && !captivePortalApReady && !BSettings && !Bdonate &&
      !modSta && !emptyPresetAt && !lmsBrowserIsOpen() && !audioInfoVisible &&
      !usbDisplayPlaybackActive && !usbDisplayActive() && true /* wake update gate */,
      !muteON && vol>0 && !(audioModeCurrent()==AudioMode::Lms && muse_lms_paused()));
  if (wakeAction>=1 && wakeAction<=3) selectRadioPresetDirect(wakeAction-1);
  if (wakeAction==4) {
    const auto source=audioModeCurrent();
    if (source==AudioMode::Lms) lmsBrowserPause();
    else if (!muteON) {
      // Idempotent. Never toggle a silent player back on. USB and remote
      // sources can continue their own timeline while the Muse is muted.
      muteB=true;
      if (source==AudioMode::Radio) stopLiveRadio=true;
    }
  }
#endif
  const auto irKey = readRemote();
  const int remoteStep = MuseRemote::direction(irKey);
#if ENABLE_MUSE_LMS
  serviceAlarmClock();
#endif
  serviceStartupSource();
  serviceRadioFallback();
#if ENABLE_USB_AUDIO && ENABLE_MUSE_LMS
  // The Squeezelite page sits on the USB standby: the PC must not play through it.
  usbAudioSilence(lmsPageSelected.load());
#endif
  // First: leaving the clock clears the screen, before anything draws.
  const bool clockShown = serviceIdleClock(!captivePortalApReady && !BSettings && !Bdonate &&
                                           !(usbDisplayPlaybackActive || usbDisplayActive()) &&
                                           !(localUiDisplayOverrideMask & LOCAL_UI_CAPTIVE_PORTAL));
  clockDrawn.store(clockShown);
  if (sleepAtMs && (int32_t)(millis() - sleepAtMs) >= 0) {
    sleepAtMs = 0;
    sleepTimerExpired();
  }
  if(firstTourPending && !clockShown && !captivePortalApReady && !BSettings && !Bdonate &&
     !usbDisplayPlaybackActive && !usbDisplayActive()) {
    firstTourPending=false;
    if(!alarmSounding && !settingsMenuOpen.load() && !audioInfoVisible && !modSta) {
      openSettingsMenu();
      settingsMenu.tour.page=MuseTour::Stations;
    }
  }
  const bool settingsPage = serviceSettingsMenuInput(remoteStep);
  // Audio diagnostics: any button closes it, and the press does nothing else.
  if (audioInfoVisible && !BSettings && !captivePortalApReady) {
    bool pressed = checkTapPending.exchange(false);
    for (int i = 0; i < 3; i++) pressed = consumeAdcButtonEvent(i) || pressed;
    if (CLICK1B) { CLICK1B = false; pressed = true; }
    if (CLICK2B) { CLICK2B = false; pressed = true; }
    if (pressed) audioInfoToggle.store(true);
  }

  if (!captivePortalApReady) {
#if ENABLE_MUSE_LMS
    const int presetFromUsb=serialPreset.exchange(0);
    if (presetFromUsb>0 && !BSettings) selectRadioPresetDirect(presetFromUsb-1);
#endif
    for (int presetIndex = 0; presetIndex < 3; presetIndex++) {
      if (consumeAdcButtonEvent(presetIndex)) {
#if ENABLE_MUSE_LMS
        if (MuseDuplex::control.select(presetIndex,millis())) continue;
        // In the LMS browser: 1 = Home, 2 = Now Playing, 3 = Back.
        if (lmsBrowserIsOpen()) {
          if (presetIndex == 0) lmsListKey(ListKey::Home);
          else if (presetIndex == 2) lmsListKey(ListKey::Back);
          else lmsBrowserClose();
          continue;
        }
        // On the Squeezelite page: 1 = the browser's Home, 2 = previous, 3 = next.
        if (lmsPageVisible()) {
          if (presetIndex == 0) {
            lmsPageSelected = true;
            lmsBrowserOpen(true);
          } else if (audioModeCurrent() == AudioMode::Lms) {
            lmsBrowserSkip(presetIndex == 1 ? -1 : 1);
          }
          continue;
        }
#endif
        selectRadioPresetDirect(presetIndex);
      }
    }
  }

#if ENABLE_MUSE_LMS
  if (MuseDuplex::control.mode!=MuseDuplex::Mode::Off && checkTapPending.exchange(false))
    MuseDuplex::control.stop();
#endif
  if (checkTapPending.exchange(false) && !captivePortalApReady && !BSettings) {
    // Resolve a tap only once. Releasing a receiver already restores the
    // underlying source, so do not toggle the local source on the same tap.
    const auto selected = audioModeCurrent();
#if ENABLE_MUSE_LMS
    const bool usbSelectable = muse_usb_host_connected();
    if (selected == AudioMode::Lms && !lmsPageSelected && !lmsBrowserIsOpen()) {
      // Unsolicited LMS playback still restores the interrupted local source.
      networkAudioCancelPlayback(selected);
    } else if (lmsPageSelected || lmsBrowserIsOpen() || selected == AudioMode::Lms) {
      // Squeezelite -> radio. Stopping LMS restores the previous local source
      // first; the radio is selected once LMS has released the speaker.
      lmsPageSelected = false;
      lmsBrowserClose();
      rememberSource(STARTUP_RADIO);
      if (selected == AudioMode::Lms) {
        lmsResumeValid = true;
        lmsResumePaused = muse_lms_paused();
        lmsResumeSeconds = networkAudioLmsLive() ? 0 : (int)(networkAudioLmsPositionMs() / 1000);
        networkAudioCancelPlayback(selected);
        radioAfterLms = true;
      } else if (started && WiFi.status() == WL_CONNECTED) {
        selectUsbOrRadio(true);
      }
      toDisplay = 2;
    } else if ((selected == AudioMode::UsbAudio ||
                (selected == AudioMode::Radio && !usbSelectable)) && lmsBrowserAvailable()) {
      modSta = false;
      lmsPageSelected = true;
      // The LMS browser uses a silent local standby under its page, even
      // without a PC. Only remember the source that the listener selected.
      if (selected == AudioMode::Radio) selectUsbOrRadio(false);
      rememberSource(STARTUP_SQUEEZELITE);
      if (lmsResumeValid) {
        lmsResumeValid = false;
        lmsBrowserPlayFrom(lmsResumeSeconds, lmsResumePaused);
      }
      displayON();
    } else
#else
    const bool usbSelectable = true;
#endif
    if (selected == AudioMode::AirPlay || selected == AudioMode::Sendspin) {
#if ENABLE_MUSE_NETWORK_AUDIO
      if (selected == AudioMode::Sendspin || networkAudioAirPlay2Running()) {
        networkAudioCancelPlayback(selected);
      } else
#endif
      {
        if (selected == AudioMode::AirPlay) airPlayDisconnect();
      }
    } else if (selected == AudioMode::UsbAudio) {
      if (started && WiFi.status() == WL_CONNECTED) {
        selectUsbOrRadio(true);
        rememberSource(STARTUP_RADIO);
      }
    } else if (selected == AudioMode::Radio && usbSelectable) {
      selectUsbOrRadio(false);
      rememberSource(STARTUP_USB);
    }
  }

  if (consumeAdcButtonEvent(sw3))
  {
    if (captivePortalApReady) {
      setLocalUiDisplayOverride(LOCAL_UI_CAPTIVE_PORTAL, true);
      // All portal drawing belongs to the portal task.
    } else if (settingsMenuOpen.load()) {
      printf("ADC settings hold ignored: menu already open\n");
    } else if (BSettings == false) {
      openSettingsMenu();
    } else {
      printf("ADC settings hold ignored: settings already active\n");
    }
  }

  debugAdcButtonsTick();
  const bool usbDisplayBusy = usbDisplayPlaybackActive || usbDisplayActive();

#if ENABLE_USB_DISPLAY
  if (CLICK2B && !captivePortalApReady && !BSettings && !modSta && (usbDisplayBusy || !usbDisplayProfileEnabled))
  {
    CLICK2B = false;
    toggleUsbDisplayProfileAndRestart();
  }
#endif

  //////////////////////////////////////////////////////////////////////
#if ENABLE_MUSE_LMS
  // Only physical changes write back to Windows. Read host volume and
  // mute together, including changes made while another receiver was active.
  // Only radio controls may edit the persistent local level. A host level
  // is temporary, including when a receiver preempts USB before radio resumes.
  static int lastUsbLevel = -2;
  static int radioLevel=vol, radioPrevious=Pvol;
  static bool radioMuted=muteON, restoreRadio=false;
  const auto levelOwner=audioModeCurrent();
  if (levelOwner==AudioMode::UsbAudio) restoreRadio=true;
  if (levelOwner==AudioMode::Radio && restoreRadio && !receiverHasLevel.load()) {
    vol=radioLevel; Pvol=radioPrevious; muteON=radioMuted;
    V=PV=vol; volEncoder.setCount(V);
    refreshVolume();
    restoreRadio=false;
  }
  const int knob = usbKnobTest.exchange(0);
  if (audioModeAllows(AudioMode::UsbAudio)) {
    const int state = muse_usb_host_level();
    if (state >= 0 && state != lastUsbLevel) {
      const int level = state & 255;
      const bool silent = (state & 256) || level == 0;
      if (level) Pvol = level;
      if (vol != (silent ? 0 : level) || muteON != silent) {
        vol = silent ? 0 : level;
        muteON = silent;
        V = PV = vol;
        volEncoder.setCount(V);
        refreshVolume();
        if (lastUsbLevel != -2) toDisplay = 3;
      }
    }
    lastUsbLevel = state;
  } else lastUsbLevel = -2;
  if (levelOwner==AudioMode::UsbAudio || levelOwner==AudioMode::Radio) {
    if (knob == 2) muteB = true;
    else if (knob) volEncoder.setCount(PV + knob);
  }
#endif
  // Volume via encoder
  //////////////////////////////////////////////////////////////////////
  V = volEncoder.getCount();
  if (V != PV)
  {
    const int previousVol = vol;
    if (V < 0) V = 0;
    if (V > pos360) V = pos360;
    PV = V;
    volEncoder.setCount(V);
    vol = V * maxVol / pos360;
    if (vol == 0 && !muteON) {
      Pvol = 1;
      muteON = true;
    } else if (vol > 0 && muteON) {
      muteON = false;
    }
    refreshVolume();
#if ENABLE_USB_AUDIO
#if ENABLE_MUSE_LMS
    (void)previousVol;
    if (audioModeAllows(AudioMode::UsbAudio)) {
      usbAudioSetLocalVolume(vol, maxVol);
      usbAudioSetLocalMute(muteON);
    }
#else
    usbAudioSendHostVolumeDelta((int8_t)(vol - previousVol));
#endif
#endif
    printf("============> %d  %d\n", V, vol);
#if ENABLE_MUSE_LMS
    reportLmsVolume();
    if (levelOwner==AudioMode::Radio && !restoreRadio)
#endif
    scheduleVolumeSave();
    if (!usbDisplayBusy) toDisplay = 3;
  }
  //////////////////////////////////////////////////////////////////////
  // volume via remote keys
  //////////////////////////////////////////////////////////////////////
  if (irKey == MuseRemote::Key::Louder || irKey == MuseRemote::Key::Quieter)
  {
    const int previousVol = vol;
    if (muteON == true) {
      vol = Pvol;
      muteON = false;
    }
    vol += irKey == MuseRemote::Key::Louder ? 1 : -1;
    if (vol > maxVol) vol = maxVol;
    if (vol < 0) vol = 0;
    if (vol == 0 && !muteON) {
      Pvol = 1;
      muteON = true;
    } else if (vol > 0 && muteON) {
      muteON = false;
    }
    refreshVolume();
#if ENABLE_USB_AUDIO
#if ENABLE_MUSE_LMS
    (void)previousVol;
    if (audioModeAllows(AudioMode::UsbAudio)) {
      usbAudioSetLocalVolume(vol, maxVol);
      usbAudioSetLocalMute(muteON);
    }
#else
    usbAudioSendHostVolumeDelta((int8_t)(vol - previousVol));
#endif
#endif
    V = PV = vol * pos360 / maxVol;
    volEncoder.setCount(V);
#if ENABLE_MUSE_LMS
    reportLmsVolume();
    if (levelOwner==AudioMode::Radio && !restoreRadio)
#endif
    scheduleVolumeSave();
    if (!usbDisplayBusy) toDisplay = 3;
  }

  ///////////////////////////////////////////////////////////////////////
  // mute / unmute
  //////////////////////////////////////////////////////////////////////
  if ((muteB == true) && (muteON == false))
  {
    Pvol = vol;
    vol = 0;
    muteON = true;
    V = 0;
    PV = V;
    volEncoder.setCount(V);
    refreshVolume();
#if ENABLE_USB_AUDIO
#if ENABLE_MUSE_LMS
    if (audioModeAllows(AudioMode::UsbAudio)) usbAudioSetLocalMute(true);
#else
    usbAudioSendHostMuteToggle();
#endif
#endif
    muteB = false;
#if ENABLE_MUSE_LMS
    reportLmsVolume();
#endif
    // LMS shows its pause on the symbol, so a mute shows on the volume bar.
    if (!usbDisplayBusy) toDisplay = audioModeCurrent() == AudioMode::Lms ? 3 : 1;
  }
  if ((muteB == true) && (muteON == true))
  {
    vol = Pvol;
    muteON = false;
    V = vol * pos360 / maxVol;
    PV = V;
    volEncoder.setCount(V);
    refreshVolume();
#if ENABLE_USB_AUDIO
#if ENABLE_MUSE_LMS
    if (audioModeAllows(AudioMode::UsbAudio)) {
      if (!muteON && (muse_usb_host_level() & 255)==0) usbAudioSetLocalVolume(vol,maxVol);
      usbAudioSetLocalMute(muteON);
    }
#else
    usbAudioSendHostMuteToggle();
#endif
#endif
    muteB = false;
#if ENABLE_MUSE_LMS
    reportLmsVolume();
#endif
    if (!usbDisplayBusy) toDisplay = audioModeCurrent() == AudioMode::Lms ? 3 : 2;
  }


#if ENABLE_MUSE_LMS
  const bool lmsPage = !settingsPage && serviceLmsPageInput(remoteStep);
#endif
  if ((Bdonate == false) && !usbDisplayBusy && !captivePortalApReady && !settingsPage
#if ENABLE_MUSE_LMS
      && !lmsPage
#endif
     )
  {
    ////////////////////////////////////////////////////////////////////////
    //  station search via encoder
    ////////////////////////////////////////////////////////////////////////
    S = staEncoder.getCount();
    if (S != VS) delay(50);
    if ((S != VS) && (S == staEncoder.getCount()))
    {
      printf(">>>> %d\n", S);
      displayON();
      modSta = true;
      CLICK2B = false;
      lastModTime = millis();
      int direction = (S > VS) ? 1 : -1;
      if (S > MS * 2) S = 0;
      if (S < 0) S = MS * 2;
      S = normalizeStationSlot(S / 2, direction, MS + 1) * 2;
      VS = S;
      staEncoder.setCount(S);
      drawStationSelectScreen();
    }


    ////////////////////////////////////////////////////////////////////////////
    // station search via remote keys
    ////////////////////////////////////////////////////////////////////////////
    if (remoteStep)
    {
      displayON();
      if (modSta == false) S = station * 2;
      int direction = remoteStep;
      if (direction < 0) S -= 2;
      else S += 2;
      modSta = true;
      CLICK2B = false;
      lastModTime = millis();
      if (S > MS * 2) S = 0;
      if (S < 0) S = MS * 2;
      S = normalizeStationSlot(S / 2, direction, MS + 1) * 2;
      staEncoder.setCount(S);
      VS = S;
      drawStationSelectScreen();
    }


    /////////////////////////////////////////////////////////////////////////
    // Consume every release once, even on a source with no TUNE action.
    // OTA, push-to-talk, screen wake, diagnostics, Settings and LMS go first.
    /////////////////////////////////////////////////////////////////////////
    if (CLICK2B == true)
    {
      CLICK2B = false;
      displayON();
      if (modSta == true)
      {
        modSta = false;
        int selectedStation = S / 2;
        if (!stationSlotHasUrl(selectedStation)) {
          selectedStation = normalizeStationSlot(selectedStation, 1, MS + 1);
          S = selectedStation * 2;
        }
        station = selectedStation;
        MuseRadioTransport::state.tune();
        printf("station = %d\n", station);
        staEncoder.setCount(S);
        if (!saveStoredInt("/station", station)) {
          printf("Failed to persist station %d\n", station);
        }
        if (muteON == true)
        {
          vol = Pvol;
          muteON = false;
          V = vol * pos360 / maxVol;
          PV = V;
          volEncoder.setCount(V);
          refreshVolume();
          muteB = false;
        }
      }
#if ENABLE_MUSE_LMS
      else if (audioModeCurrent() == AudioMode::Radio && statusSource.load() == int(AudioMode::Radio) &&
               !clockShown && !BSettings && !audioInfoVisible && !emptyPresetAt && !alarmSounding &&
               !ampNoticeVisible && !sendspinCodeVisible && !MuseHA::active() &&
               MuseDuplex::control.mode == MuseDuplex::Mode::Off) {
        // The stream owner handles stop/reconnect, just like a long OK on the remote.
        MuseRadioTransport::state.request(MuseRadioTransport::Request::Toggle);
      }
#endif
    }
    ////////////////////////////////////////////////////////////////////////
    // new station search give up
    ////////////////////////////////////////////////////////////////////////
    if (modSta == true)
    {
      if (millis() > (lastModTime + 4000))
      {
        displayON();
        modSta = false;
      }
    }

  }

  /////////////////////////////////////////////////////////////////////////
  // Display refresh
  /////////////////////////////////////////////////////////////////////////
  if ((toDisplay != 0) && (Bdonate == false) && !usbDisplayBusy && !captivePortalApReady)
  {
    displayON();
    switch (toDisplay)
    {
      case 1:
      case 2:
        jaugeB = false;
        toDisplay = 0;
        break;
      case 3:
        jaugeB = true;
        volumeShownAt = millis();
        toDisplay = 4;
        break;
      case 4 :
        //
        if (uint32_t(millis() - volumeShownAt) >= 3200) toDisplay = 2;
        break;
    }


  }
#if ENABLE_MUSE_LMS
  if (levelOwner==AudioMode::Radio && !restoreRadio &&
      audioModeCurrent()==AudioMode::Radio && !receiverHasLevel.load()) {
    radioLevel=vol; radioPrevious=Pvol; radioMuted=muteON;
  }
#endif
  if (volumeSavePending &&
#if ENABLE_MUSE_LMS
      !receiverHasLevel.load() &&
#endif
      (uint32_t)(millis() - volumeChangedAtMs) >= 750) {
#if ENABLE_MUSE_LMS
    if (saveStoredInt(volumePath, radioMuted ? radioPrevious : radioLevel)) {
#else
    if (saveStoredInt(volumePath, vol)) {
#endif
      volumeSavePending = false;
    } else {
      printf("Failed to persist volume %d; retrying\n", vol);
      volumeChangedAtMs = millis();
    }
  }
  if (emptyPresetAt && millis() - emptyPresetAt >= 1500) emptyPresetAt = 0;
#if ENABLE_MUSE_LMS
  serviceLmsLevel();
  if (!captivePortalApReady && !BSettings && !Bdonate && !usbDisplayBusy) {
    static bool browserShown = false;
    const bool shown = lmsBrowserService(tft);
    if (browserShown && !shown) {
      // The browser covered the body and the footer: clear them for the
      // playback screen, which repaints its own parts on the next pass.
      tft.setRotation(1);
      tft.fillRect(0, STATUS_BAR_H, 320, BODY_BOTTOM - STATUS_BAR_H, TFT_BLACK);
    }
    browserShown = shown;
  }
#endif
  // Nothing else (clock, portal, setup, USB display) covers the screen.
  const bool screenFree = !clockShown && !captivePortalApReady && !BSettings && !Bdonate && !usbDisplayBusy;
  bool ampCard=false, pairingCard=false;
#if ENABLE_MUSE_LMS
  ampCard=serviceAmpNotice(screenFree && !modSta && !emptyPresetAt && !lmsBrowserIsOpen() &&
                           !alarmSounding && !MuseHA::active() && !audioInfoVisible
#ifdef MUSE_RECOVERY_B
                           && !museUpdateOwnsDial()
#endif
                           );
  pairingCard=serviceSendspinCode(screenFree && !ampCard && !settingsMenuOpen.load() &&
                                 !modSta && !emptyPresetAt && !lmsBrowserIsOpen() &&
                                 !alarmSounding && !MuseHA::active() && !audioInfoVisible);
#endif
  if (screenFree && !ampCard && settingsMenuOpen.load()) drawSettingsMenu();
  if (screenFree && !(localUiDisplayOverrideMask & LOCAL_UI_CAPTIVE_PORTAL)) {
    drawStatusBar(statusBarDirty.exchange(false));
    static int shownHints = -1;
#if ENABLE_MUSE_LMS
    const int hints = settingsMenuOpen.load() ? HINTS_SETTINGS : lmsBrowserIsOpen() ? HINTS_BROWSER
                    : lmsPageVisible() ? HINTS_LMS : HINTS_PRESETS;
#else
    const int hints = settingsMenuOpen.load() ? HINTS_SETTINGS : HINTS_PRESETS;
#endif
    if (footerDirty.exchange(false) || hints != shownHints) drawFooterHints(hints);
    shownHints = hints;
  } else {
    statusBarDirty = true;   // another screen covers them: redraw on return
    footerDirty = true;
  }
  servicePlaybackDisplay(screenFree && !ampCard && !pairingCard && !settingsMenuOpen.load() && !modSta && !emptyPresetAt
#if ENABLE_MUSE_LMS
                         && !lmsBrowserIsOpen()
#endif
                         );
#if ENABLE_MUSE_LMS
  duplexFooter(!captivePortalApReady && !BSettings && !Bdonate && !usbDisplayBusy);
#endif
#if MUSE_LVGL
  // Pace the visible spectrum from a fixed clock. Include the drawing time
  // in the budget and never busy-wait or catch up a backlog after a stall.
  static uint32_t deadlineUs;
  static bool pacing;
  if (animateSpectrum) {
    constexpr int32_t period = 66667;
    if (!pacing) deadlineUs = cycleBegan;
    pacing = true;
    deadlineUs += period;
    const uint32_t nowUs = micros();
    int32_t left = int32_t(deadlineUs - nowUs);
    if (left < -period / 2) { deadlineUs = nowUs; left = 0; }
    delay(left > 8000 ? (left + 500) / 1000 : 8);
    return;
  }
  pacing = false;
#endif
  delay(100);
}

void audio_info(const char *info) {
#define maxRetries 4
  // Serial.print("info        "); Serial.println(info);
  if (strstr(info, "SampleRate=") != nullptr)
  {
    sscanf(info, "SampleRate=%d", &sampleRate);
    printf("==================>>>>>>>>>>%d\n", sampleRate);
  }
#if !ENABLE_MUSE_LMS
  // The Squeezelite player owns connection state in playRadio. Descriptive
  // decoder events (including "Closing web stream") are not connection ACKs.
  connected = true;
  if (strstr(info, "failed") != nullptr) {
    connected = false;
    printf("failed\n");

    setPlaybackLabels(AudioMode::Radio, "", "Connecting...", false);
    delay(500);
    printf("RSSI = %d dB\n", WiFi.RSSI());


    //    printf("RSSI = %d dB\n", WiFi.RSSI());
    wifiMulti.run();


    if (WiFi.status() != WL_CONNECTED )
    {
      WiFi.disconnect(true);
      wifiMulti.run();
      delay(1500);
    }

  }
#endif
}

void QRcreate(void)
{
  tft.fillScreen(TFT_WHITE);  // Changed to white background for better contrast

  // Read the URL stored in the file
  File ln = LittleFS.open("/QR", FILE_READ);
  if (!ln) {
    printf("Error: Unable to open file /QR\n");
    return;
  }

  // Read file data and store URL in a buffer
  char baseUrl[120];  // Maximum URL size
  ln.read((uint8_t*)baseUrl, sizeof(baseUrl) - 1);
  baseUrl[ln.size()] = 0;  // Terminate the string
  ln.close();

  // Get ESP32 MAC address
  String macAddress = WiFi.macAddress();
  macAddress.replace(":", "");  // Remove colons

  // Build complete URL with MAC address
  String fullUrl = String(baseUrl) + "?serial=" + macAddress;

  // Log to verify complete URL
  printf("Complete URL: %s\n", fullUrl.c_str());

  // Convert string to char array for QRCode library
  char qrData[256];  // Maximum QR buffer size, increase if necessary
  fullUrl.toCharArray(qrData, sizeof(qrData));

  // Generate QR code from complete URL
  QRCode qrcode;
  uint8_t qrcodeData[qrcode_getBufferSize(4)];  // Use version 4 for more capacity
  qrcode_initText(&qrcode, qrcodeData, 4, 0, qrData);

  // Display text above QR code

  tft.setTextSize(2);
  tft.setTextColor(TFT_WHITE, TFT_BLUE);
  tft.setTextDatum(TC_DATUM);

  tft.setCursor((tft.width() - tft.textWidth("Scan to add radio stations")) / 2, 20);
  tft.print("Scan to add radio stations");
  tft.setTextSize(1);
  // Display QR code on TFT screen
  uint16_t scale = 5;  // Increase scale to make QR code more readable
  uint16_t offsetX = (tft.width() - qrcode.size * scale) / 2;
  uint16_t offsetY = (tft.height() - qrcode.size * scale) / 2 + 20;  // Add 20 pixels to move QR code down

  for (uint8_t y = 0; y < qrcode.size; y++) {
    for (uint8_t x = 0; x < qrcode.size; x++) {
      uint16_t color = qrcode_getModule(&qrcode, x, y) ? TFT_BLACK : TFT_WHITE;
      tft.fillRect(offsetX + x * scale, offsetY + y * scale, scale, scale, color);
    }
  }
}

void audio_id3data(const char *info) { //id3 metadata
  Serial.print("id3data     "); Serial.println(info);
}
void audio_eof_mp3(const char *info) { //end of file
  Serial.print("eof_mp3     "); Serial.println(info);
}
void audio_showstation(const char *info) {
  Serial.print("station     "); Serial.println(info);
}
void audio_showstreaminfo(const char *info) {
  Serial.print("streaminfo  "); Serial.println(info);
  if (audioModeAllows(AudioMode::Radio)) setRadioStreamInfo(info, UINT32_MAX);
}
void audio_showstreamtitle(const char *info) {
  Serial.print("streamtitle "); Serial.println(info);
  if (audioModeAllows(AudioMode::Radio)) {
#if ENABLE_MUSE_LMS
    radioMedia::icyText(info);
#else
    setPlaybackLabels(AudioMode::Radio, info, "", false);
#endif
  }
}
void audio_bitrate(const char *info) {
  Serial.print("bitrate     "); Serial.println(info);
  uint32_t rate = strtoul(info, nullptr, 10);
  if (rate >= 1000) rate /= 1000;   // bits/s
  if (audioModeAllows(AudioMode::Radio) && rate) setRadioStreamInfo(nullptr, rate);
}
void audio_commercial(const char *info) { //duration in sec
  Serial.print("commercial  "); Serial.println(info);
}
void audio_icyurl(const char *info) { //homepage
  // Serial.print("icyurl      ");Serial.println(info);
}
void audio_lasthost(const char *info) { //stream URL played
  Serial.print("lasthost    "); Serial.println(info);
}
void audio_eof_speech(const char *info) {
  Serial.print("eof_speech  "); Serial.println(info);
}

static void audioEvent(Audio::msg_t msg) {
  const char* info = msg.msg ? msg.msg : "";
  switch (msg.e) {
    case Audio::evt_info:
    case Audio::evt_log:
      audio_info(info);
      break;
    case Audio::evt_id3data:
      audio_id3data(info);
      break;
    case Audio::evt_eof:
      audio_eof_mp3(info);
      break;
    case Audio::evt_name:
      audio_showstation(info);
      break;
    case Audio::evt_icydescription:
      audio_showstreaminfo(info);
      break;
    case Audio::evt_streamtitle:
      audio_showstreamtitle(info);
      break;
    case Audio::evt_bitrate:
      audio_bitrate(info);
      break;
#if ENABLE_MUSE_LMS
    case Audio::evt_icylogo:
      if (audioModeAllows(AudioMode::Radio)) radioMedia::icyImage(info);
      break;
#endif
    case Audio::evt_icyurl:
      audio_icyurl(info);
      break;
    case Audio::evt_lasthost:
      audio_lasthost(info);
      break;
    default:
      break;
  }
}

void fetchStationList() {
  ensureLocalRadioData();
  printf("Local radio presets/catalog ready; remote station server disabled.\n");
  return;
#if 0
  // Lire l'URL de base à partir du fichier /QR
  File ln = LittleFS.open("/QR", FILE_READ);
  if (!ln) {
    printf("Erreur : Impossible d'ouvrir le fichier /QR\n");
    return;
  }
  char baseUrl[120];  // Ajustez la taille si nécessaire
  size_t len = ln.readBytes(baseUrl, sizeof(baseUrl) - 1);
  baseUrl[len] = '\0';  // Terminer la chaîne de caractères
  ln.close();

  // Obtenir l'adresse MAC
  String macAddress = WiFi.macAddress();
  macAddress.replace(":", "");  // Supprimer les deux-points

  // Construire l'URL complète
  String fullUrl = String(baseUrl) + "?serial=" + macAddress + "&action=get";

  printf("Récupération de la liste des stations à partir de: %s\n", fullUrl.c_str());

  // Effectuer une requête HTTP GET
  HTTPClient http;
  http.begin(fullUrl);

  int httpCode = http.GET();
  if (httpCode > 0) {
    printf("Code retour HTTP GET : %d\n", httpCode);

    // Si le serveur retourne un code 302 (Redirection)
    if (httpCode == HTTP_CODE_MOVED_PERMANENTLY || httpCode == HTTP_CODE_FOUND) { // 302 is HTTP_CODE_FOUND
      String newLocation = http.header("Location"); // Lire l'en-tête "Location"
      if (newLocation.length() > 0) {
        printf("Redirection vers: %s\n", newLocation.c_str());

        // Suivre la redirection
        http.end(); // Fermer la première connexion
        http.begin(newLocation); // Effectuer une nouvelle requête vers la nouvelle URL

        httpCode = http.GET(); // Envoyer la nouvelle requête
        printf("Code retour après redirection: %d\n", httpCode);
      } else {
        printf("Erreur: Aucun en-tête 'Location' trouvé pour la redirection\n");
        http.end();
        return;
      }
    }

    if (httpCode == HTTP_CODE_OK) {
      String payload = http.getString();
      printf("Payload reçu :\n%s\n", payload.c_str());

      // Parser la réponse JSON
      DynamicJsonDocument doc(2048);  // Ajustez la taille si nécessaire

      DeserializationError error = deserializeJson(doc, payload);
      if (error) {
        printf("Erreur de désérialisation JSON: %s\n", error.c_str());
        return;
      }

      if (doc.is<JsonArray>()) {
        JsonArray stations = doc.as<JsonArray>();
        if (stations.size() > 0) {
          // Mettre à jour les fichiers /linkS et /nameS
          File linkFile = LittleFS.open("/linkS", FILE_WRITE);
          File nameFile = LittleFS.open("/nameS", FILE_WRITE);
          if (!linkFile || !nameFile) {
            printf("Erreur : Impossible d'ouvrir les fichiers /linkS ou /nameS en écriture\n");
            return;
          }

          for (JsonObject station : stations) {
            const char* name = station["name"];
            const char* url = station["url"];
            // Écrire dans les fichiers
            nameFile.println(name);
            linkFile.println(url);
          }

          linkFile.close();
          nameFile.close();

          printf("Liste des stations mise à jour depuis le serveur\n");
        } else {
          printf("Aucune station trouvée dans la réponse du serveur, utilisation des stations par défaut\n");
        }
      } else {
        printf("La réponse du serveur n'est pas un tableau JSON\n");
      }

    } else {
      printf("Code HTTP inattendu après redirection: %d\n", httpCode);
    }
  } else {
    printf("Échec de la requête HTTP GET, erreur: %s\n", http.errorToString(httpCode).c_str());
  }
  http.end();
#endif
}
void FactoryTest() {

  int FILESIZE;
#define bytesToRead 128
  uint8_t b[bytesToRead];
  //bool started = false;
  // SD 1 wire
#define clk         14
#define cmd         15
#define d0          2

#define SDA         18
#define SCL         11


#define I2S_DOUT      17
#define I2S_BCLK      5
#define I2S_LRC       16
#define I2S_DIN       4
#if ENABLE_LEGACY_FACTORY_I2S
#define I2SW (i2s_port_t)0
#define I2SR (i2s_port_t)1
#endif

  // SD 1 wire
#define clk         14
#define cmd         15
#define d0          2
#define EN_4G           GPIO_NUM_38
#define nominalVal 2700
#define alertVal  350
#define zeroVal   2000

  int adcValue;
  int res;



  gpio_set_level(EN_4G, 1);

  IRrecv irrecv(IR);
  decode_results results;


  WiFiClient espClient;
  PubSubClient client(espClient);
  bool testON;
  time_t now;
  struct tm timeinfo;
  char timeStr[60];

  uint8_t header[] = {
    0x52, 0x49, 0x46, 0x46, //"RIFF"
    0x24, 0x7D, 0x00, 0x00, //taille fichier - 8 (little endian)
    0x57, 0x41, 0x56, 0x45, //"WAVE"
    0x66, 0x6d, 0x74, 0x20, //"fmt "
    0x10, 0x00, 0x00, 0x00, //nb d'octets du bloc
    0x01, 0x00,             //format PCM
    0x02, 0x00,             //nombre de canaux
    0x40, 0x1F, 0x00, 0x00, //frequence d'echantillonnage 8000
    0x00, 0x7D, 0x00, 0x00, //nombre d'octets a lire par seconde   32000
    0x02, 0x00,             //nombre d'octets par bloc d'échantillonnage
    0x10, 0x00,             //nb de bits par echantillon
    0x64, 0x61, 0x74, 0x61, //"data"
    0x00, 0x7D, 0x00, 0x00
  };   //nombre d'octets de donnees

#define BLOCK_SIZE 128

  // Configuration pour I2S0 (écriture)
#if ENABLE_LEGACY_FACTORY_I2S
  i2s_config_t i2s_config_write = {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX),
    .sample_rate = 8000,
    .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
    .channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT,
    .communication_format = I2S_COMM_FORMAT_I2S_MSB,
    .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
    .dma_buf_count = 8,
    .dma_buf_len = 128/*,

    .use_apll = false,
    .tx_desc_auto_clear = true,
    .fixed_mclk = 0
*/
  };

  // Configuration pour I2S1 (lecture)
  i2s_config_t i2s_config_read = {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX),
    .sample_rate = 8000,
    .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
    .channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT,
    .communication_format = I2S_COMM_FORMAT_I2S_MSB,
    .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
    .dma_buf_count = 8,
    .dma_buf_len = 128/*,
    .use_apll = false,
    .tx_desc_auto_clear = true,
    .fixed_mclk = 0
*/
  };

  // Configuration des broches pour I2S0 (écriture)
  i2s_pin_config_t pin_config_write = {
    .bck_io_num = I2S_BCLK,
    .ws_io_num = I2S_LRC,
    .data_out_num = I2S_DOUT,
    .data_in_num = I2S_PIN_NO_CHANGE
  };

  // Configuration des broches pour I2S1 (lecture)
  i2s_pin_config_t pin_config_read = {
    .bck_io_num = I2S_BCLK,
    .ws_io_num = I2S_LRC,
    .data_out_num = I2S_PIN_NO_CHANGE,
    .data_in_num = I2S_DIN
  };
#endif



#define RECB CLICK1B
#define bytesToRead 128
  //  uint8_t b[bytesToRead];
  char buf[20];
  Serial.begin(115200);

  ///////////////////////////////////////////////////////
  // init gpios
  ///////////////////////////////////////////////////////
  //gpio_reset_pin
  gpio_reset_pin(CLICK1);
  gpio_reset_pin(CLICK2);
  gpio_reset_pin(EN_4G);
  gpio_reset_pin(JACK_DETECT);
  gpio_reset_pin(USB_DETECT);
  //gpio_set_direction
  gpio_set_direction(CLICK1, GPIO_MODE_INPUT);
  gpio_set_direction(CLICK2, GPIO_MODE_INPUT);
  gpio_set_direction(JACK_DETECT, GPIO_MODE_INPUT);
  gpio_set_direction(USB_DETECT, GPIO_MODE_INPUT);
  //gpio_set_pull_mode
  gpio_set_pull_mode(CLICK1, GPIO_PULLUP_ONLY);
  gpio_set_pull_mode(CLICK2, GPIO_PULLUP_ONLY);
  gpio_set_pull_mode(JACK_DETECT, GPIO_PULLUP_ONLY);
  gpio_set_pull_mode(USB_DETECT, GPIO_PULLUP_ONLY);
  // power enable
  gpio_reset_pin(PA);
  gpio_set_direction(PA, GPIO_MODE_OUTPUT);
  // 4G enable
  gpio_set_direction(EN_4G, GPIO_MODE_OUTPUT);

  //////////////////////////////////////////////////
  //Encoders init
  //////////////////////////////////////////////////
  ESP32Encoder::useInternalWeakPullResistors = puType::up;
  volEncoder.attachHalfQuad(ENC_A1, ENC_B1);
  staEncoder.attachHalfQuad(ENC_A2, ENC_B2);


  xTaskCreatePinnedToCore(keyb, "keyb", 5000, NULL, 5, NULL, 0);


  //////////////////////////////////////////////////////
  //Screen init
  //////////////////////////////////////////////////////
  printf("screen init...\n");
  tft.init();
  tft.setRotation(1);
  headerS("Ros&Co", TFT_NAVY);
  tft.setTextColor(TFT_WHITE);
  tft.setTextDatum(TC_DATUM);
  //  tft.fillScreen(TFT_NAVY);
  tft.drawString("FACTORY TEST", 160, 115, 4);


  ///////////////////////////////////////////////////////
  // test#1 buttons
  //////////////////////////////////////////////////////

  RECB = false;
  delay(2000);
  headerL("test#1 : Buttons", "try each, from left to right bottom to top", TFT_NAVY);
  tft.fillRect(130, 100, 70, 70, TFT_WHITE);
  tft.fillRect(132, 102, 66, 66, TFT_NAVY);
  tft.setTextColor(TFT_RED);
  tft.setTextDatum(TC_DATUM);
  for (int i = 0; i < 4; i++)
  {
    while (button_get_level(i) == 1) delay(100);
    sprintf(buf, "SW%d\n", i + 1);
    tft.fillRect(132, 102, 66, 66, TFT_NAVY);
    tft.drawString(buf, 170, 125, 4);

    delay(100);
  }
  RECB = false;
  delay(500);
  tft.fillRect(132, 102, 66, 66, TFT_NAVY);
  delay(500);
  tft.drawString("OK", 170, 125, 4);
  delay(1000);


  ///////////////////////////////////////////////////////
  //test#2 Jack detect
  ///////////////////////////////////////////////////////
  headerL("test#2 : Jack detect", "plug an audio cable", TFT_NAVY);
  tft.fillRect(130, 100, 70, 70, TFT_WHITE);
  tft.fillRect(132, 102, 66, 66, TFT_NAVY);
  int ndj = 0;
  while (gpio_get_level(JACK_DETECT) == 1) delay(50);
  delay(500);
  tft.fillRect(132, 102, 66, 66, TFT_NAVY);
  delay(500);
  tft.setTextColor(TFT_RED);
  tft.drawString("OK", 170, 125, 4);
  delay(2000);



  ///////////////////////////////////////////////////////
  //test#2 USB detect
  ///////////////////////////////////////////////////////
  headerL("test#2 : USB detect", "plug an usb cable", TFT_NAVY);
  tft.fillRect(130, 100, 70, 70, TFT_WHITE);
  tft.fillRect(132, 102, 66, 66, TFT_NAVY);
  while (gpio_get_level(USB_DETECT) == 0) delay(50);
  delay(500);
  tft.fillRect(132, 102, 66, 66, TFT_NAVY);
  delay(500);
  tft.setTextColor(TFT_RED);
  tft.drawString("OK", 170, 125, 4);
  delay(2000);


  ///////////////////////////////////////////////////////
  //test#3 volume encoder
  ///////////////////////////////////////////////////////
  headerL("test#3 : Volume encoder", "Turn right and left then click to terminate", TFT_NAVY);
  tft.fillRect(130, 100, 70, 70, TFT_WHITE);
  tft.fillRect(132, 102, 66, 66, TFT_NAVY);
#define maxC 10
  volEncoder.setCount(0);
  tft.setTextColor(TFT_RED);
  tft.setTextDatum(TC_DATUM);
  while (volEncoder.getCount() < maxC)
  {
    sprintf(buf, "%d\n", volEncoder.getCount());
    tft.fillRect(150, 110, 35, 35, TFT_NAVY);
    tft.drawString(buf, 170, 125, 4);
    delay(100);
  }
  volEncoder.setCount(maxC);
  while (volEncoder.getCount() > -maxC)
  {
    if (volEncoder.getCount() > maxC) continue;
    sprintf(buf, "%d\n", volEncoder.getCount());
    tft.fillRect(150, 110, 35, 35, TFT_NAVY);
    tft.drawString(buf, 170, 125, 4);
    delay(100);
  }
  sprintf(buf, "%d\n", -maxC);
  tft.fillRect(150, 110, 35, 35, TFT_NAVY);
  tft.drawString(buf, 170, 125, 4);

  while (gpio_get_level(CLICK1) == 1) delay(50);
  tft.fillRect(150, 110, 35, 35, TFT_NAVY);
  tft.drawString("OK", 170, 125, 4);
  delay(1000);
  tft.fillRect(132, 102, 66, 66, TFT_NAVY);


  ///////////////////////////////////////////////////////
  // test#4 stations encoder
  ///////////////////////////////////////////////////////
  headerL("test#4 : Stations encoder", "Turn right and left then click to terminate", TFT_NAVY);
  tft.fillRect(130, 100, 70, 70, TFT_WHITE);
  tft.fillRect(132, 102, 66, 66, TFT_NAVY);
  staEncoder.setCount(0);
  tft.setTextColor(TFT_RED);
  tft.setTextDatum(TC_DATUM);
  while (staEncoder.getCount() < maxC)
  {
    sprintf(buf, "%d\n", staEncoder.getCount());
    tft.fillRect(150, 110, 35, 35, TFT_NAVY);
    tft.drawString(buf, 170, 125, 4);
    delay(100);
  }
  staEncoder.setCount(maxC);
  while (staEncoder.getCount() > -maxC)
  {
    if (staEncoder.getCount() > maxC) continue;
    sprintf(buf, "%d\n", staEncoder.getCount());
    tft.fillRect(150, 110, 35, 35, TFT_NAVY);
    tft.drawString(buf, 170, 125, 4);
    delay(100);
  }

  sprintf(buf, "%d\n", -maxC);
  tft.fillRect(150, 110, 35, 35, TFT_NAVY);
  tft.drawString(buf, 170, 125, 4);
  while (gpio_get_level(CLICK2) == 1) delay(50);
  tft.fillRect(150, 110, 35, 35, TFT_NAVY);
  tft.drawString("OK", 170, 125, 4);
  delay(1000);


  ///////////////////////////////////////////////////////
  // test#5 Battery
  ///////////////////////////////////////////////////////
#define adcVMAX  1000
#define adcVMIN   200
  headerL("test#5 : Battery adc line", "Nothing to do...", TFT_NAVY);
  tft.fillRect(100, 100, 130, 70, TFT_WHITE);
  tft.fillRect(102, 102, 126, 66, TFT_NAVY);
  adcValue = analogRead(BAT_GAUGE_PIN) - zeroVal;
  sprintf((char*)b, "V = %d\n", adcValue);
  tft.setTextColor(TFT_RED);
  tft.drawString((const char*)b, 170, 125, 4);
  delay(2000);
  if ((adcValue < adcVMAX) && (adcValue > adcVMIN))
  {
    tft.fillRect(102, 102, 126, 66, TFT_NAVY);
    tft.drawString("OK", 170, 125, 4);
    delay(1000);
  }
  else return;


  ///////////////////////////////////////////////////////
  // test#6 Remote
  ///////////////////////////////////////////////////////
  headerL("test#6: Remote", "Press the OK button", TFT_NAVY);
  tft.fillRect(100, 100, 130, 70, TFT_WHITE);
  tft.fillRect(102, 102, 126, 66, TFT_NAVY);
  tft.setTextColor(TFT_RED, TFT_NAVY);
  tft.setTextDatum(TC_DATUM);
  irrecv.enableIRIn();
  uint32_t v;
  while (v != 0x609F)
  {
    if (irrecv.decode(&results)) {
      if (results.decode_type == NEC)
      {
        v = results.value;
        if (v != 0xffffffff) v = v & 0xFFFF;
      }
      irrecv.resume();  // Receive the next value

      delay(100);
    }
  }
  tft.fillRect(102, 102, 126, 66, TFT_NAVY);
  tft.drawString("OK", 170, 125, 4);
  delay(1000);

  ///////////////////////////////////////////////////////
  // test#7 SD
  ///////////////////////////////////////////////////////
  headerL("test#7: SD", "Nothing todo...", TFT_NAVY);
  tft.fillRect(50, 100, 220, 40, TFT_WHITE);
  tft.fillRect(52, 102, 216, 36, TFT_NAVY);
  tft.setTextColor(TFT_RED, TFT_NAVY);
  tft.setTextDatum(TC_DATUM);

  if (! SD_MMC.setPins(clk, cmd, d0)) {
    printf("Pin change failed!\n");
    tft.drawString("SD Pin change failed", 160, 110, 2);
    return;
  }
  if (!SD_MMC.begin("/sdcard", true)) {
    printf("Card Mount Failed\n");
    tft.drawString("Card mount failed", 160, 110, 2);
    return;
  }
  uint8_t cardType = SD_MMC.cardType();
  if (cardType == CARD_NONE) {
    printf("No SD_MMC card attached\n");
    tft.drawString("No SD_MMC card attached", 160, 110, 2);
    return;
  }
  printf("SD init OK\n");
  tft.drawString("SD init OK", 160, 110, 4);
  File f = SD_MMC.open("/test", FILE_WRITE);
  f.write((const uint8_t*)"1234567890", 11);
  tft.fillRect(52, 102, 216, 36, TFT_NAVY);
  tft.drawString("Writing...", 160, 110, 4);
  f.close();
  delay(1000);
  f = SD_MMC.open("/test", FILE_READ);
  char bsd[15];
  f.read((uint8_t*)bsd, 15);
  tft.fillRect(52, 102, 216, 36, TFT_NAVY);
  tft.drawString("Reading...", 160, 110, 4);
  f.close();
  delay(1000);
  if (strcmp(bsd, "1234567890") != 0) return;
  tft.fillRect(52, 102, 216, 36, TFT_NAVY);
  tft.drawString("OK", 160, 110, 4);


  ///////////////////////////////////////////////////////
  // test#8 WiFi
  ///////////////////////////////////////////////////////
  headerL("test#8: WiFi-> xhkap", "Nothing todo...", TFT_NAVY);
  tft.fillRect(50, 100, 220, 40, TFT_WHITE);
  tft.fillRect(52, 102, 216, 36, TFT_NAVY);
  tft.setTextColor(TFT_RED, TFT_NAVY);
  tft.setTextDatum(TC_DATUM);

  tft.drawString("Connecting...", 160, 110, 4);
#define TOMax 22

  WiFi.mode(WIFI_STA);
  WiFi.begin("xhkap", "12345678");
  int to = 0;
  while ((!WiFi.isConnected()) && (to < TOMax))
  {
    to++;
    delay(1000);
  }
  printf("%d   %d\n", to, WiFi.isConnected());
  if (to < TOMax)
  {
    printf("Connected to xhkap(4G)\n");
    tft.fillRect(52, 102, 216, 36, TFT_NAVY);
    tft.drawString("Connected...", 160, 110, 4);
  }
  else
  {
    tft.fillRect(52, 102, 216, 36, TFT_NAVY);
    tft.drawString("Connection failed...", 160, 110, 4);
    for (;;);
  }
  delay(1000);
  sprintf((char*)b, "RSSI = %d dB\n", WiFi.RSSI());
  tft.setTextColor(TFT_RED, TFT_NAVY);
  tft.fillRect(52, 102, 216, 36, TFT_NAVY);
  tft.drawString((const char*)b, 160, 110, 4);
  delay(2000);

  ///////////////////////////////////////////////////////
  // test#9 Audio => speaker
  ///////////////////////////////////////////////////////
#if ENABLE_LEGACY_FACTORY_I2S
  headerL("test#9 Audio => Speaker", "nothing to do...", TFT_NAVY);
  tft.fillRect(50, 100, 220, 40, TFT_WHITE);
  tft.fillRect(52, 102, 216, 36, TFT_NAVY);
  tft.setTextColor(TFT_RED, TFT_NAVY);
  tft.setTextDatum(TC_DATUM);
  //I2S init
  i2s_driver_install(I2SW, &i2s_config_write, 0, NULL);
  i2s_set_pin(I2SW, &pin_config_write);
  i2s_set_clk(I2SW, 8000, (i2s_bits_per_sample_t)16, (i2s_channel_t)2);
  i2s_zero_dma_buffer(I2SW);
  i2s_stop(I2SW);
  delay(1000);


  //ES8388 codec init
  Wire.setPins(SDA, SCL);
  Wire.begin();
  res = ES8388_Init();
  delay(500);
  tft.fillRect(52, 102, 216, 36, TFT_NAVY);
  tft.drawString("Playing...", 160, 110, 4);
  printf("mono\n");
  gpio_set_level(PA, 1);
  //mono (L+R)/2
  ES8388_Write_Reg(29, 0x20);
  // Right DAC phase inversion + click free power up/down
  ES8388_Write_Reg(28, 0x14);
  // DAC power-up LOUT1/ROUT1 enabled
  ES8388_Write_Reg(4, 0x30);
  i2s_start(I2SW);
  LittleFS.begin();
  int n;
  size_t t;
  f = LittleFS.open("/leftright.wav", FILE_READ);
  f.seek(44);
  do
  {
    n = f.read(b, BLOCK_SIZE );
    i2s_write(I2SW, b, n, &t, portMAX_DELAY);
  } while (n > 0);
  i2s_zero_dma_buffer(I2SW);

  f.close();
  delay(500);
  tft.fillRect(52, 102, 216, 36, TFT_NAVY);
  tft.drawString("  OK", 160, 110, 4);
  delay(1000);

  ///////////////////////////////////////////////////////
  // test#10 Audio => headphones
  ///////////////////////////////////////////////////////
  headerL("test#10 Audio => HP", "plug in HP ", TFT_NAVY);
  tft.fillRect(50, 100, 220, 40, TFT_WHITE);
  tft.fillRect(52, 102, 216, 36, TFT_NAVY);
  tft.setTextColor(TFT_RED, TFT_NAVY);
  tft.drawString("Playing...", 160, 110, 4);
  tft.setTextDatum(TC_DATUM);
  while (gpio_get_level(JACK_DETECT) == 1) delay(50);
  delay(1000);
  gpio_set_level(PA, 0);
  //stereo
  ES8388_Write_Reg(29, 0x00);
  // no Right DAC phase inversion + click free power up/down
  ES8388_Write_Reg(28, 0x10);
  // DAC power-up LOUT2/ROUT2 enabled
  ES8388_Write_Reg(4, 0x0C);
  f = LittleFS.open("/leftright.wav", FILE_READ);
  f.seek(44);
  do
  {
    n = f.read(b, BLOCK_SIZE );
    i2s_write(I2SW, b, n, &t, portMAX_DELAY);
  } while (n > 0);
  i2s_zero_dma_buffer(I2SW);
  i2s_stop(I2SW);
  f.close();
  delay(500);
  tft.fillRect(52, 102, 216, 36, TFT_NAVY);
  tft.drawString("  OK", 160, 110, 4);
  delay(1000);


  ///////////////////////////////////////////////////////////////////
  // test #11 Microphones
  ///////////////////////////////////////////////////////////////////
  headerL("test#11 : Microphones", "Click1 and speak", TFT_NAVY);
  tft.fillRect(50, 100, 220, 40, TFT_WHITE);
  tft.fillRect(52, 102, 216, 36, TFT_NAVY);
  tft.setTextColor(TFT_RED, TFT_NAVY);
  tft.setTextDatum(TC_DATUM);
  i2s_driver_install(I2SR, &i2s_config_read, 0, NULL);
  i2s_set_pin(I2SR, &pin_config_read);
  i2s_set_clk(I2SR, 8000, (i2s_bits_per_sample_t)16, (i2s_channel_t)2);
  i2s_stop(I2SR);
  i2s_start(I2SR);
  i2s_zero_dma_buffer(I2SR);
  printf("mono\n");
  gpio_set_level(PA, 1);
  //mono (L+R)/2
  ES8388_Write_Reg(29, 0x20);
  // Right DAC phase inversion + click free power up/down
  ES8388_Write_Reg(28, 0x14);
  // DAC power-up LOUT1/ROUT1 enabled
  ES8388_Write_Reg(4, 0x30);
#define bytesToRead 128
  // uint8_t b[bytesToRead];
  printf("0\n");
  RECB = false;
  while (RECB == false) delay(10);

  i2s_start(I2SR);
  RECB = false;
  testON = true;
  printf("1\n");
  f = SD_MMC.open("/record.wav", FILE_WRITE);
  f.seek(44);
  //    int n;
  int i;
  //   size_t t;
  uint32_t s = 44;
  headerL("test#11 : Microphones", "Click1 to stop recording", TFT_NAVY);
  while (RECB == false)
  {
    i = 0;
    n = 0;
    do
    {
      while (n == 0) i2s_read(I2SR, &b[i], BLOCK_SIZE, (size_t*)&n, portMAX_DELAY);
      i = i + n;
    } while ((i < bytesToRead) && (RECB == false));

    f.write(b, i);
    s += i;
  }

  printf("writing header...\n");
  f.seek(0);
  header[40] = s & 0xFF;
  header[41] = (s >> 8) & 0xFF;
  header[42] = (s >> 16) & 0xFF;
  header[43] = (s >> 24) & 0xFF;
  header[4] = (s - 8) & 0xFF;
  header[5] = ((s - 8) >> 8) & 0xFF;
  header[6] = ((s - 8) >> 16) & 0xFF;
  header[7] = ((s - 8) >> 24) & 0xFF;
  f.write(header, 44);
  printf("end\n");
  f.seek(s);
  f.close();
  delay(100);
  RECB = false;
  //   while (RECB == false) delay(10);
  headerL("test#11 : Microphones", "Playing...", TFT_NAVY);
  i2s_stop(I2SR);
  i2s_set_pin(I2SW, &pin_config_write);
  i2s_set_clk(I2SW, 8000, (i2s_bits_per_sample_t)16, (i2s_channel_t)2);
  i2s_start(I2SW);
  f = SD_MMC.open("/record.wav", FILE_READ);
  f.seek(44);
  do
  {
    n = f.read(b, BLOCK_SIZE);
    i2s_write(I2SW, b, n, &t, portMAX_DELAY);
  } while (n > 0);
  i2s_zero_dma_buffer(I2SW);
  i2s_stop(I2SW);
  f.close();
  RECB = false;
  testON = false;
#else
  headerL("test#9-11 Audio I2S", "disabled on Arduino 3", TFT_NAVY);
  delay(1000);
#endif


  delay(500);
  tft.setTextColor(TFT_WHITE, TFT_NAVY);
  tft.setTextDatum(TC_DATUM);
  tft.fillScreen(TFT_NAVY);

  tft.fillRect(52, 102, 216, 36, TFT_NAVY);
  tft.drawString("  OK", 160, 110, 4);
  delay(1000);

  //////////////////////////////////////////////////////////////////
  // initialisation temps NTP
  //
  ////////////////////////////////////////////////////////////////////
  // time zone init
  setenv("TZ", "CEST-1", 1);
  tzset();
  //sntp init
  sntp_setoperatingmode(SNTP_OPMODE_POLL);
  sntp_setservername(0, "pool.ntp.org");
  sntp_init();
  int retry = 0;
  while ((timeinfo.tm_year < (2016 - 1900)) && (++retry < 20))
  {
    delay(500);
    time(&now);
    localtime_r(&now, &timeinfo);
  }
  time(&now);
  localtime_r(&now, &timeinfo);
  sprintf(timeStr, "ID: %s Ok on : %4d %02d %02d  %02d:%02d:%02d\n", WiFi.macAddress().c_str(), timeinfo.tm_year + 1900, timeinfo.tm_mon + 1, timeinfo.tm_mday, timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec);
  printf("==>> %s\n", timeStr);



  ////////////////////////////////////////////////////////////
  // connecting to Google sheets
  ////////////////////////////////////////////////////////////
  delay(3000);
  printf("Google sheets\n");
  //    String uniqueID = String((uint32_t)(ESP.getEfuseMac() >> 32), HEX) + String((uint32_t)ESP.getEfuseMac(), HEX) ;
  String uniqueID = String(timeStr);
  String data = "id=" + uniqueID;
  printf("1\n");
  const char* googleScriptURL = "https://script.google.com/macros/s/AKfycbyNtmE7-G77xtEAAL8aoCWozyrNJcV2hoqTdlHBWbix1YImqDyb7lI8znLH3R11cq_s/exec";
  printf("11\n");
  HTTPClient http;
  printf("12\n");
  http.begin(googleScriptURL);
  printf("13\n");
  http.addHeader("Content-Type", "application/x-www-form-urlencoded");
  printf("14\n");
  int httpResponseCode = http.POST(data);
  printf("15\n");
  delay(3000);
  printf("2\n");
  if (httpResponseCode > 0) {
    String response = http.getString();
    printf("3\n");
    printf("%x\n", httpResponseCode);
    Serial.println(response);
  } else {
    Serial.print("Error on sending POST: ");
    Serial.println(httpResponseCode);
  }

  http.end();

  tft.fillRect(50, 100, 220, 40, TFT_WHITE);
  tft.fillRect(52, 102, 216, 36, TFT_NAVY);
  tft.drawString("Wait...", 160, 110, 4);
  delay(2000);
  tft.setRotation(1);
  headerS("Ros&Co", TFT_NAVY);
  tft.setTextColor(TFT_WHITE);
  tft.setTextDatum(TC_DATUM);
  tft.drawString("TEST OK", 160, 115, 4);
  delay(2000);
  ESP.restart();
}
