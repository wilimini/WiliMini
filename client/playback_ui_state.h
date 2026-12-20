#ifndef WILI_PLAYBACK_UI_STATE_H
#define WILI_PLAYBACK_UI_STATE_H
#include <stdint.h>

typedef struct {
    int quality, quality_count, qualities[3];
    int danmaku_enabled, danmaku_density, danmaku_opacity;
    int subtitle_track, subtitle_count; /* 0 is off; tracks are 1-based. */
    int speed_pct; /* Playback speed percent (50, 75, 100, 125, 150, 200; 0 -> 100). */
} PspVideoSettings;
typedef struct {
    int64_t position_ms, duration_ms, preview_ms;
    int paused, controls_visible, seeking, seekable, buffering;
    int menu_open, menu_row, quality_preview;
    PspVideoSettings settings;
    int startup_stage;
    int menu_value; /* Preview only; settings retain applied values until confirmation. */
} PlaybackUiStatus;
#endif
