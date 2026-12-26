// Register, I/O and timing checks without loading Arduino or touching a board.
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include <algorithm>
#include <cmath>
constexpr int LOW = 0, HIGH = 1, INPUT = 2, OUTPUT = 3, INPUT_PULLUP = 4;
constexpr int ADC_11db = 3, CHANGE = 3, RMT_TX_MODE = 0, RMT_RX_MODE = 1, RMT_MEM_NUM_BLOCKS_1 = 1;
uint32_t clockMs;
int level[40], mode[40], raw = 2340;
void (*handler[40])();
uint32_t millis() { return clockMs; }
void pinMode(int pin, int m) {
  if (MUSE_WROVER_PROTO) assert((pin == 0 && m == INPUT_PULLUP) || (pin == 21 && m == OUTPUT));
  if (!MUSE_WROVER_LUXE && pin == 33) assert(m == INPUT);
  mode[pin] = m;
}
void digitalWrite(int pin, int x) { assert(mode[pin] == OUTPUT); level[pin] = x; }
int digitalRead(int pin) { return level[pin]; }
void analogReadResolution(int bits) { assert(bits == 12); }
void analogSetPinAttenuation(int pin, int value) { assert(pin == 33 && value == 3); }
int analogRead(int pin) { assert(pin == 33); return raw; }
struct { uint32_t in = 1 << 19; struct { uint32_t val = 1; } in1; } GPIO;
#define IRAM_ATTR
using portMUX_TYPE = int;
constexpr int portMUX_INITIALIZER_UNLOCKED = 0;
void portENTER_CRITICAL_ISR(int*) {}
void portEXIT_CRITICAL_ISR(int*) {}
void portENTER_CRITICAL(int*) {}
void portEXIT_CRITICAL(int*) {}
void attachInterrupt(int pin, void (*fn)(), int) { handler[pin] = fn; }
struct rmt_data_t { unsigned duration0, level0, duration1, level1; };
#define RMT_SYMBOLS_OF(x) (sizeof(x)/sizeof(*x))
bool rmtInit(int pin, int type, int, int) { assert(pin == (type ? 21 : 22)); return true; }
bool rmtSetRxMaxThreshold(int pin, int us) { return us == 12000; }
uint32_t grb;
bool rmtWriteAsync(int pin, rmt_data_t* data, size_t count) {
  grb = 0;
  for (size_t i = 0; i < count; ++i) grb = (grb << 1) | (data[i].duration0 == 8);
  return true;
}
rmt_data_t* buffer;
size_t* received;
bool rmtReadAsync(int pin, rmt_data_t* data, size_t* count) {
  buffer = data;
  received = count;
  return true;
}
bool rmtReceiveCompleted(int) { return received && *received == 34; }
struct {
  bool nack = false;
  std::vector<std::vector<uint8_t>> writes;
  bool begin(int sda, int scl, int hz) { assert(!MUSE_WROVER_PROTO); return sda == 18 && scl == 23 && hz > 0; }
  void setTimeOut(int ms) { assert(ms < 32); }
  void beginTransmission(uint8_t addr) {
    assert(addr == (MUSE_WROVER_LUXE ? 0x10 : 0x3c));
    writes.emplace_back();
  }
  size_t write(uint8_t byte) { writes.back().push_back(byte); return 1; }
  size_t write(const uint8_t* bytes, size_t n) {
    writes.back().insert(writes.back().end(), bytes, bytes + n);
    return n;
  }
  int endTransmission() { assert(writes.back().size() <= 128); return nack ? 1 : 0; }
} Wire;

#include "Board.cpp"
#if MUSE_WROVER_LUXE
#include "MnLight.h"
#endif
using namespace Board;
Action tick(unsigned delta) { clockMs += delta; return poll(); }
void push(int pin, Action action, bool hold = false) {
  level[pin] = LOW;
  assert(tick(1) == Action::None);
  level[pin] = HIGH;  // Bounce
  assert(tick(5) == Action::None);
  level[pin] = LOW;
  assert(tick(1) == Action::None && tick(30) == Action::None);
  if (hold) assert(tick(1000) == action && tick(250) == Action::None);
  level[pin] = HIGH;
  assert(tick(1) == Action::None);
  assert(tick(31) == (hold ? Action::None : action));
}

#if MUSE_WROVER_MNCAST
Action turn(bool cw) {
  for (int n : {cw ? 1 : 2, 0, cw ? 2 : 1, 3}) {
    GPIO.in1.val = n & 1;
    GPIO.in = (n >> 1) << 19;
    handler[32]();
  }
  return tick(5);
}
Action handset(uint32_t code) {
  assert(buffer && received);
  *received = 34;
  buffer[0] = {9000, 0, 4500, 1};
  for (int i = 1; i < 33; ++i)
    buffer[i] = {560, 0, (code >> (32 - i)) & 1 ? 1690u : 560u, 1};
  buffer[33] = {560, 0, 0, 1};
  return tick(350);
}
#endif

void assertSilence(uint8_t level) {
  int32_t pcm[8] = {INT32_MIN, INT32_MAX, -1, 1, 14, -24, 238473, 34234};
  outputGain(level, pcm, 4);
  for (auto sample : pcm) assert(sample == 0);
}

void checkGain() {
  int32_t pcm[514];
  auto fullScale = [&]() {
    for (int i = 0; i < 514; i += 2) {
      pcm[i] = INT32_MAX;
      pcm[i + 1] = INT32_MIN;
    }
  };
  fullScale();
  outputGain(100, pcm, 37);
  outputGain(100, pcm + 74, 220);
  assert(pcm[0] > 0 && pcm[0] < INT32_MAX / 200);
  for (int i = 2; i < 512; i += 2) {
    assert(pcm[i] > pcm[i-2] && pcm[i+1] < pcm[i-1]);
  }
  assert(pcm[510] == INT32_MAX && pcm[511] == INT32_MIN);
  assert(pcm[512] == INT32_MAX && pcm[513] == INT32_MIN);
  assertSilence(0);
  for (int level = 1; level <= 100; ++level) {
    fullScale();
    outputGain(level, pcm, 257);
    const double scale = std::pow(10., -MuseVolume::halfDbFromMax(level)/40.);
    assert(std::fabs(pcm[512] - INT32_MAX * scale) < 2);
    assert(std::fabs(pcm[513] - INT32_MIN * scale) < 2);
  }
  fullScale();
  outputGain(1, pcm, 88);
  assert(pcm[0] < INT32_MAX && pcm[174] < pcm[0]);
  assertSilence(0);  // preempt a ramp
  fullScale();
  outputGain(100, pcm, 257);
  setPlaying(false);
  setPlaying(true);  // no intervening samples during a stopped stream
  fullScale();
  outputGain(20, pcm, 257);
  assert(pcm[0] > 0 && pcm[0] < pcm[512] && pcm[512] < INT32_MAX / 100);
  assertSilence(255);
  setPlaying(false);
  assertSilence(100);
  setPlaying(true);
  puts("PASS stereo gain 1..100, split ramp, exact unity, immediate mute");
}

int main() {
  std::fill_n(level, 40, HIGH);
  assertSilence(100);
  begin();
  assert(!isReady());
  assert(!startCodec(12));
#if !MUSE_WROVER_MNCAST
  assert(!level[ENABLE]);
#else
  assert(mode[33] == INPUT);
  level[33] = LOW;  // emulate an external source on U6.10
#endif
  assert(startCodec(32) && isReady());
  assertSilence(100);
  setPlaying(true);
  checkGain();
  assert(tick(1) == Action::None);
  assert(!headphones());
  clockMs = UINT32_MAX - 45;  // Exercise wrapping time during the first press.
#if MUSE_WROVER_LUXE
  assert(level[ENABLE]);
  assert(!hasDisplay() && mode[27] == 0 && mode[34] == (physicalFlash()==4194304 ? INPUT : 0));
  assert(batteryMv() == 4000 && grb == 0);
  assert(MnLight::color(MnLight::Idle,100,0)==0);
  assert(MnLight::color(MnLight::Setup,100,499)==0xff5000);
  assert(MnLight::color(MnLight::Setup,100,500)==0);
  assert(MnLight::color(MnLight::Setup,100,1000)==0xff5000);
  assert(MnLight::color(MnLight::Error,10,0)==0x1a0000);
  assert(MnLight::color(MnLight::Update,10,0)==0);
  assert(MnLight::color(MnLight::Update,10,400)==0x0d0d0d);
  assert(MnLight::color(MnLight::Update,10,800)==0x1a1a1a);
  assert(MnLight::color(MnLight::Update,10,1200)==0x0d0d0d);
  assert(MnLight::color(MnLight::Update,10,1600)==0);
  for(unsigned i=0;i<=MnLight::Update;++i)
    assert(!MnLight::color(MnLight::State(i),0,100));
  assert(MnLight::grb(0x123456)==0x341256);
  assert(Wire.writes[0][1] == 128 && Wire.writes[9][0] == 23 && !Wire.writes[9][1]);
  assert(Wire.writes.back()[0] == 25 && !Wire.writes.back()[1]);
  size_t initial = Wire.writes.size();
  codecSpeed(48000);
  assert(Wire.writes.size() == initial);
  codecSpeed(96000);
  codecSpeed(88200);
  assert(Wire.writes.size() == initial + 2);
  assert(Wire.writes[initial][0] == 13 && Wire.writes[initial][1] == 0x22);
  assert(Wire.writes.back()[0] == 24 && Wire.writes.back()[1] == 0x22);
  Wire.nack = true;
  codecSpeed(44100);
  Wire.nack = false;
  codecSpeed(44100);
  assert(Wire.writes.size() == initial + 6 && Wire.writes.back()[1] == 2);
  push(19, Action::VolUp);
  push(32, Action::VolDown);
  push(12, Action::Toggle);
  push(19, Action::Next, true);
  push(32, Action::Previous, true);
  push(12, Action::Power, true);
  assert(keyCount(0)==2 && keyCount(1)==2 && keyCount(2)==2);
  level[34] = LOW;
  tick(1);
  if (physicalFlash() == 4194304) assert(headphones() && !level[21]);
  else assert(!headphones() && level[21]);
  level[34] = HIGH;
  tick(100);
  if (physicalFlash() == 4194304) assert(headphones() && !level[21]);
  else assert(!headphones() && level[21]);
  tick(55);
  assert(!headphones() && level[21]);
  grb = 0x00001a; // AirPlay indicator, owned by the player.
  raw = 1960;
  tick(10001);
  assert(batteryMv() < 3600 && grb == 0x00001a);
  raw = 2450;
  tick(10001);
  assert(batteryMv() > 4000 && grb == 0x00001a);
  Wire.nack = true;
  assert(!startCodec(32));
  setPlaying(true);
  assertSilence(100);
  assert(!level[21] && !isReady());
  puts("PASS Luxe I2S word size, 48/96/88.2/44.1 kHz speed, NACK retry, jack, keys, battery, LED");
#elif MUSE_WROVER_PROTO
  static_assert(BCLK == 5 && LRCLK == 25 && DOUT == 26 && DIN == 35 && MCLK == -1);
  assert(level[ENABLE] && mode[ENABLE] == OUTPUT && mode[0] == INPUT_PULLUP);
  assert(!hasDisplay() && batteryMv() == -1);
  codecSpeed(48000);
  push(0, Action::Toggle);
  push(0, Action::Next, true);
  setPlaying(false);
  assert(!level[21]);
  setPlaying(true);
  assert(level[21]);
  display("Radio", "FIP", "Live", 36, true);
  assert(Wire.writes.empty() && !grb);
  level[0] = LOW;
  begin();
  assert(!level[21] && tick(1500) == Action::None);
  level[0] = HIGH;
  assert(tick(1) == Action::None && tick(31) == Action::None);
  puts("PASS Proto amp mute/enable, GPIO0 toggle/next, boot strap, no unverified outputs");
#else
  codecSpeed(96000);
  assert(Wire.writes.size() == 1);  // only the display configuration
  assert(hasDisplay() && batteryMv() == -1);
  assert(handler[19] && handler[32]);
  assert(turn(true) == Action::VolUp && turn(false) == Action::VolDown);
  push(0, Action::Toggle);
  push(0, Action::None, true);
  assert(turn(true) == Action::Next && turn(false) == Action::Previous);
  assert(handset(0x7689807f) == Action::VolUp);
  assert(handset(0x768900ff) == Action::VolDown);
  assert(handset(0x123402fd) == Action::VolUp);
  assert(handset(0x123412ed) == Action::VolDown);
  assert(handset(0x123412ee) == Action::None);
  char converted[22];
  Screen::label(converted, 21, "Été à Noël");
  assert(!strcmp(converted, "ETE A NOEL"));
  display("Radio", "FIP", "Live", 36, true);
  assert(Wire.writes.size() == 25 && Wire.writes[0][1] == 0xae);
  for (int p = 0; p < 8; ++p) {
    const auto& cmd = Wire.writes.at(1 + p*3);
    assert(cmd[0] == 0 && cmd[1] == 0xb0 + p && cmd[2] == 0x10 && cmd[3] == 2);
    for (int i = 2; i < 4; ++i) assert(Wire.writes.at(i + p*3).size() == 65);
  }
  tick(200);
  display("Radio", "FIP", "Live", 36, true);
  assert(Wire.writes.size() == 25);
  tick(200);
  display("Radio", "FIP", "Live", 37, true);
  assert(Wire.writes.size() == 31);  // only header and volume changed
  tick(200);
  Wire.nack = true;
  display("LMS", nullptr, "", 99, false);
  assert(!hasDisplay() && isReady() && !level[33]);
  level[33] = HIGH;
  puts("PASS MnCast GPIO33 input-only, encoder, toggle, tuning, NEC, OLED, redraw, OLED NACK");
#endif
  setPlaying(false);
  assertSilence(100);
#if !MUSE_WROVER_MNCAST
  assert(!level[ENABLE]);
#else
  assert(mode[33] == INPUT && level[33]);
#endif
}
