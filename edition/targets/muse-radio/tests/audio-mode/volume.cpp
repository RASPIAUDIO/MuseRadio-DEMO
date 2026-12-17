#include "../../RadioV01/MuseVolume.h"
#include <cassert>
#include "../../network_audio_components/muse_lms/mixer.h"
#include <cstdio>

using namespace MuseVolume;

static int relativeHalfDb(int level) {
  const Gain g = gain(level);
  assert(!g.muted && g.analog >= 3 && g.analog <= 33 && g.attenuation <= 192);
  return 3 * (g.analog - 33) - g.attenuation;
}

// Replicate Lyrion SqueezePlay and its coarse quantization above -30 dB.
static uint32_t audg(int level) {
  if (level <= 0) return 0;
  const double db = level < 25 ? -74.0 + 37.0 * level / 25 : 37.0 * (level - 100) / 75;
  const int step = db >= -30 ? 256 : 1;
  return step * lround(pow(10, db / 20) * 65536 / step);
}

static void testMixer() {
  const auto mute = muse_mixer_split(0, 0, 0);
  assert(!mute.level && !mute.left && !mute.right);
  assert(muse_mixer_split(1, 0, 0).level == 1);
  assert(muse_mixer_split(0xffffffff, 0xffffffff, 128).level == 100);
  for (int level = 1; level <= 100; ++level) {
    const auto peak = audg(level);
    const int old[] = {30, 32, 33, 34, 35, 37, 38, 39, 40, 42, 43, 44, 46};
    const int legacy = level >= 38 && level <= 50 ? old[level - 38] : 0;
    const auto both = muse_mixer_split(peak, peak, legacy);
    assert(abs((int)muse_mixer_split(peak, peak, 0).level - level) <= 1);
    assert(both.level == level && both.left == 65536 && both.right == 65536);
    for (int step = 0; step <= 25; ++step) {
      const auto quiet = peak * step / 25;
      const auto l = muse_mixer_split(quiet, peak, legacy);
      const auto r = muse_mixer_split(peak, quiet, legacy);
      assert(l.level == level && r.level == level);
      assert(l.right == 65536 && r.left == 65536 && l.left == r.right);
      assert(fabs((double)l.left / 65536 - (double)quiet / peak) <= 0.5 / 65536);
    }
  }
}

static void testTakeover() {
  ReceiverLevel remote;
  for (int local = 0; local <= 100; ++local) {
    for (int request = 0; request <= 100; ++request) {
      remote.begin(local);
      const int applied = remote.apply(local, request, false);
      assert(applied == (local < request ? local : request));
      assert(remote.apply(applied, request, false) == applied);
      assert(remote.apply(applied, request, true) == 0);
      assert(remote.apply(0, request, false) == applied);
    }
  }
  remote.begin(48);
  assert(remote.apply(48, 100, false) == 48);
  assert(remote.apply(48, 90, false) == 48);
  assert(remote.apply(48, 47, false) == 47);
  assert(remote.apply(47, 49, false) == 49);
  assert(remote.apply(27, 49, false) == 27); // knob then duplicate
  assert(remote.apply(27, 50, false) == 27);
  assert(remote.apply(27, 25, false) == 25);
  assert(remote.apply(25, 0, true) == 0);
  assert(remote.apply(0, 100, false) == 25);
  remote.begin(75);
  assert(remote.apply(75, 50, false) == 50);
}

int main() {
  testMixer();
  testTakeover();
  puts("PASS: LMS audg, balance, 10201 volume handovers, mute and knob");
  assert(gain(-1).muted && gain(0).muted && fromLegacy(0) == 0);
  assert(relativeHalfDb(1) == -111);
  assert(relativeHalfDb(100) == 0 && relativeHalfDb(101) == 0);
  for (int i = 2; i <= 100; ++i) {
    assert(relativeHalfDb(i) - relativeHalfDb(i - 1) == (i <= 94 ? 1 : 3));
    assert(loudnessPercent(i) >= loudnessPercent(i - 1));
  }
  for (int old = 1; old <= 31; ++old) {
    const int level = fromLegacy(old);
    assert(relativeHalfDb(level) == 3 * (old - 31));
    assert(gain(level).analog == old + 2 && gain(level).attenuation == 0);
    assert(loudnessPercent(level) == old * 100 / 31);
  }
  assert(fromLegacy(1) == 22 && fromLegacy(31) == 100);
  puts("PASS: 100 gains, mute, clamping, 31 legacy levels and loudness");
}
