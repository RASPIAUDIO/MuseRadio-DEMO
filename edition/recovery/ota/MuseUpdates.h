#pragma once
#include <stdint.h>
#include "MuseRemote.h"
#define MUSE_RECOVERY_B 1
class TFT_eSPI;
void museUpdateService(TFT_eSPI& screen,bool visible);
bool museUpdateOwnsDial();
bool museUpdateTune(uint32_t duration);
void museUpdateCheck();
const char* museUpdateState();
uint32_t museUpdateOffer();
int museUpdateHttp();
bool museUpdateLater();
bool museUpdateRemote(const MuseRemote::Event& event);
