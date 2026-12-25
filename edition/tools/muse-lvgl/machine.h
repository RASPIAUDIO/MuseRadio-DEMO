#pragma once
#include "SettingsMenu.h"
#include "MuseWifiSetup.h"
#include "MuseTourView.h"
#include "src/libs/qrcode/qrcodegen.h"
namespace lab {
enum Page {Radio,Airplay,Spin,Lms,Usb,Spotify,Vu,NoArt,StationList,Library,Menu,Wireless,Tour,
          Welcome,Pin,Share,Alarm,Ringing,Clock,Timer,Timers,TimerPaused,TimerDone,Listen,
          Thinking,Reply,Question,Alert,Volume,Mute,Update,Confirm,Downloading,Diagnostics,
          Amp,Calibrating,CalResult,Favourite,Stored,Offline,LowBattery,Dark,Snooze,Party,AudioInfo,Done,
          FindRoom,SpeakerPair,Wake,AssistOff,LongTitle,Pause,Factory,ResetWarning,RadioStopped,Airplay1,
          WifiNetworks,WifiPass,WifiSaved,WifiJoin,WifiHidden,WifiError,WifiScan,GuideLast,
          Connections,Screen,Sources,Sleep,Audio,Voice,System,About,AlarmList,Actions,Multi,Guide,
          Equalizer,Profile,Idle,Word,ClockZone,GroupManual,GroupCode,OtherMenu,CalibrationSaved,Shortcut,Shared};
constexpr int Lower=2, CheckTap=4, CheckHold=5, Upper=6, VolUp=7, VolDown=8, First=9;
struct State {
  Page page=Radio, playback=Radio;
  SettingsMenu model;
  SettingsValues saved;
  ListView rows;
  MuseWifi::Setup wifi;
  int volume=36,station=0,pick=0,library=0,selected=0,ampBefore=1;
  int route=1;
  bool reveal=false,muted=false,autoDiscovery=true;
  const char* names[6]={"Palm FM","FIP","France Culture","Radio Nova","Jazz Radio","RFI Monde"};
  uint8_t qr[qrcodegen_BUFFER_LEN_FOR_VERSION(4)]{};
  void init(){
    saved.ha=saved.paired=saved.armed=true;saved.word=3;saved.follow=1;saved.alarmOn=1;saved.minute=30;
    uint8_t tmp[sizeof qr];
    qrcodegen_encodeText("WIFI:T:WPA;S:MuseRadio-DEMO;P:museradio;H:false;;",tmp,qr,
                         qrcodegen_Ecc_LOW,4,4,qrcodegen_Mask_AUTO,true);
  }
  void menu(int item=-1,int sub=-1){
    page=Menu;model.open(saved);
    const char* names[]={"Firmware","IP address","Wi-Fi","Battery","Free RAM","PSRAM","Audio"};
    const char* info[]={"B61 demo","192.0.2.17","-51 dBm","72%","68 KB","2.1 MB","48 kHz"};
    for(int i=0;i<7;i++)model.setAboutLine(i,names[i],info[i]);
    if(item>=0){
      for(int j=0;j<item;j++)model.key(ListKey::Down);
      model.key(ListKey::Select);
      if(sub>0)for(int j=0;j<sub;j++)model.key(ListKey::Down);
    }
    snprintf(model.multi.label,sizeof model.multi.label,"Demo");
    model.multi.discovery=autoDiscovery; model.multi.route=MuseNearby::Route(route);
  }
  void network(int key,int delta){
    using W=MuseWifi::Action;
    auto a=wifi.input(key,delta,0);
    if(a==W::Scan){
      wifi.add("Studio Wi-Fi",false);wifi.add("Living room",false);
      wifi.add("Guest network",true);wifi.scanned();
    }
    if(a==W::Connect) wifi.saved();
    if(a==W::Exit) page=playback;
  }
  void choose(Page p){
    reveal=false;page=p;pick=station;library=0;selected=0;
    if(p<=NoArt || p==Airplay1 || p==LongTitle || p==Pause || p==RadioStopped){
      playback=p;station=0;
    }
    if(p==Volume||p==Mute)muted=p==Mute;
    if(p==Menu || p==OtherMenu) menu();
    if(p>=Connections && p<=Guide)menu(p-Connections);
    if(p==Tour || p==GuideLast){menu(11);if(p==GuideLast)model.tour.page=MuseTour::Install;}
    if(p==Equalizer)menu(4,8);
    if(p==Profile){menu(4);model.key(ListKey::Select);}
    if(p==ClockZone)menu(1,6);
    if(p==Idle)menu(1,4);
    if(p==Word)menu(5,1);
    if(p==Alarm)menu(8,1);
    if(p==Calibrating || p==CalResult){menu(4,3);model.key(ListKey::Select);
      if(p==CalResult)model.roomReport({MuseRoom::Status::Ready,{2,1}});}
    if(p==GroupManual || p==GroupCode){menu(10);model.multi.set(p==GroupManual?Multiroom::Page::Manual:Multiroom::Page::Digits);}
    if(p==FindRoom || p==SpeakerPair){menu(10);settings(2);if(p==SpeakerPair)settings(2);}
    if(p==Wireless || (p>=WifiNetworks && p<=WifiScan)){
      page=Wireless;wifi.welcome();
      if(p!=Wireless)network(MuseWifi::Dial,0);
      if(p==WifiScan)wifi.page=MuseWifi::Page::Scanning;
      if(p==WifiHidden)network(MuseWifi::Group,0);
      if(p==WifiPass||p==WifiJoin||p==WifiSaved||p==WifiError){
        network(MuseWifi::Dial,0);
        if(p==WifiPass)strcpy(wifi.password,"EXAMPLE");
        if(p==WifiJoin)wifi.page=MuseWifi::Page::Joining;
        if(p==WifiSaved)wifi.saved();
        if(p==WifiError)wifi.failed("Check the password");
      }
    }
  }
  void settings(int k){
    if(!model.editingSpeaker())ampBefore=saved.speakerMode;
    auto r=model.key(ListKey(k));
    saved=model.values();
    using A=Multiroom::Action;using P=Multiroom::Page;
    auto &m=model.multi;
    if(m.open()){
      if(m.action==A::Channels){route=(route+1)%3;m.route=MuseNearby::Route(route);}
      if(m.action==A::Toggle)m.discovery=autoDiscovery=!autoDiscovery;
      if(m.action==A::Scan||m.action==A::Search||m.action==A::Host){
        m.count=0;m.observe({1,124,0,"0A31F"});m.observe({2,125,0,"0B772"});
      }
      if(m.action==A::Share ||m.action==A::Submit){m.set(P::Active,"Sharing");m.player=false;}
      if(m.action==A::Stop ||m.action==A::Leave)m.set(P::Main);
      if(m.action==A::Ask)snprintf(m.pin,sizeof m.pin,"654321");
      m.action=A::None;
    }
    switch(r){
      case SettingsResult::Close:page=playback;break;
      case SettingsResult::Portal:choose(Wireless);break;
      case SettingsResult::Update:page=Update;break;
      case SettingsResult::Diagnostics:page=Diagnostics;break;
      case SettingsResult::Share:page=Share;break;
      case SettingsResult::Calibration:
        if(model.room.request==MuseRoom::Request::Start)model.roomReport({MuseRoom::Status::Ready,{2,1}});
        if(model.room.request==MuseRoom::Request::Save)page=CalibrationSaved;
        if(model.room.request==MuseRoom::Request::Clear)model.room.enter({});
        break;
      case SettingsResult::Changed: if(model.values().speakerMode!=ampBefore && !model.editingSpeaker())page=Amp;break;
      case SettingsResult::Restart:page=Welcome;break;
      case SettingsResult::ForgetWifi:page=ResetWarning;break;
      case SettingsResult::None:break;
      default:page=Shortcut;break;
    }
  }
  void input(int k){
    int step=k==0?-1:k==1?1:0;
    if(k==12||k==13){reveal=(k==12 && page==Wireless && wifi.page==MuseWifi::Page::Password);return;}
    if(k==CheckHold){menu();return;}
    if(page==Share && (k==First||k==First+1)){page=Shared;return;}
    if(page==Volume || page==Mute){
      if(k==Upper){page=page==Volume?Mute:Volume;muted=page==Mute;return;}
      if(k==VolUp||k==VolDown)page=Volume;
    }
    if(k==VolUp || k==VolDown){volume=std::clamp(volume+(k==VolUp?1:-1),0,100);muted=false;return;}
    if(page==Menu){
      if(k==Upper){muted=!muted;return;}
      settings(k==First?4:k==First+1?2:k==First+2?3:k);return;
    }
    if(page==Wireless){
      if(wifi.page==MuseWifi::Page::Saved){choose(Guide);return;}
      if(k==Upper)return;
      network(step?-1:k>=First?k-First:k==CheckTap?3:k==Lower?4:0,step);
      return;
    }
    if(page==Update || page==Confirm){
      if(k==Upper || k==3 || k==CheckTap)page=playback;
      else if(k==Lower)page=page==Update?Confirm:Downloading;
      return;
    }
    if(page==Ringing||page==TimerDone){page=k==First&&page==Ringing?Snooze:playback;return;}
    if(k==Upper){muted=!muted;return;}
    if(page==Library||page==StationList){
      if(k==CheckTap||k==First){page=playback;return;}
      if(k==3||k==First+2){if(library){library=0;pick=0;}else page=playback;return;}
      if(step){pick=(pick+6+step)%6;return;}
      if(page==Library&&!library){library=pick+1;pick=0;return;}
      if(page==StationList)station=pick;
      page=playback=page==Library?Lms:Radio;return;
    }
    if(page==Downloading){page=Done;return;}
    if(page==Favourite && k==First){page=Stored;return;}
    if(page!=playback){page=playback;return;}
    if(k>=First){station=k-First;page=playback=Radio;return;}
    if(k==CheckTap){page=playback=page==Radio?Usb:page==Usb?Lms:Radio;return;}
    if(k==3)return;
    if(page==Lms){choose(Library);pick=0;}
    else{choose(StationList);pick=(station+step+6)%6;}
  }
};
}