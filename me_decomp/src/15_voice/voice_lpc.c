#include "me_types.h"

extern float me_cosf(float x); /* @ 0x8831de30 */
extern float me_acosf(float x); /* @ 0x8831db08 */
extern void  voice_copy_f32(const float *src, float *dst, s32 count); /* @ 0x8837da3c */

extern const float g_voice_lsp_init[10]; /* @ 0x003cdeac */
extern const float g_voice_lsp_const;    /* @ 0x003cdf44 */

// @target 0x8837c38c 0x38 voice_get_header_info
s32 voice_get_header_info(u32 *out, const u32 *ctx)
{
    if (out == NULL || ctx == NULL) {
        return -1;
    }
    out[2] = ctx[0];
    out[3] = ctx[1];
    out[4] = ctx[0x4ae];
    return 0;
}

// @target 0x8837c5a0 0x28 voice_get_frame_stat
s32 voice_get_frame_stat(u32 *out, const u8 *ctx)
{
    if (out == NULL || ctx == NULL) {
        return -1;
    }
    out[5] = *(const u32 *)(ctx + 0x176c);
    return 0;
}

// @target 0x8837d164 0x74 voice_lsp_to_lsf
void voice_lsp_to_lsf(const float *lsp, float *lsf, s32 order)
{
    s32 i;
    for (i = 0; i < order; i++) {
        lsf[i] = me_acosf(lsp[i]);
    }
}

// @target 0x8837d1d8 0x5c voice_lpc_bw_expand
void voice_lpc_bw_expand(float gamma, const float *in_a, u32 order, float *out_a)
{
    out_a[0] = in_a[0];
    float g = gamma;
    u32 i;
    for (i = 1; i < order; i++) {
        out_a[i] = g * in_a[i];
        g *= gamma;
    }
}

// @target 0x8837d4d8 0x58 voice_lsf_enforce_dist_4
void voice_lsf_enforce_dist_4(float min_dist, float *lsf)
{
    int i;
    for (i = 0; i < 4; i++) {
        float diff = ((lsf[i] - lsf[i + 1]) + min_dist) * 0.5f;
        if (diff > 0.0f) {
            lsf[i + 1] += diff;
            lsf[i] -= diff;
        }
    }
}

// @target 0x8837d530 0x58 voice_lsf_enforce_dist_5
void voice_lsf_enforce_dist_5(float min_dist, float *lsf)
{
    int i;
    for (i = 5; i < 10; i++) {
        float diff = ((lsf[i - 1] - lsf[i]) + min_dist) * 0.5f;
        if (diff > 0.0f) {
            lsf[i] += diff;
            lsf[i - 1] -= diff;
        }
    }
}

// @target 0x8837d588 0x58 voice_lsf_enforce_dist_9
void voice_lsf_enforce_dist_9(float min_dist, float *lsf)
{
    int i;
    for (i = 0; i < 9; i++) {
        float diff = ((lsf[i] - lsf[i + 1]) + min_dist) * 0.5f;
        if (diff > 0.0f) {
            lsf[i + 1] += diff;
            lsf[i] -= diff;
        }
    }
}

// @target 0x8837d78c 0x70 voice_lsp_history_shift
void voice_lsp_history_shift(const float *cur_lsp, float *hist)
{
    int i;
    for (i = 3; i > 0; i--) {
        voice_copy_f32(hist + (i - 1) * 10, hist + i * 10, 10);
    }
    voice_copy_f32(cur_lsp, hist, 10);
}
