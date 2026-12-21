"""Host regression for the real ADC/VOL handler, action menu and Wi-Fi policy."""
from pathlib import Path
import subprocess
import tempfile

radio = Path(__file__).resolve().parents[2] / "targets/muse-radio/RadioV01"
src = (radio / "RadioV01.ino").read_text(encoding="utf-8")
ha = (radio / "MuseHA.cpp").read_text(encoding="utf-8")
shortcut = ha[ha.index("bool triggerShortcut("):ha.index("void cancel()",ha.index("bool triggerShortcut("))]
keys = src[src.index("static void keyb(void* pdata)\n{"):src.index("    if ((gpio_get_level(CLICK2) == 0)",src.index("static void keyb(void* pdata)\n{"))]
assert keys.count("while (1)") == 1
assert "MuseHA::toggleWake()" not in keys
mic = src[src.index("  const int micRequest=wakeButtonRequest.exchange"):src.index("  if (duplexMenuPending.exchange")]
# One pass per simulated 30 ms tick. Retain the task's local state across ticks.
keys = keys.replace("static void keyb(void* pdata)\n{","struct Keyboard {").replace("  while (1)", "  void tick()").replace("continue;", "return;")
assert 'p.key(1,firstKey+i); p.text(2,"hold");' in ha
assert 'MuseHA::triggerShortcut(unsigned(result)-unsigned(SettingsResult::Shortcut1))' in src

test = r"""
#include "MuseGestures.h"
#include "SettingsMenu.h"
#include <cassert>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <atomic>
#include <initializer_list>
enum {
 WIFI_REASON_UNSPECIFIED=1,WIFI_REASON_AUTH_EXPIRE=2,WIFI_REASON_AUTH_LEAVE=3,
 WIFI_REASON_ASSOC_EXPIRE=4,WIFI_REASON_ASSOC_TOOMANY=5,WIFI_REASON_NOT_AUTHED=6,
 WIFI_REASON_NOT_ASSOCED=7,WIFI_REASON_ASSOC_LEAVE=8,WIFI_REASON_MIC_FAILURE=14,
 WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT=15,WIFI_REASON_STA_LEAVING=36,
 WIFI_REASON_BEACON_TIMEOUT=200,WIFI_REASON_NO_AP_FOUND=201,WIFI_REASON_AUTH_FAIL=202,
 WIFI_REASON_ASSOC_FAIL=203,WIFI_REASON_HANDSHAKE_TIMEOUT=204,
 WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY=210,WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD=211
};
#include "MuseJoin.h"
struct Driver {
 int scans=0, resets=0, directs=0;
 bool first=false,second=false,late=false;
 bool scanAndJoin(unsigned ms) {
   assert(ms==(scans?15000:20000));
   return ++scans==1 ? first:second;
 }
 void resetAttempt(){ ++resets; }
 bool ready(){ return late; }
 bool direct(int id,unsigned ms){ assert(id==7 && ms==15000); ++directs; return second; }
};
void wifi(){
  using namespace MuseJoin;
  int creds[]={7,8};
  Driver d;
  assert(!join(d,creds,0) && !d.scans);
  d.first=true;
  assert(join(d,creds,1) && d.scans==1 && !d.resets);
  d={}; d.second=true;
  assert(join(d,creds,1) && d.scans==1 && d.resets==1 && d.directs==1);
  d={}; d.second=true;
  assert(join(d,creds,2) && d.scans==2 && !d.directs);
  d={}; d.late=true;
  assert(join(d,creds,1) && !d.directs);
  d={};
  assert(!join(d,creds,1) && d.directs==1 && d.scans==1);
  Report r;
  r.disconnected(2); assert(r.finish()==-1);
  r.start(); r.disconnected(36); r.disconnected(2); r.disconnected(36);
  r.disconnected(201); assert(r.finish()==2);
  r.start(); r.disconnected(3); r.disconnected(8); assert(r.finish()==0);
  r.start(); r.disconnected(36); assert(r.finish()==36);
  r.start(); r.disconnected(201); r.disconnected(202); assert(r.finish()==202);
  for(int code: {0,2,4,5,6,7,14,15,36,200,201,202,203,204,210,211,255}){
    char msg[56]; format(msg,sizeof msg,code);
    assert(*msg && strlen(msg)<sizeof(msg)-1 && !strstr(msg,"password"));
    if(code==2) assert(strstr(msg,"timed out"));
    if(code==36) assert(strstr(msg,"Disconnected"));
    if(code==202) assert(strstr(msg,"security"));
  }
  puts("PASS Wi-Fi retry, multiple profiles, late DHCP, disconnect codes and report lifetime");
}
#define ENABLE_MUSE_LMS 1
#define ADC_SETTINGS_HOLD_MS MuseGestures::settingsMs
enum {sw0,sw1,sw2,sw3,CLICK1};
enum class AudioMode {Radio,USB};
AudioMode mode=AudioMode::Radio;
AudioMode audioModeCurrent(){return mode;}
uint32_t clockMs=0;
uint32_t millis(){return clockMs;}
void delay(unsigned){}
bool captivePortalApReady=false,CLICK2E=false,CLICK2B=false,CLICK1E=false,CLICK1B=false;
bool alarmSounding=false,BSettings=false,Bdonate=false,modSta=false,usbDisplayPlaybackActive=false;
bool audioInfoVisible=false,asleep=false,pressed=false;
bool usbDisplayActive(){return false;}
bool lmsBrowserIsOpen(){return false;}
bool wakeScreenForInput(){bool old=asleep; asleep=false; return old;}
int gpio_get_level(int){return !pressed;}
int adc=-1, events[4]={},storeFavorite=-1;
int readAdcButtonIndex(int*,int*){return adc;}
void pushAdcButtonEvent(int n){assert(n>=0 && n<=3); events[n]++;}
std::atomic<int> wakeButtonRequest{0};
std::atomic<bool> checkTapPending{false},settingsMenuOpen{false},audioInfoToggle{false};
MuseGestures::Hint buttonHint{};
namespace MuseDuplex{
enum class Mode{Off,Live};
struct Control{Mode mode=Mode::Off;void stop(){mode=Mode::Off;}} control;
}
namespace MuseHA{
bool running=false,armed=false,online=false;
std::atomic<unsigned> presses{0};
unsigned word=0;
unsigned wakeConfig(){return word;}
bool wakeArmed(){return armed;}
void toggleWake(){armed=!armed;}
bool active(){return running;}
void cancel(){running=false;}
""" + shortcut + r"""
}
""" + keys + r"""
  }
};
void serviceButton(){
""" + mic + r"""
}
void buttons(){
  using namespace MuseGestures;
  Keyboard k;
  auto step=[&](int n,int ticks){adc=n;while(ticks--){k.tick();clockMs+=30;}};
  for(auto start: {100u,0xffffff00u}){
    clockMs=start;
    asleep=true;step(3,50);step(-1,3);
    assert(!events[3] && !checkTapPending);
    step(3,3);step(-1,3);assert(checkTapPending.exchange(false));
    step(3,20);assert(buttonHint==Hint::Settings);
    step(3,50);step(-1,3);assert(events[3]==1 && !checkTapPending && buttonHint==Hint::None);
    events[3]=0;
    alarmSounding=true;step(3,50);step(-1,3);alarmSounding=false;
    assert(checkTapPending.exchange(false) && !events[3]);
    MuseHA::running=true;step(3,4);step(-1,3);assert(!MuseHA::running && !checkTapPending);
    MuseDuplex::control.mode=MuseDuplex::Mode::Live;step(3,4);step(-1,3);
    assert(MuseDuplex::control.mode==MuseDuplex::Mode::Off && !checkTapPending);
    for(int id=0;id<3;id++){
      step(id,5);step(-1,3);assert(events[id]==1);
      step(id,36);assert(buttonHint==Hint(int(Hint::Save1)+id));
      step(id,40);assert(buttonHint==Hint::Release);
      step(-1,3);assert(storeFavorite==id && events[id]==1 && !MuseHA::presses);
      events[id]=0;storeFavorite=-1;
    }
  }
  auto vol=[&](int ticks){pressed=true;step(-1,ticks);pressed=false;step(-1,2);};
  vol(3);assert(CLICK1B);CLICK1B=false;
  vol(45);assert(audioInfoToggle.exchange(false) && !CLICK1B);
  MuseHA::word=1;
  vol(50);assert(!CLICK1B && !audioInfoToggle && !MuseHA::armed);
  vol(105);assert(!MuseHA::armed && wakeButtonRequest==1);
  serviceButton();assert(MuseHA::armed && !audioInfoToggle && !CLICK1B);
  vol(105);assert(MuseHA::armed && wakeButtonRequest==-1);
  serviceButton();assert(!MuseHA::armed && !CLICK1B);
  vol(105);MuseHA::word=2;serviceButton();assert(!MuseHA::armed);
  vol(105);settingsMenuOpen=true;serviceButton();assert(!MuseHA::armed);
  settingsMenuOpen=false;
  captivePortalApReady=true;vol(110);step(3,60);step(-1,3);
  assert(!events[3] && !CLICK1B && !MuseHA::armed);
  assert(volume(599,true)==Volume::Mute && volume(600,false)==Volume::Cancel);
  assert(volume(1199,false)==Volume::Cancel && volume(1200,false)==Volume::Info);
  assert(volume(2999,true)==Volume::Cancel && volume(3000,true)==Volume::Mic);
  puts("PASS releases, wake, cancel, alarm, favorites, mic, info, portal and clock wrap");
}
int main(){
  wifi();buttons();
  SettingsMenu menu;
  SettingsValues values{};
  for(int i=0;i<5;i++){
    menu.open(values);
    for(int j=0;j<9;j++) menu.key(ListKey::Down);
    menu.key(ListKey::Select);
    ListView view{};menu.snapshot(view);
    assert(!strcmp(view.title,"Actions") && view.rows==5);
    for(int j=0;j<i;j++) menu.key(ListKey::Down);
    auto result=menu.key(ListKey::Select);
    if(!i){assert(result==SettingsResult::Share);continue;}
    unsigned id=unsigned(result)-unsigned(SettingsResult::Shortcut1);
    assert(id==unsigned(i-1));
    MuseHA::online=false;assert(!MuseHA::triggerShortcut(id) && !MuseHA::presses);
    MuseHA::online=true;assert(MuseHA::triggerShortcut(id) && MuseHA::presses.exchange(0)==(1U<<id));
  }
  assert(!MuseHA::triggerShortcut(4));
  puts("PASS Sendspin chooser and four existing HA event IDs, online and offline");
}
"""
with tempfile.TemporaryDirectory() as tmp:
    source = Path(tmp)/"test.cpp"
    binary = Path(tmp)/"test"
    source.write_text(test, encoding="utf-8")
    subprocess.run(["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-I", radio,
                    source, radio/"SettingsMenu.cpp", radio/"UiTheme.cpp", "-o", binary],check=True)
    subprocess.run([binary],check=True)
