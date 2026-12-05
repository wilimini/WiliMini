#ifndef WILI_SYS_H
#define WILI_SYS_H

#ifdef __cplusplus
extern "C" {
#endif

enum {
    WILI_TV_CABLE_NONE = 0,
    WILI_TV_CABLE_COMPOSITE = 1, /* Composite / S-Video AV cable */
    WILI_TV_CABLE_COMPONENT = 2  /* Component / D-Terminal / HDMI adapter */
};

enum {
    WILI_TV_OUT_OFF = 0,
    WILI_TV_OUT_COMPOSITE_INTERLACED = 1,  /* Composite/S-Video 720x503i */
    WILI_TV_OUT_COMPONENT_PROGRESSIVE = 2, /* Component/D-Terminal 720x480p */
    WILI_TV_OUT_COMPONENT_INTERLACED = 3   /* Component/D-Terminal 720x503i */
};

/* Returns PSP hardware main volume (0..30) via sceImpose_driver, or < 0 if
 * unavailable. When muted is non-NULL, stores 1 if hardware mute is active
 * and 0 otherwise. */
int wiliSysGetVolume(int *muted);

/* Detects whether an external TV-out cable is connected on TV-capable models
 * (PSP-2000/3000/Go). Returns WILI_TV_CABLE_NONE (0) on PSP-1000, PSP Street,
 * emulators, or when no video cable is attached; WILI_TV_CABLE_COMPOSITE (1)
 * for composite/S-Video; WILI_TV_CABLE_COMPONENT (2) for component/D-Terminal. */
int wiliSysCheckTvCable(void);

/* Switches DVE hardware output mode using one of WILI_TV_OUT_*. Pass
 * WILI_TV_OUT_OFF (0) to restore the built-in 480x272 LCD. Unlocks 4 MiB EDRAM
 * before enabling 720x480 output. Returns >= 0 on success, < 0 on failure. */
int wiliSysSetTvOut(int tv_mode);

/* Sets an optional absolute file path for synchronous kernel-side TV-out
 * diagnostic tracing (opened/appended/closed per step so a hard freeze
 * preserves the last reached checkpoint). Pass NULL or "" to disable. */
void wiliSysSetTvTracePath(const char *path);

#ifdef __cplusplus
}
#endif

#endif
