#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// The built-in TFT_eSPI fonts cover ASCII. Preserve German spelling in the
// model, but measure and scroll in glyphs, never in UTF-8 bytes.
namespace MuseText {
// Latin-1 supplement (U+00C0..U+00FF) folded to ASCII, two bytes per character.
static const char kFold[] =
  "A A A A A A AEC E E E E I I I I D N O O O O O x O U U U U Y THss"
  "a a a a a a aec e e e e i i i i d n o o o o o / o u u u u y thy ";

inline char german(const unsigned char* u, size_t& bytes) {
  if (*u == 0xc3) {
    bytes = 2;
    switch (u[1]) {
      case 0x84: return 'A'; case 0x96: return 'O'; case 0x9c: return 'U';
      case 0xa4: return 'a'; case 0xb6: return 'o'; case 0xbc: return 'u';
      case 0x9f: return 'b'; // reserve a b-sized cell for sharp s
    }
  } else if (*u == 0xe1 && u[1] == 0xba && u[2] == 0x9e) {
    bytes = 3;
    return 'B';
  } else if (*u && *u < 0x80 && u[1] == 0xcc && u[2] == 0x88 && strchr("AOUaou", *u)) {
    bytes = 3;
    return char(*u);
  }
  bytes = 0;
  return 0;
}

template<size_t Capacity>
struct Line {
  char base[Capacity];
  uint8_t marks[(Capacity+7)/8] = {};
  size_t count = 0, original = 0;
  bool decorated = false;

  explicit Line(const char* text) {
    auto u = reinterpret_cast<const unsigned char*>(text ? text : "");
    while (*u && count + 1 < Capacity) {
      size_t n;
      if (char glyph = german(u, n)) {
        marks[count/8] |= 1u << (count%8);
        decorated = true;
        base[count++] = glyph;
        u += n;
      } else if (*u == 0xc3 && (u[1] & 0xc0) == 0x80) {
        const char* f = kFold + 2*(u[1] & 0x3f);
        base[count++] = f[0];
        if (f[1] != ' ' && count + 1 < Capacity) base[count++] = f[1];
        u += 2;
      } else if (*u == 0xe2 && u[1] == 0x80 && (u[2] == 0x93 || u[2] == 0x94)) {
        base[count++] = '-';
        u += 3;
      } else {
        // Keep one cell per unsupported character.
        base[count++] = *u >= 32 && *u < 127 ? char(*u) : (*u < 32 ? ' ' : '?');
        ++u;
        while ((*u & 0xc0) == 0x80) ++u;
      }
    }
    original = count;
    base[count] = 0;
  }

  template<class Canvas>
  void fit(Canvas& c, int font, int width) {
    if (c.textWidth(base, font) <= width) return;
    const int dots = c.textWidth("...", font);
    while (count && (count+4 > Capacity || c.textWidth(base, font)+dots > width))
      base[--count] = 0;
    original = count;
    if (dots <= width && count+4 <= Capacity) {
      memcpy(base+count, "...", 4);
      count += 3;
    }
  }

  // Top-left datum, opaque text. The sprite clips marks during scrolling.
  template<class Canvas>
  void draw(Canvas& c, int x, int y, int font, uint16_t ink, uint16_t bg) const {
    c.drawString(base, x, y, font);
    if (!decorated) return;
    const bool big = font == 4;
    for (size_t i = 0; i < original; ++i) {
      char cell[2] = {base[i], 0};
      const int w = c.textWidth(cell, font);
      if (marks[i/8] & (1u << (i%8))) {
        if (base[i] == 'b' || base[i] == 'B') {
          static const uint8_t sharp[] = {28,34,34,36,40,36,34,33,33,34,44};
          static const uint8_t capital[] = {30,33,33,34,36,34,33,33,33,33,46};
          const bool upper = base[i] == 'B';
          const auto* rows = upper ? capital : sharp;
          const int scale = big ? 2 : 1;
          const int h = big ? 18 : (upper ? 11 : 10);
          const int left = x + (w - 6*scale)/2;
          const int top = y + (big ? 19 : 14) - h;
          c.fillRect(x, y, w, big ? 21 : 16, bg);
          for (int j = 0; j < h; ++j) {
            uint8_t bits = rows[(j*10 + (h-1)/2)/(h-1)];
            for (int k = 0; k < 6; ++k)
              if (bits & (32 >> k)) c.fillRect(left + k*scale, top + j, scale, 1, ink);
          }
        } else {
          const bool upper = base[i] < 'a';
          const int dot = big ? 2 : 1;
          const int dy = upper ? (big ? -1 : 1) : 3;
          const int dx = (w - 4*dot)/2;
          // Only two rows above uppercase Font 4. Leave one blank row.
          const int height = upper ? 1 : dot;
          c.fillRect(x + dx, y + dy, dot, height, ink);
          c.fillRect(x + dx + 3*dot, y + dy, dot, height, ink);
        }
      }
      x += w;
    }
  }
};
} // namespace MuseText
