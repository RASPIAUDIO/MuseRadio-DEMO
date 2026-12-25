"""Exercise the actual OTA service and panel callbacks with simulated LVGL and flash."""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
src = (root / "ota/MuseUpdates.cpp").read_text()
panel = (root / "graphics/MusePanel.cpp").read_text()
# Keep the service, both input paths and their state. The test supplies an
# already checked offer and never starts a network task.
controller = src[src.index("namespace {"):src.index("void scan()")]
controller += "bool startLookup(){return false;}\n}\n" + src[src.index("const char* museUpdateState()"):]

common = r'''
#include <atomic>
#include <cassert>
#include <cstdio>
#include "MuseRemote.h"
#include "MuseUpdateHint.h"
uint32_t clockMs=0xfffff000u;
uint32_t millis(){return clockMs;}
unsigned requests,boots;
struct Restart {};
struct {void restart(){throw Restart{};}} ESP;
struct {void printf(const char*,...){} void println(const char*){}} Serial;
constexpr int WL_CONNECTED=1, MUSE_BUILD=63, ESP_OK=0;
constexpr int ESP_PARTITION_TYPE_APP=0,ESP_PARTITION_SUBTYPE_APP_FACTORY=0;
struct {int status(){return WL_CONNECTED;}} WiFi;
const int* esp_partition_find_first(int,int,const char*){return &ESP_OK;}
int esp_ota_set_boot_partition(const int*){++boots;return ESP_OK;}
namespace museota {
struct Release {uint32_t version;};
bool layout(){return true;}
bool set(const char*,const Release* r){assert(r && r->version==64);++requests;return true;}
}
TFT_eSPI tft;
'''

tft = r'''
#pragma once
#include <stdint.h>
constexpr int TFT_BLACK=0,TFT_LIGHTGREY=1,TL_DATUM=1,MC_DATUM=2;
struct TFT_eSPI {
    bool getSwapBytes(){return false;}
    void setSwapBytes(bool){}
    void pushImage(int,int,int,int,uint16_t*){}
    void fillRect(int,int,int,int,int){}
    void setTextDatum(int){}
    void setTextColor(int,int){}
    void drawString(const char*,int,int,int){}
    int textWidth(const char*,int){return 0;}
};
'''

# The fake LVGL can independently drop the draw event or the flush. Retain
# the real render lock, callback, SPI handoff, receipt and update painter.
renderer = r'''
#include "MuseUpdates.h"
enum Fault { Ok, Locked, NoPainter, NoFlush, ShortFlush, PressDuringMiss };
Fault fault=Ok;
struct lv_area_t {int x1,y1,x2,y2;} area;
struct lv_mem_monitor_t {unsigned max_used;};
using lv_event_t=int;
using lv_display_t=int;
using SemaphoreHandle_t=int;
lv_display_t screen;
int lv_event_get_layer(lv_event_t*){return 0;}
void lv_display_flush_ready(lv_display_t*){}
int lv_screen_active(){return 0;}
void lv_obj_invalidate_area(int,lv_area_t* a){area=*a;}
void lv_tick_inc(int){}
void lv_mem_monitor(lv_mem_monitor_t*){}
int uxTaskGetStackHighWaterMark(void*){return 1000;}
int esp_timer_get_time(){return 0;}
int pdMS_TO_TICKS(int t){return t;}
constexpr bool pdTRUE=true;
bool xSemaphoreTake(int,int){return fault!=Locked;}
void xSemaphoreGive(int){}
namespace MusePanel {
struct Draw {
    int layer,x;
    void box(int,int,int,int,int){}
    void txt(int,int,const char*,int,int,int){}
    void dot(int,int,int,int){}
    void chevron(int,int,int){}
};
constexpr int gold=1,blue=2,dark=3;
namespace {
''' + panel[panel.index("TFT_eSPI *bus;"):panel.index("Color rgb(")] + r'''
void lv_refr_now(lv_display_t* s){
    if(fault!=NoPainter)onDraw(nullptr);
    if(fault==PressDuringMiss){assert(museUpdateTune(50));return;}
    if(fault==NoFlush)return;
    if(fault==ShortFlush)--area.y2;
    send(s,&area,nullptr);
}
}
''' + panel[panel.index('extern "C"'):panel.index("bool begin(")] + \
    panel[panel.index("namespace {\nbool render("):panel.index("void logo(")] + \
    panel[panel.index("bool update("):panel.index("void guide(")] + r'''
void timer(const char*,int,int,bool){paint(0,218,320,22,[](Draw&){});}
}
'''

checks = r'''
void service(bool visible=true){museUpdateService(tft,visible);}
void offer(){
    clockMs+=1000;
    candidate.version=64;offered=64;phase=Available;service();
    assert(promptShown(Available));
}
void review(){
    offer();clockMs+=500;
    assert(museUpdateTune(60) && phase==Review);
    assert(museUpdateTune(60) && phase==Review);
    service();
    assert(promptShown(Review) && museUpdateOwnsDial());
}
void deferred(){
    service();
    assert(phase==Later && !museUpdateOwnsDial() && !museUpdateOffer());
    assert(requests==0 && boots==0);
}
int main(){
    using MuseRemote::Key;
    // Refresh across clock wrap without extending the 45 second deadline.
#if __has_include("MusePanel.h")
    MusePanel::bus=&tft;
    MusePanel::out=&screen;
#endif
    review();
    clockMs+=44999;service();
    clockMs+=1;assert(museUpdateTune(40) && phase==Review);
    deferred();
    review();clockMs+=44999;assert(museUpdateTune(50) && phase==Accept);
    ++clockMs;deferred();
    review();service(false);deferred();
    review();clockMs+=600;assert(museUpdateTune(50) && phase==Accept);
    service(false);deferred();
#if __has_include("MusePanel.h")
    // Failed init, then a recovered panel. A press begun before the new
    // offer was actually sent cannot open the next confirmation.
    MusePanel::out=nullptr;
    phase=Available;offered=64;service();clockMs+=600;
    assert(!museUpdateTune(40) && !museUpdateLater());
    assert(!museUpdateRemote({Key::Ok,clockMs-40,40,false}));
    MusePanel::out=&screen;service();
    assert(museUpdateTune(60) && phase==Available);
    clockMs+=600;fault=Locked;service();
    assert(!museUpdateTune(60) && phase==Available);
    fault=Ok;service();assert(promptShown(Available));
    assert(museUpdateLater());deferred();
    for(auto error:{Locked,NoPainter,NoFlush,ShortFlush}){
        offer();clockMs+=600;assert(museUpdateTune(50));
        fault=error;service();fault=Ok;
        assert(!museUpdateOwnsDial() && !museUpdateTune(50));
        deferred();
        for(unsigned delay:{500u,1500u}){
            review();clockMs+=delay;fault=error;service();fault=Ok;
            assert(!museUpdateOwnsDial() && !museUpdateTune(50));
            deferred();
        }
    }
    // A concurrent second press cannot turn a failed refresh into consent.
    review();clockMs+=600;fault=PressDuringMiss;service();fault=Ok;deferred();
    review();clockMs+=600;
    MusePanel::timer("Other footer",-1,0,false);
    assert(museUpdateTune(50) && phase==Review);deferred();
    review();clockMs+=600;assert(museUpdateTune(50) && phase==Accept);
    MusePanel::timer("Other footer",-1,0,false);deferred();
    assert(MusePanel::misses()>=15);
#endif
    for(bool remote:{false,true}){
        offer();clockMs+=600;
        auto press=[&]{return remote?museUpdateRemote({Key::Ok,clockMs-50,50,false}):museUpdateTune(50);};
        assert(press() && phase==Review);service();clockMs+=600;service();
        assert(museUpdateRemote({Key::Ok,clockMs-50,50,true}) && phase==Review);
        assert(press() && phase==Accept);
        try {service();assert(false);} catch(Restart&) {}
        assert(requests==1 && boots==1);
        requests=boots=0;
    }
}
'''

with tempfile.TemporaryDirectory() as work:
    directory = Path(work)
    binary = directory / ("test.exe" if os.name == "nt" else "test")
    (directory / "TFT_eSPI.h").write_text(tft)
    for lvgl in (False, True):
        if lvgl:
            (directory / "MusePanel.h").touch()
        harness = common + (renderer if lvgl else "") + controller + checks
        subprocess.run([os.environ.get("CXX", "g++"), "-std=c++17", "-Wall", "-Werror",
                        "-I", str(directory), "-I", str(root / "ota"),
                        "-I", str(root.parent / "targets/muse-radio/RadioV01"),
                        "-x", "c++", "-", "-o", str(binary)], input=harness, text=True, check=True, cwd=work)
        subprocess.run([str(binary)], check=True, cwd=work)
        print("PASS OTA service", "LVGL with display faults" if lvgl else "legacy TFT",
              "including expiry, hidden screen, dial and remote")
