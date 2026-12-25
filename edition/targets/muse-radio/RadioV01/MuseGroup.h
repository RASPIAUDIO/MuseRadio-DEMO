#pragma once
#include <stddef.h>
#include <stdint.h>
#include "MuseNearby.h"
struct cJSON;
namespace MuseGroup {
bool start(const char* ip, const char* token);
bool wakePaused();
bool startNearby(const char* ip,const char* playerId,const char* name,uint32_t ticket=0);
void setRoute(MuseNearby::Route route);
MuseNearby::Route route();
bool enterCode(const char* pin);
bool needsCode();
bool isRunning();
const char* description();
void stop();
void status(cJSON* root);
void process(uint8_t source, uint32_t rate, int32_t* pcm, size_t frames, size_t dma);
}
