#pragma once
#include <cstddef>
#include <cstdint>

namespace MuseHA {
// Only a physical dial can arm the local microphone.
unsigned wakeConfig();
bool wakeArmed();
bool wakeListening();
bool wantsSamples();
bool saveWake(unsigned word,unsigned action,unsigned stop,unsigned level=0,unsigned verify=0);
bool verificationReady();
unsigned timerCount();
unsigned announcementCount();
unsigned displayCount();
unsigned alarmCount();
unsigned announcementErrors();
void toggleWake();
unsigned serviceWake(bool visible,bool audible);
void begin();
bool enabled();
bool connected();
bool active();
bool capturing();
bool stationHold(unsigned index, uint32_t duration);
void voiceDown();
void voiceUp();
void cancel();
void microphone(const uint8_t* stereo, size_t bytes);
bool render(uint32_t rate, int32_t* stereo, size_t frames, bool idle=false);
bool needsClock();
bool banner(char* line, size_t size, bool& listening);
void settings(); // USB loopback only
}
