#ifndef WILI_SYS_H
#define WILI_SYS_H

#ifdef __cplusplus
extern "C" {
#endif

/* Returns PSP hardware main volume (0..30) via sceImpose_driver, or < 0 if
 * unavailable. When muted is non-NULL, stores 1 if hardware mute is active
 * and 0 otherwise. */
int wiliSysGetVolume(int *muted);

#ifdef __cplusplus
}
#endif

#endif
