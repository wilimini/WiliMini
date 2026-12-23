/*
 * G.729 / G.729D / G.729E LPC analysis (autocorr, Levinson-Durbin, az_lsp),
 * phase dispersion, adaptive codebook interpolation, taming, and ACELP
 * algebraic codebook decoders & encoders (6.4k, 8k, 11.8k fwd/bwd).
 * Covers 0x88386c38 .. 0x8838af4c (27 functions).
 */
#include "me_types.h"

extern float jpeg_csc_helper_1def8(float x);
extern float jpeg_csc_flt_1f64c(float x);

/* Sibling functions in 15_voice & 16_cache_kl4e */
extern void g729_copy_words(const u32 *src, u32 *dst, s32 n);
extern void g729_cor_h_x(const float *h, const float *x, float *dn);
extern void me_tail_flt_8b344(const s32 *pos, const float *sign, s32 npulses,
                              const float *h, float *code, float *y, u32 *idx_out);
extern s32  me_tail_dispatch_8b4e8(u32 p1, u32 p2, u32 p3);

#define R_F32(addr) (*(const float *)(addr))
#define R_U32(addr) (*(const u32 *)(addr))
#define R_S32(addr) (*(const s32 *)(addr))

/* Forward declarations */
float g729_chebps(float x, const float *f, s32 n);
void  g729_dec_acelp_track(u32 index, s32 track, u32 npulses, float *code);
void  g729_cor_h(const float *h, float *rr, s32 mode8k);
s32   g729_d4i40_17(float *dn, float *rr, const float *h, float *cod, float *y, u32 *sign_out);
void  g729_acelp_e_cor_track(const float *h, const float *y, s32 track,
                             const float *sign, const float *rr_diag, float *cor_out);
void  g729_acelp_e_search_2p(s32 trk0, s32 trk1, float *p_num, float *p_den,
                             s32 *pos0, s32 *pos1, const float *dn,
                             const float *c0, const float *c1, const float *rr_cross);
void  g729_acelp_e_sign_sel(const float *res2, float *dn, float *sign, float *nsign,
                            s32 *best_pos, float *best_val);
void  g729_acelp_e_cor_h(const float *sign, const float *nsign, const float *h,
                         float *neg_h, float *rr_diag, float *rr_cross);

/* @target 0x88386c38 0x144 g729_autocorr */
void g729_autocorr(const float *x, u32 m, float *r)
{
    const float *win = (const float *)0x883cb050;
    float y[240];
    u32 i, j;

    for (i = 0; i < 240U; i++)
        y[i] = x[i] * win[i];

    for (i = 0; i <= m; i++) {
        float acc = 0.0f;
        for (j = 0; j < 240U - i; j++)
            acc += y[j] * y[j + i];
        r[i] = acc;
    }
    if (r[0] < R_F32(0x88340024))
        r[0] = R_F32(0x88340024);
}

/* @target 0x88386d7c 0x284 g729_levinson */
float g729_levinson(s32 m, float *r, float *a, float *rc, float *a_old, float *rc_old)
{
    s32 i, j;
    float err;

    if (r[0] < r[1]) r[1] = r[0];
    rc[0] = -r[1] / r[0];
    a[0]  = R_F32(0x88340024);
    a[1]  = rc[0];
    err   = r[0] + r[1] * rc[0];

    for (i = 2; i <= m; i++) {
        float s = 0.0f, k;
        for (j = 0; j < i; j++)
            s += r[i - j] * a[j];
        k = (err == 0.0f) ? R_F32(0x88340024) : (-s / err);
        rc[i - 1] = k;
        if (jpeg_csc_helper_1def8(k) > R_F32(0x8835aaf4)) {
            for (j = 0; j <= m; j++) a[j] = a_old[j];
            rc[0] = rc_old[0];
            rc[1] = rc_old[1];
            return R_F32(0x8835aaf8);
        }
        for (j = 1; j <= i / 2; j++) {
            float a1 = a[j];
            float a2 = a[i - j];
            a[j]     = a1 + k * a2;
            a[i - j] = a2 + k * a1;
        }
        a[i] = k;
        err += k * s;
        if (err <= 0.0f) err = R_F32(0x8835aaf8);
    }

    g729_copy_words((const u32 *)a, (u32 *)a_old, m + 1);
    rc_old[0] = rc[0];
    rc_old[1] = rc[1];
    return err;
}

/* @target 0x88387000 0x25c g729_az_lsp */
void g729_az_lsp(const float *a, float *lsp, const float *old_lsp)
{
    const float *grid = (const float *)0x883cb410;
    float f1[6], f2[6];
    float *coef;
    float xlow, ylow;
    s32 i, nf = 0, ip = 0;

    f1[0] = R_F32(0x88340024);
    f2[0] = R_F32(0x88340024);
    for (i = 1; i <= 5; i++) {
        f1[i] = (a[i] + a[11 - i]) - f1[i - 1];
        f2[i] = (a[i] - a[11 - i]) + f2[i - 1];
    }

    coef = f1;
    xlow = grid[0];
    ylow = g729_chebps(xlow, coef, 5);
    i = 1;

    while (nf < 10 && i < 60) {
        float xhigh = grid[i];
        float yhigh = g729_chebps(xhigh, coef, 5);
        if (yhigh * ylow <= 0.0f) {
            s32 k;
            float xmid, ymid = ylow;
            i--;
            for (k = 0; k < 4; k++) {
                xmid = (xhigh + xlow) * R_F32(0x8834001c);
                ymid = g729_chebps(xmid, coef, 5);
                if (yhigh * ymid <= 0.0f) {
                    xlow = xmid;
                    ylow = ymid;
                } else {
                    xhigh = xmid;
                    yhigh = ymid;
                }
            }
            xhigh = xhigh - (yhigh * (xlow - xhigh)) / (ylow - yhigh);
            lsp[nf++] = xhigh;
            ip = 1 - ip;
            coef = (ip == 0) ? f1 : f2;
            yhigh = g729_chebps(xhigh, coef, 5);
        }
        if (nf >= 10 || i >= 60) break;
        i++;
        xlow = xhigh;
        ylow = yhigh;
    }

    if (nf < 10) {
        for (i = 0; i < 10; i++)
            lsp[i] = old_lsp[i];
    }
}

/* @target 0x8838725c 0x74 g729_chebps */
float g729_chebps(float x, const float *f, s32 n)
{
    float b2 = R_F32(0x88340024);
    float b1 = 2.0f * x + f[1];
    float b0;
    s32 i;

    for (i = 2; i < n; i++) {
        b0 = 2.0f * x * b1 - b2 + f[i];
        b2 = b1;
        b1 = b0;
    }
    return (x * b1 - b2) + f[n] * R_F32(0x8834001c);
}

/* @target 0x883872d0 0x40 g729_lag_window */
void g729_lag_window(s32 m, float *r)
{
    const float *lw = (const float *)0x883cded0;
    s32 i;
    for (i = 1; i <= m; i++)
        r[i] *= lw[i];
}

/* @target 0x88387310 0x420 g729_ph_disp */
void g729_ph_disp(float gain_code, float gain_pit, const float *in_exc,
                  float *out_exc, float *code, u8 *state)
{
    float exc_ltp[40], inno[40];
    s32 pos[40];
    s32 npos = 0, i, j, k, mode, onset, n_low = 0;
    float *prev_gp = (float *)(state + 0x3c);

    for (i = 0; i < 40; i++) {
        inno[i]    = code[i];
        exc_ltp[i] = in_exc[i] - gain_code * code[i];
        code[i]    = 0.0f;
    }
    for (i = 0; i < 40; i++) {
        if (inno[i] != 0.0f)
            pos[npos++] = i;
    }

    if (gain_pit <= R_F32(0x88340058))      mode = 0;
    else if (gain_pit < R_F32(0x88340060))  mode = 1;
    else                                    mode = 2;

    for (i = 5; i > 0; i--)
        prev_gp[i] = prev_gp[i - 1];
    prev_gp[0] = gain_pit;

    if (gain_code > *(float *)(state + 0x54) * 2.0f) {
        onset = 2;
        *(s32 *)(state + 0x58) = 2;
    } else {
        onset = *(s32 *)(state + 0x58);
        if (onset != 0) {
            onset--;
            *(s32 *)(state + 0x58) = onset;
        }
    }

    for (i = 0; i < 6; i++) {
        if (prev_gp[i] < R_F32(0x88340058))
            n_low++;
    }
    if (n_low > 2 && onset == 0)
        mode = 0;
    if (mode - *(s32 *)(state + 0x38) >= 2 && onset == 0)
        mode--;
    if (onset != 0 && mode < 2)
        mode++;

    *(float *)(state + 0x54) = gain_code;
    *(s32 *)(state + 0x38)   = mode;

    {
        const float *ir = (mode == 0) ? (const float *)0x883cdbac
                        : (mode == 1) ? (const float *)0x883cdc4c
                                      : (const float *)0x883cdcec;
        for (k = 0; k < npos; k++) {
            s32 p = pos[k];
            float v = inno[p];
            for (j = p; j < 40; j++)
                code[j] += v * ir[j - p];
            for (j = 0; j < p; j++)
                code[j] += v * ir[40 - p + j];
        }
    }

    for (i = 0; i < 40; i++)
        out_exc[i] = exc_ltp[i] + gain_code * code[i];
}

/* @target 0x88387730 0x34 g729_ph_disp_update */
void g729_ph_disp_update(float gain_pit, float gain_code, u8 *state)
{
    float *prev_gp = (float *)(state + 0x3c);
    s32 i;
    for (i = 5; i > 0; i--)
        prev_gp[i] = prev_gp[i - 1];
    prev_gp[0] = gain_pit;
    *(s32 *)(state + 0x38)   = 2;
    *(float *)(state + 0x54) = gain_code;
    *(s32 *)(state + 0x58)   = 0;
}

/* @target 0x88387764 0xc4 g729_pred_lt_3 */
void g729_pred_lt_3(float *exc, s32 t0, s32 frac, s32 len)
{
    const float *inter3l = (const float *)0x883cd158;
    float *x0 = exc - t0;
    s32 i, j;

    frac = -frac;
    if (frac < 0) {
        frac += 3;
        x0--;
    }

    for (i = 0; i < len; i++) {
        float s = 0.0f;
        const float *x1 = x0 + i;
        const float *x2 = x1 + 1;
        for (j = 0; j < 10; j++)
            s += x1[-j] * inter3l[j * 3 + frac] + x2[j] * inter3l[j * 3 + (3 - frac)];
        exc[i] = s;
    }
}

/* @target 0x88387828 0xb0 g729_test_err */
s32 g729_test_err(s32 t0, s32 t0_frac, u8 *state)
{
    const float *exc_err = (const float *)(state + 0x5c);
    s32 t1 = t0 + (t0_frac > 0 ? 1 : 0);
    s32 z1 = t1 - 50;
    s32 i1, i2, i;
    float max_e = R_F32(0x8835aa80);

    if (z1 < 0) z1 = 0;
    i1 = (s32)((float)z1 * R_F32(0x8835ab04));
    i2 = (s32)((float)(t1 + 8) * R_F32(0x8835ab04));
    for (i = i2; i >= i1; i--) {
        if (exc_err[i] > max_e)
            max_e = exc_err[i];
    }
    return (max_e > R_F32(0x8835ab08)) ? 1 : 0;
}

/* @target 0x883878d8 0xf8 g729_update_exc_err */
void g729_update_exc_err(float gain_pit, s32 t0, u8 *state)
{
    float *exc_err = (float *)(state + 0x5c);
    float worst = R_F32(0x8835aa80);
    s32 i;

    if (t0 < 40) {
        float e = gain_pit * exc_err[0] + R_F32(0x88340024);
        if (e > worst) worst = e;
        e = gain_pit * e + R_F32(0x88340024);
        if (e > worst) worst = e;
    } else {
        s32 i1 = (s32)((float)(t0 - 40) * R_F32(0x8835ab04));
        s32 i2 = (s32)((float)(t0 - 1)  * R_F32(0x8835ab04));
        for (i = i1; i <= i2; i++) {
            float e = gain_pit * exc_err[i] + R_F32(0x88340024);
            if (e > worst) worst = e;
        }
    }

    for (i = 3; i > 0; i--)
        exc_err[i] = exc_err[i - 1];
    exc_err[0] = worst;
}

/* @target 0x883879d0 0x28 g729_init_exc_err */
void g729_init_exc_err(u8 *state)
{
    u32 one = R_U32(0x88340024);
    u32 *exc_err = (u32 *)(state + 0x5c);
    s32 i;
    for (i = 0; i < 4; i++)
        exc_err[i] = one;
}

/* @target 0x883879f8 0xe0 g729_decod_acecp_8k */
void g729_decod_acecp_8k(u32 sign, u32 index, float *code)
{
    s32 pos[4];
    s32 i;

    pos[0] = (s32)(index & 7U) * 5;
    pos[1] = (s32)((index >> 3) & 7U) * 5 + 1;
    pos[2] = (s32)((index >> 6) & 7U) * 5 + 2;
    pos[3] = (s32)(((index >> 9) & 0xfU) >> 1) * 5 + (s32)((index >> 9) & 1U) + 3;

    for (i = 0; i < 40; i++) code[i] = 0.0f;
    for (i = 0; i < 4; i++) {
        code[pos[i]] = ((sign & 1U) != 0U) ? R_F32(0x88340024) : R_F32(0x8835aa80);
        sign >>= 1;
    }
}

/* @target 0x88387ad8 0xe4 g729_decod_acecp_11k_bwd */
void g729_decod_acecp_11k_bwd(const u32 *prm, float *code)
{
    u32 trk, i;
    for (i = 0; i < 40U; i++) code[i] = 0.0f;

    trk = (prm[0] & 0x1fffU) >> 10;
    if (trk > 4U) trk = 4U;

    for (i = 0; i < 2U; i++) {
        g729_dec_acelp_track(prm[i], (s32)trk, 3, code);
        trk = (trk + 1U > 4U) ? 0U : (trk + 1U);
    }
    for (i = 2; i < 5U; i++) {
        g729_dec_acelp_track(prm[i], (s32)trk, 2, code);
        trk = (trk + 1U > 4U) ? 0U : (trk + 1U);
    }
}

/* @target 0x88387bbc 0xb8 g729_dec_acelp_track */
void g729_dec_acelp_track(u32 index, s32 track, u32 npulses, float *code)
{
    u32 p0 = (index & 7U) * 5U + (u32)track;
    u32 p1 = 0, p2;
    float s = ((index & 8U) != 0U) ? R_F32(0x8835aa80) : R_F32(0x88340024);

    code[p0] = s;
    if (npulses > 1U) {
        p1 = ((index & 0x7fU) >> 4) * 5U + (u32)track;
        if (p0 < p1) s = -s;
        code[p1] += s;
    }
    if (npulses == 3U) {
        p2 = ((index & 0x3ffU) >> 7) * 5U + (u32)track;
        if (p1 < p2) s = -s;
        code[p2] += s;
    }
}

/* @target 0x88387c74 0xdc g729_decod_acecp_6k */
void g729_decod_acecp_6k(u32 sign, u32 index, float *code)
{
    const s32 *gray = (const s32 *)0x883cdb2c;
    const s32 *t0   = (const s32 *)0x883cd9e4;
    const s32 *t1   = (const s32 *)0x883cda24;
    s32 pos[2];
    s32 i;

    pos[0] = t0[gray[index & 0xfU]];
    pos[1] = t1[gray[(index & 0x1ffU) >> 4]];
    for (i = 0; i < 40; i++) code[i] = 0.0f;
    for (i = 0; i < 2; i++) {
        code[pos[i]] += ((sign & 1U) != 0U) ? R_F32(0x88340024) : -R_F32(0x88340024);
        sign >>= 1;
    }
}

/* @target 0x88387d50 0x78 g729_decod_acecp_11k_fwd */
void g729_decod_acecp_11k_fwd(const u32 *prm, float *code)
{
    u32 i;
    for (i = 0; i < 40U; i++) code[i] = 0.0f;
    for (i = 0; i < 5U; i++)
        g729_dec_acelp_track(prm[i], (s32)i, 2, code);
}

/* @target 0x88387dc8 0x154 g729_dec_lag3 */
void g729_dec_lag3(u32 index, s32 pit_min, s32 pit_max, s32 subfr,
                   s32 *t0, s32 *frac, s32 rate_mode)
{
    if (subfr == 0) {
        if ((s32)index < 197) {
            s32 k = (s32)(index + 2U) / 3 + 19;
            *t0   = k;
            *frac = (s32)index - k * 3 + 58;
            return;
        }
        *t0   = (s32)index - 112;
        *frac = 0;
        return;
    }

    {
        s32 t0_min = *t0 - 5;
        if (t0_min < pit_min) t0_min = pit_min;
        if (t0_min + 9 > pit_max) t0_min = pit_max - 9;

        if (rate_mode != 0) {
            s32 k = (s32)(index + 2U) / 3 - 1;
            *t0   = k + t0_min;
            *frac = (s32)index - k * 3 - 2;
            return;
        }

        index &= 0xfU;
        if (index < 4U) {
            *t0   = t0_min + (s32)index;
            *frac = 0;
        } else if (index < 12U) {
            s32 rem = (s32)(index % 3U);
            *frac = rem;
            *t0   = (s32)(index - (u32)rem) / 3 + t0_min + 2;
            if (*frac == 2) {
                *frac = -1;
                (*t0)++;
            }
        } else {
            *t0   = t0_min + (s32)index - 6;
            *frac = 0;
        }
    }
}

/* @target 0x88387f1c 0x138 g729_acelp_codebook_8k */
s32 g729_acelp_codebook_8k(float sharp, const float *xn2, float *h, u32 t0,
                           float *code, float *y, u32 *sign_out)
{
    float dn[40];
    float rr[616];
    s32 idx;
    u32 i;

    for (i = t0; i < 40U; i++)
        h[i] += sharp * h[i - t0];
    g729_cor_h(h, rr, 1);
    g729_cor_h_x(h, xn2, dn);
    idx = g729_d4i40_17(dn, rr, h, code, y, sign_out);
    for (i = t0; i < 40U; i++)
        code[i] += sharp * code[i - t0];
    return idx;
}

/* @target 0x88388054 0xaec g729_acelp_codebook_6k */
s32 g729_acelp_codebook_6k(float sharp, const float *xn2, float *h, u32 t0,
                           float *code, float *y, s32 *sign_out)
{
    const u32 *t0_tbl   = (const u32 *)0x883cd9e4;
    const u32 *t1_tbl   = (const u32 *)0x883cda24;
    const s32 *gray_inv = (const s32 *)0x883cdaac;
    u32 n_t0 = R_U32(0x883cdaa4);
    u32 n_t1 = R_U32(0x883cdaa8);
    float dn[40];
    float rr[616];
    s32 sign[40];
    u32 i, j, best_i = t0_tbl[0], best_j = t1_tbl[0], p0, p1;
    float best_num = 0.0f, best_den = R_F32(0x8835aa84);
    float *rri0i0 = rr;
    float *rri1i1 = rr + 8;
    float *rri2i2 = rr + 16;
    float *rri3i3 = rr + 24;
    float *rri4i4 = rr + 32;
    float *rri0i1 = rr + 40;
    float *rri1i1x = rr + 104;
    float *rri0i3 = rr + 168;
    float *rri3i4 = rr + 232;
    float *rri1i2 = rr + 296;
    float *rri1i3 = rr + 360;
    float *rri1i4 = rr + 424;
    float *rri2i3 = rr + 488;
    float *rri2i4 = rr + 552;

    for (i = t0; i < 40U; i++)
        h[i] += sharp * h[i - t0];
    g729_cor_h_x(h, xn2, dn);
    g729_cor_h(h, rr, 0);

    for (i = 0; i < 40U; i++) {
        if (dn[i] >= 0.0f) { sign[i] = 1; }
        else               { dn[i] = -dn[i]; sign[i] = -1; }
    }

    for (i = 0; i < 8U; i++) {
        s32 s0 = sign[i * 5], s1 = sign[i * 5 + 1], s2 = sign[i * 5 + 2], s3 = sign[i * 5 + 3];
        for (j = 0; j < 8U; j++) {
            u32 k = i * 8U + j;
            rri0i1[k]  *= (float)(s0 * sign[j * 5 + 1]);
            rri0i3[k]  *= (float)(s0 * sign[j * 5 + 3]);
            rri1i2[k]  *= (float)(s1 * sign[j * 5 + 2]);
            rri1i3[k]  *= (float)(s1 * sign[j * 5 + 3]);
            rri1i4[k]  *= (float)(s1 * sign[j * 5 + 4]);
            rri2i3[k]  *= (float)(s2 * sign[j * 5 + 3]);
            rri2i4[k]  *= (float)(s2 * sign[j * 5 + 4]);
            rri3i4[k]  *= (float)(s3 * sign[j * 5 + 4]);
            rri1i1x[k] *= (float)(s1 * sign[j * 5 + 1]);
        }
    }

    /* Search all valid 2-pulse track pairs */
    for (i = 0; i < 8U; i++) {
        for (j = 0; j < 8U; j++) {
            float ps = dn[i * 5] + dn[j * 5 + 1];
            float alp = rri0i0[i] + rri1i1[j] + 2.0f * rri0i1[i * 8U + j];
            if (ps * ps * best_den > best_num * alp) {
                best_num = ps * ps; best_den = alp; best_i = j * 2U; best_j = i * 3U;
            }
        }
    }
    for (i = 0; i * 2U < n_t0; i++) {
        for (j = 0; j < 8U; j++) {
            float ps = dn[i * 5 + 1] + dn[j * 5 + 2];
            float alp = rri1i1[i] + rri2i2[j] + 2.0f * rri1i2[i * 8U + j];
            if (ps * ps * best_den > best_num * alp) {
                best_num = ps * ps; best_den = alp; best_i = i * 2U; best_j = j * 3U + 1U;
            }
        }
    }
    for (i = 0; i * 2U < n_t0; i++) {
        for (j = 0; j < 8U; j++) {
            float ps = dn[i * 5 + 1] + dn[j * 5 + 4];
            float alp = rri1i1[i] + rri4i4[j] + 2.0f * rri1i4[i * 8U + j];
            if (ps * ps * best_den > best_num * alp) {
                best_num = ps * ps; best_den = alp; best_i = i * 2U; best_j = j * 3U + 2U;
            }
        }
    }
    for (i = 0; i * 2U < n_t0; i++) {
        for (j = 0; j + 24U < n_t1; j++) {
            float ps = dn[i * 5 + 1] + dn[j * 5 + 1];
            float alp = rri1i1[i] + rri1i1[j] + 2.0f * rri1i1x[i * 8U + j];
            if (ps * ps * best_den > best_num * alp) {
                best_num = ps * ps; best_den = alp; best_i = i * 2U; best_j = j + 24U;
            }
        }
    }
    for (i = 0; i < 8U; i++) {
        for (j = 0; j < 8U; j++) {
            float ps = dn[i * 5] + dn[j * 5 + 3];
            float alp = rri0i0[i] + rri3i3[j] + 2.0f * rri0i3[i * 8U + j];
            if (ps * ps * best_den > best_num * alp) {
                best_num = ps * ps; best_den = alp; best_i = j * 2U + 1U; best_j = i * 3U;
            }
        }
    }
    for (i = 0; i < 8U; i++) {
        for (j = 0; j < 8U; j++) {
            float ps = dn[i * 5 + 2] + dn[j * 5 + 3];
            float alp = rri2i2[i] + rri3i3[j] + 2.0f * rri2i3[i * 8U + j];
            if (ps * ps * best_den > best_num * alp) {
                best_num = ps * ps; best_den = alp; best_i = j * 2U + 1U; best_j = i * 3U + 1U;
            }
        }
    }
    for (i = 0; i * 2U + 1U < n_t0; i++) {
        for (j = 0; j < 8U; j++) {
            float ps = dn[i * 5 + 3] + dn[j * 5 + 4];
            float alp = rri3i3[i] + rri4i4[j] + 2.0f * rri3i4[i * 8U + j];
            if (ps * ps * best_den > best_num * alp) {
                best_num = ps * ps; best_den = alp; best_i = i * 2U + 1U; best_j = j * 3U + 2U;
            }
        }
    }
    for (i = 0; i < 8U; i++) {
        for (j = 0; j < 8U; j++) {
            float ps = dn[i * 5 + 1] + dn[j * 5 + 3];
            float alp = rri1i1[i] + rri3i3[j] + 2.0f * rri1i3[i * 8U + j];
            if (ps * ps * best_den > best_num * alp) {
                best_num = ps * ps; best_den = alp; best_i = j * 2U + 1U; best_j = i + 24U;
            }
        }
    }

    p0 = t0_tbl[best_i];
    p1 = t1_tbl[best_j];
    for (i = 0; i < 40U; i++) { code[i] = 0.0f; y[i] = 0.0f; }
    code[p0]  = (float)sign[p0];
    code[p1] += (float)sign[p1];
    *sign_out = (sign[p0] > 0 ? 1 : 0) + (sign[p1] > 0 ? 2 : 0);

    for (i = p0; i < 40U; i++)
        y[i] = (sign[p0] > 0) ? h[i - p0] : -h[i - p0];
    for (i = p1; i < 40U; i++)
        y[i] += (sign[p1] > 0) ? h[i - p1] : -h[i - p1];
    for (i = t0; i < 40U; i++)
        code[i] += sharp * code[i - t0];

    return gray_inv[best_i] + gray_inv[best_j] * 16;
}

/* @target 0x88388b40 0x7f0 g729_cor_h */
void g729_cor_h(const float *h, float *rr, s32 mode8k)
{
    float *rri0i0 = rr + 0;
    float *rri1i1 = rr + 8;
    float *rri2i2 = rr + 16;
    float *rri3i3 = rr + 24;
    float *rri4i4 = rr + 32;
    float *rri0i1 = rr + 40;
    float *rri0i2 = rr + 104;
    float *rri0i3 = rr + 168;
    float *rri0i4 = rr + 232;
    float *rri1i2 = rr + 296;
    float *rri1i3 = rr + 360;
    float *rri1i4 = rr + 424;
    float *rri2i3 = rr + 488;
    float *rri2i4 = rr + 552;
    s32 i, j, k;
    float s;

    /* Diagonal terms */
    s = 0.0f;
    for (i = 7; i >= 0; i--) {
        const float *p = h + (7 - i) * 5;
        s += p[0] * p[0]; rri4i4[i] = s;
        s += p[1] * p[1]; rri3i3[i] = s;
        s += p[2] * p[2]; rri2i2[i] = s;
        s += p[3] * p[3]; rri1i1[i] = s;
        s += p[4] * p[4]; rri0i0[i] = s;
    }

    /* Cross-track correlations via impulse response shifts */
    for (i = 0; i < 8; i++) {
        for (j = 0; j < 8; j++) {
            s32 p0 = i * 5, p1 = j * 5 + 1, p2 = j * 5 + 2, p3 = j * 5 + 3, p4 = j * 5 + 4;
            float c;
            c = 0.0f; for (k = (p0 > p1 ? p0 : p1); k < 40; k++) c += h[k - p0] * h[k - p1];
            rri0i1[i * 8 + j] = c;
            if (mode8k == 1) {
                c = 0.0f; for (k = (p0 > p2 ? p0 : p2); k < 40; k++) c += h[k - p0] * h[k - p2];
                rri0i2[i * 8 + j] = c;
            }
            c = 0.0f; for (k = (p0 > p3 ? p0 : p3); k < 40; k++) c += h[k - p0] * h[k - p3];
            rri0i3[i * 8 + j] = c;
            if (mode8k == 1) {
                c = 0.0f; for (k = (p0 > p4 ? p0 : p4); k < 40; k++) c += h[k - p0] * h[k - p4];
                rri0i4[i * 8 + j] = c;
            } else {
                s32 q1 = i * 5 + 1;
                c = 0.0f; for (k = (q1 > p4 ? q1 : p4); k < 40; k++) c += h[k - q1] * h[k - p4];
                rri0i4[i * 8 + j] = c;
                c = 0.0f; for (k = (q1 > p1 ? q1 : p1); k < 40; k++) c += h[k - q1] * h[k - p1];
                rri0i2[i * 8 + j] = c;
            }
            {
                s32 q1 = i * 5 + 1, q2 = i * 5 + 2, q3 = i * 5 + 3;
                c = 0.0f; for (k = (q1 > p2 ? q1 : p2); k < 40; k++) c += h[k - q1] * h[k - p2];
                rri1i2[i * 8 + j] = c;
                c = 0.0f; for (k = (q1 > p3 ? q1 : p3); k < 40; k++) c += h[k - q1] * h[k - p3];
                rri1i3[i * 8 + j] = c;
                c = 0.0f; for (k = (q1 > p4 ? q1 : p4); k < 40; k++) c += h[k - q1] * h[k - p4];
                rri1i4[i * 8 + j] = c;
                c = 0.0f; for (k = (q2 > p3 ? q2 : p3); k < 40; k++) c += h[k - q2] * h[k - p3];
                rri2i3[i * 8 + j] = c;
                c = 0.0f; for (k = (q2 > p4 ? q2 : p4); k < 40; k++) c += h[k - q2] * h[k - p4];
                rri2i4[i * 8 + j] = c;
                if (mode8k == 0) {
                    c = 0.0f; for (k = (q3 > p4 ? q3 : p4); k < 40; k++) c += h[k - q3] * h[k - p4];
                    rri0i4[i * 8 + j] = c;
                }
            }
        }
    }
}

/* @target 0x88389330 0xd5c g729_d4i40_17 */
s32 g729_d4i40_17(float *dn, float *rr, const float *h, float *cod, float *y, u32 *sign_out)
{
    float p_sign[40], n_sign[40], extra[8];
    float *rri0i0 = rr + 0, *rri1i1 = rr + 8, *rri2i2 = rr + 16;
    float *rri3i3 = rr + 24, *rri4i4 = rr + 32;
    float *rri0i1 = rr + 40, *rri0i2 = rr + 104, *rri0i3 = rr + 168, *rri0i4 = rr + 232;
    float *rri1i2 = rr + 296, *rri1i3 = rr + 360, *rri1i4 = rr + 424;
    float *rri2i3 = rr + 488, *rri2i4 = rr + 552;
    float psc = R_F32(0x8835aa80), alpha = R_F32(0x88340024);
    s32 i0 = 0, i1 = 1, i2 = 2, i3 = 3;
    s32 i, j, trk3;

    for (i = 0; i < 40; i++) {
        if (dn[i] >= 0.0f) { p_sign[i] =  R_F32(0x88340024); n_sign[i] = R_F32(0x8835aa80); }
        else               { dn[i] = -dn[i]; p_sign[i] = R_F32(0x8835aa80); n_sign[i] = R_F32(0x88340024); }
    }

    for (i = 0; i < 8; i++) {
        const float *s0 = (p_sign[i * 5]     < 0.0f) ? n_sign : p_sign;
        const float *s1 = (p_sign[i * 5 + 1] < 0.0f) ? n_sign : p_sign;
        const float *s2 = (p_sign[i * 5 + 2] < 0.0f) ? n_sign : p_sign;
        for (j = 0; j < 8; j++) {
            s32 k = i * 8 + j;
            rri0i1[k] *= s0[j * 5 + 1];
            rri0i2[k] *= s0[j * 5 + 2];
            rri0i3[k] *= s0[j * 5 + 3];
            rri0i4[k] *= s0[j * 5 + 4];
            rri1i2[k] *= s1[j * 5 + 2];
            rri1i3[k] *= s1[j * 5 + 3];
            rri1i4[k] *= s1[j * 5 + 4];
            rri2i3[k] *= s2[j * 5 + 3];
            rri2i4[k] *= s2[j * 5 + 4];
        }
    }

    for (trk3 = 3; trk3 <= 4; trk3++) {
        const float *r33 = (trk3 == 3) ? rri3i3 : rri4i4;
        const float *r03 = (trk3 == 3) ? rri0i3 : rri0i4;
        const float *r13 = (trk3 == 3) ? rri1i3 : rri1i4;
        const float *r23 = (trk3 == 3) ? rri2i3 : rri2i4;
        s32 pass, prev_b = -1, p2_best = 2, p3_best = trk3;
        float ps2 = 0.0f, alp2 = R_F32(0x88340024), ps2_sq = R_F32(0x8835aa80);
        float ps_cur, alp_cur;
        s32 p0_best, p1_best;

        /* First pair: track 2 & trk3 */
        for (pass = 0; pass < 2; pass++) {
            s32 c2 = 2;
            float m = R_F32(0x8835aa80);
            for (i = 2; i < 40; i += 5) {
                if (dn[i] > m && i != prev_b) { m = dn[i]; c2 = i; }
            }
            for (j = trk3; j < 40; j += 5) {
                float ps = dn[c2] + dn[j];
                float al = rri2i2[c2 / 5] * 0.5f + r33[j / 5] * 0.5f + r23[(c2 / 5) * 8 + (j / 5)];
                if (alp2 * ps * ps > ps2_sq * al) {
                    p2_best = c2; p3_best = j; alp2 = al; ps2_sq = ps * ps; ps2 = ps;
                }
            }
            prev_b = c2;
        }
        for (j = 0; j < 8; j++)
            extra[j] = rri1i2[j * 8 + p2_best / 5] + r13[j * 8 + p3_best / 5] + rri1i1[j] * 0.5f;

        p0_best = p2_best; p1_best = p3_best;
        ps_cur = R_F32(0x8835aa80); alp_cur = R_F32(0x88340024);
        for (i = 0; i < 8; i++) {
            float e0 = rri0i2[i * 8 + p2_best / 5] + r03[i * 8 + p3_best / 5] + rri0i0[i] * 0.5f;
            for (j = 0; j < 8; j++) {
                float ps = ps2 + dn[i * 5] + dn[j * 5 + 1];
                float al = alp2 + e0 + rri0i1[i * 8 + j] + extra[j];
                if (alp_cur * ps * ps > ps_cur * al) {
                    p0_best = i * 5; p1_best = j * 5 + 1; ps_cur = ps * ps; alp_cur = al;
                }
            }
        }
        if (alpha * ps_cur > psc * alp_cur) {
            i0 = p0_best; i1 = p1_best; i2 = p2_best; i3 = p3_best;
            psc = ps_cur; alpha = alp_cur;
        }

        /* Second pair: trk3 & track 0 */
        prev_b = -1; alp2 = R_F32(0x88340024); ps2_sq = R_F32(0x8835aa80);
        for (pass = 0; pass < 2; pass++) {
            s32 c3 = trk3;
            float m = R_F32(0x8835aa80);
            for (i = trk3; i < 40; i += 5) {
                if (dn[i] > m && i != prev_b) { m = dn[i]; c3 = i; }
            }
            for (j = 0; j < 40; j += 5) {
                float ps = dn[c3] + dn[j];
                float al = r33[c3 / 5] * 0.5f + rri0i0[j / 5] * 0.5f + r03[(j / 5) * 8 + (c3 / 5)];
                if (alp2 * ps * ps > ps2_sq * al) {
                    p0_best = j; p3_best = c3; alp2 = al; ps2_sq = ps * ps; ps2 = ps;
                }
            }
            prev_b = c3;
        }
        for (j = 0; j < 8; j++)
            extra[j] = r23[j * 8 + p3_best / 5] + rri0i2[(p0_best / 5) * 8 + j] + rri2i2[j] * 0.5f;

        p1_best = p0_best; p2_best = p3_best;
        ps_cur = R_F32(0x8835aa80); alp_cur = R_F32(0x88340024);
        for (i = 0; i < 8; i++) {
            float e1 = r13[i * 8 + p3_best / 5] + rri0i1[(p0_best / 5) * 8 + i] + rri1i1[i] * 0.5f;
            for (j = 0; j < 8; j++) {
                float ps = ps2 + dn[i * 5 + 1] + dn[j * 5 + 2];
                float al = alp2 + e1 + rri1i2[i * 8 + j] + extra[j];
                if (alp_cur * ps * ps > ps_cur * al) {
                    p1_best = i * 5 + 1; p2_best = j * 5 + 2; ps_cur = ps * ps; alp_cur = al;
                }
            }
        }
        if (alpha * ps_cur > psc * alp_cur) {
            i0 = p0_best; i1 = p1_best; i2 = p2_best; i3 = p3_best;
            psc = ps_cur; alpha = alp_cur;
        }
    }

    for (i = 0; i < 40; i++) { cod[i] = 0.0f; y[i] = 0.0f; }
    cod[i0] = p_sign[i0];
    cod[i1] = p_sign[i1];
    cod[i2] = p_sign[i2];
    cod[i3] = p_sign[i3];

    for (i = i0; i < 40; i++) y[i]  = (p_sign[i0] > 0.0f) ? h[i - i0] : -h[i - i0];
    for (i = i1; i < 40; i++) y[i] += (p_sign[i1] > 0.0f) ? h[i - i1] : -h[i - i1];
    for (i = i2; i < 40; i++) y[i] += (p_sign[i2] > 0.0f) ? h[i - i2] : -h[i - i2];
    for (i = i3; i < 40; i++) y[i] += (p_sign[i3] > 0.0f) ? h[i - i3] : -h[i - i3];

    *sign_out = (p_sign[i0] > 0.0f ? 1U : 0U) |
                (p_sign[i1] > 0.0f ? 2U : 0U) |
                (p_sign[i2] > 0.0f ? 4U : 0U) |
                (p_sign[i3] > 0.0f ? 8U : 0U);
    return (i0 / 5) + (i1 / 5) * 8 + (i2 / 5) * 64 + ((i3 - (i3 / 5) * 3) - 3) * 512;
}

/* @target 0x8838a08c 0x630 g729_acelp_11k_bwd */
void g729_acelp_11k_bwd(const float *xn2, const float *res2, const float *h,
                        float *code, float *y, u32 *prm)
{
    const s32 *trk_ord = (const s32 *)0x883cd9a4;
    float h_pad[80], nh_pad[80], dn[40], sign[40], nsign[40], rr_diag[40], rr_cross[320];
    float y_acc[40], c0[8], c1[8], trk_val[8];
    s32 best_pos[8], cur_p[14], best_p[14];
    u32 trk_idx[8], order[4];
    float best_num = R_F32(0x8835aa80), best_den = R_F32(0x88340024);
    u32 i, iter, trk = 0;

    for (i = 0; i < 40U; i++) { h_pad[i] = 0.0f; nh_pad[i] = 0.0f; }
    for (i = 0; i < 40U; i++) h_pad[40 + i] = h[i];

    g729_cor_h_x(h_pad + 40, xn2, dn);
    g729_acelp_e_sign_sel(res2, dn, sign, nsign, best_pos, trk_val);
    g729_acelp_e_cor_h(sign, nsign, h_pad + 40, nh_pad + 40, rr_diag, rr_cross);

    trk_val[4] += trk_val[0];
    for (i = 0; i < 4U; i++) trk_val[i] += trk_val[i + 1];
    for (i = 0; i < 3U; i++) {
        u32 bi = 0, k;
        float bm = trk_val[0];
        for (k = 1; k < 5U; k++) {
            if (trk_val[k] > bm) { bm = trk_val[k]; bi = k; }
        }
        order[i] = bi;
        trk_val[bi] = R_F32(0x8835aa80);
    }

    for (iter = 0; iter < 3U; iter++) {
        u32 st = order[iter];
        s32 t0 = trk_ord[st], t1 = trk_ord[st + 1];
        s32 p0 = best_pos[t0], p1 = best_pos[t1];
        float p_num = dn[p0] + dn[p1];
        float p_den = rr_diag[t0 * 8 + p0 / 5] + rr_diag[t1 * 8 + p1 / 5] +
                      rr_cross[t0 * 64 + (p0 / 5) * 8 + (p1 / 5)];
        s32 k;

        cur_p[0] = p0; cur_p[1] = p1;
        for (i = 0; i < 40U; i++) y_acc[i] = 0.0f;

        for (k = 2; k < 12; k += 2) {
            const float *hp0 = (sign[p0] < 0.0f) ? (nh_pad + 40 - p0) : (h_pad + 40 - p0);
            const float *hp1 = (sign[p1] < 0.0f) ? (nh_pad + 40 - p1) : (h_pad + 40 - p1);
            s32 nt0 = trk_ord[st + (u32)k], nt1 = trk_ord[st + (u32)k + 1U];
            for (i = 0; i < 40U; i++) y_acc[i] += hp0[i] + hp1[i];
            g729_acelp_e_cor_track(h_pad + 40, y_acc, nt0, sign, rr_diag, c0);
            g729_acelp_e_cor_track(h_pad + 40, y_acc, nt1, sign, rr_diag, c1);
            g729_acelp_e_search_2p(nt0, nt1, &p_num, &p_den, &p0, &p1, dn, c0, c1, rr_cross);
            cur_p[k]     = p0;
            cur_p[k + 1] = p1;
        }
        if (best_den * p_num * p_num > best_num * p_den) {
            best_num = p_num * p_num;
            best_den = p_den;
            for (i = 0; i < 12U; i++) best_p[i] = cur_p[i];
        }
    }

    me_tail_flt_8b344(best_p, sign, 10, h_pad + 40, code, y, trk_idx);
    for (i = 0; i < 2U; i++) {
        u32 p = (u32)best_p[10 + i];
        u32 q = p / 5U;
        trk = p % 5U;
        if (sign[p] > 0.0f) {
            u32 j;
            code[p] += R_F32(0x88340024);
            for (j = p; j < 40U; j++) y[j] += h_pad[40 + j - p];
        } else {
            u32 j;
            code[p] -= R_F32(0x88340024);
            for (j = p; j < 40U; j++) y[j] -= h_pad[40 + j - p];
            q += 8U;
        }
        prm[i] = (u32)me_tail_dispatch_8b4e8((trk_idx[trk] & 0xffU) >> 4, trk_idx[trk] & 0xfU, q);
        if (i == 0U) prm[0] += trk * 0x400U;
    }
    for (i = 2; i < 5U; i++) {
        trk = (trk + 1U > 4U) ? 0U : (trk + 1U);
        prm[i] = trk_idx[trk] & 0x7fU;
    }
}

/* @target 0x8838a6bc 0x4bc g729_acelp_11k_fwd */
void g729_acelp_11k_fwd(const float *xn2, const float *res2, const float *h,
                        float *code, float *y, u32 *prm)
{
    const s32 *trk_ord = (const s32 *)0x883cd9a4;
    float h_pad[80], nh_pad[80], dn[40], sign[40], nsign[40], rr_diag[40], rr_cross[320];
    float y_acc[40], c0[8], c1[8], trk_val[8];
    s32 best_pos[8], cur_p[12], best_p[12];
    s32 order[4];
    float best_num = R_F32(0x8835aa80), best_den = R_F32(0x88340024);
    s32 i, iter;

    for (i = 0; i < 40; i++) { h_pad[i] = 0.0f; nh_pad[i] = 0.0f; }
    for (i = 0; i < 40; i++) h_pad[40 + i] = h[i];

    g729_cor_h_x(h_pad + 40, xn2, dn);
    g729_acelp_e_sign_sel(res2, dn, sign, nsign, best_pos, trk_val);
    g729_acelp_e_cor_h(sign, nsign, h_pad + 40, nh_pad + 40, rr_diag, rr_cross);

    trk_val[4] += trk_val[0];
    for (i = 0; i < 4; i++) trk_val[i] += trk_val[i + 1];
    for (i = 0; i < 3; i++) {
        s32 bi = 0, k;
        float bm = trk_val[0];
        for (k = 1; k < 5; k++) {
            if (trk_val[k] > bm) { bm = trk_val[k]; bi = k; }
        }
        order[i] = bi;
        trk_val[bi] = R_F32(0x8835aa80);
    }

    for (iter = 0; iter < 3; iter++) {
        s32 st = order[iter];
        s32 t0 = trk_ord[st], t1 = trk_ord[st + 1];
        s32 p0 = best_pos[t0], p1 = best_pos[t1];
        float p_num = dn[p0] + dn[p1];
        float p_den = rr_diag[t0 * 8 + p0 / 5] + rr_diag[t1 * 8 + p1 / 5] +
                      rr_cross[t0 * 64 + (p0 / 5) * 8 + (p1 / 5)];
        s32 k;

        cur_p[0] = p0; cur_p[1] = p1;
        for (i = 0; i < 40; i++) y_acc[i] = 0.0f;

        for (k = 2; k < 10; k += 2) {
            const float *hp0 = (sign[p0] < 0.0f) ? (nh_pad + 40 - p0) : (h_pad + 40 - p0);
            const float *hp1 = (sign[p1] < 0.0f) ? (nh_pad + 40 - p1) : (h_pad + 40 - p1);
            s32 nt0 = trk_ord[st + k], nt1 = trk_ord[st + k + 1];
            for (i = 0; i < 40; i++) y_acc[i] += hp0[i] + hp1[i];
            g729_acelp_e_cor_track(h_pad + 40, y_acc, nt0, sign, rr_diag, c0);
            g729_acelp_e_cor_track(h_pad + 40, y_acc, nt1, sign, rr_diag, c1);
            g729_acelp_e_search_2p(nt0, nt1, &p_num, &p_den, &p0, &p1, dn, c0, c1, rr_cross);
            cur_p[k]     = p0;
            cur_p[k + 1] = p1;
        }
        if (best_den * p_num * p_num > best_num * p_den) {
            best_num = p_num * p_num;
            best_den = p_den;
            for (i = 0; i < 10; i++) best_p[i] = cur_p[i];
        }
    }

    me_tail_flt_8b344(best_p, sign, 10, h_pad + 40, code, y, prm);
    for (i = 0; i < 5; i++)
        prm[i] &= 0x7fU;
}

/* @target 0x8838ab78 0x80 g729_acelp_e_cor_track */
void g729_acelp_e_cor_track(const float *h, const float *y, s32 track,
                            const float *sign, const float *rr_diag, float *cor_out)
{
    s32 k, i;
    for (k = 0; k < 8; k++) {
        s32 p = track + k * 5;
        float s = 0.0f;
        for (i = p; i < 40; i++)
            s += h[i - p] * y[i];
        cor_out[k] = s * sign[p] + rr_diag[track * 8 + k];
    }
}

/* @target 0x8838abf8 0x138 g729_acelp_e_search_2p */
void g729_acelp_e_search_2p(s32 trk0, s32 trk1, float *p_num, float *p_den,
                            s32 *pos0, s32 *pos1, const float *dn,
                            const float *c0, const float *c1, const float *rr_cross)
{
    const float *rc = rr_cross + trk0 * 64;
    float base_n = *p_num, base_d = *p_den;
    float best_n = R_F32(0x8835aa80), best_d = R_F32(0x88340024);
    s32 i, j;

    for (i = 0; i < 8; i++) {
        s32 p0 = trk0 + i * 5;
        s32 bj = -1;
        for (j = 0; j < 8; j++) {
            s32 p1 = trk1 + j * 5;
            float n = base_n + dn[p0] + dn[p1];
            float d = base_d + c0[i] + c1[j] + rc[i * 8 + j];
            if (best_d * n * n > best_n * d) {
                bj = p1;
                best_n = n * n;
                best_d = d;
            }
        }
        if (bj >= 0) {
            *pos0 = p0;
            *pos1 = bj;
        }
    }
    *p_num = base_n + dn[*pos0] + dn[*pos1];
    *p_den = best_d;
}

/* @target 0x8838ad30 0x21c g729_acelp_e_sign_sel */
void g729_acelp_e_sign_sel(const float *res2, float *dn, float *sign, float *nsign,
                           s32 *best_pos, float *best_val)
{
    float e_r = 0.0f, e_d = 0.0f, inv_r, inv_d;
    s32 i, t;

    for (i = 0; i < 40; i++) {
        e_r += res2[i] * res2[i];
        e_d += dn[i] * dn[i];
    }
    if (e_r < R_F32(0x8835aa20)) e_r = R_F32(0x8835aa20);
    if (e_d < R_F32(0x8835aa20)) e_d = R_F32(0x8835aa20);
    inv_r = R_F32(0x88340024) / jpeg_csc_flt_1f64c(e_r);
    inv_d = R_F32(0x88340024) / jpeg_csc_flt_1f64c(e_d);

    for (t = 0; t < 5; t++) {
        s32 bp = 0;
        float bv = R_F32(0x8835aa80);
        for (i = t; i < 40; i += 5) {
            float comb = inv_r * res2[i] + inv_d * dn[i];
            float mag;
            if (comb >= 0.0f) {
                sign[i]  = R_F32(0x88340024);
                nsign[i] = R_F32(0x8835aa80);
            } else {
                dn[i]    = -dn[i];
                sign[i]  = R_F32(0x8835aa80);
                nsign[i] = R_F32(0x88340024);
            }
            mag = jpeg_csc_helper_1def8(comb);
            if (mag > bv) { bv = mag; bp = i; }
        }
        best_pos[t] = bp;
        best_val[t] = bv;
    }
}

/* @target 0x8838af4c 0x3f8 g729_acelp_e_cor_h */
void g729_acelp_e_cor_h(const float *sign, const float *nsign, const float *h,
                        float *neg_h, float *rr_diag, float *rr_cross)
{
    const s32 *trk_ord = (const s32 *)0x883cd9a4;
    s32 i, j, k, t;
    float s = 0.0f;

    for (i = 0; i < 40; i++) neg_h[i] = -h[i];

    for (i = 7; i >= 0; i--) {
        const float *p = h + (7 - i) * 5;
        s += p[0] * p[0]; rr_diag[32 + i] = s;
        s += p[1] * p[1]; rr_diag[24 + i] = s;
        s += p[2] * p[2]; rr_diag[16 + i] = s;
        s += p[3] * p[3]; rr_diag[8  + i] = s;
        s += p[4] * p[4]; rr_diag[0  + i] = s;
    }
    for (i = 0; i < 40; i++) rr_diag[i] *= R_F32(0x8834001c);

    for (t = 0; t < 5; t++) {
        s32 t0 = trk_ord[t];
        s32 t1 = trk_ord[t + 1];
        for (i = 0; i < 8; i++) {
            s32 p0 = t0 + i * 5;
            const float *sp = (sign[p0] < 0.0f) ? nsign : sign;
            for (j = 0; j < 8; j++) {
                s32 p1 = t1 + j * 5;
                float c = 0.0f;
                for (k = (p0 > p1 ? p0 : p1); k < 40; k++)
                    c += h[k - p0] * h[k - p1];
                rr_cross[t * 64 + i * 8 + j] = c * sp[p1];
            }
        }
    }
}
