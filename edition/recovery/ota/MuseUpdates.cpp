#include "MuseUpdates.h"
#include "MuseVersion.h"
#include "MuseOta.h"
#include <TFT_eSPI.h>
#include <WiFi.h>
#include <atomic>
#include "esp_heap_caps.h"
#include "freertos/idf_additions.h"
namespace {
using namespace museota;
enum Phase { Idle, Checking, Current, NoRelease, Offline, Invalid, Available, Review, Accept, Later, Failure };
std::atomic<Phase> phase{Idle};
std::atomic<int> result{0};
std::atomic<uint32_t> offered{0};
std::atomic<bool> shown{false}, manual{false};
Release candidate{};
uint32_t nextCheck=0,reviewEnd=0;
void scan() {
    Release x{};
    String url=String(base)+"latest/download/muse-b.v1";
    int code=fetch(url.c_str(),&x,sizeof(x));
    result=code;
    Phase outcome=Offline;
    if(code==404)outcome=NoRelease;
    else if(code==200) {
        if(!authentic(x))outcome=Invalid;
        else if(x.version<=MUSE_BUILD)outcome=Current;
        else {
            candidate=x;
            offered=x.version;
            outcome=Available;
        }
    } else if(code==-3)outcome=Invalid;
    Serial.printf("MUSE OTA HTTP %d state %d candidate %u\n",code,int(outcome),unsigned(offered.load()));
    phase.store(outcome);
}
// Only the read-only release lookup runs here. Keep flash writes and
// boot selection on the original task after explicit user approval.
void releaseWorker(void*) {
    for (;;) {
        ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        scan();
    }
}
bool startLookup() {
    // The display task is the sole caller. Reuse an external stack so
    // TLS and streaming don't compete with a 12 KiB internal stack.
    static TaskHandle_t worker=nullptr;
    if(!worker && xTaskCreatePinnedToCoreWithCaps(releaseWorker,"releaseCheck",12288,
            nullptr,1,&worker,tskNO_AFFINITY,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)!=pdPASS){
        worker=nullptr;
        return false;
    }
    return xTaskNotifyGive(worker)==pdPASS;
}
}
const char* museUpdateState(){
    static const char* labels[]={"idle","checking","current","no_release","offline","invalid","available","review","approved","later","failed"};
    return labels[phase.load()];
}
uint32_t museUpdateOffer(){return offered.load();}
int museUpdateHttp(){return result.load();}
void museUpdateCheck(){manual=true;}
bool museUpdateOwnsDial(){ return shown.load(); }
bool museUpdateTune(uint32_t duration){
    if(!shown)return false;
    Phase f=phase.load();
    if(f==Available && duration>=1500){
        shown=false;
        phase=Review;
        return true;
    }
    if(f==Review){
        shown=false;
        phase=duration<1200?Accept:Later;
        return true;
    }
    return false;
}
bool museUpdateLater(){
    if(!shown || phase!=Review)return false;
    shown=false;
    phase=Later;
    return true;
}
bool museUpdateRemote(const MuseRemote::Event& event){
    using MuseRemote::Key;
    // Only an OK press begun after the review was drawn may approve.
    // Never replay keys queued during a slow display refresh.
    const Phase f=phase.load();
    if(f==Review || f==Accept){
        if(f==Review && shown && reviewEnd &&
           int32_t(event.started-(reviewEnd-12000))>0 &&
           int32_t(millis()-reviewEnd)<0){
            if(!event.custom && event.key==Key::Ok && event.duration<500) museUpdateTune(0);
            else if(event.key==Key::Back || event.key==Key::Mute) museUpdateLater();
        }
        return true;
    }
    return !event.custom && f==Available && event.key==Key::Ok && event.duration>=1500 &&
           museUpdateTune(event.duration);
}
void museUpdateService(TFT_eSPI& tft,bool visible){
    static Phase painted=Idle;
    static uint32_t lastDraw=0;
    uint32_t now=millis();
    Phase f=phase.load();
    if(f==Idle) {
#ifdef MUSE_OTA_FIXTURE
        if(now<4500)return;
#else
        if(now<30000 && !manual)return;
#endif
    }
    if(f!=Available && f!=Review && f!=Accept && f!=Checking &&
       (manual || !nextCheck || int32_t(now-nextCheck)>=0) && WiFi.status()==WL_CONNECTED && layout()){
        manual=false;
        nextCheck=now+86400000UL;
        offered=0;
        phase=Checking;
        if(!startLookup()){result=-1;phase=Offline;}
        f=Checking;
    }
    if(f==Offline && painted!=Offline)nextCheck=now+3600000UL;
    if(f==Accept){
        shown=false;
        const auto* factory=esp_partition_find_first(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_FACTORY,"rescue");
        if(visible && reviewEnd && int32_t(now-reviewEnd)<0 && factory && layout() &&
           WiFi.status()==WL_CONNECTED && candidate.version>MUSE_BUILD &&
           set("request",&candidate) && esp_ota_set_boot_partition(factory)==ESP_OK){
            Serial.println("MUSE OTA confirmed. Starting Recovery");
            ESP.restart();
        }
        set("request",nullptr);
        phase=f=Failure;
    }
    if(f==Review && !reviewEnd)reviewEnd=now+12000;
    if(f==Review && (!visible || int32_t(now-reviewEnd)>=0))phase=f=Later;
    if(f==Later && painted!=Later){nextCheck=now+86400000UL;offered=0;}
    if(f!=Review)reviewEnd=0;
    if(!visible){shown=false;painted=Idle;return;}
    bool banner=f==Available || f==Review || f==Failure;
    if(f==painted && (!banner || now-lastDraw<2500))return;
    if(banner || painted==Available || painted==Review || painted==Failure){
        const uint16_t color=banner?(f==Review?0xFD20:0x05FE):TFT_BLACK;
        tft.fillRect(0,218,320,22,color);
        tft.setTextDatum(MC_DATUM);
        tft.setTextColor(banner?TFT_BLACK:TFT_LIGHTGREY,color);
        char line[70];
        if(f==Review)snprintf(line,sizeof(line),"B%u? TUNE/OK: yes  VOL/BACK: later",unsigned(offered.load()));
        else if(f==Available)snprintf(line,sizeof(line),"Update B%u   Hold TUNE or OK",unsigned(offered.load()));
        else if(f==Failure)strcpy(line,"Update unavailable. Try again later.");
        else strcpy(line,"Hold VOL: info    Hold CHECK: setup");
        tft.drawString(line,160,229,2);
        tft.setTextDatum(TL_DATUM);
        if(f!=painted)Serial.printf("MUSE OTA screen %s\n",museUpdateState());
        lastDraw=now;
    }
    shown=(f==Review || f==Available) && phase.load()==f;
    painted=f;
}
