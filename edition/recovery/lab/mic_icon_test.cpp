#include "../../targets/muse-radio/RadioV01/MuseMicIcon.h"
#include <cassert>
#include <cstdio>
#include <cstring>

namespace Icon = MuseMicIcon;
using Icon::State;

struct TestDisplay {
  uint16_t pixels[24][320]{};
  void drawFastHLine(int x, int y, int width, uint16_t value) {
    assert(x >= 31 && x + width <= 60 && y >= 0 && y < 23 && width > 0);
    for (int i = 0; i < width; ++i) pixels[y][x+i] = value;
  }
};

int main(int argc, char**) {
  for (int bits = 0; bits < 64; ++bits) {
    const bool local = bits & 1, mic = bits & 2, live = bits & 4;
    const bool frames = bits & 8, assist = bits & 16, usb = bits & 32;
    const auto state = Icon::select(local, mic, live, frames, assist, usb);
    if (usb || assist || (mic && live && frames)) assert(state == State::Outbound);
    else assert(state == (local ? State::Local : State::Off));
  }
  TestDisplay display;
  const State sequence[]{State::Local, State::Outbound, State::Off};
  for (auto state : sequence) {
    Icon::draw(display, state, 33, 1);
    for (int y = 0; y < Icon::size; ++y) {
      assert(std::strlen(Icon::localGlyph[y]) == Icon::size);
      assert(std::strlen(Icon::outbound[y]) == Icon::size);
      for (int x = 0; x < Icon::size; ++x) {
        const auto color = display.pixels[1+y][33+x];
        assert(color == Icon::pixel(state,x,y));
        if (state == State::Off) assert(!color);
        if (state == State::Outbound) assert(!color || color == Icon::red);
        if (argc > 1) std::printf("%04x%c",color,x == Icon::size-1 ? '\n' : ' ');
      }
    }
  }
}
