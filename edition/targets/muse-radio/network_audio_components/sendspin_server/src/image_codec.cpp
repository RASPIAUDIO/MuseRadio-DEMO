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

// Modified for the Muse audio-only server. No artwork is accepted for
// transcoding. The independent player keeps its existing image decoder.
#include "image_codec.h"
#include <cstdlib>
namespace sendspin::server {
void StbPixelsFree::operator()(uint8_t* pixels) const { std::free(pixels); }
bool probe_image(std::span<const uint8_t>) { return false; }
std::optional<DecodedImage> decode_image(std::span<const uint8_t>) { return {}; }
std::optional<std::vector<uint8_t>> render_image(const DecodedImage&, ImageFormat, uint32_t, uint32_t) { return {}; }
}
