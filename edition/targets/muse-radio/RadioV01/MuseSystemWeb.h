#pragma once
#include <stdint.h>
#if ENABLE_MUSE_LMS
uint8_t museOutputVolume();
struct cJSON;
void museUiStatus(cJSON*);
bool museUiApply(const int*,int);
bool museUiBusy();
bool museAlarmAction(bool nap);
#endif

void museSystemWebBegin();
void museSystemWebRegister();
void museSystemWebPage();
void serveRadioPresets();
bool museAllowPresetChange();
void museSystemWebStop();
void museSystemWebService();
