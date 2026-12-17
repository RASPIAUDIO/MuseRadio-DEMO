#pragma once

// 320 x 240 landscape. Right and bottom bounds are exclusive.
// Keep the clock, transport and volume clears off the cover, even on USB.
constexpr int PLAYBACK_ART_SIZE = 120;
constexpr int PLAYBACK_ART_X = 320 - 12 - PLAYBACK_ART_SIZE;
constexpr int PLAYBACK_ART_Y = 76;
namespace PlaybackLayout {
constexpr int left = 12;
constexpr int column = PLAYBACK_ART_X - left - 12;
constexpr int bodyBottom = 165;
constexpr int timerTop = 168;
constexpr int timerWidth = 100;
constexpr int buttonX = 160;
constexpr int buttonY = 191;
constexpr int radius = 17;
constexpr int volumeTop = 190;
constexpr int volumeHeight = 18;
constexpr int footer = 220;
static_assert(PLAYBACK_ART_Y > 35 + 40, "battery refresh reaches artwork");
static_assert(PLAYBACK_ART_Y + PLAYBACK_ART_SIZE <= footer, "artwork overlaps help");
static_assert(bodyBottom <= timerTop && bodyBottom < buttonY-radius, "body overlaps controls");
static_assert(left + timerWidth < buttonX-radius, "clock overlaps transport");
static_assert(timerTop + 16 <= volumeTop, "clock overlaps volume");
static_assert(buttonX+radius < PLAYBACK_ART_X && left+column < PLAYBACK_ART_X, "controls overlap art");
static_assert(buttonY+radius < footer && volumeTop+volumeHeight <= footer, "controls overlap help");
}
