#pragma once

// Host-only ESP-IDF TX substitute. A descriptor is 192 pairs of 32-bit
// slots. Both paths can run out of space partway through a request.
#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <vector>

using esp_err_t = int;
constexpr int ESP_OK = 0, ESP_ERR_INVALID_SIZE = 1, ESP_ERR_INVALID_STATE = 2,
              ESP_ERR_TIMEOUT = 3, GPIO_NUM_NC = -1;
constexpr int I2S_DATA_BIT_WIDTH_32BIT = 32, I2S_SLOT_MODE_STEREO = 2,
              I2S_MCLK_MULTIPLE_128 = 128, I2S_MCLK_MULTIPLE_256 = 256;
struct i2s_std_gpio_config_t { int bclk, ws, dout; };
struct i2s_std_slot_config_t { int data_bit_width, slot_mode; };
struct i2s_std_clk_config_t { uint32_t sample_rate_hz; int mclk_multiple; };
inline i2s_std_slot_config_t I2S_STD_MSB_SLOT_DEFAULT_CONFIG(int bits, int mode) {
  return {bits, mode};
}

struct FakeTx {
  static constexpr size_t descriptorBytes = 192 * 8;
  i2s_std_slot_config_t slot{};
  i2s_std_clk_config_t clk{};
  esp_err_t clockResult = ESP_OK;
  unsigned reconfigured = 0, preloads = 0, writes = 0;
  size_t available = 0, badCount = 0;
  std::vector<uint32_t> data;

  esp_err_t accept(const void* block, size_t requested, size_t* sent, bool preload) {
    assert(requested && requested <= descriptorBytes && requested % 16 == 0);
    if (preload) ++preloads;
    else ++writes;
    if (badCount) {
      *sent = badCount;
      return ESP_OK;
    }
    *sent = std::min(requested, available);
    available -= *sent;
    const auto* words = static_cast<const uint32_t*>(block);
    data.insert(data.end(), words, words + *sent / 4);
    return !preload && requested != *sent ? ESP_ERR_TIMEOUT : ESP_OK;
  }
};
using i2s_chan_handle_t = FakeTx*;
inline esp_err_t i2s_channel_reconfig_std_slot(FakeTx* tx, const i2s_std_slot_config_t* slot) {
  tx->slot = *slot;
  return ESP_OK;
}
inline esp_err_t i2s_channel_reconfig_std_clock(FakeTx* tx, const i2s_std_clk_config_t* cfg) {
  tx->clk = *cfg;
  ++tx->reconfigured;
  return tx->clockResult;
}
inline esp_err_t i2s_channel_preload_data(FakeTx* tx, const void* src, size_t n, size_t* loaded) {
  return tx->accept(src, n, loaded, true);
}
inline esp_err_t i2s_channel_write(FakeTx* tx, const void* src, size_t n, size_t* sent, uint32_t timeout) {
  assert(timeout == 17);
  return tx->accept(src, n, sent, false);
}
