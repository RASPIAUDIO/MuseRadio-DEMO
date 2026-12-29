#pragma once
#include <atomic>
#include <stdint.h>

namespace MnUpdate {
// Measured from the last check, not from midnight or a wall clock affected by NTP.
struct Schedule {
  static constexpr uint32_t settle=45000, day=86400000, retry=3600000;
  uint32_t connectedAt=0, last=0, interval=0;
  bool wasOnline=false;
  bool due(uint32_t now,bool online) {
    if(online && !wasOnline) connectedAt=now;
    wasOnline=online;
    return online && now-connectedAt>=settle && now-last>=interval;
  }
  void checked(uint32_t now,bool ok) { last=now; interval=ok?day:retry; }
};

// The portal loop owns the decision. The OLED task only receives a copy of
// the view/version and acknowledges it after a successful I2C transfer.
enum View : uint32_t { Hidden, Notice, Review, Installing, Installed, Interrupted };
constexpr uint32_t frame(View view,uint32_t version) { return version*8+view; }
constexpr View view(uint32_t value) { return View(value%8); }
constexpr uint32_t version(uint32_t value) { return value/8; }
constexpr bool interactive(uint32_t value) { return view(value)==Notice || view(value)==Review; }
inline std::atomic<uint32_t> requested{}, painted{};

struct Prompt {
  uint32_t card=0, since=0;
  bool visible=false;
  void show(View page=Hidden,uint32_t build=0) {
    visible=false;
    card=frame(page,build);
    requested.store(card);
  }
  void tick(uint32_t now,bool online) {
    if(!card || view(card)==Installing) return;
    if(interactive(card) && !online) { show(); return; }
    if(painted.load()!=card) {
      // Pairing and PTT take priority. Never leave a hidden confirmation armed.
      if(view(card)==Review && visible) show();
      visible=false;
      return;
    }
    if(!visible) { since=now; visible=true; }
    const uint32_t duration=view(card)==Notice?20000:view(card)==Review?30000:5000;
    if(now-since>=duration) show();
  }
  // Only a new physical press that began on this exact screen can approve.
  uint32_t input(uint32_t now,uint32_t captured,bool cancel) {
    if(!interactive(card) || card!=captured || painted.load()!=card) return 0;
    if(cancel) { show(); return 0; }
    if(!visible || now-since<600) return 0;
    if(view(card)==Notice) { show(Review,version(card)); return 0; }
    return version(card);
  }
};
} // namespace MnUpdate
