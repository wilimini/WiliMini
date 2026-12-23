#include "me_types.h"

extern void sas_fn_25b5c(void *dst, u32 val, u32 len);
extern s32  sas_fn_270a8(void *ctx, s32 subfrm_size);
extern s32  wma_update_subframe_config(u8 *ctx);
extern s32  sas_fn_2804c(void *ctx);
extern void sas_fn_2b528(void *ctx, void *ch, s32 is_ms);
extern s32  sas_fn_2b684(void *ctx);
extern s32  sas_fn_2b8fc(void *ctx);
extern s32  sas_flt_2bdb8(void *ctx);
extern s32  sas_fn_2cc58(const void *huff, void *bs, u32 *out_bits, s32 *out_sym, s32 flg);
extern u32  sas_fn_2b414(void *ctx, void *ch, s32 count);

extern const float *g_wma_sincos_ptrs[];  /* @ 0x003694fc */
extern const float  g_wma_pow10_tbl1[];   /* @ 0x003694f8 */
extern const float  g_wma_pow10_tbl2[];   /* @ 0x00369740 */
extern const float  g_wma_pow10_mod20[20]; /* @ 0x0035cc1c */
extern const u32  g_wma_bit_masks[];    /* @ 0x0035cc6c */
extern const u8   g_wma_huff_bark[];    /* @ 0x0035fcf0 */
extern const float  g_wma_const_340024;   /* @ 0x00340024 */
extern const float  g_wma_const_34002c;   /* @ 0x0034002c */
extern const float  g_wma_const_340030;   /* @ 0x00340030 */
extern const float  g_wma_const_340034;   /* @ 0x00340034 */

// @target 0x8832934c 0x48 wma_subframe_overlap_bounds
void wma_subframe_overlap_bounds(s16 prev, s16 cur, s16 *out0, s16 *out1)
{
    if (prev < cur) {
        *out0 = (s16)((cur - prev) / 2);
        *out1 = (s16)((cur + prev) / 2);
    } else {
        *out0 = 0;
        *out1 = cur;
    }
}

// @target 0x88329394 0x54 wma_subframe_advance_bounds
void wma_subframe_advance_bounds(s16 prev, s16 cur, s16 base, s16 *out0, s16 *out1)
{
    if (cur < prev) {
        *out0 = (s16)(base + (prev - cur) / 2);
        *out1 = (s16)(base + (prev + cur) / 2);
    } else {
        *out0 = base;
        *out1 = (s16)(base << 1);
    }
}

// @target 0x883293e8 0x1e0 wma_set_window_sin_cos
u32 wma_set_window_sin_cos(u8 *ctx)
{
    s16 n = *(s16 *)(ctx + 0xa624);
    u8 *ch_base = *(u8 **)(ctx + 0x9c);
    { s16 i; for (i = 0; i < n; i++) {
        s16 ch_id = *(s16 *)(ctx + 0xa626 + i * 2);
        u8 *ch = ch_base + ch_id * 0xb0;
        s32 w = *(s16 *)(ch + 0x62);
        if (*(s16 *)(ch + 0x60) < w) w = *(s16 *)(ch + 0x60);
        if ((u32)(w - 0x40) > 0x7c0u) return 0x80000003u;
        const float *sc = g_wma_sincos_ptrs[w >> 7];
        *(float *)(ch + 0x44) = sc[0];
        *(float *)(ch + 0x48) = sc[1];
        *(float *)(ch + 0x4c) = -sc[0];
        *(float *)(ch + 0x50) = sc[1];
        *(float *)(ch + 0x54) = sc[8] + sc[8];
    } }
    return 0;
}

// @target 0x883295c8 0x54 wma_set_escape_bits
void wma_set_escape_bits(u8 *ctx, s32 qstep)
{
    u32 bits = 13;
    if (qstep >= 45) bits = 9;
    else if (qstep >= 40) bits = 10;
    else if (qstep >= 32) bits = 11;
    else if (qstep >= 15) bits = 12;
    *(u32 *)(ctx + 0x2c) = bits;
}

// @target 0x88329c80 0x110 wma_pow10_fallback
float wma_pow10_fallback(u32 idx)
{
    float acc = g_wma_const_340024;
    u32 q = idx / 20u;
    { u32 i; for (i = 0; i < q; i++) acc *= g_wma_const_340034; }
    return acc * g_wma_pow10_mod20[idx % 20u];
}

// @target 0x8832961c 0xc0 wma_pow10_quant_step
float wma_pow10_quant_step(s32 idx)
{
    if (idx < 0x12) {
        if (idx < 0) {
            return g_wma_const_34002c / (float)(1 << (((-idx >> 3) + 1) & 31));
        }
        return g_wma_const_340030 * (float)(1 << (((idx >> 3) + 1) & 31));
    }
    if (idx > 0x91) {
        return wma_pow10_fallback((u32)idx);
    }
    return g_wma_pow10_tbl1[idx] * g_wma_pow10_tbl2[idx >> 3];
}

// @target 0x883296dc 0x2c8 wma_calc_pcm_output_len
u32 wma_calc_pcm_output_len(u8 *ctx)
{
    u8 *ch_base = *(u8 **)(ctx + 0x9c);
    u32 nch = *(u16 *)(ctx + 0x1c);
    s32 all_coded = (**(s8 **)(ch_base + 0xac) != 0);
    { u32 i; for (i = 0; i < nch; i++) {
        if (*(s32 *)(ch_base + i * 0xb0 + 0x28) == 0) all_coded = 0;
    } }

    s32 out_len;
    if (all_coded) {
        s32 all_zero = 1;
        { u32 i; for (i = 0; i < nch; i++) {
            if (*(s32 *)(ch_base + i * 0xb0 + 0x2c) != 0) all_zero = 0;
        } }
        if (all_zero) {
            out_len = *(s32 *)(ctx + 0xa60c);
        } else {
            s16 *p = *(s16 **)(ch_base + 0xa4);
            s16 b0 = 0, b1 = 0;
            wma_subframe_overlap_bounds(p[-1], p[0], &b0, &b1);
            out_len = (*(s32 *)(ctx + 0xa610) / 2 + b1) - p[0] / 2;
        }
    } else {
        s16 *p = *(s16 **)(ch_base + 0xa4);
        s16 b0 = 0, b1 = 0;
        wma_subframe_overlap_bounds(p[-1], p[0], &b0, &b1);
        out_len = (*(s32 *)(ctx + 0xa610) / 2 + b1) - p[0] / 2;
    }

    if (out_len < 0) return 0x8000001au;

    s32 *dst = (s32 *)(ctx + 0x63d8);
    { u32 i; for (i = 0; i < nch; i++) dst[i] = out_len; }
    if (*(s32 *)(ctx + 0x34) == 3) *(u32 *)(ctx + 0x34) = 1;
    return 0;
}

// @target 0x883299a4 0x2dc wma_stereo_ms_decode
u32 wma_stereo_ms_decode(u8 *ctx, s32 skip)
{
    s16 n = *(s16 *)(ctx + 0xa624);
    u8 *ch_base = *(u8 **)(ctx + 0x9c);
    s32 all_silent = 1;
    { s16 i; for (i = 0; i < n; i++) {
        s16 ch_id = *(s16 *)(ctx + 0xa626 + i * 2);
        if (*(s32 *)(ch_base + ch_id * 0xb0 + 0x28) != 0) all_silent = 0;
    } }
    if (skip != 0 || *(s32 *)(ch_base + 0x40) == 0 || all_silent) return 0;
    if (*(s16 *)(ctx + 0x1c) != 2) return 0x8000001bu;

    *(u32 *)(ch_base + 0x28) = 1;
    *(u32 *)(ch_base + 0xd8) = 1;
    float *pl = *(float **)(ch_base + 0x34);
    float *pr = *(float **)(ch_base + 0xe4);
    s32 len = *(s16 *)(ch_base + 0x5e);
    { s32 i; for (i = 0; i < len; i++) {
        float l = pl[i], r = pr[i];
        pl[i] = l + r;
        pr[i] = l - r;
    } }
    return 0;
}

// @target 0x88329de0 0x18 wma_bs_reset
void wma_bs_reset(u8 *bs)
{
    *(u32 *)(bs + 0x1c) = 0;
    *(u32 *)(bs + 0x20) = 0;
    *(u32 *)(bs + 0x24) = 0;
    *(u32 *)(bs + 0x28) = 0;
    *(u32 *)(bs + 0x2c) = 0;
}

// @target 0x88329d90 0x50 wma_bs_init
void wma_bs_init(u32 *bs, u8 *ctx)
{
    bs[0xc] = 0xf;
    bs[2] = 0; bs[3] = 0; bs[5] = 0;
    bs[0] = 0;
    bs[0xe] = 1;
    bs[0xd] = *(u32 *)(ctx + 0x48);
    bs[1] = (u32)ctx;
    bs[4] = 0; bs[6] = 0;
    wma_bs_reset((u8 *)bs);
}

// @target 0x8832a0a0 0xc wma_bs_underflow_err
s32 wma_bs_underflow_err(void)
{
    return (s32)0x80000001u;
}

static inline s32 wma_bs_refill(u8 *bs, u32 need)
{
    u32 bits = *(u32 *)(bs + 0x24);
    if (bits < need) {
        u32 rbits = *(u32 *)(bs + 0x2c);
        if (rbits != 0) {
            u32 take = 32u - bits;
            if (rbits <= take) take = rbits;
            rbits -= take;
            bits += take;
            *(u32 *)(bs + 0x20) = (*(u32 *)(bs + 0x20) << (take & 31u)) |
                                  (*(u32 *)(bs + 0x28) >> (rbits & 31u));
            *(u32 *)(bs + 0x28) &= (1u << (rbits & 31u)) - 1u;
            *(u32 *)(bs + 0x2c) = rbits;
            *(u32 *)(bs + 0x24) = bits;
        }
        s32 rem = *(s32 *)(bs + 0x1c);
        while (bits < 25u && rem != 0) {
            u8 *p = *(u8 **)(bs + 0x18);
            *(u32 *)(bs + 0x20) = (*(u32 *)(bs + 0x20) << 8) | *p++;
            *(u8 **)(bs + 0x18) = p;
            rem--;
            bits += 8u;
            *(s32 *)(bs + 0x1c) = rem;
            *(u32 *)(bs + 0x24) = bits;
        }
        if (bits < need) return wma_bs_underflow_err();
    }
    return 0;
}

// @target 0x88329df8 0x158 wma_bs_peek_bits
s32 wma_bs_peek_bits(u8 *bs, u32 nbits, u32 *out)
{
    s32 ret = wma_bs_refill(bs, nbits);
    if (ret < 0) return ret;
    u32 bits = *(u32 *)(bs + 0x24);
    *out = (*(u32 *)(bs + 0x20) >> ((bits - nbits) & 31u)) << ((0u - nbits) & 31u);
    return 0;
}

// @target 0x88329f50 0x150 wma_bs_ensure_bits
s32 wma_bs_ensure_bits(u8 *bs, u32 nbits)
{
    if (nbits > 0x38u) return (s32)0x80000017u;
    u32 b1 = *(u32 *)(bs + 0x24);
    u32 b2 = *(u32 *)(bs + 0x2c);
    s32 rem = *(s32 *)(bs + 0x1c);
    if (b1 + b2 + (u32)rem * 8u < nbits) {
        while (b1 < 25u && rem != 0) {
            u8 *p = *(u8 **)(bs + 0x18);
            *(u32 *)(bs + 0x20) = (*(u32 *)(bs + 0x20) << 8) | *p++;
            *(u8 **)(bs + 0x18) = p;
            rem--; b1 += 8u;
            *(s32 *)(bs + 0x1c) = rem;
            *(u32 *)(bs + 0x24) = b1;
        }
        if (b1 < 25u && rem != 0) return (s32)0x80000017u;
        *(u32 *)(bs + 0x28) = 0;
        while (rem != 0) {
            u8 *p = *(u8 **)(bs + 0x18);
            *(u32 *)(bs + 0x28) = (*(u32 *)(bs + 0x28) << 8) | *p++;
            *(u8 **)(bs + 0x18) = p;
            rem--; b2 += 8u;
            *(s32 *)(bs + 0x1c) = rem;
            *(u32 *)(bs + 0x2c) = b2;
        }
        if (b2 > 24u) return (s32)0x80000017u;
        return wma_bs_underflow_err();
    }
    return 0;
}

// @target 0x8832a0ac 0x188 wma_bs_get_bits
s32 wma_bs_get_bits(u8 *bs, u32 nbits, u32 *out)
{
    if (nbits >= 25u) return (s32)0x80000014u;
    s32 ret = wma_bs_refill(bs, nbits);
    if (ret < 0) return ret;
    u32 bits = *(u32 *)(bs + 0x24) - nbits;
    *(u32 *)(bs + 0x24) = bits;
    *out = (*(u32 *)(bs + 0x20) >> (bits & 31u)) & g_wma_bit_masks[nbits];
    return 0;
}

// @target 0x8832a234 0x44 wma_frame_size_for_srate
u32 wma_frame_size_for_srate(s32 srate, s32 version)
{
    if (version == 0) return 0;
    if (srate <= 11025) return 0x200;
    if (srate <= 16000) return 0x200;
    if (srate <= 22050) return 0x400;
    return 0x800;
}

// @target 0x8832a278 0x128 wma_init_subframe_queue
u32 wma_init_subframe_queue(u8 *ctx)
{
    if (*(s32 *)(ctx + 0x4c) != 0 && *(s32 *)(ctx + 0x58) < 2) return 0x80000010u;
    s32 mode = *(s32 *)(ctx + 0xa7ac);
    if (mode == 0) return 0;
    if (mode != 1) {
        if (mode != 2) return 0x80000010u;
        if (*(s32 *)(ctx + 0x4c) != 0) {
            s16 s1 = *(s16 *)(ctx + 0xa844);
            s16 s0 = *(s16 *)(ctx + 0xa840);
            if (s0 == 0 || s1 == 0 ||
                s0 < *(s32 *)(ctx + 0x60) || s0 > *(s32 *)(ctx + 0x70) ||
                s1 < *(s32 *)(ctx + 0x60) || s1 > *(s32 *)(ctx + 0x70)) {
                return 0x80000010u;
            }
            s32 nch = *(u16 *)(ctx + 0x1c);
            u8 *ch = *(u8 **)(ctx + 0x9c);
            { s32 i; for (i = 0; i < nch; i++, ch += 0xb0) {
                if (*(s16 *)(ch + 0x58) != 0) return 0x80000010u;
                s16 *p = *(s16 **)(ch + 0xa4);
                u16 *q = *(u16 **)(ch + 0xa8);
                p[-1] = s0;
                p[0] = s1;
                q[0] = 0;
                *(s16 *)(ch + 0x78) = 1;
            } }
        }
    }
    *(u32 *)(ctx + 0xa7ac) = 0;
    return 0;
}

// @target 0x8832a3a0 0xabc wma_decode_subframe_header
s32 wma_decode_subframe_header(u8 *ctx)
{
    s32 ret = 0;
    u32 val = 0;
    s32 sub_size = *(s32 *)(ctx + 0x70);
    s16 *cur_ch = (s16 *)(ctx + 0xa7c0);
    u8 *bs = ctx + 0xa7d0;

    while (*(s32 *)(ctx + 0xa7a8) != 10) {
        switch (*(s32 *)(ctx + 0xa7a8)) {
        case 0: {
            if (*(s32 *)(ctx + 0x4c) != 0) {
                u32 max_s = *(u32 *)(ctx + 0x58);
                u32 l1 = 0, l2 = 0;
                if (max_s > 1u) for (l1 = 1; (max_s >> l1) > 1u; l1++) {}
                if (l1 > 1u) for (l2 = 1; (l1 >> l2) > 1u; l2++) {}
                ret = wma_bs_get_bits(bs, l2 + 1, &val);
                if (ret < 0) return ret;
                sub_size = *(s32 *)(ctx + 0x70) / (1 << (val & 31u));
                if (sub_size < *(s32 *)(ctx + 0x60) || sub_size > *(s32 *)(ctx + 0x70))
                    return (s32)0x80000023u;
            }
            u16 nch = *(u16 *)(ctx + 0x1c);
            *(u16 *)(ctx + 0xa624) = nch;
            { u16 i; for (i = 0; i < nch; i++) *(u16 *)(ctx + 0xa626 + i * 2) = i; }

            ret = sas_fn_270a8(ctx, sub_size);
            if (ret < 0) return ret;
            ret = wma_update_subframe_config(ctx);
            if (ret < 0) return ret;
            ret = sas_fn_2804c(ctx);
            if (ret < 0) return ret;
            *(u32 *)(ctx + 0xa7a8) = 0x33;
            break;
        }
        case 0x33: {
            ret = wma_bs_ensure_bits(bs, (u32)*(u16 *)(ctx + 0x1c) + 1u);
            if (ret < 0) return ret;
            s32 all_silent;
            if (*(s16 *)(ctx + 0x1c) == 1) {
                ret = wma_bs_get_bits(bs, 1, &val);
                if (ret < 0) return ret;
                u8 *ch = *(u8 **)(ctx + 0x9c);
                *(u32 *)(ch + 0x40) = 0;
                *(u32 *)(ch + 0x28) = val;
                all_silent = (val == 0);
            } else {
                ret = wma_bs_get_bits(bs, 1, &val);
                if (ret < 0) return ret;
                u8 *ch = *(u8 **)(ctx + 0x9c);
                *(u32 *)(ch + 0xf0) = val;
                *(u32 *)(ch + 0x40) = val;
                ret = wma_bs_get_bits(bs, 1, &val);
                if (ret < 0) return ret;
                *(u32 *)(ch + 0x28) = val;
                ret = wma_bs_get_bits(bs, 1, &val);
                if (ret < 0) return ret;
                *(u32 *)(ch + 0xd8) = val;
                all_silent = (*(s32 *)(ch + 0x28) == 0 && val == 0);
                sas_fn_2b528(ctx, ch + 0xb0, *(s32 *)(ch + 0x40) == 1);
            }
            *(u32 *)(ctx + 0x90) = 1;
            if (all_silent) {
                if (*(s32 *)(ctx + 0x84) == 0) {
                    *cur_ch = 0;
                    while (*cur_ch < *(s16 *)(ctx + 0xa624)) {
                        u8 *ch = *(u8 **)(ctx + 0x9c) + *(s16 *)(ctx + 0xa626 + (*cur_ch) * 2) * 0xb0;
                        **(u8 **)(ch + 0xac) = (*(s16 *)(ch + 0x58) < 1) ? 1 : 0;
                        (*cur_ch)++;
                    }
                    *cur_ch = 0;
                    ret = sas_fn_2b684(ctx);
                    if (ret < 0) return ret;
                }
                *(u32 *)(ctx + 0xa7a8) = 10;
                return ret;
            }
            *(u32 *)(ctx + 0xa7a8) = 4;
            break;
        }
        case 4: {
            extern s32 wma_decode_quant_step(u8 *ctx);
            ret = wma_decode_quant_step(ctx);
            if (ret < 0) return ret;
            wma_set_escape_bits(ctx, *(s32 *)(ctx + 0x90));
            *cur_ch = -1;
            *(u32 *)(ctx + 0xa7a8) = 5;
            /* fall through */
        }
        case 5:
            *(u16 *)(ctx + 0xa7c2) = *(u16 *)(ctx + 0x63ec);
            *(u32 *)(ctx + 0xa7a8) = 6;
            *cur_ch = 0;
            /* fall through */
        case 6:
        case 7:
            if (*(s32 *)(ctx + 0x20) == 1) {
                ret = sas_fn_2b8fc(ctx);
                if (ret < 0) return ret;
            }
            *(u32 *)(ctx + 0xa7a8) = 8;
            /* fall through */
        case 8: {
            ret = wma_bs_ensure_bits(bs, 1);
            if (ret < 0) return ret;
            u8 resamp = 1;
            if (*(s32 *)(ctx + 0x4c) != 0) {
                u32 flg = 1;
                if (*(s16 *)(*(u8 **)(ctx + 0x9c) + 0x78) > 1) {
                    ret = wma_bs_get_bits(bs, 1, &val);
                    if (ret < 0) return ret;
                    flg = val;
                    if (*(s16 *)(*(u8 **)(ctx + 0x9c) + 0x58) == 0 && val != 1)
                        return (s32)0x80000023u;
                }
                resamp = (u8)flg;
            }
            { s16 i; for (i = 0; i < *(s16 *)(ctx + 0xa624); i++) {
                s32 *ch = (s32 *)(*(u8 **)(ctx + 0x9c) + *(s16 *)(ctx + 0xa626 + i * 2) * 0xb0);
                s32 ptr = ch[0xd] + (s16)ch[0x17] * 4 - ch[9] * 4;
                ch[0] = ptr;
                if (ch[9] < 0) return (s32)0x80000023u;
                sas_fn_25b5c((void *)ptr, 0, (u32)(ch[9] * 4));
                *(u8 *)ch[0x2b] = resamp;
            } }
            *cur_ch = 0;
            *(u32 *)(ctx + 0xa7a8) = 9;
            *(u16 *)(ctx + 0xa7c2) = 0;
            /* fall through */
        }
        case 9: {
            if (*(s32 *)(ctx + 0x84) == 1) {
                while (*cur_ch < *(s16 *)(ctx + 0xa624)) {
                    u8 *ch = *(u8 **)(ctx + 0x9c) + *(s16 *)(ctx + 0xa626 + (*cur_ch) * 2) * 0xb0;
                    u8 resamp = **(u8 **)(ch + 0xac);
                    if (*(s32 *)(ch + 0x28) == 0) {
                        if (resamp == 1) {
                            if (*(s32 *)(ctx + 0x94) < 0) return (s32)0x80000023u;
                            sas_fn_25b5c(*(void **)(ch + 4), 0, (u32)(*(s32 *)(ctx + 0x94) << 2));
                            *(u32 *)(ch + 0x3c) = 0;
                        }
                    } else {
                        s32 *bark = *(s32 **)(ch + 4);
                        if (resamp == 1) {
                            while (*(s16 *)(ctx + 0xa7c2) < *(s32 *)(ctx + 0x94)) {
                                s32 sym = 0;
                                ret = sas_fn_2cc58(g_wma_huff_bark, bs, &val, &sym, 0);
                                if (ret < 0) return ret;
                                if (val > 24u) return (s32)0x80000013u;
                                ret = wma_bs_refill(bs, val);
                                if (ret < 0) return ret;
                                *(u32 *)(bs + 0x24) -= val;
                                sym -= 0x3c;
                                if (sym < -0x3c) return (s32)0x80000023u;
                                s16 b = *(s16 *)(ctx + 0xa7c2);
                                s32 prev = (b == 0) ? 0x24 : bark[b - 1];
                                bark[b] = prev + sym;
                                *(s16 *)(ctx + 0xa7c2) = (s16)(b + 1);
                            }
                            *(u16 *)(ctx + 0xa7c2) = 0;
                            *(s32 *)(ctx + 0x54) = *(s16 *)(*(s16 *)(ch + 0x58) * 2 + *(u32 *)(ch + 0xa4));
                        }
                        if (resamp != 0) {
                            s32 nb = *(s32 *)(ctx + 0x94);
                            s32 mx = bark[0];
                            { s32 i; for (i = 1; i < nb; i++) if (bark[i] > mx) mx = bark[i]; }
                            *(s32 *)(ch + 0x3c) = mx;
                        }
                    }
                    (*cur_ch)++;
                }
            } else {
                ret = sas_fn_2b684(ctx);
                if (ret < 0) return ret;
                if (*(s32 *)(ctx + 0x20) == 1) {
                    ret = sas_flt_2bdb8(ctx);
                    if (ret < 0) return ret;
                }
            }
            *(u32 *)(ctx + 0xa7a8) = 10;
            break;
        }
        default:
            return (s32)0x80000023u;
        }
    }
    return ret;
}

// @target 0x8832ae5c 0x90 wma_decode_quant_step
s32 wma_decode_quant_step(u8 *ctx)
{
    u32 val = 0;
    u8 *bs = ctx + 0xa7d0;
    s32 ret = wma_bs_ensure_bits(bs, 0x15);
    if (ret < 0) return ret;
    while ((ret = wma_bs_get_bits(bs, 7, &val)) >= 0) {
        *(s32 *)(ctx + 0x90) += (s32)val;
        if (val != 0x7fu) return ret;
    }
    return ret;
}

// @target 0x8832aeec 0x34 wma_decode_channel_coeffs_if_active
u32 wma_decode_channel_coeffs_if_active(void *ctx, u8 *ch)
{
    if (*(s32 *)(ch + 0x28) == 0) return 0;
    return sas_fn_2b414(ctx, ch, *(s32 *)(ch + 0x24));
}

// @target 0x8832afe8 0x42c wma_decode_run_level
s32 wma_decode_run_level(u8 *ctx, u8 *ch)
{
    u32 val = 0;
    u32 state = *(u32 *)(ctx + 0xa7b0);
    u8 *bs = ctx + 0xa7d0;
    u16 *tree = *(u16 **)(ch + 0x14);
    s32 ret = 0;

    if (state == 0) {
        ret = wma_bs_refill(bs, 23);
        if (ret < 0) return ret;
        u32 bits = *(u32 *)(bs + 0x24);
        u32 peek = *(u32 *)(bs + 0x20) >> ((bits - 23u) & 31u);
        u32 w23 = peek & 0x7fffffu;
        u16 *p = (u16 *)(*(u32 *)(ch + 0x18) + (w23 >> 13) * 2u);
        u32 ent = *p;
        if (!(ent & 0x8000u)) {
            p = (u16 *)((u8 *)tree + ((w23 >> 10) & 6u) + ent * 2u); ent = *p;
            if (!(ent & 0x8000u)) {
                p = (u16 *)((u8 *)tree + ((w23 >> 8) & 6u) + ent * 2u); ent = *p;
                if (!(ent & 0x8000u)) {
                    p = (u16 *)((u8 *)tree + ((w23 >> 6) & 6u) + ent * 2u); ent = *p;
                    if (!(ent & 0x8000u)) {
                        p = (u16 *)((u8 *)tree + ((w23 >> 5) & 2u) + ent * 2u); ent = *p;
                        if (!(ent & 0x8000u)) {
                            p = (u16 *)((u8 *)tree + ((w23 >> 4) & 2u) + ent * 2u); ent = *p;
                            if (!(ent & 0x8000u)) {
                                p = (u16 *)((u8 *)tree + ((w23 >> 3) & 2u) + ent * 2u); ent = *p;
                                if (!(ent & 0x8000u)) {
                                    p = (u16 *)((u8 *)tree + ((w23 >> 2) & 2u) + ent * 2u); ent = *p;
                                    if (!(ent & 0x8000u)) {
                                        p = (u16 *)((u8 *)tree + ((w23 >> 1) & 2u) + ent * 2u); ent = *p;
                                        if (!(ent & 0x8000u)) {
                                            p = (u16 *)((u8 *)tree + (peek & 2u) + ent * 2u); ent = *p;
                                            if (!(ent & 0x8000u)) return (s32)0x80000012u;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        u32 sym = ent & 0x3ffu;
        u32 clen = (ent >> 10) & 0x1fu;
        if (sym > 0x3fbu) sym = p[(ent & 3u) + 1];
        *(u32 *)(bs + 0x24) -= clen;

        if (sym > 1u) {
            *(u32 *)(bs + 0x24) -= 1u;
            *(s32 *)(ctx + 0x18) = -1 - ((s32)((peek << 9) << clen) >> 31);
            *(u32 *)(ctx + 0x10) = *(u16 *)(*(u32 *)(ch + 0x1c) + sym * 2u - 4u);
            *(u32 *)(ctx + 0x14) = *(u16 *)(*(u32 *)(ch + 0x20) + sym * 2u - 4u);
            return 0;
        }
        if (sym == 1u) {
            *(u32 *)(ctx + 0x14) = 0;
            *(s32 *)(ctx + 0x10) = (*(s32 *)(ch + 0x24) - (s32)*(s16 *)(ctx + 0x46)) - 1;
            return 0;
        }
        *(u32 *)(ctx + 0xa7b0) = 5;
        state = 5;
    }

    if (state == 5) {
        ret = wma_bs_get_bits(bs, *(u16 *)(ctx + 0x2c), &val);
        if (ret < 0) return ret;
        *(u32 *)(ctx + 0xa7b0) = 6;
        *(u32 *)(ctx + 0x14) = val;
        state = 6;
    }

    if (state == 6) {
        u32 nb = ((u32)*(u16 *)(ctx + 0x68) + 1u) & 0xffffu;
        ret = wma_bs_get_bits(bs, nb, &val);
        if (ret >= 0) {
            *(u32 *)(ctx + 0x18) = (val & 1u) - 1u;
            *(u32 *)(ctx + 0x10) = (val & (0xffffffffu >> ((0u - nb) & 31u))) >> 1;
            *(u32 *)(ctx + 0xa7b0) = 0;
        }
        return ret;
    }
    return 0;
}
