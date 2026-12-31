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

enum class PlaybackTransport : uint8_t { Normal, Muted, Paused, Stopped };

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
  bool hideTime = false;   // no clock and no LIVE tag (the idle Squeezelite page)
  uint32_t positionMs = 0;
  uint32_t durationMs = 0;   // 0: show the elapsed time alone
  PlaybackTransport transport = PlaybackTransport::Normal;
  uint32_t lmsClips = 0, lmsLimited = 0;
  uint8_t lmsChannels = 0;
  int volumePercent = -1;
  const char* stationBadge = nullptr;  // Static label for direct radio without remote artwork.
};

// "Internet Radio", "Squeezelite", ...: the name shown for a source.
const char* playbackSourceLabel(AudioMode source);

// Returns true if the body was repainted and its artwork needs refreshing.
bool drawPlaybackDisplay(TFT_eSPI& screen, const PlaybackDisplayData& data, uint32_t now, bool redraw);
