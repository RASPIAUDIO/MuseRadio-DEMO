"""Exercise the actual A2DP and AVRCP callbacks with host stubs. No radio required."""
from pathlib import Path
import re, subprocess,tempfile
base=Path(__file__).resolve().parents[1]/'app'
p=(base/'MnBluetooth.cpp').read_text()
with tempfile.TemporaryDirectory() as name:
 d=Path(name)
 (d/'freertos').mkdir()
 (d/'freertos/idf_additions.h').touch()
 for h in re.findall(r'#include <(esp[^>]+)>',p)+['Arduino.h','cJSON.h']:
  (d/h).write_text('')
 types=re.findall(r'\besp_\w+_t\b',p)
 fn=set(re.findall(r'\b(esp_\w+)\(',p))
 enums=sorted((set(re.findall(r'\bESP_\w+',p))|{'ESP_A2D_AUDIO_STATE_SUSPEND'})-{'ESP_OK'})
 s="""#include <cassert>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <string>
#include <cstdint>
#include <cstdio>
struct cJSON{};
using std::string;
constexpr int ESP_OK=0,pdPASS=1,MALLOC_CAP_8BIT=1,MALLOC_CAP_SPIRAM=2;
unsigned clockTime=1;
uint32_t millis(){return clockTime;}
int idleSteps=0;
namespace Pace {
bool active=false;
unsigned missed=0;
void advance(unsigned ms);
void submit(const uint8_t*,size_t);
}
uint32_t museBtTxMissed(){return Pace::missed;}
void delay(int i){
 if(Pace::active) return Pace::advance(i);
 clockTime+=i;if(i==2 && !idleSteps--)throw 1;
}
int BT_CONTROLLER_INIT_CONFIG_DEFAULT(){return 0;}
void* heap_caps_malloc(size_t n,int){return malloc(n);}
void* cJSON_AddObjectToObject(...){return nullptr;}
void cJSON_AddBoolToObject(void*,const char*,bool){}
void cJSON_AddNumberToObject(void*,const char*,double){}
void cJSON_AddStringToObject(...){}
int xTaskCreatePinnedToCoreWithCaps(...){return pdPASS;}
struct Message{
 struct {int state; bool connected; uint8_t remote_bda[6];} conn_stat;
 struct {int state;} audio_stat;
 struct {struct{int type;struct{struct{int samp_freq;}sbc_info;}cie;}mcc;}audio_cfg;
 struct {int evt_set;} get_rn_caps_rsp;
 struct {int event_id;}change_ntf,reg_ntf;
 struct {int attr_id;uint8_t* attr_text;int attr_length;} meta_rsp;
 struct {int volume;}set_abs_vol;
 struct {int bda;}cfm_req;
 int volume;
};
int rn=-1,disconnections=0;
std::vector<std::pair<int,int>> keys;
int esp_avrc_ct_send_passthrough_cmd(int,int code,int state){keys.emplace_back(code,state);return 0;}
int esp_avrc_tg_send_rn_rsp(int,int,Message* m){rn=m->volume;return 0;}
int esp_a2d_sink_disconnect(...){++disconnections;return 0;}
"""
 s+='enum {'+','.join(enums)+'};\n'
 for t in set(types):
  s+='using '+t+'='+('Message' if 'param_t' in t else 'int')+';\n'
 for f in fn-{'esp_avrc_ct_send_passthrough_cmd','esp_avrc_tg_send_rn_rsp','esp_a2d_sink_disconnect'}:
  s+='int '+f+'(...){return 0;}\n'
 s+="""
#include "MnBluetooth.cpp"
bool airplay=false;
int cancellations=0;
bool audioModeAllows(AudioMode m) {return m==AudioMode::AirPlay && airplay;}
void networkAudioCancelPlayback(AudioMode m) {
 assert(m==AudioMode::AirPlay && airplay);
 ++cancellations; airplay=false;
}
namespace MnBt {
int bytes=0,opens=0,lastV=-1,releases=0;
unsigned lastHz=0;
bool inUse=false;
string trackSeen,artistSeen;
uint32_t acquire(unsigned hz){assert(hz==44100||hz==48000);if(airplay)return 0;lastHz=hz;inUse=true;return ++opens;}
bool owns(uint32_t){return inUse;}
void release(uint32_t){inUse=false;++releases;}
size_t write(uint32_t,const uint8_t* src,size_t n){
 n=std::min(n,size_t(256));
 if(Pace::active) Pace::submit(src,n);
 bytes+=n;return n;
}
void song(uint32_t,const char* t,const char* a){trackSeen=t;artistSeen=a;}
void level(uint32_t,int v){lastV=v;}
}
#include "bt_pacing.inc"
int main(){
 using namespace MnBt;
 assert(command("pair") && pairing());
 clockTime+=120001;service();assert(!pairing());
 Message m{};
 m.conn_stat.state=ESP_A2D_CONNECTION_STATE_CONNECTED;
 sink(ESP_A2D_CONNECTION_STATE_EVT,&m);
 assert(!MnBt::link && disconnections==1);
 assert(command("pair"));
 sink(ESP_A2D_CONNECTION_STATE_EVT,&m);
 assert(MnBt::link && !pairing());
 m.conn_stat.connected=true;
 ct(ESP_AVRC_CT_CONNECTION_STATE_EVT,&m);
 m.audio_cfg.mcc.type=ESP_A2D_MCT_SBC; m.audio_cfg.mcc.cie.sbc_info.samp_freq=2;
 sink(ESP_A2D_AUDIO_CFG_EVT,&m);
 m.audio_stat.state=ESP_A2D_AUDIO_STATE_STARTED;
 sink(ESP_A2D_AUDIO_STATE_EVT,&m);
 uint8_t t[]="Demo",a[]="Artist";
 m.meta_rsp={ESP_AVRC_MD_ATTR_TITLE,t,4}; ct(ESP_AVRC_CT_METADATA_RSP_EVT,&m);
 m.meta_rsp={ESP_AVRC_MD_ATTR_ARTIST,a,6};ct(ESP_AVRC_CT_METADATA_RSP_EVT,&m);
 m.set_abs_vol.volume=64;tg(ESP_AVRC_TG_SET_ABSOLUTE_VOLUME_CMD_EVT,&m);
 uint8_t pcm[4096]{};
 // A2DP link and silent pre-roll must leave the live AirPlay stream alone.
 airplay=true;
 receive(pcm,sizeof pcm);
 idleSteps=4;
 try {render(nullptr);}catch(int){}
 assert(airplay && !cancellations && !opens);
 // Audio in this same transport epoch must take over, without another START.
 pcm[1]=7;
 receive(pcm,sizeof pcm);
 idleSteps=330;
 try {render(nullptr);}catch(int){}
 assert(!airplay && cancellations==1);
 assert(releases==1 && !inUse && lastHz==44100);
 assert(opens==1 && bytes==4096 && lastV==50 && trackSeen=="Demo" && artistSeen=="Artist");
 m.reg_ntf.event_id=ESP_AVRC_RN_VOLUME_CHANGE;
 observeLevel(lastV);tg(ESP_AVRC_TG_REGISTER_NOTIFICATION_EVT,&m);assert(rn==64);
 localLevel(40);assert(rn==51 && remote==-1);
 localLevel(45);assert(rn==51); // one change per registration
 tg(ESP_AVRC_TG_REGISTER_NOTIFICATION_EVT,&m);assert(rn==toRaw(45));
 localLevel(12);assert(rn==toRaw(12));
 m.set_abs_vol.volume=128;tg(ESP_AVRC_TG_SET_ABSOLUTE_VOLUME_CMD_EVT,&m);
 assert(remote==-1);
 // A track change clears stale fields. Never leave a partial UTF-8 character.
 m.change_ntf.event_id=ESP_AVRC_RN_TRACK_CHANGE;
 ct(ESP_AVRC_CT_CHANGE_NOTIFY_EVT,&m);assert(!track[0] && !performer[0]);
 uint8_t u[132];memset(u,'x',sizeof u);
 u[126]=0xc3;u[127]=0xa9;
 m.meta_rsp={ESP_AVRC_MD_ATTR_TITLE,u,int(sizeof u)};
 ct(ESP_AVRC_CT_METADATA_RSP_EVT,&m);
 assert(strlen(track)==126);
 m.meta_rsp={ESP_AVRC_MD_ATTR_ARTIST,u+126,2};
 ct(ESP_AVRC_CT_METADATA_RSP_EVT,&m);
 assert(strlen(performer)==2 && !memcmp(performer,u+126,2));
 for(auto c:{"prev","next","play","pause"})assert(command(c));
 assert(keys.size()==8);
 for(unsigned i=0;i<8;i+=2){
  assert(keys[i].first==keys[i+1].first && keys[i].second==ESP_AVRC_PT_CMD_STATE_PRESSED &&
         keys[i+1].second==ESP_AVRC_PT_CMD_STATE_RELEASED);
 }
 // A late block queued before a suspend must never reach the next stream.
 receive(pcm,sizeof pcm);
 m.audio_stat.state=ESP_A2D_AUDIO_STATE_SUSPEND;
 sink(ESP_A2D_AUDIO_STATE_EVT,&m);
 assert(!token());
 observeLevel(78); // the radio has resumed at a different gain
 assert(resumeLevel(78)==12);
 tg(ESP_AVRC_TG_REGISTER_NOTIFICATION_EVT,&m);assert(rn==toRaw(12));
 rememberLevel(0);assert(resumeLevel(78)==0);
 rememberLevel(28);assert(resumeLevel(78)==28);
 m.audio_cfg.mcc.cie.sbc_info.samp_freq=1;
 sink(ESP_A2D_AUDIO_CFG_EVT,&m);
 m.audio_stat.state=ESP_A2D_AUDIO_STATE_STARTED;
 sink(ESP_A2D_AUDIO_STATE_EVT,&m);
 receive(pcm,512);
 idleSteps=330;
 try {render(nullptr);}catch(int){}
 assert(opens==2 && bytes==4608 && releases==2 && lastHz==48000);
 cancel();receive(pcm,sizeof pcm);assert(!q->peek());
 m.conn_stat.state=ESP_A2D_CONNECTION_STATE_DISCONNECTED;
 sink(ESP_A2D_CONNECTION_STATE_EVT,&m);
 assert(!MnBt::link && !token() && resumeLevel(78)==78);
 assert(!command("next"));
 assert(command("pair") && pairing());
 sink(ESP_A2D_CONNECTION_STATE_EVT,&m); // reset from disconnected state
 m.conn_stat.state=ESP_A2D_CONNECTION_STATE_CONNECTED;
 sink(ESP_A2D_CONNECTION_STATE_EVT,&m);
 assert(MnBt::link && !pairing());
 assert(resumeLevel(78)==78);
 assert(command("close") && disconnections==2);
 // Automatic visibility must not hold the OLED or LED in pairing mode.
 m.conn_stat.state=ESP_A2D_CONNECTION_STATE_DISCONNECTED;
 sink(ESP_A2D_CONNECTION_STATE_EVT,&m);
 automatic(true);
 assert(pairing() && showName());
 clockTime+=5000;service();assert(pairing() && !showName());
 clockTime+=180000;service();assert(pairing() && !showName());
 assert(command("pair") && showName());
 m.conn_stat.state=ESP_A2D_CONNECTION_STATE_CONNECTED;
 sink(ESP_A2D_CONNECTION_STATE_EVT,&m);
 assert(MnBt::link && !pairing() && !showName());
 m.conn_stat.state=ESP_A2D_CONNECTION_STATE_DISCONNECTED;
 sink(ESP_A2D_CONNECTION_STATE_EVT,&m);service();
 assert(!MnBt::link && pairing() && !showName());
 automatic(false);service();assert(!pairing());
 assert(command("pair") && showName());
 clockTime+=120001;service();assert(!pairing());
 for(unsigned chunk=128;chunk<=Pace::maxChunk;chunk+=128)
   for(unsigned hz:{44100u,48000u}) for(bool fromAirPlay:{false,true})
     Pace::run(hz,fromAirPlay,chunk);
 // A stall beyond the reservoir must show up separately from queue drops.
 Pace::run(48000,true,640,true);
 free(q);puts("PASS simulated IDF callbacks: UTF-8, track change, re-pair, discovery expiry, A2DP, partial writes, rate switch, expiry, title/artist, AVRCP keys, volume, cancel, disconnect");
}
"""
 (d/'test.cpp').write_text(s)
 (d/'bt_pacing.inc').write_bytes(Path(__file__).with_name('bt_pacing.inc').read_bytes())
 subprocess.run(['g++','-std=c++20','-DMNCAST_BT=1','-DENABLE_MUSE_LMS=1','-I'+str(d),'-I'+str(base),'-I'+str(base.parent.parent/'targets/muse-radio/RadioV01'),'-fsanitize=address,undefined','-no-pie',str(d/'test.cpp'),'-o',str(d/'t')],check=True)
 subprocess.run([d/'t'],check=True,timeout=30)
