#include "me_avc_mc.h"
#include <me-core-mapper/me-core-mapper.h>

/* ME code must never call user-mode libc (memset/memcpy); keep zeroing inline. */
static void avc_zero(void *p, size_t n)
{
    volatile uint8_t *b = (volatile uint8_t *)p;
    for (size_t i = 0; i < n; ++i) b[i] = 0;
}

#define ME_HW(addr) (*(volatile uint32_t *)(addr))

#define AVC_RD(reg, dst) do { \
    register uint32_t _v __asm__("$2"); \
    __asm__ volatile(".word %1\n\t" : "=r"(_v) : "i"(0x68e20000u | ((reg) & 0xffffu)) : "memory"); \
    (dst) = _v; \
} while (0)

#define AVC_WR(reg, val) do { \
    register uint32_t _v __asm__("$2") = (uint32_t)(val); \
    __asm__ volatile(".word %0\n\t" : : "i"(0xb0e20000u | ((reg) & 0xffffu)), "r"(_v) : "memory"); \
} while (0)

#define EDRAM_CACHED      0x80000000u
#define EDRAM_BANK_STRIDE 0x080000u /* verified 100% bit-exact on PSP-3000 */
#define EDRAM_USABLE_END  0x07f800u /* per-bank limit inside 512KB Bank 0/1 */

static void avc_delay(unsigned n)
{
    for (volatile unsigned i = 0; i < n; ++i)
        __asm__ volatile("nop");
}

void me_avc_mc_init(MeAvcMcState *st)
{
    avc_zero(st, sizeof(*st));
    st->old50   = ME_HW(0xbc100050);
    st->old54   = ME_HW(0xbc100054);
    st->old5c   = ME_HW(0xbc10005c);
    st->oldbc30 = ME_HW(0xbc000030);
    st->oldbc34 = ME_HW(0xbc000034);
    st->oldbc38 = ME_HW(0xbc000038);
    st->oldbc40 = ME_HW(0xbc000040);
    st->oldbc44 = ME_HW(0xbc000044);
    st->old00   = ME_HW(0xbcc00000);
    st->old20   = ME_HW(0xbcc00020);
    st->old30   = ME_HW(0xbcc00030);
    st->old40   = ME_HW(0xbcc00040);
    st->old70   = ME_HW(0xbcc00070);

    /* Sony me_t2img + live MIST verified ME-side AVC clock/transfer setup */
    ME_HW(0xbc000030) = 0x0300u;
    ME_HW(0xbc000034) = 0x3f00u;
    ME_HW(0xbc000038) = 0u;
    ME_HW(0xbc000040) = 0u;
    ME_HW(0xbc000044) = st->oldbc44 & ~0x3fu;
    ME_HW(0xbcc00010) = 1u;
    for (volatile int i = 0; i < 10000 && (ME_HW(0xbcc00010) & 1u); ++i)
        __asm__ volatile("nop");
    ME_HW(0xbcc00020) = 0x1388u;
    ME_HW(0xbcc00070) = 1u;
    ME_HW(0xbcc00030) = 8u;
    ME_HW(0xbcc00040) = 2u;
    ME_HW(0xbc10005c) = (st->old5c & ~3u) | 2u;
    ME_HW(0xbc100050) = st->old50 | 0x90u;
    ME_HW(0xbc100054) = st->old54 | 0x02u;
    __asm__ volatile("sync" ::: "memory");
    avc_delay(500);
    st->active = 1;
}

void me_avc_mc_shutdown(MeAvcMcState *st)
{
    if (!st->active) return;
    AVC_WR(0x0000, 1);
    avc_delay(200);
    ME_HW(0xbc10005c) = st->old5c;
    ME_HW(0xbc100054) = st->old54;
    ME_HW(0xbc100050) = st->old50;
    ME_HW(0xbcc00070) = st->old70;
    ME_HW(0xbcc00030) = st->old30;
    ME_HW(0xbcc00040) = st->old40;
    ME_HW(0xbcc00020) = st->old20;
    ME_HW(0xbcc00000) = st->old00;
    ME_HW(0xbc000030) = st->oldbc30;
    ME_HW(0xbc000034) = st->oldbc34;
    ME_HW(0xbc000038) = st->oldbc38;
    ME_HW(0xbc000040) = st->oldbc40;
    ME_HW(0xbc000044) = st->oldbc44;
    __asm__ volatile("sync" ::: "memory");
    st->active = 0;
}

static void configure_dpb_geometry(MeAvcMcState *st, int mb_w, int mb_h)
{
    if (st->mb_w == mb_w && st->mb_h == mb_h && st->max_slots > 0)
        return;

    st->mb_w = mb_w;
    st->mb_h = mb_h;
    for (int i = 0; i < 8; ++i) {
        st->slot_y[i] = NULL;
        st->slot_age[i] = 0;
    }

    const uint32_t bands_even = (uint32_t)((mb_w + 1) >> 1);
    const uint32_t y_half_raw = bands_even * (uint32_t)(mb_h * 8) * 16u;
    /* Hardware 0x0404/0x0406 require 0x1000/0x0800 (32KB/16KB) step alignment */
    const uint32_t y_half     = (y_half_raw + 0x7fffu) & ~0x7fffu;
    const uint32_t c_half_raw = bands_even * (uint32_t)(mb_h * 4) * 16u;
    const uint32_t c_half     = (c_half_raw + 0x3fffu) & ~0x3fffu;

    const uint32_t usable = EDRAM_USABLE_END - 0x002000u; /* 502 KB per bank */
    const uint32_t y_slot = y_half * 2u;
    const uint32_t c_slot = c_half * 2u;

    /* Prefer Luma+Chroma in EDRAM whenever >= 3 slots (2 refs for B-frames + 1 out) fit */
    if ((y_slot + c_slot) * 3u <= usable) {
        int slots = (int)(usable / (y_slot + c_slot));
        if (slots > 8) slots = 8;
        st->max_slots  = slots;
        st->has_chroma = 1;
        st->y_base_16b = 0x0400u; /* 0x002000 */
        st->y_step_16b = y_half >> 3;
        st->c_base_16b = st->y_base_16b + (uint32_t)slots * st->y_step_16b * 2u;
        st->c_step_16b = c_half >> 3;
    } else {
        /* 640x360 (3 Luma slots = 384 KB + 1 dummy C = 64 KB <= 502 KB) or 480p (2 Luma slots) */
        uint32_t y_usable = (usable > c_slot) ? (usable - c_slot) : usable;
        int slots = (int)(y_usable / y_slot);
        if (slots < 2) slots = (int)(usable / y_slot);
        if (slots > 8) slots = 8;
        if (slots < 2) slots = 2;
        st->max_slots  = slots;
        st->has_chroma = 0;
        st->y_base_16b = 0x0400u;
        st->y_step_16b = y_half >> 3;
        if ((uint32_t)slots * y_slot + c_slot <= usable) {
            st->c_base_16b = st->y_base_16b + (uint32_t)slots * st->y_step_16b * 2u;
            st->c_step_16b = c_half >> 3;
        } else {
            /* Resolution too large to fit >=2 Luma slots + 1 non-overlapping C slot in Bank 0/1 */
            st->max_slots = 0;
        }
    }
}

static inline uint32_t slot_y_even_16b(const MeAvcMcState *st, int slot)
{
    return st->y_base_16b + (uint32_t)slot * st->y_step_16b * 2u;
}

static inline uint32_t slot_c_even_16b(const MeAvcMcState *st, int slot)
{
    return st->c_base_16b + (uint32_t)slot * st->c_step_16b * 2u;
}

/* Upload a linear YUV420 reference frame into ME EDRAM DPB slot (4 tiled banks) */
static void upload_ref_slot(const MeAvcMcState *st, int slot,
                            const uint8_t *src_y, const uint8_t *src_cb, const uint8_t *src_cr,
                            int linesize, int uvlinesize)
{
    const int W = st->mb_w * 16, H = st->mb_h * 16;
    const int W2 = W >> 1, H2 = H >> 1;
    const uint32_t ye = slot_y_even_16b(st, slot);
    const uint32_t yo = ye + st->y_step_16b;
    const uint32_t y_buf[4] = {
        ye * 8u, ye * 8u + EDRAM_BANK_STRIDE,
        yo * 8u, yo * 8u + EDRAM_BANK_STRIDE
    };
    const uint8_t *sy = (const uint8_t *)((uintptr_t)src_y | 0x80000000u);
    uint32_t *ed32 = (uint32_t *)EDRAM_CACHED;

    for (int b = 0; b < 4; ++b) {
        uint32_t *dst = ed32 + (y_buf[b] >> 2);
        const int xOff = (b & 1) ? 16 : 0;
        const int ySt  = (b >> 1) ? 1 : 0;
        for (int bx = xOff; bx < W; bx += 32) {
            const uint8_t *col = sy + (size_t)ySt * (size_t)linesize + bx;
            const int step = linesize * 2;
            for (int row = ySt; row < H; row += 2, col += step, dst += 4) {
                const uint32_t *s32 = (const uint32_t *)col;
                dst[0] = s32[0]; dst[1] = s32[1];
                dst[2] = s32[2]; dst[3] = s32[3];
            }
        }
    }

    if (st->has_chroma && src_cb && src_cr) {
        const uint32_t ce = slot_c_even_16b(st, slot);
        const uint32_t co = ce + st->c_step_16b;
        const uint32_t c_buf[4] = {
            ce * 8u, ce * 8u + EDRAM_BANK_STRIDE,
            co * 8u, co * 8u + EDRAM_BANK_STRIDE
        };
        const uint8_t *scb = (const uint8_t *)((uintptr_t)src_cb | 0x80000000u);
        const uint8_t *scr = (const uint8_t *)((uintptr_t)src_cr | 0x80000000u);
        uint8_t *ed8 = (uint8_t *)EDRAM_CACHED;
        for (int b = 0; b < 4; ++b) {
            uint8_t *dst = ed8 + c_buf[b];
            const int xOff = (b & 1) ? 8 : 0;
            const int ySt  = (b >> 1) ? 1 : 0;
            for (int bx = xOff; bx < W2; bx += 16) {
                const uint8_t *pcb = scb + (size_t)ySt * (size_t)uvlinesize + bx;
                const uint8_t *pcr = scr + (size_t)ySt * (size_t)uvlinesize + bx;
                const int step = uvlinesize * 2;
                for (int row = ySt; row < H2; row += 2, pcb += step, pcr += step, dst += 16) {
                    for (int k = 0; k < 8; ++k) {
                        dst[k * 2]     = pcb[k];
                        dst[k * 2 + 1] = pcr[k];
                    }
                }
            }
        }
    }
    __asm__ volatile("sync" ::: "memory");
}

/* Read back one predicted Inter MB (16x16 Y, and optionally 8x8 Cb/Cr) from
 * the output EDRAM slot into linear `cur_y`/`cur_cb`/`cur_cr`. */
static inline void readback_mb(const MeAvcMcState *st, int out_slot,
                               int mb_x, int mb_y,
                               uint8_t *dest_y, uint8_t *dest_cb, uint8_t *dest_cr,
                               int linesize, int uvlinesize)
{
    const uint32_t bank_off = (mb_x & 1) ? EDRAM_BANK_STRIDE : 0u;
    const uint32_t band_idx = (uint32_t)(mb_x >> 1);
    const uint32_t y_band_bytes = (uint32_t)(st->mb_h * 8) * 16u;
    const uint32_t y_mb_off = band_idx * y_band_bytes + (uint32_t)(mb_y * 8) * 16u;

    const uint32_t ye = slot_y_even_16b(st, out_slot) * 8u + bank_off + y_mb_off;
    const uint32_t yo = (slot_y_even_16b(st, out_slot) + st->y_step_16b) * 8u + bank_off + y_mb_off;
    const uint32_t *se = (const uint32_t *)(EDRAM_CACHED + ye);
    const uint32_t *so = (const uint32_t *)(EDRAM_CACHED + yo);

    uint8_t *dy = dest_y;
    for (int r = 0; r < 8; ++r, se += 4, so += 4) {
        uint32_t *d0 = (uint32_t *)dy;
        d0[0] = se[0]; d0[1] = se[1]; d0[2] = se[2]; d0[3] = se[3];
        dy += linesize;
        uint32_t *d1 = (uint32_t *)dy;
        d1[0] = so[0]; d1[1] = so[1]; d1[2] = so[2]; d1[3] = so[3];
        dy += linesize;
    }

    if (st->has_chroma) {
        const uint32_t c_band_bytes = (uint32_t)(st->mb_h * 4) * 16u;
        const uint32_t c_mb_off = band_idx * c_band_bytes + (uint32_t)(mb_y * 4) * 16u;
        const uint32_t ce = slot_c_even_16b(st, out_slot) * 8u + bank_off + c_mb_off;
        const uint32_t co = (slot_c_even_16b(st, out_slot) + st->c_step_16b) * 8u + bank_off + c_mb_off;
        const uint8_t *sce = (const uint8_t *)(EDRAM_CACHED + ce);
        const uint8_t *sco = (const uint8_t *)(EDRAM_CACHED + co);
        uint8_t *dcb = dest_cb, *dcr = dest_cr;
        for (int r = 0; r < 4; ++r, sce += 16, sco += 16) {
            for (int k = 0; k < 8; ++k) {
                dcb[k] = sce[k * 2];
                dcr[k] = sce[k * 2 + 1];
            }
            dcb += uvlinesize; dcr += uvlinesize;
            for (int k = 0; k < 8; ++k) {
                dcb[k] = sco[k * 2];
                dcr[k] = sco[k * 2 + 1];
            }
            dcb += uvlinesize; dcr += uvlinesize;
        }
    }
}

static inline uint32_t pack_mv(int16_t mvx, int16_t mvy)
{
    return (((uint32_t)(uint16_t)mvy) << 16) | ((uint32_t)(uint16_t)mvx);
}

/* Choose single list (0 or 1) for a partition. Returns -1 if this
 * partition requires bi-pred or non-identity explicit weighted pred (handled exact in SW). */
static inline int pick_single_list(const MefpFrameSlot *s, const MefpSliceInfo *sl,
                                   const MefpMbCmd *mb, const MefpMcPart *mp)
{
    (void)s; (void)mb;
    const int l0 = mp->dir_mask & 1u;
    const int l1 = (mp->dir_mask >> 1) & 1u;
    int list;
    if (l0 && !l1) list = 0;
    else if (l1 && !l0) list = 1;
    else return -1;

    if (sl->use_weight == 1) {
        uint8_t ridx = (list == 0 ? mp->ref0 : mp->ref1) & 15u;
        int16_t unit = (int16_t)(1 << sl->luma_log2_denom);
        if (sl->luma_weight[ridx][list][0] != unit || sl->luma_weight[ridx][list][1] != 0)
            return -1;
    }
    return list;
}

/* Map all MefpMcParts of one Inter MB into Bank 0x04xx's verified 4x(8x8)
 * quad layout and return the verified 0x0431 partition mode value. */
static uint32_t write_mb_mvs(const MefpFrameSlot *s, const MefpSliceInfo *sl,
                             const MefpMbCmd *mb, const MefpMcPart *parts,
                             const uint8_t ref_map[2][16])
{
    uint32_t mv0[16];
    uint8_t  r0[4] = {0, 0, 0, 0};
    uint8_t  qsub[4] = {0, 0, 0, 0};
    avc_zero(mv0, sizeof(mv0));

    uint32_t reg431 = 0x0000u; /* default 16x16 */
    if (mb->mc_count == 1 && parts[0].shape == MEFP_PART_16x16) {
        reg431 = 0x0000u;
    } else if (mb->mc_count == 2 && parts[0].shape == MEFP_PART_16x8) {
        reg431 = 0x0010u;
    } else if (mb->mc_count == 2 && parts[0].shape == MEFP_PART_8x16) {
        reg431 = 0x0020u;
    } else {
        reg431 = 0x0030u;
    }

    for (unsigned p = 0; p < mb->mc_count; ++p) {
        const MefpMcPart *mp = &parts[p];
        int bx0 = mp->x_off >> 1;
        int by0 = mp->y_off >> 1;
        int bw = 4, bh = 4;
        uint8_t sm = 0; /* 0=8x8, 1=8x4, 2=4x8, 3=4x4 */
        switch (mp->shape) {
            case MEFP_PART_16x16: bw = 4; bh = 4; sm = 0; break;
            case MEFP_PART_16x8:  bw = 4; bh = 2; sm = 0; break;
            case MEFP_PART_8x16:  bw = 2; bh = 4; sm = 0; break;
            case MEFP_PART_8x8:   bw = 2; bh = 2; sm = 0; break;
            case MEFP_PART_8x4:   bw = 2; bh = 1; sm = 1; break;
            case MEFP_PART_4x8:   bw = 1; bh = 2; sm = 2; break;
            case MEFP_PART_4x4:   bw = 1; bh = 1; sm = 3; break;
            default:              bw = 2; bh = 2; sm = 0; break;
        }
        int list = pick_single_list(s, sl, mb, mp);
        if (list < 0) list = 0;
        uint8_t ridx = (list == 0 ? mp->ref0 : mp->ref1) & 15u;
        uint32_t v   = pack_mv(mp->mv[list][0], mp->mv[list][1]);
        /* Hardware 0x0440 takes (slot << 1): bit 0 is ignored/field bit */
        uint8_t  sl_enc = (uint8_t)(ref_map[list][ridx] << 1);

        for (int dy = 0; dy < bh; ++dy) {
            for (int dx = 0; dx < bw; ++dx) {
                int bx = bx0 + dx, by = by0 + dy;
                int quad = ((by >> 1) << 1) | (bx >> 1);
                int sub  = ((by & 1) << 1) | (bx & 1);
                int idx  = (quad << 2) | sub;
                mv0[idx] = v;
                r0[quad] = sl_enc;
                if (sm > qsub[quad]) qsub[quad] = sm;
            }
        }
    }

    if (reg431 == 0x0030u) {
        reg431 |= ((uint32_t)qsub[0] << 8)  | ((uint32_t)qsub[1] << 10) |
                  ((uint32_t)qsub[2] << 12) | ((uint32_t)qsub[3] << 14);
    }

    /* Bank 0x04xx ref layout (hardware verified on PSP-3000):
     *   0x0440: [P1_L1<<24 | P1_L0<<16 | P0_L1<<8 | P0_L0]
     *   0x0450: [Q3_L1<<24 | Q3_L0<<16 | Q2_L1<<8 | Q2_L0]
     * For 16x8 (0x0010), Part 1 is bottom (Q2); for 8x16/8x8, Part 1 is Q1. */
    uint32_t reg_r0_0 = (reg431 == 0x0010u)
        ? (((uint32_t)r0[2] << 16) | (uint32_t)r0[0])
        : (((uint32_t)r0[1] << 16) | (uint32_t)r0[0]);
    uint32_t reg_r0_1 = ((uint32_t)r0[3] << 16) | (uint32_t)r0[2];

    AVC_WR(0x043f, 3);
    AVC_WR(0x0440, reg_r0_0); AVC_WR(0x0450, reg_r0_1); AVC_WR(0x0441, 0x55);
    AVC_WR(0x0442, mv0[0]);  AVC_WR(0x0443, 0);
    AVC_WR(0x0444, mv0[1]);  AVC_WR(0x0445, 0);
    AVC_WR(0x0446, mv0[2]);  AVC_WR(0x0447, 0);
    AVC_WR(0x0448, mv0[3]);  AVC_WR(0x0449, 0);
    AVC_WR(0x044a, 0x0101);  AVC_WR(0x044b, 0x0101);  AVC_WR(0x044c, 0x0101);

    AVC_WR(0x0452, mv0[4]);  AVC_WR(0x0453, 0);
    AVC_WR(0x0454, mv0[5]);  AVC_WR(0x0455, 0);
    AVC_WR(0x0456, mv0[6]);  AVC_WR(0x0457, 0);
    AVC_WR(0x0458, mv0[7]);  AVC_WR(0x0459, 0);
    AVC_WR(0x045a, 0x0101);  AVC_WR(0x045b, 0x0101);  AVC_WR(0x045c, 0x0101);

    AVC_WR(0x0462, mv0[8]);  AVC_WR(0x0463, 0);
    AVC_WR(0x0464, mv0[9]);  AVC_WR(0x0465, 0);
    AVC_WR(0x0466, mv0[10]); AVC_WR(0x0467, 0);
    AVC_WR(0x0468, mv0[11]); AVC_WR(0x0469, 0);
    AVC_WR(0x046a, 0x0101);  AVC_WR(0x046b, 0x0101);  AVC_WR(0x046c, 0x0101);

    AVC_WR(0x0472, mv0[12]); AVC_WR(0x0473, 0);
    AVC_WR(0x0474, mv0[13]); AVC_WR(0x0475, 0);
    AVC_WR(0x0476, mv0[14]); AVC_WR(0x0477, 0);
    AVC_WR(0x0478, mv0[15]); AVC_WR(0x0479, 0);
    AVC_WR(0x047a, 0x0101);  AVC_WR(0x047b, 0x0101);  AVC_WR(0x047c, 0x0101);
    return reg431;
}

static int alloc_ref_slot(MeAvcMcState *st, const uint8_t *ref_y, int out_slot,
                          const uint8_t *pinned[8], int n_pinned)
{
    for (int i = 0; i < st->max_slots; ++i) {
        if (i != out_slot && st->slot_y[i] == ref_y) {
            st->slot_age[i] = ++st->age_counter;
            return i;
        }
    }
    int best = -1;
    uint32_t best_age = 0xffffffffu;
    for (int i = 0; i < st->max_slots; ++i) {
        if (i == out_slot) continue;
        int is_pin = 0;
        for (int p = 0; p < n_pinned; ++p)
            if (st->slot_y[i] == pinned[p]) { is_pin = 1; break; }
        if (is_pin) continue;
        if (!st->slot_y[i]) { best = i; break; }
        if (st->slot_age[i] < best_age) { best_age = st->slot_age[i]; best = i; }
    }
    return best;
}

int me_avc_mc_frame(MeAvcMcState *st, const MefpDsp *dsp, MefpFrameSlot *s,
                    uint8_t *cur_y, uint8_t *cur_cb, uint8_t *cur_cr,
                    uint8_t *emu_buf, uint8_t *bipred_buf)
{
    (void)dsp; (void)emu_buf; (void)bipred_buf;
    if (!st->active || s->mb_count == 0) return 0;

    int has_inter = 0;
    for (unsigned i = 0; i < s->mb_count; ++i) {
        if (s->mbs[i].kind == MEFP_MB_INTER) { has_inter = 1; break; }
    }
    for (int i = 0; i < 8; ++i) {
        if (st->slot_y[i] == s->cur_data[0]) {
            st->slot_y[i] = NULL;
            st->slot_age[i] = 0;
        }
    }
    if (!has_inter) return 0;

    const MefpMcPart *mc_parts = (const MefpMcPart *)((uintptr_t)s->mc_parts | 0x80000000u);
    unsigned elig_mb_cnt = 0, qpel_mb_cnt = 0;
    for (unsigned i = 0; i < s->mb_count; ++i) {
        const MefpMbCmd *mb = &s->mbs[i];
        if (mb->kind != MEFP_MB_INTER || mb->mc_count == 0) continue;
        unsigned sidx = (mb->flags >> 1) & 7u;
        const MefpSliceInfo *sl = &s->slices[sidx];
        int mb_ok = 1, mb_qpel = 0;
        for (unsigned p = 0; p < mb->mc_count; ++p) {
            const MefpMcPart *mp = &mc_parts[mb->mc_start + p];
            int list = pick_single_list(s, sl, mb, mp);
            if (list < 0) { mb_ok = 0; break; }
            uint8_t ridx = (list == 0 ? mp->ref0 : mp->ref1) & 15u;
            if (!sl->ref_data[list][ridx][0]) { mb_ok = 0; break; }
            int16_t mx = mp->mv[list][0];
            int16_t my = mp->mv[list][1];
            if ((mx & 3) || (my & 3)) mb_qpel = 1;
        }
        if (mb_ok) {
            ++elig_mb_cnt;
            if (mb_qpel) ++qpel_mb_cnt;
        }
    }
    /* Only dispatch hardware MC when >= 50% of MBs are HW-eligible and >= 25%
     * require sub-pixel interpolation (integer-pel frames are faster via SW copy). */
    if (elig_mb_cnt * 2u < s->mb_count || qpel_mb_cnt * 4u < s->mb_count)
        return 0;

    configure_dpb_geometry(st, s->mb_width, s->mb_height);
    if (st->max_slots < 2) return 0;

    const int out_slot = st->max_slots - 1;
    st->slot_y[out_slot] = NULL;
    st->slot_age[out_slot] = 0;

    uint8_t ref_map[MEFP_MAX_SLICES][2][16];
    for (unsigned s0 = 0; s0 < MEFP_MAX_SLICES; ++s0)
        for (int l = 0; l < 2; ++l)
            for (int r = 0; r < 16; ++r)
                ref_map[s0][l][r] = 0xffu;
    avc_zero(st->mb_done_bits, sizeof(st->mb_done_bits));

    const uint8_t *pinned[8];
    int n_pinned = 0;

    unsigned hw_mb_cnt = 0, up_cnt = 0;
    for (unsigned i = 0; i < s->mb_count; ++i) {
        const MefpMbCmd *mb = &s->mbs[i];
        if (mb->kind != MEFP_MB_INTER || mb->mc_count == 0) continue;
        unsigned sidx = (mb->flags >> 1) & 7u;
        const MefpSliceInfo *sl = &s->slices[sidx];
        int mb_ok = 1;
        for (unsigned p = 0; p < mb->mc_count; ++p) {
            const MefpMcPart *mp = &mc_parts[mb->mc_start + p];
            int list = pick_single_list(s, sl, mb, mp);
            if (list < 0) { mb_ok = 0; continue; }
            uint8_t ridx = (list == 0 ? mp->ref0 : mp->ref1) & 15u;
            if (ref_map[sidx][list][ridx] != 0xffu) continue;
            const uint8_t *ry = sl->ref_data[list][ridx][0];
            if (!ry) { mb_ok = 0; continue; }
            int slot = alloc_ref_slot(st, ry, out_slot, pinned, n_pinned);
            if (slot < 0) { mb_ok = 0; continue; }
            if (st->slot_y[slot] != ry) {
                upload_ref_slot(st, slot, ry,
                                sl->ref_data[list][ridx][1],
                                sl->ref_data[list][ridx][2],
                                s->linesize, s->uvlinesize);
                st->slot_y[slot] = ry;
                st->slot_age[slot] = ++st->age_counter;
                ++up_cnt;
            }
            ref_map[sidx][list][ridx] = (uint8_t)slot;
            int already = 0;
            for (int k = 0; k < n_pinned; ++k) if (pinned[k] == ry) already = 1;
            if (!already && n_pinned < 8) pinned[n_pinned++] = ry;
        }
        if (mb_ok) {
            st->mb_done_bits[i >> 5] |= (1u << (i & 31u));
            ++hw_mb_cnt;
        }
    }
    if (hw_mb_cnt == 0) return 0;
    if (up_cnt) meCoreDcacheWritebackInvalidateAll();

    /* Configure Bank 0x04xx for this frame (0x0402 = 1 disables deblocking) */
    AVC_WR(0x0000, 1); avc_delay(100); AVC_WR(0x0000, 0); avc_delay(150);
    AVC_WR(0x0403, st->y_base_16b); AVC_WR(0x0404, st->y_step_16b);
    AVC_WR(0x0405, st->c_base_16b); AVC_WR(0x0406, st->c_step_16b);
    AVC_WR(0x0413, 0x0000); AVC_WR(0x0414, 0x0100);
    AVC_WR(0x0415, 0x0200); AVC_WR(0x0416, 0x0300);
    AVC_WR(0x0417, slot_y_even_16b(st, out_slot));
    AVC_WR(0x0418, slot_y_even_16b(st, out_slot) + st->y_step_16b);
    const uint32_t out_c_even = st->has_chroma ? slot_c_even_16b(st, out_slot) : st->c_base_16b;
    AVC_WR(0x0419, out_c_even);
    AVC_WR(0x041a, out_c_even + st->c_step_16b);
    AVC_WR(0x0430, 0); AVC_WR(0x0431, 0); AVC_WR(0x0432, 0); AVC_WR(0x0433, 0);
    AVC_WR(0x0434, 0); AVC_WR(0x0436, 0); AVC_WR(0x0437, 0); AVC_WR(0x0438, 0);
    AVC_WR(0x0400, ((uint32_t)s->mb_height << 8) | (uint32_t)s->mb_width);
    AVC_WR(0x0401, (uint32_t)s->mb_width << 16);
    AVC_WR(0x0402, 1);

    AVC_WR(0x0550, 0xffffffffu); AVC_WR(0x0551, 0xffffffffu);
    AVC_WR(0x0550, 0xffffffffu); AVC_WR(0x0551, 0xffffffffu);
    AVC_WR(0x0550, 0xffffffffu); AVC_WR(0x0551, 0);
    AVC_WR(0x0550, 0xffffffffu); AVC_WR(0x0551, 0);
    for (int i = 0; i < 4; ++i) { AVC_WR(0x0550, 0); AVC_WR(0x0551, 0); }
    AVC_WR(0x0501, 2); AVC_WR(0x0500, 0);

    const uint32_t mb_w = (uint32_t)s->mb_width;
    const uint32_t mb_h = (uint32_t)s->mb_height;
    const uint32_t nmb  = mb_w * mb_h;
    unsigned cur_idx = 0;

    for (uint32_t mb_pos = 0; mb_pos < nmb; ++mb_pos) {
        uint32_t x = mb_pos % mb_w, y = mb_pos / mb_w;
        uint32_t st4 = 0;
        for (int n = 0; n < 8192; ++n) { AVC_RD(0x0400, st4); if (st4 & 1u) break; }

        const MefpMbCmd *mb = NULL;
        unsigned mb_idx = 0;
        if (cur_idx < s->mb_count && s->mbs[cur_idx].mb_x == x && s->mbs[cur_idx].mb_y == y) {
            mb_idx = cur_idx;
            mb = &s->mbs[cur_idx++];
        }

        uint32_t fl = (y == 0 ? 0x11u : 0u) | (y == mb_h - 1u ? 0x22u : 0u) |
                      (x == 0 ? 4u : 0u)    | (x == mb_w - 1u ? 8u : 0u);
        AVC_WR(0x0433, 0x00500514u);
        AVC_WR(0x0480, 5);
        AVC_WR(0x0430, (fl << 16) | (y << 8) | x);
        AVC_WR(0x0432, 0); AVC_WR(0x0434, 0);
        AVC_WR(0x0436, 0); AVC_WR(0x0437, 0);

        uint32_t reg431 = 0;
        if (mb && me_avc_mc_mb_done(st, mb_idx)) {
            unsigned sidx = (mb->flags >> 1) & 7u;
            reg431 = write_mb_mvs(s, &s->slices[sidx], mb, &mc_parts[mb->mc_start], ref_map[sidx]);
        } else {
            AVC_WR(0x043f, 3);
            AVC_WR(0x0440, 0); AVC_WR(0x0450, 0); AVC_WR(0x0441, 0x55);
            AVC_WR(0x0442, 0); AVC_WR(0x0444, 0); AVC_WR(0x0446, 0); AVC_WR(0x0448, 0);
            AVC_WR(0x0452, 0); AVC_WR(0x0454, 0); AVC_WR(0x0456, 0); AVC_WR(0x0458, 0);
            AVC_WR(0x0462, 0); AVC_WR(0x0464, 0); AVC_WR(0x0466, 0); AVC_WR(0x0468, 0);
            AVC_WR(0x0472, 0); AVC_WR(0x0474, 0); AVC_WR(0x0476, 0); AVC_WR(0x0478, 0);
            AVC_WR(0x044a, 0x0101); AVC_WR(0x044b, 0x0101); AVC_WR(0x044c, 0x0101);
            AVC_WR(0x045a, 0x0101); AVC_WR(0x045b, 0x0101); AVC_WR(0x045c, 0x0101);
            AVC_WR(0x046a, 0x0101); AVC_WR(0x046b, 0x0101); AVC_WR(0x046c, 0x0101);
            AVC_WR(0x047a, 0x0101); AVC_WR(0x047b, 0x0101); AVC_WR(0x047c, 0x0101);
        }
        AVC_WR(0x0431, reg431);
        AVC_WR(0x0481, 0);
        AVC_WR(0x04ff, 1);
    }

    const uint32_t target = ((mb_h - 1u) << 8) | (mb_w - 1u);
    uint32_t v2 = 0;
    for (int pw = 0; pw < 100000; ++pw) { AVC_RD(0x0002, v2); if (v2 == target) break; }
    __asm__ volatile("sync" ::: "memory");
    /* Invalidate ME D-cache so cached EDRAM reads see fresh AVC ASIC output */
    meCoreDcacheWritebackInvalidateAll();

    for (unsigned i = 0; i < s->mb_count; ++i) {
        if (!me_avc_mc_mb_done(st, i)) continue;
        const MefpMbCmd *mb = &s->mbs[i];
        uint8_t *dy  = cur_y  + (mb->mb_y * 16) * s->linesize   + mb->mb_x * 16;
        uint8_t *dcb = cur_cb + (mb->mb_y * 8)  * s->uvlinesize + mb->mb_x * 8;
        uint8_t *dcr = cur_cr + (mb->mb_y * 8)  * s->uvlinesize + mb->mb_x * 8;
        readback_mb(st, out_slot, mb->mb_x, mb->mb_y, dy, dcb, dcr, s->linesize, s->uvlinesize);
    }
    return 1;
}
