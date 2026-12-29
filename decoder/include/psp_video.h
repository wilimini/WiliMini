#ifndef PSP_VIDEO_H
#define PSP_VIDEO_H
/* No FFmpeg or UI types cross this boundary. Call on a VFPU-enabled thread.
 * The ME bridge PRX must be loaded before native playback, including PPSSPP.
 * BILI_PPSSPP_SCE_MPEG enables the optional emulator HLE backend instead.
 * One player at a time. */
#include <stdint.h>
typedef enum {
    PSP_VIDEO_BACKEND_NATIVE_ME = 0,
    PSP_VIDEO_BACKEND_PPSSPP_SCE_MPEG = 1
} PspVideoBackend;
typedef enum {
    PSP_VIDEO_CANCEL_CIRCLE = 0,
    PSP_VIDEO_CANCEL_CROSS = 1
} PspVideoCancelButton;
/* Native playback presents YUV420P frames, converted by the presenter's GE
 * path. RGBA8888 is only produced by the PPSSPP sceMpeg diagnostic backend. */
typedef enum {
    PSP_VIDEO_PIXEL_FORMAT_RGBA8888 = 1,
    PSP_VIDEO_PIXEL_FORMAT_YUV420P = 2
} PspVideoPixelFormat;
/* A decoded frame for PSP_VIDEO_PIXEL_FORMAT_YUV420P. Strides are multiples
 * of 16 bytes; planes stay valid until present() returns. */
typedef struct {
    const uint8_t *planes[3];
    int strides[3];
    int width;
    int height;
} PspVideoYuvFrame;
typedef struct {
    void *opaque;
    int64_t size; /* -1 denotes a live, non-seekable source. */
    /* Random access, called concurrently by video and audio. May block until
     * the requested range is available. Return bytes, zero at EOF, or a
     * negative value on failure. */
    int (*read_at)(void *opaque,int64_t offset,void *buffer,int bytes);
    void (*cancel)(void *opaque); /* interrupt pending reads; must not block */
    void (*first_frame)(void *opaque); /* first decoded frame queued */
    /* Temporarily interrupt outstanding reads for seek, without stopping the
     * download. Called with 0 only after all old readers have joined. */
    void (*interrupt_reads)(void *opaque, int interrupted);
} PspVideoSource;
typedef struct {
    int quality, quality_count, qualities[3];
    int danmaku_enabled, danmaku_density, danmaku_opacity;
    int subtitle_track, subtitle_count; /* 0 is off; tracks are 1-based. */
    int speed_pct; /* Playback speed percent (50, 75, 100, 125, 150, 200; 0 -> 100). */
} PspVideoSettings;
typedef enum {
    PSP_VIDEO_EXIT_NONE = 0,
    PSP_VIDEO_EXIT_RELATED = 1,
    PSP_VIDEO_EXIT_COMMENTS = 2,
    PSP_VIDEO_EXIT_ACTIONS = 3,
    PSP_VIDEO_EXIT_SPACE = 4,
    PSP_VIDEO_EXIT_LATER = 5,
    PSP_VIDEO_EXIT_MUSIC = 6
} PspVideoExitAction;
typedef struct {
    int64_t position_ms, duration_ms, preview_ms;
    int paused, controls_visible, seeking, seekable, buffering;
    int menu_open, menu_row, quality_preview;
    PspVideoSettings settings;
    int startup_stage;
    int menu_value; /* Preview only; settings retain applied values until confirmation. */
    int mini_mode;        /* 1 = embedded vertical NewPipe-style Detail page, 0 = fullscreen */
    int mini_focus;       /* 0 = expanded header at top, 1 = scrolled down into content sheet */
    int mini_selected;    /* 0-based selected index in [推荐] related list */
    int mini_tab;         /* -1 = 合集 (if has_collection), 0 = 简介, 1 = 评论, 2 = 推荐 */
    int mini_desc_scroll; /* scroll line offset inside [简介] tab */
    int mini_comment_selected; /* 0-based selected index in [评论] live comment list */
    int mini_comment_expanded; /* 1 = inline expanded comment + sub-replies right under video */
    int mini_comment_detail_scroll; /* scroll offset inside expanded comment + replies */
    int mini_action;      /* 0=全屏, 1=赞, 2=币, 3=收藏, 4=音乐 (when mini_focus == 0) */
    int mini_like_hold_pct;  /* 0..100 long-press triple-like charge progress */
    int mini_like_pulse_pct; /* 100..0 completion burst animation progress */
    int mini_like_pulse_kind;/* 1=single like, 2=triple like */
    int mini_like_seq;       /* monotonic counter incremented on inline like/triple trigger */
    int mini_like_cmd;       /* 1=toggle like, 2=triple like */
} PspVideoStatus;
typedef struct {
    void *opaque;
    /* Called only by the presentation owner, after ME has finished the frame.
     * pixels is a PspVideoYuvFrame for YUV420P, or a 512x272 RGBA8888 image.
     * NULL pixels means redraw the last clean frame (pause/OSD). Finish
     * reading pixels before returning; never retain a queue slot. This
     * callback owns DMA, GE completion and scanout switching. No network or
     * disk I/O. */
    int (*present)(void *opaque, const void *pixels, PspVideoPixelFormat format,
                   const PspVideoStatus *status);
    void (*update_settings)(void *opaque, PspVideoSettings *settings);
    int (*mini_comment_count)(void *opaque);
} PspVideoPresenter;
typedef struct {
    const char *path;     /* seekable local MP4, unused when source is set */
    const char *log_root; /* existing directory for results/run-NNN */
    int sample;          /* diagnostic: stop after 300 measured frames */
    const PspVideoSource *source; /* optional seekable video/muxed source */
    /* Optional separate audio source. NULL reuses source, preserving the
     * progressive MP4 path; DASH supplies independent video and audio URLs. */
    const PspVideoSource *audio_source;
    int64_t start_ms; /* VOD resume position; live sources must start at zero. */
    /* Decoded frames queued for presentation: 0 keeps the default 8;
     * otherwise 2, 4 or 8. Each queued frame keeps its decoder picture. */
    int buffer_frames;
    /* 0 (default) decodes all frames (AVDISCARD_DEFAULT) for full frame rate;
     * nonzero skips non-reference frames (AVDISCARD_NONREF) to save CPU. */
    int skip_nonref_frames;
    /* Desired CPU clock in MHz (133..333); 0 keeps the default 333/166 MHz. */
    int cpu_mhz;
    PspVideoBackend backend;
    PspVideoCancelButton cancel_button; /* 0 keeps Circle as the default. */
    int diagnostic_profile; /* Nonzero enables sampled H.264 timings; adds overhead. */
    const PspVideoPresenter *presenter; /* required by the native backend */
    int start_paused;
    int start_mini;        /* 1 = start in Plan C Detail mini-player mode (LCD only) */
    int allow_mini_return; /* 1 = Back from fullscreen shrinks back to Detail mini-player */
    int related_count;     /* number of related videos selectable in mini-player */
    int has_collection;    /* 1 = show [合集] tab to the left of [简介] */
    const PspVideoSettings *settings;
    /* Optional host cancellation flag; remains valid until play returns.
     * Publish with an atomic store. Controller thread owns source cancellation. */
    const volatile int *cancel_requested;
} PspVideoOptions;
typedef enum {
    PSP_VIDEO_STAGE_NONE, PSP_VIDEO_STAGE_SETUP, PSP_VIDEO_STAGE_LOG,
    PSP_VIDEO_STAGE_ME_INIT, PSP_VIDEO_STAGE_ME_RENDER_INIT,
    PSP_VIDEO_STAGE_SOURCE, PSP_VIDEO_STAGE_VIDEO_INIT,
    PSP_VIDEO_STAGE_AUDIO_INIT, PSP_VIDEO_STAGE_PLAY, PSP_VIDEO_STAGE_CLEANUP
} PspVideoStage;
const char *psp_video_stage_name(PspVideoStage stage);
typedef struct {
    int error, cancelled;
    unsigned frames, eof;
    PspVideoStage error_stage;
    int64_t position_ms; /* Last played media position, excluding decoder preroll. */
    unsigned seeks; /* in-session seeks completed */
    int seek_requested; /* legacy backend fallback; native seeks in session */
    int64_t seek_ms;
    int seek_paused;
    int quality_requested;
    int exit_action;      /* PspVideoExitAction requested from mini-player */
    int related_index;    /* selected related item when exit_action == PSP_VIDEO_EXIT_RELATED */
    int exited_from_mini; /* 1 when user pressed Back directly from Detail mini-player */
    /* Negative when ME teardown could not establish safe firmware restoration.
     * This error survives cancellation; the host must not permit suspend. */
    int cleanup_error;
    PspVideoSettings settings;
} PspVideoResult;
int psp_video_play(const PspVideoOptions *options, PspVideoResult *result);
void psp_video_stop(void);
/* ME_BACKEND_* of the bridge PRX loaded by the bootstrap, or -1 when native
 * ME is not in use. Call only after the bootstrap's bridge load succeeded. */
int psp_video_me_backend(void);
/* Set PSP SC CPU/bus clock and matching ME CPU/bus clock (133..333 MHz). */
int psp_video_set_cpu_clock(int cpu_mhz);
#endif
