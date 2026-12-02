#ifndef PSP_AUDIO_SPEED_H
#define PSP_AUDIO_SPEED_H

/* Pitch-preserving integer WSOLA (overlap-add) time-scale modifier for stereo
 * S16 PCM. Pure C11, zero floating-point/VFPU instructions, zero heap
 * allocations, and exact source-media sample accounting for A/V sync. */

#include <stdint.h>
#include <string.h>

#define AUDIO_SPEED_BUF_FRAMES 4096u
#define AUDIO_SPEED_DECIM 8

typedef struct {
    int rate;
    int min_period;
    int max_period;
    int speed_pct;
    unsigned copy_remaining;
    unsigned in_count;
    unsigned out_count;
    /* Exact source frames represented by out[0..out_count-1], scaled by 1000. */
    uint64_t out_media_milli;
    int16_t in[AUDIO_SPEED_BUF_FRAMES * 2];
    int16_t out[AUDIO_SPEED_BUF_FRAMES * 2];
} AudioSpeed;

static inline int audio_speed_clamp_pct(int pct)
{
    if (pct < 50) return 50;
    if (pct > 200) return 200;
    return pct;
}

static inline void audio_speed_init(AudioSpeed *s, int rate)
{
    memset(s, 0, sizeof(*s));
    if (rate <= 0) rate = 48000;
    s->rate = rate;
    s->min_period = rate / 400;
    s->max_period = rate / 65;
    if (s->min_period < 16) s->min_period = 16;
    if (s->max_period > 800) s->max_period = 800;
    if (s->max_period <= s->min_period) s->max_period = s->min_period + 16;
    s->speed_pct = 100;
}

static inline void audio_speed_reset(AudioSpeed *s)
{
    s->copy_remaining = 0;
    s->in_count = 0;
    s->out_count = 0;
    s->out_media_milli = 0;
}

static inline void audio_speed_set(AudioSpeed *s, int speed_pct)
{
    speed_pct = audio_speed_clamp_pct(speed_pct);
    if (speed_pct != s->speed_pct) {
        s->speed_pct = speed_pct;
        s->copy_remaining = 0;
    }
}

static inline int audio_speed_empty(const AudioSpeed *s)
{
    return s->in_count == 0 && s->out_count == 0;
}

static inline unsigned audio_speed_input_space(const AudioSpeed *s)
{
    return AUDIO_SPEED_BUF_FRAMES - s->in_count;
}

static inline unsigned audio_speed_available(const AudioSpeed *s)
{
    return s->out_count;
}

static inline void audio_speed_consume_in(AudioSpeed *s, unsigned frames)
{
    if (frames >= s->in_count) {
        s->in_count = 0;
        return;
    }
    s->in_count -= frames;
    memmove(s->in, s->in + frames * 2, s->in_count * 2 * sizeof(int16_t));
}

static inline void audio_speed_overlap_add(int16_t *dst, const int16_t *a,
                                           const int16_t *b, int period)
{
    for (int i = 0; i < period; ++i) {
        const int w_a = period - i;
        const int w_b = i;
        const int32_t l = ((int32_t)a[i * 2 + 0] * w_a + (int32_t)b[i * 2 + 0] * w_b) / period;
        const int32_t r = ((int32_t)a[i * 2 + 1] * w_a + (int32_t)b[i * 2 + 1] * w_b) / period;
        dst[i * 2 + 0] = (int16_t)l;
        dst[i * 2 + 1] = (int16_t)r;
    }
}

static inline int audio_speed_find_period(const AudioSpeed *s)
{
    const int min_p = s->min_period;
    const int max_p = s->max_period;
    const int decim_len = (2 * max_p) / AUDIO_SPEED_DECIM;
    int16_t mono[256];
    const int n = decim_len < 256 ? decim_len : 256;
    for (int i = 0; i < n; ++i) {
        const int idx = i * AUDIO_SPEED_DECIM * 2;
        mono[i] = (int16_t)(((int32_t)s->in[idx] + (int32_t)s->in[idx + 1]) >> 1);
    }

    int min_d = min_p / AUDIO_SPEED_DECIM;
    int max_d = max_p / AUDIO_SPEED_DECIM;
    if (min_d < 2) min_d = 2;
    if (max_d * 2 > n) max_d = n / 2;

    int best_d = min_d;
    uint64_t best_diff = UINT64_MAX;
    int best_len = 1;
    int any_signal = 0;
    for (int p = min_d; p <= max_d; ++p) {
        uint64_t diff = 0;
        for (int i = 0; i < p; ++i) {
            int d = (int)mono[i] - (int)mono[i + p];
            if (d < 0) d = -d;
            diff += (uint64_t)d;
            if (mono[i] > 16 || mono[i] < -16) any_signal = 1;
        }
        if (best_diff == UINT64_MAX || diff * (uint64_t)best_len < best_diff * (uint64_t)p) {
            best_diff = diff;
            best_len = p;
            best_d = p;
        }
    }
    if (!any_signal) return min_p;

    /* Fine search around best_d * AUDIO_SPEED_DECIM at stride 2. */
    int lo = best_d * AUDIO_SPEED_DECIM - AUDIO_SPEED_DECIM;
    int hi = best_d * AUDIO_SPEED_DECIM + AUDIO_SPEED_DECIM;
    if (lo < min_p) lo = min_p;
    if (hi > max_p) hi = max_p;

    int best_p = lo;
    best_diff = UINT64_MAX;
    best_len = 1;
    for (int p = lo; p <= hi; ++p) {
        uint64_t diff = 0;
        int samples = 0;
        for (int i = 0; i < p; i += 2) {
            const int32_t a = ((int32_t)s->in[i * 2] + (int32_t)s->in[i * 2 + 1]) >> 1;
            const int32_t b = ((int32_t)s->in[(i + p) * 2] + (int32_t)s->in[(i + p) * 2 + 1]) >> 1;
            int32_t d = a - b;
            if (d < 0) d = -d;
            diff += (uint64_t)d;
            ++samples;
        }
        if (samples > 0 &&
            (best_diff == UINT64_MAX || diff * (uint64_t)best_len < best_diff * (uint64_t)samples)) {
            best_diff = diff;
            best_len = samples;
            best_p = p;
        }
    }
    return best_p;
}

static inline void audio_speed_process(AudioSpeed *s)
{
    const unsigned min_req = (unsigned)(2 * s->max_period);
    for (;;) {
        const unsigned out_space = AUDIO_SPEED_BUF_FRAMES - s->out_count;
        if (out_space == 0 || s->in_count == 0) break;

        if (s->speed_pct == 100) {
            unsigned take = s->in_count < out_space ? s->in_count : out_space;
            memcpy(s->out + s->out_count * 2, s->in, take * 2 * sizeof(int16_t));
            s->out_count += take;
            s->out_media_milli += (uint64_t)take * 1000u;
            audio_speed_consume_in(s, take);
            continue;
        }

        if (s->copy_remaining > 0) {
            unsigned take = s->copy_remaining;
            if (take > s->in_count) take = s->in_count;
            if (take > out_space) take = out_space;
            memcpy(s->out + s->out_count * 2, s->in, take * 2 * sizeof(int16_t));
            s->out_count += take;
            s->out_media_milli += (uint64_t)take * 1000u;
            s->copy_remaining -= take;
            audio_speed_consume_in(s, take);
            continue;
        }

        if (s->in_count < min_req) break;
        const int period = audio_speed_find_period(s);
        const unsigned up = (unsigned)period;

        if (s->speed_pct > 100) {
            /* Speed-up: crossfade 2*P input frames into P output frames, then
             * pass through K = P * (200 - speed_pct) / (speed_pct - 100) frames. */
            if (out_space < up) break;
            audio_speed_overlap_add(s->out + s->out_count * 2,
                                    s->in, s->in + up * 2, period);
            s->out_count += up;
            s->out_media_milli += (uint64_t)(2u * up) * 1000u;
            audio_speed_consume_in(s, 2u * up);
            s->copy_remaining = (unsigned)((uint64_t)up * (uint64_t)(200 - s->speed_pct) /
                                           (uint64_t)(s->speed_pct - 100));
        } else {
            /* Slow-down: emit in[0..P-1], then crossfade in[P..2P-1] -> in[0..P-1]
             * (continuous with both in[P-1] and next in[P]), consuming P frames
             * to produce 2*P frames, then pass through K frames. */
            if (out_space < 2u * up) break;
            memcpy(s->out + s->out_count * 2, s->in, up * 2 * sizeof(int16_t));
            audio_speed_overlap_add(s->out + (s->out_count + up) * 2,
                                    s->in + up * 2, s->in, period);
            s->out_count += 2u * up;
            s->out_media_milli += (uint64_t)up * 1000u;
            audio_speed_consume_in(s, up);
            s->copy_remaining = (unsigned)((uint64_t)up * (uint64_t)(2 * s->speed_pct - 100) /
                                           (uint64_t)(100 - s->speed_pct));
        }
    }
}

static inline unsigned audio_speed_write(AudioSpeed *s, const int16_t *stereo, unsigned frames)
{
    unsigned space = audio_speed_input_space(s);
    if (frames > space) frames = space;
    if (frames > 0) {
        memcpy(s->in + s->in_count * 2, stereo, frames * 2 * sizeof(int16_t));
        s->in_count += frames;
    }
    audio_speed_process(s);
    return frames;
}

static inline void audio_speed_flush(AudioSpeed *s)
{
    audio_speed_process(s);
    if (s->in_count > 0) {
        unsigned out_space = AUDIO_SPEED_BUF_FRAMES - s->out_count;
        unsigned take = s->in_count < out_space ? s->in_count : out_space;
        if (take > 0) {
            memcpy(s->out + s->out_count * 2, s->in, take * 2 * sizeof(int16_t));
            s->out_count += take;
            s->out_media_milli += (uint64_t)take * 1000u;
            audio_speed_consume_in(s, take);
        }
    }
}

static inline unsigned audio_speed_read(AudioSpeed *s, int16_t *dst,
                                        unsigned max_frames, uint64_t *media_milli)
{
    unsigned take = s->out_count < max_frames ? s->out_count : max_frames;
    if (take == 0) {
        if (media_milli) *media_milli = 0;
        return 0;
    }
    uint64_t popped = 0;
    if (take == s->out_count) {
        popped = s->out_media_milli;
        s->out_media_milli = 0;
    } else {
        popped = (s->out_media_milli * take) / s->out_count;
        s->out_media_milli -= popped;
    }
    memcpy(dst, s->out, take * 2 * sizeof(int16_t));
    s->out_count -= take;
    if (s->out_count > 0)
        memmove(s->out, s->out + take * 2, s->out_count * 2 * sizeof(int16_t));
    if (media_milli) *media_milli = popped;
    audio_speed_process(s);
    return take;
}

#endif
