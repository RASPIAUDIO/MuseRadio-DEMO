#pragma once
#include "Board.h"

namespace Board {
// A key down at reset may also be a boot strap. Ignore it until released.
struct Button {
  uint32_t edge = 0, pressed = 0;
  bool stable = false, sample = false, handled = false;
  void begin(bool down) { handled = stable = sample = down; }
  Action update(bool down, uint32_t now, Action click, Action hold) {
    if (sample != down) { sample = down; edge = now; }
    if (stable != sample && now - edge >= 28) {
      stable = sample;
      if (!stable) return handled ? Action::None : click;
      pressed = edge;
      handled = false;
    }
#ifdef LUXE_VOICE
    const unsigned threshold = hold==Action::Power ? 450 : 1000;
#else
    constexpr unsigned threshold = 1000;
#endif
    if (sample && stable && !handled && now - pressed >= threshold) {
      handled = true;
      return hold;
    }
    return Action::None;
  }
};

#ifdef LUXE_BT
// Suppress the individual +/- actions until both contacts have been
// released. A held key at power-on must never open discovery.
struct PairKeys {
  enum Phase { Boot, Ready, Timing, Release } phase=Boot;
  uint32_t since=0;
  bool poll(bool minus, bool plus, uint32_t now, bool& fire) {
    fire=false;
    if(!minus && !plus) {
      if(phase==Timing) {phase=Release;since=now;}
      if(phase==Release && now-since<30) return true;
      phase=Ready;
      return false;
    }
    if(phase==Boot || phase==Release) {since=now;return true;}
    if(phase==Ready) {
      if(!minus || !plus) return false;
      phase=Timing;
      since=now;
    } else if(!minus || !plus) {phase=Release;since=now;}
    else if(now-since>=2000) {fire=true;phase=Release;since=now;}
    return true;
  }
};
#endif

// Full detents, B then A going low for clockwise. A bounce reverses its
// previous quarter step. Losing both edges resets the partial movement.
struct Quadrature {
  uint8_t last = 3;
  int8_t partial = 0;
  __attribute__((always_inline)) inline int step(uint8_t ab) {
    const uint8_t old = last;
    last = ab;
    if (old == ab) return 0;
    if ((old ^ ab) == 3) partial = 0;
    else partial += ((old ^ (ab >> 1)) & 1) ? 1 : -1;
    if (ab != 3) return 0;
    const int detent = partial == 4 ? 1 : partial == -4 ? -1 : 0;
    partial = 0;
    return detent;
  }
};
}  // namespace Board
