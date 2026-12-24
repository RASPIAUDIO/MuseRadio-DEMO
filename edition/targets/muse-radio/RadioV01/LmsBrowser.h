#pragma once
// LMS browser ("pod UI"): iPod-style menus fetched from LMS over JSON-RPC.
// Ported from the Muse Wheel browser (squeezelite-muse-radio, browser.c).
//
//   Home: Now Playing, Favorites, Radio, Artists, Albums, Playlists
//
// The model is portable C++ (no ESP code) so tools/lms-view-sim can drive it
// against a real LMS. Network work happens in key(); drawing only reads a
// ListView snapshot, so the TFT stays owned by the caller's task.

#include <stddef.h>
#include <stdint.h>
#include "ListView.h"

// What the browser asks of its owner after a key.
enum class BrowserResult : uint8_t {
  None,        // redraw the view
  Played,      // something was sent to LMS for playback
  NowPlaying,  // the listener asked for the playback screen
  Top,         // Back on the top level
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
  BrowserResult key(ListKey key);
  void snapshot(ListView& out) const;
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

// Keep supported German glyphs intact. Fold remaining Latin-1 accents for
// the built-in fonts. Write at most size-1 bytes, never a partial glyph.
void browserFoldText(const char* utf8, char* out, size_t size);
