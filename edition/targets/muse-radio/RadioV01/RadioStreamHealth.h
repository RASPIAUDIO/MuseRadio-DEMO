#pragma once
#include <stdint.h>

// Owned by playRadio. A connection is healthy only when PCM reaches I2S.
// Check progress rather than amplitude so silence and volume changes are safe.
class RadioStreamHealth {
 public:
  void opened(uint32_t now, uint32_t lastWrite) {
    openedAt_ = checkedAt_ = progressAt_ = now;
    write_ = lastWrite;
    playing_ = false;
    delay_ = 0;
  }

  bool due(uint32_t now) const { return now - checkedAt_ >= 200; }

  bool stalled(uint32_t now, uint32_t lastWrite) {
    checkedAt_ = now;
    if (write_ != lastWrite) {
      write_ = lastWrite;
      progressAt_ = now;
      playing_ = true;
      if (now - openedAt_ >= 10000) failures_ = 0;
    }
    return now - progressAt_ >= (playing_ ? 3000U : 15000U);
  }

  uint32_t retry(uint32_t now) {
    failedAt_ = now;
    delay_ = failures_ < 5 ? (1000U << failures_) : 30000U;
    if (failures_ < 5) ++failures_;
    return delay_;
  }

  bool waiting(uint32_t now) const { return now - failedAt_ < delay_; }

 private:
  uint32_t openedAt_{}, checkedAt_{}, progressAt_{}, write_{}, failedAt_{}, delay_{};
  unsigned failures_{};
  bool playing_{};
};
