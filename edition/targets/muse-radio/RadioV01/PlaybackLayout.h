#pragma once

// 320 x 240 landscape. Right and bottom bounds are exclusive.
//
//   0..STATUS_BAR_H    Wi-Fi strength, source (CHECK), battery
//   body               playback screen, LMS browser, station select
//   FOOTER_Y..240      hints for buttons 1, 2, 3
//
// Playback:  transport + clock | cover
//            spectrum          |
//            artist, album     |
//            title across the full width
constexpr int STATUS_BAR_H = 24;
constexpr int FOOTER_Y = 222;
constexpr int BODY_BOTTOM = FOOTER_Y - 2;
constexpr int PLAYBACK_ART_SIZE = 148;
constexpr int PLAYBACK_ART_X = 320 - 12 - PLAYBACK_ART_SIZE;
constexpr int PLAYBACK_ART_Y = STATUS_BAR_H + 4;
namespace PlaybackLayout {
constexpr int left = 12;
constexpr int column = PLAYBACK_ART_X - left - 12;
constexpr int radius = 16;
constexpr int buttonX = left + radius;
constexpr int buttonY = PLAYBACK_ART_Y + radius + 2;
constexpr int timerX = buttonX + radius + 8;
constexpr int timerTop = buttonY - 8;
constexpr int timerWidth = left + column - timerX;
constexpr int volumeTop = buttonY - 9;   // the volume bar covers transport and clock
constexpr int volumeHeight = 18;
constexpr int spectrumY = buttonY + radius + 10;
constexpr int spectrumH = 52;
constexpr int artistY = spectrumY + spectrumH + 8;
constexpr int albumY = artistY + 18;
constexpr int titleY = PLAYBACK_ART_Y + PLAYBACK_ART_SIZE + 10;
constexpr int titleW = 320 - 2 * left;
static_assert(PLAYBACK_ART_Y >= STATUS_BAR_H, "artwork overlaps the status bar");
static_assert(albumY + 18 <= titleY, "album overlaps the title");
static_assert(titleY + 24 <= BODY_BOTTOM, "title overlaps the hints");
static_assert(left + column < PLAYBACK_ART_X, "left column overlaps the art");
}
