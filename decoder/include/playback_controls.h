#ifndef WILI_PLAYBACK_CONTROLS_H
#define WILI_PLAYBACK_CONTROLS_H
#include <stdint.h>
#include <math.h>
#include "psp_video.h"
#include <string.h>

/* Platform-independent input and virtual clock. Caller serializes access. */
enum { PC_CONFIRM=1, PC_BACK=2, PC_PAUSE=4, PC_PANEL=8, PC_LEFT=16, PC_RIGHT=32, PC_REWIND=64, PC_FORWARD=128, PC_UP=256, PC_DOWN=512, PC_DANMAKU=1024, PC_SELECT=2048 };
enum { PC_NONE, PC_EXIT, PC_SEEK, PC_QUALITY, PC_ACTION };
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
    int64_t paused_at, paused_total, hide_at, repeat_at, commit_at;
    int jog_engaged, jog_active;
    float jog_angle, jog_accum, jog_speed;
    int64_t jog_last_us;
    int mini_mode, started_mini, mini_focus, mini_selected, related_count, exit_action;
    int mini_tab, mini_desc_scroll, mini_comment_selected, comment_count;
    int mini_comment_expanded, mini_comment_detail_scroll;
    int mini_action, has_collection;
    int mini_like_holding, mini_like_hold_consumed;
    int mini_like_hold_pct, mini_like_pulse_pct, mini_like_pulse_kind;
    int mini_like_seq, mini_like_cmd;
    int64_t mini_like_hold_start, mini_like_pulse_until;
    unsigned mini_vdir;
    int64_t mini_vrepeat_at;
} PlaybackControls;
static inline int64_t pc_clock(const PlaybackControls *s, int64_t now) {
    return (s->paused ? s->paused_at : now) - s->paused_total;
}
static inline void pc_pause(PlaybackControls *s, int64_t now) {
    if (s->paused) s->paused_total += now - s->paused_at;
    else s->paused_at = now;
    s->paused = !s->paused;
}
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
    if (paused) pc_pause(s, now);
}
static inline int pc_input(PlaybackControls *s, unsigned buttons, int64_t now) {
    if (!s->armed) {
        s->previous = buttons;
        if (!buttons) s->armed = 1;
        return PC_NONE;
    }
    unsigned pressed = buttons & ~s->previous;
    s->previous = buttons;
    if (s->mini_mode) {
        if (s->mini_like_pulse_until > now) {
            const int64_t total = s->mini_like_pulse_kind == 2 ? 700000 : 350000;
            const int64_t rem = s->mini_like_pulse_until - now;
            int pct = (int)((rem * 100) / total);
            if (pct > 100) pct = 100;
            if (pct < 0) pct = 0;
            s->mini_like_pulse_pct = pct;
        } else {
            s->mini_like_pulse_pct = 0;
            s->mini_like_pulse_kind = 0;
            s->mini_like_pulse_until = 0;
        }
        if (pressed & PC_BACK) {
            if (s->mini_comment_expanded) {
                s->mini_comment_expanded = 0;
                s->mini_comment_detail_scroll = 0;
                return PC_NONE;
            }
            s->exit_action = PSP_VIDEO_EXIT_NONE;
            return PC_EXIT;
        }
        if (pressed & PC_PAUSE) {
            pc_pause(s, now);
            return PC_NONE;
        }
        /* Landscape-native continuous vertical flow:
         * - L / R purely switch bottom tabs: [合集(-1)] <-> 简介(0) <-> 评论(1) <-> 推荐(2)
         * - LEFT / RIGHT at top (mini_focus == 0) move focus across [全屏 | 赞 | 币 | 收藏 | 音乐];
         *   while scrolled down (mini_focus == 1), LEFT / RIGHT also switch tabs cleanly
         * - SELECT starts audio-only Music Player; DOWN/UP collapse & expand header */
        const int min_tab = s->has_collection ? -1 : 0;
        if (pressed & PC_FORWARD) {
            if (s->mini_tab < 2) {
                ++s->mini_tab;
                s->mini_comment_expanded = 0;
                s->mini_comment_detail_scroll = 0;
            }
            return PC_NONE;
        }
        if (pressed & PC_REWIND) {
            if (s->mini_tab > min_tab) {
                --s->mini_tab;
                s->mini_comment_expanded = 0;
                s->mini_comment_detail_scroll = 0;
            }
            return PC_NONE;
        }
        if (pressed & PC_RIGHT) {
            if (!s->mini_focus) {
                if (s->mini_action < 4) ++s->mini_action;
            } else if (s->mini_tab < 2) {
                ++s->mini_tab;
                s->mini_comment_expanded = 0;
                s->mini_comment_detail_scroll = 0;
            }
            return PC_NONE;
        }
        if (pressed & PC_LEFT) {
            if (!s->mini_focus) {
                if (s->mini_action > 0) --s->mini_action;
            } else if (s->mini_tab > min_tab) {
                --s->mini_tab;
                s->mini_comment_expanded = 0;
                s->mini_comment_detail_scroll = 0;
            }
            return PC_NONE;
        }
        if (pressed & PC_SELECT) {
            s->exit_action = PSP_VIDEO_EXIT_MUSIC;
            return PC_ACTION;
        }
        if (pressed & PC_DANMAKU) {
            s->exit_action = PSP_VIDEO_EXIT_LATER;
            return PC_ACTION;
        }
        if (pressed & PC_PANEL) {
            s->exit_action = PSP_VIDEO_EXIT_SPACE;
            return PC_ACTION;
        }
        unsigned vdir = buttons & (PC_UP | PC_DOWN);
        if (vdir) {
            if (vdir != s->mini_vdir || now >= s->mini_vrepeat_at) {
                if (vdir == PC_DOWN) {
                    if (!s->mini_focus) {
                        s->mini_focus = 1;
                    } else if (s->mini_tab == 0) {
                        if (s->mini_desc_scroll < 40) ++s->mini_desc_scroll;
                    } else if (s->mini_tab == 1) {
                        if (s->mini_comment_expanded) {
                            if (s->mini_comment_detail_scroll < 32) ++s->mini_comment_detail_scroll;
                        } else if (s->mini_comment_selected + 1 < s->comment_count) {
                            ++s->mini_comment_selected;
                        }
                    } else if (s->mini_tab == 2) {
                        if (s->mini_selected + 1 < s->related_count) ++s->mini_selected;
                    }
                } else { /* PC_UP */
                    if (s->mini_focus) {
                        if (s->mini_tab == 0) {
                            if (s->mini_desc_scroll > 0) --s->mini_desc_scroll;
                            else s->mini_focus = 0;
                        } else if (s->mini_tab == 1) {
                            if (s->mini_comment_expanded) {
                                if (s->mini_comment_detail_scroll > 0) --s->mini_comment_detail_scroll;
                                else s->mini_comment_expanded = 0;
                            } else if (s->mini_comment_selected > 0) {
                                --s->mini_comment_selected;
                            } else {
                                s->mini_focus = 0;
                            }
                        } else if (s->mini_tab == 2) {
                            if (s->mini_selected > 0) --s->mini_selected;
                            else s->mini_focus = 0;
                        }
                    }
                }
                s->mini_vrepeat_at = now + (vdir != s->mini_vdir ? 300000 : 130000);
            }
        }
        s->mini_vdir = vdir;
        if (!s->mini_focus && s->mini_action == 1) {
            if (buttons & PC_CONFIRM) {
                if (!s->mini_like_holding && !s->mini_like_hold_consumed) {
                    s->mini_like_holding = 1;
                    s->mini_like_hold_start = now;
                    s->mini_like_hold_pct = 0;
                } else if (s->mini_like_holding) {
                    const int64_t elapsed = now >= s->mini_like_hold_start ? (now - s->mini_like_hold_start) : 0;
                    if (elapsed >= 1200000) {
                        s->mini_like_holding = 0;
                        s->mini_like_hold_consumed = 1;
                        s->mini_like_hold_pct = 0;
                        s->mini_like_cmd = 2;
                        ++s->mini_like_seq;
                        s->mini_like_pulse_kind = 2;
                        s->mini_like_pulse_until = now + 700000;
                        s->mini_like_pulse_pct = 100;
                    } else if (elapsed >= 220000) {
                        int pct = (int)(((elapsed - 220000) * 100) / 980000);
                        if (pct < 1) pct = 1;
                        if (pct > 100) pct = 100;
                        s->mini_like_hold_pct = pct;
                    }
                }
            } else {
                if (s->mini_like_holding) {
                    const int64_t elapsed = now >= s->mini_like_hold_start ? (now - s->mini_like_hold_start) : 0;
                    s->mini_like_holding = 0;
                    s->mini_like_hold_pct = 0;
                    if (elapsed < 300000) {
                        s->mini_like_cmd = 1;
                        ++s->mini_like_seq;
                        s->mini_like_pulse_kind = 1;
                        s->mini_like_pulse_until = now + 350000;
                        s->mini_like_pulse_pct = 100;
                    }
                }
                s->mini_like_hold_consumed = 0;
            }
        } else {
            s->mini_like_holding = 0;
            s->mini_like_hold_pct = 0;
            if (!(buttons & PC_CONFIRM)) s->mini_like_hold_consumed = 0;
        }
        if (pressed & PC_CONFIRM) {
            if (s->mini_tab == -1 && s->has_collection) {
                s->exit_action = PSP_VIDEO_EXIT_ACTIONS;
                return PC_ACTION;
            }
            if (!s->mini_focus) {
                if (s->mini_action == 1) {
                    return PC_NONE; /* Short-press like / long-press triple handled above. */
                }
                if (s->mini_action == 2 || s->mini_action == 3) {
                    s->exit_action = PSP_VIDEO_EXIT_ACTIONS;
                    return PC_ACTION;
                }
                if (s->mini_action == 4) {
                    s->exit_action = PSP_VIDEO_EXIT_MUSIC;
                    return PC_ACTION;
                }
                /* Expand smoothly into fullscreen without restarting the decoder. */
                s->mini_mode = 0;
                s->visible = 1;
                s->hide_at = now + 3000000;
                return PC_NONE;
            }
            if (s->mini_tab == 2 && s->related_count > 0) {
                s->exit_action = PSP_VIDEO_EXIT_RELATED;
                return PC_ACTION;
            }
            if (s->mini_tab == 1 && s->comment_count > 0) {
                /* Expand/collapse full comment & sub-replies inline without stopping playback! */
                s->mini_comment_expanded = !s->mini_comment_expanded;
                s->mini_comment_detail_scroll = 0;
                return PC_NONE;
            }
            /* Expand smoothly into fullscreen without restarting the decoder. */
            s->mini_mode = 0;
            s->visible = 1;
            s->hide_at = now + 3000000;
            return PC_NONE;
        }
        s->direction = 0;
        return PC_NONE;
    }
    unsigned direction = buttons & (PC_LEFT | PC_RIGHT);
    if (pressed & PC_BACK) {
        if (s->menu_open) { s->menu_open--; s->visible = s->menu_open != PC_PLAYING; s->hide_at = now + 3000000; return PC_NONE; }
        if (!s->seeking) {
            if (s->started_mini) {
                /* Shrink smoothly back to Plan C Detail mini-player. */
                s->mini_mode = 1;
                s->mini_focus = 0;
                s->visible = 0;
                s->direction = 0;
                return PC_NONE;
            }
            return PC_EXIT;
        }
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
        if (pressed & PC_PAUSE) pc_pause(s, now);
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
        if (pressed & PC_PAUSE) pc_pause(s, now);
        s->direction = 0;
        return PC_NONE;
    }
    if (pressed & (PC_CONFIRM | PC_PAUSE)) {
        if (s->seeking) return PC_SEEK;
        pc_pause(s, now);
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
    if (!s->armed || !s->seekable || s->menu_open || s->mini_mode) {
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
#endif
