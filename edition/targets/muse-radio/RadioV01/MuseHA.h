#pragma once
#include <cstddef>
#include <cstdint>

namespace MuseHA {
// Only an explicit on-device choice can persist hands-free listening.
enum class WakeEdit { Remote, Word, Options };
unsigned wakeConfig();
bool setWakeSound(bool enabled);
unsigned wakeSounds();
bool wakeArmed();
bool wakeListening();
bool micSending();
bool wantsSamples();
bool saveWake(unsigned word,unsigned action,unsigned stop,unsigned level=0,unsigned verify=0,unsigned follow=0,
              WakeEdit edit=WakeEdit::Remote);
unsigned replyCount();
unsigned followCount();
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
bool triggerShortcut(unsigned index);
void voiceDown();
void voiceUp();
void cancel();
void microphone(const uint8_t* stereo, size_t bytes, bool native48=false);
bool render(uint32_t rate, int32_t* stereo, size_t frames, bool idle=false);
bool needsClock();
struct TimerGauge {
  enum State { Hidden, Running, Paused, Finished } state=Hidden;
  uint16_t permille=0; // elapsed fraction, 0 to 1000
};
bool banner(char* line, size_t size, bool& listening, TimerGauge& gauge);
void settings(); // USB loopback only
}
