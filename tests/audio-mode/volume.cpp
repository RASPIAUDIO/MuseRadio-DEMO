#include "../../RadioV01/MuseVolume.h"
#include <cassert>
#include <cstdio>

using namespace MuseVolume;

static int relativeHalfDb(int level) {
  const Gain g = gain(level);
  assert(!g.muted && g.analog >= 3 && g.analog <= 33 && g.attenuation <= 192);
  return 3 * (g.analog - 33) - g.attenuation;
}

int main() {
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
