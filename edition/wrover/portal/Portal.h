#pragma once

#include "cJSON.h"
#include <stdint.h>

// Both transports use the same local settings page. Call begin once after
// Serial.begin(115200) and service from the application loop.
namespace Portal {
void begin(const char* label, const char* version);
void service();

// Implemented by the player. Calls are synchronous on the loop task.
void status(cJSON* root);
#ifdef MNCAST_VOICE
bool voice(int mode);
#endif
bool sound(int volume);
bool profile(int id);
bool optical(bool enabled);
bool brightness(int level);
#ifdef MNCAST_BT
bool bluetoothAuto(bool enable);
#endif
bool updating();
void updateKnob(uint32_t captured,bool cancel);
bool beginTrackFetch();
void endTrackFetch();
bool group(const char* command, int index, const char* peer);
bool play(bool active);
bool tune(int preset);
bool save(int preset, const char* name, const char* url);
bool lms(bool enabled, const char* host);
}
