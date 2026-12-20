#pragma once
#include <stdint.h>

namespace MuseMicIcon {
enum class State { Off, Local, Outbound };

// An armed detector can be paused. A paired receiver need not be sending
// anything. Only show the loop while the microphone is being used locally.
constexpr State select(bool detecting, bool micInput, bool streaming, uint32_t frames,
                       bool assistSending, bool usbSending) {
  return (micInput && streaming && frames) || assistSending || usbSending
           ? State::Outbound : detecting ? State::Local : State::Off;
}

constexpr int size = 21;
constexpr uint16_t white = 0xffff, aqua = 0x37bc, red = 0xf986;

// Pixel art for the 24-pixel status bar. The shape identifies the mode
// even on a monochrome display. The two arrows point clockwise.
constexpr char localGlyph[size][size+1] = {
  ".......+++++++.......",
  ".....+++++++++++..+..",
  "...++++.......+++++..",
  "..+++...........+++..",
  ".+++.....###..+++++..",
  ".++.....#####........",
  "++......#####........",
  "++......#####........",
  "++....#.#####.#......",
  "++....#.#####.#......",
  "......#..###..#......",
  "......##.....##....++",
  ".......#######.....++",
  ".........###.......++",
  "..........#........++",
  "..........#.......++.",
  "..+++++.#####....+++.",
  "..+++...........+++..",
  "..+++++.......++++...",
  "..+..+++++++++++.....",
  ".......+++++++......."
};
constexpr char outbound[size][size+1] = {
  ".....................",
  "........#####........",
  ".......#######.......",
  ".......#######.......",
  ".......#######.......",
  ".......#######.......",
  ".......#######.......",
  "....##.#######.##....",
  "....##.#######.##....",
  "....##.#######.##....",
  "....##..#####..##....",
  "....##.........##....",
  ".....##.......##.....",
  ".....####...####.....",
  ".......#######.......",
  ".........###.........",
  ".........###.........",
  ".........###.........",
  "......#########......",
  "......#########......",
  "....................."
};

constexpr uint16_t pixel(State state, int x, int y) {
  if (state == State::Outbound) return outbound[y][x] == '#' ? red : 0;
  if (state == State::Off) return 0;
  return localGlyph[y][x] == '+' ? aqua : localGlyph[y][x] == '#' ? white : 0;
}

template<typename Display>
void draw(Display& display, State state, int x, int y) {
  // Overwrite every pixel, including black. No sprite allocation or
  // intermediate blank frame when changing from local to outbound.
  for (int row = 0; row < size; ++row) {
    for (int first = 0, end; first < size; first = end) {
      const auto color = pixel(state, first, row);
      end = first + 1;
      while (end < size && pixel(state, end, row) == color) ++end;
      display.drawFastHLine(x + first, y + row, end - first, color);
    }
  }
}
}  // namespace MuseMicIcon
