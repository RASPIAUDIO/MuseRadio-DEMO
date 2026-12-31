"""Run the real lower-dial handler, transport and LVGL status selection on the host."""
from pathlib import Path
import subprocess
import tempfile

recovery = Path(__file__).resolve().parents[1]
radio = recovery.parent / "targets/muse-radio/RadioV01"
ino = (radio / "RadioV01.ino").read_text(encoding="utf8")
panel = (recovery / "graphics/MusePanel.cpp").read_text(encoding="utf8")
stage = (recovery / "stage.py").read_text(encoding="utf8")


def section(text, start, end):
    i = text.index(start)
    return text[i:text.index(end, i)]


# The layout B keyboard replaces the legacy one during staging. Exercise the
# exact replacement without generating a build tree or requiring ESP-IDF.
keys = section(stage, "    const bool tuneDown=", "''')")
dispatch = section(ino, "    // Consume every release once", "    // new station search give up")
status = (section(ino, "  if (muteON) data.transport", "  #if ENABLE_MUSE_LMS") +
          section(ino, "  if (source==AudioMode::Radio && !lmsIdle", "\n#endif"))
tag = (section(panel, "  const bool live=p.transport", "  if(full)paint") +
       section(panel, "  const char *tag=p.transport", "  if(full||oldVol"))

test = r"""
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include "PlaybackDisplay.h"
#include "MuseRadioTransport.h"
#include "MuseIdleSource.h"
using namespace MuseRadioTransport;
State MuseRadioTransport::state;

AudioMode source=AudioMode::Radio;
AudioMode audioModeCurrent(){return source;}
std::atomic<int> statusSource{int(AudioMode::Radio)};
std::atomic<bool> settingsMenuOpen{false};
bool BSettings,Bdonate,modSta,captivePortalApReady,audioInfoVisible,usbDisplayPlaybackActive;
bool clockShown,emptyPresetAt,alarmSounding,ampNoticeVisible,sendspinCodeVisible;
bool CLICK2B,CLICK2E,stationWaking,tuneClaimed,tuneEligible,down,wake,update,paused;
uint32_t now,tunePressedAt;
int CLICK2,station,S,vol=37,Pvol,V,PV,pos360=100,maxVol=100,MS=3;
bool muteB,muteON;
struct Encoder { void setCount(int){} } staEncoder,volEncoder;
bool stationSlotHasUrl(int){return true;}
int normalizeStationSlot(int s,int,int){return s;}
bool saveStoredInt(const char*,int){return true;}
void refreshVolume(){}
void displayON(){}
const char* Rname(int){return "FIP";}
bool lmsBrowserIsOpen(){return false;}
bool muse_lms_paused(){return paused;}
bool usbDisplayActive(){return false;}
bool museUpdateOwnsDial(){return update;}
bool museUpdateTune(unsigned){return update;}
bool wakeScreenForInput(){return wake;}
int gpio_get_level(int){return !down;}
uint32_t millis(){return now;}
namespace MuseHA {
  int started,ended;
  bool active(){return started>ended;}
  bool enabled(){return true;}
  void voiceDown(){++started;}
  void voiceUp(){++ended;}
}
namespace MuseDuplex {
  enum class Mode {Off,Menu};
  struct { Mode mode=Mode::Off; } control;
}
void tick(bool pressed){down=pressed;
""" + keys + """
}
void loopInput(){
""" + dispatch + """
}
bool press(unsigned ms=90){
  tick(true);now+=ms;tick(true);tick(false);
  loopInput();loopInput();
  assert(!CLICK2B);
  return state.service(source==AudioMode::Radio);
}
void expect(const char *label,bool lmsIdle=false){
  PlaybackDisplayData data{};
  data.mode=source;
  data.output.receivingPcm=true;
  bool networkArt=true,lmsResuming=false;
""" + status + """
  const auto& p=data;
  const bool radio=p.mode==AudioMode::Radio,usb=p.mode==AudioMode::UsbAudio;
""" + tag + """
  assert(!strcmp(tag,label));
  if(!strcmp(label,"STOPPED"))assert(!networkArt&&!p.output.receivingPcm&&p.hideTime);
}
int main(){
  MuseIdle::Source idle;
  expect("LIVE");
  for(int i=0;i<1000;++i){
    assert(press()&&state.stopped&&vol==37&&!muteON);
    assert(!idle.poll(source,true,false,state.stopped,false,false));
    expect("STOPPED");
    assert(press()&&!state.stopped&&vol==37&&!muteON);
    expect("LIVE");
  }
  assert(!press(401)&&MuseHA::started==1&&MuseHA::ended==1);
  for(bool *guard:{&wake,&update,&clockShown,&BSettings,&audioInfoVisible,&emptyPresetAt,
                   &alarmSounding,&ampNoticeVisible,&sendspinCodeVisible}){
    *guard=true;assert(!press());*guard=false;
  }
  MuseDuplex::control.mode=MuseDuplex::Mode::Menu;
  assert(!press());
  MuseDuplex::control.mode=MuseDuplex::Mode::Off;
  statusSource=int(AudioMode::Lms);assert(!press()); // LMS gap
  statusSource=int(AudioMode::Radio);
  for(auto mode:{AudioMode::Lms,AudioMode::AirPlay,AudioMode::Sendspin,AudioMode::UsbAudio}){
    source=mode;tick(true);tick(false);loopInput();
    assert(state.pending==Request::None&&!CLICK2B);
  }
  source=AudioMode::Radio;muteON=true;Pvol=37;vol=0;
  expect("MUTED");
  assert(press()&&state.stopped);expect("STOPPED");
  assert(press()&&!state.stopped&&muteON&&Pvol==37&&vol==0);expect("MUTED");
  assert(press()&&state.stopped);
  modSta=true;S=4;
  assert(!press()&&station==2&&!modSta&&!state.stopped&&!muteON&&vol==37);
  source=AudioMode::Lms;muteON=true;expect("MUTED");
  paused=true;expect("PAUSED");expect("STANDBY",true);
  source=AudioMode::UsbAudio;muteON=false;expect("USB IN");
  puts("PASS 1000 stop/resume cycles, select, mute, PTT, wake, OTA, overlays and source badges");
}
"""
with tempfile.TemporaryDirectory() as work:
    tmp = Path(work)
    (tmp / "TFT_eSPI.h").write_text("class TFT_eSPI;\n")
    (tmp / "Arduino.h").write_text("#include <stdint.h>\n")
    binary = tmp / "test"
    subprocess.run(["g++", "-std=c++17", "-DENABLE_MUSE_LMS=1", "-Wall", "-Wextra", "-Werror",
                    "-I", tmp, "-I", radio, "-x", "c++", "-", "-o", binary],
                   input=test.encode(), check=True)
    subprocess.run([binary], check=True)
