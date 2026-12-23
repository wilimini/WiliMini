#include "me_types.h"

extern void me_dcache_writeback_range(const void *addr, u32 len);
extern u8  *sas_init_defaults(u8 *ctx);
extern u32  wma_frame_size_for_srate(s32 srate, s32 version);
extern s32  wma_codec_open(u8 *ctx, u32 a1, u32 a2, u16 a3, u32 a4, u16 a5, u32 a6, u32 a7);
extern s32  wma_reset_channel_subframes(u8 *ctx, u8 *ch_arr);
extern u32  wma_decode_channel_coeffs_if_active(void *ctx, u8 *ch);
extern u32  wma_decode_channel_coeffs_stereo(void *ctx, u8 *ch); /* @ 0x8832af20 */
extern void wma_bs_init(u32 *bs, u8 *ctx);
extern s32  wma_init_subframe_queue(u8 *ctx);
extern u32  wma_calc_pcm_output_len(u8 *ctx);
extern void wma_calc_samples_ready(u8 *ctx, s32 *out_ready);
extern void wma_shift_pcm_overlap(u8 *ctx);
extern s32  wma_get_pcm_samples(u8 *ctx, u16 *pcount, u32 *pbuf);
extern s32  wma_decode_subframe_header(u8 *ctx);
extern void wma_check_nonzero_l(const s32 *buf, s32 count, u8 *ch, s32 mode);
extern float  wma_pow10_quant_step(s32 idx);
extern u32  wma_stereo_ms_decode(u8 *ctx, s32 skip);
extern s32  sas_flt_2c6b8(float scale, float *buf, s32 len);
extern s32  wma_decode_run_level(u8 *ctx, u8 *ch);
extern s32  wma_bs_get_bits(u8 *bs, u32 nbits, u32 *out);
extern s32  wma_bs_underflow_err(void);
extern s32  wma_decode_subframe_v1_fast(void *ctx); /* @ 0x88327b30 */
extern void wma_subframe_overlap_bounds(s16 prev, s16 cur, s16 *out0, s16 *out1);
extern void wma_subframe_advance_bounds(s16 prev, s16 cur, s16 base, s16 *out0, s16 *out1);

extern const float g_wma_const_34001c; /* 0.5f */
extern const float g_wma_const_340020; /* 2.0f */
extern const float g_wma_const_340024; /* 1.0f */
extern const float g_wma_const_340028; /* 0.25f */
extern const float g_wma_bark_weight_tbl[]; /* @ 0x003644f8 */
extern const u32 g_wma_bark_freq_tbl[];   /* @ 0x00364710 */

extern const void *g_wma_huff_rl_m3_lvl;  /* @ 0x00364b28 */
extern const void *g_wma_huff_rl_m3_lut;  /* @ 0x0035ccf0 */
extern const void *g_wma_huff_rl_m3_tree; /* @ 0x0035ff4c */
extern const void *g_wma_huff_rl_m3_run;  /* @ 0x00364774 */
extern const void *g_wma_huff_rl_m2_lvl;  /* @ 0x00366010 */
extern const void *g_wma_huff_rl_m2_lut;  /* @ 0x0035dcf0 */
extern const void *g_wma_huff_rl_m2_tree; /* @ 0x0036061c */
extern const void *g_wma_huff_rl_m2_run;  /* @ 0x003655a4 */
extern const void *g_wma_huff_rl_m1_lvl;  /* @ 0x00368064 */
extern const void *g_wma_huff_rl_m1_lut;  /* @ 0x0035ecf0 */
extern const void *g_wma_huff_rl_m1_tree; /* @ 0x003632a0 */
extern const void *g_wma_huff_rl_m1_run;  /* @ 0x00367b34 */

static inline s16 wma_f32_to_s16(float v, s32 max_v, s32 min_v)
{
    s32 x;
    if (v < 0.0f) {
        x = (s32)(v - g_wma_const_34001c);
        if (x < min_v) x = min_v;
    } else {
        x = (s32)(v + g_wma_const_34001c);
        if (x > max_v) x = max_v;
    }
    return (s16)x;
}

// @target 0x883252d4 0x870 wma_float_to_pcm16
u32 wma_float_to_pcm16(u8 *ctx, s16 *dst, u32 count)
{
    u32 n = count & 0xffffu;
    s32 max_v = (1 << ((*(u16 *)(ctx + 0x44) - 1) & 31)) - 1;
    s32 min_v = ~max_v;

    if (*(s32 *)(ctx + 4) == 1) {
        u8 *ch_base = *(u8 **)(ctx + 0x9c);
        if (*(s16 *)(ctx + 0x1c) == 1) {
            const float *src = *(const float **)(ch_base + 0x38);
            { u32 i; for (i = 0; i < n; i++) {
                s16 s = wma_f32_to_s16(src[i], max_v, min_v);
                dst[i * 2] = s;
                dst[i * 2 + 1] = s;
            } }
        } else {
            const float *sl = *(const float **)(ch_base + 0x38);
            const float *sr = *(const float **)(ch_base + 0xe8);
            { u32 i; for (i = 0; i < n; i++) {
                dst[i * 2]     = wma_f32_to_s16(sl[i], max_v, min_v);
                dst[i * 2 + 1] = wma_f32_to_s16(sr[i], max_v, min_v);
            } }
        }
    }
    me_dcache_writeback_range(dst, n * (u32)*(s32 *)(ctx + 0x40) * 2u);
    return 0;
}

// @target 0x88325b5c 0x15c wma_memset
void *wma_memset(void *dst, u8 val, u32 len)
{
    u8 *p = (u8 *)dst;
    while (((u32)p & 3u) != 0 && len != 0) {
        *p++ = val;
        len--;
    }
    u32 w = (u32)val | ((u32)val << 8);
    w |= w << 16;
    u32 *wp = (u32 *)p;
    while (len >= 16u) {
        wp[0] = w; wp[1] = w; wp[2] = w; wp[3] = w;
        wp += 4; len -= 16u;
    }
    while (len >= 4u) {
        *wp++ = w; len -= 4u;
    }
    p = (u8 *)wp;
    while (len--) *p++ = val;
    return dst;
}

// @target 0x88325cb8 0x2b8 wma_memcpy
void wma_memcpy(void *dst, const void *src, u32 len)
{
    u8 *d = (u8 *)dst;
    const u8 *s = (const u8 *)src;
    if ((((u32)d ^ (u32)s) & 3u) == 0) {
        while (((u32)d & 3u) != 0 && len != 0) {
            *d++ = *s++; len--;
        }
        u32 *wd = (u32 *)d;
        const u32 *ws = (const u32 *)s;
        while (len >= 16u) {
            wd[0] = ws[0]; wd[1] = ws[1]; wd[2] = ws[2]; wd[3] = ws[3];
            wd += 4; ws += 4; len -= 16u;
        }
        while (len >= 4u) {
            *wd++ = *ws++; len -= 4u;
        }
        d = (u8 *)wd; s = (const u8 *)ws;
    }
    while (len--) *d++ = *s++;
}

// @target 0x88325f70 0x60 wma_state_zero_init
void wma_state_zero_init(u8 *ctx)
{
    wma_memset(ctx, 0, 0xa860);
    *(u32 *)(ctx + 0xa7a0) = 2;
    *(u32 *)(ctx + 0xa7cc) = 1;
    *(u32 *)(ctx + 0xa824) = 0;
    *(u32 *)(ctx + 0xa798) = 1;
    *(u32 *)(ctx + 0xa7a4) = 0;
    *(u32 *)(ctx + 0xa7a8) = 0;
    *(u32 *)(ctx + 0xa7ac) = 1;
    *(u32 *)(ctx + 0xa7b0) = 0;
    *(u32 *)(ctx + 0xa820) = 0;
}

// @target 0x88325fd0 0x17c wma_init_channel_subfrm_ptrs
void wma_init_channel_subfrm_ptrs(u8 *ctx, u8 *ch)
{
    u32 nch = *(u16 *)(ctx + 0x1c);
    s32 step = *(s32 *)(ctx + 0x58) * 2;
    { u32 i; for (i = 0; i < nch; i++, ch += 0xb0) {
        u8 *base = ch + 0x7c;
        *(u8 **)(ch + 0xa4) = base;
        *(u8 **)(ch + 0xa8) = base + step + 2;
        *(u8 **)(ch + 0xac) = base + step + 4;
    } }
}

// @target 0x8832614c 0x88 wma_validate_header
u32 wma_validate_header(const s16 *hdr)
{
    if (hdr[0] != 0x161) return 0x80000002u;
    if ((u16)(hdr[1] - 1) >= 2u) return 0x80000002u;
    if ((u32)(*(const s32 *)(hdr + 2) - 8000) >= 0x9c41u) return 0x80000002u;
    if (*(const s32 *)(hdr + 4) < 0) return 0x80000002u;
    if (hdr[6] == 0) return 0x80000002u;
    if (hdr[7] != 0x10) return 0x80000002u;
    return 0;
}

extern void wma_init_channel_buffers(u8 *ctx);
extern u32  wma_select_subframe_decoder(u8 *ctx);

// @target 0x883261d4 0x238 wma_decoder_setup
s32 wma_decoder_setup(u8 *ctx, const u8 *hdr)
{
    s32 ret = (s32)wma_validate_header((const s16 *)hdr);
    if (ret < 0) return ret;

    wma_state_zero_init(ctx);
    sas_init_defaults(ctx);

    s32 flen = (s32)wma_frame_size_for_srate(*(const s32 *)(hdr + 4), *(const s32 *)(hdr + 8) << 3);
    if (flen < 1) return (s32)0x80000006u;

    ret = wma_codec_open(ctx, (u32)flen, *(const u32 *)(hdr + 4), *(const u16 *)(hdr + 2),
                         (u32)(*(const u16 *)(hdr + 0xe) + 7) >> 3, *(const u16 *)(hdr + 0xe),
                         *(const u32 *)(hdr + 8), *(const u16 *)(hdr + 0x10));
    if (ret < 0) return ret;

    u8 *ch_arr = ctx + 0xa634;
    wma_init_channel_subfrm_ptrs(ctx, ch_arr);
    ret = wma_reset_channel_subframes(ctx, ch_arr);
    if (ret < 0) return ret;

    *(u8 **)(ctx + 0x9c) = ch_arr;
    ret = (s32)wma_select_subframe_decoder(ctx);
    if (ret < 0) return ret;

    *(u32 *)(ctx + 0xa814) = *(const u16 *)(hdr + 2);
    wma_init_channel_buffers(ctx);
    *(u32 (**)(void *, u8 *))(ctx + 0xa81c) =
        (*(const s16 *)(hdr + 2) == 1) ? wma_decode_channel_coeffs_if_active
                                       : (u32 (*)(void *, u8 *))wma_decode_channel_coeffs_stereo;
    wma_bs_init((u32 *)(ctx + 0xa7d0), ctx);

    u8 *ch0 = *(u8 **)(ctx + 0x9c);
    s32 wm = *(s32 *)(ctx + 0x88);
    if (wm == 3) {
        *(const void **)(ch0 + 0x20) = &g_wma_huff_rl_m3_lvl;
        *(const void **)(ch0 + 0x18) = &g_wma_huff_rl_m3_lut;
        *(const void **)(ch0 + 0x14) = &g_wma_huff_rl_m3_tree;
        *(const void **)(ch0 + 0x1c) = &g_wma_huff_rl_m3_run;
    } else if (wm == 2) {
        *(const void **)(ch0 + 0x20) = &g_wma_huff_rl_m2_lvl;
        *(const void **)(ch0 + 0x18) = &g_wma_huff_rl_m2_lut;
        *(const void **)(ch0 + 0x14) = &g_wma_huff_rl_m2_tree;
        *(const void **)(ch0 + 0x1c) = &g_wma_huff_rl_m2_run;
    } else if (wm == 1) {
        *(const void **)(ch0 + 0x20) = &g_wma_huff_rl_m1_lvl;
        *(const void **)(ch0 + 0x18) = &g_wma_huff_rl_m1_lut;
        *(const void **)(ch0 + 0x14) = &g_wma_huff_rl_m1_tree;
        *(const void **)(ch0 + 0x1c) = &g_wma_huff_rl_m1_run;
    } else {
        return (s32)0x80000006u;
    }

    *(u32 *)(ctx + 0x34) = 3;
    *(u32 *)(ctx + 0x08) = 0xfffffffeu;
    wma_memset(ctx + 0xa7c4, 0, (u32)*(u16 *)(ctx + 0x1c) << 2);
    *(u32 *)(ctx + 0xa820) = 1;
    *(u32 *)(ctx + 0xa810) = 0;
    *(u32 *)(ctx + 0xa824) = 0;
    return ret;
}

// @target 0x8832640c 0x158 wma_init_channel_buffers
void wma_init_channel_buffers(u8 *ctx)
{
    s32 flen = *(s16 *)(ctx + 0xa610);
    s32 nch = *(u16 *)(ctx + 0x1c);
    u32 *ch = *(u32 **)(ctx + 0x9c);
    u8 *pcm = ctx + 0xa0 + (flen / 2) * 4;
    u8 *lpc = ctx + 0x6608;
    u8 *bark = ctx + 0x60a0;

    { s32 i; for (i = 0; i < nch; i++, ch += 0x2c) {
        ch[10] = 0;
        ch[9]  = (u32)(*(s32 *)(ctx + 0x78) - *(s32 *)(ctx + 0x74));
        ch[11] = 0;
        ch[15] = 0;
        ch[1]  = (u32)bark;
        ch[13] = (u32)pcm;
        ch[27] = (u32)pcm;
        ch[0]  = 0; ch[5] = 0; ch[7] = 0; ch[8] = 0;
        ch[17] = 0; ch[18] = 0; ch[19] = 0; ch[20] = 0; ch[21] = 0; ch[29] = 0;
        *(u16 *)(ch + 24) = 0;
        *(u16 *)((u8 *)ch + 0x62) = 0;
        *(u16 *)(ch + 25) = 0;
        *(u16 *)(ch + 22) = 0;
        *(u16 *)(ch + 23) = 0;
        u32 wptr = (*(s32 *)(ctx + 0x84) == 0) ? (u32)lpc : (u32)bark;
        ch[12] = wptr;
        ch[28] = wptr;

        u16 *sz = (u16 *)ch[0x29];
        u16 *of = (u16 *)ch[0x2a];
        u16 f = *(u16 *)(ctx + 0x70);
        sz[-1] = f;
        sz[0]  = f;
        of[0]  = 0;
        *(u16 *)(ch + 0x1e) = 1;

        s32 boff = *(s32 *)(ctx + 0x94) * i;
        ch[2] = (u32)(ctx + 0x640c + boff);
        ch[3] = (u32)(ctx + 0x6444 + boff * 4);
        ch[4] = (u32)(ctx + 0x6524 + boff * 4);

        bark += 0x70;
        pcm  += ((flen * 3) / 2) * 4;
        lpc  += flen * 4;
    } }
}

extern u32 wma_overlap_add_window(u8 *ctx);

// @target 0x88326564 0x40c wma_decode_superframe_fsm
s32 wma_decode_superframe_fsm(u8 *ctx, u16 *out_samples)
{
    s32 ret = 0;
    *out_samples = 0;

    for (;;) {
        switch (*(u32 *)(ctx + 0xa7a0)) {
        case 2:
            *(u32 *)(ctx + 0xa7cc) = 0;
            *(u32 *)(ctx + 0xa80c) = 0;
            *(s32 *)(ctx + 0xa608) += 1;
            if (*(s32 *)(ctx + 0x63e0) >= *(s32 *)(ctx + 0xa610) / 2) {
                *(u32 *)(ctx + 0x63e4) = 0;
                *(u32 *)(ctx + 0x63e0) = 0;
            }
            { s32 i; for (i = 0; i < *(u16 *)(ctx + 0x1c); i++) {
                *(u16 *)(*(u8 **)(ctx + 0x9c) + i * 0xb0 + 0x58) = 0;
            } }
            *(u32 *)(ctx + 0xa7a0) = 3;
            break;

        case 3:
            ret = (s32)wma_init_subframe_queue(ctx);
            if (ret < 0) return ret;
            { s32 i; for (i = 0; i < *(u16 *)(ctx + 0x1c); i++) {
                *(u16 *)(*(u8 **)(ctx + 0x9c) + i * 0xb0 + 0x5a) = 0;
            } }
            *(u32 *)(ctx + 0xa7a0) = 4;
            break;

        case 4:
            if (*(s32 *)(ctx + 0xa7cc) != 0) {
                *(u32 *)(ctx + 0xa7a0) = 9;
                goto state_9;
            }
            *(u32 *)(ctx + 0xa7a0) = 5;
            *(u16 *)(ctx + 0xa7c2) = 0;
            *(u32 *)(ctx + 0xa7a4) = 0;
            *(u32 *)(ctx + 0xa7a8) = 0;
            *(u16 *)(ctx + 0xa7c0) = 0;
            /* fall through */

        case 5: {
            s32 (*fn)(void *) = *(s32 (**)(void *))(ctx + 0xa818);
            ret = fn(ctx);
            if (ret < 0) return ret;
            if (*(s32 *)(ctx + 0xa7a4) == 8 && *(s32 *)(ctx + 0xa7cc) == 0) {
                *(u32 *)(ctx + 0xa7a0) = 8;
                break;
            }
            *(u32 *)(ctx + 0xa7a0) = 8;
            /* fall through */
        }

        case 7:
        case 8:
            ret = (s32)wma_overlap_add_window(ctx);
            if (ret < 0) return ret;
            { s16 i; for (i = 0; i < *(s16 *)(ctx + 0xa624); i++) {
                u8 *ch = *(u8 **)(ctx + 0x9c) + *(s16 *)(ctx + 0xa626 + i * 2) * 0xb0;
                if (*(s16 *)(ch + 0x58) >= *(s16 *)(ch + 0x78)) return (s32)0x8000000au;
                *(s16 *)(ch + 0x58) += 1;
            } }
            /* fall through */

        case 9:
state_9:
            if (*(s32 *)(ctx + 0x34) == 3) {
                ret = (s32)wma_calc_pcm_output_len(ctx);
                if (ret < 0) return ret;
            }
            if (*(s32 *)(ctx + 0xa7cc) == 0) {
                *(u32 *)(ctx + 0xa7a0) = 4;
                *(u32 *)(ctx + 0xa820) = (*out_samples != 0) ? 3u : 2u;
                if (*out_samples != 0) *(u32 *)(ctx + 0xa828) = *out_samples;
                return ret;
            }
            if (*(s32 *)(ctx + 0x63e0) < 0 ||
                *(s32 *)(ctx + 0x63e0) >= *(s32 *)(ctx + 0xa610) / 2) {
                return (s32)0x8000000au;
            }
            {
                s32 ready = 0;
                wma_calc_samples_ready(ctx, &ready);
                s32 pos = *(s32 *)(ctx + 0x63e0);
                s32 skip = *(s32 *)(ctx + 0x63d8);
                *(s32 *)(ctx + 0x63e4) = pos + ready;
                if (skip > 0) {
                    if (skip < ready) {
                        *(s32 *)(ctx + 0x63e0) = pos + skip;
                        *(s32 *)(ctx + 0x63d8) = 0;
                    } else {
                        *(s32 *)(ctx + 0x63d8) = skip - ready;
                        *(s32 *)(ctx + 0x63e0) = pos + ready;
                    }
                    wma_shift_pcm_overlap(ctx);
                    pos = *(s32 *)(ctx + 0x63e0);
                }
                if (*(s32 *)(ctx + 0x63e4) < pos) return (s32)0x8000000au;
                *out_samples = (u16)(*(s16 *)(ctx + 0x63e4) - *(s16 *)(ctx + 0x63e0));
                if (*(s32 *)(ctx + 0x48) != 0) {
                    { s32 i; for (i = 0; i < *(u16 *)(ctx + 0x1c); i++) {
                        u8 *ch = *(u8 **)(ctx + 0x9c) + i * 0xb0;
                        s16 cnt = *(s16 *)(ch + 0x78);
                        u16 *sz = *(u16 **)(ch + 0xa4);
                        u16 *of = *(u16 **)(ch + 0xa8);
                        sz[-1] = sz[cnt - 1];
                        sz[0]  = sz[cnt];
                        of[0]  = 0;
                        *(u16 *)(ch + 0x78) = 1;
                    } }
                }
                *(u32 *)(ctx + 0xa7ac) = 1;
                *(u32 *)(ctx + 0xa7a0) = 2;
                *(u32 *)(ctx + 0xa820) = (*out_samples != 0) ? 3u : 2u;
                if (*out_samples != 0) *(u32 *)(ctx + 0xa828) = *out_samples;
                return ret;
            }
        default:
            return (s32)0x8000000au;
        }
    }
}

// @target 0x88326970 0x210 wma_extract_pcm_frame
s32 wma_extract_pcm_frame(u8 *ctx, u16 req, u32 *out_got, u32 dst_addr, u32 *out_state)
{
    if (*(s32 *)(ctx + 0xa820) != 3) return (s32)0x80000005u;
    *(u32 *)(ctx + 0xa820) = 0;

    u32 *ptrs = (u32 *)(ctx + 0xa7c4);
    u16 nch = *(u16 *)(ctx + 0x1c);
    wma_memset(ptrs, 0, (u32)nch << 2);
    u32 stride = *(u32 *)(ctx + 0x40);
    { u32 i; for (i = 0; i < nch; i++) {
        ptrs[i] = dst_addr + i * stride;
    } }

    s32 st = *(s32 *)(ctx + 0xa7a0);
    if (st != 2 && st != 4 && st != 8) return (s32)0x80000005u;

    u16 cnt = req;
    s32 ret = wma_get_pcm_samples(ctx, &cnt, ptrs);
    if (ret < 0) return ret;
    if ((u32)cnt > *(u32 *)(ctx + 0xa828)) return (s32)0x80000005u;

    u32 rem = *(u32 *)(ctx + 0xa828) - cnt;
    *(u32 *)(ctx + 0xa828) = rem;
    *(u32 *)(ctx + 0xa820) = rem ? 3u : 2u;
    if (out_got) *out_got = cnt;
    if (out_state) *out_state = *(u32 *)(ctx + 0xa820);
    return ret;
}

// @target 0x88326b80 0x1c wma_extract_pcm_wrap
s32 wma_extract_pcm_wrap(u8 *ctx, u16 req, u32 *out_got, u32 dst_addr, u32 *out_state)
{
    return wma_extract_pcm_frame(ctx, req, out_got, dst_addr, out_state);
}

// @target 0x88326b9c 0x10 wma_reset_runlevel_state
void wma_reset_runlevel_state(u8 *ctx)
{
    *(u32 *)(ctx + 0xa7b0) = 0;
}

// @target 0x88326bac 0x4fc wma_decode_subframe_full
s32 wma_decode_subframe_full(u8 *ctx)
{
    s32 ret = 0;
    while (*(s32 *)(ctx + 0xa7a4) != 8) {
        s32 st = *(s32 *)(ctx + 0xa7a4);
        if (st == 0) {
            ret = wma_decode_subframe_header(ctx);
            if (ret < 0) return ret;
            *(u16 *)(ctx + 0x46) = 0;
            *(u32 *)(ctx + 0xa7a4) = 1;
            *(u16 *)(ctx + 0xa7c0) = 0;
            wma_reset_runlevel_state(ctx);
        } else if (st == 1) {
            s32 (*fn)(void *, void *) = *(s32 (**)(void *, void *))(ctx + 0xa81c);
            ret = fn(ctx, *(void **)(ctx + 0x9c));
            if (ret < 0) return ret;
            *(u32 *)(ctx + 0xa7a4) = 5;
        } else if (st == 5) {
            u32 nch = *(u16 *)(ctx + 0x1c);
            u8 *ch_base = *(u8 **)(ctx + 0x9c);
            if (*(s32 *)(ctx + 0x34) == 3) {
                { u32 i; for (i = 0; i < nch; i++) {
                    u8 *ch = ch_base + *(s16 *)(ctx + 0xa626 + i * 2) * 0xb0;
                    if (*(s32 *)(ch + 0x28) != 0) {
                        wma_check_nonzero_l(*(const s32 **)ch, *(s32 *)(ch + 0x24), ch, 3);
                    }
                } }
            }
            *(float *)ctx = wma_pow10_quant_step(*(s32 *)(ctx + 0x90));
            { u32 i; for (i = 0; i < nch; i++) {
                u8 *ch = ch_base + *(s16 *)(ctx + 0xa626 + i * 2) * 0xb0;
                if (*(s32 *)(ch + 0x28) == 0) {
                    wma_memset(*(void **)(ch + 0x34), 0, (u32)*(s16 *)(ch + 0x5c) << 2);
                } else {
                    s32 (*deq)(void *, void *, void *) = *(s32 (**)(void *, void *, void *))(ctx + 0xa618);
                    ret = deq(ctx, ch, *(void **)(ch + 0x30));
                    if (ret < 0) return ret;
                }
            } }
            ret = (s32)wma_stereo_ms_decode(ctx, 1);
            if (ret < 0) return ret;
            ret = (s32)wma_stereo_ms_decode(ctx, 0);
            if (ret < 0) return ret;

            s32 all_silent = 1;
            { s16 i; for (i = 0; i < *(s16 *)(ctx + 0xa624); i++) {
                u8 *ch = ch_base + *(s16 *)(ctx + 0xa626 + i * 2) * 0xb0;
                if (*(s32 *)(ch + 0x28) != 0) { all_silent = 0; break; }
            } }
            if (*(s32 *)(ctx + 0x20) == 0) {
                s32 hi = *(s32 *)(ctx + 0xa614);
                { u32 i; for (i = 0; i < nch; i++) {
                    u8 *ch = ch_base + *(s16 *)(ctx + 0xa626 + i * 2) * 0xb0;
                    s32 zbytes = ((s32)*(s16 *)(ch + 0x5e) - hi) * 4;
                    if (zbytes < 0) return (s32)0x8000000cu;
                    wma_memset(*(u8 **)(ch + 0x34) + hi * 4, 0, (u32)zbytes);
                } }
            }
            if (!all_silent) {
                { u32 i; for (i = 0; i < nch; i++) {
                    u8 *ch = ch_base + *(s16 *)(ctx + 0xa626 + i * 2) * 0xb0;
                    if (*(s32 *)(ch + 0x28) != 0) {
                        ret = sas_flt_2c6b8(g_wma_const_340020 / (float)*(s16 *)(ch + 0x5c),
                                            *(float **)(ch + 0x34), *(s16 *)(ch + 0x5e));
                        if (ret < 0) return ret;
                    }
                } }
            }
            *(u32 *)(ctx + 0xa7a4) = 8;
        } else {
            *(u32 *)(ctx + 0xa7a4) = 8;
            ret = (s32)0x8000000cu;
        }
    }
    return ret;
}

// @target 0x883270a8 0x11c wma_push_subframe_size
u32 wma_push_subframe_size(u8 *ctx, s32 sub_size)
{
    if (sub_size == 0) {
        *(u32 *)(ctx + 0xa7cc) = 1;
        return 0;
    }
    u8 *ch_base = *(u8 **)(ctx + 0x9c);
    s32 flen = *(s32 *)(ctx + 0x70);
    { s16 i; for (i = 0; i < *(s16 *)(ctx + 0xa624); i++) {
        u8 *ch = ch_base + *(s16 *)(ctx + 0xa626 + i * 2) * 0xb0;
        s16 *offp = *(s16 **)(ch + 0xa8);
        s16 *szp  = (s16 *)(*(s16 *)(ch + 0x58) * 2 + *(u32 *)(ch + 0xa4));
        if ((s32)*offp + (s32)*szp < flen) {
            if (*(s16 *)(ch + 0x78) != *(s16 *)(ch + 0x58) + 1) return 0x80000024u;
            szp[1] = (s16)sub_size;
            *offp = (s16)(*offp + *szp);
            if ((s32)*offp + (s32)szp[1] > flen) return 0x80000024u;
            *(s16 *)(ch + 0x78) += 1;
        } else {
            szp[1] = (s16)sub_size;
            *(u32 *)(ctx + 0xa7cc) = 1;
        }
    } }
    return 0;
}

extern u32 wma_bark_weight_scale(const float *ctx_qstep, float *out_scale, u8 *ch, s32 band);

// @target 0x883271c4 0x96c wma_decode_coeffs_v1_bark
s32 wma_decode_coeffs_v1_bark(u8 *ctx, u8 *bs_ctx, u8 *ch)
{
    s16 *pidx = (s16 *)(ctx + 0x46);
    u32 bark_len = *(u32 *)(ctx + 0x54);
    float *out = *(float **)(ch + 0x34);
    float scale = 0.0f;

    if ((s32)bark_len <= 0) return (s32)0x80000020u;
    s32 sub_len = *(s16 *)(ch + 0x5c);
    if (sub_len <= 0 || sub_len > 0x1000) return (s32)0x80000020u;
    if (*(s32 *)(ctx + 0x20) != 0 || *(s32 *)(ctx + 0x84) != 1) return (s32)0x80000020u;

    u32 ratio_q12 = (u32)(((s32)(bark_len << 12)) / sub_len);
    u32 b_idx = 0, div_r = *(u32 *)(ctx + 0x70) / bark_len;
    if (div_r > 1u) for (b_idx = 1; (div_r >> b_idx) > 1u; b_idx++) {}
    u32 log_q = 0;
    if (ratio_q12 > 1u) for (log_q = 1; (ratio_q12 >> log_q) > 1u; log_q++) {}

    s32 nbands = *(s32 *)(ctx + 0x6180 + b_idx * 4);
    s32 *bands = (s32 *)(ctx + 0x6194 + b_idx * 0x74);
    s32 max_c = *(s16 *)(ch + 0x24) - 1;
    s32 cur_pos = ((s32)*pidx * (s32)ratio_q12) >> 12;
    if (cur_pos >= bands[nbands]) return (s32)0x80000020u;

    s32 band = 0;
    while (bands[band + 1] <= cur_pos) band++;

    s32 ret = wma_decode_run_level(bs_ctx, ch);
    if (ret < 0) return ret;
    *pidx = (s16)(*pidx + *(s16 *)(ctx + 0x10) + 1);

    s32 band_end = -1;
    while (*pidx < max_c && band < nbands) {
        s32 pos = ((s32)*pidx * (s32)ratio_q12) >> 12;
        if (pos >= bands[nbands]) return (s32)0x80000020u;
        while (bands[band + 1] <= pos) band++;
        if (band >= nbands) return (s32)0x80000020u;

        float coeff;
        if (*pidx == band_end) {
            coeff = (float)*(s32 *)(ctx + 0x14) * scale;
            ret = (s32)wma_bark_weight_scale((const float *)ctx, &scale, ch, band);
            if (ret < 0) return ret;
        } else {
            if (*pidx <= band_end) return (s32)0x80000020u;
            ret = (s32)wma_bark_weight_scale((const float *)ctx, &scale, ch, band);
            if (ret < 0) return ret;
            coeff = (float)*(s32 *)(ctx + 0x14) * scale;
        }

        s16 lim = ((s32)log_q < 13)
            ? (s16)(bands[band + 1] << ((12u - log_q) & 31u))
            : (s16)((bands[band + 1] + (1 << ((log_q - 13u) & 31u))) >> ((log_q - 12u) & 31u));
        band_end = lim - 1;
        if (band_end > max_c) band_end = max_c;

        for (;;) {
            out[*pidx] = (*(s32 *)(ctx + 0x18) != 0) ? -coeff : coeff;
            ret = wma_decode_run_level(bs_ctx, ch);
            if (ret < 0) return ret;
            *pidx = (s16)(*pidx + *(s16 *)(ctx + 0x10) + 1);
            if (*pidx >= band_end) break;
            coeff = (float)*(s32 *)(ctx + 0x14) * scale;
        }
        band++;
    }

    if (*pidx == max_c) {
        if (*pidx < band_end) return (s32)0x80000020u;
        s32 prev_b = band - 1;
        if (prev_b < nbands) {
            s32 pos = ((s32)*pidx * (s32)ratio_q12) >> 12;
            while (band < nbands && bands[band] <= pos) {
                prev_b = band;
                band++;
            }
        }
        if (prev_b <= nbands) {
            ret = (s32)wma_bark_weight_scale((const float *)ctx, &scale, ch, prev_b);
            if (ret < 0) return ret;
        }
        float c = (float)*(s32 *)(ctx + 0x14) * scale;
        out[*pidx] = (*(s32 *)(ctx + 0x18) != 0) ? -c : c;
    }

    if (*pidx > *(s16 *)(ch + 0x5c) || band > nbands) return (s32)0x80000020u;
    s32 hi = *(s32 *)(ctx + 0xa614);
    s32 zbytes = ((s32)*(s16 *)(ch + 0x5e) - hi) * 4;
    if (zbytes < 0) return (s32)0x80000020u;
    wma_memset(out + hi, 0, (u32)zbytes);
    return ret;
}

// @target 0x8832804c 0xb4 wma_advance_subframe_buf_ptr
u32 wma_advance_subframe_buf_ptr(u8 *ctx)
{
    s32 flen = *(s32 *)(ctx + 0x70);
    u8 *ch_base = *(u8 **)(ctx + 0x9c);
    { s16 i; for (i = 0; i < *(s16 *)(ctx + 0xa624); i++) {
        s16 ch_id = *(s16 *)(ctx + 0xa626 + i * 2);
        u8 *ch = ch_base + ch_id * 0xb0;
        s16 off = *(s16 *)(ch + 0x5a);
        *(s16 *)(ch + 0x5a) = (s16)(off + *(s16 *)(ch + 0x68));
        u8 *ptr = ctx + 0xa0 + ((flen * 3) / 2) * ch_id * 4 + (flen >> 1) * 4 + off * 4;
        *(u8 **)(ch + 0x6c) = ptr;
        *(u8 **)(ch + 0x34) = ptr;
    } }
    return 0;
}

// @target 0x88328100 0x1f0 wma_select_subframe_decoder
u32 wma_select_subframe_decoder(u8 *ctx)
{
    s32 is_v1 = *(s32 *)(ctx + 0x84);
    *(s32 (**)(void *))(ctx + 0xa818) =
        (is_v1 == 0 || *(s32 *)(ctx + 0x20) != 0)
            ? (s32 (*)(void *))wma_decode_subframe_full
            : wma_decode_subframe_v1_fast;

    u32 nch = *(u16 *)(ctx + 0x1c);
    u8 *ch = *(u8 **)(ctx + 0x9c);
    s32 flen = *(s32 *)(ctx + 0x70);
    { u32 i; for (i = 0; i < nch; i++, ch += 0xb0) {
        u32 ptr = (is_v1 == 0) ? (u32)(ctx + 0x6608 + flen * (s32)i * 4) : *(u32 *)(ch + 4);
        *(u32 *)(ch + 0x70) = ptr;
        *(u32 *)(ch + 0x30) = ptr;
    } }
    return 0;
}

// @target 0x88328308 0x78 wma_bark_weight_scale
u32 wma_bark_weight_scale(const float *ctx_qstep, float *out_scale, u8 *ch, s32 band)
{
    s32 diff = *(s32 *)(ch + 0x3c) - ((s32 *)*(u32 *)(ch + 4))[band];
    if (diff < 0) return 0x80000025u;
    if (diff > 0x47) diff = 0x47;
    *out_scale = (g_wma_bark_weight_tbl[diff] / (float)(1 << ((diff >> 2) & 31))) * (*ctx_qstep);
    return 0;
}

// @target 0x88328380 0x5fc wma_init_bark_bands
u32 wma_init_bark_bands(u8 *ctx)
{
    static const u16 b44_1024[] = { 5,12,18,25,34,46,54,63,86,102,123,149,179,221,279,360,512 };
    static const u16 b44_512[]  = { 5,11,17,23,31,37,43,51,62,74,89,110,139,180,256 };
    static const u16 b44_256[]  = { 4,9,12,16,21,26,37,45,55,70,90,128 };
    static const u16 b32_1024[] = { 6,13,20,29,41,55,74,101,141,170,205,246,304,384,496,512 };
    static const u16 b32_512[]  = { 5,10,15,20,28,37,50,70,85,102,123,152,192,248,256 };
    static const u16 b32_256[]  = { 4,9,14,19,25,35,51,76,96,124,128 };
    static const u16 b22_512[]  = { 5,12,18,25,34,46,63,86,102,123,149,179,221,256 };
    static const u16 b22_256[]  = { 5,11,17,23,31,43,62,89,110,128 };

    s32 srate = *(s32 *)(ctx + 0x38);
    float inv_sr = g_wma_const_340024 / (float)srate;
    s32 nsz = *(s32 *)(ctx + 0x64);

    { s32 k; for (k = 0; k < nsz; k++) {
        s32 *dst = (s32 *)(ctx + 0x6194 + k * 0x74);
        s32 *cnt = (s32 *)(ctx + 0x6180 + k * 4);
        s32 wlen = *(s32 *)(ctx + 0x6c) / (1 << (k & 31));
        dst[0] = 0;

        const u16 *tbl = 0;
        s32 n = 0;
        if (srate >= 44100) {
            if (wlen == 0x400)      { tbl = b44_1024; n = 17; }
            else if (wlen == 0x200) { tbl = b44_512;  n = 15; }
            else if (wlen == 0x100) { tbl = b44_256;  n = 12; }
        } else if (srate >= 32000) {
            if (wlen == 0x400)      { tbl = b32_1024; n = 16; }
            else if (wlen == 0x200) { tbl = b32_512;  n = 15; }
            else if (wlen == 0x100) { tbl = b32_256;  n = 11; }
        } else if (srate >= 22050) {
            if (wlen == 0x200)      { tbl = b22_512;  n = 14; }
            else if (wlen == 0x100) { tbl = b22_256;  n = 10; }
        }

        if (tbl) {
            *cnt = n;
            { s32 i; for (i = 0; i < n; i++) {
                dst[i + 1] = (((s32)tbl[i] + 2) / 4) * 4;
            } }
        } else {
            s32 half = wlen / 2;
            s32 out_i = 1;
            { s32 i; for (i = 0; i < 25; i++) {
                s32 b = (s32)(((float)g_wma_bark_freq_tbl[i] * (float)wlen * inv_sr + g_wma_const_340020) * g_wma_const_340028) << 2;
                if (b > dst[out_i - 1]) {
                    dst[out_i++] = b;
                }
                if (dst[out_i - 1] >= half) break;
            } }
            if (dst[out_i - 1] == half && srate != 24000) return 0x80000009u;
            dst[out_i - 1] = half;
            *cnt = out_i - 1;
        }
    } }
    *(u32 *)(ctx + 0x94) = *(u32 *)(ctx + 0x6180);
    *(u8 **)(ctx + 0x98) = ctx + 0x6194;
    return 0;
}

// @target 0x8832897c 0x9d0 wma_overlap_add_window
u32 wma_overlap_add_window(u8 *ctx)
{
    s16 b[4] = {0, 0, 0, 0};
    s16 nactive = *(s16 *)(ctx + 0xa624);
    u8 *ch_base = *(u8 **)(ctx + 0x9c);

    { s16 c; for (c = 0; c < nactive; c++) {
        u8 *ch = ch_base + *(s16 *)(ctx + 0xa626 + c * 2) * 0xb0;
        s32 cur = *(s16 *)(ch + 0x62);
        s32 prev = *(s16 *)(ch + 0x60);
        float sin_p = *(float *)(ch + 0x44);
        float cos_p = *(float *)(ch + 0x48);
        float sin_n = *(float *)(ch + 0x4c);
        float cos_n = *(float *)(ch + 0x50);
        float step  = *(float *)(ch + 0x54);

        wma_subframe_advance_bounds((s16)prev, (s16)cur, (s16)prev, &b[0], &b[1]);
        wma_subframe_overlap_bounds((s16)prev, (s16)cur, &b[2], &b[3]);

        float *buf = *(float **)(ch + 0x34);
        s32 half = cur / 2;
        { s32 i; for (i = 0; i < half; i++) {
            float t = buf[i];
            buf[i] = buf[cur - 1 - i];
            buf[cur - 1 - i] = t;
        } }

        float *pl = buf - (prev / 2);
        float *pr = buf + half - 1;
        s32 len = ((s32)b[3] - (s32)b[2]) / 2;
        if (prev < cur) pr -= (cur - b[3]);
        else            pl += (b[0] - prev);

        { s32 i; for (i = 0; i < len; i++) {
            float x = *pl, y = *pr;
            float ns = sin_n + step * cos_p;
            float nc = cos_n - step * sin_p;
            *pl++ = cos_p * x - sin_p * y;
            *pr-- = sin_p * x + cos_p * y;
            sin_n = sin_p; cos_n = cos_p;
            sin_p = ns;    cos_p = nc;
        } }
    } }
    return 0;
}
