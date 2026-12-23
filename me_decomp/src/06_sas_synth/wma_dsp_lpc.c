#include "me_types.h"

extern s32  wma_decode_run_level(u8 *ctx, u8 *ch);
extern s32  wma_bs_get_bits(u8 *bs, u32 nbits, u32 *out);
extern s32  wma_bs_ensure_bits(u8 *bs, u32 nbits);
extern s32  wma_bs_peek_bits(u8 *bs, u32 nbits, u32 *out);
extern s32  wma_bs_underflow_err(void);

extern const float  g_wma_const_34001c; /* 0.5f */
extern const float  g_wma_const_340024; /* 1.0f */
extern const float  g_wma_const_340010;
extern const float  g_wma_const_340014;
extern const float  g_wma_const_34004c;
extern const float  g_wma_const_340050;
extern const float  g_wma_const_340054;
extern const float  g_wma_const_340058;
extern const float  g_wma_const_34005c;
extern const float  g_wma_const_340060;
extern const float  g_wma_const_340064;
extern const float  g_wma_const_340068;
extern const float  g_wma_const_34006c;
extern const float  g_wma_const_340078;
extern const float  g_wma_const_34007c;

extern const void *g_wma_huff_rl_m3_lvl;
extern const void *g_wma_huff_rl_m3_lut;
extern const void *g_wma_huff_rl_m3_tree;
extern const void *g_wma_huff_rl_m3_run;
extern const void *g_wma_huff_rl_m2_lvl;
extern const void *g_wma_huff_rl_m2_lut;
extern const void *g_wma_huff_rl_m2_tree;
extern const void *g_wma_huff_rl_m2_run;
extern const void *g_wma_huff_rl_m1_lvl;
extern const void *g_wma_huff_rl_m1_lut;
extern const void *g_wma_huff_rl_m1_tree;
extern const void *g_wma_huff_rl_m1_run;

extern const void *g_wma_huff_rl_s3_lvl;  /* @ 0x00365240 */
extern const void *g_wma_huff_rl_s3_lut;  /* @ 0x0035d4f0 */
extern const void *g_wma_huff_rl_s3_tree; /* @ 0x00361c5c */
extern const void *g_wma_huff_rl_s3_run;  /* @ 0x00364edc */
extern const void *g_wma_huff_rl_s2_lvl;  /* @ 0x003672d8 */
extern const void *g_wma_huff_rl_s2_lut;  /* @ 0x0035e4f0 */
extern const void *g_wma_huff_rl_s2_tree; /* @ 0x003622fc */
extern const void *g_wma_huff_rl_s2_run;  /* @ 0x00366a7c */
extern const void *g_wma_huff_rl_s1_lvl;  /* @ 0x003689e8 */
extern const void *g_wma_huff_rl_s1_lut;  /* @ 0x0035f4f0 */
extern const void *g_wma_huff_rl_s1_tree; /* @ 0x00363c58 */
extern const void *g_wma_huff_rl_s1_run;  /* @ 0x00368594 */
extern const void *g_wma_huff_noise_diff; /* @ 0x0035feb4 */

extern const float  g_wma_bark_weight_tbl[];   /* @ 0x003644f8 */
extern const float  g_wma_bark_weight_pos[];   /* @ 0x00364614 */
extern const float *g_wma_sincos_ptrs[];       /* @ 0x003694fc */
extern const float  g_wma_fft_cos_tbl[];       /* @ 0x0036985c */
extern const float  g_wma_fft_sin_tbl[];       /* @ 0x0036989c */
extern const s32  g_wma_lsp_codebook[];      /* @ 0x003698dc */
extern const s32  g_wma_lsp_codebook1[];     /* @ 0x0036991c */
extern const s32  g_wma_inv_sqrt_lut[];      /* @ 0x00368ebc */
extern const u32  g_wma_inv_sqrt_shift[];    /* @ 0x003692c0 */

static inline float wma_sqrtf(float x)
{
    float r;
    __asm__("sqrt.s %0, %1" : "=f"(r) : "f"(x));
    return r;
}

static inline s32 wma_mul_q30(s32 a, s32 b)
{
    s64 p = (s64)a * (s64)b;
    return (s32)((u64)p >> 30);
}

static inline u32 wma_clz(u32 x)
{
    u32 r;
    __asm__("clz %0, %1" : "=r"(r) : "r"(x));
    return r;
}

static inline u32 wma_inv_hypot_q30(s32 re, s32 im)
{
    u64 sum = (u64)((s64)re * (s64)re) + (u64)((s64)im * (s64)im);
    u64 sh = sum >> 20;
    u32 hi = (u32)(sh >> 32);
    u32 lo = (u32)sh;
    s32 lz;
    if (hi == 0) {
        if (lo == 0) return 0xffffffffu;
        lz = 32 + (s32)wma_clz(lo);
    } else {
        lz = (s32)wma_clz(hi);
    }
    s32 s = lz - 19;
    u32 norm = (s < 33)
        ? ((u32)(sum >> ((32 - s) & 31)) | ((u32)(sum >> 32) << (s & 31)))
        : ((u32)sum << ((lz - 51) & 31));
    u32 idx = norm >> 24;
    s32 y0 = g_wma_inv_sqrt_lut[idx];
    s32 y1 = g_wma_inv_sqrt_lut[idx + 1];
    u32 interp = (u32)(y0 - (s32)(((u64)(norm << 8) * (u64)(u32)(y0 - y1)) >> 32));
    return (u32)(((u64)interp * (u64)g_wma_inv_sqrt_shift[lz + 1]) >> 32);
}

static inline float wma_bark_pow(s32 diff)
{
    if (diff < 1) {
        if (diff < -0x48) diff = -0x47;
        return g_wma_bark_weight_tbl[-diff] / (float)(1 << ((-diff >> 2) & 31));
    }
    if (diff > 0x3e) diff = 0x3e;
    return g_wma_bark_weight_pos[diff] * (float)(1 << ((diff >> 2) & 31));
}

// @target 0x8832b414 0x114 wma_decode_coeffs_loop
s32 wma_decode_coeffs_loop(u8 *ctx, u8 *ch, s32 count)
{
    s16 *pidx = (s16 *)(ctx + 0x46);
    s32 *out = *(s32 **)ch;
    s32 ret = 0;

    while (*pidx < count) {
        ret = wma_decode_run_level(ctx, ch);
        if (ret < 0) return ret;
        u32 mask = *(u32 *)(ctx + 0x18);
        s32 lvl = (s32)((*(u32 *)(ctx + 0x14) ^ mask) - mask);
        *(s32 *)(ctx + 0x14) = lvl;
        if ((s32)*pidx + *(s32 *)(ctx + 0x10) >= count) return (s32)0x8000000eu;
        s16 pos = (s16)(*pidx + *(s16 *)(ctx + 0x10));
        *pidx = pos;
        if (lvl > 0xffff) return (s32)0x8000000eu;
        out[pos] = lvl;
        *pidx = (s16)(pos + 1);
        *(u32 *)(ctx + 0xa7b0) = 0;
    }
    return ret;
}

// @target 0x8832b528 0x15c wma_select_huff_tables
void wma_select_huff_tables(u8 *ctx, u8 *ch, s16 is_side)
{
    s32 wm = *(s32 *)(ctx + 0x88);
    if (is_side == 1) {
        if (wm == 3) {
            *(const void **)(ch + 0x20) = &g_wma_huff_rl_s3_lvl;
            *(const void **)(ch + 0x18) = &g_wma_huff_rl_s3_lut;
            *(const void **)(ch + 0x14) = &g_wma_huff_rl_s3_tree;
            *(const void **)(ch + 0x1c) = &g_wma_huff_rl_s3_run;
        } else if (wm == 2) {
            *(const void **)(ch + 0x20) = &g_wma_huff_rl_s2_lvl;
            *(const void **)(ch + 0x18) = &g_wma_huff_rl_s2_lut;
            *(const void **)(ch + 0x14) = &g_wma_huff_rl_s2_tree;
            *(const void **)(ch + 0x1c) = &g_wma_huff_rl_s2_run;
        } else if (wm == 1) {
            *(const void **)(ch + 0x20) = &g_wma_huff_rl_s1_lvl;
            *(const void **)(ch + 0x18) = &g_wma_huff_rl_s1_lut;
            *(const void **)(ch + 0x14) = &g_wma_huff_rl_s1_tree;
            *(const void **)(ch + 0x1c) = &g_wma_huff_rl_s1_run;
        }
    } else {
        if (wm == 3) {
            *(const void **)(ch + 0x20) = &g_wma_huff_rl_m3_lvl;
            *(const void **)(ch + 0x18) = &g_wma_huff_rl_m3_lut;
            *(const void **)(ch + 0x14) = &g_wma_huff_rl_m3_tree;
            *(const void **)(ch + 0x1c) = &g_wma_huff_rl_m3_run;
        } else if (wm == 2) {
            *(const void **)(ch + 0x20) = &g_wma_huff_rl_m2_lvl;
            *(const void **)(ch + 0x18) = &g_wma_huff_rl_m2_lut;
            *(const void **)(ch + 0x14) = &g_wma_huff_rl_m2_tree;
            *(const void **)(ch + 0x1c) = &g_wma_huff_rl_m2_run;
        } else if (wm == 1) {
            *(const void **)(ch + 0x20) = &g_wma_huff_rl_m1_lvl;
            *(const void **)(ch + 0x18) = &g_wma_huff_rl_m1_lut;
            *(const void **)(ch + 0x14) = &g_wma_huff_rl_m1_tree;
            *(const void **)(ch + 0x1c) = &g_wma_huff_rl_m1_run;
        }
    }
}

extern void wma_lsp_to_lpc(const u8 *lsp_idx, s32 *lpc_out);
extern u32  wma_lpc_to_spectrum_weights(u8 *ctx, const s32 *lpc, u8 *ch);
extern u32  wma_resample_lpc_weights(u8 *ch);

// @target 0x8832b684 0x278 wma_decode_lpc_weights
s32 wma_decode_lpc_weights(u8 *ctx)
{
    s16 *cur_ch = (s16 *)(ctx + 0xa7c0);
    s16 *cur_i  = (s16 *)(ctx + 0xa7c2);
    s32 ret = 0;

    while (*cur_ch < *(s16 *)(ctx + 0xa624)) {
        u8 *ch = *(u8 **)(ctx + 0x9c) + *(s16 *)(ctx + 0xa626 + (*cur_ch) * 2) * 0xb0;
        if (*(s32 *)(ch + 0x28) == 0) {
            if (**(s8 **)(ch + 0xac) == 1) {
                s32 n = *(s16 *)(ch + 0x5c);
                *(float *)(ch + 0x74) = g_wma_const_340024;
                float *w = *(float **)(ch + 0x30);
                { s32 i; for (i = 0; i < n; i++) w[i] = g_wma_const_340024; }
                *cur_i = 0;
            } else if (*(s16 *)(ch + 0x58) > 0) {
                ret = (s32)wma_resample_lpc_weights(ch);
                if (ret < 0) return ret;
                *cur_i = 0;
            }
        } else {
            if (**(s8 **)(ch + 0xac) == 1) {
                u8 *lsp_idx = *(u8 **)(ch + 0x70);
                while (*cur_i < 10) {
                    u32 nb = (*cur_i == 0 || *cur_i == 8 || *cur_i == 9) ? 3u : 4u;
                    u32 val = 0;
                    ret = wma_bs_get_bits(ctx + 0xa7d0, nb, &val);
                    if (ret < 0) return ret;
                    lsp_idx[*cur_i] = (u8)val;
                    (*cur_i)++;
                }
                s32 lpc[12];
                wma_lsp_to_lpc(lsp_idx, lpc);
                ret = (s32)wma_lpc_to_spectrum_weights(ctx, lpc, ch);
                if (ret < 0) return ret;
                *cur_i = 0;
            } else {
                if (*(s16 *)(ch + 0x58) > 0) {
                    ret = (s32)wma_resample_lpc_weights(ch);
                    if (ret < 0) return ret;
                }
                *cur_i = 0;
            }
        }
        (*cur_ch)++;
    }
    return ret;
}

extern s32 wma_huff_decode_tree(const u16 *tree, u8 *bs, u32 *out_bits, u32 *out_sym, u32 *out_rem);

// @target 0x8832b8fc 0x4bc wma_decode_noise_sub_bands
s32 wma_decode_noise_sub_bands(u8 *ctx)
{
    s16 *cur_ch = (s16 *)(ctx + 0xa7c0);
    s16 *cur_b  = (s16 *)(ctx + 0xa7c2);
    u8 *bs = ctx + 0xa7d0;
    s32 ret = 0;

    if (*(s32 *)(ctx + 0xa7a8) == 6) {
        while (*cur_ch < *(u16 *)(ctx + 0x1c)) {
            u8 *ch = *(u8 **)(ctx + 0x9c) + (*cur_ch) * 0xb0;
            ret = wma_bs_ensure_bits(bs, (u32)(*(s32 *)(ctx + 0x94) - *(s32 *)(ctx + 0x63ec)));
            if (ret < 0) return ret;

            if (*(s32 *)(ch + 0x28) == 0) {
                *(u32 *)(ch + 0x24) = 0;
            } else {
                u8 *flags = *(u8 **)(ch + 8);
                flags[0] = 0;
                *(s32 *)(ch + 0x24) = *(s32 *)(ctx + 0x63f0) - *(s32 *)(ctx + 0x74);
                for (;;) {
                    s32 *bands = (s32 *)(*(u32 *)(ctx + 0x98) + (*cur_b) * 4);
                    s32 lo = bands[0];
                    if (lo < *(s32 *)(ctx + 0x63f0)) lo = *(s32 *)(ctx + 0x63f0);
                    s32 hi_lim = *(s32 *)(ctx + 0x78);
                    if (lo >= hi_lim) break;
                    s32 hi = bands[1];
                    if (hi > hi_lim) hi = hi_lim;
                    u32 bit = 0;
                    ret = wma_bs_get_bits(bs, 1, &bit);
                    if (ret < 0) return ret;
                    flags[*cur_b] = (u8)bit;
                    if (bit == 0) {
                        *(s32 *)(ch + 0x24) += (hi - lo);
                    } else {
                        flags[0]++;
                    }
                    (*cur_b)++;
                }
                if (*cur_b < *(s32 *)(ctx + 0x94)) flags[*cur_b] = 0;
            }
            s32 ncoef = *(s32 *)(ch + 0x24);
            if (ncoef < 0 || ncoef > *(s32 *)(ctx + 0x78) - *(s32 *)(ctx + 0x74))
                return (s32)0x8000000fu;

            *cur_b = (s16)*(s32 *)(ctx + 0x63ec);
            (*cur_ch)++;
        }
        *cur_ch = 0;
        *(u32 *)(ctx + 0xa7a8) = 7;
        *cur_b = 0;
    } else if (*(s32 *)(ctx + 0xa7a8) != 7) {
        return 0;
    }

    while (*cur_ch < *(u16 *)(ctx + 0x1c)) {
        u8 *ch = *(u8 **)(ctx + 0x9c) + (*cur_ch) * 0xb0;
        if (*(s32 *)(ch + 0x28) != 0) {
            u8 *flags = *(u8 **)(ch + 8);
            s32 *pow_out = *(s32 **)(ch + 0x10);
            s16 cnt = (s16)flags[0];
            if (cnt != 0) {
                if (*cur_b == 0) {
                    u32 val = 0;
                    ret = wma_bs_get_bits(bs, 7, &val);
                    if (ret < 0) return ret;
                    pow_out[0] = (s32)val - 19;
                    *cur_b = 1;
                }
                while (*cur_b < cnt) {
                    u32 nbits = 0, sym = 0;
                    ret = wma_huff_decode_tree((const u16 *)&g_wma_huff_noise_diff, bs, &nbits, &sym, 0);
                    if (ret < 0) return ret;
                    if (nbits > 24u) return (s32)0x80000013u;
                    u32 dummy = 0;
                    ret = wma_bs_get_bits(bs, nbits, &dummy);
                    if (ret < 0) return ret;
                    pow_out[*cur_b] = pow_out[*cur_b - 1] + (s32)sym - 18;
                    (*cur_b)++;
                }
            }
        }
        *cur_b = 0;
        (*cur_ch)++;
    }
    return ret;
}

// @target 0x8832bdb8 0x348 wma_calc_noise_band_rms
u32 wma_calc_noise_band_rms(u8 *ctx)
{
    float rms[29];
    u32 nch = *(u16 *)(ctx + 0x1c);

    { u32 c; for (c = 0; c < nch; c++) {
        u8 *ch = *(u8 **)(ctx + 0x9c) + c * 0xb0;
        if (*(s32 *)(ch + 0x28) == 0) continue;

        s32 b_start = *(s32 *)(ctx + 0x63ec);
        s32 f_start = *(s32 *)(ctx + 0x63f0);
        s32 f_end   = *(s32 *)(ctx + 0x78);
        s32 nbands  = *(s32 *)(ctx + 0x94);
        u8 *flags   = *(u8 **)(ch + 8);
        float *ratios = *(float **)(ch + 0x0c);
        const float *w = *(const float **)(ch + 0x70);
        const s32 *bands = (const s32 *)(*(u32 *)(ctx + 0x98) + b_start * 4);

        u32 n_noise = 0;
        { s32 b; for (b = b_start; ; b++, bands++) {
            s32 lo = bands[0];
            if (lo < f_start) lo = f_start;
            if (lo >= f_end) break;
            if (b >= nbands) return 0x80000026u;
            s32 hi = bands[1];
            if (hi > f_end) hi = f_end;
            if (hi < lo) return 0x80000026u;

            if (flags[b] == 1) {
                if (hi == lo) return 0x80000026u;
                s32 len = hi - lo;
                float acc = 0.0f;
                { s32 k; for (k = 0; k < len; k++) {
                    float v = w[lo + k];
                    acc += v * v;
                } }
                n_noise = (n_noise + 1u) & 0xffu;
                rms[n_noise] = acc / (float)len;
            }
        } }
        if ((s32)n_noise >= nbands || b_start < 1) return 0x80000026u;
        { s32 i; for (i = 0; i < (s32)n_noise - 1; i++) {
            ratios[i] = wma_sqrtf(rms[i + 1] / rms[n_noise]);
        } }
        if (n_noise == 0) {
            flags[0] = 0;
        } else {
            ratios[n_noise - 1] = g_wma_const_340024;
            flags[0] = (u8)n_noise;
        }
    } }
    return 0;
}

// @target 0x8832c100 0x5b8 wma_fft_radix2
void wma_fft_radix2(float *buf, u32 log2_n)
{
    s32 half = 1 << (log2_n & 31u);
    s32 n2 = half << 1;
    float step_s = g_wma_fft_sin_tbl[log2_n] * 2.0f;
    float cos_w  = g_wma_fft_cos_tbl[log2_n];
    float sin_w  = step_s * g_wma_const_34001c;

    s32 blk = n2;
    while (blk > 4) {
        s32 h = blk >> 1;
        float t = step_s * sin_w;
        sin_w = step_s * cos_w;
        cos_w = g_wma_const_340024 - t;
        step_s = sin_w + sin_w;

        { s32 i; for (i = 0; i < n2; i += blk) {
            float *a = buf + i;
            float *b = buf + i + h;
            float r0 = a[0], i0 = a[1], r1 = b[0], i1 = b[1];
            a[0] = r0 + r1; b[0] = r0 - r1;
            a[1] = i0 + i1; b[1] = i0 - i1;
            float dr = a[2] - b[2]; a[2] += b[2];
            float di = a[3] - b[3]; a[3] += b[3];
            b[2] = cos_w * dr - sin_w * di;
            b[3] = cos_w * di + sin_w * dr;
        } }

        float c1 = cos_w, s1 = sin_w, c0 = g_wma_const_340024, s0 = 0.0f;
        { s32 k; for (k = 4; k < h; k += 4) {
            c0 -= step_s * s1;
            s0 += step_s * c1;
            s1 += step_s * c0;
            c1 -= step_s * s0;
            { s32 i; for (i = k; i <= n2; i += blk) {
                float *a = buf + i;
                float *b = buf + i + h;
                float dr = a[0] - b[0]; a[0] += b[0];
                float di = a[1] - b[1]; a[1] += b[1];
                b[0] = c0 * dr - s0 * di;
                b[1] = c0 * di + s0 * dr;
                dr = a[2] - b[2]; a[2] += b[2];
                di = a[3] - b[3]; a[3] += b[3];
                b[2] = c1 * dr - s1 * di;
                b[3] = c1 * di + s1 * dr;
            } }
        } }
        blk = h;
    }

    if (blk >= 3) {
        { s32 i; for (i = 0; i < n2; i += 4) {
            float r0 = buf[i], r1 = buf[i + 2];
            buf[i] = r0 + r1; buf[i + 2] = r0 - r1;
            float i0 = buf[i + 1], i1 = buf[i + 3];
            buf[i + 1] = i0 + i1; buf[i + 3] = i0 - i1;
        } }
    }

    if (n2 > 4) {
        s32 bit_top = half / 2;
        s32 rev = 0;
        { s32 i; for (i = 0; i < half; i += 4) {
            if (i < rev) {
                float t;
                t = buf[i]; buf[i] = buf[rev]; buf[rev] = t;
                t = buf[i + 1]; buf[i + 1] = buf[rev + 1]; buf[rev + 1] = t;
                t = buf[i + half + 2]; buf[i + half + 2] = buf[rev + half + 2]; buf[rev + half + 2] = t;
                t = buf[i + half + 3]; buf[i + half + 3] = buf[rev + half + 3]; buf[rev + half + 3] = t;
            }
            float t = buf[i + 2]; buf[i + 2] = buf[rev + half]; buf[rev + half] = t;
            t = buf[i + 3]; buf[i + 3] = buf[rev + half + 1]; buf[rev + half + 1] = t;
            s32 m = bit_top;
            while (rev >= m) { rev -= m; m /= 2; }
            rev += m;
        } }
    }
}

// @target 0x8832c6b8 0x5a0 wma_imdct_float
u32 wma_imdct_float(float scale, float *buf, u32 n)
{
    u32 log2_n = 0;
    if (n > 1u) for (log2_n = 1; (n >> log2_n) > 1u; log2_n++) {}
    if (n - 0x40u > 0x7c0u) return 0x80000004u;

    const float *sc = g_wma_sincos_ptrs[n >> 7];
    float step = -sc[10];
    float c_post = sc[4], s_post = sc[5];
    s32 half = (s32)n / 2;
    s32 q = half / 2;

    float s_prev = scale * sc[2];
    float c_prev = scale * sc[3];
    float c_cur  = scale * sc[1];
    float s_cur  = -(scale * sc[0]);

    float *p = buf;
    float *r = buf + n - 1;
    { s32 i; for (i = 0; i < q; i++, p += 2, r -= 2) {
        float hi = *r;
        *r = p[1];
        float nc = c_prev - step * s_cur;
        float ns = s_prev + step * c_cur;
        float lo = p[0];
        p[0] = c_cur * lo - s_cur * hi;
        p[1] = c_cur * hi + s_cur * lo;
        s_prev = s_cur; c_prev = c_cur;
        c_cur = nc;     s_cur = ns;
    } }
    { s32 i; for (i = 0; i < q; i++, p += 2) {
        float hi = p[1], lo = p[0];
        float nc = c_prev - step * s_cur;
        float ns = s_prev + step * c_cur;
        p[0] = c_cur * lo - s_cur * hi;
        p[1] = c_cur * hi + s_cur * lo;
        s_prev = s_cur; c_prev = c_cur;
        c_cur = nc;     s_cur = ns;
    } }

    wma_fft_radix2(buf, log2_n - 1);

    float s0 = 0.0f, c0 = g_wma_const_340024;
    float s1 = c_post, c1 = s_post;
    float *lo_p = buf;
    float *hi_p = buf + n - 2;
    { s32 i; for (i = 0; i < q; i++, lo_p += 2, hi_p -= 2) {
        float ns = s1 + step * c0;
        float nc = c1 - step * s0;
        float a0 = lo_p[0], a1 = lo_p[1];
        float b0 = hi_p[0], b1 = hi_p[1];
        lo_p[0] = c0 * a0 - s0 * a1;
        hi_p[1] = -s0 * a0 - c0 * a1;
        lo_p[1] = nc * b0 + ns * b1;
        hi_p[0] = nc * b1 - ns * b0;
        s1 = s0; c1 = c0;
        s0 = ns; c0 = nc;
    } }
    return 0;
}

// @target 0x8832cc58 0x274 wma_huff_decode_tree
s32 wma_huff_decode_tree(const u16 *tree, u8 *bs, u32 *out_bits, u32 *out_sym, u32 *out_rem)
{
    u32 bits = 0;
    s32 ret = wma_bs_peek_bits(bs, 23, &bits);
    if (ret < 0) return ret;

    const u16 *p = tree + (bits >> 30);
    u32 ent = *p;
    static const u8 shifts[13] = { 27, 25, 23, 21, 19, 17, 15, 14, 13, 12, 11, 10, 9 };
    static const u8 masks[13]  = {  6,  6,  6,  6,  6,  6,  6,  2,  2,  2,  2,  2, 2 };
    { s32 k; for (k = 0; k < 13 && !(ent & 0x8000u); k++) {
        p = (const u16 *)((const u8 *)p + ((bits >> shifts[k]) & masks[k]) + ent * 2u);
        ent = *p;
    } }
    if (!(ent & 0x8000u)) return (s32)0x80000012u;

    *out_bits = (ent >> 10) & 0x1fu;
    u32 sym = ent & 0x3ffu;
    if (sym > 0x3fbu) sym = p[(ent & 3u) + 1];
    *out_sym = sym;
    if (out_rem) *out_rem = bits << (*out_bits & 31u);
    return ret;
}

// @target 0x8832cecc 0x768 wma_calc_noise_bark_rms
u32 wma_calc_noise_bark_rms(u8 *ctx, u8 *ch, const s32 *bands_cur, const s32 *bands_ref, const s32 *info)
{
    s32 pow_i[12];
    float pow_f[13];
    s32 nref = info[2];
    u32 sh   = (u32)info[1];
    u8 *flags = *(u8 **)(ch + 8);
    float *ratios = *(float **)(ch + 0x0c);
    const s32 *bark = *(const s32 **)(ch + 4);

    s32 is_direct = (sh == 6u || (u32)(*(s32 *)(ctx + 0x38) - 32000) < 0x2f44u);
    s32 b_start = *(s32 *)(ctx + 0x63ec);
    s32 ref_hi = 0;
    if (!is_direct) {
        ref_hi = ((((s32)*(s16 *)(ch + 0x5c) << (sh & 31u)) >> 6) * *(s32 *)(ctx + 0x80)) /
                 *(s32 *)(ctx + 0x70);
    }

    s32 nbands = *(s32 *)(ctx + 0x94);
    u32 n_noise = 0;
    s32 r0 = 0, r1 = 0;
    { s32 b; for (b = b_start; ; b++) {
        if (b > nbands) return 0x80000011u;
        s32 lo = *(s32 *)(ctx + 0x63f0);
        if (bands_cur[b] > lo) lo = bands_cur[b];
        s32 f_end = *(s32 *)(ctx + 0x78);
        if (lo >= f_end) break;

        if (flags[b] == 1) {
            if (n_noise > 9u) return 0x80000011u;
            s32 rl = (lo << (sh & 31u)) >> 6;
            if (rl >= bands_ref[nref]) return 0x80000011u;
            while (bands_ref[r0 + 1] <= rl) r0++;

            if (is_direct) {
                pow_i[n_noise + 1] = bark[r0];
            } else {
                s32 hi = bands_cur[b + 1];
                if (hi > f_end) hi = f_end;
                if (hi < lo) return 0x80000011u;
                s32 rh = (hi << (sh & 31u)) >> 6;
                if (rh > ref_hi) rh = ref_hi;
                rh--;
                if (rh >= bands_ref[nref]) return 0x80000011u;
                while (bands_ref[r1 + 1] <= rh) r1++;
                if (r1 != r0 && r1 != r0 + 1) return 0x80000011u;

                float val;
                if (r1 == r0) {
                    float w = wma_bark_pow(bark[r1]);
                    val = w * w;
                } else {
                    s32 split = bands_ref[r0 + 1];
                    if (split > ref_hi) split = ref_hi;
                    s32 split_f = ((s32)sh > 6)
                        ? ((split + (1 << ((sh - 7u) & 31u))) >> ((sh - 6u) & 31u))
                        : (split << ((6u - sh) & 31u));
                    if (hi == lo) return 0x80000011u;
                    float w0 = wma_bark_pow(bark[r0]);
                    float w1 = wma_bark_pow(bark[r1]);
                    val = w0 * w0 * ((float)(split_f - lo) / (float)(hi - lo)) +
                          w1 * w1 * ((float)(hi - split_f) / (float)(hi - lo));
                }
                pow_f[n_noise + 1] = val;
            }
            n_noise = (n_noise + 1u) & 0xffu;
        }
    } }

    { s32 i; for (i = 0; i < (s32)n_noise - 1; i++) {
        ratios[i] = is_direct
            ? wma_bark_pow(pow_i[i + 1] - pow_i[n_noise])
            : wma_sqrtf(pow_f[i + 1] / pow_f[n_noise]);
    } }
    if (n_noise != 0) ratios[n_noise - 1] = g_wma_const_340024;
    if ((s32)n_noise >= nbands || b_start <= 0) return 0x80000011u;
    flags[0] = (u8)n_noise;
    return 0;
}

// @target 0x8832d63c 0x17c wma_init_noise_sub_params
u32 wma_init_noise_sub_params(u8 *ctx)
{
    s32 sr = *(s32 *)(ctx + 0x38);
    *(u32 *)(ctx + 0x20) = 1;
    float nyq = (float)sr * g_wma_const_34001c;
    *(float *)(ctx + 0x63e8) = nyq;

    float scale;
    if (sr >= 44100) {
        if (*(float *)(ctx + 0x28) >= g_wma_const_34004c) { *(u32 *)(ctx + 0x20) = 0; return 0; }
        scale = g_wma_const_340050;
    } else if (sr >= 22050) {
        if (*(float *)(ctx + 0x28) >= g_wma_const_340014) { *(u32 *)(ctx + 0x20) = 0; return 0; }
        scale = (*(float *)(ctx + 0x28) >= g_wma_const_340010) ? g_wma_const_340054 : g_wma_const_340058;
    } else if (sr >= 16000) {
        if (*(float *)(ctx + 0x24) > g_wma_const_34001c) {
            *(u32 *)(ctx + 0x63f4) = 3;
            scale = g_wma_const_34001c;
        } else {
            scale = g_wma_const_34005c;
        }
    } else if (sr >= 11025) {
        *(float *)(ctx + 0x63e8) = nyq * g_wma_const_340054;
        if (*(float *)(ctx + 0x24) >= g_wma_const_340060) *(u32 *)(ctx + 0x63f4) = 3;
        return 0;
    } else if (sr >= 8000) {
        if (*(float *)(ctx + 0x24) <= g_wma_const_340064) {
            scale = g_wma_const_34001c;
        } else if (*(float *)(ctx + 0x24) > g_wma_const_340068) {
            *(u32 *)(ctx + 0x20) = 0;
            return 0;
        } else {
            scale = g_wma_const_34006c;
        }
    } else {
        return 0x80000029u;
    }

    *(float *)(ctx + 0x63e8) = nyq * scale;
    return 0;
}

// @target 0x8832d7b8 0x1b8 wma_init_noise_sub_bands
u32 wma_init_noise_sub_bands(u8 *ctx)
{
    if (*(s32 *)(ctx + 0x20) == 0) return 0;

    s32 nsz = *(s32 *)(ctx + 0x64);
    float inv_sr = g_wma_const_340024 / (float)*(s32 *)(ctx + 0x38);
    s32 flen2 = *(s32 *)(ctx + 0x6c);
    float cutoff = *(float *)(ctx + 0x63e8);

    { s32 k; for (k = 0; k < nsz; k++) {
        s32 nb = *(s32 *)(ctx + 0x6180 + k * 4);
        const s32 *bands = (const s32 *)(ctx + 0x6194 + k * 0x74);
        *(s32 *)(ctx + 0x63f8 + k * 4) = nb - 1;
        s32 target = (s32)(cutoff * (float)(flen2 / (1 << (k & 31))) * inv_sr + g_wma_const_34001c);
        { s32 i; for (i = 1; i < nb; i++) {
            if (bands[i] > target) {
                *(s32 *)(ctx + 0x63f8 + k * 4) = i - 1;
                break;
            }
        } }
        if (*(s32 *)(ctx + 0x63f8 + k * 4) < 1) return 0x8000001fu;
    } }
    *(u32 *)(ctx + 0x63ec) = *(u32 *)(ctx + 0x63f8);
    return 0;
}

// @target 0x8832d970 0x234 wma_resample_lpc_weights
u32 wma_resample_lpc_weights(u8 *ch)
{
    if (*(s16 *)(ch + 0x58) < 1) return 0x80000021u;
    u32 *w = *(u32 **)(ch + 0x30);
    s16 *sz = (s16 *)(*(s16 *)(ch + 0x58) * 2 + *(u32 *)(ch + 0xa4));
    s32 cur = sz[0], prev = sz[-1];
    if (cur == prev) return 0;

    if (prev < cur) {
        s32 fac = cur / prev;
        s32 n = *(s16 *)(ch + 0x5c) / fac;
        { s32 i; for (i = n - 1; i >= 0; i--) {
            u32 v = w[i];
            { s32 k; for (k = 0; k < fac; k++) w[i * fac + k] = v; }
        } }
    } else {
        s32 fac = prev / cur;
        s32 n = *(s16 *)(ch + 0x5c);
        { s32 i; for (i = 0; i < n; i++) w[i] = w[i * fac]; }
    }
    return 0;
}

// @target 0x8832f3cc 0x17c wma_lsp_to_lpc_combine
void wma_lsp_to_lpc_combine(const s32 *p, const s32 *q, s32 *lpc)
{
    { s32 i; for (i = 1; i <= 5; i++) {
        lpc[i - 1]  = -(q[i] >> 1) - (p[i] >> 1);
        lpc[10 - i] =  (q[i] >> 1) - (p[i] >> 1);
    } }
}

// @target 0x8832f548 0x4c8 wma_poly_convolve_odd
void wma_poly_convolve_odd(const s32 *a, s32 na, const s32 *b, s32 nb, s32 *out, s32 *out_n)
{
    s32 tmp[8];
    s32 lim = (na < nb) ? na : nb;
    { s32 i; for (i = 0; i < lim; i++) {
        s32 acc = 0;
        { s32 j; for (j = 0; j <= i; j++) acc += wma_mul_q30(a[j], b[i - j]); }
        tmp[i] = acc;
    } }
    s32 mid = (na + nb) / 2;
    { s32 i; for (i = na; i < mid; i++) {
        s32 acc = 0;
        { s32 j; for (j = 0; j < na; j++) acc += wma_mul_q30(a[j], b[i - j]); }
        tmp[i] = acc;
    } }
    s32 n = na + nb - 1;
    *out_n = n;
    { s32 i; for (i = 0; i < n / 2; i++) {
        out[i] = tmp[i];
        out[n - 1 - i] = tmp[i];
    } }
    out[n / 2] = tmp[n / 2];
}

// @target 0x8832fa10 0x4a0 wma_poly_convolve_even
void wma_poly_convolve_even(const s32 *a, s32 na, const s32 *b, s32 nb, s32 *out, s32 *out_n)
{
    s32 tmp[8];
    s32 lim = (na < nb) ? na : nb;
    { s32 i; for (i = 0; i < lim; i++) {
        s32 acc = 0;
        { s32 j; for (j = 0; j <= i; j++) acc += wma_mul_q30(a[j], b[i - j]); }
        tmp[i] = acc;
    } }
    s32 mid = (na + nb) / 2;
    { s32 i; for (i = na; i < mid; i++) {
        s32 acc = 0;
        { s32 j; for (j = 0; j < na; j++) acc += wma_mul_q30(a[j], b[i - j]); }
        tmp[i] = acc;
    } }
    s32 n = na + nb - 1;
    *out_n = n;
    { s32 i; for (i = 0; i < n / 2; i++) {
        out[i] = tmp[i];
        out[n - 1 - i] = tmp[i];
    } }
}

// @target 0x8832feb0 0x328 wma_lsp_dequant_polys
void wma_lsp_dequant_polys(const u8 *idx, s32 *p_out, s32 *q_out)
{
    s32 quad[3] = { 0x40000000, 0, 0x40000000 };
    s32 poly[8];
    s32 len = 2;

    poly[0] = 0x08000000;
    poly[1] = 0x08000000;
    quad[1] = g_wma_lsp_codebook[idx[0]];
    wma_poly_convolve_even(quad, 3, poly, 2, poly, &len);
    { s32 i; for (i = 2; i < 10; i += 2) {
        quad[1] = g_wma_lsp_codebook[i * 16 + idx[i]];
        wma_poly_convolve_even(quad, 3, poly, len, poly, &len);
    } }
    { s32 i; for (i = 1; i <= 5; i++) p_out[i] = poly[i]; }

    poly[0] = 0x08000000;
    poly[1] = g_wma_lsp_codebook1[idx[1]] >> 3;
    poly[2] = 0x08000000;
    len = 3;
    { s32 i; for (i = 3; i < 10; i += 2) {
        quad[1] = g_wma_lsp_codebook[i * 16 + idx[i]];
        wma_poly_convolve_odd(quad, 3, poly, len, poly, &len);
    } }
    { s32 i; for (i = 1; i <= 5; i++) q_out[i] = poly[i] - poly[i - 1]; }
}

// @target 0x883301d8 0x48 wma_lsp_to_lpc
void wma_lsp_to_lpc(const u8 *lsp_idx, s32 *lpc_out)
{
    s32 p[12], q[12];
    wma_lsp_dequant_polys(lsp_idx, p, q);
    wma_lsp_to_lpc_combine(p, q, lpc_out);
}

static void wma_eval_4pt_sym(u32 *out, s32 half, s32 idx,
                             s32 t0r, s32 t0i, s32 t1r, s32 t1i,
                             s32 t2r, s32 t2i, s32 t3r, s32 t3i)
{
    out[idx]              = wma_inv_hypot_q30((t1r + t0r + t2r + t3r) >> 1, (t1i + t0i + t2i + t3i) >> 1);
    out[half - idx]       = wma_inv_hypot_q30(((t0i - t1r) - t2i + t3r) >> 1, ((t1i + t0r) - t2r - t3i) >> 1);
    out[half + idx]       = wma_inv_hypot_q30(((-t0i - t1r) + t2i + t3r) >> 1, ((t0r - t1i) - t2r + t3i) >> 1);
    out[half * 2 - idx]   = wma_inv_hypot_q30(((t0i - t1i) + t2i - t3i) >> 1, ((t1r - t0r) - t2r + t3r) >> 1);
}

// @target 0x88330220 0x423c wma_lpc_to_spectrum_weights
u32 wma_lpc_to_spectrum_weights(u8 *ctx, const s32 *lpc_in, u8 *ch)
{
    s32 a[10];
    u32 *out = *(u32 **)(ch + 0x30);
    s32 n = (*(s32 *)(ctx + 0x50) == 0) ? *(s32 *)(ctx + 0x70) : (s32)*(s16 *)(ch + 0x5c);
    if ((u32)(n - 0x40) > 0x7c0u) return 0x8000001eu;

    { s32 i; for (i = 0; i < 10; i++) a[i] = -(lpc_in[i] >> 2); }

    s32 half = n >> 1, q = n >> 2, o = n >> 3, s16_n = n >> 4;
    s32 c0 = 0x02000000 + a[7];
    s32 d0 = 0x02000000 - a[7];
    s32 s3_p = wma_mul_q30(a[3], 0x5a827980);
    s32 s5_p = wma_mul_q30(a[5], 0x5a827980);
    s32 s4_p = wma_mul_q30(a[4], 0x5a827980);
    s32 s6_p = wma_mul_q30(a[6], 0x5a827980);

    /* Special angles: 0, pi/4, pi/2, 3*pi/4 */
    {
        s32 r0 = c0 + a[3] + (a[1] + a[9]) + a[5] + (a[0] + a[8]) + a[4] + a[6] + a[2];
        s32 u = wma_mul_q30((a[0] + a[8]) - (a[4] - a[6]) - a[2], 0x2d413cc0);
        s32 v = wma_mul_q30((a[0] + a[8]) - (a[4] + a[6]) + a[2], 0x2d413cc0);
        out[0]       = wma_inv_hypot_q30(r0, 0);
        out[q]       = wma_inv_hypot_q30((c0 - a[3]) + u, ((a[1] + a[9]) - a[5]) + v);
        out[q * 2]   = wma_inv_hypot_q30((c0 + a[3]) - (a[1] + a[9] + a[5]), ((a[0] + a[8]) + (a[4] - a[6])) - a[2]);
        out[q * 3]   = wma_inv_hypot_q30((c0 - a[3]) - u, (a[5] - (a[1] + a[9])) + v);
    }

    /* Angles at n/16, n/8, 3n/16 */
    {
        s32 t0r = wma_mul_q30((a[0] + a[8]) + s4_p, 0x3248d360) + wma_mul_q30(a[0] - a[8], 0x4b418ba0);
        s32 t0i = wma_mul_q30((a[0] + a[8]) + s4_p, 0x4b418ba0) - wma_mul_q30(a[0] - a[8], 0x3248d360);
        s32 t1r = wma_mul_q30((a[1] + a[9]) + s5_p, 0x22a2f501) + wma_mul_q30(a[1] - a[9], 0x539eba39);
        s32 t1i = wma_mul_q30((a[1] + a[9]) + s5_p, 0x539eba39) - wma_mul_q30(a[1] - a[9], 0x22a2f501);
        s32 t2r = wma_mul_q30(a[2] + s6_p, 0x11a855d8) + wma_mul_q30(a[2], 0x58c54292);
        s32 t2i = wma_mul_q30(a[2] + s6_p, 0x58c54292) - wma_mul_q30(a[2], 0x11a855d8);
        wma_eval_4pt_sym(out, half, s16_n, t0r, t0i, t1r, t1i, t2r, t2i, (c0 + s3_p) + d0, (c0 + s3_p) - d0);
    }
    {
        s32 sn = 0x187de2a0, cs = 0x3b20d780;
        s32 s2 = wma_mul_q30(cs, sn) * 2;
        s32 c2 = 0x3fffffff - wma_mul_q30(sn, sn) * 2;
        s32 s3 = wma_mul_q30(sn, c2) + wma_mul_q30(cs, s2);
        s32 c3 = wma_mul_q30(cs, c2) - wma_mul_q30(sn, s2);
        s32 t0r = wma_mul_q30((a[0] - a[8]) + a[4], 0x22a2f4e0) + wma_mul_q30((a[0] - a[8]) - a[4], 0x539eba20);
        s32 t0i = wma_mul_q30((a[0] - a[8]) + a[4], 0x539eba20) - wma_mul_q30((a[0] - a[8]) - a[4], 0x22a2f4e0);
        s32 t1r = wma_mul_q30(c2 - s2, (a[1] - a[9]) + a[5]) + wma_mul_q30(c2 + s2, (a[1] - a[9]) - a[5]);
        s32 t1i = wma_mul_q30(c2 + s2, (a[1] - a[9]) + a[5]) - wma_mul_q30(c2 - s2, (a[1] - a[9]) - a[5]);
        s32 t2r = wma_mul_q30(c3 - s3, a[2] + a[6]) + wma_mul_q30(c3 + s3, a[2] - a[6]);
        s32 t2i = wma_mul_q30(c3 + s3, a[2] + a[6]) - wma_mul_q30(c3 - s3, a[2] - a[6]);
        wma_eval_4pt_sym(out, half, o, t0r, t0i, t1r, t1i, t2r, t2i, 2 * d0, 2 * a[3]);
    }
    {
        s32 t0r = wma_mul_q30(a[0] - a[8], 0x11a855c0) + wma_mul_q30((a[0] + a[8]) - s4_p, 0x58c542c0);
        s32 t0i = wma_mul_q30(a[0] - a[8], 0x58c542c0) - wma_mul_q30((a[0] + a[8]) - s4_p, 0x11a855c0);
        s32 t1r = wma_mul_q30(a[1] - a[9], -0x22a2f513) + wma_mul_q30((a[1] + a[9]) - s5_p, 0x539eba29);
        s32 t1i = wma_mul_q30(a[1] - a[9], 0x539eba29) - wma_mul_q30((a[1] + a[9]) - s5_p, -0x22a2f513);
        s32 t2r = wma_mul_q30(a[2], -0x4b418bca) + wma_mul_q30(a[2] - s6_p, 0x3248d33c);
        s32 t2i = wma_mul_q30(a[2], 0x3248d33c) - wma_mul_q30(a[2] - s6_p, -0x4b418bca);
        wma_eval_4pt_sym(out, half, o + s16_n, t0r, t0i, t1r, t1i, t2r, t2i, d0 + (c0 - s3_p), d0 - (c0 - s3_p));
    }

    const float *sc = g_wma_sincos_ptrs[n >> 7];
    s32 step_4 = (s32)(sc[11] * g_wma_const_340078) << 1;
    s32 step_1 = (s32)(sc[10] * g_wma_const_340078);
    s32 s_cur = (s32)(sc[4] * g_wma_const_340078);
    s32 c_cur = (s32)(sc[5] * g_wma_const_340078);
    s32 s4_cur = (s32)(sc[11] * g_wma_const_340078);
    s32 c4_cur = (s32)(sc[12] * g_wma_const_340078);
    s32 s_prev = 0, c_prev = 0x3fffffff;
    s32 s4_prev = 0, c4_prev = 0x3fffffff;

    { s32 k; for (k = 1; k < s16_n; k++) {
        s32 s4 = s4_cur, c4 = c4_cur;
        s32 s8 = wma_mul_q30(c4, s4) * 2;
        s32 c8 = 0x3fffffff - wma_mul_q30(s4, s4) * 2;
        s32 u0 = s4 + c4, v0 = s4 - c4, u1 = c8 + s8, v1 = s8 - c8;

        s32 b3_0 = wma_mul_q30(u1, a[7]), b3_1 = wma_mul_q30(u0, a[3]);
        s32 b3_2 = wma_mul_q30(v1, a[7]), b3_3 = wma_mul_q30(v0, a[3]);
        s32 b1_0 = wma_mul_q30(u1, a[9]), b1_1 = wma_mul_q30(u0, a[5]);
        s32 b1_2 = wma_mul_q30(v1, a[9]), b1_3 = wma_mul_q30(v0, a[5]);
        s32 b0_0 = wma_mul_q30(u1, a[8]), b0_1 = wma_mul_q30(u0, a[4]);
        s32 b0_2 = wma_mul_q30(v1, a[8]), b0_3 = wma_mul_q30(v0, a[4]);
        s32 b2_0 = wma_mul_q30(u0, a[6]), b2_1 = wma_mul_q30(v0, a[6]);

        const s32 ang_s[4] = {
            s_cur,
            wma_mul_q30(0x187de2a0, c_cur) - wma_mul_q30(0x3b20d780, s_cur),
            wma_mul_q30(0x187de2a0, c_cur) + wma_mul_q30(0x3b20d780, s_cur),
            wma_mul_q30(0x2d413cc0, c_cur) - wma_mul_q30(0x2d413cc0, s_cur)
        };
        const s32 ang_c[4] = {
            c_cur,
            wma_mul_q30(0x3b20d780, c_cur) + wma_mul_q30(0x187de2a0, s_cur),
            wma_mul_q30(0x3b20d780, c_cur) - wma_mul_q30(0x187de2a0, s_cur),
            wma_mul_q30(0x2d413cc0, c_cur) + wma_mul_q30(0x2d413cc0, s_cur)
        };
        const s32 idxs[4] = { k, o - k, o + k, q - k };
        const s32 p0a[4] = { a[0]+b0_0+b0_1, a[0]+b0_2+b0_1, a[0]-b0_0-b0_3, a[0]-b0_2+b0_3 };
        const s32 p0b[4] = { a[0]-b0_2-b0_3, a[0]-b0_0+b0_3, a[0]+b0_2-b0_1, a[0]+b0_0-b0_1 };
        const s32 p1a[4] = { a[1]+b1_0+b1_1, a[1]+b1_2+b1_1, a[1]-b1_0-b1_3, a[1]-b1_2+b1_3 };
        const s32 p1b[4] = { a[1]-b1_2-b1_3, a[1]-b1_0+b1_3, a[1]+b1_2-b1_1, a[1]+b1_0-b1_1 };
        const s32 p2a[4] = { a[2]+b2_0,      a[2]+b2_0,      a[2]-b2_1,      a[2]+b2_1 };
        const s32 p2b[4] = { a[2]-b2_1,      a[2]+b2_1,      a[2]-b2_0,      a[2]-b2_0 };
        const s32 p3a[4] = { 0x2000000+b3_0+b3_1, 0x2000000+b3_2+b3_1, 0x2000000-b3_0-b3_3, 0x2000000-b3_2+b3_3 };
        const s32 p3b[4] = { 0x2000000-b3_2-b3_3, 0x2000000-b3_0+b3_3, 0x2000000+b3_2-b3_1, 0x2000000+b3_0-b3_1 };

        { s32 q_i; for (q_i = 0; q_i < 4; q_i++) {
            s32 si = ang_s[q_i], ci = ang_c[q_i];
            s32 s2 = wma_mul_q30(ci, si) * 2;
            s32 c2 = 0x3fffffff - wma_mul_q30(si, si) * 2;
            s32 s3 = wma_mul_q30(si, c2) + wma_mul_q30(ci, s2);
            s32 c3 = wma_mul_q30(ci, c2) - wma_mul_q30(si, s2);

            s32 t0r = wma_mul_q30(ci - si, p0a[q_i]) + wma_mul_q30(ci + si, p0b[q_i]);
            s32 t0i = wma_mul_q30(ci + si, p0a[q_i]) - wma_mul_q30(ci - si, p0b[q_i]);
            s32 t1r = wma_mul_q30(c2 - s2, p1a[q_i]) + wma_mul_q30(c2 + s2, p1b[q_i]);
            s32 t1i = wma_mul_q30(c2 + s2, p1a[q_i]) - wma_mul_q30(c2 - s2, p1b[q_i]);
            s32 t2r = wma_mul_q30(c3 - s3, p2a[q_i]) + wma_mul_q30(c3 + s3, p2b[q_i]);
            s32 t2i = wma_mul_q30(c3 + s3, p2a[q_i]) - wma_mul_q30(c3 - s3, p2b[q_i]);
            wma_eval_4pt_sym(out, half, idxs[q_i], t0r, t0i, t1r, t1i, t2r, t2i,
                             p3a[q_i] + p3b[q_i], p3a[q_i] - p3b[q_i]);
        } }

        s32 ns  = s_prev  + wma_mul_q30(step_1, c_cur);
        s32 nc  = c_prev  - wma_mul_q30(step_1, s_cur);
        s32 ns4 = s4_prev + wma_mul_q30(step_4, c4_cur);
        s32 nc4 = c4_prev - wma_mul_q30(step_4, s4_cur);
        s_prev = s_cur;   c_prev = c_cur;   s_cur = ns;   c_cur = nc;
        s4_prev = s4_cur; c4_prev = c4_cur; s4_cur = ns4; c4_cur = nc4;
    } }

    s32 sub_n = *(s16 *)(ch + 0x5c);
    u32 max_v = 0;
    { s32 i; for (i = 0; i < sub_n; i++) {
        if (out[i] > max_v) max_v = out[i];
    } }
    float *fout = *(float **)(ch + 0x70);
    { s32 i; for (i = 0; i < sub_n; i++) {
        fout[i] = (float)out[i] * g_wma_const_34007c;
    } }
    if (max_v == 0) return 0x8000001eu;
    *(float *)(ch + 0x74) = (float)max_v * g_wma_const_34007c;
    return 0;
}
