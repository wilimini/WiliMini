/*
 * G.729 / G.729B / G.729D / G.729E LSP quantizers (SID & speech), G.729B VAD,
 * backward-LP autocorrelation & interpolation, CNG excitation generator,
 * synthesis/residual filters, and MA gain predictor.
 * Covers 0x88383e64 .. 0x88386be4 (30 functions).
 */
#include "me_types.h"

extern float jpeg_csc_flt_1db08(float x);
extern float jpeg_csc_flt_1de30(float x);
extern float jpeg_csc_helper_1def8(float x);
extern float jpeg_csc_flt_1e0f4(float x);
extern float jpeg_csc_flt_1e558(float base, float exp);
extern float jpeg_csc_flt_1f64c(float x);

/* Sibling functions in 15_voice */
extern void  g729_set_zero(u32 *dst, s32 n);
extern void  g729_copy_words(const u32 *src, u32 *dst, s32 n);
extern s32   g729_random_s16(s16 *seed);
extern void  g729_vec_sub(const float *a, const float *b, float *out, s16 n);
extern float g729_dot_product(const float *a, const float *b, s16 n);
extern void  g729_vec_lincomb(float c1, float c2, const float *v1, const float *v2, float *out, s16 n);
extern void  g729_vec_scale(float s, const float *in, float *out, s16 n);
extern void  g729_lsp_get_quant(const float *cb1, const float *cb2, s32 code0, s32 code1, s32 code2,
                                const float *fg, const float *freq_prev, float *lsf_out,
                                const float *fg_sum, float *lsf_ele_out, u8 *err_ctx);
extern void  g729_lsp_prev_compose(const float *lsf_ele, float *lsf_out, const float *fg,
                                   const float *freq_prev, const float *fg_sum);
extern void  g729_lsp_prev_extract(const float *lsf, float *lsf_ele, const float *fg,
                                   const float *freq_prev, const float *fg_sum_inv);
extern void  g729_lsp_stability(float *lsf, u8 *err_ctx);

extern void  voice_flt_7d4d8(float min_gap, float *lsf);
extern void  voice_flt_7d530(float min_gap, float *lsf);
extern void  voice_flt_7d588(float min_gap, float *lsf);
extern void  voice_fn_7d78c(const float *lsf_q, float *freq_prev);
extern void  voice_fn_87730(float g_pitch, float g_code, u8 *cng_state);
extern void  voice_flt_87764(float *exc, s32 t0, s32 frac, s32 len);
extern void  voice_flt_878d8(float g_pitch, u32 t0, u8 *taming);

#define R_F32(addr) (*(const float *)(addr))
#define R_U32(addr) (*(const u32 *)(addr))

/* Forward declarations */
void  g729_sid_lsfq_2(const float *wegt_in, const float *wegt, s32 n_modes, float *lsf_q,
                      s32 *mode_out, s32 n_cand2, s32 *idx_out, const s32 *cb_sizes);
void  g729_sid_lsfq_stage1(const float *cand_in, s32 n_modes, float *res_out, s32 n_best,
                           s32 *idx1_out, s32 *mode_out, const s32 *map1, s32 cb_size);
void  g729_sid_lsfq_stage2(const float *res_in, const float *wegt, s32 n_in, float *res_out,
                           s32 n_best, s32 *idx2_out, const s32 *modes_in, s32 *best_cand_out,
                           const s32 *map2, s32 cb_size);
void  g729_lsp_qua_cs(const float *lsf_in, float *lsf_q, u32 *ana, float *freq_prev,
                      float *lsf_ele, u8 *err_ctx);
void  g729_relspwed(const float *lsf, const float *wegt, float *lsf_q,
                    const float *cb1, const float *cb2, const float *fg,
                    float *freq_prev, const float *fg_sum, const float *fg_sum_inv,
                    u32 *ana, float *lsf_ele, u8 *err_ctx);
void  g729_lsp_pre_select(const float *rbuf, const float *cb1, u32 *cand);
void  g729_lsp_select_1(const float *rbuf, const float *cb1_vec, const float *wegt,
                        const float *cb2, u32 *idx);
void  g729_lsp_select_2(const float *rbuf, const float *cb1_vec, const float *wegt,
                        const float *cb2, u32 *idx);
void  g729_lsp_get_tdist(const float *wegt, const float *buf, float *tdist,
                         const float *rbuf, const float *fg_sum);
void  g729_lsp_last_select(const float *tdist, s32 *mode);
void  g729_get_wegt(const float *lsf, float *wegt);
s32   g729_vad_make_decision(float d_el, float d_ef, float d_sd, float d_zc);
float g729_gauss_rand(s16 *seed);

/* @target 0x88383e64 0x28c g729_sid_lsfq_encode */
void g729_sid_lsfq_encode(const float *lsp_in, float *lsp_q_out, float *freq_prev,
                          s32 *prm_out, u8 *enc)
{
    s32 cb_sizes[2];
    s32 idx_pair[2];
    float lsf[10], lsf_q[10], wegt[10], lsf_ele[10], cand_in[20];
    s32 mode = 0, i;

    cb_sizes[0] = *(const s32 *)0x883ce1f0;
    cb_sizes[1] = *(const s32 *)0x883ce1f4;

    for (i = 0; i < 10; i++)
        lsf[i] = jpeg_csc_flt_1db08(lsp_in[i]);

    if (lsf[0] < R_F32(0x8835a958)) lsf[0] = R_F32(0x8835a958);
    for (i = 0; i < 9; i++) {
        if (lsf[i + 1] - lsf[i] < R_F32(0x8835aa94))
            lsf[i + 1] = lsf[i] + R_F32(0x8835aa94);
    }
    if (lsf[9] > R_F32(0x8835a960)) lsf[9] = R_F32(0x8835a960);
    if (lsf[9] < lsf[8]) lsf[8] = lsf[9] - R_F32(0x8835a95c);

    g729_get_wegt(lsf, wegt);
    for (mode = 0; mode < 2; mode++) {
        g729_lsp_prev_extract(lsf, cand_in + mode * 10,
                              (const float *)(0x883ccf44 + mode * 0xa0),
                              freq_prev,
                              (const float *)(0x883ce114 + mode * 0x28));
    }

    g729_sid_lsfq_2(cand_in, wegt, 2, lsf_ele, &mode, 1, idx_pair, cb_sizes);
    prm_out[0] = mode;
    prm_out[1] = idx_pair[0];
    prm_out[2] = idx_pair[1];

    voice_flt_7d588(R_F32(0x8835a94c), lsf_ele);
    g729_lsp_prev_compose(lsf_ele, lsf_q,
                          (const float *)(0x883ccf44 + mode * 0xa0),
                          freq_prev,
                          (const float *)(0x883ce0c4 + mode * 0x28));
    voice_fn_7d78c(lsf_ele, freq_prev);
    g729_lsp_stability(lsf_q, enc + 0x16f4);
    for (i = 0; i < 10; i++)
        lsp_q_out[i] = jpeg_csc_flt_1de30(lsf_q[i]);
}

/* @target 0x883840f0 0x1e4 g729_sid_lsfq_2 */
void g729_sid_lsfq_2(const float *cand_in, const float *wegt, s32 n_modes, float *lsf_ele_out,
                     s32 *mode_out, s32 n_cand2, s32 *idx_out, const s32 *cb_sizes)
{
    const float *cb1    = (const float *)0x883cb504;
    const float *cb2    = (const float *)0x883cc904;
    const s32   *map1   = (const s32   *)0x883cdfc4;
    const s32   *map2_l = (const s32   *)0x883ce044;
    const s32   *map2_h = (const s32   *)0x883ce084;
    s32 idx1[10], idx2[10], modes1[10], best_c[10];
    float res1[100], res2[100];
    s32 i, i2;

    g729_sid_lsfq_stage1(cand_in, n_modes, res1, 4, idx1, modes1, map1, cb_sizes[0]);
    g729_sid_lsfq_stage2(res1, wegt, 4, res2, n_cand2, idx2, modes1, best_c, map2_l, cb_sizes[1]);

    idx_out[0] = idx1[best_c[0]];
    idx_out[1] = idx2[0];
    *mode_out  = modes1[best_c[0]];

    g729_copy_words((const u32 *)(cb1 + map1[idx_out[0]] * 10), (u32 *)lsf_ele_out, 10);
    i2 = idx_out[1];
    for (i = 0; i < 5; i++)
        lsf_ele_out[i] += cb2[map2_l[i2] * 10 + i];
    for (i = 0; i < 5; i++)
        lsf_ele_out[5 + i] += cb2[map2_h[i2] * 10 + 5 + i];
}

/* @target 0x883842d4 0x2b0 g729_sid_lsfq_stage1 */
void g729_sid_lsfq_stage1(const float *cand_in, s32 n_modes, float *res_out, s32 n_best,
                          s32 *idx1_out, s32 *mode_out, const s32 *map1, s32 cb_size)
{
    const float *cb1 = (const float *)0x883cb504;
    const float *mode_w = (const float *)0x883ce164;
    s32 best_m[12], best_i[12];
    float dist[100], min_d[12];
    s32 m, k, j;

    for (k = 0; k < n_best; k++)
        min_d[k] = R_F32(0x8835aa84);

    for (m = 0; m < n_modes; m++) {
        for (k = 0; k < cb_size; k++) {
            const float *c = cb1 + map1[k] * 10;
            const float *x = cand_in + m * 10;
            float d = 0.0f;
            for (j = 0; j < 10; j++) {
                float diff = x[j] - c[j];
                d += diff * diff;
            }
            dist[m * cb_size + k] = d * mode_w[m];
        }
    }

    for (k = 0; k < n_best; k++) {
        best_m[k] = 0;
        best_i[k] = 0;
        for (m = 0; m < n_modes; m++) {
            for (j = 0; j < cb_size; j++) {
                float d = dist[m * cb_size + j];
                if (d < min_d[k]) {
                    min_d[k] = d;
                    best_i[k] = j;
                    best_m[k] = m;
                }
            }
        }
        dist[best_m[k] * cb_size + best_i[k]] = R_F32(0x8835aa84);
    }

    for (k = 0; k < n_best; k++) {
        const float *x = cand_in + best_m[k] * 10;
        const float *c = cb1 + map1[best_i[k]] * 10;
        for (j = 0; j < 10; j++)
            res_out[k * 10 + j] = x[j] - c[j];
        mode_out[k] = best_m[k];
        idx1_out[k] = best_i[k];
    }
}

/* @target 0x88384584 0x428 g729_sid_lsfq_stage2 */
void g729_sid_lsfq_stage2(const float *res_in, const float *wegt, s32 n_in, float *res_out,
                          s32 n_best, s32 *idx2_out, const s32 *modes_in, s32 *best_cand_out,
                          const s32 *map2, s32 cb_size)
{
    const float *cb2    = (const float *)0x883cc904;
    const float *fg_sum = (const float *)0x883ce0c4;
    s32 best_c[12], best_i[12];
    float dist[100], min_d[12];
    s32 c, k, j;

    for (k = 0; k < n_best; k++)
        min_d[k] = R_F32(0x8835aa84);

    for (c = 0; c < n_in; c++) {
        s32 m = modes_in[c];
        for (k = 0; k < cb_size; k++) {
            const float *cl = cb2 + map2[k] * 10;
            const float *ch = cb2 + map2[k + 16] * 10 + 5;
            const float *fg = fg_sum + m * 10;
            const float *x  = res_in + c * 10;
            float d = 0.0f;
            for (j = 0; j < 5; j++) {
                float diff = x[j] - cl[j];
                d += wegt[j] * fg[j] * fg[j] * diff * diff;
            }
            for (j = 0; j < 5; j++) {
                float diff = x[5 + j] - ch[j];
                d += wegt[5 + j] * fg[5 + j] * fg[5 + j] * diff * diff;
            }
            dist[c * cb_size + k] = d;
        }
    }

    for (k = 0; k < n_best; k++) {
        best_c[k] = 0;
        best_i[k] = 0;
        for (c = 0; c < n_in; c++) {
            for (j = 0; j < cb_size; j++) {
                float d = dist[c * cb_size + j];
                if (d < min_d[k]) {
                    min_d[k] = d;
                    best_i[k] = j;
                    best_c[k] = c;
                }
            }
        }
        dist[best_c[k] * cb_size + best_i[k]] = R_F32(0x8835aa84);
    }

    for (k = 0; k < n_best; k++) {
        const float *x  = res_in + best_c[k] * 10;
        const float *cl = cb2 + map2[best_i[k]] * 10;
        const float *ch = cb2 + map2[best_i[k] + 16] * 10 + 5;
        for (j = 0; j < 5; j++)
            res_out[k * 10 + j] = x[j] - cl[j];
        for (j = 0; j < 5; j++)
            res_out[k * 10 + 5 + j] = x[5 + j] - ch[j];
        best_cand_out[k] = best_c[k];
        idx2_out[k] = best_i[k];
    }
}

/* @target 0x883849ac 0xd8 g729_qua_lsp */
void g729_qua_lsp(const float *lsp_in, float *lsp_q_out, u32 *ana,
                  float *freq_prev, float *lsf_ele, u8 *err_ctx)
{
    float lsf[10], lsf_q[10];
    s32 i;
    for (i = 0; i < 10; i++)
        lsf[i] = jpeg_csc_flt_1db08(lsp_in[i]);
    g729_lsp_qua_cs(lsf, lsf_q, ana, freq_prev, lsf_ele, err_ctx);
    for (i = 0; i < 10; i++)
        lsp_q_out[i] = jpeg_csc_flt_1de30(lsf_q[i]);
}

/* @target 0x88384a84 0xb0 g729_lsp_qua_cs */
void g729_lsp_qua_cs(const float *lsf_in, float *lsf_q, u32 *ana,
                     float *freq_prev, float *lsf_ele, u8 *err_ctx)
{
    float wegt[10];
    g729_get_wegt(lsf_in, wegt);
    g729_relspwed(lsf_in, wegt, lsf_q,
                  (const float *)0x883cb504, (const float *)0x883cc904,
                  (const float *)0x883cce04, freq_prev,
                  (const float *)0x883cd084, (const float *)0x883cd0d4,
                  ana, lsf_ele, err_ctx);
}

/* @target 0x88384b34 0x2e8 g729_relspwed */
void g729_relspwed(const float *lsf, const float *wegt, float *lsf_q,
                   const float *cb1, const float *cb2, const float *fg,
                   float *freq_prev, const float *fg_sum, const float *fg_sum_inv,
                   u32 *ana, float *lsf_ele, u8 *err_ctx)
{
    u32 cand[2], cand1[2], cand2[2];
    float tdist[2], rbuf[10], buf[10];
    s32 mode, best_mode = 0, i;

    for (mode = 0; mode < 2; mode++) {
        u32 c0 = 0, c1 = 0, c2 = 0;
        g729_lsp_prev_extract(lsf, rbuf, fg + mode * 40, freq_prev, fg_sum_inv + mode * 10);
        g729_lsp_pre_select(rbuf, cb1, &c0);
        cand[mode] = c0;

        g729_lsp_select_1(rbuf, cb1 + c0 * 10, wegt, cb2, &c1);
        cand1[mode] = c1;
        for (i = 0; i < 5; i++)
            buf[i] = cb1[c0 * 10 + i] + cb2[c1 * 10 + i];
        voice_flt_7d4d8(R_F32(0x8835a94c), buf);

        g729_lsp_select_2(rbuf, cb1 + c0 * 10, wegt, cb2, &c2);
        cand2[mode] = c2;
        for (i = 5; i < 10; i++)
            buf[i] = cb1[c0 * 10 + i] + cb2[c2 * 10 + i];
        voice_flt_7d530(R_F32(0x8835a94c), buf);
        voice_flt_7d588(R_F32(0x8835a954), buf);

        g729_lsp_get_tdist(wegt, buf, &tdist[mode], rbuf, fg_sum + mode * 10);
    }

    g729_lsp_last_select(tdist, &best_mode);
    ana[0] = ((u32)best_mode << 7) | cand[best_mode];
    ana[1] = (cand1[best_mode] << 5) | cand2[best_mode];

    g729_lsp_get_quant(cb1, cb2, (s32)cand[best_mode], (s32)cand1[best_mode], (s32)cand2[best_mode],
                       fg + best_mode * 40, freq_prev, lsf_q,
                       fg_sum + best_mode * 10, lsf_ele, err_ctx);
}

/* @target 0x88384e1c 0x128 g729_lsp_pre_select */
void g729_lsp_pre_select(const float *rbuf, const float *cb1, u32 *cand)
{
    u32 i;
    float dmin = R_F32(0x8835aa84);
    *cand = 0;
    for (i = 0; i < 128U; i++) {
        const float *c = cb1 + i * 10U;
        float d = 0.0f;
        s32 j;
        for (j = 0; j < 10; j++) {
            float diff = rbuf[j] - c[j];
            d += diff * diff;
        }
        if (d < dmin) {
            dmin = d;
            *cand = i;
        }
    }
}

/* @target 0x88384f44 0xc8 g729_lsp_select_1 */
void g729_lsp_select_1(const float *rbuf, const float *cb1_vec, const float *wegt,
                       const float *cb2, u32 *idx)
{
    float diff[5];
    u32 i, j;
    float dmin = R_F32(0x8835aa84);

    for (j = 0; j < 5U; j++)
        diff[j] = rbuf[j] - cb1_vec[j];
    *idx = 0;
    for (i = 0; i < 32U; i++) {
        const float *c = cb2 + i * 10U;
        float d = 0.0f;
        for (j = 0; j < 5U; j++) {
            float e = diff[j] - c[j];
            d += wegt[j] * e * e;
        }
        if (d < dmin) { dmin = d; *idx = i; }
    }
}

/* @target 0x8838500c 0xcc g729_lsp_select_2 */
void g729_lsp_select_2(const float *rbuf, const float *cb1_vec, const float *wegt,
                       const float *cb2, u32 *idx)
{
    float diff[10];
    u32 i, j;
    float dmin = R_F32(0x8835aa84);

    for (j = 5U; j < 10U; j++)
        diff[j] = rbuf[j] - cb1_vec[j];
    *idx = 0;
    for (i = 0; i < 32U; i++) {
        const float *c = cb2 + i * 10U + 5U;
        float d = 0.0f;
        for (j = 5U; j < 10U; j++) {
            float e = diff[j] - c[j - 5U];
            d += wegt[j] * e * e;
        }
        if (d < dmin) { dmin = d; *idx = i; }
    }
}

/* @target 0x883850d8 0x60 g729_lsp_get_tdist */
void g729_lsp_get_tdist(const float *wegt, const float *buf, float *tdist,
                        const float *rbuf, const float *fg_sum)
{
    float d = 0.0f;
    s32 i;
    for (i = 0; i < 10; i++) {
        float e = (buf[i] - rbuf[i]) * fg_sum[i];
        d += wegt[i] * e * e;
    }
    *tdist = d;
}

/* @target 0x88385138 0x28 g729_lsp_last_select */
void g729_lsp_last_select(const float *tdist, s32 *mode)
{
    *mode = (tdist[1] < tdist[0]) ? 1 : 0;
}

/* @target 0x88385160 0x120 g729_get_wegt */
void g729_get_wegt(const float *lsf, float *wegt)
{
    float one = R_F32(0x88340024);
    float ten = R_F32(0x88340034);
    float t;
    s32 i;

    t = (lsf[1] - R_F32(0x8835aa98)) - one;
    wegt[0] = (t > 0.0f) ? one : (t * t * ten + one);
    for (i = 1; i < 9; i++) {
        t = (lsf[i + 1] - lsf[i - 1]) - one;
        wegt[i] = (t > 0.0f) ? one : (t * t * ten + one);
    }
    t = (R_F32(0x8835aa9c) - lsf[8]) - one;
    wegt[9] = (t > 0.0f) ? one : (t * t * ten + one);

    wegt[4] *= R_F32(0x8835aa5c);
    wegt[5] *= R_F32(0x8835aa5c);
}

/* @target 0x88385280 0x54 g729_lsp_encw_reset */
void g729_lsp_encw_reset(float *freq_prev)
{
    const u32 *init_lsf = (const u32 *)0x883cdeac;
    s32 i;
    for (i = 0; i < 4; i++)
        g729_copy_words(init_lsf, (u32 *)(freq_prev + i * 10), 10);
}

/* @target 0x883852d4 0x858 g729_vad */
void g729_vad(float rc1, float *lsf, const float *r, const float *speech, u32 frm_cnt,
              s32 prev_vad, s32 prev_prev_vad, s32 *vad_out, float *ef_out, u8 *enc)
{
    const float *lbf_corr = (const float *)0x883cdf04;
    float dlsf[10];
    float ef, el, acc = 0.0f, sd, zc = 0.0f;
    float *mean_lsf = (float *)(enc + 0x1654);
    float *min_buf  = (float *)(enc + 0x167c);
    s32 i, init_phase = ((s32)frm_cnt < 129);

    ef = jpeg_csc_flt_1e0f4(r[0] / R_F32(0x8835aa2c) + R_F32(0x8835aa30)) * R_F32(0x88340034);
    *ef_out = ef;

    for (i = 1; i < 13; i++)
        acc += r[i] * lbf_corr[i];
    acc = r[0] * lbf_corr[0] + acc * 2.0f;
    if (acc < 0.0f) acc = 0.0f;
    el = jpeg_csc_flt_1e0f4(acc / R_F32(0x8835aa2c) + R_F32(0x8835aa30)) * R_F32(0x88340034);

    for (i = 0; i < 10; i++)
        lsf[i] /= R_F32(0x8835aaa0);
    g729_vec_sub(lsf, mean_lsf, dlsf, 10);
    sd = g729_dot_product(dlsf, dlsf, 10);

    for (i = 0; i < 80; i++) {
        if (speech[120 + i] * speech[121 + i] < 0.0f)
            zc += R_F32(0x88340024);
    }
    zc /= R_F32(0x8835aaa4);

    if (init_phase) {
        if (ef < *(float *)(enc + 0x16c4)) {
            *(float *)(enc + 0x16c4) = ef;
            *(float *)(enc + 0x16bc) = ef;
        }
        if ((frm_cnt & 7U) == 0U) {
            min_buf[(frm_cnt >> 3) - 1U] = *(float *)(enc + 0x16c4);
            *(float *)(enc + 0x16c4) = R_F32(0x8835aa84);
        }
    }
    if ((frm_cnt & 7U) == 0U && init_phase) {
        float mn = min_buf[0];
        for (i = 1; i < 15; i++) {
            if (min_buf[i] < mn) mn = min_buf[i];
        }
        *(float *)(enc + 0x16bc) = mn;
    }

    if (!init_phase) {
        if (((s32)frm_cnt / 8) * 8 == (s32)frm_cnt - 1) {
            *(float *)(enc + 0x16c4) = *(float *)(enc + 0x16bc);
            *(float *)(enc + 0x16c0) = R_F32(0x8835aa84);
        }
        if (ef < *(float *)(enc + 0x16c4)) *(float *)(enc + 0x16c4) = ef;
        if (ef < *(float *)(enc + 0x16c0)) *(float *)(enc + 0x16c0) = ef;
        if ((frm_cnt & 7U) == 0U) {
            float mn;
            for (i = 0; i < 15; i++) min_buf[i] = min_buf[i + 1];
            min_buf[15] = *(float *)(enc + 0x16c0);
            mn = min_buf[0];
            for (i = 1; i < 16; i++) {
                if (min_buf[i] < mn) mn = min_buf[i];
            }
            *(float *)(enc + 0x16bc) = mn;
        }
    }

    if ((s32)frm_cnt < 33) {
        if (ef < R_F32(0x8835aaa8)) {
            *(s32 *)(enc + 0x16f0) += 1;
            *vad_out = 0;
        } else {
            s32 n_act = (s32)frm_cnt - *(s32 *)(enc + 0x16f0);
            float f_prev = (float)(n_act - 1);
            float f_cur  = (float)n_act;
            *vad_out = 1;
            *(float *)(enc + 0x16c8) = (*(float *)(enc + 0x16c8) * f_prev + ef) / f_cur;
            *(float *)(enc + 0x16d4) = (*(float *)(enc + 0x16d4) * f_prev + zc) / f_cur;
            g729_vec_lincomb(f_prev, R_F32(0x88340024), mean_lsf, lsf, mean_lsf, 10);
            g729_vec_scale(R_F32(0x88340024) / f_cur, mean_lsf, mean_lsf, 10);
        }
    }

    if ((s32)frm_cnt >= 32) {
        if (frm_cnt == 32U) {
            if (*(s32 *)(enc + 0x16f0) >= 32) *(s32 *)(enc + 0x16f0) = 0;
            init_phase = 1;
            *(float *)(enc + 0x16cc) = *(float *)(enc + 0x16c8) - R_F32(0x88340034);
            *(float *)(enc + 0x16d0) = *(float *)(enc + 0x16c8) - R_F32(0x8835aaac);
        }

        if (ef < R_F32(0x8835aaa8)) {
            *vad_out = 0;
        } else {
            *vad_out = g729_vad_make_decision(*(float *)(enc + 0x16d0) - el,
                                              *(float *)(enc + 0x16cc) - ef,
                                              sd,
                                              *(float *)(enc + 0x16d4) - zc);
        }

        if (*vad_out == 1) *(s32 *)(enc + 0x16ec) = 0;
        if (*vad_out == 0 && *(s32 *)(enc + 0x16ec) < 6) {
            *(s32 *)(enc + 0x16ec) += 1;
            *vad_out = 1;
        }
        if (prev_vad == 1 && *vad_out == 0 &&
            ef > *(float *)(enc + 0x16cc) + R_F32(0x88340020) &&
            ef > R_F32(0x8835aaa8)) {
            *vad_out = 1;
        }

        if (*(s32 *)(enc + 0x16e8) == 1) {
            if (prev_prev_vad == 1 && prev_vad == 1 && *vad_out == 0 &&
                jpeg_csc_helper_1def8(*(float *)(enc + 0x16d8) - ef) <= R_F32(0x8835a980)) {
                *(s32 *)(enc + 0x16e4) += 1;
                *vad_out = 1;
                if (*(s32 *)(enc + 0x16e4) >= 5) {
                    *(s32 *)(enc + 0x16e8) = 0;
                    *(s32 *)(enc + 0x16e4) = 0;
                }
            }
        } else {
            *(s32 *)(enc + 0x16e8) = 1;
        }

        if (*vad_out == 0) *(s32 *)(enc + 0x16dc) += 1;
        if (*vad_out == 1 && *(s32 *)(enc + 0x16dc) > 10 &&
            ef - *(float *)(enc + 0x16d8) <= R_F32(0x8835a980)) {
            *vad_out = 0;
            *(s32 *)(enc + 0x16ec) = 6;
            *(s32 *)(enc + 0x16dc) = 0;
        }
        if (*vad_out == 1) *(s32 *)(enc + 0x16dc) = 0;

        if (ef < *(float *)(enc + 0x16cc) + R_F32(0x8835a980) && rc1 < R_F32(0x88340068)) {
            s32 cnt = ++(*(s32 *)(enc + 0x16e0));
            float a_lsf, a_en, a_zc;
            if (cnt < 20) {
                a_lsf = R_F32(0x88340058); a_en = R_F32(0x88340068); a_zc = R_F32(0x8835a9a4);
            } else if (cnt < 30) {
                a_lsf = R_F32(0x8834006c); a_en = R_F32(0x8835a99c); a_zc = R_F32(0x8835aab0);
            } else if (cnt < 40) {
                a_lsf = R_F32(0x88340054); a_en = R_F32(0x8835aab4); a_zc = R_F32(0x8835aa70);
            } else if (cnt < 50) {
                a_lsf = R_F32(0x88340068); a_en = R_F32(0x8835aab8); a_zc = R_F32(0x8835aabc);
            } else if (cnt < 60) {
                a_lsf = R_F32(0x88340068); a_en = R_F32(0x8835a9a0); a_zc = R_F32(0x8835aab8);
            } else {
                a_lsf = R_F32(0x88340068); a_en = R_F32(0x8835a9a0); a_zc = R_F32(0x8835aac0);
            }
            g729_vec_lincomb(a_lsf, R_F32(0x88340024) - a_lsf, mean_lsf, lsf, mean_lsf, 10);
            *(float *)(enc + 0x16cc) = a_en * *(float *)(enc + 0x16cc) + (R_F32(0x88340024) - a_en) * ef;
            *(float *)(enc + 0x16d0) = a_en * *(float *)(enc + 0x16d0) + (R_F32(0x88340024) - a_en) * el;
            *(float *)(enc + 0x16d4) = a_zc * *(float *)(enc + 0x16d4) + (R_F32(0x88340024) - a_zc) * zc;
        }

        {
            float mn = *(float *)(enc + 0x16c4);
            float me = *(float *)(enc + 0x16cc);
            if ((!init_phase && mn > me && sd < R_F32(0x8835aac4)) || me > mn + R_F32(0x88340034)) {
                *(float *)(enc + 0x16cc) = mn;
                *(s32 *)(enc + 0x16e0) = 0;
            }
        }
    }

    if (ef > R_F32(0x8835aa50) || rc1 > R_F32(0x88340060)) {
        *vad_out = 1;
        *(s32 *)(enc + 0x16e4) = 0;
    }
    *(float *)(enc + 0x16d8) = ef;
}

/* @target 0x88385b2c 0x1d0 g729_vad_make_decision */
s32 g729_vad_make_decision(float d_el, float d_ef, float d_sd, float d_zc)
{
    if (d_sd >  R_F32(0x883ce16c) * d_zc + R_F32(0x883ce1a4)) return 1;
    if (d_sd >  R_F32(0x883ce170) * d_zc + R_F32(0x883ce1a8)) return 1;
    if (d_ef <  R_F32(0x883ce174) * d_zc + R_F32(0x883ce1ac)) return 1;
    if (d_ef <  R_F32(0x883ce178) * d_zc + R_F32(0x883ce1b0)) return 1;
    if (d_ef <  R_F32(0x883ce1b4))                            return 1;
    if (d_ef <  R_F32(0x883ce180) * d_sd + R_F32(0x883ce1b8)) return 1;
    if (d_sd >  R_F32(0x883ce1bc))                            return 1;
    if (d_ef <  R_F32(0x883ce188) * d_zc + R_F32(0x883ce1c0)) return 1;
    if (d_ef <  R_F32(0x883ce18c) * d_zc + R_F32(0x883ce1c4)) return 1;
    if (d_ef <  R_F32(0x883ce1c8))                            return 1;
    if (d_el <  R_F32(0x883ce194) * d_sd + R_F32(0x883ce1cc)) return 1;
    if (d_el >  R_F32(0x883ce198) * d_ef + R_F32(0x883ce1d0)) return 1;
    if (d_el <  R_F32(0x883ce19c) * d_ef + R_F32(0x883ce1d4)) return 1;
    if (d_el <  R_F32(0x883ce1a0) * d_ef + R_F32(0x883ce1d8)) return 1;
    return 0;
}

/* @target 0x88385cfc 0x64 g729_vad_init */
void g729_vad_init(u8 *enc)
{
    g729_set_zero((u32 *)(enc + 0x1654), 10);
    *(u32 *)(enc + 0x16e8) = 1;
    *(u32 *)(enc + 0x16c4) = R_U32(0x8835aa84);
    *(u32 *)(enc + 0x16cc) = 0;
    *(u32 *)(enc + 0x16d0) = 0;
    *(u32 *)(enc + 0x16c8) = 0;
    *(u32 *)(enc + 0x16d4) = 0;
    *(u32 *)(enc + 0x16dc) = 0;
    *(u32 *)(enc + 0x16ec) = 0;
    *(u32 *)(enc + 0x16e0) = 0;
    *(u32 *)(enc + 0x16e4) = 0;
    *(u32 *)(enc + 0x16f0) = 0;
}

/* @target 0x88385d60 0x80 g729_bwd_mode_stat */
void g729_bwd_mode_stat(s32 *bwd_flag, s32 lp_mode, u32 *cnt)
{
    u32 total;
    if (lp_mode == 0) cnt[1]++;
    else              cnt[0]++;
    total = cnt[0] + cnt[1];
    if (total == 100U) {
        cnt[0] >>= 1;
        cnt[1] >>= 1;
        total = 50U;
    }
    *bwd_flag = (total >= 10U && (cnt[1] << 2) < cnt[0]) ? 1 : 0;
}

/* @target 0x88385de0 0xb0 g729_int_bwd */
void g729_int_bwd(float *az_bwd, const float *a_bwd_mem, float *interp_w)
{
    float w = *interp_w - R_F32(0x8835a998);
    float w1;
    s32 i;
    if (w < 0.0f) w = 0.0f;
    w1 = R_F32(0x88340024) - w;
    for (i = 0; i < 31; i++)
        az_bwd[31 + i] = az_bwd[31 + i] * w1 + a_bwd_mem[i] * w;
    for (i = 0; i < 31; i++)
        az_bwd[i] = (az_bwd[31 + i] + a_bwd_mem[i]) * R_F32(0x8834001c);
    *interp_w = w;
}

/* @target 0x88385e90 0xec g729_log_frame_energy */
float g729_log_frame_energy(const float *sig, s32 len)
{
    float e = R_F32(0x8835aac8), log2_e;
    s32 i;
    for (i = 0; i < len; i++)
        e += sig[i] * sig[i];
    log2_e = jpeg_csc_flt_1e0f4(e) / jpeg_csc_flt_1e0f4(R_F32(0x88340020));
    if (log2_e < R_F32(0x8835a97c))
        return R_F32(0x8835a958);
    if (e > R_F32(0x8835aacc))
        return R_F32(0x8835aad0);
    return jpeg_csc_flt_1e0f4((float)((s32)e & (-1 << (((u32)(s32)log2_e - 4U) & 31U)))) * R_F32(0x88340034);
}

/* @target 0x88385f7c 0x10c g729_autocorr_hyb_window */
void g729_autocorr_hyb_window(const float *synth, float *r_bwd, float *rexp)
{
    const float *hw = (const float *)0x883cd760;
    float x[148];
    s32 i, j;

    for (i = 0; i < 145; i++)
        x[144 - i] = synth[144 - i] * hw[i];

    for (i = 0; i < 31; i++) {
        float acc = 0.0f;
        for (j = 0; j < 80; j++)
            acc += x[30 + j] * x[30 - i + j];
        rexp[i] = rexp[i] * R_F32(0x8835aad4) + acc;
    }

    for (i = 0; i < 31; i++) {
        float acc = rexp[i];
        for (j = 0; j < 35; j++)
            acc += x[110 + j] * x[110 - i + j];
        r_bwd[i] = acc;
    }
}

/* @target 0x88386088 0x58 g729_lag_window_bwd */
void g729_lag_window_bwd(float *r_bwd)
{
    const float *lw = (const float *)0x883cd6e4;
    s32 i;
    for (i = 1; i < 31; i++)
        r_bwd[i] *= lw[i];
    if (r_bwd[0] < R_F32(0x88340024))
        r_bwd[0] = R_F32(0x88340024);
}

/* @target 0x883860e0 0x4e8 g729_calc_exc_rand */
void g729_calc_exc_rand(float cur_gain, float *exc, s16 *seed, s32 enc_mode, u8 *state)
{
    float x[40], sign[4];
    s32 pos[4];
    s32 subfr, i;

    if (cur_gain == 0.0f) {
        g729_set_zero((u32 *)exc, 80);
        if (enc_mode == 0) {
            voice_fn_87730(0.0f, 0.0f, state);
            voice_fn_87730(0.0f, 0.0f, state);
        } else {
            voice_flt_878d8(0.0f, 41, state);
            voice_flt_878d8(0.0f, 41, state);
        }
        return;
    }

    for (subfr = 0; subfr < 2; subfr++) {
        float *ep = exc + subfr * 40;
        u32 r0 = (u32)g729_random_s16(seed);
        u32 r1, r2;
        s32 t0, frac;
        float gp, e_x = 0.0f, e_exc = 0.0f, xy = 0.0f, disc, g1, g2, gc, target_e;

        frac = (s32)(r0 & 3U) - 1;
        if (frac == 2) frac = 0;
        r0 = (u32)(s16)((s32)r0 >> 2);
        t0 = (s32)(r0 & 0x3fU) + 40;
        pos[0]  = (s32)((r0 >> 6) & 7U) * 5;
        sign[0] = (float)(((r0 >> 9) & 1U) * 2U) - R_F32(0x88340024);
        pos[1]  = (s32)((r0 >> 10) & 7U) * 5 + 1;
        sign[1] = (float)(((r0 >> 13) & 1U) * 2U) - R_F32(0x88340024);

        r1 = (u32)g729_random_s16(seed);
        pos[2]  = (s32)(r1 & 7U) * 5 + 1;
        r1 = (u32)(s16)((s32)r1 >> 3);
        sign[2] = (float)((r1 & 1U) * 2U) - R_F32(0x88340024);
        r1 >>= 1;
        pos[3]  = (s32)(r1 & 1U) + 3 + (s32)((r1 & 0xfU) >> 1) * 5;
        sign[3] = (float)(((r1 >> 4) & 1U) * 2U) - R_F32(0x88340024);

        r2 = (u32)g729_random_s16(seed);
        gp = (float)(r2 & 0x1fffU) * R_F32(0x8835aad8);

        for (i = 0; i < 40; i++) {
            float g = g729_gauss_rand(seed);
            x[i] = g;
            e_x += g * g;
        }
        {
            float scale = (cur_gain * R_F32(0x8835aadc)) / jpeg_csc_flt_1f64c(e_x);
            for (i = 0; i < 40; i++) x[i] *= scale;
        }

        voice_flt_87764(ep, t0, frac, 40);
        for (i = 0; i < 40; i++) {
            ep[i] = ep[i] * gp + x[i];
            e_exc += ep[i] * ep[i];
        }
        for (i = 0; i < 4; i++)
            xy += ep[pos[i]] * sign[i];

        target_e = cur_gain * cur_gain * R_F32(0x8835a994);
        disc = xy * xy - (e_exc - target_e) * R_F32(0x8835a97c);
        if (disc < 0.0f) {
            g729_copy_words((const u32 *)x, (u32 *)ep, 40);
            xy = 0.0f;
            for (i = 0; i < 4; i++)
                xy += ep[pos[i]] * sign[i];
            gp = 0.0f;
            disc = xy * xy + target_e * R_F32(0x8835a980);
        }

        disc = jpeg_csc_flt_1f64c(disc);
        g1 = (disc - xy) * R_F32(0x88340028);
        g2 = -(disc + xy) * R_F32(0x88340028);
        gc = (jpeg_csc_helper_1def8(g1) < jpeg_csc_helper_1def8(g2)) ? g1 : g2;
        if (gc >= 0.0f) {
            if (gc > R_F32(0x8835aae0)) gc = R_F32(0x8835aae0);
        } else {
            if (gc < R_F32(0x8835aae4)) gc = R_F32(0x8835aae4);
        }
        for (i = 0; i < 4; i++)
            ep[pos[i]] += gc * sign[i];

        if (enc_mode == 0)
            voice_fn_87730(gp, (gc < 0.0f) ? -gc : gc, state);
        else
            voice_flt_878d8(gp, (u32)t0, state);
    }
}

/* @target 0x883865c8 0x68 g729_gauss_rand */
float g729_gauss_rand(s16 *seed)
{
    s32 i, sum = 0;
    for (i = 0; i < 12; i++)
        sum += g729_random_s16(seed);
    return (float)(s16)(sum >> 7) * R_F32(0x8835aae8);
}

/* @target 0x88386630 0xbc g729_convolve */
void g729_convolve(const float *x, const float *h, float *y, u32 len)
{
    u32 n, i;
    for (n = 0; n < len; n++) {
        float acc = 0.0f;
        for (i = 0; i <= n; i++)
            acc += x[i] * h[n - i];
        y[n] = acc;
    }
}

/* @target 0x883866ec 0x188 g729_syn_filt */
void g729_syn_filt(u32 m, const float *a, const float *x, float *y, u32 len, float *mem, s32 update)
{
    float tmp[72];
    u32 i, j;

    for (i = 0; i < m; i++)
        tmp[i] = mem[i];
    for (i = 0; i < len; i++) {
        float s = x[i];
        for (j = 1; j <= m; j++)
            s -= a[j] * tmp[m + i - j];
        tmp[m + i] = s;
        y[i] = s;
    }
    if (update != 0) {
        for (i = 0; i < m; i++)
            mem[i] = tmp[len + i];
    }
}

/* @target 0x88386874 0x228 g729_residu */
void g729_residu(u32 m, const float *a, const float *x, float *y, u32 len)
{
    u32 i, j;
    for (i = 0; i < len; i++) {
        float s = x[i];
        for (j = 1; j <= m; j++)
            s += a[j] * x[(s32)i - (s32)j];
        y[i] = s;
    }
}

/* @target 0x88386a9c 0xd4 g729_gain_predict */
void g729_gain_predict(const float *past_q_en, const float *code, s32 len, float *gcode0)
{
    const float *pred = (const float *)0x883cd1d4;
    float e = R_F32(0x8835aa20), mean_en;
    s32 i;

    for (i = 0; i < len; i++)
        e += code[i] * code[i];
    mean_en = R_F32(0x8835aaec) - jpeg_csc_flt_1e0f4(e / (float)len) * R_F32(0x88340034);
    for (i = 0; i < 4; i++)
        mean_en += pred[i] * past_q_en[i];
    *gcode0 = jpeg_csc_flt_1e558(R_F32(0x88340034), mean_en / R_F32(0x8835aaf0));
}

/* @target 0x88386b70 0x74 g729_gain_update_erasure */
void g729_gain_update_erasure(float *past_q_en)
{
    float avg = (past_q_en[0] + past_q_en[1] + past_q_en[2] + past_q_en[3]) * R_F32(0x88340028)
                - R_F32(0x8835a97c);
    s32 i;
    if (avg < R_F32(0x8835a944)) avg = R_F32(0x8835a944);
    for (i = 3; i > 0; i--)
        past_q_en[i] = past_q_en[i - 1];
    past_q_en[0] = avg;
}

/* @target 0x88386be4 0x54 g729_gain_update */
void g729_gain_update(float g_fac, float *past_q_en)
{
    s32 i;
    for (i = 3; i > 0; i--)
        past_q_en[i] = past_q_en[i - 1];
    past_q_en[0] = jpeg_csc_flt_1e0f4(g_fac) * R_F32(0x8835aaf0);
}
