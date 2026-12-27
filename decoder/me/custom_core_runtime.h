#ifndef WILI_CUSTOM_CORE_RUNTIME_H
#define WILI_CUSTOM_CORE_RUNTIME_H
#include <stdint.h>
#include "me_bridge.h"

enum {
    CORE_IDLE = 0,
    CORE_JOB = 1,
    CORE_STOP = 2,
    CORE_SYNC_CACHE = 3,
    CORE_SET_CLOCK = 4
};
enum { CORE_STARTING = 0, CORE_READY = 1, CORE_RUNNING = 2, CORE_STOPPED = 3 };
typedef struct { unsigned command, state; int result; unsigned rpc_count; } CustomCoreStatus;
typedef struct { unsigned image_bytes, reset, ram, high, low; } CustomCoreBoot;

static inline uintptr_t customCoreUncachedAddress(uintptr_t address)
{
    /* Kernel modules may be relocated to a physical or cached kernel address. */
    return (address & 0x1fffffffu) | 0xa0000000u;
}
int customCoreStart(uint32_t entry, CustomCoreBoot *boot);
void customCoreSetEntry(uint32_t entry);
void customCoreSyncCache(void);
void customCoreSubmit(MeJob *job);
void customCoreSetClock(uint32_t cpu_num, uint32_t cpu_den, uint32_t bus_num, uint32_t bus_den);
void customCoreStop(void);
void customCoreHoldReset(void);
void customCoreReleaseReset(void);
CustomCoreStatus customCoreStatus(void);
void customCoreRestore(void);
#endif
