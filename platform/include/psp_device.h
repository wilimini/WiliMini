#ifndef PSP_DEVICE_H
#define PSP_DEVICE_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int model;
    unsigned total_free_memory;
    unsigned max_free_memory;
} PspDeviceInfo;

PspDeviceInfo psp_device_query(void);

/* Model 0 is PSP-1000 (24 MiB user RAM). Extended mode requires a >24 MiB
 * Partition 2 (High Memory enabled) and enough contiguous space for
 * wili_mini.prx, its dynamic heap, and system pools without rejecting
 * plugin-fragmented 52 MiB layouts. */
static inline int psp_device_use_extended_client(PspDeviceInfo device)
{
    return device.model > 0 &&
           device.total_free_memory >= 32u * 1024 * 1024 &&
           device.max_free_memory >= 26u * 1024 * 1024;
}

#ifdef __cplusplus
}
#endif

#endif
