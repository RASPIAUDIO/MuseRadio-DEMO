// Native menu models and renderer. One isolated, offline panel per process.
#include "SettingsMenu.h"
#include "UiTheme.h"
#include "PlaybackLayout.h"
#include "LmsBrowser.h"
#include <TFT_eSPI.h>
#include "MuseTourView.h"
#include <cstring>
#define MC_DATUM 4
#include <algorithm>
#include "MuseVu.h"
#include "wifi_canvas.h"

// Adapt the same meter drawing routine to the native panel's RGB565 canvas.
struct HostMeter {
  TFT_eSPI panel;
  void fillRect(int x,int y,int w,int h,int color) {
    assert(x>=0 && y>=0 && x+w<=136 && y+h<=52);
    panel.fillRect(x,y+24,w,h,color);
  }
  void fillSprite(int color) { fillRect(0,0,136,52,color); }
  void setTextDatum(int) { panel.setTextDatum(TC_DATUM); }
  void setTextColor(int ink,int bg) { panel.setTextColor(ink,bg); }
  void drawString(const char* text,int x,int y,int) { panel.drawString(text,x,y+16,2); }
  void drawLine(int x,int y,int xx,int yy,int ink) {
    int count=std::max(std::abs(xx-x),std::abs(yy-y));
    if(!count) { fillRect(x,y,1,1,ink); return; }
    for(int i=0;i<=count;i++) fillRect(x+(xx-x)*i/count,y+(yy-y)*i/count,1,1,ink);
  }
};

namespace {
SettingsMenu settings;
SettingsValues saved;
LmsBrowser browser;
TFT_eSPI lcd;
ListView view;
enum Page { Playback, Settings, Library, Stations, Notice, Wireless };
Page page = Playback;
int source = 0, station = 0, cursor = 0;
const char* stations[] = {"Lab FM", "RFI Monde", "Custom"};
const char* notice = "";

// Deterministic peers for the same JSON parser and navigation as the S3.
char* rpc(const char* body, void*) {
  const char* data = "{}";
  if (strstr(body, "[\"artists\""))
    data = R"({"count":2,"artists_loop":[{"artist":"Emilie","id":5},{"artist":"Piano Club","id":2}]})";
  else if (strstr(body, "[\"albums\""))
    data = R"({"count":1,"albums_loop":[{"album":"First album","id":42}]})";
  else if (strstr(body, "[\"titles\""))
    data = R"({"count":2,"titles_loop":[{"title":"First","id":6},{"title":"Second","id":7}]})";
  else if (strstr(body, "[\"playlists\"") && !strstr(body,"\"tracks\""))
    data = R"({"count":1,"playlists_loop":[{"playlist":"Mix","id":9}]})";
  else if (strstr(body, "[\"playlists\",") && strstr(body,"\"tracks\""))
    data = R"({"count":1,"playlisttracks_loop":[{"title":"First","id":6}]})";
  else if (strstr(body, "[\"radios\""))
    data = R"({"count":1,"radioss_loop":[{"name":"Music","cmd":"music"}]})";
  else if (strstr(body, "[\"favorites\"") || strstr(body, "[\"music\"") || strstr(body, "[\"podcasts\""))
    data = R"({"count":1,"loop_loop":[{"title":"Lab FM","id":"p.1","isaudio":1,"url":"http://lab.invalid/test.mp3"}]})";
  char reply[512];
  snprintf(reply, sizeof reply, "{\"id\":1,\"result\":%s}",data);
  return strdup(reply);
}

void settingsKey(ListKey key) {
  auto result = settings.key(key);
  saved = settings.values();
  uiSetTheme(saved.theme);
  switch (result) {
    case SettingsResult::None:
    case SettingsResult::Changed: return;
    case SettingsResult::Close: page = Playback; return;
    case SettingsResult::Portal: wifiFromMenu=true; wizard.welcome(); page=Wireless; return;
    case SettingsResult::Share: notice = "Sendspin share"; break;
    case SettingsResult::Shortcut1: case SettingsResult::Shortcut2:
    case SettingsResult::Shortcut3: case SettingsResult::ShortcutCheck:
      notice = "Home Assistant shortcut"; break;
    case SettingsResult::Calibration: {
      // The offline panel has no ADC. Expose a labelled example only.
      auto& panel=settings.room;
      if(panel.request==MuseRoom::Request::Start)
        settings.roomReport({MuseRoom::Status::Ready,{2,1}});
      if(panel.request==MuseRoom::Request::Save) panel.enter(panel.report.proposed);
      if(panel.request==MuseRoom::Request::Clear) panel.enter({});
      return;
    }
    case SettingsResult::Diagnostics: notice = "Audio diagnostics"; break;
    case SettingsResult::Update: notice = "Check for updates"; break;
    case SettingsResult::Restart: notice = "Restart"; break;
    case SettingsResult::ForgetWifi: notice = "Forget Wi-Fi"; break;
  }
  page = Notice;
}
}

extern "C" void wifi_home() { wifiFromMenu=false; wizard.welcome(); page=Wireless; }
extern "C" void open_settings() {
  wizard.welcome();
  settings.open(saved);
  settings.setAboutLine(0,"Firmware","B61 preview");
  settings.setAboutLine(1,"Mode","PC preview");
  settings.setAboutLine(2,"Network","Offline");
  page = Settings;
}

extern "C" void check_tap() {
  if (page==Wireless) {
    if(!wizard.active() || wizard.page==MuseWifi::Page::Saved) {
      wizard.welcome();page=Playback;
    } else wifiKey(MuseWifi::Check);
    return;
  }
  if (page == Settings) { settingsKey(ListKey::Home); return; }
  if (page == Notice) { page=Playback; return; }
  source = (source+1)%3;
  page = Playback;
  if (source == 2) {
    browser.begin(rpc,nullptr,nullptr,"24:0a:c4:00:00:01");
    browser.home();
    page = Library;
  }
}

extern "C" void input_key(int code) {
  if (code<0 || code>4) return;
  auto key = static_cast<ListKey>(code);
  if (page==Wireless) {
    if(key==ListKey::Up || key==ListKey::Down) wifiKey(-1,key==ListKey::Up?-1:1);
    else wifiKey(key==ListKey::Select?MuseWifi::Dial:MuseWifi::Back);
    return;
  }
  if (page == Settings) { settingsKey(key); return; }
  if (page == Notice) { page=Playback; return; }
  if (page == Library) {
    if (browser.key(key) != BrowserResult::None) page=Playback;
    return;
  }
  if (source == 2) { browser.home(); page=Library; return; }
  if (page != Stations) { cursor=station; page=Stations; }
  if (key == ListKey::Down) cursor=(cursor+1)%3;
  if (key == ListKey::Up) cursor=(cursor+2)%3;
  if (key == ListKey::Select) { source=0; station=cursor; page=Playback; }
  if (key == ListKey::Back || key == ListKey::Home) page=Playback;
}

extern "C" void preset(int n) {
  if (n<0 || n>=3) return;
  if (page==Wireless) { wifiKey(n);return; }
  if (page == Settings) {
    const ListKey keys[] = {ListKey::Home,ListKey::Select,ListKey::Back};
    settingsKey(keys[n]);
  } else if (page == Library) {
    if (n==1) page=Playback;
    else input_key(int(n==0 ? ListKey::Home : ListKey::Back));
  } else if (page == Notice) page=Playback;
  else if (source==2 && n==0) { browser.home(); page=Library; }
  else if (source!=2) { source=0; station=n; page=Playback; }
}

extern "C" int get_page() { return page; }
static unsigned tourFrame;
extern "C" int tour_page() { return page==Settings ? settings.tour.page : MuseTour::Closed; }
extern "C" void show_guide() { open_settings(); settings.tour.page=MuseTour::Stations; }
extern "C" void guide_frame(unsigned n) { tourFrame=n%12; }
extern "C" int get_source() { return source; }
extern "C" int get_station() { return station; }
extern "C" int get_idle_mode() { return saved.idleMode; }
extern "C" int get_brightness() { return brightnessPercent(saved.brightness); }
extern "C" int get_selection() { return view.selected; }
extern "C" const char* get_title() { return view.title; }

extern "C" void render(unsigned char* rgb) {
  view = ListView{};
  if (page == Settings) {
    settings.snapshot(view);
    if(settings.room.open) snprintf(view.position,sizeof view.position,"Demo");
  }
  if (page == Library) browser.snapshot(view);
  if (page == Stations) {
    strcpy(view.title,"Stations");
    view.rows=3;
    view.selected=cursor;
    for (int j=0;j<3;j++) strcpy(view.row[j].name,stations[j]);
  }
  if (page == Notice) {
    strcpy(view.title,notice);
    strcpy(view.message,"Offline menu preview");
    strcpy(view.detail,"Use esp-emu for this action");
  }
  if(tour_page()>=0) {
    strcpy(view.title,"Button guide");
    MuseTour::View(lcd).draw(tour_page(),tourFrame,true);
  } else drawListView(lcd,view,nullptr);
  for (int y=STATUS_BAR_H;y<BODY_BOTTOM;y++) {
    for (uint16_t c:lcd.screen[y]) {
      *rgb++ = (c>>11)*255/31;
      *rgb++ = ((c>>5)&63)*255/63;
      *rgb++ = (c&31)*255/31;
    }
  }
}

extern "C" int render_vu(unsigned char* rgb, int ms) {
  if(!saved.meters) return 0;
  static HostMeter meter;
  const float pos=0.55f+0.29f*sinf(ms/172.f)+0.10f*sinf(ms/116.f);
  drawMonoVu(meter,pos);
  for(int y=24;y<76;y++) for(int x=0;x<136;x++) {
    const auto c=meter.panel.screen[y][x];
    *rgb++=(c>>11)*255/31;
    *rgb++=((c>>5)&63)*255/63;
    *rgb++=(c&31)*255/31;
  }
  return 1;
}
