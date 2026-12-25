#pragma once
#include <stdint.h>
#include <string.h>

namespace MusePairing {
inline bool valid(const char* digits) {
  return digits && strlen(digits)==6 && strspn(digits,"0123456789")==6;
}

// Protected by the player link mutex. The library withdraws the prompt on
// completion, cancel or disconnect. Bound its lifetime even if a clear is lost.
struct Prompt {
  char pin[7]{};
  uint32_t started{};
  void clear() { memset(pin,0,sizeof pin); }
  void show(const char* digits,uint32_t now) {
    if(!valid(digits)) { clear(); return; }
    memcpy(pin,digits,sizeof pin);
    started=now;
  }
  bool read(char (&out)[7],uint32_t now) {
    if(pin[0] && now-started>=120000U) clear();
    memcpy(out,pin,sizeof pin);
    return pin[0]!=0;
  }
};
}
