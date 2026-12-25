// Link with RadioV01/SettingsMenu.cpp and UiTheme.cpp on the host.
#include "SettingsMenu.h"
#include <cassert>
#include <cstdio>
#include <cstring>

int main() {
  SettingsMenu menu;
  SettingsValues settings{};
  settings.startup = STARTUP_USB;
  menu.open(settings);
  menu.setUsbConnected(false);
  menu.key(ListKey::Down);
  menu.key(ListKey::Down);
  menu.key(ListKey::Select);
  ListView view{};
  menu.snapshot(view);
  assert(!strcmp(view.row[0].name, "Start-up source"));
  assert(!strcmp(view.row[0].value, "Radio"));
  assert(menu.values().startup == STARTUP_USB);
  menu.setUsbConnected(true);
  menu.snapshot(view);
  assert(!strcmp(view.row[0].value, "USB audio"));
  menu.key(ListKey::Select);
  menu.key(ListKey::Up);
  assert(menu.values().startup == STARTUP_RADIO);
  menu.setUsbConnected(false);
  menu.key(ListKey::Down);
  assert(menu.values().startup == STARTUP_SQUEEZELITE);
  menu.key(ListKey::Up);
  assert(menu.values().startup == STARTUP_RADIO);
  menu.setUsbConnected(true);
  menu.key(ListKey::Down);
  assert(menu.values().startup == STARTUP_USB);
  menu.key(ListKey::Down);
  assert(menu.values().startup == STARTUP_SQUEEZELITE);
  puts("PASS hot-plug, hidden USB, both directions, stable preference IDs");
}
