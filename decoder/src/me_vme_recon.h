/* VME2-accelerated batched H.264 Inter reconstruction for the Custom Core ME
 * worker. Uses direct AVC eDRAM <-> VME DMAC scatter-gather transfers and
 * chained vmegc-compiled VME contexts for:
 *   - Direct AVC eDRAM luma untile & chroma Cb/Cr de-interleave
 *   - Batched H.264 4x4 integer IDCT + residual add + [0..255] clip
 *   - Batched H.264 8x8 integer IDCT (High Profile) + residual add + clip
 *   - Reference frame AVC eDRAM write-through (luma re-tile + chroma re-pack)
 */
#ifndef PSP_ME_VME_RECON_H
#define PSP_ME_VME_RECON_H

#include "mefp_shared.h"
#include "me_avc_mc.h"

/* Sony MPEG-4 aligned batch sizes (3,840 pixels/batch for 8x8 & 16x16 untile). */
#define H264_VME_BATCH_UNTILE_MBS   30u  /* <= 32 MBs (1024 chroma words, 1920 luma words) */
#define H264_VME_BATCH_IDCT4_BLKS  120u  /* 120 x 4x4 = 1,920 px (480 words <= Q0 512) */
#define H264_VME_BATCH_IDCT8_BLKS   60u  /*  60 x 8x8 = 3,840 px (480 words <= Q0 512) */

/* Lifecycle: initialize/shutdown VME2 hardware on the ME worker.
 * Returns 0 on success, <0 if VME2 failed to initialize (caller falls back to ME MIPS). */
int me_vme_recon_init(void);
void me_vme_recon_shutdown(void);
int me_vme_recon_is_active(void);

/* Reconstruct all HW-MC-completed Inter macroblocks in frame `s` using VME2
 * batches directly from AVC eDRAM (`avc_mc->last_out_slot`) into DDR
 * (`cur_y/cb/cr`), and when `write_through != 0`, write residual-modified MBs
 * back into `avc_mc->last_out_slot`.
 *
 * Precondition: `me_avc_mc_frame()` just completed with `avc_mc->has_chroma == 1`
 * and ME D-cache is clean (no dirty/stale lines for `cur_y/cb/cr` or eDRAM).
 *
 * Populates `done_bits[(MEFP_MAX_MBS+31)/32]` with 1 for every MB reconstructed
 * by VME2 (so the caller skips those MBs in Pass 2 and only runs Intra/SW-MC
 * MBs on ME MIPS).
 *
 * Returns the number of Inter MBs reconstructed by VME2 (0 on fallback/fault). */
unsigned me_vme_recon_inter_frame(const MeAvcMcState *avc_mc,
                                  const MefpFrameSlot *s,
                                  int write_through,
                                  uint32_t *done_bits,
                                  unsigned *out_vme_inter_mbs);

#endif /* PSP_ME_VME_RECON_H */
