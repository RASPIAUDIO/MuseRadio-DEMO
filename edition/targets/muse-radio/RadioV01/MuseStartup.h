#pragma once
#include <stdint.h>
class WebServer;
namespace MuseStartup {
void handle(WebServer& web);
void expire();
// Caller owns the returned 320 x 240 RGB565 buffer (free after drawing).
uint16_t* load();
}
