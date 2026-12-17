#pragma once

#include <stdint.h>  // for uint8_t
#include <vector>    // for vector

namespace cspot {
class TimeProvider {
 private:
#if ENABLE_MUSE_LMS  // sle118 1c3569dd, receiver ownership and stop handling
  unsigned long long timestampDiff = 0;
#else
  unsigned long long timestampDiff;
#endif

 public:
  /**
     * @brief Bypasses the need for NTP server sync by syncing with spotify's servers
     * 
     */
  TimeProvider();

  /**
     * @brief Syncs the TimeProvider with spotify server's timestamp
     * 
     * @param pongPacket pong packet containing timestamp
     */
  void syncWithPingPacket(const std::vector<uint8_t>& pongPacket);

  /**
     * @brief Get current timestamp synced with spotify servers
     * 
     * @return unsigned long long timestamp
     */
  unsigned long long getSyncedTimestamp();
};
}  // namespace cspot
