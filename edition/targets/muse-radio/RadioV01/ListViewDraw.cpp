// Host-portable drawing of a ListView (LMS browser, settings menu). Uses only
// TFT_eSPI calls that the host simulator implements (tools/lms-view-sim).
#include <TFT_eSPI.h>
#include <string.h>
#include <stdio.h>
#include "ListView.h"
#include "PlaybackLayout.h"
#include "UiTheme.h"

namespace {
// The list uses the body only: the status bar stays above it and the
// button hints below it.
constexpr int W = 320;
constexpr int top = STATUS_BAR_H;
constexpr int H = BODY_BOTTOM;
constexpr int titleH = 24;
constexpr int rowH = 23;
constexpr int font = 2;
constexpr int scrollW = 5;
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

void drawTitle(TFT_eSPI& tft, const ListView& v)
{
  tft.fillRect(0, top, W, titleH, dark);
  tft.setTextDatum(TL_DATUM);
  int right = 0;
  if (v.position[0]) {
    tft.setTextColor(v.positionAccent ? uiAccent() : grey, dark);
    right = tft.textWidth(v.position, font);
    tft.drawString(v.position, W - right - 8, top + 4, font);
  }
  tft.setTextColor(TFT_WHITE, dark);
  drawFitted(tft, v.title, 8, top + 4, W - right - 24);
}

int textRight(const ListView& v) { return W - (v.listSize ? scrollW + 2 : 0); }

// "< 30 s >" while the value is being changed.
void valueText(const ListRow& row, char* out, size_t size)
{
  snprintf(out, size, row.editing ? "< %s >" : "%s", row.value);
}

// Width of the value column, swatch included.
int valueWidth(TFT_eSPI& tft, const ListRow& row)
{
  if (!row.value[0]) return 0;
  char text[32];
  valueText(row, text, sizeof text);
  return tft.textWidth(text, font) + (row.valueColor ? 16 : 0) + 12;
}

// Where a row's name goes: x and the width it may use.
void nameBox(TFT_eSPI& tft, const ListView& v, const ListRow& row, int& x, int& width)
{
  const int right = textRight(v);
  x = row.action ? 28 : 10;
  width = right - x - (row.folder ? 24 : 8) - valueWidth(tft, row);
}

void drawRow(TFT_eSPI& tft, const ListView& v, int r)
{
  const int y = top + titleH + r * rowH;
  const int right = textRight(v);
  const bool sel = r == v.selected;
  const uint16_t accent = uiAccent();
  const uint16_t ink = sel ? uiOnAccent() : TFT_WHITE;
  const uint16_t bg = sel ? accent : TFT_BLACK;
  tft.fillRect(0, y, right, rowH, bg);
  if (r >= v.rows) return;
  const ListRow& row = v.row[r];
  if (row.action) {
    // play triangle
    const uint16_t c = sel ? ink : accent;
    for (int i = 0; i < 10; i++) tft.drawFastVLine(10 + i, y + 6 + i / 2, 10 - i, c);
  }
  int x, width;
  nameBox(tft, v, row, x, width);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(ink, bg);
  drawFitted(tft, row.name, x, y + 4, width);
  int valueRight = right - 8;
  if (row.folder) {
    tft.setTextColor(sel ? ink : grey, bg);
    tft.drawString(">", right - 16, y + 4, font);
    valueRight = right - 24;
  }
  if (row.value[0]) {
    char text[32];
    valueText(row, text, sizeof text);
    tft.setTextDatum(TR_DATUM);
    tft.setTextColor(sel ? ink : (row.editing ? accent : grey), bg);
    tft.drawString(text, valueRight, y + 4, font);
    tft.setTextDatum(TL_DATUM);
    if (row.valueColor) {
      // A colour swatch left of the value, outlined so it shows on its own colour.
      const int sx = valueRight - tft.textWidth(text, font) - 16;
      tft.fillRoundRect(sx, y + 6, 11, 11, 2, row.valueColor);
      tft.drawRoundRect(sx, y + 6, 11, 11, 2, sel ? ink : grey);
    }
  }
}

void drawScrollbar(TFT_eSPI& tft, const ListView& v)
{
  if (!v.listSize) return;
  const int x = W - scrollW, track = H - top - titleH - 4;
  int thumb = track * kListRows / v.listSize;
  if (thumb < 10) thumb = 10;
  const int span = v.listSize - kListRows > 0 ? v.listSize - kListRows : 1;
  int y = top + titleH + 2 + (track - thumb) * v.listTop / span;
  if (y + thumb > H - 2) y = H - 2 - thumb;
  // Erase the two-pixel gutter as well when leaving a full-width selection.
  const int left = textRight(v);
  tft.fillRect(left, top + titleH, W - left, H - top - titleH, TFT_BLACK);
  tft.fillRect(x + 1, top + titleH + 2, scrollW - 2, track, dark);
  tft.fillRect(x + 1, y, scrollW - 2, thumb, grey);
}

void drawMessage(TFT_eSPI& tft, const ListView& v)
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

// Only the value text changed (a live reading on the About page): paint the
// new text over the old, padded to the wider of the two, without clearing the
// row first, so it does not flicker.
bool onlyValueChanged(const ListRow& a, const ListRow& b)
{
  return a.folder == b.folder && a.action == b.action && a.editing == b.editing && !a.valueColor &&
         !b.valueColor && !a.folder && a.value[0] && b.value[0] && !strcmp(a.name, b.name);
}

void drawValueOnly(TFT_eSPI& tft, const ListView& v, int r, const ListRow& old)
{
  const ListRow& row = v.row[r];
  const bool sel = r == v.selected;
  const uint16_t bg = sel ? uiAccent() : TFT_BLACK;
  char text[32], was[32];
  valueText(row, text, sizeof text);
  valueText(old, was, sizeof was);
  const int w = tft.textWidth(text, font), wasW = tft.textWidth(was, font);
  tft.setTextDatum(TR_DATUM);
  tft.setTextColor(sel ? uiOnAccent() : (row.editing ? uiAccent() : grey), bg);
  tft.setTextPadding(w > wasW ? w : wasW);
  tft.drawString(text, textRight(v) - 8, top + titleH + r * rowH + 4, font);
  tft.setTextPadding(0);
  tft.setTextDatum(TL_DATUM);
}

bool sameRow(const ListRow& a, const ListRow& b)
{
  return a.folder == b.folder && a.action == b.action && a.editing == b.editing &&
         a.valueColor == b.valueColor && !strcmp(a.name, b.name) && !strcmp(a.value, b.value);
}
}  // namespace

void drawListView(TFT_eSPI& tft, const ListView& v, const ListView* p)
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
  for (int r = 0; r < kListRows; r++) {
    const bool sameSelection = p && (r == v.selected) == (r == p->selected);
    if (sameList && sameSelection && sameRow(v.row[r], p->row[r])) continue;
    if (sameList && sameSelection && r < v.rows && onlyValueChanged(v.row[r], p->row[r])) {
      drawValueOnly(tft, v, r, p->row[r]);
      continue;
    }
    drawRow(tft, v, r);
  }
  if (!sameList) {
    // The strip between the last row and the hints: the screen before may have drawn there.
    const int rowsEnd = top + titleH + kListRows * rowH;
    if (rowsEnd < H) tft.fillRect(0, rowsEnd, W, H - rowsEnd, TFT_BLACK);
  }
  if (!sameList || !p || v.listTop != p->listTop) drawScrollbar(tft, v);
}

void drawListMarquee(TFT_eSPI& tft, const ListView& v, uint32_t elapsedMs)
{
  constexpr int textFont = 2;   // as the rows (`font` is ambiguous out of the namespace)
  static TFT_eSprite sprite(&tft);
  static uint32_t serial = 0;
  static int lastOffset = -1, spriteW = 0;
  if (v.message[0] || v.selected < 0 || v.selected >= v.rows) return;
  const ListRow& row = v.row[v.selected];
  int x, width;
  nameBox(tft, v, row, x, width);
  const int textW = tft.textWidth(row.name, textFont);
  if (textW <= width || width <= 0) return;
  const int gap = 40;
  const int offset = (int)((elapsedMs / 25) % (uint32_t)(textW + gap));   // 40 pixels a second
  if (v.serial == serial && offset == lastOffset) return;
  if (spriteW != width) {
    if (sprite.created()) sprite.deleteSprite();
    sprite.setColorDepth(16);
    if (!sprite.createSprite(width, 16)) { spriteW = 0; return; }
    spriteW = width;
  }
  serial = v.serial;
  lastOffset = offset;
  const uint16_t accent = uiAccent();
  sprite.fillSprite(accent);
  sprite.setTextDatum(TL_DATUM);
  sprite.setTextColor(uiOnAccent(), accent);
  sprite.drawString(row.name, -offset, 0, textFont);
  sprite.drawString(row.name, textW + gap - offset, 0, textFont);
  sprite.pushSprite(x, top + titleH + v.selected * rowH + 4);
}
