#pragma once
#include <stdint.h>

// Muse handset. As in the original driver, keep the command and its complement
// in the low word. Keep the legacy address-independent mapping.
namespace MuseRemote {
enum class Key : uint16_t {
  None = 0, RadioToggle = 1, Back = 0x906F, Mute = 0x807F, Ok = 0x609F,
  Up = 0xA05F, Down = 0x20DF, Left = 0x40BF, Right = 0x50AF,
  Home = 0xC03F, Favorite = 0xD02F, Louder = 0x02FD, Quieter = 0x12ED
};

struct Event {
  Key key = Key::None;
  uint32_t started = 0;
  uint32_t duration = 0;
  bool custom = false;
};

inline int direction(Key key) {
  if (key == Key::Left || key == Key::Up) return -1;
  if (key == Key::Right || key == Key::Down) return 1;
  return 0;
}

// At 1 MHz each RMT duration is in microseconds. A demodulating
// receiver produces an active-low mark followed by a high space.
constexpr uint32_t repeatCode = 0xffffffffu;
template<class Symbol>
uint32_t nec(const Symbol *s, unsigned count) {
  if (count != 34 && count != 2) return 0;
  if (s[0].level0 || !s[0].level1 || s[0].duration0 < 7600 || s[0].duration0 > 10400)
    return 0;
  for (unsigned i = 1; i < count; ++i)
    if (s[i].level0 || s[i].duration0 < 300 || s[i].duration0 > 850) return 0;
  if (count == 2)
    return s[0].duration1 >= 1700 && s[0].duration1 <= 2800 ? repeatCode : 0;
  if (s[0].duration1 < 3500 || s[0].duration1 > 5500) return 0;
  uint32_t word = 0;
  for (unsigned i = 1; i <= 32; ++i) {
    if (!s[i].level1) return 0;
    const unsigned space = s[i].duration1;
    const bool one = space >= 1200 && space <= 2200;
    if (!one && (space < 300 || space > 900)) return 0;
    word = (word << 1) | uint32_t(one);
  }
  return uint8_t(word ^ (word >> 8)) == 0xff ? word : 0;
}

// Full NEC frames distinguish two handsets with the same command byte.
constexpr Key roles[]={Key::Louder, Key::Quieter, Key::Mute, Key::Left, Key::Right,
                       Key::Up, Key::Down, Key::Ok, Key::Back, Key::Home, Key::Favorite,
                       Key::RadioToggle};
constexpr unsigned slots=sizeof(roles)/sizeof(roles[0]);
// Appending the role preserves every index in the 11-slot B40 map.
inline bool compatibleMapSize(unsigned bytes) {
  return bytes==11*sizeof(uint32_t) || bytes==slots*sizeof(uint32_t);
}
inline bool radioToggle(const Event& e) {
  return e.key==Key::RadioToggle || (e.key==Key::Ok && e.duration>=900);
}
struct Map {
  uint32_t codes[slots]{};
  Key lookup(uint32_t code) const {
    if (code) for (unsigned i=0;i<slots;i++) if (codes[i]==code) return roles[i];
    return Key::None;
  }
  bool assign(unsigned slot,uint32_t code) {
    if (slot>=slots || (code && uint8_t(code^(code>>8))!=0xff)) return false;
    for (auto& c:codes) if (c==code) c=0;
    codes[slot]=code;
    return true;
  }
};
struct Learning {
  uint32_t started=0,last=0,code=0;
  bool active=false,blocked=false;
  void begin(uint32_t now) { started=now; active=true; code=0; }
  void cancel() { active=false; code=0; }
  void tick(uint32_t now) {
    if ((active && now-started>=12000) || (code && now-started>=60000)) cancel();
    if (blocked && now-last>=250) blocked=false;
  }
  bool consume(uint32_t now,uint32_t raw) {
    tick(now);
    if (!active && !blocked) return false;
    if (raw) {
      if (active && !blocked && uint8_t(raw^(raw>>8))==0xff) {
        code=raw; active=false;
      }
      blocked=true; last=now;
    }
    return true;
  }
};
class Decoder {
  static constexpr uint32_t releaseMs = 240;
  uint32_t code_ = 0, down_ = 0, last_ = 0, sent_ = 0;
  Key held_ = Key::None;
  bool custom_=false;
 public:
  // Emit OK on release only. A single hold can never also confirm an update.
  Event poll(uint32_t now) {
    if (held_ == Key::None || now - last_ < releaseMs) return {};
    Key key = held_;
    held_ = Key::None;
    if (key == Key::Ok) return {key, down_, last_ - down_,custom_};
    return {};
  }

  void cancel() { held_ = Key::None; }

  // Call poll() before consuming a frame. Handle both NEC repeat bursts
  // (no address) and handsets which resend the entire original frame.
  Event frame(uint32_t now, uint32_t raw, bool repeat, Key mapped=Key::None) {
    if (held_ != Key::None && now - last_ >= releaseMs) cancel();
    if (repeat && held_ == Key::None) return {};
    if (held_ != Key::None && (repeat || raw == code_)) {
      last_ = now;
      if (held_ == Key::Louder || held_ == Key::Quieter || direction(held_)) {
        if (now - down_ >= 350 && now - sent_ >= 160) {
          sent_ = now;
          return {held_, now, 0,custom_};
        }
      }
      return {};
    }
    cancel();
    custom_=mapped!=Key::None;
    Key key = custom_?mapped:static_cast<Key>(raw & 0xFFFF);
    if (!direction(key) && key != Key::Ok && key != Key::Back &&
        key != Key::Home && key != Key::Favorite && key != Key::Mute &&
        key != Key::Louder && key != Key::Quieter && !(custom_ && key==Key::RadioToggle)) return {};
    code_ = raw;
    held_ = key;
    last_ = down_ = sent_ = now;
    if (key == Key::Ok) return {};
    return {key, now, 0,custom_};
  }
};
// Web settings and the RMT reader run on different cores.
bool readFrame(uint32_t raw,Key& mapped);
}  // namespace MuseRemote
