#include "SettingsMenu.h"
#include "MuseSpeaker.h"
#include <stdio.h>
#include <string.h>
#include "UiTheme.h"

namespace {
enum Item : int {
  I_CALIBRATION,
  I_PORTAL, I_STARTUP, I_RADIO_AFTER_LMS, I_SCREEN, I_SOURCES, I_SYSTEM, I_THEME, I_BRIGHTNESS, I_SCREEN_BATTERY, I_SCREEN_USB,
  I_CLOCK, I_TIME_ZONE, I_SLEEP, I_ABOUT, I_RESTART, I_FORGET_WIFI, I_AUDIO, I_VOICE, I_CONNECTIONS, I_DIAG, I_CHECK, I_HA, I_SPIN, I_MIC,
  I_WORD, I_LEVEL, I_FOLLOW, I_PROFILE, I_EQ, I_LOUD, I_B0, I_B9=I_B0+9, I_ALARM, I_ALARMON, I_HOUR, I_MINUTE, I_DAYS, I_PRESET, I_TARGET, I_RAMP, I_SNOOZE, I_METERS, I_FADE, I_ACTIONS, I_SHARE, I_HA1, I_HA2, I_HA3, I_HACHECK, I_IDLE_MODE, I_SPEAKER, I_MULTIROOM, I_TOUR, I_WAKE_SOUND, I_COUNT
};
// The lists: the main menu (what is used often) and its submenus.
constexpr Item kMainItems[] = {I_CONNECTIONS, I_SCREEN, I_SOURCES, I_SLEEP, I_AUDIO, I_VOICE, I_SYSTEM, I_ABOUT, I_ALARM, I_ACTIONS
#if ENABLE_MUSE_LMS || !defined(ARDUINO)
  , I_MULTIROOM
#endif
  , I_TOUR
};
constexpr Item kActions[] = {I_SHARE, I_HA1, I_HA2, I_HA3, I_HACHECK};
constexpr Item kAlarm[] = {I_ALARMON, I_HOUR, I_MINUTE, I_DAYS, I_PRESET, I_TARGET, I_RAMP, I_SNOOZE};
constexpr Item kScreenItems[] = {I_THEME, I_BRIGHTNESS, I_SCREEN_BATTERY, I_SCREEN_USB, I_IDLE_MODE, I_CLOCK, I_TIME_ZONE, I_METERS};
constexpr Item kSourcesItems[] = {I_STARTUP, I_RADIO_AFTER_LMS, I_FADE};
constexpr Item kSystemItems[] = {I_CHECK, I_RESTART, I_FORGET_WIFI};
constexpr Item kConnections[] = {I_PORTAL, I_HA, I_SPIN};
constexpr Item kAudio[] = {I_PROFILE, I_EQ, I_LOUD,
#if ENABLE_MUSE_LMS || !defined(ARDUINO)
                          I_CALIBRATION, I_SPEAKER,
#endif
                          I_B0, Item(I_B0+1), Item(I_B0+2), Item(I_B0+3), Item(I_B0+4),
                          Item(I_B0+5), Item(I_B0+6), Item(I_B0+7), Item(I_B0+8), I_B9, I_DIAG};
constexpr const char* profileNames[] = {"Balanced", "Warm", "Speech", "Flat", "Custom"};
constexpr Item kVoice[] = {I_MIC, I_WORD, I_LEVEL, I_FOLLOW
#if ENABLE_MUSE_LMS || !defined(ARDUINO)
                           , I_WAKE_SOUND
#endif
};
constexpr const char* words[] = {"Off","Okay Nabu","Hey Mycroft","Hey Jarvis"};
constexpr const char* levels[] = {"Standard","More","Most"};
struct Page { const char* title; const Item* items; int count; Item folder; };
#define PAGE(title, list, folder) {title, list, int(sizeof list / sizeof list[0]), folder}
constexpr Page kPages[] = {
  PAGE("Settings", kMainItems, I_COUNT),
  PAGE("Settings > Screen", kScreenItems, I_SCREEN),
  PAGE("Settings > Sources", kSourcesItems, I_SOURCES),
  PAGE("Connections", kConnections, I_CONNECTIONS),
  PAGE("Audio", kAudio, I_AUDIO),
  PAGE("Voice", kVoice, I_VOICE),
  PAGE("Alarm clock", kAlarm, I_ALARM),
  PAGE("Settings > System", kSystemItems, I_SYSTEM),
  PAGE("Actions", kActions, I_ACTIONS),
};
#undef PAGE
constexpr int kPageCount = sizeof kPages / sizeof kPages[0];

constexpr int kTimeouts[kScreenTimeoutCount] = {0, 15, 30, 60, 120, 300};
const char* const kTimeoutNames[kScreenTimeoutCount] = {"Never", "15 s", "30 s", "1 min", "2 min", "5 min"};
constexpr int kBrightness[kBrightnessCount] = {10, 25, 50, 75, 100};
constexpr int kSleep[kSleepTimerCount] = {0, 15, 30, 45, 60, 90};

struct TimeZone {
  const char* name;
  const char* posix;
};
constexpr TimeZone kTimeZones[kTimeZoneCount] = {
  {"UTC", "UTC0"},
  {"London, Lisbon", "GMT0BST,M3.5.0/1,M10.5.0"},
  {"Central Europe", "CET-1CEST,M3.5.0,M10.5.0/3"},
  {"Eastern Europe", "EET-2EEST,M3.5.0/3,M10.5.0/4"},
  {"Moscow, Istanbul", "<+03>-3"},
  {"India", "IST-5:30"},
  {"China", "CST-8"},
  {"Japan", "JST-9"},
  {"Sydney", "AEST-10AEDT,M10.1.0,M4.1.0/3"},
  {"Sao Paulo", "<-03>3"},
  {"New York", "EST5EDT,M3.2.0,M11.1.0"},
  {"Chicago", "CST6CDT,M3.2.0,M11.1.0"},
  {"Denver", "MST7MDT,M3.2.0,M11.1.0"},
  {"Los Angeles", "PST8PDT,M3.2.0,M11.1.0"},
};
const char* const kStartupNames[kStartupSourceCount] = {"Last used", "Radio", "USB audio", "Squeezelite"};

int clampIndex(int value, int count) { return value < 0 ? 0 : value >= count ? count - 1 : value; }
bool confirms(int item) { return item == I_RESTART || item == I_FORGET_WIFI; }
void setValue(ListRow& row, const char* text) { snprintf(row.value, sizeof row.value, "%s", text); }
}  // namespace

int screenTimeoutSeconds(int index) { return kTimeouts[clampIndex(index, kScreenTimeoutCount)]; }
const char* screenTimeoutName(int index) { return kTimeoutNames[clampIndex(index, kScreenTimeoutCount)]; }
int brightnessPercent(int index) { return kBrightness[clampIndex(index, kBrightnessCount)]; }
int sleepTimerMinutes(int index) { return kSleep[clampIndex(index, kSleepTimerCount)]; }
const char* timeZoneName(int index) { return kTimeZones[clampIndex(index, kTimeZoneCount)].name; }
const char* timeZonePosix(int index) { return kTimeZones[clampIndex(index, kTimeZoneCount)].posix; }
const char* startupSourceName(int index) { return kStartupNames[clampIndex(index, kStartupSourceCount)]; }

void SettingsMenu::open(const SettingsValues& values)
{
  room={};
  multi={};
  tour={};
  values_ = values;
  if (museProfile(values_.sound) == MuseProfile::Custom) values_.custom = values_.sound;
  values_.speakerMode=MuseSpeaker::normalize(values_.speakerMode);
  values_.theme = clampIndex(values_.theme, kUiThemeCount);
  values_.brightness = clampIndex(values_.brightness, kBrightnessCount);
  values_.screenOffBattery = clampIndex(values_.screenOffBattery, kScreenTimeoutCount);
  values_.screenOffUsb = clampIndex(values_.screenOffUsb, kScreenTimeoutCount);
  values_.idleMode = clampIndex(values_.idleMode, MuseIdle::ModeCount);
  values_.clock = clampIndex(values_.clock, 2);
  values_.radioAfterLms = clampIndex(values_.radioAfterLms, 2);
  values_.startup = clampIndex(values_.startup, kStartupSourceCount);
  values_.timeZone = clampIndex(values_.timeZone, kTimeZoneCount);
  values_.sleepTimer = clampIndex(values_.sleepTimer, kSleepTimerCount);
  selected_ = top_ = mainSelected_ = 0;
  editing_ = armed_ = about_ = false;
  page_ = 0;
  serial_++;
}

void SettingsMenu::setAboutLine(int line, const char* name, const char* value)
{
  if (line < 0 || line >= kAboutLines) return;
  if (!strcmp(aboutName_[line], name) && !strcmp(aboutValue_[line], value)) return;
  snprintf(aboutName_[line], sizeof aboutName_[line], "%s", name);
  snprintf(aboutValue_[line], sizeof aboutValue_[line], "%s", value);
  serial_++;
}

int SettingsMenu::count() const { return kPages[page_].count; }
int SettingsMenu::item(int index) const { return kPages[page_].items[index]; }
bool SettingsMenu::editingSpeaker() const { return editing_ && item(selected_) == I_SPEAKER; }
bool SettingsMenu::editingWakeWord() const { return editing_ && item(selected_) == I_WORD; }
bool SettingsMenu::editingWakeSound() const { return editing_ && item(selected_) == I_WAKE_SOUND; }

void SettingsMenu::setStatus(const char* text)
{
  if (!strcmp(status_, text)) return;
  snprintf(status_, sizeof status_, "%s", text);
  serial_++;
}

void SettingsMenu::change(int step)
{
  const int band=item(selected_)-I_B0;
  if (band>=0 && band<10) {
    auto& gain = values_.sound.bands[band];
    gain = clampIndex(12 + gain + step, 25) - 12;
    values_.sound.enabled = 1;
    if (museProfile(values_.sound) == MuseProfile::Custom) values_.custom = values_.sound;
    return;
  }
  switch (item(selected_)) {
    case I_ALARMON: values_.alarmOn=!values_.alarmOn; break;
    case I_HOUR: values_.hour=(values_.hour+step+24)%24; break;
    case I_MINUTE: values_.minute=(values_.minute+step+60)%60; break;
    case I_DAYS: values_.days=clampIndex(values_.days+step,3); break;
    case I_PRESET: values_.preset=clampIndex(values_.preset+step,100); break;
    case I_TARGET: values_.target=clampIndex(values_.target+step,100); break;
    case I_RAMP: values_.ramp=clampIndex(values_.ramp+step,5); break;
    case I_SNOOZE: values_.snooze=clampIndex(values_.snooze+step,4); break;
    case I_METERS: values_.meters=!values_.meters; break;
    case I_FADE: values_.fade=!values_.fade; break;
    case I_SPEAKER: values_.speakerMode=clampIndex(values_.speakerMode+step,MuseSpeaker::count); break;
    case I_PROFILE: {
      const auto& custom = values_.custom;
      const int count = museProfile(custom) == MuseProfile::Custom ? 5 : 4;
      const int next = (int(museProfile(values_.sound)) + step + count) % count;
      switch (MuseProfile(next)) {
        case MuseProfile::Balanced: values_.sound = museBalanced; break;
        case MuseProfile::Warm: values_.sound = museWarm; break;
        case MuseProfile::Speech: values_.sound = museSpeech; break;
        case MuseProfile::Flat: values_.sound = museFlat; break;
        case MuseProfile::Custom: values_.sound = custom; break;
      }
      break;
    }
    case I_EQ: case I_LOUD: {
      auto& flag = item(selected_) == I_EQ ? values_.sound.enabled : values_.sound.loudness;
      flag = !flag;
      if (museProfile(values_.sound) == MuseProfile::Custom) values_.custom = values_.sound;
      break;
    }
    case I_WORD:
      values_.word=clampIndex(values_.word+step,4);
      if (!values_.word) values_.follow=0;
      break;
    case I_LEVEL: values_.sensitivity=clampIndex(values_.sensitivity+step,3); break;
    case I_WAKE_SOUND: values_.wakeSound=!values_.wakeSound; break;
    case I_FOLLOW: if (values_.word && !values_.action) values_.follow=!values_.follow; break;
    case I_THEME:   // colours wrap around
      values_.theme = (values_.theme + step + kUiThemeCount) % kUiThemeCount;
      break;
    case I_BRIGHTNESS:
      values_.brightness = clampIndex(values_.brightness + step, kBrightnessCount);
      break;
    case I_SCREEN_BATTERY:
      values_.screenOffBattery = clampIndex(values_.screenOffBattery + step, kScreenTimeoutCount);
      break;
    case I_SCREEN_USB:
      values_.screenOffUsb = clampIndex(values_.screenOffUsb + step, kScreenTimeoutCount);
      break;
    case I_IDLE_MODE:
      values_.idleMode = clampIndex(values_.idleMode + step, MuseIdle::ModeCount);
      break;
    case I_CLOCK:
      values_.clock = !values_.clock;
      break;
    case I_RADIO_AFTER_LMS:
      values_.radioAfterLms = !values_.radioAfterLms;
      break;
    case I_SLEEP:
      values_.sleepTimer = clampIndex(values_.sleepTimer + step, kSleepTimerCount);
      break;
    case I_STARTUP:
      values_.startup = clampIndex(values_.startup + step, kStartupSourceCount);
      if (!usbConnected_ && values_.startup == STARTUP_USB && step != 0)
        values_.startup = step > 0 ? STARTUP_SQUEEZELITE : STARTUP_RADIO;
      break;
    case I_TIME_ZONE:
      values_.timeZone = clampIndex(values_.timeZone + step, kTimeZoneCount);
      break;
  }
}

SettingsResult SettingsMenu::key(ListKey key)
{
  serial_++;
  if(tour.active()) return tour.key(key) ? SettingsResult::Close : SettingsResult::None;
  if(multi.open()) {
    multi.key(key);
    return key==ListKey::Home ? SettingsResult::Close : SettingsResult::None;
  }
  if(room.open) {
    const auto request=room.key(key);
    if(key==ListKey::Home) return SettingsResult::Close;
    return request==MuseRoom::Request::None ? SettingsResult::None : SettingsResult::Calibration;
  }
  if (about_) {   // a page to read: Back returns to the list, Home leaves
    if (key == ListKey::Home) {
      about_ = false;
      return SettingsResult::Close;
    }
    if (key == ListKey::Back) about_ = false;
    return SettingsResult::None;
  }
  if (editing_) {
    if (editingSpeaker() && (key == ListKey::Back || key == ListKey::Home)) {
      values_.speakerMode=originalSpeaker_;
      editing_=false;
      return key==ListKey::Home ? SettingsResult::Close : SettingsResult::None;
    }
    if (editingWakeWord() && (key == ListKey::Back || key == ListKey::Home)) {
      values_.word = originalWord_;
      values_.follow = originalFollow_;
      editing_ = false;
      return key == ListKey::Home ? SettingsResult::Close : SettingsResult::None;
    }
    switch (key) {
      case ListKey::Up: change(-1); return SettingsResult::None;
      case ListKey::Down: change(1); return SettingsResult::None;
      case ListKey::Home: editing_ = false; return SettingsResult::Close;
      default: editing_ = false; return SettingsResult::Changed;
    }
  }
  const bool wasArmed = armed_;
  armed_ = false;
  switch (key) {
    case ListKey::Up:
      if (selected_ > 0) selected_--;
      return SettingsResult::None;
    case ListKey::Down:
      if (selected_ < count() - 1) selected_++;
      return SettingsResult::None;
    case ListKey::Select: {
      const int it = item(selected_);
      if (it==I_TOUR) { tour.page=MuseTour::Stations; return SettingsResult::None; }
      if (it==I_MULTIROOM) { multi.set(Multiroom::Page::Main); return SettingsResult::None; }
      if (it==I_SHARE) return SettingsResult::Share;
      if (it>=I_HA1 && it<=I_HACHECK) return SettingsResult(int(SettingsResult::Shortcut1)+it-I_HA1);
      if (it==I_CHECK) return SettingsResult::Update;
      if (it==I_DIAG) return SettingsResult::Diagnostics;
      if (it==I_CALIBRATION) {
        room.enter(room.kept);
        return SettingsResult::None;
      }
      if (it==I_MIC || it==I_SPIN || it==I_HA || (it==I_FOLLOW && (!values_.word || values_.action)))
        return SettingsResult::None;
      if (it == I_PORTAL) return SettingsResult::Portal;
      if (it == I_ABOUT) {
        about_ = true;
        return SettingsResult::None;
      }
      for (int p = 1; p < kPageCount; p++) {
        if (kPages[p].folder != it) continue;
        mainSelected_ = selected_;
        page_ = p;
        selected_ = top_ = 0;
        return SettingsResult::None;
      }
      if (confirms(it)) {
        if (!wasArmed) {
          armed_ = true;
          return SettingsResult::None;
        }
        return it == I_RESTART ? SettingsResult::Restart : SettingsResult::ForgetWifi;
      }
      if (it==I_SPEAKER) originalSpeaker_=values_.speakerMode;
      if (it == I_WORD) {
        originalWord_ = values_.word;
        originalFollow_ = values_.follow;
      }
      editing_ = true;
      return SettingsResult::None;
    }
    case ListKey::Back:
      if (page_) {   // back to the main menu, on the submenu's row
        page_ = 0;
        selected_ = mainSelected_;
        top_ = 0;
        return SettingsResult::None;
      }
      return SettingsResult::Close;
    default:
      return SettingsResult::Close;
  }
}

void SettingsMenu::snapshot(ListView& out) const
{
  out = ListView{};
  out.serial = serial_;
  if(multi.open()) { multi.draw(out); return; }
  if(room.open) { room.draw(out); return; }
  snprintf(out.position, sizeof out.position, "%s", status_);
  out.positionAccent = true;
  if (about_) {
    snprintf(out.title, sizeof out.title, "About");
    for (int i = 0; i < kAboutLines && aboutName_[i][0]; i++) {
      ListRow& row = out.row[out.rows++];
      snprintf(row.name, sizeof row.name, "%s", aboutName_[i]);
      setValue(row, aboutValue_[i]);
    }
    return;   // nothing selected: a page to read
  }
  snprintf(out.title, sizeof out.title, "%s", kPages[page_].title);
#if __has_include("MusePanel.h")
  const int selectedBand=item(selected_)-I_B0;
  if(selectedBand>=0 && selectedBand<10) {
    out.band=selectedBand;
    for(int j=0;j<10;j++)out.equalizer[j]=values_.sound.bands[j];
  }
#endif
  if (item(selected_)==I_SPEAKER && !status_[0])
    snprintf(out.position,sizeof out.position,"%s",values_.speakerMode==MuseSpeaker::ClassD?"Default":"* Experimental");
  // Keep the selection in view (top is presentation state).
  int& top = const_cast<int&>(top_);
  if (selected_ < top) top = selected_;
  if (selected_ >= top + kListRows) top = selected_ - kListRows + 1;
  for (int i = top; i < count() && out.rows < kListRows; i++) {
    ListRow& row = out.row[out.rows++];
    const char* name = "";
    static const char* const ramps[]={"Off","10 s","30 s","60 s","120 s"};
    static const char* const minutes[]={"5 min","9 min","10 min","15 min"};
    const int band=item(i)-I_B0;
    if (band>=0 && band<10) {
      static constexpr const char* names[]={"31 Hz","62 Hz","125 Hz","250 Hz","500 Hz","1 kHz","2 kHz","4 kHz","8 kHz","16 kHz"};
      name=names[band];
      snprintf(row.value,sizeof row.value,"%+d dB",values_.sound.bands[band]);
    } else switch (item(i)) {
      case I_ALARMON: name="Alarm"; setValue(row,values_.alarmOn?"On":"Off"); break;
      case I_HOUR: name="Hour"; snprintf(row.value,sizeof row.value,"%02d",values_.hour); break;
      case I_MINUTE: name="Minute"; snprintf(row.value,sizeof row.value,"%02d",values_.minute); break;
      case I_DAYS: name="Repeat"; setValue(row,values_.days==0?"Daily":values_.days==1?"Mon-Fri":"Sat-Sun"); break;
      case I_PRESET: name="Sound"; if (!values_.preset) setValue(row,"Chime"); else snprintf(row.value,sizeof row.value,"Preset %d",values_.preset); break;
      case I_TARGET: name="Volume"; snprintf(row.value,sizeof row.value,"%d",values_.target+1); break;
      case I_RAMP: name="Fade in"; setValue(row,ramps[values_.ramp]); break;
      case I_SNOOZE: name="Snooze"; setValue(row,minutes[values_.snooze]); break;
      case I_METERS: name="Meters"; setValue(row,values_.meters?"Analog VU":"Spectrum"); break;
      case I_FADE: name="Source fade"; setValue(row,values_.fade?"On":"Off"); break;
      case I_ALARM: name="Alarm clock"; row.folder=true; break;
      case I_CHECK: name="Check for updates"; break;
      case I_TOUR: name="Button guide"; row.folder=true; break;
      case I_MULTIROOM: name="Multiroom"; row.folder=true; break;
      case I_ACTIONS: name="Actions"; row.folder=true; break;
      case I_SHARE: name="Sendspin share"; setValue(row,values_.paired?"Choose":"Not paired"); break;
      case I_HA1: case I_HA2: case I_HA3: case I_HACHECK: {
        static const char* labels[]={"HA shortcut 1","HA shortcut 2","HA shortcut 3","HA shortcut CHECK"};
        name=labels[item(i)-I_HA1]; setValue(row,values_.ha?"Run":"Offline"); break;
      }
      case I_DIAG: name="Diagnostics"; break;
      case I_CONNECTIONS: name="Connections"; row.folder=true; break;
      case I_AUDIO: name="Audio"; row.folder=true; break;
      case I_CALIBRATION: name="Acoustic calibration"; row.folder=true; break;
      case I_VOICE: name="Voice"; row.folder=true; break;
      case I_HA: name="Home Assistant"; setValue(row,values_.ha?"Connected":"Offline"); break;
      case I_SPIN: name="Sendspin"; setValue(row,values_.paired?"Paired":"Not paired"); break;
      case I_MIC: name="Wake mic"; setValue(row,values_.armed?"Armed":"Off"); break;
      case I_WORD: name="Wake word"; setValue(row,words[values_.word]); break;
      case I_LEVEL: name="Sensitivity"; setValue(row,levels[values_.sensitivity]); break;
      case I_WAKE_SOUND: name="Wake sound"; setValue(row,values_.wakeSound?"On":"Off"); break;
      case I_FOLLOW: name="Conversation"; setValue(row,(!values_.word || values_.action)?"Needs Assist":values_.follow?"On":"Off"); break;
      case I_SPEAKER: name="Amp mode"; setValue(row,MuseSpeaker::label(values_.speakerMode)); break;
      case I_PROFILE: name="Sound profile"; setValue(row,profileNames[int(museProfile(values_.sound))]); break;
      case I_EQ: name="Equalizer"; setValue(row,values_.sound.enabled?"On":"Off"); break;
      case I_LOUD: name="Loudness"; setValue(row,values_.sound.loudness?"On":"Off"); break;
      case I_PORTAL:
        name = "Wi-Fi portal";
        row.folder = true;
        break;
      case I_STARTUP:
        name = "Start-up source";
        setValue(row, startupSourceName(!usbConnected_ && values_.startup == STARTUP_USB
                                       ? STARTUP_RADIO : values_.startup));
        break;
      case I_SCREEN:
        name = "Screen";
        row.folder = true;
        break;
      case I_SOURCES:
        name = "Sources";
        row.folder = true;
        break;
      case I_SYSTEM:
        name = "System";
        row.folder = true;
        break;
      case I_RADIO_AFTER_LMS:
        name = "Return to radio";
        setValue(row, values_.radioAfterLms ? "Yes" : "No");
        break;
      case I_TIME_ZONE:
        name = "Time zone";
        setValue(row, timeZoneName(values_.timeZone));
        break;
      case I_THEME:
        name = "Colour";
        setValue(row, uiThemeName(values_.theme));
        row.valueColor = uiThemeColor(values_.theme);
        break;
      case I_BRIGHTNESS:
        name = "Brightness";
        snprintf(row.value, sizeof row.value, "%d %%", brightnessPercent(values_.brightness));
        break;
      case I_SCREEN_BATTERY:
        name = "Off on battery";
        setValue(row, screenTimeoutName(values_.screenOffBattery));
        break;
      case I_SCREEN_USB:
        name = "Off on USB power";
        setValue(row, screenTimeoutName(values_.screenOffUsb));
        break;
      case I_IDLE_MODE:
        name = "Idle mode";
        setValue(row, values_.idleMode == MuseIdle::Playback ? "When playback stops" :
                      values_.idleMode == MuseIdle::Always ? "Always on" : "After inactivity");
        break;
      case I_CLOCK:
        name = "Clock when off";
        setValue(row, values_.clock ? "On" : "Off");
        break;
      case I_SLEEP:
        name = "Sleep timer";
        if (values_.sleepTimer) snprintf(row.value, sizeof row.value, "%d min", sleepTimerMinutes(values_.sleepTimer));
        else setValue(row, "Off");
        break;
      case I_ABOUT:
        name = "About";
        row.folder = true;
        break;
      case I_RESTART:
        name = "Restart";
        if (armed_ && i == selected_) setValue(row, "Press again");
        break;
      case I_FORGET_WIFI:
        name = "Forget Wi-Fi";
        if (armed_ && i == selected_) setValue(row, "Press again");
        break;
    }
    snprintf(row.name, sizeof row.name, "%s", name);
    row.editing = editing_ && i == selected_;
    if (i == selected_) out.selected = out.rows - 1;
  }
  if (count() > kListRows) {   // a scrollbar only when some rows are hidden
    out.listSize = count();
    out.listTop = top;
  }
}
