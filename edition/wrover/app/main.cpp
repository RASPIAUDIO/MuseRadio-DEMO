// ESP32 classic front end for the B64 audio engine. No S3 USB or TFT peripherals.
#include "Board.h"
#include "Portal.h"
#include "WTrust.h"
#include <Arduino.h>
#include <Audio.h>
#include <WiFi.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <atomic>
#include <mutex>
#include <vector>
#include "NetworkAudioService.h"
#include "AudioPlaybackMonitor.h"
#include "RadioStationUpdates.h"
#include "RadioStreamHealth.h"
#include "MuseVolume.h"
#include "MuseEqualizer.h"
#include "MuseTransition.h"
#include "MuseGroup.h"
#include "MuseGroupLink.h"
#include "MuseMultiroom.h"
#include "muse_lms.h"
#include "sendspin_sink.h"
#if MUSE_WROVER_MNCAST
#include "MnTracks.h"
#include "MnUpdate.h"
#ifdef MNCAST_BT
#include "MnBluetooth.h"
#include "airplay2_sink.h"
#include "MnBtProfile.h"
#include "MnBootTrace.h"
#endif
#endif
#if MUSE_WROVER_MNCAST || MUSE_WROVER_LUXE
#include "MnLight.h"
#include "esp32-hal-rmt.h"
#endif

Audio audio; // Also supplies the decoder context used by the shared LMS Ogg adapter.
#ifdef MNCAST_VOICE
#include "MnVoice.h"
#endif
namespace {
constexpr char version[]="2.0-squeezelite-b" W_VERSION_STR "-wrover";
struct Station { const char *name, *url; };
constexpr Station factory[]={
#include "Factory.inc"
};
constexpr int defaults=sizeof factory/sizeof *factory;
int stationCount=defaults;
struct Preset { String name,url; };
std::vector<Preset> presets;
MuseEqualizerSettings imported{};
bool hasImportedEq=false;
Preferences settings;
Audio &player=audio;
Multiroom::Panel panel;
std::atomic<int> volume{30}, profileId{0};
std::atomic<bool> stopped{false}, audioReady{false};
std::atomic<uint32_t> selection{1};
std::mutex metadata, gains, playback;
int selected=0, localVolume=30;
#if MUSE_WROVER_MNCAST
bool opticalRequested=false, opticalActive=false;
#endif
#if MUSE_WROVER_MNCAST || MUSE_WROVER_LUXE
unsigned lightLevel=10;
MnLight::State lightState=MnLight::Idle;
std::atomic<bool> streamError{false};
bool lightReady=false;
uint32_t shown=UINT32_MAX, framesSent=0;
void serviceLight(AudioMode mode, bool online, bool active, uint32_t now) {
  using namespace MnLight;
  if (Portal::updating()) lightState=Update;
  else if (!audioReady || !Board::isReady()) lightState=Error;
#ifdef MNCAST_BT
  else if (mode==AudioMode::Bluetooth || MnBt::showName()) lightState=Bluetooth;
#endif
  else if (!online) lightState=Setup;
  else if (!active) lightState=Idle;
  else if (mode==AudioMode::AirPlay) lightState=Airplay;
  else if (mode==AudioMode::Sendspin) lightState=Sendspin;
  else if (mode==AudioMode::Lms) lightState=Lms;
  else lightState=streamError ? Error : Radio;
  const uint32_t rgb=color(lightState,lightLevel,now);
  if (!lightReady || rgb==shown || !rmtTransmitCompleted(Board::PIXEL)) return;
  // Keep the frame alive until TX completes. IR reception uses a separate channel.
  static rmt_data_t bits[24];
  const auto data=grb(rgb);
  for (int i=0;i<24;i++) {
    const bool one=data & (1u<<(23-i));
    bits[i].level0=1; bits[i].duration0=one?8:4;
    bits[i].level1=0; bits[i].duration1=one?4:8;
  }
  if(rmtWriteAsync(Board::PIXEL,bits,24)) { shown=rgb; ++framesSent; }
}
#endif
uint32_t volumeDue=0;
bool onlineStarted=false;
char title[128]{}, artist[80]{};
MuseVolume::ReceiverLevel receiver;
MuseVolume::LmsLevel lmsGain;
// Mode ownership changes before the previous decoder has stopped. During that
// interval the loop must not apply a stale (or zero-initialized) LMS target.
uint32_t lmsGainGeneration=0; // guarded by gains

String key(const char* stem,int index) { return String(stem)+String(index); }
void loadSettings() {
  settings.begin("mw64",false);
#if MUSE_WROVER_MNCAST
  opticalRequested=settings.getBool("optical",false);
#endif
#if MUSE_WROVER_MNCAST || MUSE_WROVER_LUXE
  lightLevel=settings.getUChar("led",10);
  if(lightLevel>100) lightLevel=10;
  lightReady=rmtInit(Board::PIXEL,RMT_TX_MODE,RMT_MEM_NUM_BLOCKS_1,10000000);
#endif
  int count=settings.getUChar("count",defaults);
  stationCount=(count>=defaults && count<=100)?count:defaults;
  presets.resize(stationCount);
  for(int i=0;i<stationCount;++i) {
    presets[i].name=settings.getString(key("name",i).c_str(),i<defaults?factory[i].name:"");
    presets[i].url=settings.getString(key("url",i).c_str(),i<defaults?factory[i].url:"");
    if(!settings.isKey(key("url",i).c_str())) {
      for (auto update:RadioStationUpdates::updates)
        if (update.before==presets[i].url.c_str()) presets[i].url=update.after.data();
    }
  }
  selected=settings.getUChar("preset",0);
  if(selected>=stationCount) selected=0;
  int level=settings.getUChar("volume",30);
  volume=localVolume=level<=100?level:30;
  int eq=settings.getUChar("profile",0);
  static_assert(sizeof(imported)==12);
  hasImportedEq=settings.getBytesLength("eqlegacy")==sizeof(imported) &&
      settings.getBytes("eqlegacy",&imported,sizeof imported)==sizeof(imported) &&
      imported.enabled==1 && imported.loudness<=1;
  for(auto band:imported.bands) if(band < -12 || band > 12) hasImportedEq=false;
  profileId=eq<=(hasImportedEq?4:3)?eq:0;
}

void applyLevel(int v) {
  volume=v;
#ifdef MNCAST_BT
  MnBt::observeLevel(v);
#endif
}
#if MUSE_WROVER_MNCAST
uint32_t trackExpiry=0;
std::atomic<unsigned> trackGeneration{0};
const char* feedId=nullptr;
std::atomic<unsigned> trackPolls{},trackDeferred{};
void trackTask(void*) {
  uint32_t previous=0,next=0;
  for(;;) {
    delay(500);
    const auto gen=trackGeneration.load();
    const char* id;
    {
      std::lock_guard<std::mutex> guard(metadata);
      id=feedId;
      if(trackExpiry && int32_t(millis()-trackExpiry)>=0) {
        title[0]=artist[0]=0; trackExpiry=0;
      }
    }
    if(!id || stopped || !audioModeAllows(AudioMode::Radio) || WiFi.status()!=WL_CONNECTED ||
       (gen==previous && int32_t(millis()-next)<0) || time(nullptr)<1700000000 ||
       Portal::updating()) continue;
    constexpr auto caps=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
    const auto internal=heap_caps_get_free_size(caps);
#if defined(MNCAST_BT) && CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC
    const bool ready=MnTracks::canFetch(internal,heap_caps_get_largest_free_block(caps),
                                        heap_caps_get_free_size(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
#else
    const bool ready=internal>=54000;
#endif
    if(!ready) { ++trackDeferred; continue; }
    if(!Portal::beginTrackFetch()) continue;
    previous=gen;
    ++trackPolls;
    MnTracks::Track track;
    bool ok=MnTracks::fetch(id,track);
    Portal::endTrackFetch();
    next=millis()+(ok && track.ttl<20?track.ttl:20)*1000+300;
    std::lock_guard<std::mutex> guard(metadata);
    if(!ok || trackGeneration.load()!=gen || !audioModeAllows(AudioMode::Radio) || stopped) continue;
    strlcpy(title,track.song,sizeof title);
    strlcpy(artist,track.performer,sizeof artist);
    trackExpiry=millis()+track.ttl*1000;
  }
}
void icy(const char* raw) {
  std::lock_guard<std::mutex> guard(metadata);
  if(!audioModeAllows(AudioMode::Radio) || trackExpiry) return;
  const char* sep=strstr(raw," - ");
  if(sep && sep!=raw && sep[3]) {
    strlcpy(artist,raw,std::min(sizeof artist,size_t(sep-raw+1)));
    strlcpy(title,sep+3,sizeof title);
  } else {
    strlcpy(title,raw,sizeof title);
    artist[0]=0;
  }
}
#endif
void labels(const char* song,const char* performer) {
  std::lock_guard<std::mutex> guard(metadata);
#if MUSE_WROVER_MNCAST
  feedId=nullptr; trackExpiry=0; ++trackGeneration;
#endif
  strlcpy(title,song?song:"",sizeof title);
  strlcpy(artist,performer?performer:"",sizeof artist);
}

const NetworkAudioHooks hooks{
  [](AudioMode source) {
    // The B64 session manager already owns the output lease. Wait for any
    // in-flight radio connect before freeing its decoder.
    std::lock_guard<std::mutex> guard(playback);
    player.stopSong();
    ++selection;
    labels("","");
    std::lock_guard<std::mutex> lock(gains);
    if(source==AudioMode::Lms) {
      lmsGain.begin(volume,0,millis());
      lmsGainGeneration=audioModeGeneration();
    } else {
      receiver.begin(volume);
#ifdef MNCAST_BT
      // Restore under the gain lock before the first PCM write. Windows
      // need not send a new absolute volume when resuming the same link.
      if(source==AudioMode::Bluetooth) {
        applyLevel(MnBt::resumeLevel(volume));
        MnBt::rememberLevel(volume);
      }
#endif
    }
  },
  [](AudioMode) {
    if(audioModeCurrent()!=AudioMode::Radio) return;
    std::lock_guard<std::mutex> lock(gains);
    labels("","");
    applyLevel(localVolume);
    ++selection;
  },
  [](AudioMode source,uint8_t percent,bool muted,bool fallback) {
    std::lock_guard<std::mutex> lock(gains);
    if(!audioModeAllows(source)) return;
    if(source==AudioMode::Lms) {
      if(fallback && lmsGain.hasCommand()) return;
      lmsGain.request(muted?0:percent,millis());
      applyLevel(lmsGain.step(volume,millis()));
    } else {
      applyLevel(receiver.apply(volume,percent,muted));
#ifdef MNCAST_BT
      if(source==AudioMode::Bluetooth) MnBt::rememberLevel(volume);
#endif
    }
  },
  [](AudioMode mode,const char* song,const char* performer,const char*) {
    if(audioModeAllows(mode)) labels(song,performer);
  },
  [](const uint8_t*,size_t)->void* { return nullptr; },
  [](AudioMode,const void*) {}
};

void radioTask(void*) {
  RadioStreamHealth health;
  uint32_t opened=0;
  bool connected=false;
  for(;;) {
    delay(connected?1:25);
    const bool online=WiFi.status()==WL_CONNECTED;
    const auto request=selection.load();
    if(!audioModeRadioReady()) { connected=false; continue; }
    if(!online || stopped || request!=opened) {
      if(connected) {
        std::lock_guard<std::mutex> guard(playback);
        if(audioModeRadioReady()) player.stopSong();
        connected=false;
      }
      if(request!=opened) { health={}; opened=request; }
      if(!online || stopped) continue;
    }
    if(!connected && health.waiting(millis())) continue;
    std::lock_guard<std::mutex> guard(playback);
    if(!audioModeRadioReady() || stopped || selection!=request) continue;
    if(!connected) {
      String url;
      {
        std::lock_guard<std::mutex> lock(metadata);
        url=presets[selected].url;
      }
      labels("","");
      connected=player.connecttohost(url.c_str());
#if MUSE_WROVER_MNCAST || MUSE_WROVER_LUXE
      streamError=!connected;
#endif
      if(!connected) { health.retry(millis()); continue; }
#if MUSE_WROVER_MNCAST
      {
        std::lock_guard<std::mutex> lock(metadata);
        if(request==selection && audioModeAllows(AudioMode::Radio)) {
          feedId=RadioFrance::identify(url.c_str()).id;
          ++trackGeneration;
        }
      }
#endif
      health.opened(millis(),museRadioLastWriteMs());
    }
    if(!audioModeRadioReady()) continue;
    player.loop();
    const auto now=millis();
    if(health.due(now) && (!player.isRunning() || health.stalled(now,museRadioLastWriteMs()))) {
#if MUSE_WROVER_MNCAST || MUSE_WROVER_LUXE
      streamError=true;
#endif
      player.stopSong();
      connected=false;
      health.retry(now);
    }
  }
}

void startServices() {
#ifndef W_HTTPS_FIXTURE
  configTime(0,0,"time.cloudflare.com","pool.ntp.org");
#endif
  muse_lms_config_t cfg;
  muse_lms_config(&cfg);
  Preferences saved;
  const bool named=saved.begin("muse_audio",true) && saved.getBytesLength("lms1")==sizeof(cfg);
  saved.end();
  if(!named) {
    strlcpy(cfg.name,Board::NAME,sizeof cfg.name);
    muse_lms_save(&cfg);
  }
  Preferences spin;
  if(spin.begin("sendspin",false)) {
    if(!spin.isKey("web_name")) spin.putString("web_name",String(Board::NAME)+" Sendspin");
    spin.end();
  }
  networkAudioBegin(player,Board::NAME,hooks);
  muse_lms_start();
#if MUSE_WROVER_MNCAST
#ifdef MNCAST_BT
  // Leave internal memory for the controller, DMA and the OTA worker.
  // This read-only task never writes preferences or flash.
  xTaskCreatePinnedToCoreWithCaps(trackTask,"track",8192,nullptr,1,nullptr,1,
                                  MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
#else
  xTaskCreatePinnedToCore(trackTask,"track",8192,nullptr,1,nullptr,1);
#endif
#endif
  onlineStarted=true;
}
void control(Board::Action action) {
  using A=Board::Action;
#ifdef MNCAST_BT
  if(audioModeCurrent()==AudioMode::Bluetooth) {
    if(action==A::Next || action==A::Previous) {
      MnBt::command(action==A::Next?"next":"prev");
      return;
    }
  }
#endif
  switch(action) {
#if MUSE_WROVER_MNCAST
    case A::UpdateClick: case A::UpdateLater:
      Portal::updateKnob(MnUpdate::requested.load(),action==A::UpdateLater);
      break;
#endif
    case A::VolUp: Portal::sound(min(100,int(volume)+2)); break;
    case A::VolDown: Portal::sound(max(0,int(volume)-2)); break;
    case A::Previous: Portal::tune((selected+stationCount-1)%stationCount); break;
    case A::Next: Portal::tune((selected+1)%stationCount); break;
    case A::Toggle:
    case A::Power:
      if(audioModeCurrent()==AudioMode::Radio) Portal::play(stopped);
      else networkAudioCancelPlayback(audioModeCurrent());
      break;
    case A::Preset1: case A::Preset2: case A::Preset3:
      Portal::tune(int(action)-int(A::Preset1)); break;
    default: break;
  }
}
}

void museCodecSpeed(uint32_t rate) { Board::codecSpeed(rate); }
void museAudioProcessOutput(uint8_t source,uint32_t rate,int32_t* pcm,size_t frames) {
  static MuseMix::Envelope envelope;
  static MuseEqualizer equalizer;
  static int last=-1,previous=-1,previousVolume=-1;
  static uint32_t previousRate=0;
  const int eq=profileId;
#ifndef MN_BT_GUEST
  MuseGroup::process(source,rate,pcm,frames,player.rawPcmDmaFrames()-DMA_FRAME_NUM);
#endif
  int level=volume;
  if(eq!=last || rate!=previousRate || previous!=source ||
     (eq==4 && imported.loudness && previousVolume!=level)) {
    equalizer.configure(eq==1?museBalanced:eq==2?museWarm:eq==3?museSpeech:eq==4?imported:museFlat,rate,level);
    previousVolume=level;
    equalizer.reset();
    last=eq; previousRate=rate; previous=source;
  }
  if(eq) equalizer.process(pcm,frames,false);
  MuseMix::lastProgram=millis();
  MuseMix::lastSource=source;
  envelope.process(source,rate,pcm,frames,true,MuseMix::leaving==source);
#if MUSE_WROVER_MNCAST
  Board::spectrumFeed(source,rate,pcm,frames);
#endif
  // Network receivers bypass the radio decoder's gain. Apply one common
  // volume after the shared Multiroom tap for every local stereo output.
  Board::outputGain(volume,pcm,frames);
#ifdef MNCAST_VOICE
#ifndef MN_BT_COMPACT
  if (MnVoice::listening()) MuseWake::reference(source,rate,pcm,frames);
#endif
#endif
}

namespace Portal {
#ifdef MNCAST_BT
bool bluetoothAuto(bool enable) {
  if(!settings.putBool("bt_auto",enable)) return false;
  MnBt::automatic(enable);
  return true;
}
#endif
#ifdef MNCAST_VOICE
bool voice(int mode) {
  return MnVoice::select(mode,!opticalActive && audioReady && !MuseGroup::isRunning() && !MuseGroupLink::listening());
}
#endif
#if MUSE_WROVER_MNCAST || MUSE_WROVER_LUXE
bool brightness(int level) {
  if(level<0 || level>100) return false;
  if(unsigned(level)==lightLevel) return true;
  if(settings.putUChar("led",level)!=1) return false;
  lightLevel=level;
  return true;
}
#endif
bool optical(bool enabled) {
#if !MUSE_WROVER_MNCAST
  return false;
#else
  if(enabled==opticalRequested) return true;
  if(!settings.putBool("optical",enabled)) return false;
  opticalRequested=enabled;
  return true;
#endif
}
bool sound(int level) {
  if(level<0 || level>100) return false;
  std::lock_guard<std::mutex> lock(gains);
  if(audioModeAllows(AudioMode::Radio)) {
    localVolume=level;
    volumeDue=millis()+900;
  } else if(audioModeAllows(AudioMode::Lms)) lmsGain.fromDial(level,millis());
  applyLevel(level);
#ifdef MNCAST_BT
  if(audioModeAllows(AudioMode::Bluetooth)) MnBt::localLevel(level);
#endif
  return true;
}
bool profile(int id) {
  if(id<0 || id>(hasImportedEq?4:3) || !settings.putUChar("profile",id)) return false;
  profileId=id;
  return true;
}
bool play(bool active) {
  if(audioModeCurrent()!=AudioMode::Radio) networkAudioCancelPlayback(audioModeCurrent());
  const bool wasStopped=stopped.exchange(!active);
  if(wasStopped!=!active) ++selection;
  return true;
}
bool tune(int idx) {
  if(idx<0 || idx>=stationCount) return false;
  if(audioModeCurrent()!=AudioMode::Radio) networkAudioCancelPlayback(audioModeCurrent());
  if(selected!=idx && !settings.putUChar("preset",idx)) return false;
  {
    std::lock_guard<std::mutex> lock(metadata);
    selected=idx;
  }
  stopped=false;
  ++selection;
  return true;
}
bool save(int idx,const char* name,const char* url) {
  if(idx<0 || idx>=stationCount || !name || !url || !name[0] || strlen(name)>48 ||
     strlen(url)>256 || (strncmp(url,"http://",7) && strncmp(url,"https://",8))) return false;
  const String nk=key("name",idx), uk=key("url",idx);
  if(!settings.putString(uk.c_str(),url)) return false;
  if(!settings.putString(nk.c_str(),name)) {
    settings.putString(uk.c_str(),presets[idx].url);
    return false;
  }
  std::lock_guard<std::mutex> lock(metadata);
  presets[idx]={name,url};
  if(selected==idx) ++selection;
  return true;
}
bool lms(bool enabled,const char* host) {
  if(!host || strlen(host)>63) return false;
  muse_lms_config_t cfg{};
  muse_lms_config(&cfg);
  cfg.enabled=enabled;
  strlcpy(cfg.server,host,sizeof cfg.server);
  return muse_lms_save(&cfg);
}

bool group(const char* command,int index,const char* peer) {
  using namespace Multiroom;
  auto submit=[](Action action) {
    panel.action=action;
    Multiroom::service(panel,millis());
    return panel.page!=Page::Notice;
  };
#ifdef MN_BT_GUEST
  if(!strcmp(command,"scan") || !strcmp(command,"share") || !strcmp(command,"route")) return false;
#endif
  if(!strcmp(command,"cancel")) { close(panel); return true; }
  if(!strcmp(command,"scan")) {
    if(MuseGroup::isRunning() || MuseGroupLink::listening()) return false;
    close(panel);
    panel.set(Page::Nearby);
    return submit(Action::Scan);
  }
  if(!strcmp(command,"share")) {
    if(panel.page!=Page::Nearby || index<0 || index>=panel.count) return false;
    // Discovery replies expire asynchronously relative to the browser. Reject
    // a shifted list, or two devices with the same short display name.
    if(!peer || strncmp(peer,"Muse-",5) || strlen(peer)!=10) return false;
    for(int i=0;i<panel.count;++i)
      if((strncmp(peer+5,panel.list[i].id,5)==0)!=(i==index)) return false;
    panel.chosen=panel.list[index];
    panel.set(Page::Connect);
    return submit(Action::Share);
  }
  if(!panel.open() || panel.page==Page::Notice) panel.set(Page::Main);
  if(!strcmp(command,"stop")) {
    if(MuseGroupLink::listening()) submit(Action::Leave);
    else submit(Action::Stop);
    close(panel);
    return true;
  }
  if(!strcmp(command,"discover") && (index==0 || index==1))
    return MuseGroupLink::discoverable()==bool(index) || submit(Action::Toggle);
  if(!strcmp(command,"route") && index>=0 && index<3) {
    for(int i=0;i<2 && int(MuseGroup::route())!=index;i++)
      if(!submit(Action::Channels)) return false;
    return int(MuseGroup::route())==index;
  }
  return false;
}

void status(cJSON* root) {
#ifdef MNCAST_BT
  MnBt::status(root);
  MnBootTrace::status(root);
#endif
#ifdef MNCAST_VOICE
  MnVoice::status(root);
#endif
  cJSON_AddStringToObject(root,"board",BOARD_ID);
#if MUSE_WROVER_MNCAST
  cJSON_AddBoolToObject(root,"optical",opticalRequested);
  cJSON_AddBoolToObject(root,"optical_active",opticalActive);
#endif
#if MUSE_WROVER_MNCAST || MUSE_WROVER_LUXE
  cJSON_AddNumberToObject(root,"led",lightLevel);
  cJSON_AddStringToObject(root,"led_state",MnLight::name(lightState));
  cJSON_AddBoolToObject(root,"led_ready",lightReady);
  cJSON_AddNumberToObject(root,"led_rgb",shown==UINT32_MAX?0:shown);
  cJSON_AddNumberToObject(root,"led_frames",framesSent);
#endif
  cJSON_AddBoolToObject(root,"codec_ready",Board::isReady());
  cJSON_AddBoolToObject(root,"oled",Board::hasDisplay());
#if MUSE_WROVER_MNCAST
  cJSON_AddNumberToObject(root,"spectrum_frames",Board::spectrumFrames());
  cJSON_AddNumberToObject(root,"spectrum_analyses",Board::spectrumAnalyzed());
  cJSON_AddNumberToObject(root,"spectrum_peak",Board::spectrumPeak());
  cJSON_AddNumberToObject(root,"track_polls",trackPolls.load());
  cJSON_AddNumberToObject(root,"track_deferred",trackDeferred.load());
  cJSON_AddNumberToObject(root,"track_status",MnTracks::status.load());
  cJSON_AddNumberToObject(root,"track_bytes",MnTracks::bytes.load());
  cJSON_AddNumberToObject(root,"track_time",time(nullptr));
#endif
  cJSON_AddBoolToObject(root,"headphones",Board::headphones());
#if MUSE_WROVER_LUXE
  cJSON_AddNumberToObject(root,"flash_bytes",Board::physicalFlash());
  cJSON_AddBoolToObject(root,"jack_sense",Board::physicalFlash()==4194304);
  cJSON_AddNumberToObject(root,"key_minus",Board::keyCount(0));
  cJSON_AddNumberToObject(root,"key_plus",Board::keyCount(1));
  cJSON_AddNumberToObject(root,"key_play",Board::keyCount(2));
#endif
  if(Board::batteryMv()>=0) cJSON_AddNumberToObject(root,"battery_mv",Board::batteryMv());
  auto source=audioModeCurrent();
  auto data=audioPlaybackSnapshot(source,millis());
  auto* a=cJSON_AddObjectToObject(root,"audio");
  cJSON_AddStringToObject(a,"source",audioModeName(source));
  cJSON_AddNumberToObject(a,"volume",volume);
  cJSON_AddNumberToObject(a,"profile",profileId);
  cJSON_AddBoolToObject(a,"imported_eq",hasImportedEq);
  cJSON_AddNumberToObject(a,"preset",selected);
  cJSON_AddStringToObject(a,"station",presets[selected].name.c_str());
  cJSON_AddBoolToObject(a,"stopped",source==AudioMode::Radio && stopped);
  {
    std::lock_guard<std::mutex> lock(metadata);
    cJSON_AddStringToObject(a,"title",title);
    cJSON_AddStringToObject(a,"artist",artist);
  }
  cJSON_AddStringToObject(a,"codec",
#ifdef MNCAST_BT
    source==AudioMode::Bluetooth?"SBC":
#endif
    source==AudioMode::Lms?muse_lms_codec():(data.codec?data.codec:""));
  cJSON_AddNumberToObject(a,"input_rate",data.inputRate);
  cJSON_AddNumberToObject(a,"output_rate",data.outputRate);
  cJSON_AddNumberToObject(a,"buffer_events",museRadioGaps());
  cJSON_AddNumberToObject(a,"radio_missing_buffers",museRadioMissedBuffers());
  cJSON_AddNumberToObject(a,"radio_buffer_bytes",museRadioFillBytes());
  cJSON_AddNumberToObject(a,"radio_max_interval_ms",museRadioLongestIntervalMs());
  cJSON_AddNumberToObject(a,"short_writes",data.shortWrites);
  cJSON_AddBoolToObject(a,"receiving",data.receivingPcm);
  auto* list=cJSON_AddArrayToObject(root,"presets");
  for(auto& row:presets) {
    auto* entry=cJSON_CreateObject();
    cJSON_AddStringToObject(entry,"name",row.name.c_str());
    cJSON_AddStringToObject(entry,"url",row.url.c_str());
    cJSON_AddItemToArray(list,entry);
  }
  muse_lms_config_t cfg;
  muse_lms_config(&cfg);
  auto* l=cJSON_AddObjectToObject(root,"lms");
  cJSON_AddBoolToObject(l,"enabled",cfg.enabled);
  cJSON_AddStringToObject(l,"name",cfg.name);
  cJSON_AddStringToObject(l,"server",cfg.server);
  cJSON_AddBoolToObject(l,"connected",muse_lms_connected());
  cJSON_AddNumberToObject(l,"uptime",millis()/1000);
  cJSON_AddNumberToObject(l,"underruns",muse_lms_underruns());
  cJSON_AddNumberToObject(l,"ram",heap_caps_get_free_size(MALLOC_CAP_8BIT|MALLOC_CAP_INTERNAL));
  cJSON_AddNumberToObject(l,"psram",ESP.getFreePsram());
  cJSON_AddNumberToObject(l,"cpu0",muse_cpu_percent(0));
  cJSON_AddNumberToObject(l,"cpu1",muse_cpu_percent(1));
  cJSON_AddBoolToObject(root,"airplay2_running",networkAudioAirPlay2Running());
#ifdef MNCAST_BT
  if(source==AudioMode::AirPlay && networkAudioAirPlay2Running()) {
    mn_airplay2_stats_t stats{};
    mn_airplay2_stats(&stats);
    const char *codec=nullptr, *sync=nullptr, *transport=nullptr;
    uint32_t underruns=0;
    mn_airplay2_diagnostics(&codec,&sync,&transport,&underruns);
    auto* ap=cJSON_AddObjectToObject(root,"airplay");
    cJSON_AddStringToObject(ap,"transport",transport);
    cJSON_AddStringToObject(ap,"sync",stats.holdover?"PTP holdover":sync);
    cJSON_AddStringToObject(ap,"codec",codec?codec:"");
    cJSON_AddNumberToObject(ap,"received",stats.received);
    cJSON_AddNumberToObject(ap,"decoded",stats.decoded);
    cJSON_AddNumberToObject(ap,"played",stats.played);
    cJSON_AddNumberToObject(ap,"overruns",stats.overruns);
    cJSON_AddNumberToObject(ap,"underruns",underruns);
    cJSON_AddNumberToObject(ap,"late",stats.late);
    cJSON_AddNumberToObject(ap,"dropped",stats.dropped);
    cJSON_AddNumberToObject(ap,"queued",stats.queued);
    cJSON_AddNumberToObject(ap,"tcp_work_us",stats.tcp_work_us);
    cJSON_AddNumberToObject(ap,"error_us",stats.error_us);
    cJSON_AddNumberToObject(ap,"recoveries",stats.recoveries);
    cJSON_AddNumberToObject(ap,"extra_us",stats.extra_us);
  }
#endif
  if(auto* snapshot=mn_sendspin_status_json()) {
    if(auto* spin=cJSON_Parse(snapshot)) cJSON_AddItemToObject(root,"sendspin",spin);
    free(snapshot);
  }
  auto* g=cJSON_AddObjectToObject(root,"group");
#ifdef MN_BT_GUEST
  cJSON_AddBoolToObject(g,"guest_only",true);
#endif
  cJSON_AddBoolToObject(g,"enabled",MuseGroupLink::discoverable());
  cJSON_AddBoolToObject(g,"sharing",MuseGroup::isRunning());
  cJSON_AddBoolToObject(g,"receiving",MuseGroupLink::listening());
  cJSON_AddNumberToObject(g,"route",int(MuseGroup::route()));
  cJSON_AddStringToObject(g,"state",panel.page==Multiroom::Page::Notice?panel.note:MuseGroup::description());
  cJSON_AddBoolToObject(g,"scanning",panel.page==Multiroom::Page::Nearby);
  auto* peers=cJSON_AddArrayToObject(g,"peers");
  for(int i=0;i<panel.count;++i) {
    char name[16];
    snprintf(name,sizeof name,"Muse-%.5s",panel.list[i].id);
    cJSON_AddItemToArray(peers,cJSON_CreateString(name));
  }
}
}

#if MUSE_WROVER_MNCAST
namespace {
constexpr uint32_t frameMs=80;
bool panelTaskStarted=false;
void drawPanel(AudioMode source,bool online,bool active) {
  if(Board::hasDisplay()) {
    char digits[7]{}, text[128],who[80],station[49];
    {
      std::lock_guard<std::mutex> lock(metadata);
      strlcpy(text,title,sizeof text);
      strlcpy(who,artist,sizeof who);
      strlcpy(station,presets[selected].name.c_str(),sizeof station);
    }
    if(MuseGroupLink::externalCode(digits)) Board::display("Sendspin","Pairing code",digits,volume,active);
#ifdef MNCAST_VOICE
    else if(auto msg=MnVoice::notice()) Board::display("Local mic",msg, "USB to change mode",volume,active);
#endif
#ifdef MNCAST_BT
    else if(MnBt::showName()) Board::display("Bluetooth","Pair now",MnBt::deviceName(),volume,active);
    else if(source==AudioMode::Bluetooth) Board::display("Bluetooth",Board::NAME,text,volume,active,who);
#endif
    else if(!online) Board::display("Wi-Fi setup",Board::NAME,"192.168.4.1",volume,false);
    else Board::display(audioModeName(source),source==AudioMode::Radio?station:Board::NAME,
                        text,volume,active,who);
  }
}
#ifdef MNCAST_BT
// Buffered ALAC and I2S run on core 1. Keep OLED I2C and the FFT off that
// core and independent of web requests. Only this task paints the panel.
void panelWorker(void*) {
  const TickType_t period=pdMS_TO_TICKS(frameMs);
  TickType_t last=xTaskGetTickCount();
  for(;;) {
    const auto source=audioModeCurrent();
    const bool online=WiFi.status()==WL_CONNECTED;
    drawPanel(source,online,audioReady && (source!=AudioMode::Radio || (!stopped && online)));
    // Skip missed deadlines instead of painting a burst of old frames.
    if(xTaskGetTickCount()-last>=period) last=xTaskGetTickCount();
    vTaskDelayUntil(&last,period);
  }
}
#endif
}
#endif

void setup() {
#if defined(MNCAST_BT) && !defined(MN_BT_GUEST)
  // Keep the existing internal-heap admission thresholds for group setup.
  // Reserve internal memory for DMA, NVS tasks and the Bluetooth controller.
  // Larger ordinary allocations prefer PSRAM. Capability requests are unaffected.
  heap_caps_malloc_extmem_enable(64);
#endif
  Serial.setRxBufferSize(512);
  Serial.begin(115200);
#ifdef MNCAST_BT
  MnBootTrace::begin();
#endif
  Board::begin();
  loadSettings();
  audioModeBegin();
  Portal::begin(Board::NAME,version);
#if MUSE_WROVER_MNCAST
  if(opticalRequested) {
    // Keep the PCM5102A clocks low throughout optical playback.
    for(int pin:{Board::BCLK,Board::LRCLK,Board::DOUT}) {
      pinMode(pin,OUTPUT);
      digitalWrite(pin,LOW);
    }
    if(!player.setPinout(Board::BCLK,Board::LRCLK,Board::SPDIF)) return;
    opticalActive=true;
  } else
#endif
#ifdef MNCAST_VOICE
  {
    pinMode(Board::DIN,INPUT);
    if(!player.setPinout(Board::BCLK,Board::LRCLK,Board::DOUT,Board::MCLK,Board::DIN)) return;
    MnVoice::route(false);
  }
#else
  if(!player.setPinout(Board::BCLK,Board::LRCLK,Board::DOUT,Board::MCLK)) return;
#endif
  Board::startCodec(32);
  player.setVolumeSteps(100);
  player.setVolume(100); // The only local gain stage is Board::outputGain().
  player.setConnectionTimeout(2500,4500);
  player.audio_info_callback=[](Audio::msg_t m) {
    if(m.e==Audio::evt_streamtitle && m.msg && audioModeAllows(AudioMode::Radio))
#if MUSE_WROVER_MNCAST
      icy(m.msg);
#else
      labels(m.msg,"");
#endif
  };
#ifdef MNCAST_BT
  MnBt::attach(player,hooks);
  MnBt::observeLevel(volume);
  MnBt::automatic(settings.getBool("bt_auto",true));
#endif
#ifdef MNCAST_BT
  audioReady=xTaskCreatePinnedToCoreWithCaps(radioTask,"radio",12288,nullptr,5,nullptr,0,
                                            MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)==pdPASS;
#else
  audioReady=xTaskCreatePinnedToCore(radioTask,"radio",12288,nullptr,5,nullptr,0)==pdPASS;
#endif
#if MUSE_WROVER_MNCAST && defined(MNCAST_BT)
  if(Board::hasDisplay())
    panelTaskStarted=xTaskCreatePinnedToCoreWithCaps(panelWorker,"mn-oled",4096,nullptr,
        3,nullptr,0,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)==pdPASS;
#endif
}

void loop() {
  Portal::service();
#ifdef MNCAST_BT
  MnBt::service();
#endif
  const bool online=WiFi.status()==WL_CONNECTED;
  if(!onlineStarted && online && audioReady) startServices();
  if(onlineStarted) {
    networkAudioFlushSettings();
    Multiroom::background(online,millis());
    if(panel.open()) Multiroom::service(panel,millis());
  }
  control(Board::poll());
#ifdef MNCAST_VOICE
  MnVoice::service(MuseGroup::isRunning() || MuseGroupLink::listening());
#endif
  const uint32_t now=millis();
  if(volumeDue && int32_t(now-volumeDue)>=0) {
    settings.putUChar("volume",localVolume);
    volumeDue=0;
  }
  if(audioModeCurrent()==AudioMode::Lms) {
    std::lock_guard<std::mutex> lock(gains);
    if(audioModeAllows(AudioMode::Lms) && lmsGainGeneration==audioModeGeneration()) {
      const auto step=lmsGain.step(volume,now);
      if(step!=volume) applyLevel(step);
    }
  }
  const auto source=audioModeCurrent();
#ifdef MNCAST_BT
  MnBootTrace::sample(now,source,trackPolls.load());
#endif
  const bool active=audioReady && (source!=AudioMode::Radio || (!stopped && online));
  Board::setPlaying(active && volume>0);
#if MUSE_WROVER_MNCAST || MUSE_WROVER_LUXE
  serviceLight(source,online,active,now);
#endif
#if MUSE_WROVER_MNCAST
  // Other profiles and an allocation failure retain the synchronous path.
  static uint32_t lastPanel=0;
  if(!panelTaskStarted && now-lastPanel>=frameMs) {
    lastPanel=now;
    drawPanel(source,online,active);
  }
#endif
  delay(3);
}
