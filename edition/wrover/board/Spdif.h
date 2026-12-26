#pragma once

#include <stddef.h>
#include <stdint.h>

// Consumer IEC 60958 stereo PCM on the original MnCast GPIO4 optical LED.
// The transport serializes each uint32_t MSB first. Its two 32-bit slots
// run at twice the audio sample rate, giving 128 wire bits per stereo pair.
namespace Spdif {
constexpr size_t wordsPerFrame = 4;
constexpr size_t framesPerBlock = 192;

namespace detail {
constexpr uint8_t frequency(uint32_t rate) {
  switch (rate) {
    case 32000: return 0x03;
    case 44100: return 0x00;
    case 48000: return 0x02;
    case 88200: return 0x08;
    case 96000: return 0x0a;
    case 176400: return 0x0c;
    case 192000: return 0x0e;
    default: return 0xff;
  }
}

// Encode one octet LSB first, assuming the preceding half-bit was low.
// Each data cell starts with a transition. A one also changes midway.
struct Biphase {
  uint16_t code[256]{};
  constexpr Biphase() {
    for (unsigned byte = 0; byte < 256; ++byte) {
      unsigned v = 0;
      for (unsigned bit = 0; bit < 8; ++bit) {
        v = (v << 1) | ((v ^ 1u) & 1);
        v = (v << 1) | ((v ^ (byte >> bit)) & 1);
      }
      code[byte] = uint16_t(v);
    }
  }
};
inline constexpr Biphase bmc{};

inline void subframe(uint32_t* out, uint8_t preamble, uint32_t sample, unsigned status) {
  // Bits 4..27 carry the top 24 bits of a left-aligned two's-complement
  // sample. Invert the next encoded byte whenever the previous ended high.
  const uint32_t lo = bmc.code[uint8_t(sample >> 8)];
  const uint32_t mid = bmc.code[uint8_t(sample >> 16)] ^ (0xffffu * (lo & 1));
  const uint32_t hi = bmc.code[sample >> 24] ^ (0xffffu * (mid & 1));

  // In 24 BMC cells the number of boundary transitions is even. The last
  // wire level is therefore the XOR of all sample bits. Encode V=0, U=0,
  // C=status and P=that XOR ^ C for even parity over bits 4..31. Every
  // subframe ends low, so the next preamble always starts high.
  constexpr uint8_t vucp[2][2] = {{0xcc, 0xca}, {0x32, 0x34}};
  out[0] = (uint32_t(preamble) << 24) | (lo << 8) | (mid >> 8);
  out[1] = (mid << 24) | (hi << 8) | vucp[hi & 1][status];
}
}  // namespace detail

constexpr bool supported(uint32_t rate) { return detail::frequency(rate) != 0xff; }

class Encoder {
  uint8_t frame_ = 0;
  uint8_t frequency_ = 0xff;

 public:
  // Start a new block at initial lock or a sample-rate change. Preserve
  // the block index across all buffer boundaries, including soft mute.
  bool reset(uint32_t rate) {
    frame_ = 0;
    frequency_ = detail::frequency(rate);
    return frequency_ != 0xff;
  }

  // Commit an integral number of accepted stereo frames after encoding
  // with a temporary copy. A partial frame must be completed on the wire.
  void advance(size_t frames) {
    frame_ = uint8_t((frame_ + (frames % framesPerBlock)) % framesPerBlock);
  }

  // Input and output must not overlap. Supply a null input for digital
  // silence. Raw zero bytes would break the optical receiver's clock.
  bool encode(const int32_t* stereo, size_t frames, uint32_t* out) {
    if (frequency_ == 0xff || (!out && frames) ||
        frames > SIZE_MAX / (wordsPerFrame * sizeof(uint32_t))) return false;
    for (size_t i = 0; i < frames; ++i, out += wordsPerFrame) {
      // Status bits are LSB first, one per channel per frame. Consumer
      // linear PCM, general category, channels 1 and 2, sample frequency,
      // 24-bit sample and maximum word size, origin unspecified.
      const unsigned byte = frame_ >> 3;
      const unsigned flags = byte == 3 ? frequency_ : byte == 4 ? 0x0b : 0;
      const unsigned bit = (flags >> (frame_ & 7)) & 1;
      detail::subframe(out, frame_ ? 0xe2 : 0xe8, stereo ? uint32_t(stereo[2*i]) : 0,
                       bit | (frame_ == 20));
      detail::subframe(out + 2, 0xe4, stereo ? uint32_t(stereo[2*i + 1]) : 0,
                       bit | (frame_ == 21));
      if (++frame_ == framesPerBlock) frame_ = 0;
    }
    return true;
  }
};
}  // namespace Spdif
