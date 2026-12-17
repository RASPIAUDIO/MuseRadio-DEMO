#if !defined(ARDUINO) || (defined(ENABLE_MUSE_LMS) && ENABLE_MUSE_LMS)
// Host-portable drawing of the LMS browser. Uses only TFT_eSPI calls that the
// host simulator implements (tools/lms-view-sim).
#include <TFT_eSPI.h>
#include <string.h>
#include <stdio.h>
#include "LmsBrowser.h"

namespace {
// The browser uses the playback body only: above y=76 the radio keeps its
// Wi-Fi and battery indicators (the battery refresh clears down to y=75).
constexpr int W = 320;
constexpr int top = 76;
constexpr int H = 239;
constexpr int titleH = 24;
constexpr int rowH = 23;
constexpr int font = 2;
constexpr int scrollW = 5;
constexpr uint16_t accent = 0x2BFF;   // azure, as the playback screen (PlaybackDisplay.cpp ACCENT)
constexpr uint16_t dark = 0x2945;
constexpr uint16_t grey = 0x8410;

// Draws text cut to `width` pixels, with "..." when it does not fit.
void drawFitted(TFT_eSPI& tft, const char* text, int x, int y, int width)
{
  char buf[96];
  snprintf(buf, sizeof buf, "%s", text);
  if (tft.textWidth(buf, font) > width) {
    const int dots = tft.textWidth("...", font);
    size_t n = strlen(buf);
    while (n > 0 && (n + 4 > sizeof buf || tft.textWidth(buf, font) + dots > width)) buf[--n] = 0;
    strcat(buf, "...");
  }
  tft.drawString(buf, x, y, font);
}

void drawTitle(TFT_eSPI& tft, const BrowserView& v)
{
  tft.fillRect(0, top, W, titleH, dark);
  tft.setTextDatum(TL_DATUM);
  int right = 0;
  if (v.position[0]) {
    tft.setTextColor(grey, dark);
    right = tft.textWidth(v.position, font);
    tft.drawString(v.position, W - right - 8, top + 4, font);
  }
  tft.setTextColor(TFT_WHITE, dark);
  drawFitted(tft, v.title, 8, top + 4, W - right - 24);
}

int textRight(const BrowserView& v) { return W - (v.listSize ? scrollW + 2 : 0); }

void drawRow(TFT_eSPI& tft, const BrowserView& v, int r)
{
  const int y = top + titleH + r * rowH;
  const int right = textRight(v);
  const bool sel = r == v.selected;
  const uint16_t bg = sel ? accent : TFT_BLACK;
  tft.fillRect(0, y, right, rowH, bg);
  if (r >= v.rows) return;
  const BrowserRow& row = v.row[r];
  int x = 10;
  if (row.action) {
    // play triangle
    const uint16_t c = sel ? TFT_WHITE : accent;
    for (int i = 0; i < 10; i++) tft.drawFastVLine(x + i, y + 6 + i / 2, 10 - i, c);
    x += 18;
  }
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(TFT_WHITE, bg);
  drawFitted(tft, row.name, x, y + 4, right - x - (row.folder ? 24 : 8));
  if (row.folder) {
    tft.setTextColor(sel ? TFT_WHITE : grey, bg);
    tft.drawString(">", right - 16, y + 4, font);
  }
}

void drawScrollbar(TFT_eSPI& tft, const BrowserView& v)
{
  if (!v.listSize) return;
  const int x = W - scrollW, track = H - top - titleH - 4;
  int thumb = track * kBrowserRows / v.listSize;
  if (thumb < 10) thumb = 10;
  const int span = v.listSize - kBrowserRows > 0 ? v.listSize - kBrowserRows : 1;
  int y = top + titleH + 2 + (track - thumb) * v.listTop / span;
  if (y + thumb > H - 2) y = H - 2 - thumb;
  // Erase the two-pixel gutter as well when leaving a full-width selection.
  const int left = textRight(v);
  tft.fillRect(left, top + titleH, W - left, H - top - titleH, TFT_BLACK);
  tft.fillRect(x + 1, top + titleH + 2, scrollW - 2, track, dark);
  tft.fillRect(x + 1, y, scrollW - 2, thumb, grey);
}

void drawMessage(TFT_eSPI& tft, const BrowserView& v)
{
  tft.fillRect(0, top + titleH, W, H - top - titleH, TFT_BLACK);
  tft.setTextDatum(TC_DATUM);
  tft.setTextColor(v.messageColor, TFT_BLACK);
  tft.drawString(v.message, W / 2, top + 56, 4);
  if (v.detail[0]) {
    char buf[96];
    snprintf(buf, sizeof buf, "%s", v.detail);
    // keep the detail on screen width
    while (strlen(buf) > 3 && tft.textWidth(buf, font) > W - 20) {
      buf[strlen(buf) - 4] = 0;
      strcat(buf, "...");
    }
    tft.setTextColor(grey, TFT_BLACK);
    tft.drawString(buf, W / 2, top + 92, font);
  }
}

bool sameRow(const BrowserRow& a, const BrowserRow& b)
{
  return a.folder == b.folder && a.action == b.action && !strcmp(a.name, b.name);
}
}  // namespace

void drawBrowserView(TFT_eSPI& tft, const BrowserView& v, const BrowserView* p)
{
  tft.setRotation(1);
  const bool titleChanged = !p || strcmp(v.title, p->title) || strcmp(v.position, p->position);
  if (titleChanged) drawTitle(tft, v);
  if (v.message[0]) {
    if (!p || strcmp(v.message, p->message) || strcmp(v.detail, p->detail) || v.messageColor != p->messageColor)
      drawMessage(tft, v);
    return;
  }
  // Same list scrolled by nothing: only repaint rows whose content or selection changed.
  // The position ("12/240") changes on every move; it only repaints the title bar.
  const bool sameList = p && !p->message[0] && p->rows == v.rows && p->listSize == v.listSize &&
                        p->listTop == v.listTop && !strcmp(v.title, p->title);
  for (int r = 0; r < kBrowserRows; r++) {
    if (sameList && sameRow(v.row[r], p->row[r]) && (r == v.selected) == (r == p->selected)) continue;
    drawRow(tft, v, r);
  }
  if (!sameList || !p || v.listTop != p->listTop) drawScrollbar(tft, v);
}
#endif
