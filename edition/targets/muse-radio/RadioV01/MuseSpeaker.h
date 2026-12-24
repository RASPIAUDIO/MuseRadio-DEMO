#pragma once
#include <stdint.h>

// Public values are shared by the dial, USB and Wi-Fi. Only Class D is a
// static logic level. The other modes are requests, not amplifier readback.
namespace MuseSpeaker {
enum Mode : int { ClassAB, ClassD, ClassDLimit, count };
constexpr bool valid(int id) { return id>=0 && id<count; }
constexpr int normalize(int id) { return valid(id)?id:ClassD; }
constexpr const char* label(int id) {
  return id==ClassAB ? "Class AB*" : id==ClassDLimit ? "Class D + limiter*" : "Class D";
}
// 160 MHz MCPWM. Nominal averages assume a 3.3 V rectangular waveform.
constexpr int periodTicks(int id) { return id==ClassAB ? 11 : id==ClassDLimit ? 9 : 0; }
constexpr int highTicks(int id) { return id==ClassAB ? 2 : id==ClassDLimit ? 3 : 0; }
constexpr int shutdownUs=300000;
constexpr int wakeUs(int id) { return id==ClassAB ? 4000 : 320000; }
bool settling();
bool failed();
int mode();
void begin();
bool save(int value);
int takeNotice();
void power(bool enable);
bool modulating();
} // namespace MuseSpeaker
