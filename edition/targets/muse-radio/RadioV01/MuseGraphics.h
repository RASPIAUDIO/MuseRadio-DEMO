#pragma once
// Only the B62+ layout-B staging tree ships the pinned LVGL renderer.
#if __has_include("MusePanel.h")
#include "MusePanel.h"
#define MUSE_LVGL 1
#else
#define MUSE_LVGL 0
#endif
