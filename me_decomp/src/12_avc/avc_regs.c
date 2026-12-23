#include "me_types.h"

extern const u32 avc_bank_shift_table[4];
extern u32 avc_get_dpb_base_units(void);
extern void avc_hw_timeout_error(u32 code);

/* Helper for avc_rd/avc_wr with explicit register encoding when needed */
static inline u32 avc_rd_0200(void) {
    u32 v;
    __asm__ volatile(".word 0x68e50200" : "=r"(v) :: "memory");
    return v;
}

// @target 0x88366f64 0x4c avc_encode_stream_dma_addr
u32 avc_encode_stream_dma_addr(void *ctx, u32 addr)
{
    u32 q = addr >> 4;
    u32 r = ((q & 0x7fe0u) << 1) | (q & 0x3001fu) | ((q & 0x8000u) >> 10);
    if (addr > 0x3fffffu) {
        r |= 0x40000u;
    }
    return r;
}

// @target 0x88366fb0 0x90 avc_edram_unit_to_phys_addr
u32 avc_edram_unit_to_phys_addr(u8 *ctx, u32 unit_addr, u32 bank)
{
    u32 is_ram = unit_addr & 0x40000u;
    u32 hi = unit_addr & 0x30000u;
    u32 mid = (unit_addr >> 1) & 0x7fffu;
    u32 b = bank & 0xffu;
    u32 mode = 0;

    if (!is_ram) {
        mode = *(u32 *)(ctx + 0x8304);
        if (mode != 0) {
            if (mode == 3) {
                hi = 0;
                mid = (unit_addr >> 1) & 0x1ffffu;
            } else {
                hi = unit_addr & 0x20000u;
                mid = (unit_addr >> 1) & 0xffffu;
            }
        }
    }

    u32 res = ((hi | mid) << 4) + (b << avc_bank_shift_table[mode]);
    if (is_ram) {
        res |= *(u32 *)(ctx + 0x8300);
    }
    return res;
}

typedef struct AvcEdramPoolEntry {
    u32 id;
    u32 base_units;
    u32 step_units;
    u32 num_slots;
    u32 flags;
} AvcEdramPoolEntry;

// @target 0x88367040 0x54 avc_set_pool_5_or_6_base
void avc_set_pool_5_or_6_base(void *ctx, AvcEdramPoolEntry *entry)
{
    while ((entry->id - 5u) >= 2u) {
        entry++;
    }
    entry->base_units = avc_get_dpb_base_units();
}

// @target 0x88367094 0x14 avc_set_dma_window_and_edram_mode
void avc_set_dma_window_and_edram_mode(u32 phys_addr, u32 edram_mode)
{
    register u32 r_mode __asm__("$5") = edram_mode;
    register u32 r_win __asm__("$2") = (phys_addr >> 22) << 16;
    __asm__ volatile(".word 0xb0e50112" :: "r"(r_mode) : "memory");
    __asm__ volatile(".word 0xb0e20111" :: "r"(r_win) : "memory");
}
