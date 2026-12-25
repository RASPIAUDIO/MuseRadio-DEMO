#pragma once
#include <stdint.h>
#include "ListView.h"
#include "MuseWifiSetup.h"

class TFT_eSPI;
struct PlaybackDisplayData;
namespace MusePanel {
bool begin(TFT_eSPI&);
unsigned peak();
unsigned stackFree();
unsigned frames();
unsigned fftFrames();
unsigned spectrumFrames();
void sampled();
unsigned busyUs();
unsigned maxUs();
unsigned misses();
void logo(const char *);
void message(const char *,const char *,const char *,bool warn=false);
void guide(int step,int frame,bool full);
void station(const char* const names[],int pos,int count);
void bar(int bars,int level,bool usb,int mic,const char* src,int vol);
void hints(const char* a,const char* b,const char* c,int selected);
void timer(const char* line,int progress,uint16_t ink,bool live);
void pin(const char* code);
void clock(const char *text,const char *date,const char *source);
void notice(const char* mode,const char* status);
bool update(bool review,unsigned version,unsigned seconds,bool lit);
bool updateVisible();
void portal(const char *ap,const char *pass,const char* warning,bool back,int percent,bool usb,const char *payload,unsigned frame=0);
void manual(const MuseWifi::Setup& setup,bool reveal);
void playback(const PlaybackDisplayData&,uint32_t,bool,bool,const uint8_t*,int,float);
}
