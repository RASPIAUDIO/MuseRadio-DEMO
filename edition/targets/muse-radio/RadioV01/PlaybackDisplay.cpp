#include "PlaybackDisplay.h"

#include <Audio.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <new>
#include "esp_heap_caps.h"

namespace {
constexpr int X = PlaybackLayout::left;
constexpr int TITLE_Y = 99;
constexpr int TITLE_W = PlaybackLayout::column;
constexpr int TITLE_H = 24;
constexpr int SPECTRUM_Y = 142;
constexpr int SPECTRUM_H = 23;
constexpr size_t BAND_COUNT = 8;
constexpr uint16_t ACCENT = 0x2BFF;
constexpr float BAND_EDGES[] = {100, 220, 450, 900, 1800, 3600, 7200, 12000, 19500};

struct SpectrumWork {
  float bins[2 * AUDIO_SPECTRUM_SAMPLES];
  float window[AUDIO_SPECTRUM_SAMPLES];
};

const char* label(AudioMode source) {
  switch (source) {
    case AudioMode::AirPlay: return "AirPlay";
    case AudioMode::Spotify: return "Spotify Connect";
    case AudioMode::UsbAudio: return "USB Audio";
    case AudioMode::Radio: return "Internet Radio";
    case AudioMode::Sendspin: return "Sendspin";
#if ENABLE_MUSE_LMS
    case AudioMode::Lms: return "Squeezelite";
#endif
    case AudioMode::Count: break;
  }
  return "";
}

void drawLogo(TFT_eSPI& screen, AudioMode mode) {
  screen.fillRoundRect(PLAYBACK_ART_X, PLAYBACK_ART_Y, PLAYBACK_ART_SIZE, PLAYBACK_ART_SIZE, 6, 0x10A3);
  screen.drawRoundRect(PLAYBACK_ART_X, PLAYBACK_ART_Y, PLAYBACK_ART_SIZE, PLAYBACK_ART_SIZE, 6, ACCENT);
  for (int i = 0; i < 5; ++i) {
    const int height = 8 + (2 - abs(i - 2)) * 6;
    screen.fillRoundRect(PLAYBACK_ART_X + PLAYBACK_ART_SIZE / 2 - 18 + i * 8, PLAYBACK_ART_Y + PLAYBACK_ART_SIZE / 2 - 12 - height / 2, 4, height, 2, ACCENT);
  }
  const char* logo = mode == AudioMode::Radio ? "RADIO" :
                     mode == AudioMode::UsbAudio ? "USB" :
                     mode == AudioMode::Spotify ? "SPOTIFY" :
#if ENABLE_MUSE_LMS
                     mode == AudioMode::Lms ? "LMS" :
#endif
                     mode == AudioMode::Sendspin ? "SENDSPIN" : "AIRPLAY";
  screen.setTextColor(TFT_WHITE, 0x10A3);
  screen.setTextDatum(MC_DATUM);
  screen.drawString(logo, PLAYBACK_ART_X + PLAYBACK_ART_SIZE / 2, PLAYBACK_ART_Y + PLAYBACK_ART_SIZE / 2 + 17, 2);
}

void formatRate(char* text, size_t capacity, uint32_t hz) {
  if (!hz) snprintf(text, capacity, "--");
  else if (hz % 1000 == 0) snprintf(text, capacity, "%lu kHz", (unsigned long)(hz / 1000));
  else if (hz % 100 == 0) snprintf(text, capacity, "%lu.%lu kHz", (unsigned long)(hz / 1000), (unsigned long)((hz % 1000) / 100));
  else snprintf(text, capacity, "%lu Hz", (unsigned long)hz);
}

void drawDiagnostics(TFT_eSPI& screen, const PlaybackDisplayData& data) {
  screen.setTextDatum(TL_DATUM);
  screen.setTextColor(ACCENT, TFT_BLACK);
  screen.drawString("Audio diagnostics", X, 78, 4);
  screen.setTextColor(TFT_WHITE, TFT_BLACK);
  char line[64];
  snprintf(line, sizeof(line), "%s  /  %s", label(data.mode), data.codec ? data.codec : "--");
  screen.drawString(line, X, 104, 2);
  char input[16], output[16];
  formatRate(input, sizeof(input), data.output.inputRate);
  formatRate(output, sizeof(output), data.output.outputRate);
  snprintf(line, sizeof(line), "Input %s  /  I2S %s", input, output);
  screen.drawString(line, X, 119, 2);
  snprintf(line, sizeof(line), "Sync %s  /  I2S short writes %lu", data.sync ? data.sync : "--", (unsigned long)data.output.shortWrites);
  screen.drawString(line, X, 134, 2);
  if (data.bufferLabel) {
    snprintf(line, sizeof(line), "%s %lu", data.bufferLabel, (unsigned long)data.bufferEvents);
    screen.drawString(line, X, 149, 2);
  }
}

void drawTitle(TFT_eSPI& screen, const char* title, uint32_t elapsed, bool redraw) {
  static int lastOffset = -1;
  static TFT_eSprite sprite(&screen);
  if (!sprite.created()) {
    sprite.setColorDepth(16);
    if (!sprite.createSprite(TITLE_W, TITLE_H)) return;
  }
  const int width = sprite.textWidth(title, 4);
  const int cycle = width + 32;
  const int offset = width <= TITLE_W || elapsed < 900 ? 0 : ((elapsed - 900) / 36) % cycle;
  if (!redraw && offset == lastOffset) return;
  lastOffset = offset;
  sprite.fillSprite(TFT_BLACK);
  sprite.setTextColor(TFT_WHITE, TFT_BLACK);
  sprite.setTextDatum(TL_DATUM);
  sprite.drawString(title, -offset, 1, 4);
  if (offset > 0) sprite.drawString(title, cycle - offset, 1, 4);
  sprite.pushSprite(X, TITLE_Y);
}

// The volume bar temporarily replaces the transport symbol. The two
// rectangles below are the only pixels either control can invalidate.
void drawControls(TFT_eSPI& screen, const PlaybackDisplayData& data, bool redraw) {
  using namespace PlaybackLayout;
  static int last = -3;
  const int state = data.volumePercent >= 0 ? std::min(data.volumePercent, 100) :
                    (data.showPlay ? -2 : -1);
  if (!redraw && state == last) return;
  if (redraw || state < 0 || last < 0) {
    screen.fillRect(buttonX-radius, buttonY-radius, radius*2+1, radius*2+1, TFT_BLACK);
    screen.fillRect(left, volumeTop, column, volumeHeight, TFT_BLACK);
  }
  if (state >= 0) {
    if (redraw || last < 0)
      screen.fillRoundRect(left, volumeTop, column, volumeHeight, 9, TFT_WHITE);
    const int width = column - 18;
    const int fill = width * state / 100;
    if (fill) screen.fillRect(left+9, volumeTop+2, fill, volumeHeight-4, ACCENT);
    if (fill < width) screen.fillRect(left+9+fill, volumeTop+2, width-fill, volumeHeight-4, TFT_WHITE);
  } else {
    screen.fillCircle(buttonX, buttonY, radius, TFT_WHITE);
    if (data.showPlay) {
      screen.fillTriangle(buttonX-5,buttonY-9,buttonX-5,buttonY+9,buttonX+10,buttonY,TFT_BLACK);
    } else {
      for (int dx : {-7, 3}) screen.fillRoundRect(buttonX+dx, buttonY-9, 5, 18, 1, TFT_BLACK);
    }
  }
  last = state;
}

void drawSpectrum(TFT_eSPI& screen, const PlaybackDisplayData& data, bool redraw) {
  static uint8_t heights[BAND_COUNT] = {};
  static AudioMode lastMode = AudioMode::Radio;
  static auto* work = static_cast<SpectrumWork*>(nullptr);
  if (!work && data.output.receivingPcm) {
    auto* storage = heap_caps_malloc(sizeof(SpectrumWork), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (storage) {
      work = new (storage) SpectrumWork;
      for (size_t i = 0; i < AUDIO_SPECTRUM_SAMPLES; ++i)
        work->window[i] = 0.5f - 0.5f * cosf(6.283185307f * i / (AUDIO_SPECTRUM_SAMPLES - 1));
    }
  }

  if (lastMode != data.mode || !data.output.receivingPcm) std::fill_n(heights, BAND_COUNT, 0);
  lastMode = data.mode;
  const uint32_t rate = work ? audioPlaybackReadSpectrum(data.mode, work->bins) : 0;
  if (rate && data.output.receivingPcm) {
    for (size_t i = 0; i < AUDIO_SPECTRUM_SAMPLES; ++i) work->bins[2 * i] *= work->window[i];
    if (dsps_fft2r_fc32(work->bins, AUDIO_SPECTRUM_SAMPLES) == ESP_OK &&
        dsps_bit_rev_fc32(work->bins, AUDIO_SPECTRUM_SAMPLES) == ESP_OK) {
      float peakPower[BAND_COUNT] = {};
      size_t band = 0;
      for (size_t bin = 1; bin < AUDIO_SPECTRUM_SAMPLES / 2 && band < BAND_COUNT; ++bin) {
        const float hz = float(rate) * bin / AUDIO_SPECTRUM_SAMPLES;
        while (band < BAND_COUNT && hz >= BAND_EDGES[band + 1]) ++band;
        if (band == BAND_COUNT || hz < BAND_EDGES[band]) continue;
        const float real = work->bins[2 * bin];
        const float imaginary = work->bins[2 * bin + 1];
        peakPower[band] = std::max(peakPower[band], real * real + imaginary * imaginary);
      }
      for (size_t bandIndex = 0; bandIndex < BAND_COUNT; ++bandIndex) {
        constexpr float SCALE = 4.0f / AUDIO_SPECTRUM_SAMPLES;
        const float db = 10.0f * log10f(peakPower[bandIndex] * SCALE * SCALE + 1e-8f);
        const uint8_t level = static_cast<uint8_t>(std::clamp((db + 65.0f) / 60.0f, 0.0f, 1.0f) * SPECTRUM_H);
        heights[bandIndex] = std::max(level, uint8_t(heights[bandIndex] > 4 ? heights[bandIndex] - 4 : 0));
      }
    }
  }

  static uint8_t previous[BAND_COUNT] = {};
  for (size_t i = 0; i < BAND_COUNT; ++i) {
    if (!redraw && previous[i] == heights[i]) continue;
    constexpr int gap = 4;
    constexpr int pitch = (TITLE_W + gap) / BAND_COUNT;
    constexpr int barWidth = pitch - gap;
    const int barX = X + i * pitch;
    screen.fillRect(barX, SPECTRUM_Y, barWidth, SPECTRUM_H, TFT_BLACK);
    const int height = heights[i];
    if (height) screen.fillRect(barX, SPECTRUM_Y + SPECTRUM_H - height, barWidth, height, ACCENT);
    previous[i] = height;
  }
}
}

bool drawPlaybackDisplay(TFT_eSPI& screen, const PlaybackDisplayData& data, uint32_t now, bool redraw) {
  static uint32_t textChangedAt = 0;
  static uint32_t diagnosticsAt = 0;
  static char lastTitle[192];
  static char lastSubtitle[96];
  static AudioMode previousMode = AudioMode::Radio;
  static bool previousDiagnostics = false;
  static bool previousCover = false;
  static char previousTime[16];
  const bool titleChanged = strcmp(lastTitle, data.title) != 0;
  const bool layoutChanged = redraw || data.mode != previousMode || data.diagnostics != previousDiagnostics || data.hasCover != previousCover;
  const bool subtitleChanged = strcmp(lastSubtitle, data.subtitle) != 0;
  bool repainted = false;

  if (layoutChanged) {
    screen.setRotation(1);
    screen.fillRect(X, PlaybackLayout::timerTop, PlaybackLayout::timerWidth, 16, TFT_BLACK);
    previousTime[0] = 0;
  }
  if (data.diagnostics) {
    if (layoutChanged || now - diagnosticsAt >= 750) {
      screen.fillRect(8, PLAYBACK_ART_Y, 312, PlaybackLayout::bodyBottom - PLAYBACK_ART_Y, TFT_BLACK);
      if (layoutChanged) screen.fillRect(PLAYBACK_ART_X, PlaybackLayout::bodyBottom, PLAYBACK_ART_SIZE,
                      PLAYBACK_ART_Y + PLAYBACK_ART_SIZE - PlaybackLayout::bodyBottom, TFT_BLACK);
      drawDiagnostics(screen, data);
      diagnosticsAt = now;
    }
  } else {
    if (layoutChanged) {
      screen.fillRect(8, PLAYBACK_ART_Y, 312, PlaybackLayout::bodyBottom - PLAYBACK_ART_Y, TFT_BLACK);
      screen.fillRect(PLAYBACK_ART_X, PlaybackLayout::bodyBottom, PLAYBACK_ART_SIZE,
                      PLAYBACK_ART_Y + PLAYBACK_ART_SIZE - PlaybackLayout::bodyBottom, TFT_BLACK);
      screen.setTextColor(ACCENT, TFT_BLACK);
      screen.setTextDatum(TL_DATUM);
      screen.drawString(label(data.mode), X, 78, 2);
      if (!data.hasCover) drawLogo(screen, data.mode);
      repainted = true;
    }
    if (titleChanged || layoutChanged) {
      snprintf(lastTitle, sizeof(lastTitle), "%s", data.title);
      textChangedAt = now;
    }
    if (layoutChanged || subtitleChanged) {
      snprintf(lastSubtitle, sizeof(lastSubtitle), "%s", data.subtitle);
      screen.fillRect(X, 124, TITLE_W, 18, TFT_BLACK);
      screen.setTextDatum(TL_DATUM);
      screen.setTextColor(TFT_SILVER, TFT_BLACK);
      String subtitle(data.subtitle);
      while (subtitle.length() && screen.textWidth(subtitle, 2) > TITLE_W) {
        size_t end = subtitle.length() - 1;
        while (end && (uint8_t(subtitle[end]) & 0xC0) == 0x80) --end;
        subtitle.remove(end);
      }
      screen.drawString(subtitle, X, 126, 2);
    }
    drawTitle(screen, lastTitle, now - textChangedAt, layoutChanged || titleChanged);
    drawSpectrum(screen, data, layoutChanged);
    if (data.mode == AudioMode::Sendspin
#if ENABLE_MUSE_LMS
        || data.mode == AudioMode::Lms || data.mode == AudioMode::Radio || data.progressKnown
#endif
    ) {
      char time[sizeof(previousTime)];
      if (data.progressKnown) {
        const unsigned seconds = data.positionMs / 1000;
        snprintf(time, sizeof(time), "%02u:%02u", seconds / 60, seconds % 60);
      } else {
        snprintf(time, sizeof(time), "LIVE");
      }
      if (layoutChanged || strcmp(previousTime, time) != 0) {
        snprintf(previousTime, sizeof(previousTime), "%s", time);
        screen.fillRect(X, PlaybackLayout::timerTop, PlaybackLayout::timerWidth, 16, TFT_BLACK);
        screen.setTextColor(TFT_SILVER, TFT_BLACK);
        screen.setTextDatum(TL_DATUM);
        screen.drawString(time, X, PlaybackLayout::timerTop, 2);
      }
    } else if (previousTime[0]) {
      screen.fillRect(X, PlaybackLayout::timerTop, PlaybackLayout::timerWidth, 16, TFT_BLACK);
      previousTime[0] = '\0';
    }
  }
  drawControls(screen, data, layoutChanged);
  previousMode = data.mode;
  previousDiagnostics = data.diagnostics;
  previousCover = data.hasCover;
  return repainted;
}
