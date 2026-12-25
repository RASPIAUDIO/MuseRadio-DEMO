#pragma once
// A full-body list screen: a title bar, up to kListRows rows and a scrollbar,
// or a message in place of the rows. Shared by the LMS browser and the
// settings menu. Drawing reads a ListView snapshot only, so a model can be
// built on another task. Host-portable (tools/lms-view-sim).

#include <stdint.h>

class TFT_eSPI;

constexpr int kListRows = 7;

enum class ListKey : uint8_t { Up, Down, Select, Back, Home };

struct ListRow {
  char name[80];
  char value[24];        // right-aligned, e.g. "30 s"; empty for none
  uint16_t valueColor;   // 0 = grey
  bool folder;           // opens a list: ">" on the right
  bool action;           // play triangle on the left
  bool editing;          // the value is being changed: "< value >"
};

struct ListView {
  uint32_t serial = 0;        // changes whenever the view differs
  char title[64] = "";
  char position[16] = "";     // "12/240", empty for none
  bool positionAccent = false; // the position text in the theme colour ("Saving...")
  int rows = 0;
  int selected = -1;          // index into row[]
  ListRow row[kListRows] = {};
  int listSize = 0;           // for the scrollbar: all items, 0 = no bar
  int listTop = 0;
#if __has_include("MusePanel.h")
  int8_t equalizer[10] = {};
  int band = -1;
#endif
  char message[80] = "";      // when set, replaces the list
  char detail[80] = "";
  uint16_t messageColor = 0xFFFF;
};

// Full repaint when previous is null; otherwise only what changed.
void drawListView(TFT_eSPI& tft, const ListView& view, const ListView* previous);

// Scrolls the selected row's name when it does not fit. Call it often once the
// selection has rested for a moment; `elapsedMs` counts from the scroll start.
// Draws nothing when the offset did not change.
void drawListMarquee(TFT_eSPI& tft, const ListView& view, uint32_t elapsedMs);
