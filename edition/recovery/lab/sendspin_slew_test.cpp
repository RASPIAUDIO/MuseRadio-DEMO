// Run on a host with g++ -std=c++17 -Wall -Wextra -Werror -O2 sendspin_slew_test.cpp -o /tmp/slew
#include "../../targets/muse-radio/network_audio_components/sendspin_lib/src/clock_slew.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <random>
#include <vector>

using namespace sendspin;

// Construct a forward reference in a separate buffer. The firmware runs
// backwards in-place, with expansion at the tail or removal from the front.
static void check(size_t frames, size_t width, size_t channels, int shift) {
    const size_t count = frames / 256;
    const size_t stride = width * channels;
    std::mt19937 gen(static_cast<unsigned>(frames * 100 + width * 10 + channels));
    std::vector<uint8_t> raw((frames + SLEW_SLACK_FRAMES + 2) * stride);
    for (auto& s : raw) s = static_cast<uint8_t>(gen());
    const auto orig = raw;
    auto* data = raw.data() + stride;
    const auto* input = orig.data() + stride;
    for (int us : {-100000, -15001, -1999, 0, 1999, 15001, 100000})
        assert(slew_pcm(data, frames, SLEW_SLACK_FRAMES, channels, width, us) == 0);
    if (count) assert(slew_pcm(data, frames, count - 1, channels, width, 8008) == 0);
    assert(orig == raw);
    const int changed = slew_pcm(data, frames, SLEW_SLACK_FRAMES, channels, width, shift * 6295);
    assert(changed == shift * static_cast<int>(count));
    const size_t skip = changed < 0 ? count : 0;
    const size_t prefix = frames % 256;
    auto* out = data + stride * skip;
    assert(std::equal(input, input + prefix * stride, out));
    out += prefix * stride;
    for (size_t i = 0; i < count; ++i) {
        const auto* block = input + (prefix + 256 * i) * stride;
        const int before = 120 + shift;
        assert(std::equal(block, block + before * stride, out));
        out += before * stride;
        for (int j = 0; j < 16; ++j) {
            for (size_t ch = 0; ch < channels; ++ch) {
                const auto* p = block + (120 + j) * stride + ch * width;
                const auto* q = block + (before + j) * stride + ch * width;
                const int64_t a = unpack_audio_sample_to_q31(p, width);
                const int64_t b = unpack_audio_sample_to_q31(q, width);
                uint8_t expected[4] = {};
                pack_q31_as_audio_sample(static_cast<int32_t>((a*j + b*(16-j)) / 16),
                                          expected, width);
                assert(std::equal(expected, expected + width, out));
                out += width;
            }
        }
        assert(std::equal(block + 136 * stride, block + 256 * stride, out));
        out += 120 * stride;
    }
    assert(std::equal(orig.begin(), orig.begin()+stride, raw.begin()));
    const size_t end = (frames + (shift > 0 ? count : 0) + 1) * stride;
    assert(std::equal(orig.begin() + end, orig.end(), raw.begin() + end));
}

int main() {
    for (size_t n : {1, 255, 256, 257, 511, 512, 960, 1024, 4410, 4608, 4800, 7200, 8192})
        for (size_t w : {1, 2, 3, 4})
            for (size_t channels : {1, 2})
                for (int sign : {-1, 1})
                    check(n, w, channels, sign);
    std::puts("PASS 208 PCM slew layouts, guard bytes, bounds and stereo alignment");
}
