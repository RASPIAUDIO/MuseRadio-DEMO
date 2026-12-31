#include "PlaybackDisplay.h"
#include "MuseGraphics.h"
#include "MuseText.h"
#include "UiTheme.h"
#include "MuseTransition.h"
#include "MuseVu.h"

#include <Audio.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <new>
#include "esp_heap_caps.h"
#if ENABLE_MUSE_LMS && defined(ESP_PLATFORM)
#include "lms_budget.h"
#endif

namespace {
constexpr int X = PlaybackLayout::left;
constexpr int SPECTRUM_Y = PlaybackLayout::spectrumY;
constexpr int SPECTRUM_UP = PlaybackLayout::spectrumH * 3 / 5;   // bars above the centre line
constexpr int SPECTRUM_DOWN = PlaybackLayout::spectrumH - SPECTRUM_UP;   // their reflection
constexpr int SPECTRUM_PITCH = 4;
constexpr int SPECTRUM_BARS = PlaybackLayout::column / SPECTRUM_PITCH;
constexpr int DIAG_Y = PLAYBACK_ART_Y + 2;
constexpr size_t BAND_COUNT = 8;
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

#if !MUSE_LVGL
void drawLogo(TFT_eSPI& screen, AudioMode mode, const char* badge) {
  if (mode==AudioMode::Radio && badge) {
    // A station card is intentionally distinct from an album or a programme image.
    const bool fip=!strcmp(badge,"FIP");
    const uint16_t color=fip ? 0xD850 : 0xA804;
    const int x=PLAYBACK_ART_X, y=PLAYBACK_ART_Y, mid=x+PLAYBACK_ART_SIZE/2;
    screen.fillRect(x,y,PLAYBACK_ART_SIZE,PLAYBACK_ART_SIZE,TFT_BLACK);
    screen.fillRoundRect(x,y,PLAYBACK_ART_SIZE,PLAYBACK_ART_SIZE,8,color);
    static constexpr int heights[]={6,14,10,26,18,42,30,12,24,16,8,14,6};
    for (int i=0;i<13;++i)
      screen.fillRoundRect(mid-50+i*8,y+50-heights[i]/2,4,heights[i],2,TFT_WHITE);
    screen.setTextColor(TFT_WHITE,color);
    screen.setTextDatum(MC_DATUM);
    screen.drawString(badge,mid,y+101,fip ? 4 : 2);
    return;
  }
  screen.fillRoundRect(PLAYBACK_ART_X, PLAYBACK_ART_Y, PLAYBACK_ART_SIZE, PLAYBACK_ART_SIZE, 6, 0x10A3);
  screen.drawRoundRect(PLAYBACK_ART_X, PLAYBACK_ART_Y, PLAYBACK_ART_SIZE, PLAYBACK_ART_SIZE, 6, uiAccent());
  for (int i = 0; i < 5; ++i) {
    const int height = 8 + (2 - abs(i - 2)) * 6;
    screen.fillRoundRect(PLAYBACK_ART_X + PLAYBACK_ART_SIZE / 2 - 18 + i * 8, PLAYBACK_ART_Y + PLAYBACK_ART_SIZE / 2 - 12 - height / 2, 4, height, 2, uiAccent());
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

// Each line is drawn over its old text with a padded background, so the
// values update in place without clearing the area first (no flicker).
void drawDiagnostics(TFT_eSPI& screen, const PlaybackDisplayData& data) {
  screen.setTextDatum(TL_DATUM);
  screen.setTextColor(uiAccent(), TFT_BLACK);
  screen.setTextPadding(0);
  screen.drawString("Audio diagnostics", X, DIAG_Y, 4);
  screen.setTextColor(TFT_WHITE, TFT_BLACK);
  screen.setTextPadding(320 - 8 - X);
  char line[64];
  snprintf(line, sizeof(line), "%s  /  %s", label(data.mode), data.codec ? data.codec : "--");
  screen.drawString(line, X, DIAG_Y + 26, 2);
  char input[16], output[16];
  formatRate(input, sizeof(input), data.output.inputRate);
  formatRate(output, sizeof(output), data.output.outputRate);
  snprintf(line, sizeof(line), "Input %s  /  I2S %s", input, output);
  screen.drawString(line, X, DIAG_Y + 41, 2);
  snprintf(line, sizeof(line), "Sync %s  /  I2S short writes %lu", data.sync ? data.sync : "--", (unsigned long)data.output.shortWrites);
  screen.drawString(line, X, DIAG_Y + 56, 2);
  if (data.bufferLabel) {
    snprintf(line, sizeof(line), "%s %lu", data.bufferLabel, (unsigned long)data.bufferEvents);
    screen.drawString(line, X, DIAG_Y + 71, 2);
  }
#if ENABLE_MUSE_LMS && defined(ESP_PLATFORM)
  multi_heap_info_t heap{};
  heap_caps_get_info(&heap,MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  snprintf(line,sizeof(line),"RAM %u KiB free / %u KiB min", unsigned(heap.total_free_bytes/1024),
           unsigned(heap.minimum_free_bytes/1024));
  screen.drawString(line,X,DIAG_Y+87,2);
  snprintf(line,sizeof(line),"Largest %u KiB / %u%% outside",unsigned(heap.largest_free_block/1024),
           muse_outside_largest(heap.total_free_bytes,heap.largest_free_block));
  screen.drawString(line,X,DIAG_Y+103,2);
  snprintf(line,sizeof(line),"PSRAM %u KiB free",unsigned(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)/1024));
  screen.drawString(line,X,DIAG_Y+119,2);
#endif
  screen.setTextPadding(0);
}

// Each row owns its scroll offset. A track change must not restart the station name.
template<int Font, int Y, int Width, uint16_t Color>
void drawTextRow(TFT_eSPI& screen, const char* text, uint32_t elapsed, bool redraw) {
  static int lastOffset = -1;
  static TFT_eSprite sprite(&screen);
  if (!sprite.created()) {
    sprite.setColorDepth(16);
    if (!sprite.createSprite(Width, Font == 4 ? 24 : 18)) return;
    redraw = true;
  }
  MuseText::Line<192> line(text);
  const int width = sprite.textWidth(line.base, Font);
  const int cycle = width + 32;
  const int offset = width <= Width || elapsed < 900 ? 0 : ((elapsed - 900) / 36) % cycle;
  if (!redraw && offset == lastOffset) return;
  lastOffset = offset;
  sprite.fillSprite(TFT_BLACK);
  sprite.setTextColor(Color, TFT_BLACK);
  sprite.setTextDatum(TL_DATUM);
  line.draw(sprite, -offset, Font==4 ? 1 : 2, Font, Color, TFT_BLACK);
  if (offset > 0) line.draw(sprite, cycle - offset, Font==4 ? 1 : 2, Font, Color, TFT_BLACK);
  sprite.pushSprite(X,Y);
}

// The volume bar temporarily covers the transport symbol and the clock.
// Returns true when it cleared the row, so the clock must be drawn again.
bool drawControls(TFT_eSPI& screen, const PlaybackDisplayData& data, bool redraw) {
  using namespace PlaybackLayout;
  static int last = -3;
  const bool showPlay = data.transport != PlaybackTransport::Normal;
  const int state = data.volumePercent >= 0 ? std::min(data.volumePercent, 100) :
                    (showPlay ? -2 : -1);
  if (!redraw && state == last) return false;
  const bool cleared = redraw || (state < 0) != (last < 0);
  if (cleared)
    screen.fillRect(left, buttonY-radius, column, radius*2+1, TFT_BLACK);
  else if (state < 0)
    screen.fillCircle(buttonX, buttonY, radius, TFT_BLACK);
  if (state >= 0) {
    if (redraw || last < 0)
      screen.fillRoundRect(left, volumeTop, column, volumeHeight, 9, TFT_WHITE);
    const int width = column - 18;
    const int fill = width * state / 100;
    if (fill) screen.fillRect(left+9, volumeTop+2, fill, volumeHeight-4, uiAccent());
    if (fill < width) screen.fillRect(left+9+fill, volumeTop+2, width-fill, volumeHeight-4, TFT_WHITE);
  } else {
    screen.fillCircle(buttonX, buttonY, radius, TFT_WHITE);
    if (showPlay) {
      screen.fillTriangle(buttonX-4,buttonY-8,buttonX-4,buttonY+8,buttonX+9,buttonY,TFT_BLACK);
    } else {
      for (int dx : {-6, 2}) screen.fillRoundRect(buttonX+dx, buttonY-8, 5, 16, 1, TFT_BLACK);
    }
  }
  last = state;
  return cleared;
}

#endif
#if MUSE_LVGL
void spectrum(const PlaybackDisplayData& data, uint8_t (&heights)[BAND_COUNT]) {
#else
void drawSpectrum(TFT_eSPI& screen, const PlaybackDisplayData& data, bool redraw) {
  static bool vuShown=false;
  if (MuseMix::analog) {
    static TFT_eSprite panel(&screen);
    static float position=0;
    if (panel.created() || panel.createSprite(PlaybackLayout::column,PlaybackLayout::spectrumH)) {
      float level=0;
      const bool ready=data.output.receivingPcm && audioPlaybackReadVu(data.mode,level);
      if (ready || !data.output.receivingPcm || !vuShown || redraw) {
        if (redraw || !vuShown || !data.output.receivingPcm) position=0;
        position+=(level-position)*(level>position?0.72f:0.33f);
        drawMonoVu(panel,position);
        panel.pushSprite(X,SPECTRUM_Y);
      }
      vuShown=true;
      return;
    }
  }
  if(vuShown) {
    screen.fillRect(X,SPECTRUM_Y,PlaybackLayout::column,PlaybackLayout::spectrumH,TFT_BLACK);
    redraw=true;
    vuShown=false;
  }
  static uint8_t heights[BAND_COUNT] = {};
#endif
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
#if MUSE_LVGL
      MusePanel::sampled();
      // Decay in wall time, independent of display refresh rate.
      static uint32_t lastFall;
      const uint32_t at = millis(), elapsed = at - lastFall;
      const unsigned fall = std::min(31U, unsigned(elapsed / 50));
      lastFall = at - elapsed % 50;
#else
      constexpr unsigned fall = 4;
#endif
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
        const uint8_t level = static_cast<uint8_t>(std::clamp((db + 65.0f) / 60.0f, 0.0f, 1.0f) * SPECTRUM_UP);
        heights[bandIndex] = std::max(level, uint8_t(heights[bandIndex] > fall ? heights[bandIndex] - fall : 0));
      }
    }
  }

#if !MUSE_LVGL
  // Thin bars spread over the bands, mirrored below a centre line.
  static uint8_t previous[SPECTRUM_BARS] = {};
  constexpr int centre = SPECTRUM_Y + SPECTRUM_UP;
  for (int i = 0; i < SPECTRUM_BARS; ++i) {
    const int fixed = i * (BAND_COUNT - 1) * 256 / (SPECTRUM_BARS - 1);
    const int band = fixed >> 8, part = fixed & 255;
    const int next = std::min<int>(band + 1, BAND_COUNT - 1);
    const int height = std::max(1, (heights[band] * (256 - part) + heights[next] * part) >> 8);
    if (!redraw && previous[i] == height) continue;
    const int barX = X + i * SPECTRUM_PITCH;
    const int mirror = std::max(1, height * SPECTRUM_DOWN / SPECTRUM_UP * 2 / 3);
    screen.fillRect(barX, SPECTRUM_Y, 2, SPECTRUM_UP - height, TFT_BLACK);
    screen.fillRect(barX, centre - height, 2, height, uiAccent());
    screen.fillRect(barX, centre, 2, mirror, uiAccentDark());
    screen.fillRect(barX, centre + mirror, 2, SPECTRUM_DOWN - mirror, TFT_BLACK);
    previous[i] = height;
  }
#endif
}
}

const char* playbackSourceLabel(AudioMode source) { return label(source); }

bool drawPlaybackDisplay(TFT_eSPI& screen, const PlaybackDisplayData& data, uint32_t now, bool redraw) {
#if MUSE_LVGL
  static auto previous=AudioMode::Count;
  static bool covered,diag,analog;
  static const char *badge;
  static uint32_t last;
  static int volume=-1;
  const bool full=redraw||previous!=data.mode||diag!=data.diagnostics||analog!=MuseMix::analog;
  const bool art=full||covered!=data.hasCover||badge!=data.stationBadge;
  const bool fast = !data.diagnostics && !MuseMix::analog && data.output.receivingPcm;
  if(!fast&&!art&&volume==data.volumePercent&&now-last<(data.diagnostics?750U:90U))return false;
  last=now;volume=data.volumePercent;previous=data.mode;diag=data.diagnostics;
  covered=data.hasCover;badge=data.stationBadge;analog=MuseMix::analog;
  static uint8_t levels[BAND_COUNT]{};
  static float position=0;
  if(full) {position=0;std::fill_n(levels,BAND_COUNT,0);}
  if(!diag&&analog){
    float level=0;
    if(!data.output.receivingPcm||audioPlaybackReadVu(data.mode,level))
      position+=(level-position)*(level>position?0.72f:0.33f);
  } else if(!diag) spectrum(data,levels);
  MusePanel::playback(data,now,full,art,levels,SPECTRUM_UP,analog?position:-1.f);
  return art&&!diag;
#else
  static uint32_t textChangedAt = 0;
  static uint32_t diagnosticsAt = 0;
  static char lastTitle[192];
  static char lastSubtitle[292];
  static uint32_t subtitleAt = 0;
  static AudioMode previousMode = AudioMode::Radio;
  static bool previousDiagnostics = false;
  static bool previousCover = false;
  static const char* previousBadge = nullptr;
  static char previousTime[24];
  const bool titleChanged = strcmp(lastTitle, data.title) != 0;
  const bool layoutChanged = redraw || data.mode != previousMode || data.diagnostics != previousDiagnostics;
  // Artwork arriving (or the source icon coming back) changes only its square.
  const bool coverChanged = data.hasCover != previousCover || data.stationBadge != previousBadge;
  const bool subtitleChanged = strcmp(lastSubtitle, data.subtitle) != 0;
  bool repainted = false;

  using namespace PlaybackLayout;
  if (layoutChanged) {
    screen.setRotation(1);
    screen.fillRect(0, STATUS_BAR_H, 320, BODY_BOTTOM - STATUS_BAR_H, TFT_BLACK);
    previousTime[0] = 0;
  }
  if (data.diagnostics) {
    if (layoutChanged || now - diagnosticsAt >= 750) {
      drawDiagnostics(screen, data);
      diagnosticsAt = now;
    }
  } else {
    if (layoutChanged || coverChanged) {
      if (!data.hasCover) drawLogo(screen, data.mode, data.stationBadge);
      repainted = true;
    }
    if (titleChanged || layoutChanged) {
      snprintf(lastTitle, sizeof(lastTitle), "%s", data.title);
      textChangedAt = now;
    }
    if (layoutChanged || subtitleChanged) {
      snprintf(lastSubtitle, sizeof(lastSubtitle), "%s", data.subtitle);
      subtitleAt = now;
    }
    // "Artist - Album" goes on two lines of the left column.
    char artist[sizeof(lastSubtitle)];
    snprintf(artist, sizeof(artist), "%s", lastSubtitle);
    char* album = strstr(artist, " - ");
    if (album) { *album = '\0'; album += 3; }
    drawTextRow<4, titleY, titleW, TFT_WHITE>(screen, lastTitle, now - textChangedAt, layoutChanged || titleChanged);
    drawTextRow<2, artistY, column, TFT_SILVER>(screen, artist, now - subtitleAt, layoutChanged || subtitleChanged);
    drawTextRow<2, albumY, column, 0x8410>(screen, album ? album : "", now - subtitleAt, layoutChanged || subtitleChanged);
    drawSpectrum(screen, data, layoutChanged);
    if (drawControls(screen, data, layoutChanged)) previousTime[0] = '\0';
    if (data.volumePercent >= 0) {
      // the volume bar covers the clock
    } else if (!data.hideTime && (data.mode == AudioMode::Sendspin
#if ENABLE_MUSE_LMS
        || data.mode == AudioMode::Lms || data.mode == AudioMode::Radio || data.progressKnown
#endif
    )) {
      char time[sizeof(previousTime)];
      if (data.progressKnown) {
        const unsigned seconds = data.positionMs / 1000, total = data.durationMs / 1000;
        if (total) snprintf(time, sizeof(time), "%02u:%02u / %02u:%02u", seconds / 60, seconds % 60, total / 60, total % 60);
        else snprintf(time, sizeof(time), "%02u:%02u", seconds / 60, seconds % 60);
      } else {
        snprintf(time, sizeof(time), "LIVE");
      }
      if (layoutChanged || strcmp(previousTime, time) != 0) {
        snprintf(previousTime, sizeof(previousTime), "%s", time);
        screen.fillRect(timerX, timerTop, timerWidth, 16, TFT_BLACK);
        screen.setTextDatum(TL_DATUM);
        if (data.progressKnown) {
          screen.setTextColor(TFT_SILVER, TFT_BLACK);
          screen.drawString(time, timerX, timerTop, 2);
        } else {   // a red LIVE tag
          screen.fillRoundRect(timerX, timerTop, 38, 16, 4, 0xB000);
          screen.setTextColor(TFT_WHITE, 0xB000);
          screen.drawString(time, timerX + 6, timerTop, 2);
        }
      }
    } else if (previousTime[0]) {
      screen.fillRect(timerX, timerTop, timerWidth, 16, TFT_BLACK);
      previousTime[0] = '\0';
    }
  }
  previousMode = data.mode;
  previousDiagnostics = data.diagnostics;
  previousCover = data.hasCover;
  previousBadge = data.stationBadge;
  return repainted;
#endif
}
