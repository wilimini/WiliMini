#include "me_avc_mc.h"
#include <me-core-mapper/me-core-mapper.h>

/* ME code must never call user-mode libc (memset/memcpy); keep zeroing inline.
 * Compiled with -fno-tree-loop-distribute-patterns -fno-builtin so GCC will not
 * turn this into a memset() call. */
static void avc_zero32(uint32_t *p, size_t nwords)
{
    for (size_t i = 0; i < nwords; ++i) p[i] = 0;
}

static void avc_zero(void *p, size_t n)
{
    uint8_t *b = (uint8_t *)p;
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

#define EDRAM_CACHED            0x80000000u
static inline void me_avc_dcache_wbinval_all(void)
{
    __asm__ volatile("sync" ::: "memory");
    for (int i = 0; i < 8192; i += 64) {
        __asm__ volatile("cache 0x14, 0(%0)" :: "r"(i) : "memory");
        __asm__ volatile("cache 0x14, 0(%0)" :: "r"(i) : "memory");
    }
    __asm__ volatile("sync" ::: "memory");
}

static void avc_delay(unsigned n)
{
    for (volatile unsigned i = 0; i < n; ++i)
        __asm__ volatile("nop");
}

void me_avc_mc_init(MeAvcMcState *st, int legacy_dpb)
{
    avc_zero(st, sizeof(*st));
    st->legacy_dpb = legacy_dpb ? 1 : 0;
    /* PSP-1000 (model 0, legacy_dpb=1) has 2 MiB ME EDRAM (Mode 1);
     * PSP-2000+ (model >= 1, legacy_dpb=0) has 4 MiB ME EDRAM (Mode 5). */
    st->has_4mb = st->legacy_dpb ? 0 : 1;
    st->bank_stride = st->has_4mb ? AVC_BANK_STRIDE_MODE5 : AVC_BANK_STRIDE_MODE1;
    st->last_out_slot = -1;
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
    /* Re-initialize AVC transfer bus control (wiped when AVC is power-cycled
     * between resident Custom Core playback sessions). */
    ME_HW(0xbcc00000) = 0x01612223u;
    ME_HW(0xbcc00010) = 1u;
    for (volatile int i = 0; i < 10000 && (ME_HW(0xbcc00010) & 1u); ++i)
        __asm__ volatile("nop");
    /* Leave 0xbcc00020 at its boot value (0x007fffff), matching Sony me_wrapper. */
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

    const uint32_t dpb_end = st->has_4mb ? AVC_DPB_END_MODE5 : AVC_DPB_END;
    const MeAvcDpbLayout layout = me_avc_dpb_layout_for(mb_w, mb_h, dpb_end);
    st->max_slots  = (int)layout.slots;
    st->has_chroma = layout.full_chroma;
    st->y_base_16b = AVC_DPB_START >> 3;
    st->y_step_16b = layout.y_half >> 3;
    st->c_base_16b = st->y_base_16b + layout.slots * st->y_step_16b * 2u;
    st->c_step_16b = layout.c_half >> 3;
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
    const uint32_t stride = st->bank_stride;
    const uint32_t ye = slot_y_even_16b(st, slot);
    const uint32_t yo = ye + st->y_step_16b;
    const uint32_t y_buf[4] = {
        ye * 8u, ye * 8u + stride,
        yo * 8u, yo * 8u + stride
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
            ce * 8u, ce * 8u + stride,
            co * 8u, co * 8u + stride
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

/* Read back one predicted Inter MB (16x16 Y when dest_y != NULL, and
 * optionally 8x8 Cb/Cr when st->has_chroma && dest_cb && dest_cr) from
 * `st->last_out_slot` into linear `dest_y`/`dest_cb`/`dest_cr` using 32-bit
 * word stores so uncached (0xA0000000) destinations stream at full width. */
void me_avc_mc_readback_mb(const MeAvcMcState *st, int mb_x, int mb_y,
                           uint8_t *dest_y, uint8_t *dest_cb, uint8_t *dest_cr,
                           int linesize, int uvlinesize)
{
    const int out_slot = st->last_out_slot;
    const uint32_t bank_off = (mb_x & 1) ? st->bank_stride : 0u;
    const uint32_t band_idx = (uint32_t)(mb_x >> 1);

    if (dest_y) {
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
    }

    if (st->has_chroma && dest_cb && dest_cr) {
        const uint32_t c_band_bytes = (uint32_t)(st->mb_h * 4) * 16u;
        const uint32_t c_mb_off = band_idx * c_band_bytes + (uint32_t)(mb_y * 4) * 16u;
        const uint32_t ce = slot_c_even_16b(st, out_slot) * 8u + bank_off + c_mb_off;
        const uint32_t co = (slot_c_even_16b(st, out_slot) + st->c_step_16b) * 8u + bank_off + c_mb_off;
        const uint8_t *sce = (const uint8_t *)(EDRAM_CACHED + ce);
        const uint8_t *sco = (const uint8_t *)(EDRAM_CACHED + co);
        uint8_t *dcb = dest_cb, *dcr = dest_cr;
        for (int r = 0; r < 4; ++r, sce += 16, sco += 16) {
            uint32_t *cb0 = (uint32_t *)dcb;
            uint32_t *cr0 = (uint32_t *)dcr;
            cb0[0] = (uint32_t)sce[0] | ((uint32_t)sce[2] << 8) | ((uint32_t)sce[4] << 16) | ((uint32_t)sce[6] << 24);
            cb0[1] = (uint32_t)sce[8] | ((uint32_t)sce[10] << 8) | ((uint32_t)sce[12] << 16) | ((uint32_t)sce[14] << 24);
            cr0[0] = (uint32_t)sce[1] | ((uint32_t)sce[3] << 8) | ((uint32_t)sce[5] << 16) | ((uint32_t)sce[7] << 24);
            cr0[1] = (uint32_t)sce[9] | ((uint32_t)sce[11] << 8) | ((uint32_t)sce[13] << 16) | ((uint32_t)sce[15] << 24);
            dcb += uvlinesize; dcr += uvlinesize;
            uint32_t *cb1 = (uint32_t *)dcb;
            uint32_t *cr1 = (uint32_t *)dcr;
            cb1[0] = (uint32_t)sco[0] | ((uint32_t)sco[2] << 8) | ((uint32_t)sco[4] << 16) | ((uint32_t)sco[6] << 24);
            cb1[1] = (uint32_t)sco[8] | ((uint32_t)sco[10] << 8) | ((uint32_t)sco[12] << 16) | ((uint32_t)sco[14] << 24);
            cr1[0] = (uint32_t)sco[1] | ((uint32_t)sco[3] << 8) | ((uint32_t)sco[5] << 16) | ((uint32_t)sco[7] << 24);
            cr1[1] = (uint32_t)sco[9] | ((uint32_t)sco[11] << 8) | ((uint32_t)sco[13] << 16) | ((uint32_t)sco[15] << 24);
            dcb += uvlinesize; dcr += uvlinesize;
        }
    }
}

void me_avc_mc_store_mb(const MeAvcMcState *st, int mb_x, int mb_y,
                        const uint8_t *src_y, const uint8_t *src_cb, const uint8_t *src_cr,
                        int linesize, int uvlinesize, int store_y, int store_c)
{
    const int out_slot = st->last_out_slot;
    const uint32_t bank_off = (mb_x & 1) ? st->bank_stride : 0u;
    const uint32_t band_idx = (uint32_t)(mb_x >> 1);

    if (store_y) {
        const uint32_t y_band_bytes = (uint32_t)(st->mb_h * 8) * 16u;
        const uint32_t y_mb_off = band_idx * y_band_bytes + (uint32_t)(mb_y * 8) * 16u;
        const uint32_t ye = slot_y_even_16b(st, out_slot) * 8u + bank_off + y_mb_off;
        const uint32_t yo = (slot_y_even_16b(st, out_slot) + st->y_step_16b) * 8u + bank_off + y_mb_off;
        uint32_t *de = (uint32_t *)(EDRAM_CACHED + ye);
        uint32_t *do_ = (uint32_t *)(EDRAM_CACHED + yo);
        const uint8_t *sy = src_y;
        for (int r = 0; r < 8; ++r, de += 4, do_ += 4) {
            const uint32_t *s0 = (const uint32_t *)sy;
            de[0] = s0[0]; de[1] = s0[1]; de[2] = s0[2]; de[3] = s0[3];
            sy += linesize;
            const uint32_t *s1 = (const uint32_t *)sy;
            do_[0] = s1[0]; do_[1] = s1[1]; do_[2] = s1[2]; do_[3] = s1[3];
            sy += linesize;
        }
    }

    if (store_c && st->has_chroma) {
        const uint32_t c_band_bytes = (uint32_t)(st->mb_h * 4) * 16u;
        const uint32_t c_mb_off = band_idx * c_band_bytes + (uint32_t)(mb_y * 4) * 16u;
        const uint32_t ce = slot_c_even_16b(st, out_slot) * 8u + bank_off + c_mb_off;
        const uint32_t co = (slot_c_even_16b(st, out_slot) + st->c_step_16b) * 8u + bank_off + c_mb_off;
        uint8_t *dce = (uint8_t *)(EDRAM_CACHED + ce);
        uint8_t *dco = (uint8_t *)(EDRAM_CACHED + co);
        const uint8_t *scb = src_cb, *scr = src_cr;
        for (int r = 0; r < 4; ++r, dce += 16, dco += 16) {
            for (int k = 0; k < 8; ++k) {
                dce[k * 2]     = scb[k];
                dce[k * 2 + 1] = scr[k];
            }
            scb += uvlinesize; scr += uvlinesize;
            for (int k = 0; k < 8; ++k) {
                dco[k * 2]     = scb[k];
                dco[k * 2 + 1] = scr[k];
            }
            scb += uvlinesize; scr += uvlinesize;
        }
    }
}

void me_avc_mc_commit_ref(MeAvcMcState *st, const uint8_t *cur_y)
{
    if (st->last_out_slot < 0 || st->last_out_slot >= st->max_slots)
        return;
    st->slot_y[st->last_out_slot] = cur_y;
    st->slot_age[st->last_out_slot] = ++st->age_counter;
}

static inline uint32_t pack_mv(int16_t mvx, int16_t mvy)
{
    return (((uint32_t)(uint16_t)mvy) << 16) | ((uint32_t)(uint16_t)mvx);
}

/* Pack explicit weight/offset into Bank 0x04xx register format (Sony 6.61 ME
 * firmware me_t2img 0x88368e24 / 0x8836d394):
 *   luma entry   (16b) = (luma_offset & 0xff) << 8 | (luma_weight & 0xff)
 *   chroma entry (32b) = (Cr_off << 24) | (Cr_w << 16) | (Cb_off << 8) | Cb_w */
static inline uint32_t pack_luma_w(int16_t w, int16_t off)
{
    return (((uint32_t)(off & 0xff)) << 8) | ((uint32_t)(w & 0xff));
}

static inline uint32_t pack_chroma_w(const int16_t cw[2][2])
{
    return (((uint32_t)(cw[1][1] & 0xff)) << 24) |
           (((uint32_t)(cw[1][0] & 0xff)) << 16) |
           (((uint32_t)(cw[0][1] & 0xff)) << 8)  |
           ((uint32_t)(cw[0][0] & 0xff));
}

static inline int weight_fits_s8(int16_t v)
{
    return v >= -128 && v <= 127;
}

/* Return 1 if partition `mp` can be executed bit-exact by Bank 0x04xx HW MC,
 * including explicit (use_weight == 1) and implicit (use_weight == 2) weights
 * matching the frame's active 0x0401 / 0x043f weight configuration. */
static inline int part_hw_eligible(const MefpSliceInfo *sl, const MefpMbCmd *mb,
                                   const MefpMcPart *mp, int check_chroma,
                                   uint8_t frame_wmode, uint8_t frame_l_denom,
                                   uint8_t frame_c_denom)
{
    const int l0 = mp->dir_mask & 1u;
    const int l1 = (mp->dir_mask >> 1) & 1u;
    if (!l0 && !l1) return 0;

    if (sl->use_weight != frame_wmode)
        return 0;

    if (sl->use_weight == 1) {
        if (sl->luma_log2_denom != frame_l_denom || sl->chroma_log2_denom != frame_c_denom)
            return 0;
        if (l0) {
            uint8_t r0 = mp->ref0 & 15u;
            if (!weight_fits_s8(sl->luma_weight[r0][0][0]) ||
                !weight_fits_s8(sl->luma_weight[r0][0][1]))
                return 0;
        }
        if (l1) {
            uint8_t r1 = mp->ref1 & 15u;
            if (!weight_fits_s8(sl->luma_weight[r1][1][0]) ||
                !weight_fits_s8(sl->luma_weight[r1][1][1]))
                return 0;
        }
        if (check_chroma && sl->use_weight_chroma) {
            if (l0) {
                uint8_t r0 = mp->ref0 & 15u;
                if (!weight_fits_s8(sl->chroma_weight[r0][0][0][0]) ||
                    !weight_fits_s8(sl->chroma_weight[r0][0][0][1]) ||
                    !weight_fits_s8(sl->chroma_weight[r0][0][1][0]) ||
                    !weight_fits_s8(sl->chroma_weight[r0][0][1][1]))
                    return 0;
            }
            if (l1) {
                uint8_t r1 = mp->ref1 & 15u;
                if (!weight_fits_s8(sl->chroma_weight[r1][1][0][0]) ||
                    !weight_fits_s8(sl->chroma_weight[r1][1][0][1]) ||
                    !weight_fits_s8(sl->chroma_weight[r1][1][1][0]) ||
                    !weight_fits_s8(sl->chroma_weight[r1][1][1][1]))
                    return 0;
            }
        }
    } else if (sl->use_weight == 2 && l0 && l1) {
        int16_t w0 = sl->implicit_weight[mp->ref0 & 15u][mp->ref1 & 15u][mb->mb_y & 1];
        int16_t w1 = (int16_t)(64 - w0);
        if (!weight_fits_s8(w0) || !weight_fits_s8(w1))
            return 0;
    }
    return 1;
}

static inline void compute_quad_weights(const MefpSliceInfo *sl, int mb_y,
                                        uint8_t r0, uint8_t r1, int l0, int l1,
                                        uint32_t *wa, uint32_t *wb, uint32_t *wc)
{
    if (sl->use_weight == 1) {
        uint32_t lw0 = l0 ? pack_luma_w(sl->luma_weight[r0][0][0], sl->luma_weight[r0][0][1])
                          : pack_luma_w((int16_t)(1 << sl->luma_log2_denom), 0);
        uint32_t lw1 = l1 ? pack_luma_w(sl->luma_weight[r1][1][0], sl->luma_weight[r1][1][1])
                          : pack_luma_w((int16_t)(1 << sl->luma_log2_denom), 0);
        *wa = (lw1 << 16) | lw0;
        if (sl->use_weight_chroma) {
            uint32_t def_c = (uint32_t)(1u << sl->chroma_log2_denom) * 0x00010001u;
            *wb = l0 ? pack_chroma_w(sl->chroma_weight[r0][0]) : def_c;
            *wc = l1 ? pack_chroma_w(sl->chroma_weight[r1][1]) : def_c;
        } else {
            uint32_t def_c = (uint32_t)(1u << sl->chroma_log2_denom) * 0x00010001u;
            *wb = def_c;
            *wc = def_c;
        }
    } else {
        /* Implicit bi-prediction expressed in explicit weight mode (0x043f = 7,
         * 0x0401 = 0x00000550, denom = 5):
         *   bi-pred:     w0 = implicit_weight, w1 = 64 - w0, offset = 0
         *   single-list: w = 32 (1 << 5), offset = 0 (exact identity) */
        if (l0 && l1) {
            int16_t w0 = sl->implicit_weight[r0][r1][mb_y & 1];
            int16_t w1 = (int16_t)(64 - w0);
            uint32_t lw0 = (uint32_t)(w0 & 0xff);
            uint32_t lw1 = (uint32_t)(w1 & 0xff);
            *wa = (lw1 << 16) | lw0;
            *wb = (lw0 << 16) | lw0;
            *wc = (lw1 << 16) | lw1;
        } else {
            *wa = 0x00200020u;
            *wb = 0x00200020u;
            *wc = 0x00200020u;
        }
    }
}

/* Write the per-MB reference selection. f0[k]/f1[k] are the L0/L1 values
 * ((slot << 1) | field) of selection field k, in the order verified on
 * PSP-3000: 0x0440 holds fields 0 and 1, 0x0450 fields 2 and 3, one byte each.
 *
 * PSP-1000 (meimg) writes only 0x0440 per MB, copied unchanged from MV-predictor
 * output 0x0525. The predictor maps the raw ref_idx word 0x052c (field k at bit
 * 8k for L0, 8k + 4 for L1) through Sony's per-slice tables 0x0544/0x0545, whose
 * entries are 4-bit (slot << 1) | parity codes. The code format is from static
 * analysis; that the field positions survive the lookup is inferred and needs
 * probe 4 (docs/me-firmware-661-avc-analysis.md sections 4.3 and 7). */
static inline void write_ref_sel(int legacy, const uint8_t f0[4], const uint8_t f1[4],
                                 int write450)
{
    if (legacy) {
        AVC_WR(0x0440, ((uint32_t)(f0[0] & 15u))       | ((uint32_t)(f1[0] & 15u) << 4) |
                       ((uint32_t)(f0[1] & 15u) << 8)  | ((uint32_t)(f1[1] & 15u) << 12) |
                       ((uint32_t)(f0[2] & 15u) << 16) | ((uint32_t)(f1[2] & 15u) << 20) |
                       ((uint32_t)(f0[3] & 15u) << 24) | ((uint32_t)(f1[3] & 15u) << 28));
        return;
    }
    AVC_WR(0x0440, ((uint32_t)f1[1] << 24) | ((uint32_t)f0[1] << 16) |
                   ((uint32_t)f1[0] << 8)  |  (uint32_t)f0[0]);
    if (write450)
        AVC_WR(0x0450, ((uint32_t)f1[3] << 24) | ((uint32_t)f0[3] << 16) |
                       ((uint32_t)f1[2] << 8)  |  (uint32_t)f0[2]);
}

/* Map all MefpMcParts of one Inter MB into Bank 0x04xx's verified 4x(8x8)
 * quad layout (L0, L1, and L0+L1 bi-prediction) and return 0x0431 mode.
 * `ref_map` holds hardware reference slots: EDRAM DPB slots on PSP-2000 and
 * later, hardware slots 0..3 on PSP-1000 (`legacy`). */
static uint32_t write_mb_mvs(int legacy, const MefpSliceInfo *sl, uint8_t frame_wmode,
                             const MefpMbCmd *mb, const MefpMcPart *parts,
                             const uint8_t ref_map[2][16])
{
    /* Fast path 1: 16x16 (most common MB) — only Q0 registers are read by HW */
    if (mb->mc_count == 1 && parts[0].shape == MEFP_PART_16x16) {
        const MefpMcPart *mp = &parts[0];
        const int l0 = mp->dir_mask & 1u;
        const int l1 = (mp->dir_mask >> 1) & 1u;
        const uint32_t d = (uint32_t)((l1 << 1) | l0);
        const uint8_t raw0 = mp->ref0 & 15u;
        const uint8_t raw1 = mp->ref1 & 15u;
        const uint32_t s0 = l0 ? ((uint32_t)ref_map[0][raw0] << 1) : 0u;
        const uint32_t s1 = l1 ? ((uint32_t)ref_map[1][raw1] << 1) : 0u;
        const uint32_t v0 = l0 ? pack_mv(mp->mv[0][0], mp->mv[0][1]) : 0u;
        const uint32_t v1 = l1 ? pack_mv(mp->mv[1][0], mp->mv[1][1]) : 0u;
        /* Slim reads only field 0 here; PSP-1000 gets every field filled
         * because its field order is not confirmed yet. */
        const uint8_t r = legacy ? (uint8_t)s0 : 0u, q = legacy ? (uint8_t)s1 : 0u;
        const uint8_t f0[4] = { (uint8_t)s0, r, r, r };
        const uint8_t f1[4] = { (uint8_t)s1, q, q, q };
        write_ref_sel(legacy, f0, f1, 0);
        AVC_WR(0x0441, d | (d << 2) | (d << 4) | (d << 6));
        AVC_WR(0x0442, v0);
        AVC_WR(0x0443, v1);
        if (frame_wmode) {
            uint32_t wa, wb, wc;
            compute_quad_weights(sl, mb->mb_y, raw0, raw1, l0, l1, &wa, &wb, &wc);
            AVC_WR(0x044a, wa); AVC_WR(0x044b, wb); AVC_WR(0x044c, wc);
        }
        return 0x0000u;
    }

    /* Fast path 2: 16x8 — top = Q0 (0x0442/0x0443), bot = Q2 (0x0462/0x0463) */
    if (mb->mc_count == 2 && parts[0].shape == MEFP_PART_16x8) {
        const MefpMcPart *pt = (parts[0].y_off == 0) ? &parts[0] : &parts[1];
        const MefpMcPart *pb = (parts[0].y_off == 0) ? &parts[1] : &parts[0];
        const int t0 = pt->dir_mask & 1u, t1 = (pt->dir_mask >> 1) & 1u;
        const int b0 = pb->dir_mask & 1u, b1 = (pb->dir_mask >> 1) & 1u;
        const uint32_t dt = (uint32_t)((t1 << 1) | t0);
        const uint32_t db = (uint32_t)((b1 << 1) | b0);
        const uint8_t tr0 = pt->ref0 & 15u, tr1 = pt->ref1 & 15u;
        const uint8_t br0 = pb->ref0 & 15u, br1 = pb->ref1 & 15u;
        const uint32_t st0 = t0 ? ((uint32_t)ref_map[0][tr0] << 1) : 0u;
        const uint32_t st1 = t1 ? ((uint32_t)ref_map[1][tr1] << 1) : 0u;
        const uint32_t sb0 = b0 ? ((uint32_t)ref_map[0][br0] << 1) : 0u;
        const uint32_t sb1 = b1 ? ((uint32_t)ref_map[1][br1] << 1) : 0u;
        const uint8_t f0[4] = { (uint8_t)st0, (uint8_t)sb0, (uint8_t)sb0, (uint8_t)sb0 };
        const uint8_t f1[4] = { (uint8_t)st1, (uint8_t)sb1, (uint8_t)sb1, (uint8_t)sb1 };
        write_ref_sel(legacy, f0, f1, 1);
        AVC_WR(0x0441, dt | (db << 2) | (db << 4) | (db << 6));
        AVC_WR(0x0442, t0 ? pack_mv(pt->mv[0][0], pt->mv[0][1]) : 0u);
        AVC_WR(0x0443, t1 ? pack_mv(pt->mv[1][0], pt->mv[1][1]) : 0u);
        AVC_WR(0x0462, b0 ? pack_mv(pb->mv[0][0], pb->mv[0][1]) : 0u);
        AVC_WR(0x0463, b1 ? pack_mv(pb->mv[1][0], pb->mv[1][1]) : 0u);
        if (frame_wmode) {
            uint32_t twa, twb, twc, bwa, bwb, bwc;
            compute_quad_weights(sl, mb->mb_y, tr0, tr1, t0, t1, &twa, &twb, &twc);
            compute_quad_weights(sl, mb->mb_y, br0, br1, b0, b1, &bwa, &bwb, &bwc);
            AVC_WR(0x044a, twa); AVC_WR(0x044b, twb); AVC_WR(0x044c, twc);
            AVC_WR(0x045a, bwa); AVC_WR(0x045b, bwb); AVC_WR(0x045c, bwc);
            AVC_WR(0x046a, bwa); AVC_WR(0x046b, bwb); AVC_WR(0x046c, bwc);
            AVC_WR(0x047a, bwa); AVC_WR(0x047b, bwb); AVC_WR(0x047c, bwc);
        }
        return 0x0010u;
    }

    /* Fast path 3: 8x16 — left = Q0 (0x0442/0x0443), right = Q1 (0x0452/0x0453) */
    if (mb->mc_count == 2 && parts[0].shape == MEFP_PART_8x16) {
        const MefpMcPart *pl = (parts[0].x_off == 0) ? &parts[0] : &parts[1];
        const MefpMcPart *pr = (parts[0].x_off == 0) ? &parts[1] : &parts[0];
        const int l0 = pl->dir_mask & 1u, l1 = (pl->dir_mask >> 1) & 1u;
        const int r0 = pr->dir_mask & 1u, r1 = (pr->dir_mask >> 1) & 1u;
        const uint32_t dl = (uint32_t)((l1 << 1) | l0);
        const uint32_t dr = (uint32_t)((r1 << 1) | r0);
        const uint8_t lr0 = pl->ref0 & 15u, lr1 = pl->ref1 & 15u;
        const uint8_t rr0 = pr->ref0 & 15u, rr1 = pr->ref1 & 15u;
        const uint32_t sl0 = l0 ? ((uint32_t)ref_map[0][lr0] << 1) : 0u;
        const uint32_t sl1 = l1 ? ((uint32_t)ref_map[1][lr1] << 1) : 0u;
        const uint32_t sr0 = r0 ? ((uint32_t)ref_map[0][rr0] << 1) : 0u;
        const uint32_t sr1 = r1 ? ((uint32_t)ref_map[1][rr1] << 1) : 0u;
        const uint8_t f0[4] = { (uint8_t)sl0, (uint8_t)sr0, (uint8_t)sl0, (uint8_t)sr0 };
        const uint8_t f1[4] = { (uint8_t)sl1, (uint8_t)sr1, (uint8_t)sl1, (uint8_t)sr1 };
        write_ref_sel(legacy, f0, f1, 1);
        AVC_WR(0x0441, dl | (dr << 2) | (dl << 4) | (dr << 6));
        AVC_WR(0x0442, l0 ? pack_mv(pl->mv[0][0], pl->mv[0][1]) : 0u);
        AVC_WR(0x0443, l1 ? pack_mv(pl->mv[1][0], pl->mv[1][1]) : 0u);
        AVC_WR(0x0452, r0 ? pack_mv(pr->mv[0][0], pr->mv[0][1]) : 0u);
        AVC_WR(0x0453, r1 ? pack_mv(pr->mv[1][0], pr->mv[1][1]) : 0u);
        if (frame_wmode) {
            uint32_t lwa, lwb, lwc, rwa, rwb, rwc;
            compute_quad_weights(sl, mb->mb_y, lr0, lr1, l0, l1, &lwa, &lwb, &lwc);
            compute_quad_weights(sl, mb->mb_y, rr0, rr1, r0, r1, &rwa, &rwb, &rwc);
            AVC_WR(0x044a, lwa); AVC_WR(0x044b, lwb); AVC_WR(0x044c, lwc);
            AVC_WR(0x045a, rwa); AVC_WR(0x045b, rwb); AVC_WR(0x045c, rwc);
            AVC_WR(0x046a, lwa); AVC_WR(0x046b, lwb); AVC_WR(0x046c, lwc);
            AVC_WR(0x047a, rwa); AVC_WR(0x047b, rwb); AVC_WR(0x047c, rwc);
        }
        return 0x0020u;
    }

    uint32_t mv0[16], mv1[16];
    uint8_t  r0[4] = {0, 0, 0, 0};
    uint8_t  r1[4] = {0, 0, 0, 0};
    uint8_t  raw_r0[4] = {0, 0, 0, 0};
    uint8_t  raw_r1[4] = {0, 0, 0, 0};
    uint8_t  qdir[4] = {1, 1, 1, 1};
    uint8_t  qsub[4] = {0, 0, 0, 0};
    avc_zero32(mv0, 16);
    avc_zero32(mv1, 16);

    uint32_t reg431 = 0x0030u;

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
        const int l0 = mp->dir_mask & 1u;
        const int l1 = (mp->dir_mask >> 1) & 1u;
        const uint8_t d = (uint8_t)((l1 << 1) | l0);
        const uint32_t v0 = l0 ? pack_mv(mp->mv[0][0], mp->mv[0][1]) : 0u;
        const uint32_t v1 = l1 ? pack_mv(mp->mv[1][0], mp->mv[1][1]) : 0u;
        const uint8_t mr0 = mp->ref0 & 15u;
        const uint8_t mr1 = mp->ref1 & 15u;
        /* Hardware 0x0440/0x0450 take (slot << 1): bit 0 is field bit */
        const uint8_t s0 = l0 ? (uint8_t)(ref_map[0][mr0] << 1) : 0u;
        const uint8_t s1 = l1 ? (uint8_t)(ref_map[1][mr1] << 1) : 0u;

        for (int dy = 0; dy < bh; ++dy) {
            for (int dx = 0; dx < bw; ++dx) {
                int bx = bx0 + dx, by = by0 + dy;
                int quad = ((by >> 1) << 1) | (bx >> 1);
                int sub  = ((by & 1) << 1) | (bx & 1);
                int idx  = (quad << 2) | sub;
                mv0[idx]     = v0;
                mv1[idx]     = v1;
                r0[quad]     = s0;
                r1[quad]     = s1;
                raw_r0[quad] = mr0;
                raw_r1[quad] = mr1;
                qdir[quad]   = d;
                if (sm > qsub[quad]) qsub[quad] = sm;
            }
        }
    }

    reg431 |= ((uint32_t)qsub[0] << 8)  | ((uint32_t)qsub[1] << 10) |
              ((uint32_t)qsub[2] << 12) | ((uint32_t)qsub[3] << 14);

    const uint32_t reg_dir =
        (uint32_t)qdir[0] | ((uint32_t)qdir[1] << 2) | ((uint32_t)qdir[2] << 4) | ((uint32_t)qdir[3] << 6);

    write_ref_sel(legacy, r0, r1, 1);
    AVC_WR(0x0441, reg_dir);
    AVC_WR(0x0442, mv0[0]);  AVC_WR(0x0443, mv1[0]);
    AVC_WR(0x0444, mv0[1]);  AVC_WR(0x0445, mv1[1]);
    AVC_WR(0x0446, mv0[2]);  AVC_WR(0x0447, mv1[2]);
    AVC_WR(0x0448, mv0[3]);  AVC_WR(0x0449, mv1[3]);

    AVC_WR(0x0452, mv0[4]);  AVC_WR(0x0453, mv1[4]);
    AVC_WR(0x0454, mv0[5]);  AVC_WR(0x0455, mv1[5]);
    AVC_WR(0x0456, mv0[6]);  AVC_WR(0x0457, mv1[6]);
    AVC_WR(0x0458, mv0[7]);  AVC_WR(0x0459, mv1[7]);

    AVC_WR(0x0462, mv0[8]);  AVC_WR(0x0463, mv1[8]);
    AVC_WR(0x0464, mv0[9]);  AVC_WR(0x0465, mv1[9]);
    AVC_WR(0x0466, mv0[10]); AVC_WR(0x0467, mv1[10]);
    AVC_WR(0x0468, mv0[11]); AVC_WR(0x0469, mv1[11]);

    AVC_WR(0x0472, mv0[12]); AVC_WR(0x0473, mv1[12]);
    AVC_WR(0x0474, mv0[13]); AVC_WR(0x0475, mv1[13]);
    AVC_WR(0x0476, mv0[14]); AVC_WR(0x0477, mv1[14]);
    AVC_WR(0x0478, mv0[15]); AVC_WR(0x0479, mv1[15]);
    if (frame_wmode) {
        uint32_t wa, wb, wc;
        compute_quad_weights(sl, mb->mb_y, raw_r0[0], raw_r1[0], qdir[0] & 1, (qdir[0] >> 1) & 1, &wa, &wb, &wc);
        AVC_WR(0x044a, wa); AVC_WR(0x044b, wb); AVC_WR(0x044c, wc);
        compute_quad_weights(sl, mb->mb_y, raw_r0[1], raw_r1[1], qdir[1] & 1, (qdir[1] >> 1) & 1, &wa, &wb, &wc);
        AVC_WR(0x045a, wa); AVC_WR(0x045b, wb); AVC_WR(0x045c, wc);
        compute_quad_weights(sl, mb->mb_y, raw_r0[2], raw_r1[2], qdir[2] & 1, (qdir[2] >> 1) & 1, &wa, &wb, &wc);
        AVC_WR(0x046a, wa); AVC_WR(0x046b, wb); AVC_WR(0x046c, wc);
        compute_quad_weights(sl, mb->mb_y, raw_r0[3], raw_r1[3], qdir[3] & 1, (qdir[3] >> 1) & 1, &wa, &wb, &wc);
        AVC_WR(0x047a, wa); AVC_WR(0x047b, wb); AVC_WR(0x047c, wc);
    }
    return reg431;
}

static int alloc_evict_slot(const MeAvcMcState *st, int exclude_slot,
                            const uint8_t *pinned[8], int n_pinned)
{
    int best = -1;
    uint32_t best_age = 0xffffffffu;
    for (int i = 0; i < st->max_slots; ++i) {
        if (i == exclude_slot) continue;
        int is_pin = 0;
        for (int p = 0; p < n_pinned; ++p)
            if (st->slot_y[i] == pinned[p]) { is_pin = 1; break; }
        if (is_pin) continue;
        if (!st->slot_y[i]) return i;
        if (st->slot_age[i] < best_age) { best_age = st->slot_age[i]; best = i; }
    }
    return best;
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
    return alloc_evict_slot(st, out_slot, pinned, n_pinned);
}

int me_avc_mc_frame(MeAvcMcState *st, MefpFrameSlot *s, uint32_t sc_fallback_seq)
{
    st->last_out_slot = -1;
    if (!st->active || s->mb_count == 0) return 0;

    if (sc_fallback_seq != st->last_fallback_seq) {
        for (int i = 0; i < 8; ++i) {
            st->slot_y[i] = NULL;
            st->slot_age[i] = 0;
        }
        st->last_fallback_seq = sc_fallback_seq;
    }

    configure_dpb_geometry(st, s->mb_width, s->mb_height);
    if (st->max_slots < 2) return 0;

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

    const int full_frame_ref =
        (!s->is_nonref && s->mb_count == (unsigned)(s->mb_width * s->mb_height));

    if (!has_inter) {
        /* Reference I-frame: allocate an LRU EDRAM slot so me_reconstruct_frame
         * writes reconstructed pixels straight into EDRAM (zero DDR upload later). */
        if (full_frame_ref) {
            int out_slot = alloc_evict_slot(st, -1, NULL, 0);
            if (out_slot >= 0) {
                st->slot_y[out_slot] = NULL;
                st->slot_age[out_slot] = 0;
                st->last_out_slot = out_slot;
            }
        }
        return 0;
    }

    const MefpMcPart *mc_parts = (const MefpMcPart *)((uintptr_t)s->mc_parts | 0x80000000u);

    const uint8_t frame_wmode   = (s->slice_count > 0) ? s->slices[0].use_weight : 0u;
    const uint8_t frame_l_denom = (s->slice_count > 0) ? s->slices[0].luma_log2_denom : 0u;
    const uint8_t frame_c_denom = (s->slice_count > 0) ? s->slices[0].chroma_log2_denom : 0u;

    /* Pre-pin any already-resident reference frames needed by this frame so
     * selecting the rotating LRU out_slot never evicts an active reference. */
    const uint8_t *pinned[8];
    int n_pinned = 0;
    int max_refs = st->max_slots - 1;
    if (st->legacy_dpb && max_refs > 4) max_refs = 4;
    for (unsigned i = 0; i < s->mb_count && n_pinned < max_refs; ++i) {
        const MefpMbCmd *mb = &s->mbs[i];
        if (mb->kind != MEFP_MB_INTER || mb->mc_count == 0) continue;
        unsigned sidx = (mb->flags >> 1) & 7u;
        const MefpSliceInfo *sl = &s->slices[sidx];
        for (unsigned p = 0; p < mb->mc_count && n_pinned < max_refs; ++p) {
            const MefpMcPart *mp = &mc_parts[mb->mc_start + p];
            for (int list = 0; list < 2 && n_pinned < max_refs; ++list) {
                if (!((mp->dir_mask >> list) & 1u)) continue;
                uint8_t ridx = (list == 0 ? mp->ref0 : mp->ref1) & 15u;
                const uint8_t *ry = sl->ref_data[list][ridx][0];
                if (!ry) continue;
                int in_cache = 0;
                for (int k = 0; k < st->max_slots; ++k)
                    if (st->slot_y[k] == ry) { in_cache = 1; break; }
                if (!in_cache) continue;
                int already = 0;
                for (int k = 0; k < n_pinned; ++k)
                    if (pinned[k] == ry) { already = 1; break; }
                if (!already) pinned[n_pinned++] = ry;
            }
        }
    }

    const int out_slot = alloc_evict_slot(st, -1, pinned, n_pinned);
    if (out_slot < 0) return 0;
    st->slot_y[out_slot] = NULL;
    st->slot_age[out_slot] = 0;

    uint8_t ref_map[MEFP_MAX_SLICES][2][16];
    for (unsigned s0 = 0; s0 < MEFP_MAX_SLICES; ++s0)
        for (int l = 0; l < 2; ++l)
            for (int r = 0; r < 16; ++r)
                ref_map[s0][l][r] = 0xffu;
    avc_zero(st->mb_done_bits, sizeof(st->mb_done_bits));

    /* PSP-1000: the frame can use at most 4 reference pictures, as hardware
     * slots 0..3 that each point at any EDRAM DPB slot. MBs needing a fifth
     * picture stay on the software path. */
    int8_t  hw_of_edram[8];
    uint8_t edram_of_hw[4] = { 0, 0, 0, 0 };
    int     n_hw = 0;
    for (int i = 0; i < 8; ++i) hw_of_edram[i] = -1;

    unsigned hw_mb_cnt = 0, up_cnt = 0;
    uint64_t row_cached_mask = 0;
    for (unsigned i = 0; i < s->mb_count; ++i) {
        const MefpMbCmd *mb = &s->mbs[i];
        if (mb->kind != MEFP_MB_INTER || mb->mc_count == 0) {
            if (mb->mb_y < 64u) row_cached_mask |= (1ull << mb->mb_y);
            continue;
        }
        unsigned sidx = (mb->flags >> 1) & 7u;
        const MefpSliceInfo *sl = &s->slices[sidx];
        int mb_ok = 1;
        for (unsigned p = 0; p < mb->mc_count; ++p) {
            const MefpMcPart *mp = &mc_parts[mb->mc_start + p];
            if (!part_hw_eligible(sl, mb, mp, st->has_chroma,
                                  frame_wmode, frame_l_denom, frame_c_denom)) {
                mb_ok = 0;
                continue;
            }
            for (int list = 0; list < 2; ++list) {
                if (!((mp->dir_mask >> list) & 1u)) continue;
                uint8_t ridx = (list == 0 ? mp->ref0 : mp->ref1) & 15u;
                if (ref_map[sidx][list][ridx] != 0xffu) continue;
                const uint8_t *ry = sl->ref_data[list][ridx][0];
                if (!ry) { mb_ok = 0; continue; }
                if (st->legacy_dpb && n_hw == 4) {
                    int found = -1;
                    for (int k = 0; k < 4; ++k)
                        if (st->slot_y[edram_of_hw[k]] == ry) { found = k; break; }
                    if (found < 0) { mb_ok = 0; continue; }
                    ref_map[sidx][list][ridx] = (uint8_t)found;
                    continue;
                }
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
                uint8_t sel = (uint8_t)slot;
                if (st->legacy_dpb) {
                    if (hw_of_edram[slot] < 0) {
                        hw_of_edram[slot] = (int8_t)n_hw;
                        edram_of_hw[n_hw++] = (uint8_t)slot;
                    }
                    sel = (uint8_t)hw_of_edram[slot];
                }
                ref_map[sidx][list][ridx] = sel;
                int already = 0;
                for (int k = 0; k < n_pinned; ++k) if (pinned[k] == ry) already = 1;
                if (!already && n_pinned < 8) pinned[n_pinned++] = ry;
            }
        }
        if (mb_ok) {
            st->mb_done_bits[i >> 5] |= (1u << (i & 31u));
            ++hw_mb_cnt;
        } else if (mb->mb_y < 64u) {
            row_cached_mask |= (1ull << mb->mb_y);
        }
    }
    st->row_cached_mask = row_cached_mask;
    if (hw_mb_cnt == 0) {
        if (full_frame_ref)
            st->last_out_slot = out_slot;
        return 0;
    }
    if (up_cnt) me_avc_dcache_wbinval_all();

    /* Configure Bank 0x04xx for this frame (0x0402 = 1 disables deblocking) */
    AVC_WR(0x0000, 1); avc_delay(100); AVC_WR(0x0000, 0); avc_delay(150);
    AVC_WR(0x0112, st->has_4mb ? 5u : 1u);
    if (st->legacy_dpb) {
        /* PSP-1000 (meimg 0x8833a4e8): each reference picture k gets four
         * explicit addresses, in the order the output picture uses
         * (0x0417..0x041a = Y even, Y odd, C even, C odd rows):
         *   0x0403 + 2k / 0x0404 + 2k = luma even / odd rows,
         *   0x040b + 2k / 0x040c + 2k = chroma even / odd rows.
         * Bank spacing follows 0x0112. These are
         * static-analysis results that need a PSP-1000 probe. */
        uint32_t ye[4], yo[4], ce[4], co[4];
        for (int k = 0; k < 4; ++k) {
            const int e = (k < n_hw) ? edram_of_hw[k] : edram_of_hw[0];
            ye[k] = slot_y_even_16b(st, e);
            yo[k] = ye[k] + st->y_step_16b;
            ce[k] = st->has_chroma ? slot_c_even_16b(st, e) : st->c_base_16b;
            co[k] = ce[k] + st->c_step_16b;
        }
        AVC_WR(0x0403, ye[0]); AVC_WR(0x0404, yo[0]);
        AVC_WR(0x0405, ye[1]); AVC_WR(0x0406, yo[1]);
        AVC_WR(0x0407, ye[2]); AVC_WR(0x0408, yo[2]);
        AVC_WR(0x0409, ye[3]); AVC_WR(0x040a, yo[3]);
        AVC_WR(0x040b, ce[0]); AVC_WR(0x040c, co[0]);
        AVC_WR(0x040d, ce[1]); AVC_WR(0x040e, co[1]);
        AVC_WR(0x040f, ce[2]); AVC_WR(0x0410, co[2]);
        AVC_WR(0x0411, ce[3]); AVC_WR(0x0412, co[3]);
    } else {
        AVC_WR(0x0403, st->y_base_16b); AVC_WR(0x0404, st->y_step_16b);
        AVC_WR(0x0405, st->c_base_16b); AVC_WR(0x0406, st->c_step_16b);
    }
    AVC_WR(0x0413, 0x0000); AVC_WR(0x0414, 0x0100);
    AVC_WR(0x0415, 0x0200); AVC_WR(0x0416, 0x0300);
    AVC_WR(0x0417, slot_y_even_16b(st, out_slot));
    AVC_WR(0x0418, slot_y_even_16b(st, out_slot) + st->y_step_16b);
    const uint32_t out_c_even = st->has_chroma ? slot_c_even_16b(st, out_slot) : st->c_base_16b;
    AVC_WR(0x0419, out_c_even);
    AVC_WR(0x041a, out_c_even + st->c_step_16b);
    AVC_WR(0x0430, 0); AVC_WR(0x0431, 0); AVC_WR(0x0432, 0); AVC_WR(0x0433, 0);
    AVC_WR(0x0434, 0); AVC_WR(0x0436, 0); AVC_WR(0x0437, 0); AVC_WR(0x0438, 0);
    { uint32_t st4 = 0; for (int n = 0; n < 8192; ++n) { AVC_RD(0x0400, st4); if (st4 & 1u) break; } }
    AVC_WR(0x0400, ((uint32_t)s->mb_height << 8) | (uint32_t)s->mb_width);
    uint32_t reg401 = 0u;
    if (frame_wmode == 1u) {
        reg401 = (((uint32_t)(frame_c_denom & 7u)) << 8) |
                 (((uint32_t)(frame_l_denom & 7u)) << 4);
    } else if (frame_wmode == 2u) {
        /* Implicit bi-prediction executed via explicit mode (0x043f = 7, denom = 5). */
        reg401 = 0x00000550u;
    }
    AVC_WR(0x0401, reg401);
    AVC_WR(0x0402, 1);

    /* 0x0550/0x0551 exist only in me_t2img; meimg never writes them. */
    if (!st->legacy_dpb) {
        AVC_WR(0x0550, 0xffffffffu); AVC_WR(0x0551, 0xffffffffu);
        AVC_WR(0x0550, 0xffffffffu); AVC_WR(0x0551, 0xffffffffu);
        AVC_WR(0x0550, 0xffffffffu); AVC_WR(0x0551, 0);
        AVC_WR(0x0550, 0xffffffffu); AVC_WR(0x0551, 0);
        for (int i = 0; i < 4; ++i) { AVC_WR(0x0550, 0); AVC_WR(0x0551, 0); }
    }
    AVC_WR(0x0501, 2); AVC_WR(0x0500, 0);
    /* Set constant per-frame weights & control registers once instead of per-MB */
    AVC_WR(0x0433, 0x00500514u);
    AVC_WR(0x0480, 5);
    AVC_WR(0x0432, 0); AVC_WR(0x0434, 0);
    AVC_WR(0x0436, 0); AVC_WR(0x0437, 0);
    { uint32_t st4 = 0; for (int n = 0; n < 8192; ++n) { AVC_RD(0x0400, st4); if (st4 & 1u) break; } }
    AVC_WR(0x043f, (frame_wmode != 0u) ? 7u : 3u);
    const uint32_t init_w = (frame_wmode == 2u) ? 0x00200020u : 0x0101u;
    AVC_WR(0x044a, init_w); AVC_WR(0x044b, init_w); AVC_WR(0x044c, init_w);
    AVC_WR(0x045a, init_w); AVC_WR(0x045b, init_w); AVC_WR(0x045c, init_w);
    AVC_WR(0x046a, init_w); AVC_WR(0x046b, init_w); AVC_WR(0x046c, init_w);
    AVC_WR(0x047a, init_w); AVC_WR(0x047b, init_w); AVC_WR(0x047c, init_w);
    AVC_WR(0x0481, 0);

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
        AVC_WR(0x0430, (fl << 16) | (y << 8) | x);

        uint32_t reg431 = 0;
        if (mb && me_avc_mc_mb_done(st, mb_idx)) {
            unsigned sidx = (mb->flags >> 1) & 7u;
            reg431 = write_mb_mvs(st->legacy_dpb, &s->slices[sidx], frame_wmode,
                                  mb, &mc_parts[mb->mc_start], ref_map[sidx]);
        } else {
            AVC_WR(0x0440, 0); AVC_WR(0x0441, 0x55);
            AVC_WR(0x0442, 0); AVC_WR(0x0443, 0);
        }
        AVC_WR(0x0431, reg431);
        AVC_WR(0x04ff, 1);
    }

    const uint32_t target = ((mb_h - 1u) << 8) | (mb_w - 1u);
    uint32_t v2 = 0;
    for (int pw = 0; pw < 100000; ++pw) { AVC_RD(0x0002, v2); if (v2 == target) break; }
    __asm__ volatile("sync" ::: "memory");
    /* Invalidate ME D-cache so cached EDRAM reads see fresh AVC ASIC output.
     * Actual readback is fused per-MB in me_reconstruct_frame() right before
     * IDCT residual addition so dest_y/cb/cr stay hot in ME's 16 KB D-cache. */
    me_avc_dcache_wbinval_all();
    st->last_out_slot = out_slot;
    return 1;
}
