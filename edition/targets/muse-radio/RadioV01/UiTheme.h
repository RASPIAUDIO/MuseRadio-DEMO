#pragma once
// The accent colour every screen draws with. Host-portable (tools/lms-view-sim).
#include <stdint.h>

constexpr int kUiThemeCount = 8;

const char* uiThemeName(int theme);
uint16_t uiThemeColor(int theme);

int uiTheme();
void uiSetTheme(int theme);    // out of range -> 0 (azure)
uint16_t uiAccent();           // the theme colour
uint16_t uiAccentDark();       // the same hue, about 40 % as bright
uint16_t uiOnAccent();         // text on an accent background: white, or black on light themes
