// SPDX-License-Identifier: GPL-3.0-or-later
// Native SlimProto streams, using the Muse's ESP audio codecs. No I2S ownership here.
#include "esp_audio_simple_dec.h"
#include "esp_aac_dec.h"
#include "esp_mp3_dec.h"
#include "esp_alac_dec.h"
#include "esp_audio_simple_dec_reg.h"
#include "simple_dec/impl/esp_m4a_dec.h"
#include "simple_dec/impl/esp_m4a_parse.h"
#include "esp_heap_caps.h"
#include "squeezelite.h"

extern struct buffer *streambuf, *outputbuf;
extern struct streamstate stream;
extern struct outputstate output;
extern struct decodestate decode;
extern struct codec *codecs[MAX_CODECS];

enum { CHUNK = 4096, MAX_FRAMES = 8192, PCM_SIZE = MAX_FRAMES * 8 };
_Static_assert(BYTES_PER_FRAME == 8, "Q31 stereo output required");
static esp_audio_simple_dec_handle_t decoder;
static uint8_t *input, *pcm;
static unsigned stalls;
static bool ogg_active;
static unsigned page_pos, page_size;
extern bool muse_ogg_open(bool opus);
extern void muse_ogg_close(void);
extern int muse_ogg_step(uint8_t *, int32_t *, int32_t *, unsigned *);

static void close_stream(void) {
    if (ogg_active) muse_ogg_close();
    ogg_active = false;
    if (decoder) esp_audio_simple_dec_close(decoder);
    decoder = NULL;
    free(input);
    input = pcm = NULL;
}

static void open_stream(esp_audio_simple_dec_type_t type) {
    close_stream();
    stalls = 0;
    input = heap_caps_calloc(1, CHUNK + PCM_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!input) return;
    pcm = input + CHUNK;
    esp_audio_simple_dec_cfg_t cfg = {.dec_type = type};
    esp_aac_dec_cfg_t aac = ESP_AAC_DEC_CONFIG_DEFAULT();
    esp_m4a_dec_cfg_t m4a = {.aac_plus_enable = true};
    if (type == ESP_AUDIO_SIMPLE_DEC_TYPE_AAC) {
        aac.aac_plus_enable = true;
        cfg.dec_cfg = &aac;
        cfg.cfg_size = sizeof(aac);
    } else if (type == ESP_AUDIO_SIMPLE_DEC_TYPE_M4A) {
        cfg.dec_cfg = &m4a;
        cfg.cfg_size = sizeof(m4a);
    }
    if (esp_audio_simple_dec_open(&cfg, &decoder) != ESP_AUDIO_ERR_OK) close_stream();
}

#define OPEN_AS(name, type) static void name(u8_t size, u8_t rate, u8_t ch, u8_t endian) { open_stream(type); }
OPEN_AS(mp3_open, ESP_AUDIO_SIMPLE_DEC_TYPE_MP3)
OPEN_AS(aac_open, size == '2' ? ESP_AUDIO_SIMPLE_DEC_TYPE_AAC : ESP_AUDIO_SIMPLE_DEC_TYPE_M4A)
OPEN_AS(alac_open, ESP_AUDIO_SIMPLE_DEC_TYPE_M4A)
// Keep a complete Ogg page across packet callbacks, including ring wrap.
static void open_ogg(bool opus) {
    close_stream();
    page_pos = page_size = stalls = 0;
    input = heap_caps_calloc(1, 65536 + PCM_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!input) return;
    if (!muse_ogg_open(opus)) {
        muse_ogg_close();
        close_stream();
        return;
    }
    ogg_active = true;
    pcm = input + 65536;
}
static void opus_open(u8_t s, u8_t r, u8_t c, u8_t e) { open_ogg(true); }
static void vorbis_open(u8_t s, u8_t r, u8_t c, u8_t e) { open_ogg(false); }

// Convert packed little-endian decoder samples without truncating ALAC.
static int32_t sample(const uint8_t *p, unsigned bytes) {
    uint32_t v = 0;
    for (unsigned j = 0; j < bytes; ++j) v = (v >> 8) | ((uint32_t)p[j] << 24);
    return (int32_t)v;
}

static bool publish(unsigned bytes, esp_audio_simple_dec_info_t info) {
    if (info.channel < 1 || info.channel > 2 || !info.sample_rate || info.sample_rate > 96000 ||
        (info.bits_per_sample != 16 && info.bits_per_sample != 24 && info.bits_per_sample != 32)) return false;
    unsigned width = info.bits_per_sample / 8, stride = width * info.channel;
    unsigned frames = bytes / stride;
    if (bytes % stride || frames > MAX_FRAMES) return false;
    mutex_lock(outputbuf->mutex);
    if (decode.new_stream) {
        output.track_start = outputbuf->writep;
        output.next_sample_rate = decode_newstream(info.sample_rate, output.supported_rates);
        if (output.fade_mode) _checkfade(true);
        decode.new_stream = false;
    }
    const uint8_t *p = pcm;
    while (frames) {
        unsigned n = min(frames, _buf_cont_write(outputbuf) / BYTES_PER_FRAME);
        if (!n) break;
        int32_t *dst = (int32_t *)outputbuf->writep;
        for (unsigned i = 0; i < n; ++i, p += stride) {
            *dst++ = sample(p, width);
            *dst++ = sample(p + stride - width, width);
        }
        _buf_inc_writep(outputbuf, n * BYTES_PER_FRAME);
        frames -= n;
    }
    mutex_unlock(outputbuf->mutex);
    return !frames;
}

static decode_state ogg_step(void) {
    if (!ogg_active) return DECODE_ERROR;
    if (page_pos == page_size) {
        mutex_lock(streambuf->mutex);
        unsigned len = min(_buf_used(streambuf), 65536);
        bool eof = stream.state <= DISCONNECT;
        unsigned head = min(len, _buf_cont_read(streambuf));
        memcpy(input, streambuf->readp, head);
        if (head < len) memcpy(input + head, streambuf->buf, len - head);
        mutex_unlock(streambuf->mutex);
        if (!len && eof) return DECODE_COMPLETE;
        if (len < 27 || memcmp(input,"OggS",4) || input[4]) return DECODE_ERROR;
        unsigned segments = input[26];
        if (len < 27 + segments) return DECODE_ERROR;
        page_size = 27 + segments;
        for (unsigned i = 0; i < segments; ++i) page_size += input[27+i];
        if (page_size > len) return DECODE_ERROR;
        page_pos = 0;
    }
    int32_t left = page_size - page_pos;
    unsigned rate = 0;
    int frames = muse_ogg_step(input + page_pos, &left, (int32_t *)pcm, &rate);
    if (frames < 0 || frames > MAX_FRAMES || left < 0 || left > page_size - page_pos)
        return DECODE_ERROR;
    unsigned used = page_size - page_pos - left;
    if (!used && ++stalls > 64) return DECODE_ERROR;
    if (used) stalls = 0;
    page_pos += used;
    mutex_lock(streambuf->mutex);
    _buf_inc_readp(streambuf, used);
    mutex_unlock(streambuf->mutex);
    esp_audio_simple_dec_info_t info = {.sample_rate = rate, .channel = 2, .bits_per_sample = 32};
    if (frames && !publish(frames * BYTES_PER_FRAME, info)) return DECODE_ERROR;
    return DECODE_RUNNING;
}

static decode_state step(void) {
    if (!decoder) return DECODE_ERROR;
    mutex_lock(streambuf->mutex);
    unsigned available = _buf_used(streambuf);
    unsigned len = min(available, CHUNK);
    bool eof = stream.state <= DISCONNECT && len == available;
    unsigned head = min(len, _buf_cont_read(streambuf));
    memcpy(input, streambuf->readp, head);
    if (head < len) memcpy(input + head, streambuf->buf, len - head);
    mutex_unlock(streambuf->mutex);
    if (!len) return eof ? DECODE_COMPLETE : DECODE_RUNNING;

    esp_audio_simple_dec_raw_t raw = {.buffer = input, .len = len, .eos = eof};
    esp_audio_simple_dec_out_t out = {.buffer = pcm, .len = PCM_SIZE};
    int ret = esp_audio_simple_dec_process(decoder, &raw, &out);
    if (ret != ESP_AUDIO_ERR_OK || raw.consumed > len || out.decoded_size > PCM_SIZE) {
        printf("LMS decode error %d (%u bytes)\n", ret, len);
        return DECODE_ERROR;
    }
    mutex_lock(streambuf->mutex);
    _buf_inc_readp(streambuf, raw.consumed);
    mutex_unlock(streambuf->mutex);
    if (!raw.consumed && !out.decoded_size) {
        if (eof && !decode.new_stream) return DECODE_COMPLETE;
        if (++stalls > 3) return DECODE_ERROR;
    } else stalls = 0;
    esp_audio_simple_dec_info_t info = {0};
    if (out.decoded_size && (esp_audio_simple_dec_get_info(decoder, &info) != ESP_AUDIO_ERR_OK ||
                             !publish(out.decoded_size, info))) return DECODE_ERROR;
    return DECODE_RUNNING;
}

// The standard MP4 sample entry uses a 16.16 rate. FFmpeg leaves it zero
// above 65535 Hz. Recover the exact rate from the 32-bit ALAC configuration
// before the Espressif M4A decoder validates the parsed frame.
static esp_es_parse_err_t parse_m4a(esp_es_parse_raw_t *data, esp_es_parse_frame_info_t *frame) {
    esp_es_parse_err_t result = esp_m4a_parse_frame(data, frame);
    if (result != ESP_ES_PARSE_ERR_OK || frame->aud_info.sample_rate) return result;
    const esp_m4a_parse_extra_info_t *extra = frame->extra_data;
    if (extra && extra->dec_type == ESP_AUDIO_TYPE_ALAC && extra->spec_info &&
        extra->spec_info_len == 36 && !memcmp(extra->spec_info + 4, "alac", 4)) {
        const uint8_t *p = extra->spec_info + 32;
        uint32_t rate = (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | p[2] << 8 | p[3];
        if (rate == 88200 || rate == 96000) frame->aud_info.sample_rate = rate;
    }
    return result;
}

// Called by decode_init before the HELO capability list is assembled.
static void add(struct codec *entry) {
    for (unsigned i = 0; i < MAX_CODECS; ++i) {
        if (!codecs[i]) { codecs[i] = entry; return; }
    }
}

void register_external(void) {
    static struct codec mp3 = {'m', "mp3", CHUNK - 1, PCM_SIZE, mp3_open, close_stream, step};
    static struct codec aac = {'a', "aac", CHUNK - 1, PCM_SIZE, aac_open, close_stream, step};
    static struct codec alac = {'l', "alc", CHUNK - 1, PCM_SIZE, alac_open, close_stream, step};
    static struct codec vorbis = {'o', "ogg", 65535, PCM_SIZE, vorbis_open, close_stream, ogg_step};
    static struct codec opus = {'u', "ops", 65535, PCM_SIZE, opus_open, close_stream, ogg_step};
    if (esp_mp3_dec_register() == ESP_AUDIO_ERR_OK) add(&mp3);
    static esp_audio_simple_dec_reg_info_t mp4 = {
        .decoder_ops = ESP_M4A_DEC_DEFAULT_OPS(),
        .parser = parse_m4a,
        .free = esp_m4a_parse_free_extra_data,
    };
    if (esp_audio_simple_dec_register(ESP_AUDIO_SIMPLE_DEC_TYPE_M4A, &mp4) == ESP_AUDIO_ERR_OK) {
        if (esp_aac_dec_register() == ESP_AUDIO_ERR_OK) add(&aac);
        if (esp_alac_dec_register() == ESP_AUDIO_ERR_OK) add(&alac);
    }
    add(&vorbis);
    add(&opus);
}
