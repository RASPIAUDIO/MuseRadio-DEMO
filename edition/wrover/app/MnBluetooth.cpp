#ifdef MNCAST_BT
#include "MnBluetooth.h"
#include "MnBtPolicy.h"
#include "AudioPlaybackMonitor.h"
#include <esp32-hal-bt-mem.h>
#include <esp_bt.h>
#include <esp_bt_main.h>
#include <esp_bt_device.h>
#include <esp_gap_bt_api.h>
#include <esp_a2dp_api.h>
#include <esp_a2dp_legacy_api.h>
#include <esp_avrc_api.h>
#include <esp_heap_caps.h>
#include <esp_mac.h>
#include <freertos/idf_additions.h>
#include <mutex>
#include <new>

namespace MnBt {
namespace {
Queue* q;
std::atomic<bool> link{}, controller{}, notify{}, started{}, blocked{}, available{};
std::atomic<unsigned> format{}, sequence{1}, volume{30}, dirty{};
std::atomic<uint32_t> pcmBlocks{}, takeovers{};
std::atomic<uint32_t> pcmFrames{}, outputFrames{}, maxRxGapMs{}, dmaGaps{}, dmaMissed{}, stale{};
std::atomic<uint32_t> window{}, badge{};
std::atomic<bool> discoverable{};
bool autoPair=false;
uint32_t retryAt=0;
// AVRCP commands are one-shot. The accepted gain belongs to the A2DP
// connection and survives suspend, PCM timeout and sample-rate changes.
std::atomic<int> remote{-1}, accepted{-1};
std::mutex info;
char track[128]{}, performer[80]{}, name[24]{};
uint8_t peer[6]{};
bool attempted=false;
uint8_t label=4;
uint32_t token() {
  const auto id=sequence.load();
  return link && started && !blocked && format ? id:0;
}
void transport(bool running) {
  started=false;
  ++sequence;
  blocked=false;
  started=running;
}
void receive(const uint8_t* src,uint32_t n) {
  // Bluedroid owns this memory. Never wait for I2S or a station here.
  const auto id=token();
  if(id && src && n && !(n%4)) {
    static uint32_t previousId, previousAt;
    const uint32_t now=millis();
    if(id==previousId && now-previousAt>maxRxGapMs.load()) maxRxGapMs=now-previousAt;
    previousId=id;
    previousAt=now;
    ++pcmBlocks;
    pcmFrames+=n/4;
    q->push(id,now,src,n);
  }
}
void clearText() {
  std::lock_guard<std::mutex> guard(info);
  track[0]=performer[0]=0;
  ++dirty;
}
void sink(esp_a2d_cb_event_t event,esp_a2d_cb_param_t* p) {
  if(event==ESP_A2D_CONNECTION_STATE_EVT) {
    auto state=p->conn_stat.state;
    if(state==ESP_A2D_CONNECTION_STATE_CONNECTED) {
      if(!pairing()) { esp_a2d_sink_disconnect(p->conn_stat.remote_bda); return; }
      { std::lock_guard<std::mutex> guard(info); memcpy(peer,p->conn_stat.remote_bda,6); }
      accepted=-1;
      link=true;
      discoverable=false;
      window=0; badge=0;
      esp_bt_gap_set_scan_mode(ESP_BT_NON_CONNECTABLE,ESP_BT_NON_DISCOVERABLE);
    } else if(state==ESP_A2D_CONNECTION_STATE_DISCONNECTED) {
      // A late disconnect from a previous attempt must not close a
      // pairing window opened in the meantime. Connection already hid it.
      link=false;
      transport(false);
      format=0; remote=-1; accepted=-1; notify=false;
      clearText();
    }
  } else if(event==ESP_A2D_AUDIO_CFG_EVT) {
    const auto& cfg=p->audio_cfg.mcc;
    auto rate=cfg.type==ESP_A2D_MCT_SBC?rateFor(cfg.cie.sbc_info.samp_freq):0;
    if(format.exchange(rate)!=rate) ++sequence;
  } else if(event==ESP_A2D_AUDIO_STATE_EVT) {
    transport(p->audio_stat.state==ESP_A2D_AUDIO_STATE_STARTED);
  }
}
void readSong() {
  esp_avrc_ct_send_metadata_cmd(1,ESP_AVRC_MD_ATTR_TITLE|ESP_AVRC_MD_ATTR_ARTIST);
}
void subscribe() {
  esp_avrc_ct_send_register_notification_cmd(2,ESP_AVRC_RN_TRACK_CHANGE,0);
}
void ct(esp_avrc_ct_cb_event_t ev,esp_avrc_ct_cb_param_t* p) {
  if(ev==ESP_AVRC_CT_CONNECTION_STATE_EVT) {
    controller=p->conn_stat.connected;
    clearText();
    if(controller) { esp_avrc_ct_send_get_rn_capabilities_cmd(0); readSong(); }
  } else if(ev==ESP_AVRC_CT_GET_RN_CAPABILITIES_RSP_EVT) {
    if(esp_avrc_rn_evt_bit_mask_operation(ESP_AVRC_BIT_MASK_OP_TEST,
      &p->get_rn_caps_rsp.evt_set,ESP_AVRC_RN_TRACK_CHANGE)) subscribe();
  } else if(ev==ESP_AVRC_CT_CHANGE_NOTIFY_EVT && p->change_ntf.event_id==ESP_AVRC_RN_TRACK_CHANGE) {
    clearText(); subscribe(); readSong();
  } else if(ev==ESP_AVRC_CT_METADATA_RSP_EVT) {
    auto& m=p->meta_rsp;
    if(!m.attr_text || m.attr_length<0) return;
    std::lock_guard<std::mutex> guard(info);
    auto copy=[&](auto& dst) {
      size_t n=std::min(size_t(m.attr_length),sizeof(dst)-1);
      while(n && n<size_t(m.attr_length) && (m.attr_text[n]&0xc0)==0x80) --n;
      memcpy(dst,m.attr_text,n); dst[n]=0; ++dirty;
    };
    if(m.attr_id==ESP_AVRC_MD_ATTR_TITLE) copy(track);
    if(m.attr_id==ESP_AVRC_MD_ATTR_ARTIST) copy(performer);
  }
}
void report(esp_avrc_rn_rsp_t rsp) {
  esp_avrc_rn_param_t v{};
  v.volume=toRaw(resumeLevel(volume));
  esp_avrc_tg_send_rn_rsp(ESP_AVRC_RN_VOLUME_CHANGE,rsp,&v);
}
void tg(esp_avrc_tg_cb_event_t ev,esp_avrc_tg_cb_param_t* p) {
  if(ev==ESP_AVRC_TG_CONNECTION_STATE_EVT) notify=false;
  if(ev==ESP_AVRC_TG_SET_ABSOLUTE_VOLUME_CMD_EVT && p->set_abs_vol.volume<=127)
    remote=toPercent(p->set_abs_vol.volume);
  if(ev==ESP_AVRC_TG_REGISTER_NOTIFICATION_EVT && p->reg_ntf.event_id==ESP_AVRC_RN_VOLUME_CHANGE) {
    notify=true; report(ESP_AVRC_RN_RSP_INTERIM);
  }
}
void gap(esp_bt_gap_cb_event_t e,esp_bt_gap_cb_param_t* p) {
  if(e==ESP_BT_GAP_CFM_REQ_EVT)
    esp_bt_gap_ssp_confirm_reply(p->cfm_req.bda,pairing());
}
bool key(uint8_t code) {
  if(!link || !controller) return false;
  auto send=[&](uint8_t state){
    if(label>15) label=4;
    return esp_avrc_ct_send_passthrough_cmd(label++,code,state)==ESP_OK;
  };
  return send(ESP_AVRC_PT_CMD_STATE_PRESSED) && send(ESP_AVRC_PT_CMD_STATE_RELEASED);
}
void render(void*) {
  uint32_t ticket=0,id=0,last=0,displayed=0;
  uint32_t lastMissed=0;
  bool measuring=false;

  for(;;) {
    auto active=token();
    if(id && (active!=ticket || !owns(id) || expired(millis(),last))) {
      if(active==ticket && !owns(id)) blocked=true;
      release(id); id=0;
      measuring=false;
      // A revoked lease must not reclaim the speaker with its queued tail.
      active=token();
    }
    Block* b=q->peek();
    if(!b) { delay(2); continue; }
    const uint32_t now=millis();
    if(!canConsume(*b,active,now)) {
      if(active && active==b->ticket) ++stale;
      q->pop();
      continue;
    }
    if(!id) {
      // Run teardown here, never on a Bluedroid callback. Idle phones and
      // zero-filled pre-roll should not stop an existing AirPlay session.
      const bool fromAirPlay=audioModeAllows(AudioMode::AirPlay);
      if(fromAirPlay && !hasSignal(*b)) { q->pop(); continue; }
      const unsigned hz=format;
      if(!q->primed(active,hz,now)) { delay(2); continue; }
      if(token()!=active) { q->pop(); continue; }
      if(fromAirPlay) {
        networkAudioCancelPlayback(AudioMode::AirPlay);
        if(token()!=active || !canConsume(*b,active,millis())) { q->pop(); continue; }
      }
      ticket=active;
      id=acquire(hz);
      if(id && fromAirPlay) ++takeovers;
      if(!id) { blocked=true; q->pop(); continue; }
      displayed=dirty-1;
      if(controller) readSong();
    }
    last=millis();
    if(displayed!=dirty) {
      char a[sizeof track],bname[sizeof performer];
      { std::lock_guard<std::mutex> guard(info);
        memcpy(a,track,sizeof a); memcpy(bname,performer,sizeof bname); displayed=dirty; }
      song(id,a,bname);
    }
    int v=remote.exchange(-1);
    if(v>=0) level(id,v);
    size_t off=0;
    while(off<b->size && token()==ticket && owns(id)) {
      size_t n=write(id,b->bytes+off,b->size-off);
      if(!n) {
        if(expired(millis(),b->at)) { ++q->lost; break; }
        delay(1);
      } else {
        off+=n;
        outputFrames+=n/4;
        const uint32_t missed=museBtTxMissed();
        if(measuring && missed!=lastMissed) {
          ++dmaGaps;
          dmaMissed+=missed-lastMissed;
        }
        measuring=true;
        lastMissed=missed;
      }
    }
    q->pop();
  }
}
bool init() {
  if(attempted) return available;
  attempted=true;
  auto* space=heap_caps_malloc(sizeof(Queue),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!space) return false;
  q=new(space) Queue{};
  uint8_t mac[6]{};
  esp_read_mac(mac,ESP_MAC_BT);
  snprintf(name,sizeof name,"MnCast-%02X%02X",mac[4],mac[5]);
  esp_bt_controller_config_t cfg=BT_CONTROLLER_INIT_CONFIG_DEFAULT();
  esp_bt_controller_mem_release(ESP_BT_MODE_BLE);
  if(esp_bt_controller_init(&cfg)!=ESP_OK ||
     esp_bt_controller_enable(ESP_BT_MODE_CLASSIC_BT)!=ESP_OK ||
     esp_bluedroid_init()!=ESP_OK || esp_bluedroid_enable()!=ESP_OK ||
     esp_bt_gap_register_callback(gap)!=ESP_OK ||
     esp_bt_gap_set_device_name(name)!=ESP_OK) return false;
  esp_bt_io_cap_t cap=ESP_BT_IO_CAP_NONE;
  esp_avrc_rn_evt_cap_mask_t mask{};
  esp_avrc_rn_evt_bit_mask_operation(ESP_AVRC_BIT_MASK_OP_SET,&mask,ESP_AVRC_RN_VOLUME_CHANGE);
  if(esp_bt_gap_set_security_param(ESP_BT_SP_IOCAP_MODE,&cap,sizeof cap)!=ESP_OK ||
     esp_avrc_ct_init()!=ESP_OK || esp_avrc_ct_register_callback(ct)!=ESP_OK ||
     esp_avrc_tg_init()!=ESP_OK || esp_avrc_tg_register_callback(tg)!=ESP_OK ||
     esp_avrc_tg_set_rn_evt_cap(&mask)!=ESP_OK ||
     esp_a2d_register_callback(sink)!=ESP_OK ||
     esp_a2d_sink_register_data_callback(receive)!=ESP_OK ||
     esp_a2d_sink_init()!=ESP_OK ||
     xTaskCreatePinnedToCoreWithCaps(render,"bt-pcm",6144,nullptr,5,nullptr,1,
                                     MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)!=pdPASS) return false;
  available=true;
  return true;
}
}
const char* deviceName(){ return name; }
bool pairing(){
  const auto end=window.load();
  return !link && discoverable && (!end || !due(millis(),end));
}
bool showName(){
  const auto end=badge.load();
  return end && !due(millis(),end) && pairing();
}
unsigned drops(){return q?q->lost.load():0;}
void cancel(){ blocked=true; key(ESP_AVRC_PT_CMD_PAUSE); }
void observeLevel(int v) { volume=v; }
int resumeLevel(int fallback) {
  const int saved=accepted.load();
  return link && saved>=0 ? saved : fallback;
}
void rememberLevel(int v) {
  if(link) accepted=v;
}
void localLevel(int v) {
  remote=-1; observeLevel(v); rememberLevel(v);
  if(notify.exchange(false)) report(ESP_AVRC_RN_RSP_CHANGED);
}
static bool openScan() {
  if(link || !init()) return false;
  window=autoPair?0:millis()+120000;
  if(esp_bt_gap_set_scan_mode(ESP_BT_CONNECTABLE,ESP_BT_GENERAL_DISCOVERABLE)!=ESP_OK)
    return false;
  discoverable=true;
  return true;
}
static void closeScan() {
  window=0; badge=0;
  if(discoverable.exchange(false))
    esp_bt_gap_set_scan_mode(ESP_BT_NON_CONNECTABLE,ESP_BT_NON_DISCOVERABLE);
}
void service() {
  const auto now=millis();
  if(badge && due(now,badge)) badge=0;
  if(link) return;
  if(window && due(now,window)) closeScan();
  // Never run Bluetooth stack operations from the disconnect callback.
  if(autoPair && !discoverable && (!retryAt || due(now,retryAt))) {
    retryAt=openScan()?0:now+5000;
  }
}
void automatic(bool enable) {
  autoPair=enable;
  retryAt=0;
  if(!enable) { closeScan(); return; }
  window=0;
  service();
  if(pairing()) badge=millis()+4500;
}
bool command(const char* cmd) {
  if(!strcmp(cmd,"pair") && !link) {
    if(!pairing() && !openScan()) return false;
    badge=millis()+(autoPair?10000:120000);
    if(!autoPair) window=badge.load();
    return true;
  }
  if(!strcmp(cmd,"close") && available) {
    closeScan();
    if(link) {
      cancel();
      std::lock_guard<std::mutex> guard(info);
      return esp_a2d_sink_disconnect(peer)==ESP_OK;
    }
    return true;
  }
  if(!strcmp(cmd,"next")) return key(ESP_AVRC_PT_CMD_FORWARD);
  if(!strcmp(cmd,"prev")) return key(ESP_AVRC_PT_CMD_BACKWARD);
  if(!strcmp(cmd,"play")) return key(ESP_AVRC_PT_CMD_PLAY);
  if(!strcmp(cmd,"pause")) return key(ESP_AVRC_PT_CMD_PAUSE);
  return false;
}
void status(cJSON* root){
  auto* b=cJSON_AddObjectToObject(root,"bluetooth");
  cJSON_AddStringToObject(b,"name",name);
  cJSON_AddStringToObject(b,"state",link?"Connected":pairing()?"Pairing":attempted&&!available?"Restart required":"Off");
  cJSON_AddBoolToObject(b,"automatic",autoPair);
  cJSON_AddBoolToObject(b,"connected",link);
  cJSON_AddBoolToObject(b,"avrcp",controller);
  cJSON_AddBoolToObject(b,"started",started);
  cJSON_AddBoolToObject(b,"blocked",blocked);
  cJSON_AddBoolToObject(b,"playing",audioModeAllows(AudioMode::Bluetooth));
  cJSON_AddNumberToObject(b,"pcm_blocks",pcmBlocks);
  cJSON_AddNumberToObject(b,"pcm_frames",pcmFrames);
  cJSON_AddNumberToObject(b,"output_frames",outputFrames);
  cJSON_AddNumberToObject(b,"max_rx_gap_ms",maxRxGapMs);
  cJSON_AddNumberToObject(b,"dma_gaps",dmaGaps);
  cJSON_AddNumberToObject(b,"dma_missed",dmaMissed);
  cJSON_AddNumberToObject(b,"stale",stale);
  cJSON_AddNumberToObject(b,"airplay_takeovers",takeovers);
  cJSON_AddNumberToObject(b,"drops",drops());
  cJSON_AddNumberToObject(b,"rate",format);
}
}
#endif
