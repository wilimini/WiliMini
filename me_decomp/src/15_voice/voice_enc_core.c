/*
 * G.729 / G.729B / G.729D / G.729E encoder core (coder_ld8e), DTX/CNG encoder,
 * music/VAD classifier, open-loop & closed-loop pitch search, pre-process HPF,
 * perceptual weighting, and 6.4k/8k/11.8k gain quantizers.
 * Covers 0x883800ec .. 0x88383cfc (30 functions).
 */
#include "me_types.h"

extern float jpeg_csc_helper_1def8(float x);
extern float jpeg_csc_flt_1e0f4(float x);
extern float jpeg_csc_flt_1f64c(float x);

/* Sibling functions in 15_voice */
extern void  g729_set_zero(u32 *dst, s32 n);
extern void  g729_copy_words(const u32 *src, u32 *dst, s32 n);
extern void  g729_vec_sub(const float *a, const float *b, float *out, s16 n);
extern float g729_dot_product(const float *a, const float *b, s16 n);
extern void  g729_vec_lincomb(float c1, float c2, const float *v1, const float *v2, float *out, s16 n);
extern void  g729_lsp_to_lpc(const float *lsp, float *a);
extern void  g729_int_lpc_2sub(const float *lsp_old, const float *lsp_new, float *az_out);
extern void  g729_int_qlpc_lsf(const float *lsp_old, const float *lsp_new,
                               float *lsf_int, float *lsf_new, float *az_out);
extern u32   g729_parity_pitch(u32 pitch_idx);
extern void  g729_qua_sid_gain_avg(const float *ener, s32 count, float *enerq, s32 *idx_out);

extern void  voice_fn_7d164(const float *lsp, float *lsf, s32 m);
extern void  voice_flt_7d1d8(float gamma, const float *a, s32 m, float *ap);
extern void  voice_fn_7d78c(const float *lsf_q, float *freq_prev);
extern void  voice_flt_83e64(const float *lsp, float *lsp_q, float *freq_prev, s32 *prm, u8 *enc);
extern void  voice_fn_849ac(const float *lsp, float *lsp_q, u32 *ana, float *freq_prev, float *lsf_ele, u8 *err_ctx);
extern void  voice_fn_85280(float *freq_prev);
extern void  voice_flt_852d4(float rc1, const float *lsf, const float *r, const float *speech,
                             s32 frm_cnt, s32 prev_vad, s32 prev_prev_vad, s32 *vad,
                             float *energy, u8 *enc);
extern void  voice_fn_85cfc(u8 *enc);
extern void  voice_flt_85f7c(const float *synth, float *r_bwd, float *rexp);
extern void  voice_flt_86088(float *r_bwd);
extern void  voice_flt_860e0(float sid_gain, void *exc, void *seed, s32 mode, void *cng_state);
extern void  voice_flt_86630(const float *x, const float *h, float *y, s32 len);
extern void  voice_flt_866ec(s32 m, const float *a, const float *x, float *y, s32 len, float *mem, s32 update);
extern void  voice_flt_86874(s32 m, const float *a, const float *x, float *y, s32 len);
extern void  voice_flt_86a9c(float *past_q_en, const float *code, s32 len, float *gcode0);
extern void  voice_flt_86be4(float g_code, float *past_q_en);
extern void  voice_flt_86c38(const float *speech, s32 m, float *r);
extern float voice_flt_86d7c(s32 m, const float *r, float *a, float *rc, float *a_old, float *rc_old);
extern void  voice_flt_87000(const float *a, float *lsp, const float *old_lsp);
extern void  voice_flt_872d0(s32 m, float *r);
extern void  voice_flt_87764(float *exc, s32 t0, s32 frac, s32 len);
extern s32   voice_flt_87828(u32 t0, s32 frac, u8 *taming);
extern void  voice_flt_878d8(float g_pitch, u32 t0, u8 *taming);
extern void  voice_fn_879d0(u8 *taming);
extern u32   voice_flt_87f1c(float sharp, const float *xn2, const float *h1, u32 t0,
                             float *code, float *y2, u32 *sign_out);
extern u32   voice_flt_88054(float sharp, const float *xn2, const float *h1, u32 t0,
                             float *code, float *y2, u32 *sign_out);
extern void  voice_flt_8a08c(const float *xn2, const float *res2, const float *h1,
                             float *code, float *y2, u32 *prm);
extern void  voice_flt_8a6bc(const float *xn2, const float *res2, const float *h1,
                             float *code, float *y2, u32 *prm);
extern void  me_tail_flt_8b5f0(const float *speech, const float *az_fwd, float *az_bwd,
                               u32 *lp_mode, const float *lsp_new, const float *lsp_old,
                               s32 *bwd_stat, s32 prev_lp_mode, const float *a_bwd_mem,
                               float *rc_bwd, s16 *glob_stat, s16 *stat_bwd, s16 *val_stat, u8 *enc);
extern void  me_tail_fn_8bbcc(u32 *lp_mode, s32 *bwd_stat, float *rc_bwd, s16 *glob_stat);

#define R_F32(addr) (*(const float *)(addr))
#define R_U32(addr) (*(const u32 *)(addr))

/* Forward declarations */
void  g729_corr_xy2(const float *xn, const float *y1, const float *y2, float *g_coeff);
void  g729_cod_cng(float *exc, s32 past_vad, float *lsp_old_q, float *a_old, float *rc_old,
                   float *az_q, s32 *prm, float *freq_prev, s16 *seed, u8 *enc);
void  g729_update_cng(const float *r_in, s32 vad, u8 *enc);
void  g729_lpc_to_acf(const float *a, float *r_a);
s32   g729_itakura_dist(float err, float thresh, const float *r_a, const float *r_sig);
void  g729_cng_calc_lpc(float *a_out, float *a_old, float *rc_old, u8 *enc);
void  g729_cng_shift_acf(u8 *enc);
void  g729_sum_acf(const float *src, float *dst, s32 count);
void  g729_mus_detect(float r0, float energy, s32 rate_mode, const float *rc,
                      const s32 *lags, const float *pgains, s32 prev_lp_mode,
                      u32 frm_cnt, u8 past_vad, s32 *vad, u8 *enc);
s32   g729_pitch_ol(const float *wsp, s32 len);
u32   g729_pitch_fr3(const float *exc, const float *xn, const float *h, u32 len,
                     s32 t0_min, s32 t0_max, s32 subfr, s32 *frac_out, s32 rate_mode);
void  g729_norm_corr(const float *exc, const float *xn, const float *h, u32 len,
                     s32 t_min, s32 t_max, float *corr_norm);
float g729_g_pitch(const float *xn, const float *y1, float *g_coeff, s32 len);
u32   g729_enc_lag3(u32 t0, s32 frac, s32 *t0_min, s32 *t0_max, s32 pit_min,
                    s32 pit_max, s32 subfr, s32 rate_mode);
float g729_interpol_3(const float *x, s32 frac);
float g729_inv_sqrt(float x);
void  g729_perc_var(float *gamma1, float *gamma2, const float *lsf_int,
                    const float *lsf_new, const float *rc, u8 *enc);
void  g729_perc_var_bwd(float *gamma1, float *gamma2, s32 bwd_stat);
u32   g729_qua_gain_6k(const float *code, const float *g_coeff, s32 len,
                       float *gain_pit, float *gain_code, s32 tameflag, u8 *enc);
void  g729_gbk_presel_6k(float gcode0, const float *cand, s32 *cand1, s32 *cand2);
u32   g729_qua_gain(const float *code, const float *g_coeff, s32 len,
                    float *gain_pit, float *gain_code, s32 tameflag, u8 *enc);
void  g729_gbk_presel(float gcode0, const float *cand, s32 *cand1, s32 *cand2);

/* @target 0x883800ec 0x108 g729_scale_st */
void g729_scale_st(const float *sig_in, float *sig_out, float *gain_prec)
{
    float e_in = 0.0f, e_out = 0.0f, g0 = 0.0f, gain;
    s32 i;

    for (i = 0; i < 40; i++)
        e_in += jpeg_csc_helper_1def8(sig_in[i]);
    if (e_in != 0.0f) {
        for (i = 0; i < 40; i++)
            e_out += jpeg_csc_helper_1def8(sig_out[i]);
        if (e_out == 0.0f) {
            *gain_prec = 0.0f;
            return;
        }
        g0 = (e_in / e_out) * R_F32(0x8835a9bc);
    }

    gain = *gain_prec;
    for (i = 0; i < 40; i++) {
        gain = gain * R_F32(0x8835a9c0) + g0;
        sig_out[i] *= gain;
    }
    *gain_prec = gain;
}

/* @target 0x883801f4 0x104 g729_pitch_track */
void g729_pitch_track(s32 *t0, s32 *t0_frac, s32 *prev_t0, s32 *cnt, s32 *t0_save, s32 *frac_save)
{
    s32 cur = *t0, prev = *prev_t0;
    s32 diff = cur - prev;
    s32 neg = (diff < 0);
    if (neg) diff = -diff;

    if (diff < 5) {
        (*cnt)++;
        if (*cnt > 7) *cnt = 7;
    } else {
        s32 k, mult = neg ? (cur * 2) : (prev * 2);
        s32 step = neg ? cur : prev;
        s32 ref  = neg ? prev : cur;
        for (k = 0; k < 3; k++) {
            s32 d = mult - ref;
            if (d < 0) d = -d;
            if (d < diff) diff = d;
            mult += step;
        }
        if (diff < 5) {
            if (*cnt > 0) {
                *t0 = *t0_save;
                *t0_frac = *frac_save;
            }
            (*cnt)--;
            if (*cnt < 0) *cnt = 0;
            *prev_t0 = *t0;
            return;
        }
        *cnt = 0;
    }
    *t0_save = *t0;
    *frac_save = *t0_frac;
    *prev_t0 = *t0;
}

/* @target 0x883802f8 0x2b4 g729_init_coder_ld8e */
void g729_init_coder_ld8e(s32 vad_en, u8 *enc)
{
    const u32 *init_lsp = (const u32 *)0x8835a91c;
    u32 one = R_U32(0x88340024);
    s32 i;

    *(u32 *)(enc + 0x74c) = (u32)(enc + 0x60c);
    *(u32 *)(enc + 0xaf8) = (u32)(enc + 0x9b8);
    *(u32 *)(enc + 0xc18) = (u32)(enc + 0xb78);
    *(u32 *)(enc + 0xeec) = (u32)(enc + 0xe4c);
    *(u32 *)(enc + 0x3c8) = (u32)(enc + 4);
    *(u32 *)(enc + 0x3cc) = (u32)(enc + 0x284);
    *(u32 *)(enc + 0x3c4) = (u32)(enc + 0x1e4);

    g729_set_zero((u32 *)(enc + 4), 0xf0);
    g729_set_zero((u32 *)(enc + 0x750), 0x9a);
    g729_set_zero((u32 *)(enc + 0x3d0), 0x8f);
    g729_set_zero((u32 *)(enc + 0xc6c), 0x1e);
    g729_set_zero((u32 *)(enc + 0xd5c), 0x1e);
    g729_set_zero((u32 *)(enc + 0xce4), 0x1e);
    g729_set_zero((u32 *)(enc + 0xdd4), 0x1e);
    g729_set_zero(*(u32 **)(enc + 0xc18), 0x28);

    *(u32 *)(enc + 0xef0) = R_U32(0x8835a984);
    for (i = 0; i < 10; i++)
        *(u32 *)(enc + 0xc1c + i * 4) = init_lsp[i];
    for (i = 0; i < 5; i++) {
        *(u32 *)(enc + 0x1434 + i * 4) = 20;
        *(u32 *)(enc + 0x1448 + i * 4) = R_U32(0x88340054);
    }
    g729_copy_words((const u32 *)(enc + 0xc1c), (u32 *)(enc + 0xc44), 10);
    voice_fn_85280((float *)(enc + 0x1394));
    voice_fn_879d0(enc + 0x16f4);

    if (vad_en == 1) {
        *(u32 *)(enc + 0xef8) = 1;
        *(u16 *)(enc + 0xefc) = 0x2b67;
        *(u32 *)(enc + 0xef4) = 1;
        voice_fn_85cfc(enc);
    }

    g729_set_zero((u32 *)(enc + 0xf80), 0x91);
    *(u32 *)(enc + 0x11c4) = (u32)(enc + 0x1084);
    *(u32 *)(enc + 0x125c) = R_U32(0x8835a988);
    *(s16 *)(enc + 0xefe)  = 10000;
    *(u32 *)(enc + 0x11c8) = 0;
    *(u32 *)(enc + 0x1258) = 0;
    *(s16 *)(enc + 0xf00)  = 0;
    *(s16 *)(enc + 0xf02)  = 0;

    g729_set_zero((u32 *)(enc + 0xf04), 0x1f);
    g729_set_zero((u32 *)(enc + 0x11e0), 0x1e);
    *(u32 *)(enc + 0x11dc) = one;
    g729_set_zero((u32 *)(enc + 0x1260), 0x1f);
    *(u32 *)(enc + 0x1260) = one;
    g729_set_zero((u32 *)(enc + 0x12dc), 0x1f);
    *(u32 *)(enc + 0x12dc) = one;
    g729_set_zero((u32 *)(enc + 0x1358), 2);
    g729_set_zero((u32 *)(enc + 0x1360), 0xb);
    *(u32 *)(enc + 0x1360) = one;
    g729_set_zero((u32 *)(enc + 0x138c), 2);

    *(u32 *)(enc + 0x15e8) = R_U32(0x8834001c);
    *(u32 *)(enc + 0x1638) = 1;
    for (i = 0; i < 4; i++)
        *(u32 *)(enc + 0x1644 + i * 4) = R_U32(0x8835a944);
}

/* @target 0x883805ac 0x12d0 g729_coder_ld8e */
s32 g729_coder_ld8e(s32 *prm, s32 frm_cnt, s32 vad_en, s32 rate_mode, u8 *enc)
{
    float r[16], r_bwd[32], rc[12], rc_bwd[32];
    float a_t[22], aq_t[22], a_bwd[33], aq_bwd[62];
    float ap1[32], ap2[32];
    float lsp_new[12], lsp_new_q[12], lsf_int[12], lsf_new[12];
    float h1[40], xn[40], xn2[40], code[40], y1[40], y2[40], res2[40];
    float g_coeff[8], lsf_ele[12], r_cng[12], freq_tmp[40];
    u32 lsp_ana[2];
    s32 vad = 1, t_op, t0_min, t0_max, t0_frac = 0;
    u32 lp_mode = 0, w_ord, q_ord, subfr;
    float energy = 0.0f, gp = 0.0f, gc = 0.0f;
    float *lsp_old = (float *)(enc + 0xc1c);
    float *w_az, *q_az;
    u32 *ana;
    s32 i;

    voice_flt_86c38(*(const float **)(enc + 0x3c8), 12, r);
    g729_copy_words((const u32 *)r, (u32 *)r_cng, 11);
    voice_flt_872d0(12, r);
    voice_flt_86d7c(10, r, a_t + 11, rc, (float *)(enc + 0x1360), (float *)(enc + 0x138c));
    voice_flt_87000(a_t + 11, lsp_new, lsp_old);

    if (vad_en == 1) {
        voice_fn_7d164(lsp_new, lsf_new, 10);
        voice_flt_852d4(rc[1], lsf_new, r, *(const float **)(enc + 0x3c8), frm_cnt,
                        *(s32 *)(enc + 0xef4), *(s32 *)(enc + 0xef8), &vad, &energy, enc);
        g729_mus_detect(r[0], energy, rate_mode, rc, (const s32 *)(enc + 0x1434),
                        (const float *)(enc + 0x1448), *(s32 *)(enc + 0x11c8),
                        (u32)frm_cnt, (u8)*(s32 *)(enc + 0xef4), &vad, enc);
        g729_update_cng(r_cng, vad, enc);
    }

    if (rate_mode + vad == 3) {
        s32 unstable = 0;
        voice_flt_85f7c((const float *)(enc + 0xf80), r_bwd, (float *)(enc + 0xf04));
        voice_flt_86088(r_bwd);
        voice_flt_86d7c(30, r_bwd, a_bwd, rc_bwd,
                        (float *)(enc + 0x12dc), (float *)(enc + 0x1358));
        for (i = 0; i < 31; i++) {
            if (a_bwd[i] >= R_F32(0x88340004)) unstable = 1;
        }
        if (unstable)
            g729_copy_words((const u32 *)(enc + 0x11dc), (u32 *)a_bwd, 31);
        else
            g729_copy_words((const u32 *)a_bwd, (u32 *)(enc + 0x11dc), 31);
        voice_flt_7d1d8(R_F32(0x8835a98c), a_bwd, 30, a_bwd);
    }

    g729_copy_words((const u32 *)(enc + 0x10c0), (u32 *)(enc + 0xf80), 0x41);

    if (*(s32 *)(enc + 0x11c8) == 0) {
        g729_int_qlpc_lsf(lsp_old, lsp_new, lsf_int, lsf_new, a_t);
    } else {
        g729_lsp_to_lpc(lsp_new, a_t);
        voice_fn_7d164(lsp_new, lsf_new, 10);
        g729_copy_words((const u32 *)lsf_new, (u32 *)lsf_int, 10);
    }

    if (vad == 1) {
        voice_fn_849ac(lsp_new, lsp_new_q, lsp_ana, (float *)(enc + 0x1394), lsf_ele, enc + 0x16f4);
        if (*(s32 *)(enc + 0x11c8) == 0) {
            g729_int_lpc_2sub((const float *)(enc + 0xc44), lsp_new_q, aq_t);
        } else {
            g729_lsp_to_lpc(lsp_new_q, aq_t + 11);
            g729_copy_words((const u32 *)(aq_t + 11), (u32 *)aq_t, 11);
        }
        if (rate_mode == 2) {
            me_tail_flt_8b5f0(*(const float **)(enc + 0x3c4), aq_t, aq_bwd, &lp_mode,
                              lsp_new, lsp_old, (s32 *)(enc + 0x1258), *(s32 *)(enc + 0x11c8),
                              (const float *)(enc + 0x1260), (float *)(enc + 0x125c),
                              (s16 *)(enc + 0xefe), (s16 *)(enc + 0xf00), (s16 *)(enc + 0xf02), enc);
        } else {
            me_tail_fn_8bbcc(&lp_mode, (s32 *)(enc + 0x1258), (float *)(enc + 0x125c), (s16 *)(enc + 0xefe));
        }
    } else {
        me_tail_fn_8bbcc(&lp_mode, (s32 *)(enc + 0x1258), (float *)(enc + 0x125c), (s16 *)(enc + 0xefe));
    }

    g729_copy_words((const u32 *)lsp_new, (u32 *)lsp_old, 10);

    if (lp_mode == 0U) {
        w_ord = 10;
        w_az = (*(s32 *)(enc + 0x1258) != 0) ? aq_t : a_t;
        g729_perc_var((float *)(enc + 0x11cc), (float *)(enc + 0x11d4), lsf_int, lsf_new, rc, enc);
    } else {
        if (*(s32 *)(enc + 0x1258) != 0) {
            w_ord = 30;
            w_az = aq_bwd;
        } else {
            w_ord = 10;
            w_az = a_t;
        }
        g729_perc_var_bwd((float *)(enc + 0x11cc), (float *)(enc + 0x11d4), *(s32 *)(enc + 0x1258));
    }

    for (subfr = 0; subfr < 2U; subfr++) {
        float *az_p = w_az + subfr * (w_ord + 1U);
        float *wsp  = *(float **)(enc + 0x74c) + subfr * 40U;
        voice_flt_7d1d8(*(float *)(enc + 0x11cc + subfr * 4U), az_p, (s32)w_ord, ap1);
        voice_flt_7d1d8(*(float *)(enc + 0x11d4 + subfr * 4U), az_p, (s32)w_ord, ap2);
        voice_flt_86874((s32)w_ord, ap1, *(const float **)(enc + 0x3c4) + subfr * 40U, wsp, 40);
        voice_flt_866ec((s32)w_ord, ap2, wsp, wsp, 40,
                        (float *)(enc + 0xd5c) + (30 - (s32)w_ord), 0);
        g729_copy_words((const u32 *)(wsp + 10), (u32 *)(enc + 0xd5c), 30);
    }

    if (vad == 0) {
        float *syn_buf = *(float **)(enc + 0x11c4);
        float *exc_buf = *(float **)(enc + 0xaf8);
        float *sp_buf  = *(float **)(enc + 0x3c4);
        float *err_buf = *(float **)(enc + 0xeec);

        for (i = 0; i < 4; i++)
            g729_copy_words((const u32 *)(enc + 0x1394 + i * 0x28), (u32 *)(freq_tmp + i * 10), 10);
        g729_cod_cng(exc_buf, *(s32 *)(enc + 0xef4), (float *)(enc + 0xc44),
                     (float *)(enc + 0x1360), (float *)(enc + 0x138c), aq_t,
                     prm, freq_tmp, (s16 *)(enc + 0xefc), enc);
        for (i = 0; i < 4; i++)
            g729_copy_words((const u32 *)(freq_tmp + i * 10), (u32 *)(enc + 0x1394 + i * 0x28), 10);

        *(s32 *)(enc + 0xef8) = *(s32 *)(enc + 0xef4);
        *(s32 *)(enc + 0xef4) = 0;

        for (subfr = 0; subfr < 2U; subfr++) {
            voice_flt_7d1d8(*(float *)(enc + 0x11cc + subfr * 4U), a_t + subfr * 11U, 10, ap1);
            voice_flt_7d1d8(*(float *)(enc + 0x11d4 + subfr * 4U), a_t + subfr * 11U, 10, ap2);
            voice_flt_866ec(10, aq_t + subfr * 11U, exc_buf + subfr * 40U,
                            syn_buf + subfr * 40U, 40, (float *)(enc + 0xcbc), 0);
            g729_copy_words((const u32 *)(syn_buf + subfr * 40U + 10), (u32 *)(enc + 0xc6c), 30);
            for (i = 0; i < 40; i++)
                err_buf[i] = sp_buf[subfr * 40U + i] - syn_buf[subfr * 40U + i];
            voice_flt_86874(10, ap1, err_buf, xn, 40);
            voice_flt_866ec(10, ap2, xn, xn, 40, (float *)(enc + 0xd34), 0);
            g729_copy_words((const u32 *)(xn + 10), (u32 *)(enc + 0xce4), 30);
            g729_copy_words((const u32 *)(err_buf + 10), (u32 *)(enc + 0xdd4), 30);
            for (i = 0; i < 4; i++)
                *(u32 *)(enc + 0x1448 + i * 4) = *(u32 *)(enc + 0x144c + i * 4);
            *(float *)(enc + 0x1458) = R_F32(0x8834001c);
        }
        g729_copy_words((const u32 *)(aq_t + 11), (u32 *)(enc + 0x1260), 11);
        g729_set_zero((u32 *)(enc + 0x128c), 20);
        *(float *)(enc + 0xef0) = R_F32(0x8835a984);
        *(u32 *)(enc + 0x11c8) = lp_mode;
        g729_copy_words((const u32 *)(enc + 0x144), (u32 *)(enc + 4), 0xa0);
        g729_copy_words((const u32 *)(enc + 0x510), (u32 *)(enc + 0x3d0), 0x8f);
        g729_copy_words((const u32 *)(enc + 0x890), (u32 *)(enc + 0x750), 0x9a);
        return 0;
    }

    prm[0] = rate_mode + 2;
    ana = (u32 *)(prm + 1);

    if (lp_mode == 0U) {
        q_ord = 10;
        q_az = aq_t;
        g729_copy_words((const u32 *)(aq_t + 11), (u32 *)(enc + 0x1260), 11);
        g729_set_zero((u32 *)(enc + 0x128c), 20);
        g729_set_zero((u32 *)(enc + 0xb28), 20);
    } else {
        q_ord = 30;
        q_az = aq_bwd;
        if (*(s32 *)(enc + 0x1258) == 0)
            g729_set_zero((u32 *)(enc + 0xb28), 20);
        g729_copy_words((const u32 *)a_bwd, (u32 *)(enc + 0x1260), 31);
    }

    if (vad_en == 1) {
        *(u16 *)(enc + 0xefc) = 0x2b67;
        *(s32 *)(enc + 0xef8) = *(s32 *)(enc + 0xef4);
        *(s32 *)(enc + 0xef4) = 1;
    }

    if (rate_mode == 2)
        *ana++ = lp_mode;
    if (lp_mode == 0U) {
        g729_copy_words((const u32 *)lsp_new_q, (u32 *)(enc + 0xc44), 10);
        voice_fn_7d78c(lsf_ele, (float *)(enc + 0x1394));
        *ana++ = lsp_ana[0];
        *ana++ = lsp_ana[1];
    }

    t_op = g729_pitch_ol(*(const float **)(enc + 0x74c), 80);
    for (i = 0; i < 4; i++)
        *(s32 *)(enc + 0x1434 + i * 4) = *(s32 *)(enc + 0x1438 + i * 4);
    {
        s32 avg_lag = (s32)((float)(*(s32 *)(enc + 0x1434) + *(s32 *)(enc + 0x1438) +
                                    *(s32 *)(enc + 0x143c) + *(s32 *)(enc + 0x1440)) *
                            R_F32(0x88340028) + R_F32(0x8834001c));
        s32 d2 = t_op / 2 - avg_lag;
        s32 d3 = t_op / 3 - avg_lag;
        if (d2 < 0) d2 = -d2;
        if (d3 < 0) d3 = -d3;
        if (d2 <= 2)      *(s32 *)(enc + 0x1444) = t_op / 2;
        else if (d3 <= 2) *(s32 *)(enc + 0x1444) = t_op / 3;
        else              *(s32 *)(enc + 0x1444) = t_op;
    }

    t0_min = t_op - 3;
    if (t0_min < 20) t0_min = 20;
    t0_max = t0_min + 6;
    if (t0_max > 143) { t0_max = 143; t0_min = 137; }

    for (subfr = 0; subfr < 2U; subfr++) {
        float *w_p = w_az + subfr * (w_ord + 1U);
        float *q_p = q_az + subfr * (q_ord + 1U);
        float *exc_sub = *(float **)(enc + 0xaf8) + subfr * 40U;
        float *sp_sub  = *(float **)(enc + 0x3c4) + subfr * 40U;
        float *err_buf = *(float **)(enc + 0xeec);
        float *syn_sub = *(float **)(enc + 0x11c4) + subfr * 40U;
        u32 t0, lag_idx, tame;

        voice_flt_7d1d8(*(float *)(enc + 0x11cc + subfr * 4U), w_p, (s32)w_ord, ap1);
        voice_flt_7d1d8(*(float *)(enc + 0x11d4 + subfr * 4U), w_p, (s32)w_ord, ap2);
        g729_copy_words((const u32 *)ap1, (u32 *)(enc + 0xafc), (s32)w_ord + 1);

        voice_flt_866ec((s32)q_ord, q_p, (const float *)(enc + 0xafc), h1, 40,
                        *(float **)(enc + 0xc18), 0);
        voice_flt_866ec((s32)w_ord, ap2, h1, h1, 40, *(float **)(enc + 0xc18), 0);

        voice_flt_86874((s32)q_ord, q_p, sp_sub, exc_sub, 40);
        g729_copy_words((const u32 *)exc_sub, (u32 *)res2, 40);
        voice_flt_866ec((s32)q_ord, q_p, exc_sub, err_buf, 40,
                        (float *)(enc + 0xdd4) + (30 - (s32)q_ord), 0);
        voice_flt_86874((s32)w_ord, ap1, err_buf, xn, 40);
        voice_flt_866ec((s32)w_ord, ap2, xn, xn, 40,
                        (float *)(enc + 0xce4) + (30 - (s32)w_ord), 0);

        t0 = g729_pitch_fr3(exc_sub, xn, h1, 40, t0_min, t0_max, (s32)(subfr * 40U), &t0_frac, rate_mode);
        lag_idx = g729_enc_lag3(t0, t0_frac, &t0_min, &t0_max, 20, 143, (s32)(subfr * 40U), rate_mode);
        *ana++ = lag_idx;
        if (subfr == 0U && rate_mode != 0) {
            u32 par = g729_parity_pitch(lag_idx);
            if (rate_mode == 2)
                par ^= (lag_idx & 3U) >> 1;
            *ana++ = par;
        }

        voice_flt_87764(exc_sub, (s32)t0, t0_frac, 40);
        voice_flt_86630(exc_sub, h1, y1, 40);
        gp = g729_g_pitch(xn, y1, g_coeff, 40);
        tame = (u32)voice_flt_87828(t0, t0_frac, enc + 0x16f4);
        if (tame == 1U && gp > R_F32(0x8835a99c))
            gp = R_F32(0x8835a99c);

        for (i = 0; i < 40; i++)
            xn2[i] = xn[i] - y1[i] * gp;

        if (rate_mode == 0) {
            u32 sign = 0;
            *ana++ = voice_flt_88054(*(float *)(enc + 0xef0), xn2, h1, t0, code, y2, &sign);
            *ana++ = sign;
        } else if (rate_mode == 1) {
            u32 sign = 0;
            *ana++ = voice_flt_87f1c(*(float *)(enc + 0xef0), xn2, h1, t0, code, y2, &sign);
            *ana++ = sign;
        } else if (rate_mode == 2) {
            if (t0 < 40U) {
                float sh = *(float *)(enc + 0xef0);
                for (i = (s32)t0; i < 40; i++)
                    h1[i] += sh * h1[i - (s32)t0];
            }
            for (i = 0; i < 40; i++)
                res2[i] -= gp * exc_sub[i];
            if (lp_mode == 0U)
                voice_flt_8a6bc(xn2, res2, h1, code, y2, ana);
            else
                voice_flt_8a08c(xn2, res2, h1, code, y2, ana);
            ana += 5;
            if (t0 < 40U) {
                float sh = *(float *)(enc + 0xef0);
                for (i = (s32)t0; i < 40; i++)
                    code[i] += sh * code[i - (s32)t0];
            }
        } else {
            *(u32 *)(enc + 0x1760) = 0x103;
            return -1;
        }

        g729_corr_xy2(xn, y1, y2, g_coeff);
        if (rate_mode == 0)
            *ana++ = g729_qua_gain_6k(code, g_coeff, 40, &gp, &gc, (s32)tame, enc);
        else
            *ana++ = g729_qua_gain(code, g_coeff, 40, &gp, &gc, (s32)tame, enc);

        for (i = 0; i < 4; i++)
            *(u32 *)(enc + 0x1448 + i * 4) = *(u32 *)(enc + 0x144c + i * 4);
        *(float *)(enc + 0x1458) = gp;
        *(float *)(enc + 0xef0)  = gp;
        if (*(float *)(enc + 0xef0) > R_F32(0x8835a990))
            *(float *)(enc + 0xef0) = R_F32(0x8835a990);
        if (*(float *)(enc + 0xef0) < R_F32(0x8835a984))
            *(float *)(enc + 0xef0) = R_F32(0x8835a984);

        for (i = 0; i < 40; i++)
            exc_sub[i] = gp * exc_sub[i] + gc * code[i];

        voice_flt_878d8(gp, t0, enc + 0x16f4);
        voice_flt_866ec((s32)q_ord, q_p, exc_sub, syn_sub, 40,
                        (float *)(enc + 0xc6c) + (30 - (s32)q_ord), 0);
        g729_copy_words((const u32 *)(syn_sub + 10), (u32 *)(enc + 0xc6c), 30);

        for (i = 0; i < 30; i++) {
            *(float *)(enc + 0xce4 + i * 4) = (xn[i + 10] - gp * y1[i + 10]) - gc * y2[i + 10];
            *(float *)(enc + 0xdd4 + i * 4) = sp_sub[i + 10] - syn_sub[i + 10];
        }
    }

    g729_copy_words((const u32 *)(enc + 0x144), (u32 *)(enc + 4), 0xa0);
    g729_copy_words((const u32 *)(enc + 0x510), (u32 *)(enc + 0x3d0), 0x8f);
    g729_copy_words((const u32 *)(enc + 0x890), (u32 *)(enc + 0x750), 0x9a);
    *(u32 *)(enc + 0x11c8) = lp_mode;
    return 0;
}

/* @target 0x8838187c 0xa8 g729_corr_xy2 */
void g729_corr_xy2(const float *xn, const float *y1, const float *y2, float *g_coeff)
{
    float eps = R_F32(0x8835aa20);
    float yy = eps, xy = eps, y1y2 = eps;
    s32 i;
    for (i = 0; i < 40; i++) {
        yy   += y2[i] * y2[i];
        xy   += xn[i] * y2[i];
        y1y2 += y1[i] * y2[i];
    }
    g_coeff[2] = yy;
    g_coeff[3] = xy * R_F32(0x8835a950);
    g_coeff[4] = y1y2 * 2.0f;
}

/* @target 0x88381924 0x64 g729_cor_h_x */
void g729_cor_h_x(const float *h, const float *x, float *dn)
{
    s32 i, j;
    for (i = 0; i < 40; i++) {
        float acc = 0.0f;
        for (j = i; j < 40; j++)
            acc += x[j] * h[j - i];
        dn[i] = acc;
    }
}

/* @target 0x88381988 0x58 g729_init_cod_cng */
void g729_init_cod_cng(u8 *enc)
{
    g729_set_zero((u32 *)(enc + 0x1534), 33);
    g729_set_zero((u32 *)(enc + 0x14dc), 22);
    g729_set_zero((u32 *)(enc + 0x15b8), 2);
    *(u32 *)(enc + 0x15d0) = 0;
    *(u32 *)(enc + 0x15c4) = 0;
    *(u32 *)(enc + 0x15c0) = 0;
}

/* @target 0x883819e0 0x338 g729_cod_cng */
void g729_cod_cng(float *exc, s32 past_vad, float *lsp_old_q, float *a_old, float *rc_old,
                  float *az_q, s32 *prm, float *freq_prev, s16 *seed, u8 *enc)
{
    const float *sid_gain_tbl = (const float *)0x883cdf44;
    float r_sum[12], rc_tmp[12], a_cur[12], lsp_sid[12];
    float enerq = 0.0f;
    s32 idx = 0;
    float *a_sid = (float *)(enc + 0x1484);
    float *r_a   = (float *)(enc + 0x14b0);
    s32 i;

    *(u32 *)(enc + 0x15bc) = *(u32 *)(enc + 0x15b8);
    g729_sum_acf((const float *)(enc + 0x14dc), r_sum, 2);
    if (r_sum[0] == 0.0f)
        *(float *)(enc + 0x15b8) = 0.0f;
    else
        *(float *)(enc + 0x15b8) = voice_flt_86d7c(10, r_sum, a_cur, rc_tmp, a_old, rc_old);

    if (past_vad == 0) {
        s32 n_en = *(s32 *)(enc + 0x15c8) + 1;
        if (n_en > 2) n_en = 2;
        *(s32 *)(enc + 0x15c8) = n_en;
        g729_qua_sid_gain_avg((const float *)(enc + 0x15b8), n_en, &enerq, &idx);
        if (g729_itakura_dist(*(float *)(enc + 0x15b8), R_F32(0x8835aa24), r_a, r_sum) != 0)
            *(u32 *)(enc + 0x15d0) = 1;
        if (jpeg_csc_helper_1def8(*(float *)(enc + 0x15d4) - enerq) > R_F32(0x88340020))
            *(u32 *)(enc + 0x15d0) = 1;
        *(s32 *)(enc + 0x15d8) += 1;
        if (*(s32 *)(enc + 0x15d8) < 3) {
            prm[0] = 0;
        } else {
            prm[0] = (*(s32 *)(enc + 0x15d0) != 0) ? 1 : 0;
            *(s32 *)(enc + 0x15d8) = 3;
        }
    } else {
        prm[0] = 1;
        *(s32 *)(enc + 0x15c8) = 1;
        *(s32 *)(enc + 0x15d8) = 0;
        g729_qua_sid_gain_avg((const float *)(enc + 0x15b8), 1, &enerq, &idx);
    }

    if (prm[0] == 1) {
        const float *a_use = a_sid;
        *(u32 *)(enc + 0x15d8) = 0;
        *(u32 *)(enc + 0x15d0) = 0;
        g729_cng_calc_lpc(a_sid, a_old, rc_old, enc);
        g729_lpc_to_acf(a_sid, r_a);
        if (g729_itakura_dist(*(float *)(enc + 0x15b8), R_F32(0x8835aa28), r_a, r_sum) != 0) {
            a_use = a_cur;
            g729_lpc_to_acf(a_cur, r_a);
        }
        voice_flt_87000(a_use, lsp_sid, lsp_old_q);
        voice_flt_83e64(lsp_sid, (float *)(enc + 0x145c), freq_prev, prm + 1, enc);
        *(float *)(enc + 0x15d4) = enerq;
        *(float *)(enc + 0x15cc) = sid_gain_tbl[idx];
        prm[4] = idx;
    }

    if (past_vad == 0) {
        *(float *)(enc + 0x15c4) =
            *(float *)(enc + 0x15c4) * R_F32(0x8835a948) +
            *(float *)(enc + 0x15cc) * R_F32(0x88340018);
    } else {
        *(float *)(enc + 0x15c4) = *(float *)(enc + 0x15cc);
    }

    voice_flt_860e0(*(float *)(enc + 0x15c4), exc, seed, 1, enc + 0x16f4);
    g729_int_lpc_2sub(lsp_old_q, (const float *)(enc + 0x145c), az_q);
    for (i = 0; i < 10; i++)
        lsp_old_q[i] = *(float *)(enc + 0x145c + i * 4);
    if (*(s32 *)(enc + 0x15c0) == 0)
        g729_cng_shift_acf(enc);
}

/* @target 0x88381d18 0x88 g729_update_cng */
void g729_update_cng(const float *r_in, s32 vad, u8 *enc)
{
    u32 *acf = (u32 *)(enc + 0x14dc);
    s32 i;
    for (i = 10; i >= 0; i--)
        acf[11 + i] = acf[i];
    for (i = 0; i < 11; i++)
        acf[i] = ((const u32 *)r_in)[i];
    *(s32 *)(enc + 0x15c0) += 1;
    if (*(s32 *)(enc + 0x15c0) == 2) {
        *(s32 *)(enc + 0x15c0) = 0;
        if (vad != 0)
            g729_cng_shift_acf(enc);
    }
}

/* @target 0x88381da0 0x94 g729_lpc_to_acf */
void g729_lpc_to_acf(const float *a, float *r_a)
{
    s32 i, j;
    float s = 0.0f;
    for (i = 0; i <= 10; i++) s += a[i] * a[i];
    r_a[0] = s;
    for (i = 1; i <= 10; i++) {
        s = 0.0f;
        for (j = 0; j <= 10 - i; j++)
            s += a[j] * a[j + i];
        r_a[i] = s * 2.0f;
    }
}

/* @target 0x88381e34 0x54 g729_itakura_dist */
s32 g729_itakura_dist(float err, float thresh, const float *r_a, const float *r_sig)
{
    float d = 0.0f;
    s32 i;
    for (i = 0; i < 11; i++)
        d += r_a[i] * r_sig[i];
    return (d > err * thresh) ? 1 : 0;
}

/* @target 0x88381e88 0xa8 g729_cng_calc_lpc */
void g729_cng_calc_lpc(float *a_out, float *a_old, float *rc_old, u8 *enc)
{
    float r_sum[12], rc_tmp[12];
    s32 i;
    g729_sum_acf((const float *)(enc + 0x1534), r_sum, 3);
    if (r_sum[0] == 0.0f) {
        a_out[0] = R_F32(0x88340024);
        for (i = 1; i <= 10; i++) a_out[i] = 0.0f;
    } else {
        voice_flt_86d7c(10, r_sum, a_out, rc_tmp, a_old, rc_old);
    }
}

/* @target 0x88381f30 0x48 g729_cng_shift_acf */
void g729_cng_shift_acf(u8 *enc)
{
    u32 *sum_acf = (u32 *)(enc + 0x1534);
    s32 i;
    for (i = 21; i >= 0; i--)
        sum_acf[11 + i] = sum_acf[i];
    g729_sum_acf((const float *)(enc + 0x14dc), (float *)(enc + 0x1534), 2);
}

/* @target 0x88381f78 0x60 g729_sum_acf */
void g729_sum_acf(const float *src, float *dst, s32 count)
{
    s32 i, j;
    for (i = 0; i < 11; i++) dst[i] = 0.0f;
    for (i = 0; i < count; i++) {
        for (j = 0; j < 11; j++)
            dst[j] += src[i * 11 + j];
    }
}

/* @target 0x88381fd8 0x5c8 g729_mus_detect */
void g729_mus_detect(float r0, float energy, s32 rate_mode, const float *rc,
                     const s32 *lags, const float *pgains, s32 prev_lp_mode,
                     u32 frm_cnt, u8 past_vad, s32 *vad, u8 *enc)
{
    float diff_rc[12];
    float prod = R_F32(0x88340024);
    float rc_dist, e_db, avg_pg = 0.0f, avg_lag = 0.0f, var_lag = 0.0f, std_lag;
    float mean_pg, pg_thresh;
    u8 tonal;
    s32 i;

    for (i = 0; i < 4; i++)
        prod *= (R_F32(0x88340024) - rc[i] * rc[i]);

    g729_vec_sub((const float *)(enc + 0x15fc), rc, diff_rc, 10);
    rc_dist = g729_dot_product(diff_rc, diff_rc, 10);
    e_db = jpeg_csc_flt_1e0f4((prod * r0) / R_F32(0x8835aa2c) + R_F32(0x8835aa30)) * R_F32(0x88340034);

    if (*vad == 0) {
        g729_vec_lincomb(R_F32(0x88340060), R_F32(0x8835a998),
                         (const float *)(enc + 0x15fc), rc, (float *)(enc + 0x15fc), 10);
        *(float *)(enc + 0x1624) =
            *(float *)(enc + 0x1624) * R_F32(0x88340060) + e_db * R_F32(0x8835a998);
    }

    for (i = 0; i < 5; i++) {
        avg_pg  += pgains[i];
        avg_lag += (float)lags[i];
    }
    avg_pg  /= R_F32(0x8835aa34);
    avg_lag /= R_F32(0x8835aa34);
    for (i = 0; i < 5; i++) {
        float d = (float)lags[i] - avg_lag;
        var_lag += d * d;
    }
    std_lag = jpeg_csc_flt_1f64c(var_lag * R_F32(0x88340028));

    mean_pg = *(float *)(enc + 0x15e8) * R_F32(0x8835a9a4) + avg_pg * R_F32(0x8835a984);
    *(float *)(enc + 0x15e8) = mean_pg;

    pg_thresh = (rate_mode == 0) ? R_F32(0x8835aa38) : R_F32(0x8835aa3c);
    tonal = (std_lag < R_F32(0x8835aa40) && mean_pg > R_F32(0x8835aa44)) ? 1 : 0;

    if (rc[1] <= R_F32(0x8835aa44) && rc[1] >= 0.0f && mean_pg < R_F32(0x8834001c))
        *(s32 *)(enc + 0x15f8) += 1;
    else
        *(s32 *)(enc + 0x15f8) = 0;

    if (prev_lp_mode == 1 && *vad == 1)
        *(s32 *)(enc + 0x15dc) += 1;

    if ((frm_cnt & 0x3fU) == 0U) {
        s32 cnt = *(s32 *)(enc + 0x15dc);
        if (frm_cnt == 0x40U)
            *(float *)(enc + 0x15e0) = (float)cnt;
        else
            *(float *)(enc + 0x15e0) =
                *(float *)(enc + 0x15e0) * R_F32(0x88340060) + (float)cnt * R_F32(0x8835a998);
    }

    if (*(s32 *)(enc + 0x15dc) == 0)
        *(s32 *)(enc + 0x15e4) += 1;
    else
        *(s32 *)(enc + 0x15e4) = 0;

    if (*(s32 *)(enc + 0x15e4) >= 501 || *(s32 *)(enc + 0x15f8) > 150)
        *(float *)(enc + 0x15e0) = 0.0f;
    if ((frm_cnt & 0x3fU) == 0U)
        *(s32 *)(enc + 0x15dc) = 0;

    if (((past_vad & (tonal | (mean_pg > pg_thresh ? 1 : 0))) | (mean_pg > pg_thresh ? 1 : 0)) == 1)
        *(s32 *)(enc + 0x15ec) += 1;

    {
        s32 pcnt = *(s32 *)(enc + 0x15ec);
        if ((frm_cnt & 0x3fU) == 0U) {
            if (frm_cnt == 0x40U) {
                *(float *)(enc + 0x15f0) = (float)pcnt;
            } else {
                float a, b;
                if (pcnt < 21)      { a = R_F32(0x88340060); b = R_F32(0x8835a998); }
                else if (pcnt < 26) { a = R_F32(0x8835a99c); b = R_F32(0x8835aa48); }
                else                { a = R_F32(0x8835a98c); b = R_F32(0x8834000c); }
                *(float *)(enc + 0x15f0) = *(float *)(enc + 0x15f0) * a + (float)pcnt * b;
            }
        }
        if (pcnt == 0) *(s32 *)(enc + 0x15f4) += 1;
        else           *(s32 *)(enc + 0x15f4) = 0;
        if (*(s32 *)(enc + 0x15f4) >= 101 || *(s32 *)(enc + 0x15f8) > 150)
            *(float *)(enc + 0x15f0) = 0.0f;
        if ((frm_cnt & 0x3fU) == 0U)
            *(s32 *)(enc + 0x15ec) = 0;
    }

    if (rate_mode == 2) {
        float de = e_db - *(float *)(enc + 0x1624);
        if (((rc_dist > R_F32(0x8835aa4c) && de > R_F32(0x8835a97c) && energy > R_F32(0x8835aa50)) ||
             ((rc_dist > R_F32(0x8835aa54) || de > R_F32(0x8835a97c)) && energy > R_F32(0x8835aa50))) ||
            ((*(float *)(enc + 0x15f0) >= R_F32(0x88340034) ||
              *(float *)(enc + 0x15e0) >= R_F32(0x8835aa34) || (s32)frm_cnt < 64) &&
             energy > R_F32(0x8835aa58))) {
            *vad = 1;
        }
    }
}

/* @target 0x883825a0 0x45c g729_pitch_ol */
s32 g729_pitch_ol(const float *wsp, s32 len)
{
    s32 i, j, t1 = 39, t2 = 79, t3 = 142;
    float max1 = R_F32(0x8835a9a8), max2 = R_F32(0x8835a9a8), max3 = R_F32(0x8835a9a8);
    float e, c;

    for (i = 20; i < 40; i++) {
        c = 0.0f;
        for (j = 0; j < len; j += 2) c += wsp[j] * wsp[j - i];
        if (c > max1) { max1 = c; t1 = i; }
    }
    e = R_F32(0x8835aa20);
    for (j = 0; j < len; j += 2) e += wsp[j - t1] * wsp[j - t1];
    max1 /= jpeg_csc_flt_1f64c(e);

    for (i = 40; i < 80; i++) {
        c = 0.0f;
        for (j = 0; j < len; j += 2) c += wsp[j] * wsp[j - i];
        if (c > max2) { max2 = c; t2 = i; }
    }
    e = R_F32(0x8835aa20);
    for (j = 0; j < len; j += 2) e += wsp[j - t2] * wsp[j - t2];
    max2 /= jpeg_csc_flt_1f64c(e);

    for (i = 80; i < 143; i += 2) {
        c = 0.0f;
        for (j = 0; j < len; j += 2) c += wsp[j] * wsp[j - i];
        if (c > max3) { max3 = c; t3 = i; }
    }
    {
        s32 t3_best = t3;
        c = 0.0f;
        for (j = 0; j < len; j += 2) c += wsp[j] * wsp[j - t3 - 1];
        if (c > max3) { max3 = c; t3_best = t3 + 1; }
        c = 0.0f;
        for (j = 0; j < len; j += 2) c += wsp[j] * wsp[j - t3 + 1];
        if (c > max3) { max3 = c; t3_best = t3 - 1; }
        t3 = t3_best;
    }
    e = R_F32(0x8835aa20);
    for (j = 0; j < len; j += 2) e += wsp[j - t3] * wsp[j - t3];
    max3 /= jpeg_csc_flt_1f64c(e);

    {
        s32 d;
        d = t2 * 2 - t3; if (d < 0) d = -d;
        if (d < 5) max2 += max3 * R_F32(0x88340028);
        d = t2 * 3 - t3; if (d < 0) d = -d;
        if (d < 7) max2 += max3 * R_F32(0x88340028);
        d = t1 * 2 - t2; if (d < 0) d = -d;
        if (d < 5) max1 += max2 * R_F32(0x8835a984);
        d = t1 * 3 - t2; if (d < 0) d = -d;
        if (d < 7) max1 += max2 * R_F32(0x8835a984);
    }

    if (max2 > max1) { max1 = max2; t1 = t2; }
    if (max3 > max1) { t1 = t3; }
    return t1;
}

/* @target 0x883829fc 0x30c g729_pitch_fr3 */
u32 g729_pitch_fr3(const float *exc, const float *xn, const float *h, u32 len,
                   s32 t0_min, s32 t0_max, s32 subfr, s32 *frac_out, s32 rate_mode)
{
    float corr_buf[20];
    s32 base = t0_min - 4;
    s32 lag = t0_min, i, frac = 0;
    float best_c;

    g729_norm_corr(exc, xn, h, len, base, t0_max + 4, corr_buf - base);
    best_c = corr_buf[lag - base];
    for (i = t0_min + 1; i <= t0_max; i++) {
        if (corr_buf[i - base] >= best_c) {
            best_c = corr_buf[i - base];
            lag = i;
        }
    }

    if (subfr == 0 && lag > 84) {
        *frac_out = 0;
        return (u32)lag;
    }

    {
        s32 f_min = -2, f_max = 2;
        if (rate_mode == 0 && subfr != 0) {
            if (lag == t0_max - 6)      { f_min = 0;  f_max = 2; }
            else if (lag == t0_max - 3) { f_min = -2; f_max = 0; }
            else if (lag != t0_max - 5 && lag != t0_max - 4) {
                *frac_out = 0;
                return (u32)lag;
            }
        }
        best_c = g729_interpol_3(&corr_buf[lag - base], f_min);
        frac = f_min;
        for (i = f_min + 1; i <= f_max; i++) {
            float c = g729_interpol_3(&corr_buf[lag - base], i);
            if (c > best_c) { best_c = c; frac = i; }
        }
        if (frac == -2) { frac = 1;  lag--; }
        if (frac ==  2) { frac = -1; lag++; }
        *frac_out = frac;
    }
    return (u32)lag;
}

/* @target 0x88382d08 0x228 g729_norm_corr */
void g729_norm_corr(const float *exc, const float *xn, const float *h, u32 len,
                    s32 t_min, s32 t_max, float *corr_norm)
{
    float excf[40];
    const float *ep = exc - t_min;
    s32 t;
    u32 i;

    voice_flt_86630(ep, h, excf, (s32)len);
    for (t = t_min; t <= t_max; t++) {
        float c = 0.0f, e = R_F32(0x8835aa20);
        for (i = 0; i < len; i++) {
            c += xn[i] * excf[i];
            e += excf[i] * excf[i];
        }
        corr_norm[t] = c * g729_inv_sqrt(e);
        if (t != t_max) {
            float x0;
            ep--;
            x0 = *ep;
            for (i = len - 1U; i > 0U; i--)
                excf[i] = excf[i - 1U] + x0 * h[i];
            excf[0] = x0;
        }
    }
}

/* @target 0x88382f30 0xb0 g729_g_pitch */
float g729_g_pitch(const float *xn, const float *y1, float *g_coeff, s32 len)
{
    float xy = 0.0f, yy = R_F32(0x8835aa20), g;
    s32 i;
    for (i = 0; i < len; i++) {
        xy += xn[i] * y1[i];
        yy += y1[i] * y1[i];
    }
    g_coeff[0] = yy;
    g_coeff[1] = xy * R_F32(0x8835a950) + R_F32(0x8835aa20);
    g = xy / yy;
    if (g < 0.0f) g = 0.0f;
    if (g > R_F32(0x8835aa5c)) g = R_F32(0x8835aa5c);
    return g;
}

/* @target 0x88382fe0 0xbc g729_enc_lag3 */
u32 g729_enc_lag3(u32 t0, s32 frac, s32 *t0_min, s32 *t0_max, s32 pit_min,
                  s32 pit_max, s32 subfr, s32 rate_mode)
{
    s32 idx;
    if (subfr == 0) {
        idx = ((s32)t0 < 86) ? ((s32)t0 * 3 + frac - 58) : ((s32)t0 + 112);
        *t0_min = (s32)t0 - 5;
        if (*t0_min < pit_min) *t0_min = pit_min;
        *t0_max = *t0_min + 9;
        if (*t0_max > pit_max) {
            *t0_max = pit_max;
            *t0_min = pit_max - 9;
        }
    } else if (rate_mode == 0) {
        s32 d = (s32)t0 - *t0_min;
        if (d >= 3 && d < 7) idx = d * 3 + frac - 6;
        else if (d >= 7)     idx = d + 6;
        else                 idx = d;
    } else {
        idx = ((s32)t0 - *t0_min) * 3 + frac + 2;
    }
    return (u32)idx;
}

/* @target 0x8838309c 0x80 g729_interpol_3 */
float g729_interpol_3(const float *x, s32 frac)
{
    const float *inter3 = (const float *)0x883cd124;
    const float *c1, *c2;
    float s = 0.0f;
    s32 i;

    if (frac < 0) {
        frac += 3;
        x--;
    }
    c1 = inter3 + frac;
    c2 = inter3 + (3 - frac);
    for (i = 0; i < 4; i++)
        s += x[-i] * c1[i * 3] + x[i + 1] * c2[i * 3];
    return s;
}

/* @target 0x8838311c 0x2c g729_inv_sqrt */
float g729_inv_sqrt(float x)
{
    return R_F32(0x88340024) / jpeg_csc_flt_1f64c(x);
}

/* @target 0x88383148 0x14 g729_init_pre_process */
void g729_init_pre_process(u8 *enc)
{
    *(u32 *)(enc + 0x1628) = 0;
    *(u32 *)(enc + 0x162c) = 0;
    *(u32 *)(enc + 0x1630) = 0;
    *(u32 *)(enc + 0x1634) = 0;
}

/* @target 0x8838315c 0x90 g729_pre_process_hpf */
void g729_pre_process_hpf(float *sig, s32 len, u8 *enc)
{
    s32 i;
    for (i = 0; i < len; i++) {
        float x1 = *(float *)(enc + 0x1628);
        float x2 = *(float *)(enc + 0x162c);
        float x0 = sig[i];
        float y0 = *(float *)(enc + 0x1630) * R_F32(0x883cd610) +
                   *(float *)(enc + 0x1634) * R_F32(0x883cd614) +
                   x0 * R_F32(0x883cd600) + x1 * R_F32(0x883cd604) + x2 * R_F32(0x883cd608);
        *(float *)(enc + 0x162c) = x1;
        *(float *)(enc + 0x1628) = x0;
        *(float *)(enc + 0x1634) = *(float *)(enc + 0x1630);
        *(float *)(enc + 0x1630) = y0;
        sig[i] = y0;
    }
}

/* @target 0x883831ec 0x280 g729_perc_var */
void g729_perc_var(float *gamma1, float *gamma2, const float *lsf_int,
                   const float *lsf_new, const float *rc, u8 *enc)
{
    float lar[4];
    s32 i, k, smooth;

    for (i = 0; i < 2; i++)
        lar[2 + i] = jpeg_csc_flt_1e0f4((rc[i] + R_F32(0x88340024)) / (R_F32(0x88340024) - rc[i]));
    for (i = 0; i < 2; i++) {
        lar[i] = (lar[2 + i] + *(float *)(enc + 0x163c + i * 4)) * R_F32(0x8834001c);
        *(float *)(enc + 0x163c + i * 4) = lar[2 + i];
    }

    smooth = *(s32 *)(enc + 0x1638);
    for (k = 0; k < 2; k++) {
        float l0 = lar[k * 2];
        float l1 = lar[k * 2 + 1];
        if (smooth == 0) {
            if (l0 > R_F32(0x8835aa64) || l1 < R_F32(0x8835aa68)) {
                smooth = 1;
                *(s32 *)(enc + 0x1638) = 1;
            }
        } else if (l0 < R_F32(0x8835aa60) && l1 > R_F32(0x8834006c)) {
            smooth = 0;
            *(s32 *)(enc + 0x1638) = 0;
        }

        if (smooth == 0) {
            const float *lsf = (k == 0) ? lsf_int : lsf_new;
            float d_min = lsf[1] - lsf[0];
            float g2;
            for (i = 1; i < 9; i++) {
                float d = lsf[i + 1] - lsf[i];
                if (d < d_min) d_min = d;
            }
            gamma1[k] = R_F32(0x8835a98c);
            g2 = d_min * R_F32(0x8835aa6c) + R_F32(0x88340024);
            if (g2 > R_F32(0x88340054)) g2 = R_F32(0x88340054);
            if (g2 < R_F32(0x88340050)) g2 = R_F32(0x88340050);
            gamma2[k] = g2;
        } else {
            gamma1[k] = R_F32(0x8835aa70);
            gamma2[k] = R_F32(0x88340058);
        }
    }
}

/* @target 0x8838346c 0x34 g729_perc_var_bwd */
void g729_perc_var_bwd(float *gamma1, float *gamma2, s32 bwd_stat)
{
    float g1 = (bwd_stat == 0) ? R_F32(0x88340060) : R_F32(0x8835a98c);
    float g2 = R_F32(0x88340050);
    gamma1[0] = g1; gamma1[1] = g1;
    gamma2[0] = g2; gamma2[1] = g2;
}

/* @target 0x883834a0 0x388 g729_qua_gain_6k */
u32 g729_qua_gain_6k(const float *code, const float *g_coeff, s32 len,
                     float *gain_pit, float *gain_code, s32 tameflag, u8 *enc)
{
    const float *gbk1 = (const float *)0x883cdd8c;
    const float *gbk2 = (const float *)0x883cddcc;
    const s32   *map1 = (const s32   *)0x883cde2c;
    const s32   *map2 = (const s32   *)0x883cde6c;
    float best_g[2], gcode0 = 0.0f;
    s32 cand1 = 0, cand2 = 0, i, j, idx1 = 0, idx2 = 0;
    float dist_min = R_F32(0x8835aa84), denom, gfac;

    voice_flt_86a9c((float *)(enc + 0x1644), code, len, &gcode0);
    denom = R_F32(0x8835aa80) / (g_coeff[0] * R_F32(0x8835a97c) * g_coeff[2] - g_coeff[4] * g_coeff[4]);
    best_g[1] = (2.0f * g_coeff[0] * g_coeff[3] - g_coeff[1] * g_coeff[4]) * denom;
    best_g[0] = (2.0f * g_coeff[2] * g_coeff[1] - g_coeff[3] * g_coeff[4]) * denom;
    if (tameflag == 1 && best_g[0] > R_F32(0x8835aa70))
        best_g[0] = R_F32(0x8835aa70);

    g729_gbk_presel_6k(gcode0, best_g, &cand1, &cand2);

    for (i = 0; i < 6; i++) {
        for (j = 0; j < 6; j++) {
            float gp = gbk1[(cand1 + i) * 2] + gbk2[(cand2 + j) * 2];
            float gc, d;
            if (tameflag == 1 && gp >= R_F32(0x8835aa88))
                continue;
            gc = gcode0 * (gbk1[(cand1 + i) * 2 + 1] + gbk2[(cand2 + j) * 2 + 1]);
            d = gp * gp * g_coeff[0] + gp * g_coeff[1] + gc * gc * g_coeff[2] +
                gc * g_coeff[3] + gp * gc * g_coeff[4];
            if (d < dist_min) {
                dist_min = d;
                idx1 = cand1 + i;
                idx2 = cand2 + j;
            }
        }
    }

    *gain_pit  = gbk1[idx1 * 2] + gbk2[idx2 * 2];
    gfac       = gbk1[idx1 * 2 + 1] + gbk2[idx2 * 2 + 1];
    *gain_code = gfac * gcode0;
    if (gfac < R_F32(0x8835a984)) gfac = R_F32(0x8835a984);
    voice_flt_86be4(gfac, (float *)(enc + 0x1644));
    return (u32)(map1[idx1] * 8 + map2[idx2]);
}

/* @target 0x88383828 0x168 g729_gbk_presel_6k */
void g729_gbk_presel_6k(float gcode0, const float *cand, s32 *cand1, s32 *cand2)
{
    const float *thr1 = (const float *)0x883cde1c;
    const float *thr2 = (const float *)0x883cde24;
    float x = (cand[1] - (R_F32(0x883cde0c) * cand[0] + R_F32(0x883cde18)) * gcode0) * R_F32(0x8835aa8c);
    float y = (R_F32(0x883cde14) * (R_F32(0x883cde0c) * cand[0] - R_F32(0x883cde10)) * gcode0 -
               R_F32(0x883cde0c) * cand[1]) * R_F32(0x8835aa8c);

    *cand1 = 0; *cand2 = 0;
    if (gcode0 > 0.0f) {
        while (*cand1 < 2 && y > thr1[*cand1] * gcode0) (*cand1)++;
        while (*cand2 < 2 && x > thr2[*cand2] * gcode0) (*cand2)++;
    } else {
        while (*cand1 < 2 && y < thr1[*cand1] * gcode0) (*cand1)++;
        while (*cand2 < 2 && x < thr2[*cand2] * gcode0) (*cand2)++;
    }
}

/* @target 0x88383990 0x36c g729_qua_gain */
u32 g729_qua_gain(const float *code, const float *g_coeff, s32 len,
                  float *gain_pit, float *gain_code, s32 tameflag, u8 *enc)
{
    const float *gbk1 = (const float *)0x883cd224;
    const float *gbk2 = (const float *)0x883cd264;
    const s32   *map1 = (const s32   *)0x883cd514;
    const s32   *map2 = (const s32   *)0x883cd534;
    float best_g[2], gcode0 = 0.0f;
    s32 cand1 = 0, cand2 = 0, i, j, idx1 = 0, idx2 = 0;
    float dist_min = R_F32(0x8835aa84), denom, gfac;

    voice_flt_86a9c((float *)(enc + 0x1644), code, len, &gcode0);
    denom = R_F32(0x8835aa80) / (g_coeff[0] * R_F32(0x8835a97c) * g_coeff[2] - g_coeff[4] * g_coeff[4]);
    best_g[1] = (2.0f * g_coeff[0] * g_coeff[3] - g_coeff[1] * g_coeff[4]) * denom;
    best_g[0] = (2.0f * g_coeff[2] * g_coeff[1] - g_coeff[3] * g_coeff[4]) * denom;
    if (tameflag == 1 && best_g[0] > R_F32(0x8835aa70))
        best_g[0] = R_F32(0x8835aa70);

    g729_gbk_presel(gcode0, best_g, &cand1, &cand2);

    for (i = 0; i < 4; i++) {
        for (j = 0; j < 8; j++) {
            float gp = gbk1[(cand1 + i) * 2] + gbk2[(cand2 + j) * 2];
            float gc, d;
            if (tameflag == 1 && gp >= R_F32(0x8835aa88))
                continue;
            gc = gcode0 * (gbk1[(cand1 + i) * 2 + 1] + gbk2[(cand2 + j) * 2 + 1]);
            d = gp * gp * g_coeff[0] + gp * g_coeff[1] + gc * gc * g_coeff[2] +
                gc * g_coeff[3] + gp * gc * g_coeff[4];
            if (d < dist_min) {
                dist_min = d;
                idx1 = cand1 + i;
                idx2 = cand2 + j;
            }
        }
    }

    *gain_pit  = gbk1[idx1 * 2] + gbk2[idx2 * 2];
    gfac       = gbk1[idx1 * 2 + 1] + gbk2[idx2 * 2 + 1];
    *gain_code = gfac * gcode0;
    voice_flt_86be4(gfac, (float *)(enc + 0x1644));
    return (u32)(map1[idx1] * 16 + map2[idx2]);
}

/* @target 0x88383cfc 0x168 g729_gbk_presel */
void g729_gbk_presel(float gcode0, const float *cand, s32 *cand1, s32 *cand2)
{
    const float *thr1 = (const float *)0x883cd1f4;
    const float *thr2 = (const float *)0x883cd204;
    float x = (cand[1] - (R_F32(0x883cd1e4) * cand[0] + R_F32(0x883cd1f0)) * gcode0) * R_F32(0x8835aa90);
    float y = (R_F32(0x883cd1ec) * (R_F32(0x883cd1e4) * cand[0] - R_F32(0x883cd1e8)) * gcode0 -
               R_F32(0x883cd1e4) * cand[1]) * R_F32(0x8835aa90);

    *cand1 = 0; *cand2 = 0;
    if (gcode0 > 0.0f) {
        while (*cand1 < 4 && y > thr1[*cand1] * gcode0) (*cand1)++;
        while (*cand2 < 8 && x > thr2[*cand2] * gcode0) (*cand2)++;
    } else {
        while (*cand1 < 4 && y < thr1[*cand1] * gcode0) (*cand1)++;
        while (*cand2 < 8 && x < thr2[*cand2] * gcode0) (*cand2)++;
    }
}
