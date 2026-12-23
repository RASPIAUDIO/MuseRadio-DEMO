// Run from edition/ with the host compiler. See recovery/B46.md.
#include "SettingsMenu.h"
#include <cassert>
#include <cstdio>
#include <cstring>

int main() {
  using K = ListKey;
  using R = SettingsResult;
  SettingsMenu menu;
  auto press = [&](K key, int times = 1) {
    R result = R::None;
    while (times--) result = menu.key(key);
    return result;
  };
  auto openAudio = [&](SettingsValues v) {
    menu.open(v);
    press(K::Down, 4);
    press(K::Select);
  };
  auto check = [&](const char* label, const MuseEqualizerSettings& expected, bool editing) {
    ListView view;
    menu.snapshot(view);
    assert(!strcmp(view.title, "Audio") && view.listSize == 16);
    assert(!strcmp(view.row[0].name, "Sound profile"));
    assert(!strcmp(view.row[0].value, label));
    assert(view.row[0].editing == editing);
    assert(menu.values().sound == expected);
  };
  openAudio({});
  check("Balanced", museBalanced, false);
  press(K::Select);
  press(K::Down);
  check("Warm", museWarm, true);
  press(K::Down);
  check("Speech", museSpeech, true);
  press(K::Down);
  check("Flat", museFlat, true);
  press(K::Down);
  check("Balanced", museBalanced, true);
  press(K::Up);
  assert(press(K::Select) == R::Changed);
  check("Flat", museFlat, false);

  // The very first band adjustment from bypass is audible.
  press(K::Down, 5);
  press(K::Select);
  press(K::Down);
  auto edited = museFlat;
  edited.bands[0] = 1;
  edited.enabled = 1;
  check("Custom", edited, false);
  assert(press(K::Back) == R::Changed);
  press(K::Up, 5);
  press(K::Select);
  press(K::Down);
  check("Balanced", museBalanced, true);
  assert(press(K::Home) == R::Close);
  auto saved = menu.values();
  assert(saved.custom == edited);
  openAudio(saved);
  press(K::Select);
  press(K::Up);
  check("Custom", edited, true);
  press(K::Select);
  press(K::Down, 5);
  press(K::Select);
  press(K::Down, 30);
  assert(menu.values().sound.bands[0] == 12);
  press(K::Up, 30);
  assert(menu.values().sound.bands[0] == -12);
  press(K::Select);
  press(K::Down, 10);
  assert(press(K::Select) == R::Diagnostics);

  // A B45 curve may have been stored without a separate custom slot.
  SettingsValues external;
  external.sound = edited;
  openAudio(external);
  check("Custom", edited, false);
  assert(menu.values().custom == edited);
  press(K::Down);
  press(K::Select);
  press(K::Down);
  auto disabled = edited;
  disabled.enabled = 0;
  check("Flat", disabled, false);
  press(K::Down);
  check("Custom", edited, false);
  menu.restoreSound(museSpeech, edited);
  check("Speech", museSpeech, false);

  for (auto v : {museWarm, museSpeech, museBalanced, museFlat}) {
    external.sound = v;
    openAudio(external);
    press(K::Down, 2);
    press(K::Select);
    press(K::Down);
    auto loud = v;
    loud.loudness = 1;
    check("Custom", loud, false);
    press(K::Down);
    assert(menu.values().sound == v);
    assert(museProfile(v) != MuseProfile::Custom);
  }
  puts("PASS Audio: live selection, Flat, Custom recall, limits, labels, diagnostics and rollback");
}
