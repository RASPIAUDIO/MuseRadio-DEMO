// Minimal RGB565 host display for the LMS list, using the firmware font.
#pragma once
#include <cassert>
#include <cstdint>
#include <cstdio>
#define PROGMEM
#define TFT_WHITE 65535
#define TFT_BLACK 0
#define TL_DATUM 0
#define TC_DATUM 1
#include "Font16.c"
class TFT_eSPI {
public:
  uint16_t screen[240][320] = {}, fg = 0;
  int datum = 0;
  void setTextDatum(int d) { datum = d; }
  void setTextColor(int c, int bg) { fg = c; }
  void setRotation(int r) { assert(r == 1); }
  void fillRect(int x, int y, int w, int h, int c) {
    assert(x >= 0 && y >= 76 && x + w <= 320 && y + h <= 240);
    for (int a = y; a < y + h; a++)
      for (int b = x; b < x + w; b++)
        screen[a][b] = c;
  }
  void drawFastVLine(int x, int y, int h, int c) { fillRect(x, y, 1, h, c); }
  int textWidth(const char *txt, int font) {
    int w = 0;
    for (; *txt; txt++)
      w += widtbl_f16[*txt - 32];
    return w;
  }
  void drawString(const char *s, int x, int y, int font) {
    if (datum)
      x -= textWidth(s, font) / 2;
    for (; *s; s++) {
      int i = *s - 32;
      assert(i >= 0 && i < 96);
      int w = widtbl_f16[i];
      auto glyph = chrtbl_f16[i];
      for (int a = 0; a < 16; a++)
        for (int b = 0; b < w - 1; b++)
          if (glyph[a * ((w + 6) / 8) + b / 8] & (128 >> (b % 8)))
            fillRect(x + b, y + a, 1, 1, fg);
      x += w;
    }
  }
  void save(const char *file) {
    FILE *f = fopen(file, "wb");
    assert(f);
    fprintf(f, "P6\n320 164\n255\n");
    for (int y = 76; y < 240; y++)
      for (auto c : screen[y]) {
        putc((c >> 11) * 255 / 31, f);
        putc(((c >> 5) & 63) * 255 / 63, f);
        putc((c & 31) * 255 / 31, f);
      }
    fclose(f);
  }
};