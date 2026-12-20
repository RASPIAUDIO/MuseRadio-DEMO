// g++ -std=c++17 radio_stream_test.cpp -o radio_stream_test && ./radio_stream_test
#include "../../targets/muse-radio/RadioV01/RadioStreamHealth.h"
#include <cassert>
#include <initializer_list>

int main() {
  RadioStreamHealth health;
  // A stale timestamp from a previous station is not a first PCM write.
  health.opened(1000, 789);
  assert(!health.due(1199) && health.due(1200));
  assert(!health.stalled(15999, 789));
  assert(health.stalled(16000, 789));

  uint32_t now = 16000;
  for (auto wait : {1000U, 2000U, 4000U, 8000U, 16000U, 30000U, 30000U}) {
    assert(health.retry(now) == wait);
    assert(health.waiting(now + wait - 1));
    now += wait;
    assert(!health.waiting(now));
    health.opened(now, 789);
  }
  // Short bursts followed by failure keep the backoff. Silence with PCM
  // writes counts as playback, including across millis() rollover.
  assert(!health.stalled(now + 1000, now + 990));
  assert(!health.stalled(now + 3999, now + 990));
  assert(health.stalled(now + 4000, now + 990));
  assert(health.retry(now + 4000) == 30000);
  now = UINT32_MAX - 5000;
  health.opened(now, 0);
  for (unsigned i = 0; i < 50; ++i) {
    now += 200;
    assert(health.due(now));
    assert(!health.stalled(now, now - 1));
  }
  assert(health.stalled(now + 3000, now - 1));
  assert(health.retry(now + 3000) == 1000);
  // Manual changes and explicit stops discard the old station's backoff.
  health = {};
  assert(!health.waiting(now + 3001));
  assert(health.retry(UINT32_MAX - 200) == 1000);
  assert(health.waiting(798) && !health.waiting(799));
}
