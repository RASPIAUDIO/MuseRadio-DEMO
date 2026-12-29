#pragma once
#include "MuseWroverProfile.h"
#include "WTrust.h"
#include "cJSON.h"
#include <Arduino.h>
#include <atomic>
#if W_OTA_ENABLED
#include "WRelease.h"
#include "WFetch.h"
#if MUSE_WROVER_MNCAST
#include "MnHttps.h"
#include "MnUpdate.h"
#endif
#endif

namespace Updates {
#if W_OTA_ENABLED
enum class Phase { Unsupported, Idle, Checking, Available, Current, Failed, Restarting };
static std::atomic<Phase> phase{Phase::Unsupported};
static const char* const names[]={"unsupported","idle","checking","available","current","error","restarting"};
static WRelease offer;
static const char* why="";
static uint32_t restartAt;
static uint32_t expires;
#if MUSE_WROVER_MNCAST
static MnHttps::Gate https;
static MnHttps::Request waiting;
static MnUpdate::Schedule schedule;
static MnUpdate::Prompt prompt;
static bool awaiting=false;
static uint32_t checks=0, published=0;
static bool automatic=false;
#endif

static inline void fail(const char* reason) {
    why=reason;
    phase.store(Phase::Failed);
}

static inline void begin() {
    if(!w_layout(false)) return;
    nvs_handle_t n;
    if(nvs_open(W_NAMESPACE,NVS_READWRITE,&n)!=ESP_OK) return;
    uint32_t last=0;
    esp_err_t read=nvs_get_u32(n,"running",&last);
    WRelease requested={};
    bool attempted=read==ESP_OK && w_read_plan(n,&requested,&last);
    // Keep an installed-version floor and remove the old plan on first boot.
    bool ok=(read==ESP_ERR_NVS_NOT_FOUND || (read==ESP_OK && last<=W_VERSION));
    if(ok && last!=W_VERSION) ok=nvs_set_u32(n,"running",W_VERSION)==ESP_OK;
    for(const char* field:{"writing","plan"}) {
        auto e=ok?nvs_erase_key(n,field):ESP_FAIL;
        ok=ok && (e==ESP_OK || e==ESP_ERR_NVS_NOT_FOUND);
    }
    ok=ok && nvs_commit(n)==ESP_OK;
    nvs_close(n);
    if(!ok) return;
#if MUSE_WROVER_MNCAST
    if(attempted) prompt.show(requested.version==W_VERSION ? MnUpdate::Installed : MnUpdate::Interrupted,W_VERSION);
#endif
    if(attempted && requested.version>W_VERSION)
        fail("Update interrupted. Your previous version is running. Please retry.");
    else phase.store(Phase::Idle);
}

static void probe(void*) {
    WRelease candidate={};
    int http=w_fetch(W_BASE "wrover-updates/" BOARD_ID ".ota",&candidate,sizeof(candidate));
    if(http!=200) fail(http==404?"No release channel for this model yet.":
                       http==-4?"Clock sync failed. Try again.":"GitHub download failed. Try again.");
    else if(!w_valid(&candidate)) fail("Untrusted update or wrong model.");
    else {
#if MUSE_WROVER_MNCAST
    published=candidate.version;
#else
    if(candidate.version<W_VERSION) { fail("Older release rejected."); vTaskDelete(nullptr); return; }
#endif
    // A private build can be ahead of the public channel. Never offer a downgrade.
    if(candidate.version<=W_VERSION) phase.store(Phase::Current);
    else {
        offer=candidate;
        expires=millis()+10*60*1000;
        phase.store(Phase::Available);
    }
    }
#if MUSE_WROVER_MNCAST
    https.release();
#endif
    vTaskDelete(nullptr);
}

#if MUSE_WROVER_MNCAST
// Called by the event loop, never by the stream reader or the decoder.
// Wait for an in-flight metadata fetch without blocking serial or HTTP replies.
static inline void dispatch() {
    const auto result=waiting.poll(https,millis());
    if(result==MnHttps::Pending::TimedOut) {
        fail("Metadata busy. Try again.");
    } else if(result==MnHttps::Pending::Start) {
        // Long TLS work must time-slice with IDLE1 as well as being
        // preemptible by the decoder. A priority above idle can starve
        // the idle hook for the entire 5 s task watchdog interval.
        if(xTaskCreatePinnedToCore(probe,"update",12288,nullptr,tskIDLE_PRIORITY,nullptr,1)!=pdPASS) {
            https.release();
            fail("Busy. Try again.");
        }
    }
}
#endif

static inline bool check(bool background=false) {
    auto p=phase.load();
    if(p==Phase::Unsupported || p==Phase::Checking || p==Phase::Restarting) return false;
    phase.store(Phase::Checking);
#if MUSE_WROVER_MNCAST
    prompt.show();
    ++checks;
    automatic=background;
    published=0;
    awaiting=true;
    waiting.queue(millis());
#else
    if(xTaskCreatePinnedToCore(probe,"update",12288,nullptr,2,nullptr,0)!=pdPASS) {
        fail("Busy. Try again.");
        return false;
    }
#endif
    return true;
}

static inline bool install(const String& requested) {
    if(phase.load()!=Phase::Available || requested!=String(offer.version) ||
       int32_t(millis()-expires)>=0 || offer.version<=W_VERSION ||
       !w_layout(false) || !w_valid(&offer)) return false;
    nvs_handle_t n;
    if(nvs_open(W_NAMESPACE,NVS_READWRITE,&n)!=ESP_OK) return false;
    uint32_t version=0;
    WRelease pinned={};
    bool ok=nvs_get_u32(n,"running",&version)==ESP_OK && version==W_VERSION &&
        nvs_set_blob(n,"plan",&offer,sizeof(offer))==ESP_OK && nvs_commit(n)==ESP_OK &&
        w_read_plan(n,&pinned,&version) && !memcmp(&pinned,&offer,sizeof(offer));
    nvs_close(n);
    if(!ok || esp_ota_set_boot_partition(w_part(ESP_PARTITION_SUBTYPE_APP_FACTORY,"factory"))!=ESP_OK) {
        fail("Could not save your update. The player has not restarted.");
        return false;
    }
    restartAt=millis()+2000; // drain the serial reply and pending volume write
#if MUSE_WROVER_MNCAST
    prompt.show(MnUpdate::Installing,offer.version);
#endif
    phase.store(Phase::Restarting);
    return true;
}

static inline void service(bool online) {
#if MUSE_WROVER_MNCAST
    dispatch();
#endif
    auto p=phase.load();
    if(p==Phase::Available && int32_t(millis()-expires)>=0) fail("Offer expired. Check again.");
#if MUSE_WROVER_MNCAST
    const uint32_t now=millis();
    p=phase.load();
    if(awaiting && p!=Phase::Checking) {
        awaiting=false;
        schedule.checked(now,p==Phase::Current || p==Phase::Available);
        if(p==Phase::Available) prompt.show(MnUpdate::Notice,offer.version);
    }
    if(p!=Phase::Available && MnUpdate::interactive(prompt.card)) prompt.show();
    prompt.tick(now,online);
    if(schedule.due(now,online) && (p==Phase::Idle || p==Phase::Current || p==Phase::Failed))
        check(true);
#endif
    if(p==Phase::Restarting && int32_t(millis()-restartAt)>=0) {
        Serial.println("MW: restarting for Recovery");
        Serial.flush();
#ifdef W_HTTPS_FIXTURE
        delay(700);
#endif
        esp_restart();
    }
}

static inline void status(cJSON* obj) {
    auto p=phase.load();
    auto* out=cJSON_AddObjectToObject(obj,"update");
    cJSON_AddStringToObject(out,"state",names[unsigned(p)]);
    cJSON_AddNumberToObject(out,"version",W_VERSION);
#if MUSE_WROVER_MNCAST
    cJSON_AddNumberToObject(out,"checks",checks);
    cJSON_AddBoolToObject(out,"automatic",automatic);
    cJSON_AddNumberToObject(out,"published",p==Phase::Checking?0:published);
    cJSON_AddNumberToObject(out,"oled",MnUpdate::view(MnUpdate::painted.load()));
#endif
    cJSON_AddNumberToObject(out,"latest",p==Phase::Available?offer.version:0);
    cJSON_AddNumberToObject(out,"bytes",p==Phase::Available?offer.length:0);
    cJSON_AddStringToObject(out,"error",p==Phase::Failed?why:"");
    cJSON_AddStringToObject(out,"build","mwota:" BOARD_ID ":" W_VERSION_STR);
}
#else
static inline void begin() {}
static inline bool check() {return false;}
static inline bool install(const String&) {return false;}
static inline void status(cJSON*) {}
static inline void service(bool) {}
#endif
}
