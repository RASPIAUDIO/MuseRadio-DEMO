#pragma once
#include "ListView.h"

// This model never sends commands to the player or to Recovery. In particular
// the two coloured examples at the end cannot consent to a real update.
namespace MuseTour {
enum Step { Stations, Volume, Presets, Check, Review, Install, Count };
constexpr int Closed = -1;
constexpr int Pending = 1, Seen = 2;

// Only an empty Wi-Fi list arms the tour. Keep the setup QR available until
// the first successful connection. An upgrade with credentials skips the tour.
inline int nextMarker(int stored, bool empty, bool joined) {
  if (stored == Pending && joined) return Seen;
  return stored < 0 && empty ? Pending : stored;
}

struct Tour {
  int page = Closed;
  bool active() const { return page != Closed; }
  // Returns true only to close the guide and the menu together.
  bool key(ListKey k) {
    if (k == ListKey::Home || (k == ListKey::Select && page == Count-1) ||
        (k == ListKey::Back && page == 0)) {
      page = Closed;
      return true;
    }
    if ((k == ListKey::Back || k == ListKey::Up) && page > 0) --page;
    if ((k == ListKey::Select || k == ListKey::Down) && page < Count-1) ++page;
    return false;
  }
};
}  // namespace MuseTour
