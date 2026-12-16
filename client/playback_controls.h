#ifndef WILI_PLAYBACK_CONTROLS_H
#define WILI_PLAYBACK_CONTROLS_H
#include <stdint.h>
#include <math.h>
#include "playback_ui_state.h"
#include "psp_video.h"
#include <string.h>

/* Platform-independent host UI state and input. Caller serializes access. */
enum { PC_CONFIRM=1, PC_BACK=2, PC_PAUSE=4, PC_PANEL=8, PC_LEFT=16, PC_RIGHT=32, PC_REWIND=64, PC_FORWARD=128, PC_UP=256, PC_DOWN=512, PC_DANMAKU=1024 };
enum { PC_NONE, PC_EXIT, PC_SEEK, PC_QUALITY };
enum { PC_PLAYING, PC_FOOTER, PC_MENU, PC_VALUES };
#define PC_SPEED_COUNT 6
static const int pc_speed_values[PC_SPEED_COUNT] = {50, 75, 100, 125, 150, 200};
static inline int pc_speed_normalize(int pct) {
    for (int i = 0; i < PC_SPEED_COUNT; ++i)
        if (pc_speed_values[i] == pct) return pct;
    return 100;
}
static inline int pc_speed_index(int pct) {
    for (int i = 0; i < PC_SPEED_COUNT; ++i)
        if (pc_speed_values[i] == pct) return i;
    return 2; /* 100% */
}
typedef struct {
    unsigned previous, direction;
    int paused, visible, seeking, seekable, armed, speed_enabled;
    int menu_open, menu_row, quality_index, menu_value;
    PspVideoSettings settings;
    int64_t position_ms, duration_ms, preview_ms;
    int64_t hide_at, repeat_at, commit_at;
    int jog_engaged, jog_active;
    float jog_angle, jog_accum, jog_speed;
    int64_t jog_last_us;
} PlaybackControls;
static inline void pc_init(PlaybackControls *s, int64_t now, int paused) {
    memset(s, 0, sizeof(*s));
    s->previous = ~0u; /* Ignore the button that launched playback. */
    s->visible = 1;
    s->settings.quality = s->settings.qualities[0] = 16;
    s->settings.quality_count = 1;
    s->settings.danmaku_enabled = 1;
    s->settings.danmaku_density = 1;
    s->settings.danmaku_opacity = 75;
    s->settings.speed_pct = 100;
    s->hide_at = now + 3000000;
    s->paused = !!paused;
}
static inline int pc_input(PlaybackControls *s, unsigned buttons, int64_t now) {
    if (!s->armed) {
        s->previous = buttons;
        if (!buttons) s->armed = 1;
        return PC_NONE;
    }
    unsigned pressed = buttons & ~s->previous;
    s->previous = buttons;
    unsigned direction = buttons & (PC_LEFT | PC_RIGHT);
    if (pressed & PC_BACK) {
        if (s->menu_open) { s->menu_open--; s->visible = s->menu_open != PC_PLAYING; s->hide_at = now + 3000000; return PC_NONE; }
        if (!s->seeking) return PC_EXIT;
        s->seeking = 0; s->commit_at = 0; s->direction = direction;
        s->jog_active = 0; s->jog_accum = 0.0f;
        s->hide_at = now + 3000000;
        return PC_NONE;
    }
    if (pressed & PC_PANEL) {
        s->menu_open = !s->menu_open;
        if (s->menu_open) { s->seeking = 0; s->commit_at = 0; s->direction = 0; s->jog_active = 0; s->jog_accum = 0.0f; }
        s->visible = s->menu_open != PC_PLAYING;
        s->hide_at = now + 3000000;
        return PC_NONE;
    }
    if (pressed & PC_DANMAKU) {
        s->settings.danmaku_enabled = !s->settings.danmaku_enabled;
        s->visible = 1; s->hide_at = now + 3000000;
    }
    if (s->menu_open == 1) {
        // Footer order: danmaku, [speed], subtitles, quality. Never seek while focused.
        // Quality (row 0) stays at the last slot so RIGHT -> danmaku and LEFT -> subtitles
        // remain unchanged regardless of whether speed is enabled.
        if (s->speed_enabled) {
            int index = s->menu_row == 0 ? 3 : s->menu_row == 4 ? 2 : s->menu_row == 5 ? 1 : 0;
            if (pressed & PC_LEFT) index = (index + 3) % 4;
            if (pressed & PC_RIGHT) index = (index + 1) % 4;
            s->menu_row = index == 3 ? 0 : index == 2 ? 4 : index == 1 ? 5 : 1;
        } else {
            int index = s->menu_row == 0 ? 2 : s->menu_row == 4 ? 1 : 0;
            if (pressed & PC_LEFT) index = (index + 2) % 3;
            if (pressed & PC_RIGHT) index = (index + 1) % 3;
            s->menu_row = index == 2 ? 0 : index == 1 ? 4 : 1;
        }
        if (pressed & PC_CONFIRM) {
            s->menu_open = PC_MENU;
            s->menu_value = s->menu_row == 5 ? pc_speed_index(s->settings.speed_pct)
                                             : s->settings.subtitle_track;
            for (int i = 0; i < s->settings.quality_count; ++i)
                if (s->settings.qualities[i] == s->settings.quality) s->quality_index = i;
        }
        if (pressed & PC_PAUSE) s->paused = !s->paused;
        s->direction = 0;
        return PC_NONE;
    }
    if (s->menu_open >= PC_MENU) {
        const int step = (pressed & PC_UP) ? -1 : (pressed & PC_DOWN) ? 1 : 0;
        if (s->menu_open == PC_VALUES) {
            s->menu_value = (s->menu_value + step + 3) % 3;
            if (pressed & PC_CONFIRM) {
                if (s->menu_row == 2) s->settings.danmaku_density = s->menu_value;
                else s->settings.danmaku_opacity = 50 + s->menu_value * 25;
                s->menu_open = PC_MENU;
            }
        } else if (s->menu_row == 0) {
            const int count = s->settings.quality_count;
            if (count > 0) s->quality_index = (s->quality_index - step + count) % count;
            if (pressed & PC_CONFIRM) {
                if (count > 0 && s->settings.qualities[s->quality_index] != s->settings.quality) return PC_QUALITY;
                s->menu_open = PC_FOOTER;
            }
        } else if (s->menu_row == 4) {
            const int count = s->settings.subtitle_count + 1;
            if (s->menu_value >= count) s->menu_value = s->settings.subtitle_track;
            s->menu_value = (s->menu_value + step + count) % count;
            if (pressed & PC_CONFIRM) {
                s->settings.subtitle_track = s->menu_value;
                s->menu_open = PC_FOOTER;
            }
        } else if (s->menu_row == 5) {
            if (s->menu_value < 0 || s->menu_value >= PC_SPEED_COUNT)
                s->menu_value = pc_speed_index(s->settings.speed_pct);
            s->menu_value = (s->menu_value + step + PC_SPEED_COUNT) % PC_SPEED_COUNT;
            if (pressed & PC_CONFIRM) {
                s->settings.speed_pct = pc_speed_values[s->menu_value];
                s->menu_open = PC_FOOTER;
            }
        } else {
            s->menu_row = 1 + (s->menu_row - 1 + step + 3) % 3;
            if (pressed & PC_CONFIRM) {
                if (s->menu_row == 1) s->settings.danmaku_enabled = !s->settings.danmaku_enabled;
                else {
                    s->menu_value = s->menu_row == 2 ? s->settings.danmaku_density : s->settings.danmaku_opacity / 25 - 2;
                    s->menu_open = PC_VALUES;
                }
            }
        }
        if (pressed & PC_PAUSE) s->paused = !s->paused;
        s->direction = 0;
        return PC_NONE;
    }
    if (pressed & (PC_CONFIRM | PC_PAUSE)) {
        if (s->seeking) return PC_SEEK;
        s->paused = !s->paused;
        s->visible = 1; s->hide_at = now + 3000000;
    }
    if (s->seekable && (pressed & (PC_REWIND | PC_FORWARD))) {
        s->preview_ms = (s->seeking ? s->preview_ms : s->position_ms) +
            ((pressed & PC_REWIND) ? -10000 : 10000);
        if (s->preview_ms < 0) s->preview_ms = 0;
        if (s->duration_ms > 0 && s->preview_ms >= s->duration_ms)
            s->preview_ms = s->duration_ms > 1000 ? s->duration_ms - 1000 : 0;
        return PC_SEEK;
    }
    if (s->seekable && (direction == PC_LEFT || direction == PC_RIGHT)) {
        if (direction != s->direction || now >= s->repeat_at) {
            if (!s->seeking) s->preview_ms = s->position_ms;
            s->preview_ms += direction == PC_LEFT ? -1000 : 1000;
            if (s->preview_ms < 0) s->preview_ms = 0;
            if (s->duration_ms > 0 && s->preview_ms >= s->duration_ms)
                s->preview_ms = s->duration_ms > 1000 ? s->duration_ms - 1000 : 0;
            s->repeat_at = now + (direction != s->direction ? 350000 : 150000);
            s->seeking = s->visible = 1;
        }
        s->commit_at = 0;
    } else if (s->seeking && !(s->jog_active && s->jog_engaged)) {
        if (!s->commit_at) s->commit_at = now + 400000;
        if (now >= s->commit_at) return PC_SEEK;
    }
    s->direction = direction;
    if (!s->paused && !s->seeking && !s->menu_open && now >= s->hide_at) s->visible = 0;
    return PC_NONE;
}
/* Analog stick jog-wheel scrubbing: push to the rim and rotate clockwise to
 * seek forward, counter-clockwise to seek backward; release to commit. */
static inline void pc_analog(PlaybackControls *s, int lx, int ly, int64_t now) {
    if (!s->armed || !s->seekable || s->menu_open) {
        s->jog_engaged = 0;
        s->jog_active = 0;
        s->jog_accum = 0.0f;
        s->jog_speed = 0.0f;
        return;
    }
    const int dx = lx - 128;
    const int dy = ly - 128;
    const int r2 = dx * dx + dy * dy;
    const int engage_r2 = 88 * 88;
    const int release_r2 = 64 * 64;
    if (!s->jog_engaged) {
        if (r2 < engage_r2) return;
        s->jog_engaged = 1;
        s->jog_active = 0;
        s->jog_angle = atan2f((float)dy, (float)dx);
        s->jog_accum = 0.0f;
        s->jog_speed = 0.0f;
        s->jog_last_us = now;
        return;
    }
    if (r2 < release_r2) {
        s->jog_engaged = 0;
        s->jog_active = 0;
        s->jog_accum = 0.0f;
        s->jog_speed = 0.0f;
        return;
    }
    const float pi = 3.14159265f;
    const float angle = atan2f((float)dy, (float)dx);
    float delta = angle - s->jog_angle;
    if (delta > pi) delta -= 2.0f * pi;
    else if (delta < -pi) delta += 2.0f * pi;
    s->jog_angle = angle;
    const int64_t dt_us = now - s->jog_last_us;
    s->jog_last_us = now;
    if (dt_us >= 5000 && dt_us <= 200000) {
        const float inst = fabsf(delta) / ((float)dt_us * 1e-6f);
        s->jog_speed = s->jog_speed * 0.7f + inst * 0.3f;
    }
    s->jog_accum += delta;
    const float activate_rad = 0.40f; /* ~23 deg deadband before scrubbing starts */
    const float step_rad = 0.20943951f; /* 12 deg = 30 steps per full turn */
    if (!s->jog_active) {
        if (fabsf(s->jog_accum) < activate_rad) return;
        s->jog_active = 1;
        s->jog_accum += s->jog_accum > 0.0f ? -activate_rad : activate_rad;
        if (!s->seeking) s->preview_ms = s->position_ms;
        s->seeking = 1;
        s->visible = 1;
        s->commit_at = 0;
    }
    while (fabsf(s->jog_accum) >= step_rad) {
        int64_t step_ms = 1000;
        if (s->jog_speed >= 16.0f) {
            const int64_t scaled = s->duration_ms > 0 ? (s->duration_ms / 150000) * 1000 : 0;
            step_ms = scaled > 4000 ? scaled : 4000;
        } else if (s->jog_speed >= 9.0f) {
            const int64_t scaled = s->duration_ms > 0 ? (s->duration_ms / 360000) * 1000 : 0;
            step_ms = scaled > 2000 ? scaled : 2000;
        }
        if (!s->seeking) s->preview_ms = s->position_ms;
        s->preview_ms += s->jog_accum > 0.0f ? step_ms : -step_ms;
        if (s->preview_ms < 0) s->preview_ms = 0;
        if (s->duration_ms > 0 && s->preview_ms >= s->duration_ms)
            s->preview_ms = s->duration_ms > 1000 ? s->duration_ms - 1000 : 0;
        s->jog_accum += s->jog_accum > 0.0f ? -step_rad : step_rad;
        s->seeking = 1;
        s->visible = 1;
        s->commit_at = 0;
    }
}
/* Only playback commands cross the decoder boundary. A selected quality
 * stays with the host, which stops this stream before opening another. */
static inline int pc_command(PlaybackControls *s, int action, int64_t now,
                             PspVideoCommand *command) {
    command->paused = s->paused;
    command->speed_pct = s->settings.speed_pct;
    if (action == PC_SEEK && s->seekable) {
        command->seek = 1;
        command->seek_ms = s->preview_ms;
        s->seeking = 0;
        s->visible = 1;
        s->hide_at = now + 3000000;
    } else if (action == PC_QUALITY) {
        command->stop = 1;
        return s->settings.qualities[s->quality_index];
    } else if (action == PC_EXIT) {
        command->stop = 1;
    }
    return 0;
}
#endif
