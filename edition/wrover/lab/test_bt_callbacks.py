"""Exercise the actual A2DP and AVRCP callbacks with host stubs. No radio required."""
from pathlib import Path
import re, subprocess,tempfile
base=Path(__file__).resolve().parents[1]/'app'
p=(base/'MnBluetooth.cpp').read_text()
with tempfile.TemporaryDirectory() as name:
 d=Path(name)
 (d/'freertos').mkdir()
 (d/'freertos/idf_additions.h').touch()
 (d/'freertos/FreeRTOS.h').write_text("""#include <mutex>
#define portMUX_TYPE std::mutex
#define portMUX_INITIALIZER_UNLOCKED {}
#define portENTER_CRITICAL(p) (p)->lock()
#define portEXIT_CRITICAL(p) (p)->unlock()
""")
 radio=base.parent.parent/'targets/muse-radio/RadioV01'
 service=(radio/'NetworkAudioService.cpp').read_text()
 # Compile real stream ownership, writes, metadata and cancellation, while
 # substituting the platform-specific wireless and I2S edges only.
 (d/'Stream.inc').write_text(
     service[service.index('constexpr size_t FRAME_BYTES'):service.index('std::mutex networkLinkMutex')]+
     service[service.index('class OutputTransition'):service.index('void networkLinkActive')]+
     service[service.index('#if ENABLE_MUSE_LMS\nstatic std::atomic<uint32_t> airStamp'):service.index('Stream airplay(')]+
     service[service.index('void MnBt::attach'):service.index('void networkAudioBegin(')].split('#endif')[0])
 for h in re.findall(r'#include <(esp[^>]+)>',p)+['Arduino.h','cJSON.h']:
  (d/h).write_text('')
 (d/'Arduino.h').write_text('#include <cstdint>\nuint32_t millis();\n')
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
void delay(int i){clockTime+=i;if(i==2 && !idleSteps--)throw 1;}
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
#include "MuseVolume.h"
int bytes=0,opens=0,lastV=-1,releases=0;
unsigned lastHz=0;
bool inUse=false;
string trackSeen,artistSeen;
constexpr int DMA_DESC_NUM=8;
void mn_sendspin_played(uint32_t,size_t,int64_t){assert(false);}
int64_t esp_timer_get_time(){return millis()*1000LL;}
class Audio {
 public:
 void flushRawPCM(){}
 unsigned rawPcmDmaFrames(){return 2048;}
 size_t writeRawPCM(const uint8_t*,size_t n,unsigned hz,int channels,uint8_t src,unsigned wait,unsigned width){
   assert(src==unsigned(AudioMode::Bluetooth) && inUse && wait==25 && width==2 && channels==2);
   assert(n<=1024 && (hz==44100||hz==48000));lastHz=hz;
   n=std::min(n,size_t(256));bytes+=n;return n;
 }
};
#include "Stream.inc"
MuseVolume::ReceiverLevel receiver;
int local=24,levelNow=24,heard=-1;
int main(){
 using namespace MnBt;
 Audio out;
 audioModeBegin();
 attach(out,{
   [](AudioMode source){assert(source==AudioMode::Bluetooth);receiver.begin(local);inUse=true;++opens;},
   [](AudioMode){inUse=false;++releases;levelNow=local;},
   [](AudioMode,uint8_t v,bool mute,bool){lastV=v;heard=levelNow=receiver.apply(levelNow,v,mute);},
   [](AudioMode,const char*t,const char*a,const char*){trackSeen=t;artistSeen=a;},
   nullptr,nullptr});
 assert(command("pair") && pairing());
 assert(!strcmp(deviceName(),"Muse Luxe-0000"));
 assert(!connected());
 assert(command("close") && !pairing());
 assert(command("pair") && pairing());
 clockTime+=120001;service();assert(!pairing());
 Message m{};
 m.conn_stat.state=ESP_A2D_CONNECTION_STATE_CONNECTED;
 sink(ESP_A2D_CONNECTION_STATE_EVT,&m);
 assert(!MnBt::link && disconnections==1);
 assert(command("pair"));
 sink(ESP_A2D_CONNECTION_STATE_EVT,&m);
 assert(connected() && !pairing());
 assert(audioModeCurrent()==AudioMode::Radio && !opens);
 assert(!command("pair"));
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
 receive(pcm,sizeof pcm);
 idleSteps=245;
 try {render(nullptr);}catch(int){}
 assert(releases==1 && !inUse && lastHz==44100);
 assert(heard==24 && levelNow==local && audioModeCurrent()==AudioMode::Radio);
 assert(opens==1 && bytes==4096 && lastV==50 && trackSeen=="Demo" && artistSeen=="Artist");
 m.reg_ntf.event_id=ESP_AVRC_RN_VOLUME_CHANGE;
 observeLevel(lastV);tg(ESP_AVRC_TG_REGISTER_NOTIFICATION_EVT,&m);assert(rn==64);
 localLevel(40);assert(rn==51 && remote==-1);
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
 m.audio_cfg.mcc.cie.sbc_info.samp_freq=1;
 sink(ESP_A2D_AUDIO_CFG_EVT,&m);
 m.audio_stat.state=ESP_A2D_AUDIO_STATE_STARTED;
 sink(ESP_A2D_AUDIO_STATE_EVT,&m);
 receive(pcm,512);
 idleSteps=245;
 try {render(nullptr);}catch(int){}
 assert(opens==2 && bytes==4608 && releases==2 && lastHz==48000);
 clockTime+=1501;assert(audioModeRadioReady());
 auto id=acquire(48000);
 assert(id && owns(id));
 level(id,95);assert(levelNow==24);
 level(id,15);assert(levelNow==15);
 level(id,26);assert(levelNow==26);
 release(id);assert(levelNow==24);
 assert(!owns(id) && write(id,pcm,512)==0);
 cancel();receive(pcm,sizeof pcm);assert(!q->peek());
 m.conn_stat.state=ESP_A2D_CONNECTION_STATE_DISCONNECTED;
 sink(ESP_A2D_CONNECTION_STATE_EVT,&m);
 assert(!MnBt::link && !token());
 free(q);puts("PASS simulated IDF callbacks: discovery expiry, A2DP, partial writes, rate switch, expiry, title/artist, AVRCP keys, volume, cancel, disconnect");
}
"""
 (d/'test.cpp').write_text(s)
 subprocess.run(['g++','-std=c++20','-DMNCAST_BT=1','-DLUXE_BT=1','-DENABLE_MUSE_LMS=1','-I'+str(d),'-I'+str(base),'-I'+str(radio),'-fsanitize=address,undefined','-no-pie',str(d/'test.cpp'),str(radio/'AudioModeController.cpp'),'-o',str(d/'t')],check=True)
 subprocess.run([d/'t'],check=True,timeout=5)
