#include "../decoder/include/playback_controls.h"
#include <assert.h>
#include <stdio.h>
static void init(PlaybackControls *s) {
    pc_init(s, 1000000, 0);
    pc_input(s, 0, 1000000);
    s->seekable = 1; s->duration_ms = 60000; s->position_ms = 20000;
}
int main(void) {
    PlaybackControls s;
    pc_init(&s, 1000000, 0);
    assert(pc_input(&s, PC_CONFIRM, 1000000) == PC_NONE && !s.paused);
    assert(pc_input(&s, PC_LEFT, 1100000) == PC_NONE && !s.seeking);
    pc_input(&s, 0, 1200000);
    pc_input(&s, PC_PAUSE, 2000000);
    assert(s.paused && pc_clock(&s, 9000000) == 2000000);
    pc_input(&s, PC_PAUSE, 8000000); assert(s.paused);
    pc_input(&s, 0, 9000000);
    pc_input(&s, PC_PAUSE, 10000000);
    assert(!s.paused && pc_clock(&s, 11000000) == 3000000);
    init(&s);
    pc_input(&s, PC_RIGHT, 1100000); assert(s.preview_ms == 21000);
    pc_input(&s, PC_RIGHT, 1200000); assert(s.preview_ms == 21000);
    pc_input(&s, PC_RIGHT, 1450000); assert(s.preview_ms == 22000);
    assert(pc_input(&s, 0, 1500000) == PC_NONE);
    assert(pc_input(&s, 0, 1900000) == PC_SEEK);
    init(&s); pc_input(&s, PC_LEFT, 1100000);
    assert(pc_input(&s, PC_BACK, 1200000) == PC_NONE && !s.seeking);
    pc_input(&s, 0, 1300000);
    assert(pc_input(&s, PC_BACK, 1400000) == PC_EXIT);
    init(&s); s.position_ms = 59000;
    pc_input(&s, PC_RIGHT, 1100000); assert(s.preview_ms == 59000);
    init(&s); s.position_ms = 1000;
    pc_input(&s, PC_LEFT, 1100000); assert(s.preview_ms == 0);
    init(&s); s.seekable = 0;
    pc_input(&s, PC_RIGHT, 1100000); assert(!s.seeking);
    init(&s); pc_input(&s, 0, 5000000); assert(!s.visible);
    pc_input(&s, PC_PAUSE, 6000000); pc_input(&s, 0, 10000000);
    assert(s.visible && s.paused);
    init(&s);
    assert(pc_input(&s, PC_FORWARD, 1100000) == PC_SEEK && s.preview_ms == 30000);
    init(&s);
    assert(pc_input(&s, PC_REWIND, 1100000) == PC_SEEK && s.preview_ms == 10000);
    init(&s); s.settings.quality_count = 3; s.settings.qualities[1] = 32; s.settings.qualities[2] = 64;
    pc_input(&s, PC_PANEL, 1100000); pc_input(&s, PC_CONFIRM, 1200000);
    pc_input(&s, PC_RIGHT, 1300000); assert(s.quality_index == 0 && !s.seeking);
    pc_input(&s, PC_UP, 1400000); assert(s.quality_index == 1 && s.settings.quality == 16);
    pc_input(&s, PC_BACK, 1500000); pc_input(&s, PC_CONFIRM, 1600000);
    assert(s.quality_index == 0); // Cancel discards preview.
    pc_input(&s, PC_UP, 1700000); assert(pc_input(&s, PC_CONFIRM, 1800000) == PC_QUALITY);
    init(&s); s.settings.subtitle_count = 2;
    pc_input(&s, PC_PANEL, 1100000); pc_input(&s, PC_LEFT, 1200000);
    pc_input(&s, PC_CONFIRM, 1300000); pc_input(&s, PC_DOWN, 1400000);
    assert(s.menu_value == 1 && s.settings.subtitle_track == 0);
    pc_input(&s, PC_BACK, 1500000); pc_input(&s, PC_CONFIRM, 1600000);
    assert(s.menu_value == 0);
    pc_input(&s, PC_DOWN, 1700000); pc_input(&s, PC_CONFIRM, 1800000);
    assert(s.settings.subtitle_track == 1 && s.menu_open == PC_FOOTER);
    pc_input(&s, PC_LEFT, 1900000); pc_input(&s, PC_CONFIRM, 2000000);
    pc_input(&s, 0, 2100000); pc_input(&s, PC_CONFIRM, 2200000);
    assert(!s.settings.danmaku_enabled && s.menu_open == PC_MENU && s.menu_row == 1);
    pc_input(&s, PC_DOWN, 2300000); pc_input(&s, PC_CONFIRM, 2400000);
    assert(s.menu_open == PC_VALUES && s.menu_value == 1);
    pc_input(&s, PC_DOWN, 2500000); assert(s.settings.danmaku_density == 1 && s.menu_value == 2);
    pc_input(&s, PC_BACK, 2600000); assert(s.menu_open == PC_MENU);
    pc_input(&s, PC_CONFIRM, 2700000); assert(s.menu_value == 1);
    pc_input(&s, PC_DOWN, 2800000); pc_input(&s, PC_CONFIRM, 2900000);
    assert(s.settings.danmaku_density == 2 && s.menu_open == PC_MENU);
    pc_input(&s, PC_DOWN, 3000000); pc_input(&s, PC_CONFIRM, 3100000);
    pc_input(&s, PC_UP, 3200000); assert(s.settings.danmaku_opacity == 75);
    pc_input(&s, PC_CONFIRM, 3300000); assert(s.settings.danmaku_opacity == 50);
    pc_input(&s, PC_PANEL, 3400000); assert(s.menu_open == PC_PLAYING);

    /* Extended 4-item footer with playback speed enabled:
     * [Danmaku(1), Speed(5), Subtitles(4), Quality(0)].
     * Quality -> RIGHT wraps to Danmaku, Quality -> LEFT goes to Subtitles. */
    assert(pc_speed_normalize(0) == 100);
    assert(pc_speed_normalize(140) == 100);
    assert(pc_speed_normalize(150) == 150);
    assert(pc_speed_normalize(999) == 100);
    assert(pc_speed_index(50) == 0);
    assert(pc_speed_index(100) == 2);
    assert(pc_speed_index(200) == 5);
    assert(pc_speed_index(999) == 2);

    init(&s);
    s.speed_enabled = 1;
    s.settings.speed_pct = 100;
    pc_input(&s, PC_PANEL, 1100000);
    assert(s.menu_open == PC_FOOTER && s.menu_row == 0);
    pc_input(&s, PC_RIGHT, 1200000); assert(s.menu_row == 1); /* Quality -> Danmaku */
    pc_input(&s, 0, 1250000);
    pc_input(&s, PC_RIGHT, 1300000); assert(s.menu_row == 5); /* Danmaku -> Speed */
    pc_input(&s, 0, 1350000);
    pc_input(&s, PC_RIGHT, 1400000); assert(s.menu_row == 4); /* Speed -> Subtitles */
    pc_input(&s, 0, 1450000);
    pc_input(&s, PC_RIGHT, 1500000); assert(s.menu_row == 0); /* Subtitles -> Quality */
    pc_input(&s, PC_LEFT, 1600000); assert(s.menu_row == 4);  /* Quality -> Subtitles */
    pc_input(&s, 0, 1650000);
    pc_input(&s, PC_LEFT, 1700000); assert(s.menu_row == 5);  /* Subtitles -> Speed */
    pc_input(&s, PC_CONFIRM, 1800000);
    assert(s.menu_open == PC_MENU && s.menu_value == 2); /* 1.0x */
    pc_input(&s, PC_DOWN, 1900000);
    assert(s.menu_value == 3 && s.settings.speed_pct == 100); /* Preview only */
    pc_input(&s, PC_BACK, 2000000);
    assert(s.menu_open == PC_FOOTER && s.settings.speed_pct == 100);
    pc_input(&s, PC_CONFIRM, 2100000);
    assert(s.menu_value == 2);
    pc_input(&s, PC_DOWN, 2200000);
    pc_input(&s, 0, 2250000);
    pc_input(&s, PC_DOWN, 2300000);
    pc_input(&s, PC_CONFIRM, 2400000);
    assert(s.settings.speed_pct == 150 && s.menu_open == PC_FOOTER);

    /* Analog jog-wheel scrubbing: push to rim, rotate CW to seek forward,
     * CCW to seek backward, hold on rim without premature commit, release to commit. */
    init(&s);
    s.position_ms = 60000;
    s.duration_ms = 300000;
    int64_t t = 1100000;
    /* Pushing straight to rim without rotating must not trigger seeking. */
    pc_analog(&s, 128, 10, t);
    assert(s.jog_engaged && !s.seeking);
    assert(pc_input(&s, 0, t) == PC_NONE);
    /* Rotate clockwise 180 degrees in 18 steps of 10 deg (slow: 50ms/step). */
    for (int i = 1; i <= 18; ++i) {
        t += 50000;
        const double a = -1.5707963 + i * (3.14159265 / 18.0);
        const int lx = 128 + (int)(110.0 * cos(a));
        const int ly = 128 + (int)(110.0 * sin(a));
        pc_analog(&s, lx, ly, t);
        assert(pc_input(&s, 0, t) == PC_NONE);
    }
    assert(s.seeking && s.visible && s.preview_ms > 60000);
    const int64_t cw_ms = s.preview_ms;
    /* Holding at rim does not prematurely commit even after 1 second. */
    t += 1000000;
    pc_analog(&s, 128, 238, t);
    assert(pc_input(&s, 0, t) == PC_NONE && s.seeking);
    /* Rotate counter-clockwise 180 degrees back -> preview decreases. */
    for (int i = 1; i <= 18; ++i) {
        t += 50000;
        const double a = 1.5707963 - i * (3.14159265 / 18.0);
        const int lx = 128 + (int)(110.0 * cos(a));
        const int ly = 128 + (int)(110.0 * sin(a));
        pc_analog(&s, lx, ly, t);
        assert(pc_input(&s, 0, t) == PC_NONE);
    }
    assert(s.preview_ms < cw_ms);
    /* Releasing stick to center arms commit and fires PC_SEEK after 400ms. */
    t += 20000;
    pc_analog(&s, 128, 128, t);
    assert(!s.jog_engaged && pc_input(&s, 0, t) == PC_NONE);
    t += 400000;
    assert(pc_input(&s, 0, t) == PC_SEEK);

    /* Pressing PC_BACK while holding on rim cancels scrub cleanly. */
    init(&s);
    s.position_ms = 60000;
    s.duration_ms = 300000;
    t = 1100000;
    pc_analog(&s, 128, 10, t);
    for (int i = 1; i <= 6; ++i) {
        t += 50000;
        const double a = -1.5707963 + i * (3.14159265 / 18.0);
        pc_analog(&s, 128 + (int)(110.0 * cos(a)), 128 + (int)(110.0 * sin(a)), t);
        pc_input(&s, 0, t);
    }
    assert(s.seeking);
    t += 20000;
    assert(pc_input(&s, PC_BACK, t) == PC_NONE);
    assert(!s.seeking && !s.jog_active);

    /* Long video (2 hours): fast spin scales with duration (~5 turns across video). */
    init(&s);
    s.position_ms = 0;
    s.duration_ms = 7200000; /* 2 hours */
    t = 1100000;
    pc_analog(&s, 128, 10, t);
    for (int i = 1; i <= 36; ++i) {
        t += 10000; /* 10 deg per 10ms = ~17.5 rad/s fast spin */
        const double a = -1.5707963 + i * (3.14159265 / 18.0);
        pc_analog(&s, 128 + (int)(110.0 * cos(a)), 128 + (int)(110.0 * sin(a)), t);
        pc_input(&s, 0, t);
    }
    assert(s.seeking && s.preview_ms >= 600000); /* > 10 minutes in 1 fast turn */

    /* Continuous vertical NewPipe Detail controls: scroll collapse/expand, tab switching, fullscreen round-trip. */
    init(&s);
    s.mini_mode = 1;
    s.started_mini = 1;
    s.related_count = 4;
    s.comment_count = 5;
    s.mini_focus = 0;
    s.mini_tab = 0;
    s.mini_selected = 0;
    s.mini_comment_selected = 0;
    t = 1200000;
    /* Down collapses top player into reading mode (mini_focus = 1); second Down scrolls description. */
    assert(pc_input(&s, PC_DOWN, t) == PC_NONE);
    assert(s.mini_mode == 1 && s.mini_focus == 1 && s.mini_desc_scroll == 0);
    t += 50000; pc_input(&s, 0, t);
    t += 50000; assert(pc_input(&s, PC_DOWN, t) == PC_NONE);
    assert(s.mini_desc_scroll == 1);
    /* Right / Left switch tabs live while scrolled down: 详情(0) <-> 评论(1) <-> 推荐(2). */
    t += 50000; pc_input(&s, 0, t);
    t += 50000; assert(pc_input(&s, PC_RIGHT, t) == PC_NONE);
    assert(s.mini_tab == 1 && s.mini_focus == 1);
    t += 50000; pc_input(&s, 0, t);
    t += 50000; assert(pc_input(&s, PC_DOWN, t) == PC_NONE);
    assert(s.mini_comment_selected == 1 && s.mini_comment_expanded == 0);
    /* Confirm on 评论 expands comment + sub-replies INLINE (no separate screen, playback continues!). */
    t += 50000; pc_input(&s, 0, t);
    t += 50000; assert(pc_input(&s, PC_CONFIRM, t) == PC_NONE);
    assert(s.mini_comment_expanded == 1);
    t += 50000; pc_input(&s, 0, t);
    t += 50000; assert(pc_input(&s, PC_DOWN, t) == PC_NONE);
    assert(s.mini_comment_detail_scroll == 1);
    t += 50000; pc_input(&s, 0, t);
    t += 50000; assert(pc_input(&s, PC_BACK, t) == PC_NONE);
    assert(s.mini_comment_expanded == 0 && s.mini_mode == 1);
    t += 50000; pc_input(&s, 0, t);
    t += 50000; assert(pc_input(&s, PC_RIGHT, t) == PC_NONE);
    assert(s.mini_tab == 2);
    t += 50000; pc_input(&s, 0, t);
    t += 50000; assert(pc_input(&s, PC_DOWN, t) == PC_NONE);
    assert(s.mini_selected == 1);
    t += 50000; pc_input(&s, 0, t);
    t += 50000; assert(pc_input(&s, PC_CONFIRM, t) == PC_ACTION);
    assert(s.exit_action == PSP_VIDEO_EXIT_RELATED && s.mini_selected == 1);
    /* Up scrolls back to 0, then re-expands top theatre player (mini_focus = 0). */
    t += 50000; pc_input(&s, 0, t);
    t += 50000; assert(pc_input(&s, PC_UP, t) == PC_NONE);
    assert(s.mini_selected == 0 && s.mini_focus == 1);
    t += 50000; pc_input(&s, 0, t);
    t += 50000; assert(pc_input(&s, PC_UP, t) == PC_NONE);
    assert(s.mini_focus == 0);
    /* Confirm at top expands smoothly to fullscreen; Back shrinks back to vertical Detail. */
    t += 50000; pc_input(&s, 0, t);
    t += 50000; assert(pc_input(&s, PC_CONFIRM, t) == PC_NONE);
    assert(s.mini_mode == 0 && s.visible == 1);
    t += 50000; pc_input(&s, 0, t);
    t += 50000; assert(pc_input(&s, PC_BACK, t) == PC_NONE);
    assert(s.mini_mode == 1 && s.mini_focus == 0);
    /* L/R switch tabs including [合集(-1)] left of [简介(0)]; LEFT/RIGHT at top selects triple actions; SELECT opens Music. */
    s.has_collection = 1;
    s.mini_tab = 0;
    s.mini_focus = 0;
    s.mini_action = 0;
    t += 50000; pc_input(&s, 0, t);
    t += 50000; assert(pc_input(&s, PC_REWIND, t) == PC_NONE);
    assert(s.mini_tab == -1);
    t += 50000; pc_input(&s, 0, t);
    t += 50000; assert(pc_input(&s, PC_FORWARD, t) == PC_NONE);
    assert(s.mini_tab == 0);
    t += 50000; pc_input(&s, 0, t);
    t += 50000; assert(pc_input(&s, PC_RIGHT, t) == PC_NONE);
    assert(s.mini_action == 1);
    /* Short press on Like triggers inline like toggle without exiting playback. */
    t += 50000; pc_input(&s, 0, t);
    t += 50000; assert(pc_input(&s, PC_CONFIRM, t) == PC_NONE);
    assert(s.mini_like_holding == 1 && s.mini_like_hold_pct == 0 && s.mini_like_seq == 0);
    t += 120000; assert(pc_input(&s, 0, t) == PC_NONE);
    assert(s.mini_like_seq == 1 && s.mini_like_cmd == 1 && s.mini_like_pulse_kind == 1);
    /* Mid-hold release cancels triple-like charge without toggling like. */
    t += 400000; pc_input(&s, 0, t);
    t += 50000; assert(pc_input(&s, PC_CONFIRM, t) == PC_NONE);
    t += 600000; assert(pc_input(&s, PC_CONFIRM, t) == PC_NONE);
    assert(s.mini_like_hold_pct > 20 && s.mini_like_hold_pct < 80);
    t += 50000; assert(pc_input(&s, 0, t) == PC_NONE);
    assert(s.mini_like_hold_pct == 0 && s.mini_like_seq == 1);
    /* Full 1.2s long-press triggers inline triple-like with completion pulse. */
    t += 50000; assert(pc_input(&s, PC_CONFIRM, t) == PC_NONE);
    t += 700000; assert(pc_input(&s, PC_CONFIRM, t) == PC_NONE);
    assert(s.mini_like_hold_pct >= 45 && s.mini_like_seq == 1);
    t += 550000; assert(pc_input(&s, PC_CONFIRM, t) == PC_NONE);
    assert(s.mini_like_seq == 2 && s.mini_like_cmd == 2 && s.mini_like_pulse_kind == 2 && s.mini_like_pulse_pct == 100);
    t += 50000; pc_input(&s, 0, t);
    /* Coin tile still opens VideoActions. */
    t += 50000; assert(pc_input(&s, PC_RIGHT, t) == PC_NONE);
    assert(s.mini_action == 2);
    t += 50000; pc_input(&s, 0, t);
    t += 50000; assert(pc_input(&s, PC_CONFIRM, t) == PC_ACTION);
    assert(s.exit_action == PSP_VIDEO_EXIT_ACTIONS);
    t += 50000; pc_input(&s, 0, t);
    t += 50000; assert(pc_input(&s, PC_SELECT, t) == PC_ACTION);
    assert(s.exit_action == PSP_VIDEO_EXIT_MUSIC);
    t += 50000; pc_input(&s, 0, t);
    t += 50000; assert(pc_input(&s, PC_BACK, t) == PC_EXIT);
    assert(s.exit_action == PSP_VIDEO_EXIT_NONE && s.mini_mode == 1);

    puts("playback controls: PASS");
}
