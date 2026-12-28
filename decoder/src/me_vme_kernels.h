#ifndef PSP_ME_VME_KERNELS_H
#define PSP_ME_VME_KERNELS_H

#include <stdint.h>

#ifndef VME_CONTEXT_WORD_COUNT
#define VME_CONTEXT_WORD_COUNT 112
#endif

#define H264_VME_IDCT4_CHAIN_LEN    6
#define H264_VME_ADD_CLIP_CHAIN_LEN 7
#define H264_VME_IDCT8_CHAIN_LEN    30

void h264_vme_build_chroma_unpack(uint32_t *ctx, int cnt);
void h264_vme_build_chroma_repack(uint32_t *ctx_lo, uint32_t *ctx_hi_e,
                                  uint32_t *ctx_hi_o, int cnt_even);
void h264_vme_build_idct4_chain(uint32_t ctxs[H264_VME_IDCT4_CHAIN_LEN][VME_CONTEXT_WORD_COUNT],
                                int n_blocks);
void h264_vme_build_add_clip_chain(uint32_t ctxs[H264_VME_ADD_CLIP_CHAIN_LEN][VME_CONTEXT_WORD_COUNT],
                                   int n_pixels_per_row, int top_off,
                                   int res_base, int tmp_pred, int tmp_out, int pack_dst);
void h264_vme_build_idct8_chain(uint32_t ctxs[H264_VME_IDCT8_CHAIN_LEN][VME_CONTEXT_WORD_COUNT],
                                int n_blocks);

#endif /* PSP_ME_VME_KERNELS_H */
