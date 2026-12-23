/*
 * G.729 / G.729B / G.729D / G.729E vector utilities, core synthesis decoder
 * (dec_ld8e), gain decoding, LSP decoding, high-pass post-processing, and
 * adaptive/harmonic postfilter.
 * Covers 0x8837da3c .. 0x88380048 (30 functions).
 */
#include "me_types.h"

extern float jpeg_csc_flt_1de30(float x);
extern float jpeg_csc_helper_1def8(float x);
extern float jpeg_csc_flt_1f64c(float x);

/* Sibling functions in 15_voice */
extern void  g729_set_zero(u32 *dst, s32 n);
extern void  g729_dec_cng(float cur_ener, s32 past_ftype, const s32 *prm, void *exc,
                          float *lsp_old, float *az_out, void *seed, float *freq_prev, u8 *cng_state);
extern void  g729_lsp_to_lpc(const float *lsp, float *a);
extern void  g729_int_lpc_2sub(const float *lsp_old, const float *lsp_new, float *az_out);
extern void  g729_lsp_get_quant(const float *cb1, const float *cb2, s32 code0, s32 code1, s32 code2,
                                const float *fg, const float *freq_prev, float *lsf_out,
                                const float *fg_sum, float *lsf_ele_out, u8 *err_ctx);
extern void  g729_lsp_prev_extract(const float *lsf, float *lsf_ele, const float *fg,
                                   const float *freq_prev, const float *fg_sum_inv);
extern void  voice_flt_7d1d8(float gamma, const float *a, s32 m, float *ap);
extern void  voice_fn_7d78c(const float *lsf_q, float *freq_prev);
extern void  voice_flt_800ec(const float *sig_in, float *sig_out, float *gain_prec);
extern void  voice_fn_801f4(s32 *t0, s32 *t0_frac, s32 *t0_min, s32 *t0_max, s32 *flag, s32 *flag2);
extern void  voice_fn_85d60(s32 *bwd_flag, s32 lp_mode, void *err_ctx);
extern void  voice_flt_85de0(float *az_out, const float *a_bwd, float *rc_bwd);
extern float voice_flt_85e90(const float *sig, s32 len);
extern void  voice_flt_85f7c(const float *synth, float *r_bwd, float *rexp);
extern void  voice_flt_86088(float *r_bwd);
extern void  voice_flt_866ec(s32 m, const float *a, const float *x, float *y, s32 len, float *mem, s32 update);
extern void  voice_flt_86874(s32 m, const float *a, const float *x, float *y, s32 len);
extern void  voice_flt_86a9c(float *past_q_en, const float *code, s32 len, float *gcode0);
extern void  voice_flt_86b70(float *past_q_en);
extern void  voice_flt_86be4(float g_code, float *past_q_en);
extern void  voice_flt_86d7c(s32 m, const float *r, float *a, float *rc, float *a_old, float *rc_old);
extern void  voice_flt_87310(float g_code, float g_pitch, const float *exc, float *exc_out,
                             const float *code, void *err_ctx);
extern void  voice_fn_87730(float g_pitch, float g_code, void *err_ctx);
extern void  voice_flt_87764(float *exc, s32 t0, s32 frac, s32 len);
extern void  voice_fn_879f8(s32 index, s32 sign, float *code);
extern void  voice_fn_87ad8(const s32 *prm, float *code);
extern void  voice_flt_87c74(s32 index, s32 sign, float *code);
extern void  voice_fn_87d50(const s32 *prm, float *code);
extern void  voice_fn_87dc8(s32 index, s32 t0_min, s32 t0_max, s32 subfr, s32 *t0, s32 *frac, s32 rate);

#define R_F32(addr) (*(const float *)(addr))
#define R_U32(addr) (*(const u32 *)(addr))

/* Forward declarations */
void g729_dec_gain_e(float prev_gp, float prev_gc, u32 index, const float *code, s32 len,
                     s32 bfi, float *gain_pit, float *gain_code, s32 rate_mode,
                     float *bfi_damp, s32 bfi_cnt, s32 bwd_30, u8 *dec_core);
void g729_dec_gain_6k(u32 index, const float *code, s32 len, s32 bfi,
                      float *gain_pit, float *gain_code, u8 *dec_core);
void g729_lsp_decw_reset(float *freq_prev, float *prev_lsp, s32 *prev_ma);
void g729_dec_lsp(const u32 *prm, float *lsp_new, s32 bfi, float *freq_prev,
                  float *prev_lsp, s32 *prev_ma, u8 *err_ctx);
void g729_lsp_iqua_cs(const u32 *prm, float *lsf_q, s32 bfi, float *freq_prev,
                      float *prev_lsp, s32 *prev_ma, u8 *err_ctx);
void g729_post_pit_a(const float *res, s32 t_min, s32 t_max, s32 len, float *out);
void g729_post_tilt_a(float mu, float *sig, s32 len, float *mem);
void g729_post_agc_a(const float *sig_in, float *sig_out, s32 len, float *gain_prec);
void g729_post_ltp_e(float gamma_p, s32 t0, const float *res, float *out, s32 *vo_out);
void g729_search_del(s32 t0, const float *res, s32 *t0_out, s32 *frac_out,
                     float *num_out, float *den_out, float *y_up, s32 *off_out);
void g729_filt_plt(float g0, const float *sig_in, const float *sig_ltp, float *sig_out);
void g729_interp_8(const float *res, s32 t0, s32 frac, float *out, float *num, float *den);
s32  g729_select_best_frac(float num1, float den1, float num2, float den2);
void g729_calc_st_filt(const float *ap_num, const float *ap_den, float *parcor1,
                       float *sig, u32 h_len, s32 m, u8 *dec_core);
void g729_calc_rc0_h(const float *h, float *rc0, u32 len);
void g729_filt_mu(float rc0, const float *sig_in, float *sig_out);

/* @target 0x8837da3c 0x30 g729_copy_words */
void g729_copy_words(const u32 *src, u32 *dst, s32 n)
{
    s32 i;
    for (i = 0; i < n; i++)
        dst[i] = src[i];
}

/* @target 0x8837da6c 0x20 g729_random_s16 */
s32 g729_random_s16(s16 *seed)
{
    s16 v = (s16)(*seed * 31821 + 13849);
    *seed = v;
    return (s32)v;
}

/* @target 0x8837da8c 0x3c g729_vec_sub */
void g729_vec_sub(const float *a, const float *b, float *out, s16 n)
{
    while (n != 0) {
        *out++ = *a++ - *b++;
        n--;
    }
}

/* @target 0x8837dac8 0x3c g729_dot_product */
float g729_dot_product(const float *a, const float *b, s16 n)
{
    float acc = 0.0f;
    while (n != 0) {
        acc += (*a++) * (*b++);
        n--;
    }
    return acc;
}

/* @target 0x8837db04 0x44 g729_vec_lincomb */
void g729_vec_lincomb(float c1, float c2, const float *v1, const float *v2, float *out, s16 n)
{
    while (n != 0) {
        *out++ = (*v1++) * c1 + (*v2++) * c2;
        n--;
    }
}

/* @target 0x8837db48 0x34 g729_vec_scale */
void g729_vec_scale(float s, const float *in, float *out, s16 n)
{
    while (n != 0) {
        *out++ = (*in++) * s;
        n--;
    }
}

/* @target 0x8837db7c 0x12c g729_init_dec_ld8e */
void g729_init_dec_ld8e(u8 *dec_core)
{
    u32 one = R_U32(0x88340024);

    *(u32 *)(dec_core + 0x3a8) = (u32)(dec_core + 0x268);
    g729_set_zero((u32 *)dec_core, 0x9a);
    g729_set_zero((u32 *)(dec_core + 0x3d4), 0x1e);

    *(u32 *)(dec_core + 0x44c) = R_U32(0x8835a984);
    *(u32 *)(dec_core + 0x450) = 0;
    *(u32 *)(dec_core + 0x454) = 0;
    *(u32 *)(dec_core + 0x458) = 60;
    *(u32 *)(dec_core + 0x45c) = 0;

    g729_lsp_decw_reset((float *)(dec_core + 0x718),
                        (float *)(dec_core + 0x7bc),
                        (s32 *)(dec_core + 0x7b8));

    g729_set_zero((u32 *)(dec_core + 0x4e8), 0x1f);
    g729_set_zero((u32 *)(dec_core + 0x564), 0x1f);
    *(u32 *)(dec_core + 0x4e8) = one;
    *(u32 *)(dec_core + 0x564) = one;
    *(u32 *)(dec_core + 0x5e0) = 0;
    *(u32 *)(dec_core + 0x5e4) = 0;
    *(u32 *)(dec_core + 0x5e8) = 0;
    *(u32 *)(dec_core + 0x5ec) = 0;
    *(u32 *)(dec_core + 0x5f0) = R_U32(0x8835a988);

    g729_set_zero((u32 *)(dec_core + 0x5f4), 0x1f);
    *(u32 *)(dec_core + 0x5f4) = one;
    *(u32 *)(dec_core + 0x670) = 30;
    *(u32 *)(dec_core + 0x674) = 0;

    g729_set_zero((u32 *)(dec_core + 0x680), 0x1f);
    g729_set_zero((u32 *)(dec_core + 0x46c), 0x1f);
    *(u32 *)(dec_core + 0x680) = one;
    g729_set_zero((u32 *)(dec_core + 0x6fc), 2);

    *(u16 *)(dec_core + 0x468) = 0x2b67;
    *(u16 *)(dec_core + 0x46a) = 0x5555;
    *(u32 *)(dec_core + 0x460) = 3;
    *(u32 *)(dec_core + 0x464) = 0;
    *(u32 *)(dec_core + 0x704) = 0;
    *(u32 *)(dec_core + 0x708) = 0;
    *(u32 *)(dec_core + 0x70c) = one;
    *(u32 *)(dec_core + 0x710) = 0;
    *(u32 *)(dec_core + 0x714) = 0;
}

/* @target 0x8837dca8 0xc24 g729_dec_ld8e */
void g729_dec_ld8e(s32 *prm, s32 vo_in, float *synth_buf, float *az_out,
                   s32 *t0_first, s32 *bwd_flag, s32 *lp_order_out,
                   s32 *rate_out, u8 *dec_core)
{
    float az_bwd[62];
    float a_bwd[33];
    float az_fwd[22];
    float rc_bwd[32];
    float r_bwd[32];
    float lsp_new[12];
    float code[40];
    float exc_mod[40];
    float freq_tmp[40];
    s32 t0 = 0, t0_frac = 0;
    s32 bfi = prm[0];
    s32 ftype = prm[1];
    s32 *p = prm + 2;
    s32 rate_mode, lp_mode = 0, vo = vo_in, lp_order = 10, i, subfr;
    float *synth = synth_buf + 0x41;
    float *exc = *(float **)(dec_core + 0x3a8);
    float *lsp_old = (float *)(dec_core + 0x3ac);
    float *mem_syn = (float *)(dec_core + 0x3d4);
    float *a_bwd_mem = (float *)(dec_core + 0x5f4);
    float *a_bwd_old = (float *)(dec_core + 0x564);
    u8 *cng_state = dec_core + 0x1244;

    if (bfi == 1) {
        ftype = *(s32 *)(dec_core + 0x460);
        if (ftype == 1) ftype = 0;
        prm[1] = ftype;
    }

    rate_mode = ftype - 2;
    *rate_out = ftype;

    if (rate_mode == 2) {
        if (bfi == 0) {
            lp_mode = *p;
        } else {
            lp_mode = *(s32 *)(dec_core + 0x5e8);
            *p = lp_mode;
        }
        p = prm + 3;
        if (*(s32 *)(dec_core + 0x5e4) != 0)
            vo = *(s32 *)(dec_core + 0x5e0);
    }

    if (bfi == 0) {
        *(u32 *)(dec_core + 0x710) = 0;
        *(float *)(dec_core + 0x70c) = R_F32(0x88340024);
    }

    if (rate_mode == 2) {
        s32 unstable = 0;
        voice_flt_85f7c(synth_buf, r_bwd, (float *)(dec_core + 0x46c));
        voice_flt_86088(r_bwd);
        voice_flt_86d7c(30, r_bwd, a_bwd, rc_bwd,
                        (float *)(dec_core + 0x680), (float *)(dec_core + 0x6fc));
        for (i = 0; i < 31; i++) {
            if (a_bwd[i] >= R_F32(0x88340004))
                unstable = 1;
        }
        if (unstable)
            g729_copy_words((const u32 *)a_bwd_old, (u32 *)a_bwd, 31);
        else
            g729_copy_words((const u32 *)a_bwd, (u32 *)a_bwd_old, 31);
        voice_flt_7d1d8(R_F32(0x8835a98c), a_bwd, 30, a_bwd);
    }

    g729_copy_words((const u32 *)(synth_buf + 0x50), (u32 *)synth_buf, 0x41);

    if (lp_mode == 1 && *(float *)(dec_core + 0x5ec) != 0.0f) {
        float w = *(float *)(dec_core + 0x5ec);
        float w1 = R_F32(0x88340024) - w;
        const float *a_prev = (const float *)(dec_core + 0x4e8);
        for (i = 0; i < 31; i++)
            a_bwd[i] = a_bwd[i] * w1 + w * a_prev[i];
    }

    if (bfi != 0 && *(s32 *)(dec_core + 0x5e4) == 0 && *(s32 *)(dec_core + 0x460) > 3)
        g729_copy_words((const u32 *)a_bwd, (u32 *)(dec_core + 0x4e8), 31);

    if (ftype < 2) {
        for (i = 0; i < 4; i++)
            g729_copy_words((const u32 *)(dec_core + 0x718 + i * 0x28), (u32 *)(freq_tmp + i * 10), 10);
        g729_dec_cng(*(float *)(dec_core + 0x464), *(s32 *)(dec_core + 0x460), p - 1,
                     exc, lsp_old, az_fwd, dec_core + 0x468, freq_tmp, cng_state);
        for (i = 0; i < 4; i++)
            g729_copy_words((const u32 *)(freq_tmp + i * 10), (u32 *)(dec_core + 0x718 + i * 0x28), 10);
        for (subfr = 0; subfr < 2; subfr++) {
            voice_flt_866ec(10, az_fwd + subfr * 11, exc + subfr * 40,
                            synth + subfr * 40, 40, mem_syn + 20, 0);
            g729_copy_words((const u32 *)(synth + subfr * 40 + 10), (u32 *)mem_syn, 30);
            t0_first[subfr] = *(s32 *)(dec_core + 0x458);
        }
        *(u32 *)(dec_core + 0x714) = 0;
        *(u32 *)(dec_core + 0x44c) = R_U32(0x8835a984);
        *(u32 *)(dec_core + 0x5f0) = R_U32(0x8835a988);
        *(u32 *)(dec_core + 0x674) = 0;
        g729_copy_words((const u32 *)(az_fwd + 11), (u32 *)a_bwd_mem, 11);
        g729_set_zero((u32 *)(a_bwd_mem + 11), 20);
    } else {
        float *az_cur;
        *(u16 *)(dec_core + 0x468) = 0x2b67;
        if (lp_mode == 0) {
            g729_dec_lsp((const u32 *)p, lsp_new, bfi,
                         (float *)(dec_core + 0x718),
                         (float *)(dec_core + 0x7bc),
                         (s32 *)(dec_core + 0x7b8), cng_state);
            p += 2;
            if (*(s32 *)(dec_core + 0x5e8) == 0) {
                g729_int_lpc_2sub(lsp_old, lsp_new, az_fwd);
            } else {
                g729_lsp_to_lpc(lsp_new, az_fwd);
                g729_copy_words((const u32 *)az_fwd, (u32 *)(az_fwd + 11), 11);
            }
            az_cur = az_fwd;
            g729_copy_words((const u32 *)lsp_new, (u32 *)lsp_old, 10);
            *(u32 *)(dec_core + 0x5f0) = R_U32(0x8835a988);
            g729_copy_words((const u32 *)(az_fwd + 11), (u32 *)a_bwd_mem, 11);
            g729_set_zero((u32 *)(a_bwd_mem + 11), 20);
            lp_order = 10;
        } else {
            voice_flt_85de0(az_bwd, a_bwd_mem, (float *)(dec_core + 0x5f0));
            g729_copy_words((const u32 *)a_bwd, (u32 *)a_bwd_mem, 31);
            az_cur = az_bwd;
            lp_order = 30;
        }

        for (subfr = 0; subfr < 2; subfr++) {
            s32 *p_next = p + 1;
            s32 bwd_30 = 0;
            float gp, gc, gp_eff, gc_eff;

            if (subfr == 0) {
                s32 parity_err = 0;
                if (rate_mode != 0) {
                    parity_err = *p_next++;
                }
                if (bfi + parity_err == 0) {
                    voice_fn_87dc8(*p, 20, 143, 0, &t0, &t0_frac, rate_mode);
                    *(s32 *)(dec_core + 0x458) = t0;
                    *(s32 *)(dec_core + 0x45c) = t0_frac;
                } else {
                    if (bfi == 0)
                        *(u32 *)(dec_core + 0x12b0) = 0x67;
                    t0 = *(s32 *)(dec_core + 0x458);
                    if (rate_mode == 2) {
                        t0_frac = *(s32 *)(dec_core + 0x45c);
                    } else {
                        t0_frac = 0;
                        *(s32 *)(dec_core + 0x458) = (t0 + 1 > 143) ? 143 : (t0 + 1);
                    }
                }
                t0_first[0] = t0;
            } else {
                if (bfi == 0) {
                    voice_fn_87dc8(*p, 20, 143, 40, &t0, &t0_frac, rate_mode);
                    *(s32 *)(dec_core + 0x458) = t0;
                    *(s32 *)(dec_core + 0x45c) = t0_frac;
                } else {
                    t0 = *(s32 *)(dec_core + 0x458);
                    if (rate_mode == 2) {
                        t0_frac = *(s32 *)(dec_core + 0x45c);
                    } else {
                        t0_frac = 0;
                        *(s32 *)(dec_core + 0x458) = (t0 + 1 > 143) ? 143 : (t0 + 1);
                    }
                }
                t0_first[1] = t0;
            }

            voice_flt_87764(exc + subfr * 40, t0, t0_frac, 40);
            if (rate_mode == 2) {
                voice_fn_801f4((s32 *)(dec_core + 0x458), (s32 *)(dec_core + 0x45c),
                               (s32 *)(dec_core + 0x670), (s32 *)(dec_core + 0x674),
                               (s32 *)(dec_core + 0x678), (s32 *)(dec_core + 0x67c));
            } else {
                s32 tmp_t0 = *(s32 *)(dec_core + 0x458);
                s32 tmp_fr = *(s32 *)(dec_core + 0x45c);
                voice_fn_801f4(&tmp_t0, &tmp_fr,
                               (s32 *)(dec_core + 0x670), (s32 *)(dec_core + 0x674),
                               (s32 *)(dec_core + 0x678), (s32 *)(dec_core + 0x67c));
            }

            if (bfi != 0) {
                s16 *seed = (s16 *)(dec_core + 0x46a);
                p_next[0] = g729_random_s16(seed);
                p_next[1] = g729_random_s16(seed);
                if (rate_mode == 2) {
                    p_next[2] = g729_random_s16(seed);
                    p_next[3] = g729_random_s16(seed);
                    p_next[4] = g729_random_s16(seed);
                }
            }

            if (rate_mode == 1) {
                voice_fn_879f8(p_next[1], p_next[0], code);
                p_next += 2;
                *(u32 *)(dec_core + 0x714) = 0;
            } else if (rate_mode == 0) {
                voice_flt_87c74(p_next[1], p_next[0], code);
                p_next += 2;
                *(u32 *)(dec_core + 0x714) = 0;
            } else if (rate_mode == 2) {
                if (lp_mode == 0) {
                    voice_fn_87d50(p_next, code);
                    *(u32 *)(dec_core + 0x714) = 0;
                } else {
                    voice_fn_87ad8(p_next, code);
                    *(s32 *)(dec_core + 0x714) += 1;
                    if (*(s32 *)(dec_core + 0x714) >= 30) {
                        *(s32 *)(dec_core + 0x714) = 30;
                        bwd_30 = 1;
                    }
                }
                p_next += 5;
            }

            if (t0 < 40) {
                float sharp = *(float *)(dec_core + 0x44c);
                for (i = t0; i < 40; i++)
                    code[i] += sharp * code[i - t0];
            }

            p = p_next + 1;
            if (rate_mode == 0) {
                g729_dec_gain_6k((u32)*p_next, code, 40, bfi,
                                 (float *)(dec_core + 0x454),
                                 (float *)(dec_core + 0x450), dec_core);
            } else {
                g729_dec_gain_e(*(float *)(dec_core + 0x704), *(float *)(dec_core + 0x708),
                                (u32)*p_next, code, 40, bfi,
                                (float *)(dec_core + 0x454), (float *)(dec_core + 0x450),
                                rate_mode, (float *)(dec_core + 0x70c),
                                *(s32 *)(dec_core + 0x710), bwd_30, dec_core);
            }

            gp = *(float *)(dec_core + 0x454);
            gc = *(float *)(dec_core + 0x450);
            *(float *)(dec_core + 0x704) = gp;
            *(float *)(dec_core + 0x708) = gc;
            *(float *)(dec_core + 0x44c) = gp;
            if (*(float *)(dec_core + 0x44c) > R_F32(0x8835a990))
                *(float *)(dec_core + 0x44c) = R_F32(0x8835a990);
            if (*(float *)(dec_core + 0x44c) < R_F32(0x8835a984))
                *(float *)(dec_core + 0x44c) = R_F32(0x8835a984);

            gp_eff = gp;
            gc_eff = gc;
            if (bfi != 0) {
                *(s32 *)(dec_core + 0x710) += 1;
                if (vo != 0) gc_eff = 0.0f;
                else         gp_eff = 0.0f;
            }

            for (i = 0; i < 40; i++)
                exc[subfr * 40 + i] = gp_eff * exc[subfr * 40 + i] + gc_eff * code[i];

            if (rate_mode == 0) {
                voice_flt_87310(gc, gp, exc + subfr * 40, exc_mod, code, cng_state);
                voice_flt_866ec(lp_order, az_cur, exc_mod, synth + subfr * 40,
                                40, mem_syn + (30 - lp_order), 0);
            } else {
                voice_flt_866ec(lp_order, az_cur, exc + subfr * 40, synth + subfr * 40,
                                40, mem_syn + (30 - lp_order), 0);
                voice_fn_87730(gp, gc, cng_state);
            }
            g729_copy_words((const u32 *)(synth + subfr * 40 + 10), (u32 *)mem_syn, 30);
            az_cur += lp_order + 1;
        }
    }

    if (bfi == 0) {
        float en = 0.0f;
        for (i = 0; i < 80; i++)
            en += exc[i] * exc[i];
        *(float *)(dec_core + 0x464) = en;
    }

    *(s32 *)(dec_core + 0x460) = ftype;
    if (voice_flt_85e90(synth, 80) >= R_F32(0x8835a994))
        voice_fn_85d60(bwd_flag, lp_mode, cng_state);

    g729_copy_words((const u32 *)(dec_core + 0x140), (u32 *)dec_core, 0x9a);

    if (lp_mode == 0) {
        g729_copy_words((const u32 *)az_fwd, (u32 *)az_out, 22);
        *lp_order_out = 10;
    } else {
        g729_copy_words((const u32 *)az_bwd, (u32 *)az_out, 62);
        *lp_order_out = 30;
    }

    *(s32 *)(dec_core + 0x5e4) = bfi;
    *(s32 *)(dec_core + 0x5e0) = vo;
    *(s32 *)(dec_core + 0x5e8) = lp_mode;
    if (bfi == 0) {
        if (lp_mode == 0) {
            *(u32 *)(dec_core + 0x5ec) = 0;
        } else {
            float step = (*bwd_flag == 1) ? R_F32(0x8835a998) : R_F32(0x8834001c);
            *(float *)(dec_core + 0x5ec) -= step;
            if (*(float *)(dec_core + 0x5ec) < 0.0f)
                *(u32 *)(dec_core + 0x5ec) = 0;
        }
    } else {
        *(float *)(dec_core + 0x5ec) = R_F32(0x88340024);
    }
}

/* @target 0x8837e8cc 0x1a4 g729_dec_gain_e */
void g729_dec_gain_e(float prev_gp, float prev_gc, u32 index, const float *code, s32 len,
                     s32 bfi, float *gain_pit, float *gain_code, s32 rate_mode,
                     float *bfi_damp, s32 bfi_cnt, s32 bwd_30, u8 *dec_core)
{
    const s32   *map1 = (const s32   *)0x883cd574;
    const s32   *map2 = (const s32   *)0x883cd594;
    const float *gbk1 = (const float *)0x883cd224;
    const float *gbk2 = (const float *)0x883cd264;
    float gcode0 = 0.0f;

    if (bfi == 0) {
        s32 i1 = map1[index >> 4];
        s32 i2 = map2[index & 0xfU];
        *gain_pit = gbk1[i1 * 2] + gbk2[i2 * 2];
        voice_flt_86a9c((float *)(dec_core + 0x7e4), code, len, &gcode0);
        *gain_code = (gbk1[i1 * 2 + 1] + gbk2[i2 * 2 + 1]) * gcode0;
        voice_flt_86be4(gbk1[i1 * 2 + 1] + gbk2[i2 * 2 + 1], (float *)(dec_core + 0x7e4));
        return;
    }

    if (rate_mode == 2) {
        if (bfi_cnt < 2) {
            *gain_pit  = (bwd_30 == 0) ? R_F32(0x8835a99c) : R_F32(0x88340024);
            *gain_code = prev_gc;
        } else {
            *gain_pit  = prev_gp * (*bfi_damp);
            *gain_code = prev_gc * (*bfi_damp);
            if (bwd_30 == 0)
                *bfi_damp *= R_F32(0x8835a98c);
            else if (bfi_cnt >= 11)
                *bfi_damp *= R_F32(0x8835a9a0);
        }
    } else {
        float lim = R_F32(0x88340060);
        *gain_pit *= lim;
        if (*gain_pit > lim) *gain_pit = lim;
        *gain_code *= R_F32(0x8835a98c);
    }
    voice_flt_86b70((float *)(dec_core + 0x7e4));
}

/* @target 0x8837ea70 0x134 g729_dec_gain_6k */
void g729_dec_gain_6k(u32 index, const float *code, s32 len, s32 bfi,
                      float *gain_pit, float *gain_code, u8 *dec_core)
{
    const s32   *map1 = (const s32   *)0x883cde4c;
    const s32   *map2 = (const s32   *)0x883cde8c;
    const float *gbk1 = (const float *)0x883cdd8c;
    const float *gbk2 = (const float *)0x883cddcc;
    float gcode0 = 0.0f;

    if (bfi == 0) {
        s32 i1 = map1[index >> 3];
        s32 i2 = map2[index & 7U];
        float g_fac;
        *gain_pit = gbk1[i1 * 2] + gbk2[i2 * 2];
        voice_flt_86a9c((float *)(dec_core + 0x7e4), code, len, &gcode0);
        g_fac = gbk1[i1 * 2 + 1] + gbk2[i2 * 2 + 1];
        *gain_code = g_fac * gcode0;
        if (g_fac < R_F32(0x8835a984))
            g_fac = R_F32(0x8835a984);
        voice_flt_86be4(g_fac, (float *)(dec_core + 0x7e4));
    } else {
        float lim = R_F32(0x88340060);
        *gain_pit *= lim;
        if (*gain_pit > lim) *gain_pit = lim;
        *gain_code *= R_F32(0x8835a98c);
        voice_flt_86b70((float *)(dec_core + 0x7e4));
    }
}

/* @target 0x8837eba4 0x84 g729_lsp_decw_reset */
void g729_lsp_decw_reset(float *freq_prev, float *prev_lsp, s32 *prev_ma)
{
    const u32 *init_lsf = (const u32 *)0x883cdeac;
    s32 i;
    for (i = 0; i < 4; i++)
        g729_copy_words(init_lsf, (u32 *)(freq_prev + i * 10), 10);
    *prev_ma = 0;
    g729_copy_words(init_lsf, (u32 *)prev_lsp, 10);
}

/* @target 0x8837ec28 0x48 g729_dec_lsp */
void g729_dec_lsp(const u32 *prm, float *lsp_new, s32 bfi, float *freq_prev,
                  float *prev_lsp, s32 *prev_ma, u8 *err_ctx)
{
    s32 i;
    g729_lsp_iqua_cs(prm, lsp_new, bfi, freq_prev, prev_lsp, prev_ma, err_ctx);
    for (i = 0; i < 10; i++)
        lsp_new[i] = jpeg_csc_flt_1de30(lsp_new[i]);
}

/* @target 0x8837ec70 0x138 g729_lsp_iqua_cs */
void g729_lsp_iqua_cs(const u32 *prm, float *lsf_q, s32 bfi, float *freq_prev,
                      float *prev_lsp, s32 *prev_ma, u8 *err_ctx)
{
    float lsf_ele[12];
    if (bfi == 0) {
        s32 mode = (s32)((prm[0] >> 7) & 1U);
        const float *fg     = (const float *)(0x883cce04 + mode * 0xa0);
        const float *fg_sum = (const float *)(0x883cd084 + mode * 0x28);
        g729_lsp_get_quant((const float *)0x883cb504, (const float *)0x883cc904,
                           (s32)(prm[0] & 0x7fU), (s32)((prm[1] & 0x3ffU) >> 5),
                           (s32)(prm[1] & 0x1fU), fg, freq_prev, lsf_q,
                           fg_sum, lsf_ele, err_ctx);
        g729_copy_words((const u32 *)lsf_q, (u32 *)prev_lsp, 10);
        *prev_ma = mode;
    } else {
        s32 mode = *prev_ma;
        g729_copy_words((const u32 *)prev_lsp, (u32 *)lsf_q, 10);
        g729_lsp_prev_extract(prev_lsp, lsf_ele,
                              (const float *)(0x883cce04 + mode * 0xa0),
                              freq_prev,
                              (const float *)(0x883cd0d4 + mode * 0x28));
    }
    voice_fn_7d78c(lsf_ele, freq_prev);
}

/* @target 0x8837eda8 0x94 g729_post_process_hpf */
void g729_post_process_hpf(float *sig, s32 len, u8 *dec_core)
{
    float x1 = *(float *)(dec_core + 0x7f4);
    float x2 = *(float *)(dec_core + 0x7f8);
    float y1 = *(float *)(dec_core + 0x7fc);
    float y2 = *(float *)(dec_core + 0x800);
    s32 i;

    for (i = 0; i < len; i++) {
        float x0 = sig[i];
        float y0 = y1 * R_F32(0x883cd628) + y2 * R_F32(0x883cd62c) +
                   x0 * R_F32(0x883cd618) + x1 * R_F32(0x883cd61c) + x2 * R_F32(0x883cd620);
        sig[i] = y0;
        x2 = x1; x1 = x0;
        y2 = y1; y1 = y0;
    }
    *(float *)(dec_core + 0x7f4) = x1;
    *(float *)(dec_core + 0x7f8) = x2;
    *(float *)(dec_core + 0x7fc) = y1;
    *(float *)(dec_core + 0x800) = y2;
}

/* @target 0x8837ee3c 0x14 g729_init_post_process */
void g729_init_post_process(u8 *dec_core)
{
    *(u32 *)(dec_core + 0x7f4) = 0;
    *(u32 *)(dec_core + 0x7f8) = 0;
    *(u32 *)(dec_core + 0x7fc) = 0;
    *(u32 *)(dec_core + 0x800) = 0;
}

/* @target 0x8837ee50 0x264 g729_post_filter_a */
void g729_post_filter_a(float *synth, const float *az_buf, const s32 *t0_first, u8 *dec_core)
{
    float res_ltp[40];
    float pst_out[80];
    float ap_num[12], ap_den[12];
    float h[24];
    float mem_zero[12];
    float *res2 = *(float **)(dec_core + 0xf5c);
    s32 subfr, i;

    for (subfr = 0; subfr < 2; subfr++) {
        const float *az = az_buf + subfr * 11;
        s32 t0 = t0_first[subfr];
        s32 t_min = t0 - 3, t_max = t0 + 3;
        float e0 = 0.0f, e1 = 0.0f, mu;

        if (t_max > 143) { t_max = 143; t_min = 137; }
        voice_flt_7d1d8(R_F32(0x8835a904), az, 10, ap_num);
        voice_flt_7d1d8(R_F32(0x88340054), az, 10, ap_den);
        voice_flt_86874(10, ap_num, synth + subfr * 40, res2, 40);
        g729_post_pit_a(res2, t_min, t_max, 40, res_ltp);

        g729_copy_words((const u32 *)ap_num, (u32 *)h, 11);
        g729_set_zero((u32 *)mem_zero, 11);
        voice_flt_866ec(10, ap_den, h, h, 22, mem_zero, 0);

        for (i = 0; i < 22; i++) e0 += h[i] * h[i];
        for (i = 0; i < 21; i++) e1 += h[i] * h[i + 1];
        mu = (e1 <= 0.0f) ? 0.0f : (e1 * R_F32(0x8835a9a4) / e0);

        g729_post_tilt_a(mu, res_ltp, 40, (float *)(dec_core + 0xf88));
        voice_flt_866ec(10, ap_den, res_ltp, pst_out + subfr * 40, 40,
                        (float *)(dec_core + 0xf60), 1);
        g729_post_agc_a(synth + subfr * 40, pst_out + subfr * 40, 40,
                        (float *)(dec_core + 0xf8c));
        g729_copy_words((const u32 *)(res2 - 103), (u32 *)(res2 - 143), 143);
    }

    g729_copy_words((const u32 *)(synth + 70), (u32 *)(synth - 10), 10);
    g729_copy_words((const u32 *)pst_out, (u32 *)synth, 80);
}

/* @target 0x8837f0b4 0x1cc g729_post_pit_a */
void g729_post_pit_a(const float *res, s32 t_min, s32 t_max, s32 len, float *out)
{
    s32 t, i, best_t = t_max;
    float max_corr = R_F32(0x8835a9a8);
    float e_del = R_F32(0x8834001c);
    float e_cur = R_F32(0x8834001c);

    for (t = t_min; t <= t_max; t++) {
        float corr = 0.0f;
        for (i = 0; i < len; i++)
            corr += res[i] * res[i - t];
        if (corr > max_corr) {
            max_corr = corr;
            best_t = t;
        }
    }

    for (i = 0; i < len; i++) {
        e_del += res[i - best_t] * res[i - best_t];
        e_cur += res[i] * res[i];
    }
    if (max_corr < 0.0f) max_corr = 0.0f;

    if (max_corr * max_corr < e_del * e_cur * R_F32(0x8834001c)) {
        for (i = 0; i < len; i++) out[i] = res[i];
    } else {
        float g0, g1;
        if (e_del < max_corr) {
            g0 = R_F32(0x8835a9ac);
            g1 = R_F32(0x8835a9b0);
        } else {
            g1 = (R_F32(0x88340024) / (max_corr * R_F32(0x8834001c) + e_del)) *
                 max_corr * R_F32(0x8834001c);
            g0 = R_F32(0x88340024) - g1;
        }
        for (i = 0; i < len; i++)
            out[i] = g0 * res[i] + g1 * res[i - best_t];
    }
}

/* @target 0x8837f280 0x60 g729_post_tilt_a */
void g729_post_tilt_a(float mu, float *sig, s32 len, float *mem)
{
    float last = sig[len - 1];
    s32 i;
    for (i = len - 1; i > 0; i--)
        sig[i] -= mu * sig[i - 1];
    sig[0] -= mu * (*mem);
    *mem = last;
}

/* @target 0x8837f2e0 0x114 g729_post_agc_a */
void g729_post_agc_a(const float *sig_in, float *sig_out, s32 len, float *gain_prec)
{
    float e_out = 0.0f, e_in = 0.0f, g0 = 0.0f, gain;
    s32 i;

    for (i = 0; i < len; i++) e_out += sig_out[i] * sig_out[i];
    if (e_out == 0.0f) {
        *gain_prec = 0.0f;
        return;
    }
    for (i = 0; i < len; i++) e_in += sig_in[i] * sig_in[i];
    if (e_in != 0.0f)
        g0 = jpeg_csc_flt_1f64c(e_in / e_out) * R_F32(0x8835a9b4);

    gain = *gain_prec;
    for (i = 0; i < len; i++) {
        gain = gain * R_F32(0x88340060) + g0;
        sig_out[i] *= gain;
    }
    *gain_prec = gain;
}

/* @target 0x8837f3f4 0x58 g729_init_post_filter_a */
void g729_init_post_filter_a(u8 *dec_core)
{
    *(u32 *)(dec_core + 0xf5c) = (u32)(dec_core + 0xebc);
    g729_set_zero((u32 *)(dec_core + 0xf60), 10);
    g729_set_zero((u32 *)(dec_core + 0xc80), 0xb7);
    *(u32 *)(dec_core + 0xf8c) = R_U32(0x88340024);
}

/* @target 0x8837f44c 0xa8 g729_init_post_filter_e */
void g729_init_post_filter_e(u8 *dec_core)
{
    g729_set_zero((u32 *)(dec_core + 0x974), 0x98);
    *(u32 *)(dec_core + 0xc74) = (u32)(dec_core + 0xbd4);
    g729_set_zero((u32 *)(dec_core + 0x884), 0x1e);
    *(u32 *)(dec_core + 0xc78) = (u32)(dec_core + 0x8f8);
    *(u32 *)(dec_core + 0x880) = 0;
    g729_set_zero((u32 *)(dec_core + 0x8fc), 0x1e);
    *(u32 *)(dec_core + 0xc7c) = R_U32(0x88340024);
    *(u32 *)(dec_core + 0x1228) = 60;
    *(u32 *)(dec_core + 0x122c) = R_U32(0x88340054);
    *(u32 *)(dec_core + 0x1230) = R_U32(0x8834006c);
    *(u32 *)(dec_core + 0x1234) = R_U32(0x88340028);
}

/* @target 0x8837f4f4 0x1d0 g729_post_filter_e */
void g729_post_filter_e(float gamma_d, float gamma_n, float gamma_p, s32 t0,
                        const float *synth_sub, const float *az, float *out_sub,
                        s32 *vo_out, u32 h_len, s32 m, s32 rate_ftype, u8 *dec_core)
{
    float ap_den[32];
    float sig_ltp[42];
    float parcor1 = 0.0f;
    float *ap_num = (float *)(dec_core + 0x804);
    float *res2 = *(float **)(dec_core + 0xc74);

    voice_flt_7d1d8(gamma_d, az, m, ap_den);
    voice_flt_7d1d8(gamma_n, az, m, ap_num);
    g729_set_zero((u32 *)(ap_num + m + 1), 30 - m);
    voice_flt_86874(m, ap_num, synth_sub, res2, 40);

    if (rate_ftype < 2) {
        *vo_out = 0;
        g729_copy_words((const u32 *)res2, (u32 *)(sig_ltp + 1), 40);
    } else {
        g729_post_ltp_e(gamma_p, t0, res2, sig_ltp + 1, vo_out);
    }

    sig_ltp[0] = **(float **)(dec_core + 0xc78);
    g729_calc_st_filt(ap_num, ap_den, &parcor1, sig_ltp + 1, h_len, m, dec_core);
    voice_flt_866ec(m, ap_den, sig_ltp + 1, sig_ltp + 1, 40,
                    (float *)(dec_core + 0x884) + (30 - m), 0);
    g729_copy_words((const u32 *)(sig_ltp + 11), (u32 *)(dec_core + 0x884), 30);
    g729_filt_mu(parcor1, sig_ltp, out_sub);
    voice_flt_800ec(synth_sub, out_sub, (float *)(dec_core + 0xc7c));
    g729_copy_words((const u32 *)(dec_core + 0xa14), (u32 *)(dec_core + 0x974), 0x98);
}

/* @target 0x8837f6c4 0x178 g729_post_ltp_e */
void g729_post_ltp_e(float gamma_p, s32 t0, const float *res, float *out, s32 *vo_out)
{
    float y_up[287];
    s32 t0_best = 0, frac = 0, off = 0;
    float num = 0.0f, den = 0.0f, num_l = 0.0f, den_l = 0.0f, g0;
    const float *sig_ltp;

    g729_search_del(t0, res, &t0_best, &frac, &num, &den, y_up, &off);
    *vo_out = t0_best;
    if (num == 0.0f) {
        g729_copy_words((const u32 *)res, (u32 *)out, 40);
        return;
    }

    sig_ltp = res - t0_best;
    if (frac != 0) {
        g729_interp_8(res, t0_best, frac, out, &num_l, &den_l);
        if (g729_select_best_frac(num, den, num_l, den_l) == 1) {
            sig_ltp = y_up + (frac - 1) * 41 + off;
        } else {
            num = num_l;
            den = den_l;
            sig_ltp = out;
        }
    }

    if (den <= num) {
        g0 = (gamma_p == R_F32(0x8834001c))
             ? R_F32(0x8835a9ac)
             : (R_F32(0x88340024) / (gamma_p + R_F32(0x88340024)));
    } else {
        g0 = den / (den + gamma_p * num);
    }
    g729_filt_plt(g0, res, sig_ltp, out);
}

/* @target 0x8837f83c 0x4d0 g729_search_del */
void g729_search_del(s32 t0, const float *res, s32 *t0_out, s32 *frac_out,
                     float *num_out, float *den_out, float *y_up, s32 *off_out)
{
    const float *tab_hup_s = (const float *)0x883cd2e4;
    float e_lo[8], e_hi[8];
    float e0 = 0.0f, max_c = R_F32(0x8835a9b8), e_del = 0.0f, e_max;
    s32 i, j, k, best_off = 0, best_t, best_f = 0, best_s = 1;
    float best_num, best_den, best_num2;

    for (i = 0; i < 40; i++) e0 += res[i] * res[i];
    if (e0 < R_F32(0x8835a998)) goto zero_out;

    for (i = 0; i < 3; i++) {
        float c = 0.0f;
        const float *p = res - (t0 - 1 + i);
        for (j = 0; j < 40; j++) c += res[j] * p[j];
        if (c > max_c) { max_c = c; best_off = i; }
    }
    if (max_c <= 0.0f) goto zero_out;

    best_t = t0 - 1 + best_off;
    for (i = 0; i < 40; i++) {
        float v = res[i - best_t];
        e_del += v * v;
    }
    if (e_del < R_F32(0x8835a998)) goto zero_out;

    e_max = e_del;
    for (k = 0; k < 7; k++) {
        float *yp = y_up + k * 41;
        const float *filt = tab_hup_s + k * 4;
        float e_mid = 0.0f, ea, eb;
        for (i = 0; i < 41; i++) {
            const float *rp = res + (1 - best_t) + i;
            float acc = 0.0f;
            for (j = 0; j < 4; j++)
                acc += filt[j] * rp[-j];
            yp[i] = acc;
        }
        for (i = 1; i < 40; i++) e_mid += yp[i] * yp[i];
        ea = e_mid + yp[0] * yp[0];
        eb = e_mid + yp[40] * yp[40];
        e_lo[k] = ea;
        e_hi[k] = eb;
        if (jpeg_csc_helper_1def8(yp[0]) > jpeg_csc_helper_1def8(yp[40])) {
            if (ea > e_max) e_max = ea;
        } else {
            if (eb > e_max) e_max = eb;
        }
    }
    if (e_max < R_F32(0x8835a998)) goto zero_out;

    best_num  = max_c;
    best_num2 = max_c * max_c;
    best_den  = e_del;
    for (k = 0; k < 7; k++) {
        const float *yp = y_up + k * 41;
        float c0 = 0.0f, c1 = 0.0f;
        for (i = 0; i < 40; i++) c0 += res[i] * yp[i];
        if (c0 < 0.0f) c0 = 0.0f;
        if (best_num2 * e_lo[k] < c0 * c0 * best_den) {
            best_s = 0; best_f = k + 1; best_num = c0; best_num2 = c0 * c0; best_den = e_lo[k];
        }
        for (i = 0; i < 40; i++) c1 += res[i] * yp[i + 1];
        if (c1 < 0.0f) c1 = 0.0f;
        if (best_num2 * e_hi[k] < c1 * c1 * best_den) {
            best_s = 1; best_f = k + 1; best_num = c1; best_num2 = c1 * c1; best_den = e_hi[k];
        }
    }

    if (best_num != 0.0f && best_den > R_F32(0x8835a998) &&
        best_num2 >= best_den * e0 * R_F32(0x8834001c)) {
        *num_out  = best_num;
        *t0_out   = best_t - best_s + 1;
        *den_out  = best_den;
        *off_out  = best_s;
        *frac_out = best_f;
        return;
    }

zero_out:
    *num_out  = 0.0f;
    *t0_out   = 0;
    *den_out  = R_F32(0x88340024);
    *frac_out = 0;
}

/* @target 0x8837fd0c 0x50 g729_filt_plt */
void g729_filt_plt(float g0, const float *sig_in, const float *sig_ltp, float *sig_out)
{
    float g1 = R_F32(0x88340024) - g0;
    s32 i;
    for (i = 0; i < 40; i++)
        sig_out[i] = g0 * sig_in[i] + g1 * sig_ltp[i];
}

/* @target 0x8837fd5c 0xe4 g729_interp_8 */
void g729_interp_8(const float *res, s32 t0, s32 frac, float *out, float *num, float *den)
{
    const float *filt = (const float *)(0x883cd314 + frac * 0x40);
    float c = 0.0f, e = 0.0f;
    s32 i, j;

    for (i = 0; i < 40; i++) {
        const float *rp = res - t0 + 8 + i;
        float acc = 0.0f;
        for (j = 0; j < 16; j++)
            acc += filt[j] * rp[-j];
        out[i] = acc;
    }
    for (i = 0; i < 40; i++) c += out[i] * res[i];
    *num = (c < 0.0f) ? 0.0f : c;
    for (i = 0; i < 40; i++) e += out[i] * out[i];
    *den = e;
}

/* @target 0x8837fe40 0x40 g729_select_best_frac */
s32 g729_select_best_frac(float num1, float den1, float num2, float den2)
{
    if (den2 != 0.0f && num2 * num2 * den1 > num1 * num1 * den2)
        return 2;
    return 1;
}

/* @target 0x8837fe80 0xe8 g729_calc_st_filt */
void g729_calc_st_filt(const float *ap_num, const float *ap_den, float *parcor1,
                       float *sig, u32 h_len, s32 m, u8 *dec_core)
{
    float h[32];
    float gain = 0.0f;
    u32 i;

    voice_flt_866ec(m, ap_den, ap_num, h, (s32)h_len, (float *)(dec_core + 0x8fc), 0);
    g729_calc_rc0_h(h, parcor1, h_len);
    for (i = 0; i < h_len; i++)
        gain += jpeg_csc_helper_1def8(h[i]);
    if (gain > R_F32(0x88340024)) {
        float inv = R_F32(0x88340024) / gain;
        for (i = 0; i < 40U; i++)
            sig[i] *= inv;
    }
}

/* @target 0x8837ff68 0xe0 g729_calc_rc0_h */
void g729_calc_rc0_h(const float *h, float *rc0, u32 len)
{
    float e0 = 0.0f, e1 = 0.0f;
    u32 i;

    for (i = 0; i < len; i++) e0 += h[i] * h[i];
    for (i = 0; i + 1U < len; i++) e1 += h[i] * h[i + 1];

    if (e0 == 0.0f) {
        *rc0 = 0.0f;
    } else if (jpeg_csc_helper_1def8(e1) <= e0) {
        *rc0 = -e1 / e0;
    } else {
        *rc0 = 0.0f;
    }
}

/* @target 0x88380048 0xa4 g729_filt_mu */
void g729_filt_mu(float rc0, const float *sig_in, float *sig_out)
{
    float k = (rc0 > 0.0f) ? R_F32(0x8835a984) : R_F32(0x88340060);
    float mu = rc0 * k;
    float gain = R_F32(0x88340024) / (R_F32(0x88340024) - jpeg_csc_helper_1def8(mu));
    s32 i;

    for (i = 0; i < 40; i++)
        sig_out[i] = gain * (mu * sig_in[i] + sig_in[i + 1]);
}
