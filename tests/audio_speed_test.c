#include "../decoder/src/audio_speed.h"
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static double measure_zero_cross_hz(const int16_t *stereo, size_t frames, int rate)
{
    if (frames < 16) return 0.0;
    size_t crossings = 0;
    for (size_t i = 1; i < frames; ++i) {
        int16_t a = stereo[(i - 1) * 2];
        int16_t b = stereo[i * 2];
        if (a <= 0 && b > 0) ++crossings;
    }
    return (double)crossings * (double)rate / (double)frames;
}

static void test_sine_speed(int rate, int speed_pct)
{
    AudioSpeed s;
    audio_speed_init(&s, rate);
    audio_speed_set(&s, speed_pct);

    const size_t total_in = (size_t)rate * 2; /* 2 seconds of stereo 220 Hz + 330 Hz */
    const double freq_l = 220.0;
    const double freq_r = 220.0;
    int16_t *in_buf = (int16_t *)malloc(total_in * 2 * sizeof(int16_t));
    size_t out_cap = total_in * 3;
    int16_t *out_buf = (int16_t *)malloc(out_cap * 2 * sizeof(int16_t));
    assert(in_buf && out_buf);

    for (size_t i = 0; i < total_in; ++i) {
        double tl = 2.0 * M_PI * freq_l * (double)i / (double)rate;
        double tr = 2.0 * M_PI * freq_r * (double)i / (double)rate;
        in_buf[i * 2 + 0] = (int16_t)(20000.0 * sin(tl));
        in_buf[i * 2 + 1] = (int16_t)(18000.0 * sin(tr));
    }

    size_t fed = 0;
    size_t out_frames = 0;
    uint64_t total_media_milli = 0;
    uint64_t prev_media_milli = 0;
    const unsigned chunk = 1024;
    while (fed < total_in) {
        unsigned n = (total_in - fed > chunk) ? chunk : (unsigned)(total_in - fed);
        unsigned wrote = audio_speed_write(&s, in_buf + fed * 2, n);
        fed += wrote;
        for (;;) {
            uint64_t mm = 0;
            unsigned got = audio_speed_read(&s, out_buf + out_frames * 2, 1024, &mm);
            if (got == 0) break;
            assert(out_frames + got <= out_cap);
            out_frames += got;
            total_media_milli += mm;
            assert(total_media_milli >= prev_media_milli);
            prev_media_milli = total_media_milli;
        }
    }
    audio_speed_flush(&s);
    for (;;) {
        uint64_t mm = 0;
        unsigned got = audio_speed_read(&s, out_buf + out_frames * 2, 1024, &mm);
        if (got == 0) break;
        assert(out_frames + got <= out_cap);
        out_frames += got;
        total_media_milli += mm;
        assert(total_media_milli >= prev_media_milli);
        prev_media_milli = total_media_milli;
    }

    assert(audio_speed_empty(&s));
    assert(total_media_milli == (uint64_t)total_in * 1000u);

    double expected_out = (double)total_in * 100.0 / (double)speed_pct;
    double ratio_err = fabs((double)out_frames - expected_out) / expected_out;
    assert(ratio_err < 0.02);

    /* Skip first/last 50ms edge transient when measuring steady-state pitch. */
    size_t trim = (size_t)rate / 20;
    assert(out_frames > trim * 3);
    double measured_hz = measure_zero_cross_hz(out_buf + trim * 2, out_frames - trim * 2, rate);
    assert(fabs(measured_hz - freq_l) < 8.0);

    if (speed_pct == 100) {
        assert(out_frames == total_in);
        for (size_t i = 0; i < total_in * 2; ++i)
            assert(out_buf[i] == in_buf[i]);
    }

    free(in_buf);
    free(out_buf);
}

static void test_dynamic_transitions_and_extremes(void)
{
    AudioSpeed s;
    audio_speed_init(&s, 48000);
    const int speeds[] = {100, 150, 200, 50, 75, 125, 100};
    int16_t block[1024 * 2];
    int16_t out[1024 * 2];
    uint64_t total_in = 0;
    uint64_t total_media_milli = 0;

    for (size_t step = 0; step < sizeof(speeds) / sizeof(speeds[0]); ++step) {
        audio_speed_set(&s, speeds[step]);
        for (int b = 0; b < 12; ++b) {
            for (int i = 0; i < 1024; ++i) {
                int16_t v = (step == 2) ? 0 : ((i & 1) ? 32767 : -32767);
                block[i * 2 + 0] = v;
                block[i * 2 + 1] = (int16_t)(-v);
            }
            unsigned pos = 0;
            while (pos < 1024) {
                unsigned wrote = audio_speed_write(&s, block + pos * 2, 1024 - pos);
                assert(wrote > 0);
                pos += wrote;
                total_in += wrote;
                for (;;) {
                    uint64_t mm = 0;
                    unsigned got = audio_speed_read(&s, out, 1024, &mm);
                    if (got == 0) break;
                    total_media_milli += mm;
                }
            }
        }
    }
    audio_speed_flush(&s);
    for (;;) {
        uint64_t mm = 0;
        unsigned got = audio_speed_read(&s, out, 1024, &mm);
        if (got == 0) break;
        total_media_milli += mm;
    }
    assert(audio_speed_empty(&s));
    assert(total_media_milli == total_in * 1000u);

    audio_speed_reset(&s);
    assert(audio_speed_empty(&s));
    assert(audio_speed_clamp_pct(10) == 50);
    assert(audio_speed_clamp_pct(400) == 200);
}

int main(void)
{
    const int rates[] = {44100, 48000};
    const int speeds[] = {50, 75, 100, 125, 150, 200};
    for (size_t r = 0; r < sizeof(rates) / sizeof(rates[0]); ++r) {
        for (size_t i = 0; i < sizeof(speeds) / sizeof(speeds[0]); ++i)
            test_sine_speed(rates[r], speeds[i]);
    }
    test_dynamic_transitions_and_extremes();
    puts("audio speed: PASS");
    return 0;
}
