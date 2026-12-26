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
    if (sample && stable && !handled && now - pressed >= 1000) {
      handled = true;
      return hold;
    }
    return Action::None;
  }
};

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
