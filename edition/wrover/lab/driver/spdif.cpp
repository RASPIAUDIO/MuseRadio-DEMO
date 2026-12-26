// Decode actual BMC half-cells, independent of the transmitter's lookup table.
#include "Spdif.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <type_traits>
#include <vector>

constexpr unsigned DMA_FRAME_NUM = 192;
#include "OpticalTx.h"

namespace {
static_assert(sizeof(Spdif::Encoder) == 2);
static_assert(std::is_trivially_copyable_v<Spdif::Encoder>);
static_assert(Spdif::wordsPerFrame == 4 && Spdif::framesPerBlock == 192);
struct Rate { uint32_t hz; uint8_t bits; };
constexpr Rate rates[] = {
  {32000,3}, {44100,0}, {48000,2}, {88200,8}, {96000,10}, {176400,12}, {192000,14}
};

unsigned cell(const uint32_t* p, unsigned index) {
  return (p[index / 32] >> (31 - (index % 32))) & 1;
}

void decode(const uint32_t* p, const int32_t* samples, size_t frames, Rate rate) {
  std::array<uint8_t,24> status[2]{};
  unsigned level = 0;
  for (size_t i = 0; i < frames; ++i) {
    const unsigned frame = i % 192;
    for (unsigned ch = 0; ch < 2; ++ch, p += 2) {
      assert((p[0] >> 24) == (ch ? 0xe4u : frame ? 0xe2u : 0xe8u));
      assert(cell(p, 0) != level);
      level = cell(p, 7);
      unsigned ones = 0;
      uint32_t payload = 0;
      for (unsigned bit = 4; bit < 32; ++bit) {
        const unsigned leading = cell(p, bit * 2);
        assert(leading != level);
        level = cell(p, bit * 2 + 1);
        const uint32_t value = leading ^ level;
        payload |= value << bit;
        ones += value;
      }
      assert((ones & 1) == 0 && level == 0);
      const uint32_t signed24 = samples ? uint32_t(samples[2*i + ch]) >> 8 : 0;
      assert(((payload >> 4) & 0x00ffffff) == signed24);
      assert(((payload >> 28) & 3) == 0);  // V=0 and U=0
      status[ch][frame / 8] |= uint8_t(((payload >> 30) & 1) << (frame % 8));
      if (frame == 191) {
        const std::array<uint8_t,24> expected{0,0,uint8_t(ch ? 0x20 : 0x10),rate.bits,0x0b};
        assert(status[ch] == expected);
        status[ch].fill(0);
      }
    }
  }
}

void vectors() {
  Spdif::Encoder enc;
  std::array<uint32_t,8> out{};
  assert(!enc.encode(nullptr, 1, out.data()));
  assert(!enc.reset(12345));
  assert(!Spdif::supported(0));
  assert(enc.reset(48000));
  assert(enc.encode(nullptr, 0, nullptr));
  assert(!enc.encode(nullptr, 1, nullptr));
  assert(!enc.encode(nullptr, SIZE_MAX, out.data()));
  assert(enc.encode(nullptr, 1, out.data()));
  const int32_t signal[] = {0x1ff, INT32_MIN};
  assert(enc.encode(signal, 1, out.data() + 4));
  const std::array<uint32_t,8> expected{
    0xe8cccccc,0xcccccccc,0xe4cccccc,0xcccccccc,
    0xe2b33333,0x33333332,0xe4cccccc,0xcccccd32
  };
  assert(out == expected);
  assert(!enc.reset(0) && !enc.encode(nullptr, 1, out.data()));
}

void stream(Rate rate) {
  constexpr size_t frames = 192 * 16;
  std::vector<int32_t> samples(frames * 2);
  uint32_t rnd = 395617;
  for (auto& sample : samples) {
    rnd = rnd * 1664525u + 1013904223u;
    sample = int32_t(rnd);
  }
  samples[0] = INT32_MAX;
  samples[1] = INT32_MIN;
  samples[2] = 0;
  samples[3] = -1;
  Spdif::Encoder enc;
  std::vector<uint32_t> complete(4*frames), split(4*frames);
  assert(Spdif::supported(rate.hz) && enc.reset(rate.hz));
  assert(enc.encode(samples.data(), frames, complete.data()));
  decode(complete.data(), samples.data(), frames, rate);

  // Encode chunks crossing block boundaries. Exercise a speculative
  // transmission accepting only a prefix, ending one frame before wrap.
  assert(enc.reset(rate.hz));
  auto copy = enc;
  assert(copy.encode(samples.data(), 320, split.data()));
  enc.advance(191);
  size_t done = 191;
  while (done < frames) {
    const size_t count = std::min(frames - done, (done * 97) % 271 + 1);
    auto chunk = enc;
    assert(chunk.encode(samples.data() + 2*done, count, split.data() + 4*done));
    enc = chunk;
    done += count;
  }
  assert(split == complete);

  // Mute mid-block, including the status word and transitions to a new block.
  assert(enc.encode(samples.data(), 17, split.data()));
  assert(enc.encode(nullptr, frames-17, split.data()+68));
  std::fill(samples.begin()+34, samples.end(), 0);
  decode(split.data(), samples.data(), frames, rate);
  enc.advance(SIZE_MAX);
  assert(enc.reset(rate.hz));
  assert(enc.encode(nullptr, frames, split.data()));
  decode(split.data(), nullptr, frames, rate);
}

void transport(Rate rate, unsigned factor) {
  FakeTx tx;
  const uint32_t source = rate.hz / factor;
  const i2s_std_clk_config_t cfg{source, 256};
  uint16_t logical = 0;
  assert(OpticalTx::clock(&tx, cfg, logical));
  assert(logical == 96 / factor && cfg.sample_rate_hz == source);
  assert(tx.clk.sample_rate_hz == 2*rate.hz);
  assert(tx.clk.mclk_multiple == (rate.hz > 96000 ? 128 : 256));

  // Four physical descriptors with the first five logical frames preloaded
  // as silence. The real payload differs across channels and every frame.
  constexpr size_t dma = FakeTx::descriptorBytes;
  const size_t n = 4*logical;
  std::vector<int32_t> pcm(n*2);
  for (size_t i = 10; i < pcm.size(); ++i) pcm[i] = int32_t(0x92314567u * i);
  size_t accepted = SIZE_MAX;
  tx.available = dma;
  assert(OpticalTx::write(&tx, nullptr, 5*8, &accepted, 17, true) == ESP_OK);
  assert(accepted == 5*8 && tx.preloads == 1 && tx.writes == 0);
  assert(tx.available == dma - 5*16*factor);
  size_t done = 5;
  auto resume = [&](esp_err_t result, size_t expected) {
    assert(OpticalTx::write(&tx, pcm.data()+2*done, (n-done)*8, &accepted, 17) == result);
    assert(accepted == expected*8);
    done += expected;
    assert(tx.data.size() == done*factor*4);
  };
  resume(ESP_ERR_TIMEOUT, logical - 5);  // Fill the rest of the first descriptor.
  resume(ESP_ERR_TIMEOUT, 0);            // A timeout must not advance status.
  tx.available = 2*dma;
  resume(ESP_ERR_TIMEOUT, 2*logical);
  tx.available = dma;
  resume(ESP_OK, logical);
  assert(done == n && tx.available == 0);
  std::vector<int32_t> repeated;
  for (size_t i = 0; i < n*factor; ++i) {
    repeated.push_back(pcm[2*(i/factor)]);
    repeated.push_back(pcm[2*(i/factor)+1]);
  }
  decode(tx.data.data(), repeated.data(), n*factor, rate);

  // The preload API can return success plus a short count. Resume silence
  // exactly where the block left off, including the channel status sequence.
  tx.data.clear();
  tx.available = dma;
  assert(OpticalTx::write(&tx, nullptr, 8, &accepted, 17, true) == ESP_OK);
  assert(accepted == 8);
  assert(OpticalTx::write(&tx, nullptr, (2*logical-1)*8, &accepted, 17, true) == ESP_ERR_TIMEOUT);
  assert(accepted == size_t(logical-1)*8);
  tx.available = dma;
  assert(OpticalTx::write(&tx, nullptr, logical*8, &accepted, 17, true) == ESP_OK);
  assert(accepted == size_t(logical)*8 && tx.data.size() == 192*4);
  assert(std::none_of(tx.data.begin(), tx.data.end(), [](auto w){return w==0;}));
  decode(tx.data.data(), nullptr, 192, rate);
}

void faultPaths() {
  FakeTx tx;
  i2s_std_gpio_config_t gpio{5,25,26};
  assert(OpticalTx::select(&tx,gpio) && !OpticalTx::selected);
  assert(gpio.bclk==5 && gpio.ws==25 && gpio.dout==26 && !tx.slot.data_bit_width);
  gpio.dout = 4;
  assert(OpticalTx::select(&tx,gpio) && OpticalTx::selected);
  assert(gpio.bclk==-1 && gpio.ws==-1 && gpio.dout==4);
  assert(tx.slot.data_bit_width==32 && tx.slot.slot_mode==2);

  uint16_t logical = 0;
  size_t accepted = 123;
  assert(!OpticalTx::clock(&tx,{12345,256},logical) && !tx.reconfigured);
  assert(OpticalTx::write(&tx,nullptr,8,&accepted,17)==ESP_ERR_INVALID_STATE && !accepted);
  tx.clockResult = ESP_ERR_INVALID_STATE;
  assert(!OpticalTx::clock(&tx,{48000,256},logical));
  assert(OpticalTx::write(&tx,nullptr,8,&accepted,17)==ESP_ERR_INVALID_STATE && !accepted);
  tx.clockResult = ESP_OK;
  for (unsigned bad : {1u,16u,128u}) {
    // At 12 kHz one source frame needs four whole optical frames, or 64 bytes.
    assert(OpticalTx::clock(&tx,{12000,256},logical));
    tx.badCount = bad;
    assert(OpticalTx::write(&tx,nullptr,7,&accepted,17)==ESP_ERR_INVALID_STATE && !accepted);
    assert(OpticalTx::write(&tx,nullptr,8,&accepted,17)==ESP_ERR_INVALID_SIZE && !accepted);
    assert(OpticalTx::write(&tx,nullptr,8,&accepted,17)==ESP_ERR_INVALID_STATE && !accepted);
  }
}
}  // namespace

int main() {
  vectors();
  for (Rate rate : rates) stream(rate);
  puts("PASS MnCast IEC 60958 stereo PCM 32/44.1/48/88.2/96/176.4/192 kHz, "
       "BMC, B/M/W, 24-bit payload, parity, 192 status bits, silence and partial writes");
  faultPaths();
  for (Rate rate : rates) {
    transport(rate, 1);
    if (rate.hz <= 48000) {
      transport(rate, 2);
      transport(rate, 4);
    }
  }
  puts("PASS OpticalTx GPIO4, double-rate MSB stereo, 13 source rates, "
       "partial DMA, timeout/retry, preload, silence, invalid clocks and counts");
}
