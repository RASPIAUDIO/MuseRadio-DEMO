#pragma once
#ifdef MNCAST_BT
#include "NetworkAudioService.h"
#include "cJSON.h"
namespace MnBt {
void attach(Audio&,const NetworkAudioHooks&);
uint32_t acquire(unsigned rate);
bool owns(uint32_t);
size_t write(uint32_t,const uint8_t*,size_t);
void release(uint32_t);
void song(uint32_t,const char*,const char*);
void level(uint32_t,int);
void cancel();
bool command(const char*);
void observeLevel(int);
void rememberLevel(int);
int resumeLevel(int);
void localLevel(int);
unsigned drops();
void status(cJSON*);
void service();
const char* deviceName();
bool pairing();
bool showName();
void automatic(bool enable);
}
#endif
