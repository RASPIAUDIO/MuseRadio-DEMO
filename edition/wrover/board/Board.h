#pragma once

#include <stddef.h>
#include <stdint.h>
#include "MuseWroverProfile.h"

#if !defined(MUSE_WROVER_LUXE) || !defined(MUSE_WROVER_MNCAST) || !defined(MUSE_WROVER_PROTO) || \
    (MUSE_WROVER_LUXE + MUSE_WROVER_MNCAST + MUSE_WROVER_PROTO != 1)
#error "Choose one WROVER profile: Muse Luxe, Muse Proto or MnCast"
#endif

// Original ESP32-WROVER products only. Do not inherit S3 or S31 pin assignments.
namespace Board {
constexpr int BCLK = 5, LRCLK = 25, DOUT = 26;
#if !MUSE_WROVER_PROTO
constexpr int SDA_PIN = 18, SCL_PIN = 23;
#endif
#if MUSE_WROVER_LUXE
constexpr const char* NAME = "Muse Luxe";
uint32_t physicalFlash();
unsigned keyCount(unsigned index);
#ifdef LUXE_VOICE
bool playHeld();
#endif
// Legacy 4 MB profile. LuxeV2.5 mod onoff routes GPIO34 to the SD slot.
constexpr int DIN = 35, MCLK = 0, ENABLE = 21, JACK = 34, MINUS = 32, PLUS = 19, PLAY = 12;
constexpr int CODEC = 0x10, BATTERY = 33, PIXEL = 22;
#elif MUSE_WROVER_PROTO
constexpr const char* NAME = "Muse Proto";
// MuseProtoFactoryTest leaves GPIO23 gain untouched. No I2C or MCLK.
constexpr int DIN = 35, MCLK = -1, ENABLE = 21, CLICK = 0;
#else
constexpr const char* NAME = "MnCast";
// Preserve the legacy logical knob direction. On the EC11 itself A is
// GPIO19 and B is GPIO32. GPIO33 only reaches the expansion header.
constexpr int DIN = -1, MCLK = -1, BAT_MONITOR = 33, KNOB_A = 32, KNOB_B = 19, CLICK = 0;
constexpr int IR = 21, OLED = 0x3c, SPDIF = 4, PIXEL = 22;
#endif
enum class Action : uint8_t {
  None, VolDown, VolUp, Previous, Next, Toggle, Power, Preset1, Preset2, Preset3, BluetoothPair
};

// On Luxe and Proto, hold ENABLE low until the caller starts audio.
void begin();
bool startCodec(int wireBits = 16);  // Call after starting I2S and, on Luxe, MCLK.
void codecSpeed(uint32_t rate);
bool isReady();
bool hasDisplay();
bool headphones();
int batteryMv();  // Approximate battery voltage on Luxe, -1 if unavailable.
void setPlaying(bool audible);
// Stereo, signed 32-bit I2S slots. Apply once after the outgoing group tap.
void outputGain(uint8_t level, int32_t* pcm, size_t frames);
Action poll();  // Call from loop() even while stopped.
#ifdef MNCAST_VOICE
void pttMode(bool enabled, bool simulate=false);
bool talking();
#endif
void display(const char* source, const char* station, const char* title,
             int volume, bool playing, const char* artist=nullptr);
#if MUSE_WROVER_MNCAST
void spectrumFeed(unsigned source,unsigned rate,const int32_t* pcm,size_t count);
uint32_t spectrumFrames();
uint32_t spectrumPeak();
#endif
}  // namespace Board
