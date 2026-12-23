// Build together with the production SettingsMenu.cpp and UiTheme.cpp.
#include "SettingsMenu.h"
#include "MuseIdleSource.h"
#include <cassert>
#include <cstdio>
#include <cstring>

int main() {
  using namespace MuseIdle;
  const int16_t silent[] = {0, 0, 1, -1, 2, -2};
  const int16_t right[] = {0, 0, 0, -3};
  const int16_t left[] = {32767, 0, 0, 0};
  const int16_t full[] = {-32768, 0};
  assert(!hasSignal(silent, 6) && !hasSignal(nullptr, 0));
  assert(hasSignal(right, 4) && hasSignal(left, 4) && hasSignal(full, 2));

  Source activity;
  for (auto src : {AudioMode::Radio, AudioMode::AirPlay, AudioMode::Sendspin,
                   AudioMode::Spotify, AudioMode::Lms}) {
    for (int i = 0; i < 100; ++i) {
      assert(activity.poll(src, true, false, false, false, false));
      assert(!activity.poll(src, false, true, false, false, false));
      assert(activity.poll(src, true, false, false, false, false));
    }
  }
  assert(!activity.poll(AudioMode::Radio, true, true, true, false, false));
  assert(!activity.poll(AudioMode::Lms, true, true, false, true, true));
  assert(!activity.poll(AudioMode::UsbAudio, true, false, false, false, false));
  assert(activity.poll(AudioMode::UsbAudio, true, true, false, false, false));
  assert(activity.poll(AudioMode::UsbAudio, true, false, false, false, false));
  assert(activity.poll(AudioMode::UsbAudio, true, false, false, false, false));
  assert(!activity.poll(AudioMode::UsbAudio, true, false, false, false, false));
  assert(!activity.poll(AudioMode::UsbAudio, true, true, false, true, false));
  assert(!activity.poll(AudioMode::Radio, true, true, false, true, false));
  assert(activity.poll(AudioMode::AirPlay, true, true, false, true, true));
  Policy policy;
  assert(policy.tick(Inactivity, 30000, 30000, 30, true, false, false, true) == Dim);
  assert(policy.tick(Inactivity, 60000, 60000, 0, false, false, false, true) == Keep);
  assert(policy.tick(Always, 60000, 60000, 15, false, false, false, true) == Keep);
  for (auto start : {100000u, 0xfffff000u}) {
    // Includes millisecond rollover. A playing source stays lit on either supply.
    assert(policy.tick(Playback, start, 70000, 15, true, false, false, true) == Wake);
    assert(policy.tick(Playback, start + 29999, 99999, 0, false, false, false, true) == Keep);
    assert(policy.tick(Playback, start + 30000, 100000, 0, false, false, false, true) == Dim);
    assert(policy.tick(Playback, start + 30001, 1, 0, false, false, false, true) == Keep);
    assert(policy.tick(Playback, start + 60000, 30000, 0, false, false, false, true) == Dim);
    assert(policy.tick(Playback, start + 60250, 30250, 0, true, false, false, false) == Wake);
    assert(policy.tick(Playback, start + 95000, 65000, 0, false, true, false, false) == Wake);
    assert(policy.tick(Playback, start + 96000, 66000, 0, false, false, false, true) == Keep);
  }
  assert(policy.tick(Playback, 1, 0, 0, true, false, true, true) == Dim);
  assert(policy.tick(Playback, 251, 250, 0, true, false, false, false) == Keep);
  assert(policy.tick(Playback, 501, 500, 0, false, false, false, false) == Keep);
  assert(policy.tick(Playback, 751, 750, 0, true, false, false, false) == Wake);
  assert(policy.tick(Always, 990, 0, 0, true, false, true, true) == Dim);

  SettingsMenu menu;
  auto press = [&](ListKey k, int n = 1) { while(n--) menu.key(k); };
  auto open = [&](SettingsValues v) {
    menu.open(v);
    press(ListKey::Down);
    press(ListKey::Select);
    press(ListKey::Down, 4);
  };
  auto check = [&](int mode, const char* text) {
    ListView view;
    menu.snapshot(view);
    assert(!strcmp(view.row[view.selected].name, "Idle mode"));
    assert(!strcmp(view.row[view.selected].value, text));
    assert(menu.values().idleMode == mode);
    assert(menu.values().screenOffUsb == 0 && menu.values().screenOffBattery == 2);
  };
  open({});
  check(Inactivity, "After inactivity");
  press(ListKey::Select);
  press(ListKey::Down);
  check(Playback, "When playback stops");
  press(ListKey::Down);
  check(Always, "Always on");
  press(ListKey::Up);
  press(ListKey::Select);
  press(ListKey::Down);
  press(ListKey::Select);
  press(ListKey::Down);
  press(ListKey::Select);
  assert(menu.values().clock == 1);
  open(menu.values());
  check(Playback, "When playback stops");
  puts("PASS Smart Idle, USB silence, channel extremes, sleep, input, menus, rollover");
}
