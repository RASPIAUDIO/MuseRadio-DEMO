// Copyright 2026 Sendspin Contributors
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

// Modified for the Muse B56 single-peer native-rate stereo PCM16 sender.
#include "frame_encoder.h"
#include "pcm_convert.h"
#include "sched/frames.h"
#include "sched/timeline.h"
#include <algorithm>
namespace sendspin::server {
sched::FormatShape output_shape(const sched::AudioFormat& format) {
    auto shape = sched::pcm_shape(format);
    shape.encoder_available = shape.encoder_available && format.codec == sched::Codec::PCM &&
        format.channels == 2 && format.bit_depth == 16 &&
        (format.sample_rate == 44100 || format.sample_rate == 48000);
    return shape;
}
uint32_t quantized_depth(const sched::AudioFormat& format) { return format.bit_depth; }
uint32_t encoder_delay_samples(const sched::AudioFormat&) { return 0; }
int64_t encoder_delay_us(const sched::AudioFormat&) { return 0; }
std::optional<std::string> codec_header(const sched::AudioFormat&) { return {}; }

std::unique_ptr<FrameEncoder> FrameEncoder::create(const sched::AudioFormat& format) {
    const auto shape = output_shape(format);
    if (!shape.encoder_available || !shape.layout.usable) return {};
    return std::unique_ptr<FrameEncoder>(new FrameEncoder(format, shape.max_frame_bytes));
}
FrameEncoder::~FrameEncoder() = default;
void FrameEncoder::reset() {}
std::optional<size_t> FrameEncoder::encode(std::span<const uint8_t> input, SampleFormat in_format,
                                           std::span<uint8_t> out) {
    const auto depth = quantized_depth(format_);
    const size_t bytes = input.size() / sample_bytes(in_format) * pcm_output_bytes(depth);
    if (bytes > out.size()) return {};
    convert_pcm(input, in_format, depth, out.first(bytes));
    return bytes;
}
std::optional<size_t> FrameEncoder::encode_quantized(std::span<const uint8_t> samples,
                                                     std::span<uint8_t> out) {
    if (samples.size() > out.size()) return {};
    std::copy(samples.begin(), samples.end(), out.begin());
    return samples.size();
}
}  // namespace sendspin::server
