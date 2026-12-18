#pragma once
#include <stdint.h>
class TFT_eSPI;
void museUpdateService(TFT_eSPI& screen,bool visible);
bool museUpdateTune(uint32_t duration);
void museUpdateCheck();
const char* museUpdateState();
uint32_t museUpdateOffer();
int museUpdateHttp();
bool museUpdateLater();
