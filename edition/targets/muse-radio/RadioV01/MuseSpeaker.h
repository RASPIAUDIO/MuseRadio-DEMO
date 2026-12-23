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
constexpr int duty(int id) {
  return id==ClassAB ? 23 : id==ClassDLimit ? 43 : 128;
}
constexpr int carrier=312500;
constexpr int startupMs=5;
int mode();
void begin();
bool save(int value);
void power(bool enable);
bool modulating();
} // namespace MuseSpeaker
