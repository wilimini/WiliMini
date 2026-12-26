#ifndef PSP_ME_AVC_MC_H
#define PSP_ME_AVC_MC_H

#include "mefp_shared.h"

/* Standalone PSP AVC ASIC Bank 0x04xx Motion Compensation engine for the
 * Custom Core ME worker. Uses Mode 1 ME EDRAM dual-bank tiled layout
 * (1 MiB/bank; byte_addr = slot_16b * 8 + bank * bank_stride). */

typedef struct __attribute__((aligned(64))) {
    int      active;
    /* 1 = PSP-1000 register model (Sony's meimg driver; Tachyon <= 0x004FFFFF):
     * four reference pictures per frame, each programmed as four explicit
     * EDRAM addresses in 0x0403..0x0412, and per-MB reference selection
     * nibble-packed into 0x0440 only. 0 = PSP-2000 and later (me_t2img):
     * base/step DPB in 0x0403..0x0406, byte-packed 0x0440/0x0450.
     * See docs/me-firmware-661-avc-analysis.md section 4. */
    int      legacy_dpb;
    uint32_t old50, old54, old5c;
    uint32_t oldbc30, oldbc34, oldbc38, oldbc40, oldbc44;
    uint32_t old00, old20, old30, old40, old70;

    /* Current EDRAM DPB geometry */
    int      has_4mb;         /* 1 = 4 MiB physical ME EDRAM (Mode 5, 2 MiB/bank) */
    uint32_t bank_stride;     /* 0x100000 (Mode 1) or 0x200000 (Mode 5) */
    uint32_t last_fallback_seq;
    int      mb_w, mb_h;
    int      max_slots;       /* total DPB slots per bank */
    int      has_chroma;      /* 1 = full Y+C slots, 0 = luma slots with shared dummy C */
    uint32_t y_base_16b;
    uint32_t y_step_16b;      /* half-bank step (even->odd rows) */
    uint32_t c_base_16b;
    uint32_t c_step_16b;
    int      last_out_slot;   /* EDRAM output slot for fused per-MB readback / write-through */
    uint32_t _pad0;
    uint64_t row_cached_mask; /* bit mb_y = 1 if any MB in row mb_y needs cached cur_y/cb/cr */
    uint32_t _pad[9];         /* keep 64-byte cache-line multiple */

    /* Cached reference frame Y pointers mapped to EDRAM DPB slot index */
    const uint8_t *slot_y[8];
    uint32_t       slot_age[8];
    uint32_t       age_counter;

    /* Per-MB bitmask of Inter MBs completed by hardware MC in the current frame */
    uint32_t       mb_done_bits[(MEFP_MAX_MBS + 31) / 32];
} MeAvcMcState;

_Static_assert(sizeof(MeAvcMcState) % 64 == 0, "MeAvcMcState must occupy full 64-byte cache lines");

static inline int me_avc_mc_mb_done(const MeAvcMcState *st, unsigned idx)
{
    return (int)((st->mb_done_bits[idx >> 5] >> (idx & 31u)) & 1u);
}

/* Enable ME-side AVC clocks and transfer config. Call once at worker start.
 * `legacy_dpb` selects the PSP-1000 register model (see MeAvcMcState). */
void me_avc_mc_init(MeAvcMcState *st, int legacy_dpb);

/* Restore ME-side AVC clocks and reset AVC core. Call once at worker exit. */
void me_avc_mc_shutdown(MeAvcMcState *st);

/* Run hardware Bank 0x04xx MC for all Inter MBs in `s`, leaving output in
 * `st->last_out_slot` for fused per-MB readback via `me_avc_mc_readback_mb`.
 * For reference I-frames (no Inter MBs), allocates an LRU `st->last_out_slot`
 * for EDRAM write-through and returns 0.
 * Returns 1 if hardware MC ran for this frame, 0 otherwise. */
int me_avc_mc_frame(MeAvcMcState *st, MefpFrameSlot *s, uint32_t sc_fallback_seq);

/* Read back one HW-MC Inter MB (16x16 Y, and 8x8 Cb/Cr when `st->has_chroma`)
 * from `st->last_out_slot` into `dest_y`/`dest_cb`/`dest_cr` so the pixels stay
 * hot in ME's 16 KB D-cache for immediate IDCT residual addition. */
void me_avc_mc_readback_mb(const MeAvcMcState *st, int mb_x, int mb_y,
                           uint8_t *dest_y, uint8_t *dest_cb, uint8_t *dest_cr,
                           int linesize, int uvlinesize);

/* Write one reconstructed MB from ME L1 D-cache into `st->last_out_slot` so
 * reference frames stay resident in EDRAM without DDR re-upload on later frames. */
void me_avc_mc_store_mb(const MeAvcMcState *st, int mb_x, int mb_y,
                        const uint8_t *src_y, const uint8_t *src_cb, const uint8_t *src_cr,
                        int linesize, int uvlinesize, int store_y, int store_c);

/* Commit `st->last_out_slot` as a resident EDRAM reference frame for `cur_y`. */
void me_avc_mc_commit_ref(MeAvcMcState *st, const uint8_t *cur_y);

#endif /* PSP_ME_AVC_MC_H */
