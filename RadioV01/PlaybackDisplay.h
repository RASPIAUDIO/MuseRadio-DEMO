#pragma once

#include <TFT_eSPI.h>
#include "AudioPlaybackMonitor.h"

constexpr int PLAYBACK_ART_X = 220;
constexpr int PLAYBACK_ART_Y = 90;
constexpr int PLAYBACK_ART_SIZE = 88;

struct PlaybackLabels {
  char title[192];
  char subtitle[96];
  bool cover;
};

struct PlaybackDisplayData {
  AudioMode mode;
  const char* title;
  const char* subtitle;
  const char* codec;
  const char* sync;
  const char* bufferLabel;
  uint32_t bufferEvents;
  AudioPlaybackSnapshot output;
  bool diagnostics;
  bool hasCover;
  bool progressKnown = false;
  uint32_t positionMs = 0;
};

// Returns true if the body was repainted and its artwork needs refreshing.
bool drawPlaybackDisplay(TFT_eSPI& screen, const PlaybackDisplayData& data, uint32_t now, bool redraw);
