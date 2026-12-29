#pragma once
#include "MuseSpeaker.h"
#include "MuseIdle.h"
#include "MuseTour.h"
// The on-device settings menu, drawn as a ListView. Host-portable: the owner
// stores the values and applies them (tools/lms-view-sim can drive it).
//
//   Connections     >    Wi-Fi portal and service status
//   Audio           >    Sound profile, equalizer, loudness, ten bands, diagnostics
//   Actions         >    Sendspin sharing and Home Assistant shortcuts
//   Screen          >    Colour, Brightness, Off on battery, Off on USB power,
//                        Clock when off (dim clock instead of black), Time zone
//   Sources         >    Start-up source (Radio, USB when connected, Squeezelite
//                        or last used), Return to radio when playback stops
//   Sleep timer     Off  mutes and turns the screen off
//   System          >    Update, Restart, Forget Wi-Fi (both press twice)
//   About           >    version, network, battery, memory
//
// Back in a submenu returns to the main menu; Back there, or Home, leaves.
// Select on a value starts changing it ("< 30 s >"); the knob then changes
// the value, and Select or Back keeps it.
#include <stdint.h>
#include "ListView.h"
#include "MuseEqualizer.h"
#include "MuseRoomPanel.h"
#include "MuseMultiroom.h"

enum class SettingsResult : uint8_t {
  None,        // redraw
  Changed,     // a value was kept: store it
  Portal,      // open the settings portal
  Diagnostics, Update, Calibration,
  Share, Shortcut1, Shortcut2, Shortcut3, ShortcutCheck,
  Restart,     // confirmed
  ForgetWifi,  // confirmed
  Close,       // leave the menu
};

constexpr int kScreenTimeoutCount = 6;
int screenTimeoutSeconds(int index);   // 0 = never
const char* screenTimeoutName(int index);
constexpr int kBrightnessCount = 5;
int brightnessPercent(int index);
constexpr int kSleepTimerCount = 6;
int sleepTimerMinutes(int index);      // 0 = off
constexpr int kTimeZoneCount = 14;
constexpr int kDefaultTimeZone = 2;    // Central Europe
const char* timeZoneName(int index);
const char* timeZonePosix(int index);  // for setenv("TZ")
enum StartupSource : int { STARTUP_LAST, STARTUP_RADIO, STARTUP_USB, STARTUP_SQUEEZELITE, kStartupSourceCount };
const char* startupSourceName(int index);

struct SettingsValues {
  int speakerMode = MuseSpeaker::ClassD;
  int theme = 0;              // azure
  int brightness = kBrightnessCount - 1;   // 100 %
  int screenOffBattery = 2;   // index into the timeouts: 30 s
  int screenOffUsb = 0;       // never
  int startup = STARTUP_RADIO;
  int radioAfterLms = 0;      // a source ended or was lost: play the radio
  int idleMode = MuseIdle::Inactivity; // preserve existing USB/battery timeouts
  int clock = 0;              // 1: dim clock when the screen times out
  int timeZone = kDefaultTimeZone;
  MuseEqualizerSettings sound = museBalanced, custom = museFlat;
  int word=0, sensitivity=0, follow=0, action=0;
  bool armed=false, paired=false, ha=false, wakeSound=true;
  // Volume is zero-based in the settings API (0..99 -> 1..100 on the codec).
  int alarmOn=0, hour=7, minute=0, days=0, preset=0, target=33, ramp=2, snooze=1;
  int meters=0, fade=1;
  int sleepTimer = 0;         // not stored: off at every start
};

constexpr int kAboutLines = 7;

class SettingsMenu {
 public:
  MuseRoom::Panel room;
  Multiroom::Panel multi;
  MuseTour::Tour tour;
  void refreshMultiroom() { ++serial_; }
  void roomReport(MuseRoom::Report report) {
    if(report.state==room.report.state && report.progress==room.report.progress) return;
    room.update(report);
    ++serial_;
  }
  void open(const SettingsValues& values);
  SettingsResult key(ListKey key);
  bool editingSpeaker() const;
  void restoreSpeaker(int mode) { values_.speakerMode=mode; ++serial_; }
  bool editingWakeWord() const;
  bool editingWakeSound() const;
  void restoreWakeSound(bool on) { values_.wakeSound=on; ++serial_; }
  void snapshot(ListView& out) const;
  const SettingsValues& values() const { return values_; }
  void restoreSound(const MuseEqualizerSettings& sound, const MuseEqualizerSettings& custom) {
    values_.sound = sound;
    values_.custom = custom;
    serial_++;
  }
  void setMic(bool armed) { values_.armed=armed; serial_++; }
  void setUsbConnected(bool connected) {
    if (usbConnected_ != connected) { usbConnected_ = connected; ++serial_; }
  }
  bool inAbout() const { return about_; }
  // The About page, filled by the owner while it shows.
  void setAboutLine(int line, const char* name, const char* value);
  // A word at the right of the title bar, in the theme colour ("Saving...").
  void setStatus(const char* text);

 private:
  void change(int step);
  int count() const;              // rows in the list showing
  int item(int index) const;      // which setting a row is
  SettingsValues values_;
  bool usbConnected_ = true;
  int selected_ = 0;
  int top_ = 0;
  bool editing_ = false;
  int originalSpeaker_ = 0;
  int originalWord_ = 0, originalFollow_ = 0;
  bool armed_ = false;        // Restart / Forget Wi-Fi pressed once
  bool about_ = false;
  int page_ = 0;              // 0: the main menu, else a submenu
  int mainSelected_ = 0;      // the submenu's row, to return to
  char aboutName_[kAboutLines][20] = {};
  char aboutValue_[kAboutLines][40] = {};
  char status_[16] = "";
  uint32_t serial_ = 1;
};
