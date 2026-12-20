#include "UiTheme.h"
#include <atomic>

namespace {
struct Theme {
  const char* name;
  uint16_t color;   // RGB565
};
constexpr Theme kThemes[kUiThemeCount] = {
  {"Azure", 0x2BFF},    // #2A7FFF
  {"Red", 0xF9C6},      // #FF3B30
  {"Yellow", 0xFEA1},   // #FFD60A
  {"Green", 0x362B},    // #34C759
  {"Violet", 0x7ADE},   // #7F5AF0
  {"Purple", 0xB1D9},   // #B23AC8
  {"Orange", 0xFC63},   // #FF8C1A
  {"Brown", 0xA327},    // #A0643C
};
std::atomic<int> current{0};

int clampTheme(int theme) { return theme >= 0 && theme < kUiThemeCount ? theme : 0; }
}  // namespace

const char* uiThemeName(int theme) { return kThemes[clampTheme(theme)].name; }
uint16_t uiThemeColor(int theme) { return kThemes[clampTheme(theme)].color; }
int uiTheme() { return current.load(); }
void uiSetTheme(int theme) { current.store(clampTheme(theme)); }
uint16_t uiAccent() { return uiThemeColor(current.load()); }

uint16_t uiAccentDark()
{
  const uint16_t c = uiAccent();
  const int r = (c >> 11) * 2 / 5, g = ((c >> 5) & 63) * 2 / 5, b = (c & 31) * 2 / 5;
  return uint16_t(r << 11 | g << 5 | b);
}

uint16_t uiOnAccent()
{
  const uint16_t c = uiAccent();
  // Perceived brightness on 0..1000.
  const int luma = (c >> 11) * 299 / 31 + ((c >> 5) & 63) * 587 / 63 + (c & 31) * 114 / 31;
  return luma > 600 ? 0x0000 : 0xFFFF;
}
