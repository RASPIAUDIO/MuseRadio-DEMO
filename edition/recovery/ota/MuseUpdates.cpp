#include "MuseUpdates.h"
#include "MuseUpdateHint.h"
#include "MuseVersion.h"
#include "MuseOta.h"
#include <TFT_eSPI.h>
#if __has_include("MusePanel.h")
#include "MusePanel.h"
#endif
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
std::atomic<Phase> paintedPhase{Idle};
std::atomic<bool> manual{false};
Release candidate{};
uint32_t nextCheck=0;
constexpr uint32_t reviewMs=45000;
std::atomic<uint32_t> drawnAt{0};
bool promptShown(Phase f) {
    if(paintedPhase.load()!=f)return false;
#if __has_include("MusePanel.h")
    return MusePanel::updateVisible();
#else
    return true;
#endif
}
bool freshPress(uint32_t started,uint32_t now) {
    // The second press must begin after the orange prompt is visible.
    // Ignore contact bounce and presses queued while drawing the screen.
    const uint32_t since=drawnAt.load();
    return int32_t(started-since)>=300 && now-since<reviewMs;
}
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
bool museUpdateOwnsDial(){ return phase==Review || phase==Accept; }
bool museUpdateTune(uint32_t duration){
    const auto now=millis();
    Phase f=phase.load();
    if(f==Accept)return true;
    if(!promptShown(f))return f==Review;
    if(f==Available){
        if(duration<1000 && int32_t(now-duration-drawnAt.load())>=0)
            phase.compare_exchange_strong(f,Review);
        return true;
    }
    if(f!=Review)return false;
    if(duration<1000 && freshPress(now-duration,now))
        phase.compare_exchange_strong(f,Accept);
    return true;
}
bool museUpdateLater(){
    Phase f=phase.load();
    if(f==Accept)return true;
    if(f!=Review && !(f==Available && promptShown(Available)))return false;
    phase.compare_exchange_strong(f,Later);
    return true;
}
bool museUpdateRemote(const MuseRemote::Event& event){
    using MuseRemote::Key;
    const auto f=phase.load();
    if(f==Accept)return true;
    if((f!=Review && f!=Available) || !promptShown(f))return f==Review;
    if(int32_t(event.started-drawnAt.load())<0)return f==Review;
    if(event.key==Key::Back || (f==Review && event.key==Key::Mute))
        return museUpdateLater();
    if(!event.custom && event.key==Key::Ok){
        const auto now=millis();
        if(event.duration<500 && (f!=Review || freshPress(event.started,now)))
            museUpdateTune(now-event.started);
        return true;
    }
    return f==Review;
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
    // The input task can advance the state during a refresh. Recheck that
    // the preceding prompt survived, including at the point of installation.
    if(f==Review || f==Accept){
        const bool entering=f==Review && painted==Available;
        const bool valid=entering ? promptShown(Available) :
            painted==Review && promptShown(Review) && now-drawnAt.load()<reviewMs;
        if(!visible || !valid){
            paintedPhase=Idle;
            Phase expected=f;
            if(!phase.compare_exchange_strong(expected,Later))return;
            f=Later;
        }
    }
    if(f==Accept){
        paintedPhase=Idle;
        const auto* factory=esp_partition_find_first(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_FACTORY,"rescue");
        if(factory && layout() &&
           WiFi.status()==WL_CONNECTED && candidate.version>MUSE_BUILD &&
           set("request",&candidate) && esp_ota_set_boot_partition(factory)==ESP_OK){
            Serial.println("MUSE OTA confirmed. Starting Recovery");
            ESP.restart();
        }
        set("request",nullptr);
        phase=f=Failure;
    }
    if(f==Later && painted!=Later){nextCheck=now+86400000UL;offered=0;}
    if(!visible){paintedPhase=Idle;painted=Idle;return;}
    const bool prompt=f==Available || f==Review;
    const bool banner=prompt || f==Failure;
    const bool changed=f!=painted || (prompt && !promptShown(f));
    const bool redraw=changed || (banner && now-lastDraw>=(f==Review?1000u:2500u));
    if(prompt){
        static uint32_t lastPulse=0;
        if(!redraw && now/500==lastPulse)return;
        lastPulse=now/500;
        const auto left=f==Review && !changed ? reviewMs-(now-drawnAt.load()) : reviewMs;
        const bool lit=redraw || (lastPulse&1)==0;
#if __has_include("MusePanel.h")
        if(!MusePanel::update(f==Review,unsigned(offered.load()),unsigned((left+999)/1000),lit)){
            // Retry an unavailable offer. A missed confirmation or refresh
            // ends this review and immediately releases the physical controls.
            paintedPhase=Idle;
            if(f==Review){
                Phase expected=Review;
                if(phase.compare_exchange_strong(expected,Later))offered=0;
            }
            return;
        }
#else
        if(redraw)MuseHint::banner(tft,f==Review,unsigned(offered.load()),unsigned((left+999)/1000));
        else MuseHint::pointer(tft,f==Review,lit);
#endif
    }else if(!redraw)return;
    else if(banner || painted==Available || painted==Review || painted==Failure){
#if __has_include("MusePanel.h")
        MusePanel::timer(f==Failure?"Update failed. Check Settings > System":
                         "Hold VOL: info    Hold CHECK: setup",-1,0x0864,false);
#else
        const uint16_t color=banner?MuseHint::blue:TFT_BLACK;
        tft.fillRect(0,218,320,22,color);
        tft.setTextDatum(MC_DATUM);
        tft.setTextColor(banner?TFT_BLACK:TFT_LIGHTGREY,color);
        tft.drawString(f==Failure?"Update failed. Check Settings > System":
                       "Hold VOL: info    Hold CHECK: setup",160,229,2);
        tft.setTextDatum(TL_DATUM);
#endif
    }
    if(changed && prompt)drawnAt=millis();
    if(changed && (banner || painted==Available || painted==Review || painted==Failure))
        Serial.printf("MUSE OTA screen %s\n",museUpdateState());
    if(redraw)lastDraw=now;
    paintedPhase=f;
    painted=f;
}
