#pragma once
// LMS browser ("pod UI"): iPod-style menus fetched from LMS over JSON-RPC.
// Ported from the Muse Wheel browser (squeezelite-muse-radio, browser.c).
//
//   Home: Now Playing, Favorites, Radio, Artists, Albums, Playlists
//
// The model is portable C++ (no ESP code) so tools/lms-view-sim can drive it
// against a real LMS. Network work happens in key(); drawing only reads a
// BrowserView snapshot, so the TFT stays owned by the caller's task.

#include <stddef.h>
#include <stdint.h>

class TFT_eSPI;

enum class BrowserKey : uint8_t { Up, Down, Select, Back, Home };

// What the browser asks of its owner after a key.
enum class BrowserResult : uint8_t {
  None,        // redraw the view
  Played,      // something was sent to LMS for playback
  NowPlaying,  // the listener asked for the playback screen
  Top,         // Back on the top level
};

constexpr int kBrowserRows = 6;

struct BrowserRow {
  char name[80];
  bool folder;   // opens a list
  bool action;   // "Play all"
};

struct BrowserView {
  uint32_t serial = 0;        // changes whenever the view differs
  char title[64] = "";
  char position[16] = "";     // "12/240", empty on Home
  int rows = 0;
  int selected = -1;          // index into row[]
  BrowserRow row[kBrowserRows] = {};
  int listSize = 0;           // for the scrollbar: all items, 0 = no bar
  int listTop = 0;
  char message[80] = "";      // when set, replaces the list
  char detail[80] = "";
  uint16_t messageColor = 0xFFFF;
};

// Sends one JSON-RPC request body to LMS and returns the reply body,
// allocated with malloc (caller frees), or nullptr on failure.
typedef char* (*BrowserTransport)(const char* body, void* context);
// Called while a request is in flight so the owner can show "Loading...".
typedef void (*BrowserProgress)(void* context);

class LmsBrowser {
 public:
  ~LmsBrowser();
  void begin(BrowserTransport transport, BrowserProgress progress, void* context, const char* playerId);
  void resume() { if (message_[0]) setMessage(nullptr, nullptr, 0xFFFF); }
  void home();                     // reset to the Home menu
  BrowserResult key(BrowserKey key);
  void snapshot(BrowserView& out) const;
  bool atTop() const { return depth_ <= 1; }

 private:
  struct Item;
  struct Level;
  static constexpr int kMaxDepth = 8;

  bool push(int list, const char* title, const char* cmd, const char* filter, const char* playTag);
  void pop();
  void clear();
  bool fetchPage(Level& level);
  bool open(Level& level, const Item& item);
  bool play(Level& level, const Item* item, int index);
  bool request(const char* const* words, int count, bool keepResult, void** result);
  void setMessage(const char* message, const char* detail, uint16_t color);

  BrowserTransport transport_ = nullptr;
  BrowserProgress progress_ = nullptr;
  void* context_ = nullptr;
  char player_[18] = "";
  Level* stack_[kMaxDepth] = {};
  int depth_ = 0;
  uint32_t serial_ = 1;
  char message_[80] = "";
  char detail_[80] = "";
  uint16_t messageColor_ = 0xFFFF;
};

// Full repaint when previous is null; otherwise only what changed.
void drawBrowserView(TFT_eSPI& tft, const BrowserView& view, const BrowserView* previous);

// UTF-8 to the ASCII range of the TFT_eSPI fonts: accents dropped (e -> e),
// other characters become '?'. Writes at most size-1 bytes.
void browserFoldText(const char* utf8, char* out, size_t size);
