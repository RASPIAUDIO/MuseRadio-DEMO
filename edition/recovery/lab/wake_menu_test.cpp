// Build with SettingsMenu.cpp and UiTheme.cpp from RadioV01.
#include "SettingsMenu.h"
#include <cassert>
#include <cstdio>

int main() {
  SettingsMenu menu;
  for (int initial=0; initial<4; ++initial) {
    SettingsValues settings{};
    settings.word=initial;
    settings.follow=initial!=0;
    menu.open(settings);
    for (int i=0;i<5;++i) menu.key(ListKey::Down);
    menu.key(ListKey::Select);  // Voice
    menu.key(ListKey::Down);    // Wake word
    assert(!menu.editingWakeWord());
    menu.key(ListKey::Select);
    assert(menu.editingWakeWord());
    for (int i=0;i<3;++i) menu.key(ListKey::Up);
    assert(menu.values().word==0);
    assert(menu.key(ListKey::Back)==SettingsResult::None);
    assert(menu.values().word==initial && menu.values().follow==(initial!=0));
    menu.key(ListKey::Select);
    assert(menu.editingWakeWord());
    // Confirming a displayed legacy word must reach the save path too.
    assert(menu.key(ListKey::Select)==SettingsResult::Changed);
    assert(!menu.editingWakeWord() && menu.values().word==initial);
    menu.key(ListKey::Select);
    for (int i=0;i<3;++i) menu.key(ListKey::Up);
    assert(menu.key(ListKey::Select)==SettingsResult::Changed);
    assert(!menu.values().word && !menu.values().follow);
    menu.key(ListKey::Down);
    menu.key(ListKey::Select);
    assert(!menu.editingWakeWord());
    menu.key(ListKey::Select); // leave Sensitivity
    menu.key(ListKey::Down);   // Conversation
    menu.key(ListKey::Down);   // Wake sound
    assert(menu.values().wakeSound);
    for (bool enabled : {false,true}) {
      menu.key(ListKey::Select);
      assert(menu.editingWakeSound() && !menu.editingWakeWord());
      menu.key(ListKey::Down);
      assert(menu.key(ListKey::Select)==SettingsResult::Changed);
      assert(menu.values().wakeSound==enabled && !menu.values().word && !menu.values().armed);
    }
  }
  puts("PASS wake selection, cancellation, confirmation, Off, sensitivity and independent sound");
}
