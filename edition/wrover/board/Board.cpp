#include "Board.h"
#include "Controls.h"
#include "MuseVolume.h"
#include <atomic>
#include <cstring>
#include <Arduino.h>
#if !MUSE_WROVER_PROTO
#include <Wire.h>
#include "esp32-hal-rmt.h"
#endif
#if MUSE_WROVER_LUXE
#include <mutex>
#ifdef ESP_PLATFORM
#include "esp_flash.h"
#endif
#elif MUSE_WROVER_MNCAST
#include "MuseRemote.h"
#include "Screen.h"
#include "MnUpdateScreen.h"
#include "MnSpectrum.h"
#include "soc/gpio_struct.h"
#endif

namespace Board {
namespace {
bool ready;
#if !MUSE_WROVER_PROTO
bool busReady;
#endif
std::atomic<bool> playing{false};
std::atomic<bool> startQuiet{true};

// Q30 allows a positive unity multiplier and the full signed input range.
// Generate the B64 half-dB curve in flash without running pow() in the mixer.
constexpr int32_t unity = 1 << 30;
struct GainTable {
  int32_t value[MuseVolume::maximum + 1]{};
  constexpr GainTable() {
    for (int level = 1; level <= MuseVolume::maximum; ++level) {
      double scale = unity;
      for (int i = 0; i < MuseVolume::halfDbFromMax(level); ++i)
        scale *= 0.9440608762859234;  // 10^(-0.5/20)
      value[level] = int32_t(scale + 0.5);
    }
  }
};
constexpr GainTable gainTable{};

#if !MUSE_WROVER_PROTO
bool send(uint8_t address, uint8_t prefix, const uint8_t* bytes, size_t count) {
  Wire.beginTransmission(address);
  const bool wrote = Wire.write(prefix) == 1 && Wire.write(bytes, count) == count;
  return Wire.endTransmission() == 0 && wrote;
}
#endif

#if MUSE_WROVER_LUXE
std::mutex codecLock;
uint8_t speed;
Button buttons[3];
constexpr int keys[] = {MINUS, PLUS, PLAY};
bool plugged;
uint32_t flashBytes;
std::atomic<unsigned> presses[3]{};
bool hasJackSense() { return flashBytes == 4194304; }
uint32_t lastPlugged, sampled;
int voltage = -1;

void serviceBattery(uint32_t now) {
  // Muse-sdkconfig.defaults: 12-bit ADC1 channel 5, attenuation 3, 7 V
  // full scale *including* the divider. This is a status estimate only.
  sampled = now;
  const int raw = analogRead(BATTERY);
  const int mv = (raw * 7000 + 2047) / 4095;
  voltage = mv < 2000 || mv > 4600 ? -1 : mv;
  // Only serviceLight writes GPIO22. A battery sample must never replace a source colour.
}
#elif MUSE_WROVER_PROTO
Button click;
#else
Button click;
std::atomic<bool> browsing{false}, oledReady{false};
bool remoteReady;
uint8_t shadow[8][128];
Quadrature rotary;
portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
int pending;

uint8_t IRAM_ATTR readKnob() {
  // The legacy MnCast logical B (GPIO19) changes first for volume up.
  return ((GPIO.in >> KNOB_B) & 1u) * 2u + ((GPIO.in1.val >> (KNOB_A - 32)) & 1u);
}
void IRAM_ATTR edge() {
  portENTER_CRITICAL_ISR(&lock);
  int next = pending + rotary.step(readKnob());
  if (next >= -16 && next <= 16) pending = next;
  portEXIT_CRITICAL_ISR(&lock);
}

bool startScreen() {
  // SH1106, 128 columns in 132 pixels of RAM, HFlip + VFlip.
  static const uint8_t config[] = {
    0xae,0xad,0x8b,0xda,0x10,0xa8,63,0xd3,0,0x40,0x81,0x7f,0xa1,0xc8,
    0xa6,0xd5,0x80,0xa4,0xaf
  };
  memset(shadow, 0xff, sizeof shadow);
  return send(OLED, 0, config, sizeof config);
}

Action remote(uint32_t now) {
  using MuseRemote::Key;
  static MuseRemote::Decoder decoder;
  static rmt_data_t words[48];
  static size_t count;
  static bool armed;
  if (!remoteReady) return Action::None;
  auto event = decoder.poll(now);
  if (armed && rmtReceiveCompleted(IR)) {
    armed = false;
    uint32_t raw = MuseRemote::nec(words, count);
    if (raw) {
      // The Squeezebox and Muse remotes reuse several NEC command bytes.
      // Match the complete Squeezebox address first.
      Key mapped = Key::None;
      if ((raw >> 16) == 0x7689) {
        switch (raw & 0xffff) {
          case 0x00ff: mapped = Key::Quieter; break;
          case 0x807f: mapped = Key::Louder; break;
          case 0xc03f: mapped = Key::Left; break;
          case 0xa05f: mapped = Key::Right; break;
          case 0x20df: return playing ? Action::Toggle : Action::None;
          case 0x10ef: return playing ? Action::None : Action::Toggle;
          default: return Action::None;
        }
      }
      event = decoder.frame(now, raw, raw == MuseRemote::repeatCode, mapped);
    }
  }
  if (!armed) {
    count = RMT_SYMBOLS_OF(words);
    armed = rmtReadAsync(IR, words, &count);
  }
  switch (event.key) {
    case Key::Louder: return Action::VolUp;
    case Key::Quieter: return Action::VolDown;
    case Key::Up: case Key::Left: return Action::Previous;
    case Key::Down: case Key::Right: return Action::Next;
    case Key::Ok: case Key::Mute: return Action::Toggle;
    case Key::Home: return Action::Preset1;
    case Key::Favorite: return Action::Preset2;
    case Key::Back: return Action::Preset3;
    default: return Action::None;
  }
}
#endif
}  // namespace

void begin() {
#if MUSE_WROVER_LUXE || MUSE_WROVER_PROTO
  pinMode(ENABLE, OUTPUT);
  digitalWrite(ENABLE, LOW);
#else
  // U5.9 goes to the expansion header U6.10. PCM5102A XSMT is wired
  // directly to 3.3VDAC. Never drive this net as a DAC mute signal.
  pinMode(BAT_MONITOR, INPUT);
#endif
#if !MUSE_WROVER_PROTO
  busReady = Wire.begin(SDA_PIN, SCL_PIN, MUSE_WROVER_LUXE ? 100000 : 800000);
  Wire.setTimeOut(15);
#endif
#if MUSE_WROVER_LUXE
  // Check physical capacity because both boards use a 4 MiB image header.
  // Leave GPIO34 (SD detect on V2.5) and GPIO27 (analogue path) alone
  // on larger or unidentified boards.
#ifdef ESP_PLATFORM
  if (esp_flash_get_physical_size(nullptr, &flashBytes) != ESP_OK) flashBytes = 0;
#elif defined(LUXE_TEST_FLASH_BYTES)
  flashBytes = LUXE_TEST_FLASH_BYTES;
#else
  flashBytes = 4194304;
#endif
  if (hasJackSense()) pinMode(JACK, INPUT);
  plugged = hasJackSense() && digitalRead(JACK) == LOW;
  lastPlugged = millis();
  for (unsigned i = 0; i < 3; ++i) {
    pinMode(keys[i], INPUT_PULLUP);
    buttons[i].begin(!digitalRead(keys[i]));
  }
  analogReadResolution(12);
  (void)analogRead(BATTERY);  // Arduino attaches ADC1 before per-pin configuration.
  analogSetPinAttenuation(BATTERY, ADC_11db);
  serviceBattery(millis());
#elif MUSE_WROVER_PROTO
  pinMode(CLICK, INPUT_PULLUP);
  click.begin(!digitalRead(CLICK));
#else
  pinMode(KNOB_A, INPUT_PULLUP);
  pinMode(KNOB_B, INPUT_PULLUP);
  pinMode(CLICK, INPUT_PULLUP);
  click.begin(!digitalRead(CLICK));
  rotary.last = readKnob();
  attachInterrupt(KNOB_A, edge, CHANGE);
  attachInterrupt(KNOB_B, edge, CHANGE);
  remoteReady = rmtInit(IR, RMT_RX_MODE, RMT_MEM_NUM_BLOCKS_1, 1000000) &&
                rmtSetRxMaxThreshold(IR, 12000);
  oledReady = busReady && startScreen();
#endif
}

bool startCodec(int wireBits) {
#if MUSE_WROVER_LUXE
  std::lock_guard<std::mutex> guard(codecLock);
#endif
  setPlaying(false);
  ready = false;
  if (wireBits != 16 && wireBits != 32) return false;
#if MUSE_WROVER_LUXE
  if (!busReady) return false;
  // Luxe ES8388 I2S output sequence from Muse-sdkconfig.defaults. Keep
  // LOUT1/ROUT1 stereo. With B64 32-bit slots read the top 24 bits.
  const uint8_t init[][2] = {
    {0,128},{0,0},{25,4},{1,80},{2,0},{8,0},{4,192},{0,18},{1,0},
    {23,uint8_t(wireBits == 32 ? 0x00 : 0x18)},{13,2},{24,2},{38,9},{39,144},
    {42,144},{43,128},{45,128},{27,0},{26,0},{2,240},{2,0},{29,28},
    {4,48},{46,30},{47,30},{25,0}
  };
  for (const auto& reg : init)
    if (!send(CODEC, reg[0], reg + 1, 1)) return false;
  speed = 0x02;
#endif
  ready = true;  // Proto and MnCast need no codec register writes.
  return true;
}

void codecSpeed(uint32_t rate) {
#if MUSE_WROVER_LUXE
  // B64 uses MCLK = 256 * Fs, with SameFs set in the ES8388.
  std::lock_guard<std::mutex> guard(codecLock);
  const uint8_t target = rate > 50000 ? 0x22 : 0x02;
  if (!ready || speed == target) return;
  const bool adc = send(CODEC, 13, &target, 1);
  const bool dac = send(CODEC, 24, &target, 1);
  speed = adc && dac ? target : 0;  // Retry both registers after any partial write.
#endif
}

bool isReady() { return ready; }
bool hasDisplay() {
#if !MUSE_WROVER_MNCAST
  return false;
#else
  return oledReady;
#endif
}
int batteryMv() {
#if MUSE_WROVER_LUXE
  return voltage;
#else
  return -1;
#endif
}
#if MUSE_WROVER_LUXE
uint32_t physicalFlash() { return flashBytes; }
unsigned keyCount(unsigned index) { return index < 3 ? presses[index].load() : 0; }
#endif
bool headphones() {
#if MUSE_WROVER_LUXE
  return plugged;
#else
  return false;
#endif
}
void setPlaying(bool audible) {
  if (!ready || !audible) startQuiet.store(true, std::memory_order_relaxed);
  playing.store(ready && audible, std::memory_order_release);
#if MUSE_WROVER_LUXE || MUSE_WROVER_PROTO
  digitalWrite(ENABLE, ready && audible && !headphones() ? HIGH : LOW);
#endif
}

void outputGain(uint8_t level, int32_t* pcm, size_t frames) {
  // The current audio owner is the only writer of this ramp. A mute clears
  // the entire block, including the first sample after a full-level stream.
  static int32_t current, target, step;
  static unsigned remaining;
  if (!frames || !pcm) return;
  if (!level || level > MuseVolume::maximum || !playing.load(std::memory_order_acquire)) {
    current = target = step = 0;
    remaining = 0;
    memset(pcm, 0, frames * 2 * sizeof(*pcm));
    return;
  }
  // A stopped source may deliver no blocks while muted. Discard its gain
  // before the next start even when the new source chose the same level.
  if (startQuiet.load(std::memory_order_relaxed) && startQuiet.exchange(false)) {
    current = target = 0;
  }
  if (target != gainTable.value[level]) {
    target = gainTable.value[level];
    remaining = 256;
    step = (target - current) / 256;
  }
  for (size_t i = 0; i < frames; ++i, pcm += 2) {
    if (remaining) current = --remaining ? current + step : target;
    else if (current == unity) return;
    pcm[0] = int32_t((int64_t(pcm[0]) * current + unity / 2) >> 30);
    pcm[1] = int32_t((int64_t(pcm[1]) * current + unity / 2) >> 30);
  }
}

#ifdef MNCAST_VOICE
static bool ptt=false;
static std::atomic<bool> pressed{false};
static bool simulatedPress=false;
static uint32_t pressStart=0;
void pttMode(bool enabled,bool simulate) {
  simulatedPress=enabled && simulate;
  pressStart=millis();
  pressed=false;
  ptt=enabled;
  click.begin(!digitalRead(CLICK));
}
bool talking() { return pressed; }
#endif
Action poll() {
  const uint32_t now = millis();
#if MUSE_WROVER_LUXE
  if (now - sampled >= 10000) serviceBattery(now);
  // Mute the speaker on insertion immediately. Debounce only its return.
  const bool low = hasJackSense() && !digitalRead(JACK);
  if (low) lastPlugged = now;
  const bool inserted = low || (plugged && now - lastPlugged < 150);
  if (inserted != plugged) { plugged = inserted; setPlaying(playing.load()); }
  constexpr Action shortKeys[] = {Action::VolDown, Action::VolUp, Action::Toggle};
  constexpr Action longKeys[] = {Action::Previous, Action::Next, Action::Power};
  for (unsigned i = 0; i < 3; ++i) {
    Action key = buttons[i].update(!digitalRead(keys[i]), now, shortKeys[i], longKeys[i]);
    if (key != Action::None) { ++presses[i]; return key; }
  }
  return Action::None;
#elif MUSE_WROVER_PROTO
  return click.update(!digitalRead(CLICK), now, Action::Toggle, Action::Next);
#else
  // Capture the screen on the physical down edge. IR play/mute, a press
  // spanning a screen change and a simulated PTT are never OTA consent.
  static uint32_t downOn=0;
  const uint32_t shown=MnUpdate::painted.load();
  const uint32_t prompt=MnUpdate::interactive(shown) && shown==MnUpdate::requested.load()?shown:0;
  const bool physical=!digitalRead(CLICK);
  if(!click.sample && physical) downOn=prompt;
#ifdef MNCAST_VOICE
  if (ptt) {
    downOn=0;
    const uint32_t elapsed=now-pressStart;
    if(elapsed>=5500) simulatedPress=false;
    const bool down=physical || (simulatedPress && elapsed>=500);
    click.update(down, now, Action::None, Action::None);
    pressed=down && click.stable && (!click.handled || pressed);
  }
  Action key = ptt ? Action::None : click.update(physical, now, Action::Toggle, Action::Power);
#else
  Action key = click.update(physical, now, Action::Toggle, Action::Power);
#endif
  if(key!=Action::None && (downOn || prompt)) {
    if(!prompt || downOn!=prompt) return Action::None;
    return key==Action::Toggle?Action::UpdateClick:Action::UpdateLater;
  }
  if (key == Action::Toggle) return key;
  if (key == Action::Power) browsing = !browsing;
  portENTER_CRITICAL(&lock);
  const int n = (pending > 0) - (pending < 0);
  pending -= n;
  portEXIT_CRITICAL(&lock);
  if (n) {
    if(prompt) return Action::UpdateLater;
    if (browsing) return n > 0 ? Action::Next : Action::Previous;
    return n > 0 ? Action::VolUp : Action::VolDown;
  }
  return remote(now);
#endif
}

#if MUSE_WROVER_MNCAST
static Spectrum spectrum;
static std::atomic<uint32_t> drawn{}, peak{}, analyzed{};
uint32_t spectrumAnalyzed() {return analyzed.load();}
uint32_t spectrumFrames() {return drawn.load();}
uint32_t spectrumPeak() {return peak.load();}
void spectrumFeed(unsigned source,unsigned rate,const int32_t* pcm,size_t count) {
  spectrum.feed(source,rate,pcm,count);
}
#endif
void display(const char* source, const char* station, const char* title,
             int volume, bool active, const char* artist) {
#if MUSE_WROVER_MNCAST
  if(!oledReady) return;
  const uint32_t now = millis();
  Screen::Content card{};
  card.volume = volume > 100 ? 100 : volume < 0 ? 0 : volume;
  card.playing = active;
  card.browsing = browsing;
  Screen::label(card.source, 15, source);
  Screen::label(card.station, 21, station);
  Screen::label(card.title, 42, title);
  const bool music=artist && !card.browsing;
  const uint32_t request=MnUpdate::requested.load();
  const uint32_t update=artist || !MnUpdate::interactive(request)?request:0;
  if(MnUpdate::painted.load()!=update) MnUpdate::painted.store(0);
  if(spectrum.tick(music && active && volume>0)) ++analyzed;
  if(music) {
    static Screen::Scroll scroll;
    card.playback(title,artist,now,scroll,spectrum.level,spectrum.cap);
  }
  bool changed=false;
  for (unsigned page = 0; page < 8; ++page) {
    uint8_t line[128];
    if(update && (page==0 || MnUpdate::view(update)!=MnUpdate::Notice))
      Screen::updateRow(line,page,update);
    else card.row(page, line);
    if (!memcmp(line, shadow[page], 128)) continue;
    const uint8_t pos[] = {uint8_t(0xb0 | page), 0x10, 0x02};
    if (!send(OLED, 0x00, pos, sizeof pos) || !send(OLED, 0x40, line, 64) ||
        !send(OLED, 0x40, line + 64, 64)) {
      oledReady = false;
      MnUpdate::painted.store(0);
      return;
    }
    memcpy(shadow[page], line, 128);
    if(page>=4) changed=true;
  }
  MnUpdate::painted.store(update);
  if(music && changed) {
    unsigned best=0;
    for(unsigned i=1;i<Spectrum::Bands;++i)
      if(spectrum.level[i]>spectrum.level[best]) best=i;
    peak=spectrum.level[best]?best+1:0;
    ++drawn;
  }
#endif
}
}  // namespace Board
