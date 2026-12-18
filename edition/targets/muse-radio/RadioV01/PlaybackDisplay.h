#pragma once

#include <TFT_eSPI.h>
#include "AudioPlaybackMonitor.h"

#include "PlaybackLayout.h"

struct PlaybackLabels {
  char title[192];
  char subtitle[96];
  char station[96];  // Live LMS station, independent of track metadata.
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
  bool showPlay = false;
  int volumePercent = -1;
};

// Returns true if the body was repainted and its artwork needs refreshing.
bool drawPlaybackDisplay(TFT_eSPI& screen, const PlaybackDisplayData& data, uint32_t now, bool redraw);
