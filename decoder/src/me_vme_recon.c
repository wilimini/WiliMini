/* VME2-accelerated H.264 Inter reconstruction pipeline for the PSP Media Engine.
 *
 * Runs purely on ME (no VFPU, no libc calls; compiled with
 * -fno-tree-loop-distribute-patterns -fno-builtin).
 *
 * Pipeline stages for a frame with HW Bank 0x04xx AVC MC output in ME eDRAM:
 *   1. Direct AVC eDRAM -> VME SPAD -> DDR prediction untile (Y even/odd via
 *      0x75 + 0x7d) and chroma de-interleave (ce/co via 0x75 + chroma_unpack
 *      + 0x7d) in batches of up to 30 MBs.
 *   2. Batched residual reconstruction across all HW-MC Inter MBs:
 *      - Full 4x4 IDCT + Add + Clip + Pack (luma + chroma, batches up to 120)
 *      - Full 8x8 IDCT + Add + Clip + Pack (High Profile, batches up to 60)
 *      - DC-only 4x4/8x8 blocks applied directly via uncached 32-bit SWAR
 *        (zero DMA overhead for single-DC blocks).
 *   3. If `write_through` (reference frame): batched DDR -> VME -> AVC eDRAM
 *      re-tile (Y) and re-interleave (Cb/Cr) ONLY for Inter MBs with non-zero
 *      residuals (zero-residual MBs are already final in AVC eDRAM).
 */
#include "me_vme_recon.h"
#include "me_vme_hw.h"
#include "me_vme_kernels.h"

static inline uint8_t vme_clip_u8(int x)
{
#ifdef H264_VME_HOST_TEST
    return (uint8_t)(x < 0 ? 0 : (x > 255 ? 255 : x));
#else
    int t;
    __asm__("max %0, %1, $zero\n\tmin %0, %0, %2" : "=&r"(t) : "r"(x), "r"(255));
    return (uint8_t)t;
#endif
}

#define VME_BASE_BUFF0_WOFF 0x0000u
#define VME_BASE_BUFF1_WOFF 0x0800u
#define VME_BASE_BUFF2_WOFF 0x1000u
#define VME_BASE_BUFF3_WOFF 0x1800u
#define VME_TOP_BUFF0_WOFF  0x8000u
#define VME_TOP_BUFF1_WOFF  0x8800u
#define VME_TOP_BUFF2_WOFF  0x9000u
#define VME_TOP_BUFF3_WOFF  0x9800u

typedef struct {
    uint8_t       *dst;
    const int16_t *coeff;
    uint16_t       stride;
    uint16_t       pad;
} VmeBlkItem;

typedef struct __attribute__((aligned(64))) {
    MeVmeHwState hw;

    /* Cached compiled VME contexts (rebuilt only when batch size changes) */
    uint32_t ctx_chroma_unpack[VME_CONTEXT_WORD_COUNT] __attribute__((aligned(64)));
    uint32_t ctx_chroma_repack[3][VME_CONTEXT_WORD_COUNT] __attribute__((aligned(64)));
    uint32_t ctx_idct4[H264_VME_IDCT4_CHAIN_LEN][VME_CONTEXT_WORD_COUNT] __attribute__((aligned(64)));
    uint32_t ctx_ac4[H264_VME_ADD_CLIP_CHAIN_LEN][VME_CONTEXT_WORD_COUNT] __attribute__((aligned(64)));
    uint32_t ctx_idct8[H264_VME_IDCT8_CHAIN_LEN][VME_CONTEXT_WORD_COUNT] __attribute__((aligned(64)));
    uint32_t ctx_ac8[2][H264_VME_ADD_CLIP_CHAIN_LEN][VME_CONTEXT_WORD_COUNT] __attribute__((aligned(64)));

    uint32_t ctx_list[32] __attribute__((aligned(64)));
    MeVmeDmaDesc descs[512] __attribute__((aligned(64)));

    int cached_chroma_unpack_n;
    int cached_chroma_repack_n;
    int cached_idct4_n;
    int cached_idct8_n;

    /* Batch queues */
    uint16_t   mb_batch[H264_VME_BATCH_UNTILE_MBS];
    VmeBlkItem blk4_q[H264_VME_BATCH_IDCT4_BLKS];
    VmeBlkItem blk8_q[H264_VME_BATCH_IDCT8_BLKS];
} MeVmeReconState;

static MeVmeReconState g_vme_recon __attribute__((aligned(64)));

static inline MeVmeReconState *vme_state(void)
{
#ifdef H264_VME_HOST_TEST
    return &g_vme_recon;
#else
    return (MeVmeReconState *)((uintptr_t)&g_vme_recon | 0x80000000u);
#endif
}

static inline uint32_t avc_slot_y_even_16b(const MeAvcMcState *st, int slot)
{
    return st->y_base_16b + (uint32_t)slot * st->y_step_16b * 2u;
}

static inline uint32_t avc_slot_c_even_16b(const MeAvcMcState *st, int slot)
{
    return st->c_base_16b + (uint32_t)slot * st->c_step_16b * 2u;
}

static inline void avc_mb_edram_offs(const MeAvcMcState *st, int mb_x, int mb_y,
                                     uint32_t *ye, uint32_t *yo,
                                     uint32_t *ce, uint32_t *co)
{
    const int out_slot = st->last_out_slot;
    const uint32_t bank_off = (mb_x & 1) ? st->bank_stride : 0u;
    const uint32_t band_idx = (uint32_t)(mb_x >> 1);
    const uint32_t y_band = (uint32_t)(st->mb_h * 8) * 16u;
    const uint32_t y_off  = band_idx * y_band + (uint32_t)(mb_y * 8) * 16u;
    const uint32_t y_base = avc_slot_y_even_16b(st, out_slot);
    *ye = y_base * 8u + bank_off + y_off;
    *yo = (y_base + st->y_step_16b) * 8u + bank_off + y_off;

    const uint32_t c_band = (uint32_t)(st->mb_h * 4) * 16u;
    const uint32_t c_off  = band_idx * c_band + (uint32_t)(mb_y * 4) * 16u;
    const uint32_t c_base = avc_slot_c_even_16b(st, out_slot);
    *ce = c_base * 8u + bank_off + c_off;
    *co = (c_base + st->c_step_16b) * 8u + bank_off + c_off;
}

/* Uncached 32-bit DC-only add on DDR (no ME D-cache pollution, zero DMA overhead). */
static void vme_dc_add_uncached(uint8_t *dst_cached, int16_t dc_raw, int stride, int size)
{
    int dc = (dc_raw + 32) >> 6;
    if (!dc)
        return;
#ifdef H264_VME_HOST_TEST
    uint8_t *d = dst_cached;
    for (int r = 0; r < size; ++r, d += stride) {
        for (int c = 0; c < size; ++c)
            d[c] = vme_clip_u8((int)d[c] + dc);
    }
#else
    uint8_t *d = (uint8_t *)((uintptr_t)dst_cached | 0xA0000000u);
    for (int r = 0; r < size; ++r, d += stride) {
        for (int c = 0; c < size; c += 4) {
            uint32_t w;
            __asm__ volatile("lw %0, 0(%1)" : "=r"(w) : "r"(d + c) : "memory");
            uint32_t out =
                (uint32_t)vme_clip_u8((int)(w & 0xffu) + dc) |
                ((uint32_t)vme_clip_u8((int)((w >> 8) & 0xffu) + dc) << 8) |
                ((uint32_t)vme_clip_u8((int)((w >> 16) & 0xffu) + dc) << 16) |
                ((uint32_t)vme_clip_u8((int)(w >> 24) + dc) << 24);
            __asm__ volatile("sw %0, 0(%1)" :: "r"(out), "r"(d + c) : "memory");
        }
    }
#endif
}

/* Stage 1: Untile Y (even/odd) and de-interleave Cb/Cr for a batch of <=30 MBs
 * directly from AVC eDRAM out_slot into linear DDR cur_y/cur_cb/cur_cr. */
static int vme_flush_untile_batch(MeVmeReconState *st, const MeAvcMcState *avc_mc,
                                  const MefpFrameSlot *s, uint32_t n_mb)
{
    if (!n_mb)
        return 0;

    uint8_t *cur_y  = s->cur_data[0];
    uint8_t *cur_cb = s->cur_data[1];
    uint8_t *cur_cr = s->cur_data[2];
    const uint32_t ls   = (uint32_t)s->linesize;
    const uint32_t uvls = (uint32_t)s->uvlinesize;

    /* 1a. Gather AVC eDRAM ye -> BASE_0, yo -> BASE_1 (0x75, <= 60 descs <= 120)
     *     and ce -> TOP_2, co -> TOP_3 (0x75, <= 60 descs <= 120), matching Sony's
     *     0x75 pixel-in / 0x7d pixel-out convention (0x64 reserved for s16 DCT). */
    uint32_t nd = 0;
    for (uint32_t m = 0; m < n_mb; ++m) {
        const MefpMbCmd *mb = &s->mbs[st->mb_batch[m]];
        uint32_t ye, yo, ce, co;
        avc_mb_edram_offs(avc_mc, mb->mb_x, mb->mb_y, &ye, &yo, &ce, &co);

        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_edram(ye), 0x00070003u, VME_BASE_BUFF0_WOFF + m * 64u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_edram(yo), 0x00070003u, VME_BASE_BUFF1_WOFF + m * 64u };
    }
    if (me_vme_dma_list_u8_2d_in(&st->hw, st->descs, nd, 16u, 1u, 0u, 32u) < 0)
        return -1;

    nd = 0;
    for (uint32_t m = 0; m < n_mb; ++m) {
        const MefpMbCmd *mb = &s->mbs[st->mb_batch[m]];
        uint32_t ye, yo, ce, co;
        avc_mb_edram_offs(avc_mc, mb->mb_x, mb->mb_y, &ye, &yo, &ce, &co);

        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_edram(ce), 0x00030003u, VME_TOP_BUFF2_WOFF + m * 32u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_edram(co), 0x00030003u, VME_TOP_BUFF3_WOFF + m * 32u };
    }
    if (me_vme_dma_list_u8_2d_in(&st->hw, st->descs, nd, 16u, 1u, 0u, 16u) < 0)
        return -1;

    /* 1b. Write Y even rows (BASE_0) and odd rows (BASE_1) directly to DDR at stride 2*ls. */
    nd = 0;
    for (uint32_t m = 0; m < n_mb; ++m) {
        const MefpMbCmd *mb = &s->mbs[st->mb_batch[m]];
        uint8_t *dy = cur_y + (size_t)(mb->mb_y * 16) * ls + (size_t)(mb->mb_x * 16);
        /* 8 rows x 4 u32 = 8 rows x 16 bytes; contiguous 64 spad words (single group of 32 u32). */
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(dy),      0x00070003u, VME_BASE_BUFF0_WOFF + m * 64u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(dy + ls), 0x00070003u, VME_BASE_BUFF1_WOFF + m * 64u };
    }
    if (me_vme_dma_list_u8_2d_out(&st->hw, st->descs, nd, ls * 2u, 1u, 0u, 32u) < 0)
        return -1;

    /* 1c. Run VME chroma de-interleave + XPCR 2x u8 pack:
     *     TOP_2/TOP_3 -> BASE_0 (Cb_e), BASE_1 (Cr_e), BASE_2 (Cb_o), BASE_3 (Cr_o). */
    if (st->cached_chroma_unpack_n != (int)n_mb) {
        h264_vme_build_chroma_unpack(st->ctx_chroma_unpack, (int)(n_mb * 32u - 1u));
        st->cached_chroma_unpack_n = (int)n_mb;
    }
    st->ctx_list[0] = me_vme_phys_ptr(st->ctx_chroma_unpack);
    if (me_vme_kick_chain(&st->hw, st->ctx_list, 1u) < 0)
        return -1;

    /* 1d. Write Cb_even, Cr_even, Cb_odd, Cr_odd directly to DDR at stride 2*uvls. */
    nd = 0;
    for (uint32_t m = 0; m < n_mb; ++m) {
        const MefpMbCmd *mb = &s->mbs[st->mb_batch[m]];
        uint8_t *dcb = cur_cb + (size_t)(mb->mb_y * 8) * uvls + (size_t)(mb->mb_x * 8);
        uint8_t *dcr = cur_cr + (size_t)(mb->mb_y * 8) * uvls + (size_t)(mb->mb_x * 8);
        /* 4 rows x 2 u32 = 4 rows x 8 bytes; contiguous 16 spad words (single group of 8 u32). */
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(dcb),        0x00030001u, VME_BASE_BUFF0_WOFF + m * 16u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(dcr),        0x00030001u, VME_BASE_BUFF1_WOFF + m * 16u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(dcb + uvls), 0x00030001u, VME_BASE_BUFF2_WOFF + m * 16u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(dcr + uvls), 0x00030001u, VME_BASE_BUFF3_WOFF + m * 16u };
    }
    if (me_vme_dma_list_u8_2d_out(&st->hw, st->descs, nd, uvls * 2u, 1u, 0u, 8u) < 0)
        return -1;

    return 0;
}

/* Stage 2a: Flush a batch of <= 120 4x4 H.264 residual blocks through VME:
 *   0x64 Coeff IN -> 6-ctx IDCT4 chain -> 0x75 Pred IN -> 7-ctx Add+Clip+Pack -> 0x7d OUT. */
static int vme_flush_idct4_batch(MeVmeReconState *st, uint32_t n4)
{
    if (!n4)
        return 0;

    /* 1. Gather sparse 4x4 coefficients directly from coeff_pool into TOP_0..3. */
    uint32_t nd = 0;
    for (uint32_t b = 0; b < n4; ++b) {
        const int16_t *cp = st->blk4_q[b].coeff;
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(cp +  0), 1u, VME_TOP_BUFF0_WOFF + b * 4u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(cp +  4), 1u, VME_TOP_BUFF1_WOFF + b * 4u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(cp +  8), 1u, VME_TOP_BUFF2_WOFF + b * 4u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(cp + 12), 1u, VME_TOP_BUFF3_WOFF + b * 4u };
    }
    if (me_vme_dma_list_s16_in(&st->hw, st->descs, nd) < 0)
        return -1;

    /* 2. Build (or reuse cached) IDCT4 + Add/Clip/Pack context chains. */
    if (st->cached_idct4_n != (int)n4) {
        h264_vme_build_idct4_chain(st->ctx_idct4, (int)n4);
        h264_vme_build_add_clip_chain(st->ctx_ac4, (int)(n4 * 4u),
                                      0x000, 0x000, 0x200, 0x400, 0x000);
        st->cached_idct4_n = (int)n4;
    }

    /* 3. Execute 6-stage IDCT4 chain in one hardware kick (vme_kick_mode_a). */
    for (unsigned k = 0; k < H264_VME_IDCT4_CHAIN_LEN; ++k)
        st->ctx_list[k] = me_vme_phys_ptr(st->ctx_idct4[k]);
    if (me_vme_kick_chain(&st->hw, st->ctx_list, H264_VME_IDCT4_CHAIN_LEN) < 0)
        return -1;

    /* 4. Gather 4x4 prediction rows (4 bytes = 1 u32 = 2 spad words/row) into TOP_0..3. */
    nd = 0;
    for (uint32_t b = 0; b < n4; ++b) {
        const uint8_t *p = st->blk4_q[b].dst;
        const uint32_t stride = st->blk4_q[b].stride;
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(p + 0u * stride), 0x00000000u, VME_TOP_BUFF0_WOFF + b * 2u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(p + 1u * stride), 0x00000000u, VME_TOP_BUFF1_WOFF + b * 2u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(p + 2u * stride), 0x00000000u, VME_TOP_BUFF2_WOFF + b * 2u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(p + 3u * stride), 0x00000000u, VME_TOP_BUFF3_WOFF + b * 2u };
    }
    if (me_vme_dma_list_u8_2d_in(&st->hw, st->descs, nd, 4u, 1u, 0u, 1u) < 0)
        return -1;

    /* 5. Execute 7-stage Unpack + >>6 + Add + Clip + XPCR Pack chain in one kick. */
    for (unsigned k = 0; k < H264_VME_ADD_CLIP_CHAIN_LEN; ++k)
        st->ctx_list[k] = me_vme_phys_ptr(st->ctx_ac4[k]);
    if (me_vme_kick_chain(&st->hw, st->ctx_list, H264_VME_ADD_CLIP_CHAIN_LEN) < 0)
        return -1;

    /* 6. Scatter packed 4x4 results from BASE_0..3[0x000] back to DDR (1 u32/row). */
    nd = 0;
    for (uint32_t b = 0; b < n4; ++b) {
        uint8_t *p = st->blk4_q[b].dst;
        const uint32_t stride = st->blk4_q[b].stride;
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(p + 0u * stride), 0x00000000u, VME_BASE_BUFF0_WOFF + b * 2u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(p + 1u * stride), 0x00000000u, VME_BASE_BUFF1_WOFF + b * 2u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(p + 2u * stride), 0x00000000u, VME_BASE_BUFF2_WOFF + b * 2u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(p + 3u * stride), 0x00000000u, VME_BASE_BUFF3_WOFF + b * 2u };
    }
    if (me_vme_dma_list_u8_2d_out(&st->hw, st->descs, nd, 4u, 1u, 0u, 1u) < 0)
        return -1;

    return 0;
}

/* Stage 2b: Flush a batch of <= 60 8x8 High Profile residual blocks through VME. */
static int vme_flush_idct8_batch(MeVmeReconState *st, uint32_t n8)
{
    if (!n8)
        return 0;

    /* 1. Gather sparse 8x8 coefficients: even rows (0,2,4,6) -> TOP Q0, odd rows (1,3,5,7) -> TOP Q2. */
    uint32_t nd = 0;
    for (uint32_t b = 0; b < n8; ++b) {
        const int16_t *cp = st->blk8_q[b].coeff;
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(cp +  0), 3u, VME_TOP_BUFF0_WOFF + 0x000u + b * 8u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(cp + 16), 3u, VME_TOP_BUFF1_WOFF + 0x000u + b * 8u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(cp + 32), 3u, VME_TOP_BUFF2_WOFF + 0x000u + b * 8u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(cp + 48), 3u, VME_TOP_BUFF3_WOFF + 0x000u + b * 8u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(cp +  8), 3u, VME_TOP_BUFF0_WOFF + 0x400u + b * 8u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(cp + 24), 3u, VME_TOP_BUFF1_WOFF + 0x400u + b * 8u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(cp + 40), 3u, VME_TOP_BUFF2_WOFF + 0x400u + b * 8u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(cp + 56), 3u, VME_TOP_BUFF3_WOFF + 0x400u + b * 8u };
    }
    if (me_vme_dma_list_s16_in(&st->hw, st->descs, nd) < 0)
        return -1;

    /* 2. Build (or reuse cached) 30-stage IDCT8 + 2x7 Add/Clip/Pack chains. */
    if (st->cached_idct8_n != (int)n8) {
        h264_vme_build_idct8_chain(st->ctx_idct8, (int)n8);
        h264_vme_build_add_clip_chain(st->ctx_ac8[0], (int)(n8 * 8u),
                                      0x000, 0x000, 0x600, 0x200, 0x000);
        h264_vme_build_add_clip_chain(st->ctx_ac8[1], (int)(n8 * 8u),
                                      0x400, 0x400, 0x600, 0x200, 0x100);
        st->cached_idct8_n = (int)n8;
    }

    /* 3. Execute 30-stage IDCT8 chain (automatically chunked at <= 9 contexts/kick). */
    for (unsigned k = 0; k < H264_VME_IDCT8_CHAIN_LEN; ++k)
        st->ctx_list[k] = me_vme_phys_ptr(st->ctx_idct8[k]);
    if (me_vme_kick_chain(&st->hw, st->ctx_list, H264_VME_IDCT8_CHAIN_LEN) < 0)
        return -1;

    /* 4. Gather 8x8 prediction rows into TOP_0..3:
     *    Q0 (0x000): rows (0,1,6,7); Q2 (0x400): rows (2,3,4,5) (2 u32 = 8 bytes/row). */
    nd = 0;
    for (uint32_t b = 0; b < n8; ++b) {
        const uint8_t *p = st->blk8_q[b].dst;
        const uint32_t stride = st->blk8_q[b].stride;
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(p + 0u * stride), 0x00000001u, VME_TOP_BUFF0_WOFF + 0x000u + b * 4u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(p + 1u * stride), 0x00000001u, VME_TOP_BUFF1_WOFF + 0x000u + b * 4u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(p + 6u * stride), 0x00000001u, VME_TOP_BUFF2_WOFF + 0x000u + b * 4u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(p + 7u * stride), 0x00000001u, VME_TOP_BUFF3_WOFF + 0x000u + b * 4u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(p + 2u * stride), 0x00000001u, VME_TOP_BUFF0_WOFF + 0x400u + b * 4u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(p + 3u * stride), 0x00000001u, VME_TOP_BUFF1_WOFF + 0x400u + b * 4u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(p + 4u * stride), 0x00000001u, VME_TOP_BUFF2_WOFF + 0x400u + b * 4u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(p + 5u * stride), 0x00000001u, VME_TOP_BUFF3_WOFF + 0x400u + b * 4u };
    }
    if (me_vme_dma_list_u8_2d_in(&st->hw, st->descs, nd, 8u, 1u, 0u, 2u) < 0)
        return -1;

    /* 5. Execute Add+Clip+Pack Half 0 (rows 0,1,6,7 -> BASE[0x000]) and Half 1 (rows 2,3,4,5 -> BASE[0x100]). */
    for (unsigned k = 0; k < H264_VME_ADD_CLIP_CHAIN_LEN; ++k)
        st->ctx_list[k] = me_vme_phys_ptr(st->ctx_ac8[0][k]);
    if (me_vme_kick_chain(&st->hw, st->ctx_list, H264_VME_ADD_CLIP_CHAIN_LEN) < 0)
        return -1;

    for (unsigned k = 0; k < H264_VME_ADD_CLIP_CHAIN_LEN; ++k)
        st->ctx_list[k] = me_vme_phys_ptr(st->ctx_ac8[1][k]);
    if (me_vme_kick_chain(&st->hw, st->ctx_list, H264_VME_ADD_CLIP_CHAIN_LEN) < 0)
        return -1;

    /* 6. Scatter packed 8x8 results back to DDR (2 u32 = 8 bytes/row). */
    nd = 0;
    for (uint32_t b = 0; b < n8; ++b) {
        uint8_t *p = st->blk8_q[b].dst;
        const uint32_t stride = st->blk8_q[b].stride;
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(p + 0u * stride), 0x00000001u, VME_BASE_BUFF0_WOFF + 0x000u + b * 4u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(p + 1u * stride), 0x00000001u, VME_BASE_BUFF1_WOFF + 0x000u + b * 4u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(p + 6u * stride), 0x00000001u, VME_BASE_BUFF2_WOFF + 0x000u + b * 4u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(p + 7u * stride), 0x00000001u, VME_BASE_BUFF3_WOFF + 0x000u + b * 4u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(p + 2u * stride), 0x00000001u, VME_BASE_BUFF0_WOFF + 0x100u + b * 4u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(p + 3u * stride), 0x00000001u, VME_BASE_BUFF1_WOFF + 0x100u + b * 4u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(p + 4u * stride), 0x00000001u, VME_BASE_BUFF2_WOFF + 0x100u + b * 4u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(p + 5u * stride), 0x00000001u, VME_BASE_BUFF3_WOFF + 0x100u + b * 4u };
    }
    if (me_vme_dma_list_u8_2d_out(&st->hw, st->descs, nd, 8u, 1u, 0u, 2u) < 0)
        return -1;

    return 0;
}

/* Stage 3: Batched reference write-through DDR -> VME -> AVC eDRAM out_slot
 * for ONLY residual-modified luma/chroma MBs. */
static int vme_flush_wt_luma_batch(MeVmeReconState *st, const MeAvcMcState *avc_mc,
                                   const MefpFrameSlot *s, uint32_t n_mb)
{
    if (!n_mb)
        return 0;

    uint8_t *cur_y = s->cur_data[0];
    const uint32_t ls = (uint32_t)s->linesize;

    uint32_t nd = 0;
    for (uint32_t m = 0; m < n_mb; ++m) {
        const MefpMbCmd *mb = &s->mbs[st->mb_batch[m]];
        uint8_t *sy = cur_y + (size_t)(mb->mb_y * 16) * ls + (size_t)(mb->mb_x * 16);
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(sy),      0x00070003u, VME_BASE_BUFF0_WOFF + m * 64u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(sy + ls), 0x00070003u, VME_BASE_BUFF1_WOFF + m * 64u };
    }
    if (me_vme_dma_list_u8_2d_in(&st->hw, st->descs, nd, ls * 2u, 1u, 0u, 32u) < 0)
        return -1;

    nd = 0;
    for (uint32_t m = 0; m < n_mb; ++m) {
        const MefpMbCmd *mb = &s->mbs[st->mb_batch[m]];
        uint32_t ye, yo, ce, co;
        avc_mb_edram_offs(avc_mc, mb->mb_x, mb->mb_y, &ye, &yo, &ce, &co);
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_edram(ye), 0x00070003u, VME_BASE_BUFF0_WOFF + m * 64u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_edram(yo), 0x00070003u, VME_BASE_BUFF1_WOFF + m * 64u };
    }
    if (me_vme_dma_list_u8_2d_out(&st->hw, st->descs, nd, 16u, 1u, 0u, 32u) < 0)
        return -1;

    return 0;
}

static int vme_flush_wt_chroma_batch(MeVmeReconState *st, const MeAvcMcState *avc_mc,
                                     const MefpFrameSlot *s, uint32_t n_mb)
{
    if (!n_mb)
        return 0;

    uint8_t *cur_cb = s->cur_data[1];
    uint8_t *cur_cr = s->cur_data[2];
    const uint32_t uvls = (uint32_t)s->uvlinesize;

    /* 1. Gather planar Cb/Cr even & odd rows from DDR into TOP_0..3. */
    uint32_t nd = 0;
    for (uint32_t m = 0; m < n_mb; ++m) {
        const MefpMbCmd *mb = &s->mbs[st->mb_batch[m]];
        uint8_t *scb = cur_cb + (size_t)(mb->mb_y * 8) * uvls + (size_t)(mb->mb_x * 8);
        uint8_t *scr = cur_cr + (size_t)(mb->mb_y * 8) * uvls + (size_t)(mb->mb_x * 8);
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(scb),        0x00030001u, VME_TOP_BUFF0_WOFF + m * 16u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(scr),        0x00030001u, VME_TOP_BUFF1_WOFF + m * 16u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(scb + uvls), 0x00030001u, VME_TOP_BUFF2_WOFF + m * 16u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_ptr(scr + uvls), 0x00030001u, VME_TOP_BUFF3_WOFF + m * 16u };
    }
    if (me_vme_dma_list_u8_2d_in(&st->hw, st->descs, nd, uvls * 2u, 1u, 0u, 8u) < 0)
        return -1;

    /* 2. Re-interleave into AVC eDRAM (Cr<<8)|Cb format in BASE_0 (ce) & BASE_2 (co). */
    const int n_pairs = (int)(n_mb * 16u);
    const int cnt_even = (n_pairs | 1) - 1;
    if (st->cached_chroma_repack_n != (int)n_mb) {
        h264_vme_build_chroma_repack(st->ctx_chroma_repack[0],
                                     st->ctx_chroma_repack[1],
                                     st->ctx_chroma_repack[2],
                                     cnt_even);
        st->cached_chroma_repack_n = (int)n_mb;
    }
    for (unsigned k = 0; k < 3u; ++k)
        st->ctx_list[k] = me_vme_phys_ptr(st->ctx_chroma_repack[k]);
    if (me_vme_kick_chain(&st->hw, st->ctx_list, 3u) < 0)
        return -1;

    /* 3. Write 64B ce & 64B co straight into AVC eDRAM out_slot (4 rows x 4 u32 = 64B). */
    nd = 0;
    for (uint32_t m = 0; m < n_mb; ++m) {
        const MefpMbCmd *mb = &s->mbs[st->mb_batch[m]];
        uint32_t ye, yo, ce, co;
        avc_mb_edram_offs(avc_mc, mb->mb_x, mb->mb_y, &ye, &yo, &ce, &co);
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_edram(ce), 0x00030003u, VME_BASE_BUFF0_WOFF + m * 32u };
        st->descs[nd++] = (MeVmeDmaDesc){ me_vme_phys_edram(co), 0x00030003u, VME_BASE_BUFF2_WOFF + m * 32u };
    }
    if (me_vme_dma_list_u8_2d_out(&st->hw, st->descs, nd, 16u, 1u, 0u, 16u) < 0)
        return -1;

    return 0;
}

int me_vme_recon_init(void)
{
    MeVmeReconState *st = vme_state();
    st->cached_chroma_unpack_n = -1;
    st->cached_chroma_repack_n = -1;
    st->cached_idct4_n = -1;
    st->cached_idct8_n = -1;
    return me_vme_hw_init(&st->hw);
}

void me_vme_recon_shutdown(void)
{
    MeVmeReconState *st = vme_state();
    me_vme_hw_shutdown(&st->hw);
}

int me_vme_recon_is_active(void)
{
    MeVmeReconState *st = vme_state();
    return st->hw.active && !st->hw.faulted;
}

unsigned me_vme_recon_inter_frame(const MeAvcMcState *avc_mc,
                                  const MefpFrameSlot *s,
                                  int write_through,
                                  uint32_t *done_bits,
                                  unsigned *out_vme_inter_mbs)
{
    MeVmeReconState *st = vme_state();
    if (out_vme_inter_mbs)
        *out_vme_inter_mbs = 0;

    if (!st->hw.active || st->hw.faulted || !avc_mc || !avc_mc->active ||
        !avc_mc->has_chroma || avc_mc->last_out_slot < 0 || s->mb_count == 0)
        return 0;

    /* Alignment guards required by 32-bit VME DMAC transfers. */
    if ((((uintptr_t)s->cur_data[0] | (uintptr_t)s->cur_data[1] |
          (uintptr_t)s->cur_data[2] | (uintptr_t)s->linesize |
          (uintptr_t)s->uvlinesize) & 3u) != 0u)
        return 0;

    const unsigned words = (MEFP_MAX_MBS + 31u) / 32u;
    for (unsigned i = 0; i < words; ++i)
        done_bits[i] = 0u;

    /* Stage 1: Untile all HW-MC Inter MB predictions directly from AVC eDRAM -> DDR. */
    uint32_t batch_n = 0;
    unsigned total_vme = 0;
    for (unsigned idx = 0; idx < s->mb_count; ++idx) {
        const MefpMbCmd *mb = &s->mbs[idx];
        if (mb->kind != MEFP_MB_INTER || !me_avc_mc_mb_done(avc_mc, idx))
            continue;
        st->mb_batch[batch_n++] = (uint16_t)idx;
        if (batch_n == H264_VME_BATCH_UNTILE_MBS) {
            if (vme_flush_untile_batch(st, avc_mc, s, batch_n) < 0)
                return 0;
            batch_n = 0;
        }
        ++total_vme;
    }
    if (batch_n > 0) {
        if (vme_flush_untile_batch(st, avc_mc, s, batch_n) < 0)
            return 0;
    }
    if (total_vme == 0)
        return 0;

    /* Stage 2: Queue sparse 4x4 and 8x8 residual blocks into VME batches,
     * applying DC-only blocks inline via uncached 32-bit SWAR (zero DMA overhead). */
    uint8_t *cur_y  = s->cur_data[0];
    uint8_t *cur_cb = s->cur_data[1];
    uint8_t *cur_cr = s->cur_data[2];
    const int ls   = s->linesize;
    const int uvls = s->uvlinesize;
    const int *bo  = s->block_offset;
#ifdef H264_VME_HOST_TEST
    const int16_t *coeff_base = s->coeff_pool;
#else
    const int16_t *coeff_base = (const int16_t *)((uintptr_t)s->coeff_pool | 0x80000000u);
#endif

    uint32_t q4 = 0, q8 = 0;
    for (unsigned idx = 0; idx < s->mb_count; ++idx) {
        const MefpMbCmd *mb = &s->mbs[idx];
        if (mb->kind != MEFP_MB_INTER || !me_avc_mc_mb_done(avc_mc, idx))
            continue;

        const int16_t *cp = coeff_base + mb->coeff_start;
        if (mb->luma_res_mask) {
            uint8_t *dy = cur_y + (mb->mb_y * 16) * ls + mb->mb_x * 16;
            if (mb->flags & MEFP_FLAG_DCT8) {
                for (int k = 0; k < 4; ++k) {
                    unsigned code = (mb->luma_res_mask >> (2 * k)) & 3u;
                    if (code == 1u) {
                        vme_dc_add_uncached(dy + bo[k * 4], cp[0], ls, 8);
                        cp += 2;
                    } else if (code == 2u) {
                        st->blk8_q[q8++] = (VmeBlkItem){ dy + bo[k * 4], cp, (uint16_t)ls, 0u };
                        cp += 64;
                        if (q8 == H264_VME_BATCH_IDCT8_BLKS) {
                            if (vme_flush_idct8_batch(st, q8) < 0)
                                return 0;
                            q8 = 0;
                        }
                    }
                }
            } else {
                for (int i = 0; i < 16; ++i) {
                    unsigned code = (mb->luma_res_mask >> (2 * i)) & 3u;
                    if (code == 1u) {
                        vme_dc_add_uncached(dy + bo[i], cp[0], ls, 4);
                        cp += 2;
                    } else if (code == 2u) {
                        st->blk4_q[q4++] = (VmeBlkItem){ dy + bo[i], cp, (uint16_t)ls, 0u };
                        cp += 16;
                        if (q4 == H264_VME_BATCH_IDCT4_BLKS) {
                            if (vme_flush_idct4_batch(st, q4) < 0)
                                return 0;
                            q4 = 0;
                        }
                    }
                }
            }
        }

        if (mb->chroma_res_mask) {
            uint8_t *dcb = cur_cb + (mb->mb_y * 8) * uvls + mb->mb_x * 8;
            uint8_t *dcr = cur_cr + (mb->mb_y * 8) * uvls + mb->mb_x * 8;
            for (int k = 0; k < 4; ++k) {
                unsigned code = (mb->chroma_res_mask >> (2 * k)) & 3u;
                if (code == 1u) {
                    vme_dc_add_uncached(dcb + bo[16 + k], cp[0], uvls, 4);
                    cp += 2;
                } else if (code == 2u) {
                    st->blk4_q[q4++] = (VmeBlkItem){ dcb + bo[16 + k], cp, (uint16_t)uvls, 0u };
                    cp += 16;
                    if (q4 == H264_VME_BATCH_IDCT4_BLKS) {
                        if (vme_flush_idct4_batch(st, q4) < 0)
                            return 0;
                        q4 = 0;
                    }
                }
            }
            for (int k = 0; k < 4; ++k) {
                unsigned code = (mb->chroma_res_mask >> (8 + 2 * k)) & 3u;
                if (code == 1u) {
                    vme_dc_add_uncached(dcr + bo[32 + k], cp[0], uvls, 4);
                    cp += 2;
                } else if (code == 2u) {
                    st->blk4_q[q4++] = (VmeBlkItem){ dcr + bo[32 + k], cp, (uint16_t)uvls, 0u };
                    cp += 16;
                    if (q4 == H264_VME_BATCH_IDCT4_BLKS) {
                        if (vme_flush_idct4_batch(st, q4) < 0)
                            return 0;
                        q4 = 0;
                    }
                }
            }
        }
    }

    /* Flush tail batches */
    if (q4 > 0 && vme_flush_idct4_batch(st, q4) < 0)
        return 0;
    if (q8 > 0 && vme_flush_idct8_batch(st, q8) < 0)
        return 0;

    /* Drain uncached DC-only SWAR stores before Stage 3 DMAC reads DDR. */
    me_vme_sync();

    /* Stage 3: If reference frame, write residual-modified MBs back to AVC eDRAM out_slot.
     * Note: Stage 1 + Stage 2 have already written final DDR pixels for every VME Inter MB;
     * if Stage 3 faults midway, recover via ME MIPS me_avc_mc_store_mb() instead of re-running
     * Pass 2 (which would double-add residuals on already-updated eDRAM MBs). */
    if (write_through) {
        int wt_failed = 0;
        batch_n = 0;
        for (unsigned idx = 0; idx < s->mb_count && !wt_failed; ++idx) {
            const MefpMbCmd *mb = &s->mbs[idx];
            if (mb->kind != MEFP_MB_INTER || !me_avc_mc_mb_done(avc_mc, idx) || !mb->luma_res_mask)
                continue;
            st->mb_batch[batch_n++] = (uint16_t)idx;
            if (batch_n == H264_VME_BATCH_UNTILE_MBS) {
                if (vme_flush_wt_luma_batch(st, avc_mc, s, batch_n) < 0)
                    wt_failed = 1;
                batch_n = 0;
            }
        }
        if (!wt_failed && batch_n > 0 && vme_flush_wt_luma_batch(st, avc_mc, s, batch_n) < 0)
            wt_failed = 1;

        batch_n = 0;
        for (unsigned idx = 0; idx < s->mb_count && !wt_failed; ++idx) {
            const MefpMbCmd *mb = &s->mbs[idx];
            if (mb->kind != MEFP_MB_INTER || !me_avc_mc_mb_done(avc_mc, idx) || !mb->chroma_res_mask)
                continue;
            st->mb_batch[batch_n++] = (uint16_t)idx;
            if (batch_n == H264_VME_BATCH_UNTILE_MBS) {
                if (vme_flush_wt_chroma_batch(st, avc_mc, s, batch_n) < 0)
                    wt_failed = 1;
                batch_n = 0;
            }
        }
        if (!wt_failed && batch_n > 0 && vme_flush_wt_chroma_batch(st, avc_mc, s, batch_n) < 0)
            wt_failed = 1;

        if (wt_failed) {
#ifdef H264_VME_HOST_TEST
            return 0;
#else
            const uint8_t *sy_base  = (const uint8_t *)((uintptr_t)cur_y  | 0x80000000u);
            const uint8_t *scb_base = (const uint8_t *)((uintptr_t)cur_cb | 0x80000000u);
            const uint8_t *scr_base = (const uint8_t *)((uintptr_t)cur_cr | 0x80000000u);
            for (unsigned idx = 0; idx < s->mb_count; ++idx) {
                const MefpMbCmd *mb = &s->mbs[idx];
                if (mb->kind != MEFP_MB_INTER || !me_avc_mc_mb_done(avc_mc, idx))
                    continue;
                const int sy = (mb->luma_res_mask != 0u);
                const int sc = (mb->chroma_res_mask != 0u);
                if (sy || sc) {
                    me_avc_mc_store_mb(avc_mc, mb->mb_x, mb->mb_y,
                                       sy_base  + (mb->mb_y * 16) * ls   + mb->mb_x * 16,
                                       scb_base + (mb->mb_y * 8)  * uvls + mb->mb_x * 8,
                                       scr_base + (mb->mb_y * 8)  * uvls + mb->mb_x * 8,
                                       ls, uvls, sy, sc);
                }
            }
#endif
        }
    }

    /* Mark all VME-reconstructed Inter MBs complete for Pass 2. */
    for (unsigned idx = 0; idx < s->mb_count; ++idx) {
        const MefpMbCmd *mb = &s->mbs[idx];
        if (mb->kind == MEFP_MB_INTER && me_avc_mc_mb_done(avc_mc, idx))
            done_bits[idx >> 5] |= (1u << (idx & 31u));
    }
    me_vme_sync();

    if (out_vme_inter_mbs)
        *out_vme_inter_mbs = total_vme;
    return total_vme;
}
