#if !defined(ARDUINO) || (defined(ENABLE_MUSE_LMS) && ENABLE_MUSE_LMS)
// Portable LMS browser model. See LmsBrowser.h.
#include "LmsBrowser.h"
#include "UiTheme.h"
#include <ArduinoJson.h>
#include <new>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(ARDUINO)
#include "esp_heap_caps.h"
#endif

namespace {
constexpr int kPage = 50;          // items fetched at a time
constexpr int kPageAhead = 6;      // fetch the next page this close to the end
constexpr int kMaxItems = 2000;
constexpr uint16_t kRed = 0xF800;
constexpr uint16_t kGrey = 0x8410;


// Lists and items live in PSRAM on the radio: internal RAM is kept for Wi-Fi and audio.
void* bAlloc(size_t size)
{
#if defined(ARDUINO)
  return heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
  return malloc(size);
#endif
}
void* bRealloc(void* p, size_t size)
{
#if defined(ARDUINO)
  return heap_caps_realloc(p, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
  return realloc(p, size);
#endif
}
char* bStrdup(const char* s)
{
  if (!s) return nullptr;
  const size_t n = strlen(s) + 1;
  char* out = static_cast<char*>(bAlloc(n));
  if (out) memcpy(out, s, n);
  return out;
}

struct JsonAllocator : ArduinoJson::Allocator {
  void* allocate(size_t size) override { return bAlloc(size); }
  void deallocate(void* p) override { free(p); }
  void* reallocate(void* p, size_t size) override { return bRealloc(p, size); }
};
JsonAllocator jsonAllocator;

enum List : int { L_HOME, L_OPML, L_RADIOS, L_ARTISTS, L_ALBUMS, L_TITLES, L_PLAYLISTS, L_PLAYLIST_TRACKS };
enum Kind : uint8_t { I_MENU, I_OPML, I_SERVICE, I_ARTIST, I_ALBUM, I_TRACK, I_PLAYLIST };
enum Menu : uint8_t { M_NOW_PLAYING, M_FAVORITES, M_RADIO, M_PODCASTS, M_ARTISTS, M_ALBUMS, M_PLAYLISTS };

const struct { const char* name; Menu menu; bool folder; } kHome[] = {
  {"Now Playing", M_NOW_PLAYING, false},
  {"Favorites", M_FAVORITES, true},
  {"Radio", M_RADIO, true},
  {"Podcasts", M_PODCASTS, true},   // the Podcast plugin: subscriptions, new episodes
  {"Artists", M_ARTISTS, true},
  {"Albums", M_ALBUMS, true},
  {"Playlists", M_PLAYLISTS, true},
};

// Appends a JSON string literal for s to out.
void jsonString(char*& out, char* end, const char* s)
{
  if (out < end) *out++ = '"';
  for (; *s && out < end - 2; s++) {
    if (*s == '"' || *s == '\\') *out++ = '\\';
    *out++ = *s;
  }
  if (out < end) *out++ = '"';
}
}  // namespace

// Latin-1 supplement (U+00C0..U+00FF) folded to ASCII, two bytes per character.
static const char kFold[] =
  "A A A A A A AEC E E E E I I I I D N O O O O O x O U U U U Y THss"
  "a a a a a a aec e e e e i i i i d n o o o o o / o u u u u y thy ";

void browserFoldText(const char* utf8, char* out, size_t size)
{
  if (!size) return;
  const unsigned char* u = reinterpret_cast<const unsigned char*>(utf8 ? utf8 : "");
  size_t n = 0;
  auto put = [&](char c) { if (n + 1 < size) out[n++] = c; };
  while (*u) {
    if (*u < 0x80) { put((char)*u++); continue; }
    if ((u[0] & 0xE0) == 0xC0 && (u[1] & 0xC0) == 0x80) {
      const int c = ((u[0] & 0x1F) << 6) | (u[1] & 0x3F);
      u += 2;
      if (c >= 0xC0 && c <= 0xFF) {
        const char* f = kFold + (c - 0xC0) * 2;
        put(f[0]);
        if (f[1] != ' ') put(f[1]);
      } else if (c == 0xA0) {
        put(' ');
      } else {
        put('?');
      }
      continue;
    }
    // Longer sequences: curly quotes and dashes become ASCII, the rest '?'.
    int len = (u[0] & 0xF0) == 0xE0 ? 3 : (u[0] & 0xF8) == 0xF0 ? 4 : 1;
    if (len == 3 && u[1] == 0x80 && u[0] == 0xE2) {
      const unsigned char k = u[2];
      put(k == 0x98 || k == 0x99 ? '\'' : k == 0x9C || k == 0x9D ? '"' : k == 0x93 || k == 0x94 ? '-' : '?');
    } else {
      put('?');
    }
    u++;
    while (--len > 0 && (*u & 0xC0) == 0x80) u++;
  }
  out[n] = 0;
}

struct LmsBrowser::Item {
  char* id;      // LMS id, or the service command for I_SERVICE
  char* name;
  Kind kind;
  bool audio, folder;
  Menu menu;
};

struct LmsBrowser::Level {
  char* title = nullptr;
  int list = L_HOME;
  char* cmd = nullptr;       // L_OPML: favorites, radiobrowser...
  char* filter = nullptr;    // item_id:, artist_id:, album_id:, playlist_id:
  char* playTag = nullptr;   // when set, the list starts with "Play all"
  Item* items = nullptr;
  int count = 0, size = 0;   // loaded, allocated
  int next = 0, total = 0;   // next server index, server total
  int sel = 0, top = 0;      // in rows (Play all included)

  int offset() const { return playTag ? 1 : 0; }
  int rows() const { return count + offset(); }
  const Item* at(int row) const
  {
    const int i = row - offset();
    return i >= 0 && i < count ? items + i : nullptr;
  }
  Item* add()
  {
    if (count == size) {
      const int grow = size ? size * 2 : kPage;
      auto* bigger = static_cast<Item*>(bRealloc(items, grow * sizeof(Item)));
      if (!bigger) return nullptr;
      items = bigger;
      size = grow;
    }
    Item* item = items + count++;
    memset(item, 0, sizeof *item);
    return item;
  }
  void release()
  {
    for (int i = 0; i < count; i++) {
      free(items[i].id);
      free(items[i].name);
    }
    free(items);
    free(title);
    free(cmd);
    free(filter);
    free(playTag);
  }
};

LmsBrowser::~LmsBrowser() { clear(); }

void LmsBrowser::begin(BrowserTransport transport, BrowserProgress progress, void* context, const char* playerId)
{
  transport_ = transport;
  progress_ = progress;
  context_ = context;
  snprintf(player_, sizeof player_, "%s", playerId ? playerId : "");
}

void LmsBrowser::clear()
{
  while (depth_) pop();
}

void LmsBrowser::pop()
{
  if (!depth_) return;
  Level* level = stack_[--depth_];
  level->release();
  level->~Level();
  free(level);
  stack_[depth_] = nullptr;
  serial_++;
}

void LmsBrowser::setMessage(const char* message, const char* detail, uint16_t color)
{
  snprintf(message_, sizeof message_, "%s", message ? message : "");
  snprintf(detail_, sizeof detail_, "%s", detail ? detail : "");
  messageColor_ = color;
  serial_++;
}

void LmsBrowser::home()
{
  clear();
  setMessage(nullptr, nullptr, 0xFFFF);
  push(L_HOME, "Squeezelite", nullptr, nullptr, nullptr);
}

// words: the LMS command, e.g. {"artists", "0", "50"}. On success with keepResult,
// *result receives a JsonDocument* (caller deletes).
bool LmsBrowser::request(const char* const* words, int count, bool keepResult, void** result)
{
  if (!transport_ || !player_[0]) return false;
  char body[768];
  char* out = body;
  char* end = body + sizeof body - 8;
  out += snprintf(out, end - out, "{\"id\":1,\"method\":\"slim.request\",\"params\":[");
  jsonString(out, end, player_);
  if (out < end) *out++ = ',';
  if (out < end) *out++ = '[';
  for (int i = 0; i < count; i++) {
    if (!words[i] || !words[i][0]) continue;
    if (out[-1] != '[' && out < end) *out++ = ',';
    jsonString(out, end, words[i]);
  }
  out += snprintf(out, body + sizeof body - out, "]]}");

  if (progress_) progress_(context_);
  char* reply = transport_(body, context_);
  if (!reply) return false;
  bool ok = false;
  if (keepResult) {
    auto* doc = new JsonDocument(&jsonAllocator);
    // const input: ArduinoJson copies the strings, the reply is freed below.
    ok = !deserializeJson(*doc, static_cast<const char*>(reply)) && (*doc)["result"].is<JsonObject>();
    if (ok) *result = doc;
    else delete doc;
  } else {
    ok = strstr(reply, "\"result\"") != nullptr;
  }
  free(reply);
  return ok;
}

bool LmsBrowser::fetchPage(Level& level)
{
  char start[12], count[12];
  snprintf(start, sizeof start, "%d", level.next);
  snprintf(count, sizeof count, "%d", kPage);
  const char* filter = level.filter ? level.filter : "";
  const char* words[8] = {};
  int n = 0;
  const char *loop, *field;
  Kind kind;
  bool folder;
  switch (level.list) {
    case L_OPML: {
      const char* w[] = {level.cmd, "items", start, count, filter};
      memcpy(words, w, sizeof w); n = 5;
      loop = "loop_loop"; field = "name"; kind = I_OPML; folder = false;
      break;
    }
    case L_RADIOS: {
      const char* w[] = {"radios", start, count};
      memcpy(words, w, sizeof w); n = 3;
      loop = "radioss_loop"; field = "name"; kind = I_SERVICE; folder = true;
      break;
    }
    case L_ARTISTS: {
      // Album artists only: LMS's full list also has every track artist,
      // composer and guest of the library.
      const char* w[] = {"artists", start, count, "role_id:ALBUMARTIST"};
      memcpy(words, w, sizeof w); n = 4;
      loop = "artists_loop"; field = "artist"; kind = I_ARTIST; folder = true;
      break;
    }
    case L_ALBUMS: {
      // Under an artist: the albums where they are the album artist, not
      // the ones they only appear on.
      const char* role = strncmp(filter, "artist_id:", 10) ? "" : "role_id:ALBUMARTIST";
      const char* w[] = {"albums", start, count, filter, role, "tags:l", "sort:album"};
      memcpy(words, w, sizeof w); n = 7;
      loop = "albums_loop"; field = "album"; kind = I_ALBUM; folder = true;
      break;
    }
    case L_TITLES: {
      const char* w[] = {"titles", start, count, filter, "sort:tracknum", "tags:t"};
      memcpy(words, w, sizeof w); n = 6;
      loop = "titles_loop"; field = "title"; kind = I_TRACK; folder = false;
      break;
    }
    case L_PLAYLISTS: {
      const char* w[] = {"playlists", start, count};
      memcpy(words, w, sizeof w); n = 3;
      loop = "playlists_loop"; field = "playlist"; kind = I_PLAYLIST; folder = true;
      break;
    }
    case L_PLAYLIST_TRACKS: {
      const char* w[] = {"playlists", "tracks", start, count, filter, "tags:t"};
      memcpy(words, w, sizeof w); n = 6;
      loop = "playlisttracks_loop"; field = "title"; kind = I_TRACK; folder = false;
      break;
    }
    default:
      return true;
  }

  void* raw = nullptr;
  if (!request(words, n, true, &raw)) return false;
  auto* doc = static_cast<JsonDocument*>(raw);
  JsonObject result = (*doc)["result"];
  JsonArray entries = result[loop];
  const int got = entries.size();
  level.total = result["count"].is<int>() ? result["count"].as<int>() : level.next + got;
  level.next = got ? level.next + got : level.total;   // nothing more to come
  char name[sizeof(ListRow::name)];
  int skipped = 0;
  for (JsonObject entry : entries) {
    if (level.count >= kMaxItems) break;
    const char* label = entry[field] | (const char*)nullptr;
    // Podcast episodes carry a "title" instead of a "name".
    if (!label && kind == I_OPML) label = entry["title"] | (const char*)nullptr;
    if (!label) continue;
    const char* type = entry["type"] | "";
    if (strstr(type, "search")) { skipped++; continue; }   // no keyboard on the radio
    char id[40];
    JsonVariant idValue = entry[kind == I_SERVICE ? "cmd" : "id"];
    if (idValue.is<const char*>()) snprintf(id, sizeof id, "%s", idValue.as<const char*>());
    else if (idValue.is<long>()) snprintf(id, sizeof id, "%ld", idValue.as<long>());
    else continue;
    Item* item = level.add();
    if (!item) break;
    browserFoldText(label, name, sizeof name);
    item->id = bStrdup(id);
    item->name = bStrdup(name);
    item->kind = kind;
    if (kind == I_OPML) {
      item->audio = (entry["isaudio"] | 0) != 0;
      item->folder = (entry["hasitems"] | 0) != 0;
    } else {
      item->folder = folder;
      item->audio = !folder;
    }
  }
  delete doc;
  level.total -= skipped;   // hidden entries do not count in "n/total"
  serial_++;
  return true;
}

bool LmsBrowser::push(int list, const char* title, const char* cmd, const char* filter, const char* playTag)
{
  if (depth_ == kMaxDepth) return false;
  void* memory = bAlloc(sizeof(Level));
  if (!memory) return false;
  Level* level = new (memory) Level();
  level->list = list;
  char folded[sizeof(ListView::title)];
  browserFoldText(title, folded, sizeof folded);
  level->title = bStrdup(folded);
  level->cmd = bStrdup(cmd);
  level->filter = bStrdup(filter);
  level->playTag = bStrdup(playTag);

  if (list == L_HOME) {
    for (const auto& entry : kHome) {
      Item* item = level->add();
      if (!item) break;
      item->id = bStrdup("");
      item->name = bStrdup(entry.name);
      item->kind = I_MENU;
      item->menu = entry.menu;
      item->folder = entry.folder;
    }
  } else {
    setMessage("Loading...", nullptr, kGrey);
    stack_[depth_++] = level;   // visible as the title while loading
    const bool ok = fetchPage(*level);
    depth_--;
    if (!ok) {
      level->release();
      level->~Level();
      free(level);
      setMessage("Cannot reach the music server", "Is LMS running?", kRed);
      return false;
    }
    setMessage(nullptr, nullptr, 0xFFFF);
  }
  stack_[depth_++] = level;
  serial_++;
  return true;
}

bool LmsBrowser::open(Level& level, const Item& item)
{
  char filter[56];
  switch (item.kind) {
    case I_MENU:
      switch (item.menu) {
        case M_FAVORITES: return push(L_OPML, "Favorites", "favorites", nullptr, nullptr);
        case M_RADIO: return push(L_RADIOS, "Radio", nullptr, nullptr, nullptr);
        case M_PODCASTS: return push(L_OPML, "Podcasts", "podcasts", nullptr, nullptr);
        case M_ARTISTS: return push(L_ARTISTS, "Artists", nullptr, nullptr, nullptr);
        case M_ALBUMS: return push(L_ALBUMS, "Albums", nullptr, nullptr, nullptr);
        case M_PLAYLISTS: return push(L_PLAYLISTS, "Playlists", nullptr, nullptr, nullptr);
        default: return false;
      }
    case I_SERVICE:
      return push(L_OPML, item.name, item.id, nullptr, nullptr);
    case I_OPML:
      snprintf(filter, sizeof filter, "item_id:%s", item.id);
      // An OPML folder that is also audio (an album in Favorites) can be played whole.
      return push(L_OPML, item.name, level.cmd, filter, item.audio ? filter : nullptr);
    case I_ARTIST:
      snprintf(filter, sizeof filter, "artist_id:%s", item.id);
      return push(L_ALBUMS, item.name, nullptr, filter, filter);
    case I_ALBUM:
      snprintf(filter, sizeof filter, "album_id:%s", item.id);
      return push(L_TITLES, item.name, nullptr, filter, filter);
    case I_PLAYLIST:
      snprintf(filter, sizeof filter, "playlist_id:%s", item.id);
      return push(L_PLAYLIST_TRACKS, item.name, nullptr, filter, filter);
    default:
      return false;
  }
}

// item == nullptr plays the whole level ("Play all"). A song chosen in an album or
// playlist plays that album or playlist from this song on, like the iPod.
bool LmsBrowser::play(Level& level, const Item* item, int index)
{
  char tag[56], position[12];
  bool done = false;
  if (!item) {
    if (level.list == L_ALBUMS) {
      // An artist's "Play all" plays the albums listed here: LMS's
      // artist_id would also add the tracks they only appear on.
      while (level.next < level.total && level.count < kMaxItems && fetchPage(level)) {}
      char ids[384] = "album_id:";
      size_t used = strlen(ids);
      for (int i = 0; i < level.count; i++) {
        const size_t len = strlen(level.items[i].id);
        if (used + len + 2 >= sizeof ids) break;   // first albums only for huge discographies
        if (i) ids[used++] = ',';
        memcpy(ids + used, level.items[i].id, len + 1);
        used += len;
      }
      const char* w[] = {"playlistcontrol", "cmd:load", ids};
      done = level.count && request(w, 3, false, nullptr);
    } else if (level.list == L_OPML) {
      const char* w[] = {level.cmd, "playlist", "play", level.playTag};
      done = request(w, 4, false, nullptr);
    } else {
      const char* w[] = {"playlistcontrol", "cmd:load", level.playTag};
      done = request(w, 3, false, nullptr);
    }
  } else if (item->kind == I_OPML) {
    snprintf(tag, sizeof tag, "item_id:%s", item->id);
    const char* w[] = {level.cmd, "playlist", "play", tag};
    done = request(w, 4, false, nullptr);
  } else if (item->kind == I_TRACK && level.filter) {
    snprintf(position, sizeof position, "%d", index);
    const char* load[] = {"playlistcontrol", "cmd:load", level.filter};
    const char* jump[] = {"playlist", "index", position};
    done = request(load, 3, false, nullptr) && request(jump, 3, false, nullptr);
  } else {
    const char* key = item->kind == I_ARTIST ? "artist_id" : item->kind == I_ALBUM ? "album_id"
                    : item->kind == I_PLAYLIST ? "playlist_id" : "track_id";
    snprintf(tag, sizeof tag, "%s:%s", key, item->id);
    const char* w[] = {"playlistcontrol", "cmd:load", tag};
    done = request(w, 3, false, nullptr);
  }
  if (done) setMessage("Playing", item ? item->name : level.title, uiAccent());
  else setMessage("The server did not answer", item ? item->name : level.title, kRed);
  return done;
}

BrowserResult LmsBrowser::key(ListKey key)
{
  if (key == ListKey::Home || !depth_) {
    home();
    return BrowserResult::None;
  }
  if (message_[0]) {
    // Any key dismisses a message (errors, "Playing").
    setMessage(nullptr, nullptr, 0xFFFF);
    if (key != ListKey::Up && key != ListKey::Down) return BrowserResult::None;
  }
  Level& level = *stack_[depth_ - 1];
  switch (key) {
    case ListKey::Up:
      if (level.sel > 0) level.sel--;
      break;
    case ListKey::Down:
      if (level.sel < level.rows() - 1) level.sel++;
      if (level.sel >= level.rows() - kPageAhead && level.next < level.total && level.count < kMaxItems) {
        fetchPage(level);
        setMessage(nullptr, nullptr, 0xFFFF);
      }
      break;
    case ListKey::Back:
      if (depth_ == 1) return BrowserResult::Top;
      pop();
      break;
    case ListKey::Select: {
      if (level.playTag && level.sel == 0) {
        return play(level, nullptr, 0) ? BrowserResult::Played : BrowserResult::None;
      }
      const Item* item = level.at(level.sel);
      if (!item) break;
      if (item->kind == I_MENU && item->menu == M_NOW_PLAYING) return BrowserResult::NowPlaying;
      if (item->folder) {
        open(level, *item);
        break;
      }
      if (item->audio)
        return play(level, item, level.sel - level.offset()) ? BrowserResult::Played : BrowserResult::None;
      break;
    }
    default:
      break;
  }
  serial_++;
  return BrowserResult::None;
}

void LmsBrowser::snapshot(ListView& out) const
{
  out = ListView{};
  out.serial = serial_;
  snprintf(out.message, sizeof out.message, "%s", message_);
  snprintf(out.detail, sizeof out.detail, "%s", detail_);
  out.messageColor = messageColor_;
  if (!depth_) return;
  const Level& level = *stack_[depth_ - 1];
  snprintf(out.title, sizeof out.title, "%s", level.title ? level.title : "");
  const int rows = level.rows();
  if (level.list != L_HOME) {
    const int all = level.total > level.count ? level.total + level.offset() : rows;
    snprintf(out.position, sizeof out.position, "%d/%d", rows ? level.sel + 1 : 0, all);
  }
  if (!rows && !out.message[0]) {
    snprintf(out.message, sizeof out.message, "This list is empty");
    out.messageColor = 0xFFFF;
  }
  // Keep the selection in view (top is mutable presentation state).
  Level& mut = const_cast<Level&>(level);
  if (mut.sel < mut.top) mut.top = mut.sel;
  if (mut.sel >= mut.top + kListRows) mut.top = mut.sel - kListRows + 1;
  for (int r = 0; r < kListRows && mut.top + r < rows; r++) {
    ListRow& row = out.row[out.rows++];
    const int index = mut.top + r;
    if (level.playTag && index == 0) {
      snprintf(row.name, sizeof row.name, "Play all");
      row.action = true;
    } else if (const Item* item = level.at(index)) {
      snprintf(row.name, sizeof row.name, "%s", item->name ? item->name : "");
      row.folder = item->folder;
    }
    if (index == level.sel) out.selected = r;
  }
  if (rows > kListRows) {
    out.listSize = level.total > level.count ? level.total + level.offset() : rows;
    out.listTop = mut.top;
  }
}
#endif
