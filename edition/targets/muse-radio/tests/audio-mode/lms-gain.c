// Linux/WSL, from edition:
// sq=targets/squeezelite-s31/components/squeezelite
// gcc -O2 -fsanitize=undefined -fno-sanitize-recover=all -DLINKALL -I"$sq" targets/muse-radio/tests/audio-mode/lms-gain.c "$sq"/output_pack.c -lm -o /tmp/lms-gain && /tmp/lms-gain
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../../network_audio_components/muse_lms/gain_guard.h"
#include "../../network_audio_components/muse_lms/mixer.h"
#include "squeezelite.h"

_Static_assert(BYTES_PER_FRAME == 8, "Q31 stereo");

static muse_lms_guard_t guard;

static muse_lms_counts_t play(int32_t *pcm, unsigned frames, unsigned track,
                              unsigned mode, int32_t left, int32_t right) {
    struct buffer ring = {.readp = (u8_t *)pcm};
    const muse_lms_counts_t result = muse_lms_guard(&guard, track, pcm, frames, mode, &left, &right);
    _apply_gain(&ring, frames, left, right, mode);
    return result;
}

static void check_channels(void) {
    const int32_t samples[] = {INT32_MIN, INT32_MIN + 1, -0x60000000, -1,
                               0, 1, 0x60000000, INT32_MAX - 1, INT32_MAX};
    for (unsigned l = 0; l < 9; ++l) for (unsigned r = 0; r < 9; ++r) {
        const int32_t a = samples[l], b = samples[r];
        const int32_t avg = (int32_t)(((int64_t)a + b) / 2);
        for (unsigned mode = 0; mode < 4; ++mode) {
            int32_t pcm[2] = {a, b};
            const muse_lms_counts_t c = play(pcm, 1, 1, mode, FIXED_ONE, FIXED_ONE);
            assert(!c.clips && !c.limited);
            assert(pcm[0] == (mode == 3 ? avg : mode == MONO_RIGHT ? b : a));
            assert(pcm[1] == (mode == 3 ? avg : mode == MONO_LEFT ? a : b));
        }
    }
}

static void check_replay_gain(void) {
    const int32_t peak = 0x60000000, quiet = 0x10000000;
    const int32_t boost = 2 * FIXED_ONE;
    int32_t samples[] = {peak, -peak, quiet, -quiet};
    muse_lms_counts_t c = play(samples, 2, 2, 0, boost, FIXED_ONE);
    assert(!c.clips && c.limited == 1 && samples[0] > INT32_MAX - 65536);
    assert(samples[1] < 0 && llabs((int64_t)samples[0] + 2LL * samples[1]) <= 65536);
    // Same scale on peaks and quiet samples, held on later quiet blocks.
    assert(samples[0] == 6 * samples[2] && samples[1] == 6 * samples[3]);
    int32_t next[] = {quiet, -quiet};
    c = play(next, 1, 2, 0, boost, FIXED_ONE);
    assert(!c.clips && !c.limited && next[0] == samples[2] && next[1] == samples[3]);
    // A new track may use all its boost again.
    int32_t fresh[] = {quiet, -quiet};
    c = play(fresh, 1, 3, 0, boost, FIXED_ONE);
    assert(!c.clips && !c.limited && fresh[0] == 2 * quiet && fresh[1] == -quiet);
    int32_t selected[] = {quiet, INT32_MAX};
    c = play(selected, 1, 4, MONO_LEFT, boost, boost);
    assert(!c.clips && !c.limited && selected[0] == 2 * quiet && selected[1] == 2 * quiet);
    int32_t inverted[] = {INT32_MIN, INT32_MAX};
    c = play(inverted, 1, 5, 0, -FIXED_ONE, -FIXED_ONE);
    assert(c.clips == 1 && !c.limited && inverted[0] == INT32_MAX && inverted[1] == -INT32_MAX);
    // Negative ReplayGain in dB, balance at low volume and digital mute.
    const muse_mixer_t m = muse_mixer_split(512, 1024, 0);
    int32_t soft[] = {peak, peak};
    c = play(soft, 1, 6, 0, gain(m.left, FIXED_ONE / 2), gain(m.right, FIXED_ONE / 2));
    assert(!c.clips && !c.limited && soft[0] == peak / 4 && soft[1] == peak / 2);
    c = play(soft, 1, 6, 0, 0, 0);
    assert(!c.clips && !c.limited && !soft[0] && !soft[1]);
}

static void check_crossfade(void) {
    int32_t pcm[] = {INT32_MAX, INT32_MIN, INT32_MAX, INT32_MIN, INT32_MIN, INT32_MAX};
    struct buffer ring = {.buf = (u8_t *)pcm, .readp = (u8_t *)&pcm[2],
                          .wrap = (u8_t *)(pcm + 6), .size = sizeof(pcm)};
    int32_t *incoming = pcm + 6;
    assert(_apply_cross(&ring, 2, FIXED_ONE, FIXED_ONE, &incoming) == 2);
    assert(pcm[2] == INT32_MAX && pcm[3] == INT32_MIN && pcm[4] == -1 && pcm[5] == -1);
}

static void check_sine(void) {
    int32_t pcm[512];
    unsigned protected_samples = 0;
    // 1 kHz at 44.1 kHz. A +6.02 dB request exceeds Q31 on a -2.5 dBFS sine.
    for (unsigned start = 0; start < 44100; start += 256) {
        const unsigned n = min(44100 - start, 256);
        for (unsigned i = 0; i < n; ++i)
            pcm[2*i] = pcm[2*i+1] = lround(0x60000000 * sin((i + start) * 2 * M_PI * 1000 / 44100));
        const muse_lms_counts_t c = play(pcm, n, 7, 3, 2 * FIXED_ONE, 2 * FIXED_ONE);
        assert(!c.clips);
        protected_samples += c.limited;
        for (unsigned i = 0; i < n; ++i) {
            const double ideal = INT32_MAX * sin((i + start) * 2 * M_PI * 1000 / 44100);
            assert(pcm[2*i] == pcm[2*i+1] && fabs(pcm[2*i] - ideal) < 65536);
        }
    }
    assert(protected_samples > 0);
    printf("PASS 44.1 kHz, %u prevented sample overloads, 0 clips\n", protected_samples);
}

int main(void) {
    check_channels();
    check_replay_gain();
    check_crossfade();
    check_sine();
    puts("PASS LMS stereo/mono, balance, mute, ReplayGain, track changes and crossfade");
}
