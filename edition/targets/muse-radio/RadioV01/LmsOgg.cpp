// SPDX-License-Identifier: GPL-3.0-or-later
// Reuse the standalone radio's Ogg decoders without starting its network or I2S tasks.
#if ENABLE_MUSE_LMS
#include <Audio.h>
#include <opus_decoder/opus_decoder.h>
#include <vorbis_decoder/vorbis_decoder.h>
#include <memory>

extern Audio audio;
static std::unique_ptr<Decoder> ogg;

extern "C" bool muse_ogg_open(bool opus) {
    if (opus) ogg.reset(new (std::nothrow) OpusDecoder(audio));
    else ogg.reset(new (std::nothrow) VorbisDecoder(audio));
    return ogg && ogg->init();
}

extern "C" void muse_ogg_close() { ogg.reset(); }

extern "C" int muse_ogg_step(uint8_t *input, int32_t *left, int32_t *out, unsigned *rate) {
    int32_t result = ogg->decode(input, left, out);
    if (result < 0) return -1;
    if (result != 0) return 0;
    *rate = ogg->getSampleRate();
    return ogg->getOutputSamples();
}
#endif
