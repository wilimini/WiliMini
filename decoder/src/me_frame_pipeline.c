/* SC half of the whole-frame H.264 pipeline (8-bit 4:2:0 progressive).
 *
 * - SC runs demux, audio and H.264 CABAC/CAVLC. For eligible frames it never
 *   touches pixels: FFmpeg hooks capture compact per-macroblock commands
 *   (prediction modes, MC partitions, sparse residuals) into a frame slot.
 * - ME (mefp_recon.c) reconstructs each slot in place inside a persistent
 *   worker that consumes a FIFO command ring.
 * - Each in-flight slot holds AVFrame references to its target and reference
 *   pictures until ME completes that sequence number.
 * - Frames the pipeline cannot take (interlaced, deblocked, high bit depth...)
 *   fall back to FFmpeg's own reconstruction on SC after draining ME.
 * - The GE presenter waits on mefp_seq_is_done() before reading a frame.
 *
 * Both ME backends run the same worker. Custom Core calls it directly and
 * gives it eDRAM scratch; MIST enters through the me_entry.S trampoline and
 * uses main-RAM scratch so the firmware's eDRAM is left alone. */
#include <pspkernel.h>
#include <pspsuspend.h>
#include <me-core-mapper/me-core-mapper.h>
#include <kubridge.h>
#include <wili_log.h>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <malloc.h>
#include <string.h>

#include <libavcodec/avcodec.h>
#include <libavutil/buffer.h>
#include <libavutil/frame.h>
#include <libavutil/imgutils.h>
#include <libavutil/pixfmt.h>

#include "me_bridge.h"
#include "mefp_shared.h"
#include "me_frame_pipeline.h"

/* MIST trampoline in me_entry.S: calls mefp_me_worker, then returns to the
 * firmware handler. */
extern void me_mist_entry(void);

static MefpRing mefp_ring;
MefpDsp mefp_dsp;
static MeJob mefp_job __attribute__((aligned(64)));

/* SC-only state */
static MefpFrameSlot *mefp_slots[MEFP_FRAME_SLOTS];
static MefpMcPart    *mefp_slot_vmem_mc[MEFP_FRAME_SLOTS];
static int16_t       *mefp_slot_vmem_coeff[MEFP_FRAME_SLOTS];
static uint32_t       mefp_slot_seq[MEFP_FRAME_SLOTS];
static AVFrame       *mefp_slot_cur[MEFP_FRAME_SLOTS];
static AVFrame       *mefp_slot_refs[MEFP_FRAME_SLOTS][MEFP_MAX_HELD_REFS];
static int            mefp_slot_ref_count[MEFP_FRAME_SLOTS];
/* MIST scratch; NULL on Custom Core, which uses eDRAM. */
static uint8_t       *mefp_scratch;

static int            mefp_running;
static int            mefp_open_slot_idx = -1;
static int            mefp_open_slice_idx = -1;
static const AVFrame *mefp_open_cur_f;
static int            mefp_frame_fallback;
static int            mefp_any_sc_written;
static unsigned       mefp_next_slot;

/* Partition 5 (4 MiB volatile memory at 0x08400000) arena for Custom Core.
 * Holds the 4 ME command slots + fixed mc_parts/coeff_pool (~1.62 MiB) and
 * the remaining ~2.38 MiB serves 64-byte-aligned YUV420P frame planes before
 * overflowing to the main heap. Unlocked only after ME stops and FFmpeg frees
 * all AVFrames referencing it. */
#define MEFP_VMEM_MC_PARTS  4096u
#define MEFP_VMEM_COEFFS    131072u
static uint8_t       *mefp_vmem_base;
static size_t         mefp_vmem_size;
static size_t         mefp_vmem_slots_end;
static size_t         mefp_vmem_plane_off;
static unsigned       mefp_vmem_plane_live;
static size_t         mefp_vmem_plane_peak;
static unsigned       mefp_vmem_plane_heap;
static int            mefp_vmem_locked;

static inline int mefp_in_vmem(const void *p)
{
    if (!mefp_vmem_base || !p) return 0;
    uintptr_t a = (uintptr_t)p;
    uintptr_t lo = (uintptr_t)mefp_vmem_base;
    return a >= lo && a < lo + mefp_vmem_size;
}

static void *mefp_vmem_alloc_slot(size_t bytes)
{
    size_t aligned = (bytes + 63u) & ~(size_t)63u;
    if (!mefp_vmem_base || mefp_vmem_slots_end + aligned > mefp_vmem_size)
        return NULL;
    void *p = mefp_vmem_base + mefp_vmem_slots_end;
    mefp_vmem_slots_end += aligned;
    mefp_vmem_plane_off = mefp_vmem_slots_end;
    return p;
}

static void mefp_vmem_acquire(void)
{
    if (mefp_vmem_locked) return;
    void *ptr = NULL;
    int size = 0;
    int ret = sceKernelVolatileMemTryLock(0, &ptr, &size);
    if (ret == 0 && ptr && size >= 1024 * 1024) {
        uintptr_t raw = (uintptr_t)ptr;
        uintptr_t aligned = (raw + 63u) & ~(uintptr_t)63u;
        size_t lost = (size_t)(aligned - raw);
        mefp_vmem_base = (uint8_t *)aligned;
        mefp_vmem_size = ((size_t)size - lost) & ~(size_t)63u;
        mefp_vmem_slots_end = 0;
        mefp_vmem_plane_off = 0;
        mefp_vmem_plane_live = 0;
        mefp_vmem_plane_peak = 0;
        mefp_vmem_plane_heap = 0;
        mefp_vmem_locked = 1;
        WLOG_I(WLC_MEM, "vmem_lock ok addr=%p bytes=%u",
               mefp_vmem_base, (unsigned)mefp_vmem_size);
    } else {
        WLOG_W(WLC_MEM, "vmem_lock failed ret=0x%08x size=%d; using heap", ret, size);
    }
}

void mefp_release_vmem(void)
{
    if (!mefp_vmem_locked) return;
    WLOG_I(WLC_MEM, "vmem_unlock slots=%u planes_peak=%u heap_planes=%u live=%u running=%d",
           (unsigned)mefp_vmem_slots_end, (unsigned)mefp_vmem_plane_peak,
           mefp_vmem_plane_heap, mefp_vmem_plane_live, mefp_running);
    if (mefp_vmem_plane_live != 0 || mefp_running) return;
    sceKernelVolatileMemUnlock(0);
    mefp_vmem_base = NULL;
    mefp_vmem_size = 0;
    mefp_vmem_slots_end = 0;
    mefp_vmem_plane_off = 0;
    mefp_vmem_plane_peak = 0;
    mefp_vmem_plane_heap = 0;
    mefp_vmem_locked = 0;
}

/* Recently submitted target planes, so the presenter can find the sequence
 * number that finishes a decoded frame. */
#define MEFP_RECON_HIST 32
static const uint8_t *mefp_recon_y[MEFP_RECON_HIST];
static uint32_t       mefp_recon_seq[MEFP_RECON_HIST];
static unsigned       mefp_recon_hist_pos;
static unsigned       mefp_recon_hist_count;

static unsigned mefp_stat_recon_frames;
static unsigned mefp_stat_fallback_frames;
static unsigned mefp_stat_wait_us;
static uint64_t mefp_stat_capture_us;
static int      mefp_stat_error;

static inline volatile MefpRing *mefp_sc_ctrl(void)
{
    return (volatile MefpRing *)((uintptr_t)&mefp_ring | 0x40000000u);
}

static int mefp_wait_seq(uint32_t seq)
{
    if (!mefp_running) return 0;
    if (mefp_stat_error) return mefp_stat_error;
    if ((int)(mefp_sc_ctrl()->completed - seq) >= 0) {
        if (mefp_sc_ctrl()->error) {
            mefp_stat_error = mefp_sc_ctrl()->error;
            return mefp_stat_error;
        }
        return 0;
    }
    unsigned t0 = sceKernelGetSystemTimeLow();
    for (int spin = 0; spin < 64; ++spin) {
        if ((int)(mefp_sc_ctrl()->completed - seq) >= 0) goto done_wait;
        __asm__ volatile("nop; nop; nop; nop; nop; nop; nop; nop");
    }
    while ((int)(mefp_sc_ctrl()->completed - seq) < 0) {
        if (sceKernelGetSystemTimeLow() - t0 > MEFP_WAIT_TIMEOUT) {
            mefp_stat_error = -211;
            return mefp_stat_error;
        }
        sceKernelDelayThread(200);
    }
done_wait:
    mefp_stat_wait_us += sceKernelGetSystemTimeLow() - t0;
    if (mefp_sc_ctrl()->error) {
        mefp_stat_error = mefp_sc_ctrl()->error;
        return mefp_stat_error;
    }
    return 0;
}

static MefpCmd *mefp_reserve_cmd(void)
{
    volatile MefpRing *ctrl = mefp_sc_ctrl();
    unsigned req = ctrl->requested;
    if (req - ctrl->completed >= MEFP_RING_DEPTH) {
        if (mefp_wait_seq(req - MEFP_RING_DEPTH + 1) < 0) return NULL;
    }
    return &mefp_ring.cmds[req & (MEFP_RING_DEPTH - 1)];
}

static uint32_t mefp_submit_cmd(MefpCmd *cmd)
{
    (void)cmd;
    /* Writeback without invalidating SC D-cache so CABAC state stays hot. */
    sceKernelDcacheWritebackAll();
    __asm__ volatile("sync" ::: "memory");
    volatile MefpRing *ctrl = mefp_sc_ctrl();
    uint32_t seq = ctrl->requested + 1u;
    ctrl->requested = seq;
    __asm__ volatile("sync" ::: "memory");
    return seq;
}

static void mefp_release_slot_refs(int idx)
{
    if (mefp_slot_cur[idx]) av_frame_unref(mefp_slot_cur[idx]);
    for (int i = 0; i < mefp_slot_ref_count[idx]; ++i)
        if (mefp_slot_refs[idx][i]) av_frame_unref(mefp_slot_refs[idx][i]);
    mefp_slot_ref_count[idx] = 0;
    /* Reclaim temporary heap overflow pools once ME has finished the slot,
     * returning to the fixed vmem pools so rare dense frames do not pin
     * multi-megabyte buffers across all 4 slots. */
    MefpFrameSlot *s = mefp_slots[idx];
    if (s) {
        if (mefp_slot_vmem_mc[idx] && s->mc_parts != mefp_slot_vmem_mc[idx]) {
            free(s->mc_parts);
            s->mc_parts = mefp_slot_vmem_mc[idx];
            s->mc_cap = MEFP_VMEM_MC_PARTS;
        }
        if (mefp_slot_vmem_coeff[idx] && s->coeff_pool != mefp_slot_vmem_coeff[idx]) {
            free(s->coeff_pool);
            s->coeff_pool = mefp_slot_vmem_coeff[idx];
            s->coeff_cap = MEFP_VMEM_COEFFS;
        }
    }
}

static void mefp_abort_open_slot(void)
{
    if (mefp_open_slot_idx >= 0) {
        mefp_release_slot_refs(mefp_open_slot_idx);
        mefp_open_slot_idx = -1;
        mefp_open_slice_idx = -1;
        mefp_open_cur_f = NULL;
    }
}

int mefp_drain(void)
{
    if (!mefp_running) return 0;
    mefp_abort_open_slot();
    MefpCmd *cmd = mefp_reserve_cmd();
    if (!cmd) return mefp_stat_error;
    memset(cmd, 0, sizeof(*cmd));
    cmd->op = MEFP_OP_SYNC;
    uint32_t seq = mefp_submit_cmd(cmd);
    int ret = mefp_wait_seq(seq);
    for (int i = 0; i < MEFP_FRAME_SLOTS; ++i)
        mefp_release_slot_refs(i);
    mefp_recon_hist_count = 0;
    sceKernelDcacheWritebackInvalidateAll();
    return ret;
}

static uint32_t mefp_find_recon_seq(const uint8_t *y_plane)
{
    if (!mefp_running || !y_plane || !mefp_recon_hist_count) return 0;
    unsigned n = mefp_recon_hist_count < MEFP_RECON_HIST ? mefp_recon_hist_count : MEFP_RECON_HIST;
    for (unsigned k = 0; k < n; ++k) {
        unsigned idx = (mefp_recon_hist_pos - 1u - k) & (MEFP_RECON_HIST - 1u);
        if (mefp_recon_y[idx] == y_plane) return mefp_recon_seq[idx];
    }
    return 0;
}

int mefp_seq_is_done(uint32_t seq)
{
    if (!seq || !mefp_running) return 1;
    return (int)(mefp_sc_ctrl()->completed - seq) >= 0;
}

uint32_t mefp_prepare_present(const uint8_t *y_plane)
{
    /* SC reconstructed a fallback frame: its pixels may still sit in the SC
     * D-cache, where neither GE nor ME can see them. */
    if (mefp_any_sc_written) {
        sceKernelDcacheWritebackAll();
        mefp_any_sc_written = 0;
    }
    return mefp_find_recon_seq(y_plane);
}

/* FFmpeg H.264 hooks (0004-psp-me-frame-pipeline.patch). They run on the
 * decoder thread for every slice/macroblock/frame. */

static int mefp_hold_ref_frame(int slot_idx, const AVFrame *ref_f)
{
    if (!ref_f || !ref_f->data[0]) return 0;
    for (int i = 0; i < mefp_slot_ref_count[slot_idx]; ++i) {
        if (mefp_slot_refs[slot_idx][i]->data[0] == ref_f->data[0])
            return 0;
    }
    if (mefp_slot_ref_count[slot_idx] >= MEFP_MAX_HELD_REFS) return -1;
    AVFrame *dst = mefp_slot_refs[slot_idx][mefp_slot_ref_count[slot_idx]];
    if (av_frame_ref(dst, ref_f) < 0) return -1;
    ++mefp_slot_ref_count[slot_idx];
    return 0;
}

static int mefp_hook_slice_begin(const H264Context *h, H264SliceContext *sl)
{
    if (!mefp_running || mefp_stat_error) return 0;

    const AVFrame *cur_f = h->cur_pic_ptr ? h->cur_pic_ptr->f : NULL;
    if (mefp_open_slot_idx >= 0 &&
        (mefp_open_cur_f != cur_f || !cur_f ||
         mefp_slots[mefp_open_slot_idx]->cur_data[0] != cur_f->data[0])) {
        /* The previous picture ended without field_end (decode error or a
         * flush); discard its capture. FFmpeg reuses a DPB slot's AVFrame for
         * later pictures, so the planes, not the AVFrame, identify it. */
        mefp_abort_open_slot();
    }

    int eligible =
        cur_f && cur_f->data[0] && cur_f->data[1] && cur_f->data[2] &&
        cur_f->format == AV_PIX_FMT_YUV420P &&
        h->pixel_shift == 0 &&
        !CHROMA444(h) && !CHROMA422(h) &&
        h->picture_structure == PICT_FRAME &&
        !FRAME_MBAFF(h) &&
        !sl->is_complex &&
        !sl->deblocking_filter &&
        !(h->flags & AV_CODEC_FLAG_GRAY) &&
        !h->ps.sps->transform_bypass &&
        h->mb_width > 0 && h->mb_height > 0 &&
        h->mb_width * h->mb_height <= MEFP_MAX_MBS &&
        sl->linesize > 0 && sl->linesize <= MEFP_MAX_STRIDE &&
        sl->uvlinesize > 0 && sl->uvlinesize <= MEFP_MAX_UVSTRIDE &&
        sl->ref_count[0] <= 16 && sl->ref_count[1] <= 16;

    if (!eligible) {
        mefp_abort_open_slot();
        mefp_drain();
        mefp_frame_fallback = 1;
        mefp_any_sc_written = 1;
        ++mefp_stat_fallback_frames;
        return 0;
    }

    if (mefp_open_slot_idx < 0) {
        int idx = (int)(mefp_next_slot & (MEFP_FRAME_SLOTS - 1));
        if (mefp_slot_seq[idx]) {
            if (mefp_wait_seq(mefp_slot_seq[idx]) < 0) {
                mefp_frame_fallback = 1;
                return 0;
            }
            mefp_release_slot_refs(idx);
        }
        MefpFrameSlot *s = mefp_slots[idx];
        s->cur_data[0] = cur_f->data[0];
        s->cur_data[1] = cur_f->data[1];
        s->cur_data[2] = cur_f->data[2];
        s->linesize    = (int)sl->linesize;
        s->uvlinesize  = (int)sl->uvlinesize;
        s->mb_width    = h->mb_width;
        s->mb_height   = h->mb_height;
        s->is_nonref   = h->droppable ? 1 : 0;
        memcpy(s->block_offset, h->block_offset, sizeof(s->block_offset));
        s->mb_count     = 0;
        s->slice_count  = 0;
        s->mc_count     = 0;
        s->intra4_count = 0;
        s->coeff_count  = 0;

        if (av_frame_ref(mefp_slot_cur[idx], cur_f) < 0) {
            mefp_frame_fallback = 1;
            ++mefp_stat_fallback_frames;
            return 0;
        }
        mefp_open_slot_idx = idx;
        mefp_open_cur_f = cur_f;
        mefp_frame_fallback = 0;
        ++mefp_next_slot;
    }

    if (mefp_frame_fallback) return 0;

    MefpFrameSlot *s = mefp_slots[mefp_open_slot_idx];
    if (s->slice_count >= MEFP_MAX_SLICES) {
        mefp_abort_open_slot();
        mefp_drain();
        mefp_frame_fallback = 1;
        mefp_any_sc_written = 1;
        ++mefp_stat_fallback_frames;
        return 0;
    }

    int sidx = (int)s->slice_count++;
    mefp_open_slice_idx = sidx;
    MefpSliceInfo *si = &s->slices[sidx];
    si->ref_count[0]      = (uint8_t)sl->ref_count[0];
    si->ref_count[1]      = (uint8_t)sl->ref_count[1];
    si->use_weight        = (uint8_t)sl->pwt.use_weight;
    si->use_weight_chroma = (uint8_t)sl->pwt.use_weight_chroma;
    si->luma_log2_denom   = (uint8_t)sl->pwt.luma_log2_weight_denom;
    si->chroma_log2_denom = (uint8_t)sl->pwt.chroma_log2_weight_denom;

    for (unsigned list = 0; list < sl->list_count && list < 2; ++list) {
        for (unsigned r = 0; r < sl->ref_count[list] && r < 16; ++r) {
            const H264Ref *ref = &sl->ref_list[list][r];
            si->ref_data[list][r][0] = ref->data[0];
            si->ref_data[list][r][1] = ref->data[1];
            si->ref_data[list][r][2] = ref->data[2];
            if (ref->parent && ref->parent->f) {
                if (mefp_hold_ref_frame(mefp_open_slot_idx, ref->parent->f) < 0) {
                    mefp_abort_open_slot();
                    mefp_drain();
                    mefp_frame_fallback = 1;
                    mefp_any_sc_written = 1;
                    ++mefp_stat_fallback_frames;
                    return 0;
                }
            }
        }
    }
    if (sl->pwt.use_weight == 1) {
        for (int r = 0; r < 16; ++r) {
            for (int l = 0; l < 2; ++l) {
                si->luma_weight[r][l][0] = (int16_t)sl->pwt.luma_weight[r][l][0];
                si->luma_weight[r][l][1] = (int16_t)sl->pwt.luma_weight[r][l][1];
                for (int c = 0; c < 2; ++c) {
                    si->chroma_weight[r][l][c][0] = (int16_t)sl->pwt.chroma_weight[r][l][c][0];
                    si->chroma_weight[r][l][c][1] = (int16_t)sl->pwt.chroma_weight[r][l][c][1];
                }
            }
        }
    } else if (sl->pwt.use_weight == 2) {
        unsigned r0n = sl->ref_count[0] < 16 ? sl->ref_count[0] : 16;
        unsigned r1n = sl->ref_count[1] < 16 ? sl->ref_count[1] : 16;
        for (unsigned r0 = 0; r0 < r0n; ++r0)
            for (unsigned r1 = 0; r1 < r1n; ++r1) {
                si->implicit_weight[r0][r1][0] = (int16_t)sl->pwt.implicit_weight[r0][r1][0];
                si->implicit_weight[r0][r1][1] = (int16_t)sl->pwt.implicit_weight[r0][r1][1];
            }
    }
    return 1;
}

static inline void mefp_emit_mc(MefpFrameSlot *s, const H264SliceContext *sl,
                                int n, uint8_t shape, uint8_t x_off, uint8_t y_off,
                                int list0, int list1)
{
    MefpMcPart *pt = &s->mc_parts[s->mc_count++];
    pt->x_off    = x_off;
    pt->y_off    = y_off;
    pt->shape    = shape;
    pt->dir_mask = (uint8_t)((list0 ? 1u : 0u) | (list1 ? 2u : 0u));
    const int s8 = scan8[n];
    if (list0) {
        pt->ref0     = (uint8_t)sl->ref_cache[0][s8];
        pt->mv[0][0] = sl->mv_cache[0][s8][0];
        pt->mv[0][1] = sl->mv_cache[0][s8][1];
    }
    if (list1) {
        pt->ref1     = (uint8_t)sl->ref_cache[1][s8];
        pt->mv[1][0] = sl->mv_cache[1][s8][0];
        pt->mv[1][1] = sl->mv_cache[1][s8][1];
    }
}

/* Copy 16 or 64 int16_t coefficients from sl->mb to coeff_pool and zero sl->mb
 * in a single pass using VFPU 128-bit quads. cp is always 4-byte aligned
 * (DC-only blocks advance by 2 int16_t), blk is always 16-byte aligned. */
static __attribute__((noinline)) void mefp_copy_zero_16(int16_t *restrict cp, int16_t *restrict blk)
{
    if (!((uintptr_t)cp & 15u)) {
        __asm__ volatile(
            "vzero.q C000\n\t"
            "lv.q    C100,  0(%1)\n\t"
            "lv.q    C110, 16(%1)\n\t"
            "sv.q    C000,  0(%1)\n\t"
            "sv.q    C000, 16(%1)\n\t"
            "sv.q    C100,  0(%0)\n\t"
            "sv.q    C110, 16(%0)\n\t"
            :: "r"(cp), "r"(blk) : "memory");
    } else {
        __asm__ volatile(
            "vzero.q C000\n\t"
            "lv.q    C100,  0(%1)\n\t"
            "lv.q    C110, 16(%1)\n\t"
            "sv.q    C000,  0(%1)\n\t"
            "sv.q    C000, 16(%1)\n\t"
            "svl.q   C100, 12(%0)\n\t"
            "svr.q   C100,  0(%0)\n\t"
            "svl.q   C110, 28(%0)\n\t"
            "svr.q   C110, 16(%0)\n\t"
            :: "r"(cp), "r"(blk) : "memory");
    }
}

static __attribute__((noinline)) void mefp_copy_zero_64(int16_t *restrict cp, int16_t *restrict blk)
{
    if (!((uintptr_t)cp & 15u)) {
        __asm__ volatile(
            "vzero.q C000\n\t"
            "lv.q    C100,   0(%1)\n\t"
            "lv.q    C110,  16(%1)\n\t"
            "lv.q    C120,  32(%1)\n\t"
            "lv.q    C130,  48(%1)\n\t"
            "sv.q    C000,   0(%1)\n\t"
            "sv.q    C000,  16(%1)\n\t"
            "sv.q    C000,  32(%1)\n\t"
            "sv.q    C000,  48(%1)\n\t"
            "sv.q    C100,   0(%0)\n\t"
            "sv.q    C110,  16(%0)\n\t"
            "sv.q    C120,  32(%0)\n\t"
            "sv.q    C130,  48(%0)\n\t"
            "lv.q    C100,  64(%1)\n\t"
            "lv.q    C110,  80(%1)\n\t"
            "lv.q    C120,  96(%1)\n\t"
            "lv.q    C130, 112(%1)\n\t"
            "sv.q    C000,  64(%1)\n\t"
            "sv.q    C000,  80(%1)\n\t"
            "sv.q    C000,  96(%1)\n\t"
            "sv.q    C000, 112(%1)\n\t"
            "sv.q    C100,  64(%0)\n\t"
            "sv.q    C110,  80(%0)\n\t"
            "sv.q    C120,  96(%0)\n\t"
            "sv.q    C130, 112(%0)\n\t"
            :: "r"(cp), "r"(blk) : "memory");
    } else {
        __asm__ volatile(
            "vzero.q C000\n\t"
            "lv.q    C100,   0(%1)\n\t"
            "lv.q    C110,  16(%1)\n\t"
            "lv.q    C120,  32(%1)\n\t"
            "lv.q    C130,  48(%1)\n\t"
            "sv.q    C000,   0(%1)\n\t"
            "sv.q    C000,  16(%1)\n\t"
            "sv.q    C000,  32(%1)\n\t"
            "sv.q    C000,  48(%1)\n\t"
            "svl.q   C100,  12(%0)\n\t"
            "svr.q   C100,   0(%0)\n\t"
            "svl.q   C110,  28(%0)\n\t"
            "svr.q   C110,  16(%0)\n\t"
            "svl.q   C120,  44(%0)\n\t"
            "svr.q   C120,  32(%0)\n\t"
            "svl.q   C130,  60(%0)\n\t"
            "svr.q   C130,  48(%0)\n\t"
            "lv.q    C100,  64(%1)\n\t"
            "lv.q    C110,  80(%1)\n\t"
            "lv.q    C120,  96(%1)\n\t"
            "lv.q    C130, 112(%1)\n\t"
            "sv.q    C000,  64(%1)\n\t"
            "sv.q    C000,  80(%1)\n\t"
            "sv.q    C000,  96(%1)\n\t"
            "sv.q    C000, 112(%1)\n\t"
            "svl.q   C100,  76(%0)\n\t"
            "svr.q   C100,  64(%0)\n\t"
            "svl.q   C110,  92(%0)\n\t"
            "svr.q   C110,  80(%0)\n\t"
            "svl.q   C120, 108(%0)\n\t"
            "svr.q   C120,  96(%0)\n\t"
            "svl.q   C130, 124(%0)\n\t"
            "svr.q   C130, 112(%0)\n\t"
            :: "r"(cp), "r"(blk) : "memory");
    }
}

static inline void mefp_chroma_dc_dequant_idct(int16_t *block, int qmul)
{
    const int a = block[0] + block[16];
    const int b = block[0] - block[16];
    const int c = block[32] + block[48];
    const int d = block[32] - block[48];
    block[0]  = (int16_t)(((a + c) * qmul) >> 7);
    block[16] = (int16_t)(((b + d) * qmul) >> 7);
    block[32] = (int16_t)(((a - c) * qmul) >> 7);
    block[48] = (int16_t)(((b - d) * qmul) >> 7);
}

static __attribute__((noinline)) uint16_t mefp_pack_chroma_slow(
    const H264Context *h, H264SliceContext *sl, int mb_type, MefpFrameSlot *s)
{
    if (sl->non_zero_count_cache[scan8[CHROMA_DC_BLOCK_INDEX + 0]])
        mefp_chroma_dc_dequant_idct(
            sl->mb + 256,
            h->ps.pps->dequant4_coeff[IS_INTRA(mb_type) ? 1 : 4][sl->chroma_qp[0]][0]);
    if (sl->non_zero_count_cache[scan8[CHROMA_DC_BLOCK_INDEX + 1]])
        mefp_chroma_dc_dequant_idct(
            sl->mb + 512,
            h->ps.pps->dequant4_coeff[IS_INTRA(mb_type) ? 2 : 5][sl->chroma_qp[1]][0]);

    uint16_t mask = 0;
    int16_t *cp = s->coeff_pool + s->coeff_count;
    for (int j = 0; j < 2; ++j) {
        for (int k = 0; k < 4; ++k) {
            int idx = (j + 1) * 16 + k;
            int16_t *blk = sl->mb + (j + 1) * 256 + k * 16;
            if (sl->non_zero_count_cache[scan8[idx]]) {
                mefp_copy_zero_16(cp, blk);
                cp += 16;
                mask |= (uint16_t)(2u << (j * 8 + k * 2));
            } else if (blk[0]) {
                cp[0] = blk[0];
                cp += 2;
                blk[0] = 0;
                mask |= (uint16_t)(1u << (j * 8 + k * 2));
            }
        }
    }
    s->coeff_count = (unsigned)(cp - s->coeff_pool);
    return mask;
}

static inline uint16_t mefp_pack_chroma(const H264Context *h, H264SliceContext *sl,
                                        int mb_type, MefpFrameSlot *s)
{
    if (!(sl->cbp & 0x30)) return 0;
    return mefp_pack_chroma_slow(h, sl, mb_type, s);
}

static __attribute__((noinline)) void mefp_capture_intra_mb(
    const H264Context *h, H264SliceContext *sl, int mb_type,
    MefpFrameSlot *s, MefpMbCmd *mb)
{
    mb->chroma_pred_mode  = (uint8_t)sl->chroma_pred_mode;
    mb->intra16_pred_mode = (uint8_t)sl->intra16x16_pred_mode;
    mb->mc_start          = (uint16_t)s->mc_count;
    mb->mc_count          = 0;
    mb->tl_avail          = (uint16_t)sl->topleft_samples_available;
    mb->tr_avail          = (uint16_t)sl->topright_samples_available;
    mb->intra4_start      = (uint16_t)s->intra4_count;
    mb->luma_res_mask     = 0;
    mb->chroma_res_mask   = 0;
    if (IS_INTRA_PCM(mb_type)) {
        mb->kind = MEFP_MB_PCM;
        uint8_t *dst_pcm = (uint8_t *)(s->coeff_pool + s->coeff_count);
        memcpy(dst_pcm, sl->intra_pcm_ptr, 384);
        s->coeff_count += 192;
        return;
    }
    if (IS_INTRA4x4(mb_type)) {
        if (IS_8x8DCT(mb_type)) {
            mb->kind = MEFP_MB_INTRA8;
            uint8_t *modes = s->intra4_modes + s->intra4_count;
            int16_t *cp = s->coeff_pool + s->coeff_count;
            uint32_t lmask = 0;
            for (int k = 0; k < 4; ++k) {
                int i = k * 4;
                modes[k] = (uint8_t)sl->intra4x4_pred_mode_cache[scan8[i]];
                int nnz = sl->non_zero_count_cache[scan8[i]];
                if (nnz) {
                    int16_t *blk = sl->mb + i * 16;
                    if (nnz == 1 && blk[0]) {
                        cp[0] = blk[0];
                        cp += 2;
                        blk[0] = 0;
                        lmask |= (1u << (2 * k));
                    } else {
                        mefp_copy_zero_64(cp, blk);
                        cp += 64;
                        lmask |= (2u << (2 * k));
                    }
                }
            }
            s->intra4_count += 4;
            s->coeff_count = (unsigned)(cp - s->coeff_pool);
            mb->luma_res_mask = lmask;
        } else {
            mb->kind = MEFP_MB_INTRA4;
            uint8_t *modes = s->intra4_modes + s->intra4_count;
            int16_t *cp = s->coeff_pool + s->coeff_count;
            uint32_t lmask = 0;
            for (int i = 0; i < 16; ++i) {
                modes[i] = (uint8_t)sl->intra4x4_pred_mode_cache[scan8[i]];
                int nnz = sl->non_zero_count_cache[scan8[i]];
                if (nnz) {
                    int16_t *blk = sl->mb + i * 16;
                    if (nnz == 1 && blk[0]) {
                        cp[0] = blk[0];
                        cp += 2;
                        blk[0] = 0;
                        lmask |= (1u << (2 * i));
                    } else {
                        mefp_copy_zero_16(cp, blk);
                        cp += 16;
                        lmask |= (2u << (2 * i));
                    }
                }
            }
            s->intra4_count += 16;
            s->coeff_count = (unsigned)(cp - s->coeff_pool);
            mb->luma_res_mask = lmask;
        }
    } else {
        mb->kind = MEFP_MB_INTRA16;
        if (sl->non_zero_count_cache[scan8[LUMA_DC_BLOCK_INDEX]]) {
            h->h264dsp.h264_luma_dc_dequant_idct(
                sl->mb, sl->mb_luma_dc[0],
                h->ps.pps->dequant4_coeff[0][sl->qscale][0]);
        }
        int16_t *cp = s->coeff_pool + s->coeff_count;
        uint32_t lmask = 0;
        for (int i = 0; i < 16; ++i) {
            int16_t *blk = sl->mb + i * 16;
            if (sl->non_zero_count_cache[scan8[i]]) {
                mefp_copy_zero_16(cp, blk);
                cp += 16;
                lmask |= (2u << (2 * i));
            } else if (blk[0]) {
                cp[0] = blk[0];
                cp += 2;
                blk[0] = 0;
                lmask |= (1u << (2 * i));
            }
        }
        s->coeff_count = (unsigned)(cp - s->coeff_pool);
        mb->luma_res_mask = lmask;
    }
    mb->chroma_res_mask = mefp_pack_chroma(h, sl, mb_type, s);
}

static __attribute__((noinline)) void mefp_emit_sub_mc(MefpFrameSlot *s, const H264SliceContext *sl)
{
    for (int i = 0; i < 4; ++i) {
        const int sub = sl->sub_mb_type[i];
        const int n   = 4 * i;
        const uint8_t x_off = (uint8_t)((i & 1) << 2);
        const uint8_t y_off = (uint8_t)((i & 2) << 1);
        const int l0 = IS_DIR(sub, 0, 0), l1 = IS_DIR(sub, 0, 1);
        if (IS_SUB_8X8(sub)) {
            mefp_emit_mc(s, sl, n, MEFP_PART_8x8, x_off, y_off, l0, l1);
        } else if (IS_SUB_8X4(sub)) {
            mefp_emit_mc(s, sl, n,     MEFP_PART_8x4, x_off, y_off,     l0, l1);
            mefp_emit_mc(s, sl, n + 2, MEFP_PART_8x4, x_off, y_off + 2, l0, l1);
        } else if (IS_SUB_4X8(sub)) {
            mefp_emit_mc(s, sl, n,     MEFP_PART_4x8, x_off,     y_off, l0, l1);
            mefp_emit_mc(s, sl, n + 1, MEFP_PART_4x8, x_off + 2, y_off, l0, l1);
        } else {
            for (int j = 0; j < 4; ++j) {
                uint8_t sx = (uint8_t)(x_off + 2 * (j & 1));
                uint8_t sy = (uint8_t)(y_off + (j & 2));
                mefp_emit_mc(s, sl, n + j, MEFP_PART_4x4, sx, sy, l0, l1);
            }
        }
    }
}

static int mefp_ensure_pools(MefpFrameSlot *s, unsigned need_mc, unsigned need_coeff)
{
    if (s->mc_count + need_mc > s->mc_cap) {
        unsigned ncap = s->mc_cap ? s->mc_cap + 4096u : MEFP_INIT_MC_PARTS;
        while (ncap < s->mc_count + need_mc) ncap += 4096u;
        if (ncap > MEFP_MAX_MC_PARTS) ncap = MEFP_MAX_MC_PARTS;
        if (s->mc_count + need_mc > ncap) return -1;
        MefpMcPart *nbuf = memalign(64, ncap * sizeof(MefpMcPart));
        if (!nbuf) return -1;
        if (s->mc_parts && s->mc_count)
            memcpy(nbuf, s->mc_parts, s->mc_count * sizeof(MefpMcPart));
        if (!mefp_in_vmem(s->mc_parts)) free(s->mc_parts);
        s->mc_parts = nbuf;
        s->mc_cap = ncap;
    }
    if (s->coeff_count + need_coeff > s->coeff_cap) {
        unsigned ncap = s->coeff_cap ? s->coeff_cap + 65536u : MEFP_INIT_COEFFS;
        while (ncap < s->coeff_count + need_coeff) ncap += 65536u;
        if (ncap > MEFP_MAX_COEFFS) ncap = MEFP_MAX_COEFFS;
        if (s->coeff_count + need_coeff > ncap) return -1;
        int16_t *nbuf = memalign(64, ncap * sizeof(int16_t));
        if (!nbuf) return -1;
        if (s->coeff_pool && s->coeff_count)
            memcpy(nbuf, s->coeff_pool, s->coeff_count * sizeof(int16_t));
        if (!mefp_in_vmem(s->coeff_pool)) free(s->coeff_pool);
        s->coeff_pool = nbuf;
        s->coeff_cap = ncap;
    }
    return 0;
}

static int mefp_hook_capture_mb(const H264Context *h, H264SliceContext *sl)
{
    if (mefp_open_slot_idx < 0 || mefp_frame_fallback) return 0;

    MefpFrameSlot *s = mefp_slots[mefp_open_slot_idx];
    const int mb_xy   = sl->mb_xy;
    const int mb_type = h->cur_pic.mb_type[mb_xy];

    if (__builtin_expect(
            s->mb_count >= MEFP_MAX_MBS ||
            s->intra4_count + 16 > MEFP_MAX_MBS * 16 ||
            s->mc_count + 16 > s->mc_cap ||
            s->coeff_count + 384 > s->coeff_cap, 0)) {
        if (s->mb_count >= MEFP_MAX_MBS ||
            s->intra4_count + 16 > MEFP_MAX_MBS * 16 ||
            mefp_ensure_pools(s, 16, 384) < 0) {
            mefp_stat_error = AVERROR(ENOMEM);
            return 0;
        }
    }

    h->list_counts[mb_xy] = (uint8_t)sl->list_count;
    sl->mb_linesize   = sl->linesize;
    sl->mb_uvlinesize = sl->uvlinesize;

    MefpMbCmd *mb = &s->mbs[s->mb_count++];
    mb->mb_x        = (uint8_t)sl->mb_x;
    mb->mb_y        = (uint8_t)sl->mb_y;
    mb->flags       = (uint8_t)((mefp_open_slice_idx & 7) << 1);
    mb->coeff_start = s->coeff_count;

    if (__builtin_expect(IS_INTRA(mb_type), 0)) {
        mefp_capture_intra_mb(h, sl, mb_type, s, mb);
        return 1;
    }

    /* INTER macroblock */
    mb->kind = MEFP_MB_INTER;
    unsigned mc0 = s->mc_count;
    mb->mc_start = (uint16_t)mc0;
    mb->luma_res_mask = 0;
    if (IS_16X16(mb_type)) {
        mefp_emit_mc(s, sl, 0, MEFP_PART_16x16, 0, 0,
                     IS_DIR(mb_type, 0, 0), IS_DIR(mb_type, 0, 1));
    } else if (IS_16X8(mb_type)) {
        mefp_emit_mc(s, sl, 0, MEFP_PART_16x8, 0, 0,
                     IS_DIR(mb_type, 0, 0), IS_DIR(mb_type, 0, 1));
        mefp_emit_mc(s, sl, 8, MEFP_PART_16x8, 0, 4,
                     IS_DIR(mb_type, 1, 0), IS_DIR(mb_type, 1, 1));
    } else if (IS_8X16(mb_type)) {
        mefp_emit_mc(s, sl, 0, MEFP_PART_8x16, 0, 0,
                     IS_DIR(mb_type, 0, 0), IS_DIR(mb_type, 0, 1));
        mefp_emit_mc(s, sl, 4, MEFP_PART_8x16, 4, 0,
                     IS_DIR(mb_type, 1, 0), IS_DIR(mb_type, 1, 1));
    } else {
        mefp_emit_sub_mc(s, sl);
    }
    mb->mc_count = (uint8_t)(s->mc_count - mc0);

    if (!sl->cbp) {
        mb->chroma_res_mask = 0;
        return 1;
    }

    const int cbp_luma = sl->cbp & 15;
    if (cbp_luma) {
        int16_t *cp = s->coeff_pool + s->coeff_count;
        uint32_t lmask = 0;
        if (IS_8x8DCT(mb_type)) {
            mb->flags |= MEFP_FLAG_DCT8;
            for (int k = 0; k < 4; ++k) {
                if (!(cbp_luma & (1 << k))) continue;
                int i = k * 4;
                int nnz = sl->non_zero_count_cache[scan8[i]];
                if (nnz) {
                    int16_t *blk = sl->mb + i * 16;
                    if (nnz == 1 && blk[0]) {
                        cp[0] = blk[0];
                        cp += 2;
                        blk[0] = 0;
                        lmask |= (1u << (2 * k));
                    } else {
                        mefp_copy_zero_64(cp, blk);
                        cp += 64;
                        lmask |= (2u << (2 * k));
                    }
                }
            }
        } else {
            for (int q = 0; q < 4; ++q) {
                if (!(cbp_luma & (1 << q))) continue;
                for (int i = q * 4; i < q * 4 + 4; ++i) {
                    int nnz = sl->non_zero_count_cache[scan8[i]];
                    if (nnz) {
                        int16_t *blk = sl->mb + i * 16;
                        if (nnz == 1 && blk[0]) {
                            cp[0] = blk[0];
                            cp += 2;
                            blk[0] = 0;
                            lmask |= (1u << (2 * i));
                        } else {
                            mefp_copy_zero_16(cp, blk);
                            cp += 16;
                            lmask |= (2u << (2 * i));
                        }
                    }
                }
            }
        }
        s->coeff_count = (unsigned)(cp - s->coeff_pool);
        mb->luma_res_mask = lmask;
    }

    mb->chroma_res_mask = mefp_pack_chroma(h, sl, mb_type, s);
    return 1;
}

static void mefp_hook_frame_end(const H264Context *h, int error)
{
    (void)h;
    if (mefp_open_slot_idx < 0) return;
    int idx = mefp_open_slot_idx;
    mefp_open_slot_idx = -1;
    mefp_open_slice_idx = -1;
    mefp_open_cur_f = NULL;

    if (error < 0 || mefp_frame_fallback || mefp_stat_error) {
        mefp_release_slot_refs(idx);
        return;
    }

    MefpCmd *cmd = mefp_reserve_cmd();
    if (!cmd) {
        mefp_release_slot_refs(idx);
        return;
    }
    memset(cmd, 0, sizeof(*cmd));
    cmd->op   = MEFP_OP_RECON;
    cmd->slot = mefp_slots[idx];
    uint32_t seq = mefp_submit_cmd(cmd);
    mefp_slot_seq[idx] = seq;
    unsigned hidx = mefp_recon_hist_pos++ & (MEFP_RECON_HIST - 1u);
    mefp_recon_y[hidx] = mefp_slots[idx]->cur_data[0];
    mefp_recon_seq[hidx] = seq;
    if (mefp_recon_hist_count < MEFP_RECON_HIST) ++mefp_recon_hist_count;
    ++mefp_stat_recon_frames;
}


/* Public lifecycle */

/* Cache-line-isolated AVFrame plane pool.
 *
 * FFmpeg's default video pool allocates planes with av_malloc (16-byte aligned
 * on MIPS) and sizes them to plane_size + 31, then immediately allocates the
 * AVBuffer struct (containing refcount) via av_mallocz right behind the plane.
 * On PSP, SC and ME have separate non-coherent 64-byte D-caches: when ME
 * writes the first/last pixels of a plane and flushes its D-cache, any
 * heap header or AVBuffer sharing that 64-byte line gets overwritten with
 * stale RAM data (clobbering AVBuffer->refcount to 0 or corrupting dlmalloc).
 * Aligning both the start and size of every plane buffer to 64 bytes isolates
 * ME writes to dedicated cache lines. */
static struct {
    AVBufferPool *pools[4];
    int linesize[4];
    int width;
    int height;
    int format;
} mefp_pool = { .format = AV_PIX_FMT_NONE };

static void mefp_plane_buf_free(void *opaque, uint8_t *data)
{
    (void)opaque;
    if (mefp_in_vmem(data)) {
        if (mefp_vmem_plane_live > 0) --mefp_vmem_plane_live;
        if (mefp_vmem_plane_live == 0) mefp_vmem_plane_off = mefp_vmem_slots_end;
        return;
    }
    free(data);
}

static AVBufferRef *mefp_plane_buf_alloc(size_t size)
{
    size_t padded = (size + 63u) & ~(size_t)63u;
    uint8_t *data = NULL;
    int from_vmem = 0;
    if (mefp_vmem_base && mefp_vmem_plane_off + padded <= mefp_vmem_size) {
        data = mefp_vmem_base + mefp_vmem_plane_off;
        mefp_vmem_plane_off += padded;
        ++mefp_vmem_plane_live;
        size_t used = mefp_vmem_plane_off - mefp_vmem_slots_end;
        if (used > mefp_vmem_plane_peak) mefp_vmem_plane_peak = used;
        from_vmem = 1;
    } else {
        data = memalign(64, padded);
        if (!data) return NULL;
        ++mefp_vmem_plane_heap;
    }
    memset(data, 0, padded);
    AVBufferRef *ref = av_buffer_create(data, (int)padded, mefp_plane_buf_free, NULL, 0);
    if (!ref) {
        if (from_vmem) {
            if (mefp_vmem_plane_live > 0) --mefp_vmem_plane_live;
            if (mefp_vmem_plane_live == 0) mefp_vmem_plane_off = mefp_vmem_slots_end;
        } else {
            free(data);
        }
        return NULL;
    }
    return ref;
}

static void mefp_pool_reset(void)
{
    for (int i = 0; i < 4; ++i)
        av_buffer_pool_uninit(&mefp_pool.pools[i]);
    memset(mefp_pool.linesize, 0, sizeof(mefp_pool.linesize));
    mefp_pool.width = 0;
    mefp_pool.height = 0;
    mefp_pool.format = AV_PIX_FMT_NONE;
}

int mefp_get_buffer2(AVCodecContext *avctx, AVFrame *frame, int flags)
{
    if (avctx->codec_type != AVMEDIA_TYPE_VIDEO || avctx->hw_frames_ctx)
        return avcodec_default_get_buffer2(avctx, frame, flags);

    if (!mefp_pool.pools[0] ||
        mefp_pool.format != frame->format ||
        mefp_pool.width != frame->width ||
        mefp_pool.height != frame->height) {
        mefp_pool_reset();
        int w = frame->width;
        int h = frame->height;
        int stride_align[AV_NUM_DATA_POINTERS];
        int linesize[4];
        ptrdiff_t linesize1[4];
        size_t size[4];
        int unaligned;

        avcodec_align_dimensions2(avctx, &w, &h, stride_align);
        for (int i = 0; i < 4; ++i)
            if (stride_align[i] < 16) stride_align[i] = 16;

        do {
            int ret = av_image_fill_linesizes(linesize, avctx->pix_fmt, w);
            if (ret < 0) return ret;
            w += w & ~(w - 1);
            unaligned = 0;
            for (int i = 0; i < 4; ++i)
                unaligned |= linesize[i] % stride_align[i];
        } while (unaligned);

        for (int i = 0; i < 4; ++i)
            linesize1[i] = linesize[i];
        int ret = av_image_fill_plane_sizes(size, avctx->pix_fmt, h, linesize1);
        if (ret < 0) return ret;

        for (int i = 0; i < 4; ++i) {
            mefp_pool.linesize[i] = linesize[i];
            if (size[i]) {
                if (size[i] > (size_t)INT_MAX - 128u) {
                    mefp_pool_reset();
                    return AVERROR(EINVAL);
                }
                size_t alloc_size = (size[i] + 64u + 63u) & ~(size_t)63u;
                mefp_pool.pools[i] = av_buffer_pool_init(alloc_size, mefp_plane_buf_alloc);
                if (!mefp_pool.pools[i]) {
                    mefp_pool_reset();
                    return AVERROR(ENOMEM);
                }
            }
        }
        mefp_pool.format = frame->format;
        mefp_pool.width  = frame->width;
        mefp_pool.height = frame->height;
    }

    if (frame->data[0] || frame->data[1] || frame->data[2] || frame->data[3])
        return AVERROR(EINVAL);

    memset(frame->data, 0, sizeof(frame->data));
    frame->extended_data = frame->data;

    int i;
    for (i = 0; i < 4 && mefp_pool.pools[i]; ++i) {
        frame->linesize[i] = mefp_pool.linesize[i];
        frame->buf[i] = av_buffer_pool_get(mefp_pool.pools[i]);
        if (!frame->buf[i]) {
            av_frame_unref(frame);
            return AVERROR(ENOMEM);
        }
        frame->data[i] = frame->buf[i]->data;
    }
    for (; i < AV_NUM_DATA_POINTERS; ++i) {
        frame->data[i] = NULL;
        frame->linesize[i] = 0;
    }
    return 0;
}

static void mefp_free_slots(void)
{
    for (int i = 0; i < MEFP_FRAME_SLOTS; ++i) {
        if (mefp_slot_cur[i]) mefp_release_slot_refs(i);
        if (mefp_slots[i]) {
            if (!mefp_in_vmem(mefp_slots[i]->mc_parts)) free(mefp_slots[i]->mc_parts);
            if (!mefp_in_vmem(mefp_slots[i]->coeff_pool)) free(mefp_slots[i]->coeff_pool);
        }
        if (!mefp_in_vmem(mefp_slots[i])) free(mefp_slots[i]);
        mefp_slots[i] = NULL;
        mefp_slot_vmem_mc[i] = NULL;
        mefp_slot_vmem_coeff[i] = NULL;
        av_frame_free(&mefp_slot_cur[i]);
        for (int r = 0; r < MEFP_MAX_HELD_REFS; ++r)
            av_frame_free(&mefp_slot_refs[i][r]);
    }
}

static void mefp_aac_start_locked(void);

int mefp_start(void)
{
    const int backend = meLabBackend();
    if (backend != ME_BACKEND_CUSTOM_CORE && backend != ME_BACKEND_MIST) return AVERROR(ENODEV);
    /* A failed stop may have left ME writing into the previous scratch or vmem. */
    if (mefp_scratch || mefp_vmem_locked) return AVERROR(EBUSY);

    mefp_pool_reset();
    memset(&mefp_ring, 0, sizeof(mefp_ring));
    memset(&mefp_dsp, 0, sizeof(mefp_dsp));
    memset(&mefp_job, 0, sizeof(mefp_job));
    mefp_open_slot_idx = mefp_open_slice_idx = -1;
    mefp_open_cur_f = NULL;
    mefp_frame_fallback = 0;
    mefp_any_sc_written = 0;
    mefp_next_slot = 0;
    mefp_recon_hist_pos = 0;
    mefp_recon_hist_count = 0;
    mefp_stat_recon_frames = mefp_stat_fallback_frames = 0;
    mefp_stat_wait_us = 0;
    mefp_stat_capture_us = 0;
    mefp_stat_error = 0;

    /* Custom Core does not touch 0x88400000 (MIST writes boot params there). */
    if (backend == ME_BACKEND_CUSTOM_CORE) mefp_vmem_acquire();

    int ret;
    const unsigned init_mc = mefp_vmem_locked ? MEFP_VMEM_MC_PARTS : MEFP_INIT_MC_PARTS;
    const unsigned init_coeff = mefp_vmem_locked ? MEFP_VMEM_COEFFS : MEFP_INIT_COEFFS;
    for (int i = 0; i < MEFP_FRAME_SLOTS; ++i) {
        mefp_slots[i] = mefp_vmem_alloc_slot(sizeof(MefpFrameSlot));
        if (!mefp_slots[i]) mefp_slots[i] = memalign(64, sizeof(MefpFrameSlot));
        mefp_slot_cur[i] = av_frame_alloc();
        mefp_slot_seq[i] = 0;
        mefp_slot_ref_count[i] = 0;
        if (!mefp_slots[i] || !mefp_slot_cur[i]) goto oom;
        memset(mefp_slots[i], 0, sizeof(MefpFrameSlot));
        mefp_slots[i]->mc_parts = mefp_vmem_alloc_slot(init_mc * sizeof(MefpMcPart));
        if (!mefp_slots[i]->mc_parts) mefp_slots[i]->mc_parts = memalign(64, init_mc * sizeof(MefpMcPart));
        mefp_slots[i]->coeff_pool = mefp_vmem_alloc_slot(init_coeff * sizeof(int16_t));
        if (!mefp_slots[i]->coeff_pool) mefp_slots[i]->coeff_pool = memalign(64, init_coeff * sizeof(int16_t));
        if (!mefp_slots[i]->mc_parts || !mefp_slots[i]->coeff_pool) goto oom;
        mefp_slots[i]->mc_cap = init_mc;
        mefp_slots[i]->coeff_cap = init_coeff;
        mefp_slot_vmem_mc[i] = mefp_in_vmem(mefp_slots[i]->mc_parts) ? mefp_slots[i]->mc_parts : NULL;
        mefp_slot_vmem_coeff[i] = mefp_in_vmem(mefp_slots[i]->coeff_pool) ? mefp_slots[i]->coeff_pool : NULL;
        for (int r = 0; r < MEFP_MAX_HELD_REFS; ++r) {
            mefp_slot_refs[i][r] = av_frame_alloc();
            if (!mefp_slot_refs[i][r]) goto oom;
        }
    }
    if (mefp_vmem_locked) {
        WLOG_I(WLC_MEM, "vmem_slots used=%u remain=%u",
               (unsigned)mefp_vmem_slots_end,
               (unsigned)(mefp_vmem_size - mefp_vmem_slots_end));
    }

    unsigned entry;
    if (backend == ME_BACKEND_CUSTOM_CORE) {
        entry = (unsigned)mefp_me_worker;
        mefp_ring.emu_buf = (uint8_t *)MEFP_EDRAM_EMU_BUF;
        mefp_ring.bipred_buf = (uint8_t *)MEFP_EDRAM_BIPRED_BUF;
        /* Sony's ME driver picks the PSP-1000 AVC driver for Tachyon
         * <= 0x004FFFFF, which is exactly model 0 (PSP-1000). */
        mefp_ring.avc_legacy_dpb = (kuKernelGetModel() == 0) ? 1u : 0u;
        WLOG_I(WLC_MEM, "avc_mc register model=%s",
               mefp_ring.avc_legacy_dpb ? "psp1000" : "slim");
    } else {
        entry = (unsigned)me_mist_entry;
        mefp_scratch = memalign(64, MEFP_EMU_BUF_BYTES + MEFP_BIPRED_BUF_BYTES);
        if (!mefp_scratch) goto oom;
        mefp_ring.emu_buf = mefp_scratch;
        mefp_ring.bipred_buf = mefp_scratch + MEFP_EMU_BUF_BYTES;
    }

    mefp_dsp_init(&mefp_dsp);

    ret = meLabInit(entry);
    if (ret < 0) goto fail;
    meCoreSelectSystemTable(ret);
    sceKernelDcacheWritebackRange(&meCoreSystemTable, sizeof(meCoreSystemTable));
    sceKernelDcacheWritebackInvalidateAll();

    mefp_job.operation = 1;
    mefp_job.output = (void *)&mefp_ring;
    ret = meLabSubmit(&mefp_job);
    if (ret < 0) {
        meLabShutdown();
        goto fail;
    }

    unsigned t0 = sceKernelGetSystemTimeLow();
    while (!mefp_sc_ctrl()->ready) {
        if (sceKernelGetSystemTimeLow() - t0 > 500000u) {
            mefp_sc_ctrl()->stop = 1;
            ret = meLabWait();
            if (meLabShutdown() >= 0 && ret >= 0) {
                free(mefp_scratch);
                mefp_scratch = NULL;
                mefp_free_slots();
                mefp_release_vmem();
            } else {
                mefp_free_slots();
            }
            return -212;
        }
    }

    mefp_running = 1;
    avpriv_psp_mefp_slice_begin = mefp_hook_slice_begin;
    avpriv_psp_mefp_capture_mb  = mefp_hook_capture_mb;
    avpriv_psp_mefp_frame_end   = mefp_hook_frame_end;
    mefp_aac_start_locked();
    return 0;

oom:
    ret = AVERROR(ENOMEM);
fail:
    free(mefp_scratch);
    mefp_scratch = NULL;
    mefp_free_slots();
    mefp_release_vmem();
    return ret;
}

static uint8_t  *mefp_aac_in_buf;
static int16_t  *mefp_aac_pcm_out;
static unsigned  mefp_aac_req_seq;
static int       mefp_aac_ctx_flushed;
static volatile int mefp_aac_enabled;
static volatile int mefp_aac_in_flight;

static void mefp_aac_start_locked(void)
{
    mefp_aac_req_seq = 0;
    mefp_aac_ctx_flushed = 0;
    mefp_aac_in_flight = 0;
    if (!mefp_aac_in_buf)
        mefp_aac_in_buf = memalign(64, MEFP_AAC_MAX_PACKET);
    if (!mefp_aac_pcm_out)
        mefp_aac_pcm_out = memalign(64, MEFP_AAC_MAX_SAMPLES * 2 * sizeof(int16_t));
    /* Keep AAC decoding on SC (VFPU-accelerated, ~6% SC CPU). Offloading AAC to
     * ME forces scalar C float loops + 47 full ME D-cache flushes/s and causes
     * audio underruns whenever ME is busy on heavy 360p/480p video frames. */
    mefp_aac_enabled = 0;
}

void mefp_aac_disable(void)
{
    mefp_aac_enabled = 0;
    __asm__ volatile("" ::: "memory");
    unsigned t0 = sceKernelGetSystemTimeLow();
    while (mefp_aac_in_flight && (sceKernelGetSystemTimeLow() - t0) < 200000u)
        sceKernelDelayThread(500);
    if (mefp_aac_ctx_flushed)
        sceKernelDcacheWritebackInvalidateAll();
}

int mefp_aac_decode(struct AVCodecContext *avctx, const uint8_t *buf,
                    int size, int16_t *pcm_out)
{
    if (!mefp_aac_enabled || !mefp_running || !avctx || !buf || !pcm_out ||
        size <= 0 || size > MEFP_AAC_MAX_PACKET)
        return 0;
    mefp_aac_in_flight = 1;
    __asm__ volatile("" ::: "memory");
    if (!mefp_aac_enabled || !mefp_running) {
        mefp_aac_in_flight = 0;
        return 0;
    }

    if (!mefp_aac_ctx_flushed) {
        sceKernelDcacheWritebackInvalidateAll();
        mefp_aac_ctx_flushed = 1;
    }
    memcpy(mefp_aac_in_buf, buf, (size_t)size);
    if (size + 16 <= MEFP_AAC_MAX_PACKET)
        memset(mefp_aac_in_buf + size, 0, 16);
    sceKernelDcacheWritebackRange(mefp_aac_in_buf, (unsigned)((size + 127) & ~63));

    volatile MefpRing *c = mefp_sc_ctrl();
    c->aac_avctx   = avctx;
    c->aac_in_buf  = mefp_aac_in_buf;
    c->aac_pcm_out = mefp_aac_pcm_out;
    c->aac_in_size = size;
    __asm__ volatile("sync" ::: "memory");
    unsigned seq = ++mefp_aac_req_seq;
    c->aac_req = seq;
    __asm__ volatile("sync" ::: "memory");

    unsigned t0 = sceKernelGetSystemTimeLow();
    while (c->aac_done != seq) {
        if ((sceKernelGetSystemTimeLow() - t0) > MEFP_WAIT_TIMEOUT) {
            mefp_aac_enabled = 0;
            mefp_aac_in_flight = 0;
            return -99;
        }
        sceKernelDelayThread(500);
    }

    int rc = c->aac_ret;
    if (rc > 0 && rc <= MEFP_AAC_MAX_SAMPLES) {
        unsigned bytes = (unsigned)rc * 2u * sizeof(int16_t);
        sceKernelDcacheInvalidateRange(mefp_aac_pcm_out, (bytes + 63u) & ~63u);
        memcpy(pcm_out, mefp_aac_pcm_out, bytes);
    } else if (rc < 0) {
        sceKernelDcacheWritebackInvalidateAll();
    }
    mefp_aac_in_flight = 0;
    return rc;
}

int mefp_stop(void)
{
    mefp_aac_disable();
    avpriv_psp_mefp_slice_begin = NULL;
    avpriv_psp_mefp_capture_mb  = NULL;
    avpriv_psp_mefp_frame_end   = NULL;

    int ret = 0;
    if (mefp_running) {
        mefp_sc_ctrl()->stop = 1;
        __asm__ volatile("sync" ::: "memory");
        ret = meLabWait();
    }
    int shutdown = meLabShutdown();
    if (ret >= 0) ret = shutdown;
    /* A bridge failure means the worker may still own these allocations. */
    if (ret < 0) return ret;

    mefp_running = 0;
    free(mefp_aac_in_buf);
    free(mefp_aac_pcm_out);
    mefp_aac_in_buf = NULL;
    mefp_aac_pcm_out = NULL;
    free(mefp_scratch);
    mefp_scratch = NULL;
    mefp_free_slots();
    mefp_pool_reset();
    return 0;
}

void mefp_get_stats(MefpStats *out)
{
    if (!out) return;
    volatile MefpRing *ctrl = mefp_sc_ctrl();
    out->recon_frames    = mefp_stat_recon_frames;
    out->fallback_frames = mefp_stat_fallback_frames;
    out->intra_mbs       = ctrl->me_intra_mbs;
    out->inter_mbs       = ctrl->me_inter_mbs;
    out->wait_us         = mefp_stat_wait_us;
    out->capture_us      = mefp_stat_capture_us;
    out->me_busy_ticks   = ((uint64_t)ctrl->me_busy_ticks_hi << 32) | ctrl->me_busy_ticks_lo;
    out->me_max_ticks    = ctrl->me_max_frame_ticks;
    out->error           = mefp_stat_error ? mefp_stat_error : ctrl->error;
}
