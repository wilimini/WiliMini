#include "me_types.h"

extern s32  sas_fn_261d4(void *ctx, void *hdr);
extern void sas_fn_25cb8(void *dst, const void *src, u32 len);
extern void sas_fn_25b5c(void *dst, u32 val, u32 len);
extern s32  sas_flt_2d63c(void *ctx);
extern s32  sas_select_synth_fn(u8 *ctx);
extern s32  sas_wrap_flt_28380(void *ctx);
extern s32  sas_wrap_flt_2d7b8(void *ctx);
extern s32  sas_flt_252d4(void *ctx, u32 out_ptr, u32 num_samples);
extern void wma_subframe_advance_bounds(s16 prev, s16 cur, s16 base, s16 *out0, s16 *out1);
extern u32  wma_set_window_sin_cos(void *ctx);

extern const float g_wma_const_340000; /* @ 0x00340000 */
extern const float g_wma_const_340004; /* @ 0x00340004 */
extern const float g_wma_const_340008; /* @ 0x00340008 */
extern const float g_wma_const_34000c; /* @ 0x0034000c */
extern const float g_wma_const_340010; /* @ 0x00340010 */
extern const float g_wma_const_340014; /* @ 0x00340014 */
extern const float g_wma_const_340018; /* @ 0x00340018 */
extern const float g_wma_const_34001c; /* @ 0x0034001c */

// @target 0x88323ce4 0xa0 wma_init_wrapper
s32 wma_init_wrapper(void *hdr, u8 *ctx)
{
    if (!ctx) return -1;
    if (!hdr) {
        *(u32 *)(ctx + 0xa794) = 0x80000002u;
        return -1;
    }
    *(u32 *)(ctx + 0xa848) = 0;
    s32 ret = sas_fn_261d4(ctx, hdr);
    if (ret < 0) {
        *(s32 *)(ctx + 0xa794) = ret;
        return -1;
    }
    sas_fn_25cb8(ctx + 0xa84c, hdr, 0x14);
    *(u32 *)(ctx + 0xa848) = 0x5963;
    return 0;
}

// @target 0x883243bc 0x50 wma_handle_eos_state
void wma_handle_eos_state(u8 *ctx, s32 *pstatus, u16 *pout, u32 flags)
{
    s32 st = *pstatus;
    if (st == (s32)0x80000001u && (flags & 2u)) {
        s32 flg = *(s32 *)(ctx + 0xa810);
        *pout = 0;
        st = 0;
        *pstatus = 0;
        *(u32 *)(ctx + 0xa820) = (u32)(flg == 0);
    }
    if (st >= 0) {
        *(u32 *)(ctx + 0x34) = 7;
    }
}

// @target 0x88324474 0x28 wma_set_params
s32 wma_set_params(u8 *ctx, u32 frame_len, u32 sample_rate, u16 channels,
                   u32 version, u16 bits_per_sample, u32 byte_rate, u32 encode_opt)
{
    *(u32 *)(ctx + 0x30) = encode_opt & 0xffffu;
    *(u32 *)(ctx + 0x70) = frame_len;
    *(u32 *)(ctx + 0x38) = sample_rate;
    *(u16 *)(ctx + 0x1c) = channels;
    *(u32 *)(ctx + 0x40) = version;
    *(u16 *)(ctx + 0x44) = bits_per_sample;
    *(u32 *)(ctx + 0x3c) = byte_rate;
    return 0;
}

// @target 0x8832449c 0x304 wma_init_codec_params
s32 wma_init_codec_params(u8 *ctx)
{
    if (*(u32 *)(ctx + 0x40) >= 5u) return (s32)0x80000019u;

    u32 ch = *(u16 *)(ctx + 0x1c);
    float bps = ((float)*(s32 *)(ctx + 0x3c) * g_wma_const_340004) /
              ((float)*(s32 *)(ctx + 0x38) * (float)ch);
    *(float *)(ctx + 0x24) = bps;
    *(float *)(ctx + 0x28) = (ch == 2) ? (bps * g_wma_const_340008) : bps;

    u32 opt = *(u32 *)(ctx + 0x30);
    *(s32 *)(ctx + 0x6c) = *(s32 *)(ctx + 0x70) << 1;
    *(u32 *)(ctx + 0x84) = opt & 1u;
    *(u32 *)(ctx + 0x50) = (opt >> 5) & 1u;
    *(u32 *)(ctx + 0x48) = opt & 2u;
    u32 subfrm = ((opt & 2u) && (opt & 4u)) ? 1u : 0u;
    *(u32 *)(ctx + 0x4c) = subfrm;

    s32 max_sub = 1;
    if (subfrm) {
        s32 idx = (s32)(opt & 0x18u) >> 3;
        *(s32 *)(ctx + 0x58) = idx;
        max_sub = (*(s32 *)(ctx + 0x3c) / (s32)ch < 4000) ? (2 << idx) : (8 << idx);
    }
    *(s32 *)(ctx + 0x58) = max_sub;

    s32 lim = *(s32 *)(ctx + 0x6c) / 256;
    if (lim < max_sub) max_sub = lim;
    *(s32 *)(ctx + 0x58) = max_sub;

    u32 log_sub = 0;
    if ((u32)max_sub > 1u) {
        for (log_sub = 1; ((u32)max_sub >> log_sub) > 1u; log_sub++) {}
    }
    s32 min_sub = (*(s32 *)(ctx + 0x70) << 1) / max_sub;
    *(u32 *)(ctx + 0x64) = log_sub + 1;
    *(s32 *)(ctx + 0x60) = min_sub / 2;
    *(s32 *)(ctx + 0x5c) = min_sub;
    *(float *)(ctx + 0x8c) = (*(s32 *)(ctx + 0x84) == 0) ? g_wma_const_340000 : g_wma_const_34000c;

    s32 ret = sas_flt_2d63c(ctx);
    if (ret < 0) return ret;

    u32 flen = *(u32 *)(ctx + 0x70);
    u32 log_f = 0;
    if (flen > 1u) {
        for (log_f = 1; (flen >> log_f) > 1u; log_f++) {}
    }
    s32 high_cut = (s32)flen - ((s32)(flen * 9u) / 100);
    *(u32 *)(ctx + 0x68) = log_f;
    *(s32 *)(ctx + 0x78) = high_cut;
    *(u32 *)(ctx + 0x88) = 3;
    *(u32 *)(ctx + 0x7c) = 0;
    *(s32 *)(ctx + 0x80) = high_cut;
    *(u32 *)(ctx + 0x74) = 0;

    if (*(float *)(ctx + 0x28) < g_wma_const_340010) {
        if (*(s32 *)(ctx + 0x38) >= 32000) *(u32 *)(ctx + 0x88) = 1;
    } else if (*(float *)(ctx + 0x28) < g_wma_const_340014 && *(s32 *)(ctx + 0x38) >= 32000) {
        *(u32 *)(ctx + 0x88) = 2;
    }

    *(u32 *)(ctx + 0xa614) = *(u32 *)(ctx + 0x78);
    *(u32 *)(ctx + 0xa60c) = *(u32 *)(ctx + 0x6c);
    *(u32 *)(ctx + 0xa610) = *(u32 *)(ctx + 0x70);

    float bits_f = *(float *)(ctx + 0x24) * (float)*(s32 *)(ctx + 0x70) * g_wma_const_340018;
    bits_f = (bits_f < 0.0f) ? (bits_f - g_wma_const_34001c) : (bits_f + g_wma_const_34001c);
    u32 b_int = (u32)(s32)bits_f;
    u32 log_b = 0;
    if (b_int > 1u) {
        for (log_b = 1; (b_int >> log_b) > 1u; log_b++) {}
    }
    *(u32 *)(ctx + 0x0c) = log_b + 2;
    return ret;
}

// @target 0x883247bc 0x54 wma_reset_channel_subframes
s32 wma_reset_channel_subframes(u8 *ctx, u8 *ch_arr)
{
    s32 nch = *(u16 *)(ctx + 0x1c);
    s32 flen = *(s32 *)(ctx + 0x70);
    s16 half = (s16)(flen / 2);
    { s32 i; for (i = 0; i < nch; i++, ch_arr += 0xb0) {
        *(s16 *)(ch_arr + 0x60) = half;
        *(s16 *)(ch_arr + 0x62) = half;
        **(s16 **)(ch_arr + 0xa4) = (s16)flen;
        *(s16 *)(ch_arr + 0x5a) = 0;
    } }
    return 0;
}

// @target 0x8832482c 0x80 wma_reset_pcm_buffers
void wma_reset_pcm_buffers(u8 *ctx)
{
    s32 flen = *(s32 *)(ctx + 0x70);
    u32 nch = *(u16 *)(ctx + 0x1c);
    *(u32 *)(ctx + 0x08) = 0;
    *(u32 *)(ctx + 0xa608) = 0;
    sas_fn_25b5c(ctx + 0xa0, 0, ((u32)(flen * 12) >> 1) * nch);
    nch = *(u16 *)(ctx + 0x1c);
    *(u32 *)(ctx + 0x63e0) = 0;
    *(u32 *)(ctx + 0x63e4) = 0;
    sas_fn_25b5c(ctx + 0x63d8, 0, nch << 2);
    *(u32 *)(ctx + 0x90) = 0x40;
}

// @target 0x883248e0 0xa0 wma_codec_open
s32 wma_codec_open(u8 *ctx, u32 a1, u32 a2, u16 a3, u32 a4, u16 a5, u32 a6, u32 a7)
{
    s32 ret = wma_set_params(ctx, a1, a2, a3, a4, a5, a6, a7);
    if (ret < 0) return ret;
    ret = wma_init_codec_params(ctx);
    if (ret < 0) return ret;
    ret = sas_select_synth_fn(ctx);
    if (ret < 0) return ret;
    ret = sas_wrap_flt_28380(ctx);
    if (ret < 0) return ret;
    ret = sas_wrap_flt_2d7b8(ctx);
    if (ret < 0) return ret;
    wma_reset_pcm_buffers(ctx);
    return ret;
}

// @target 0x88324980 0x110 wma_calc_samples_ready
void wma_calc_samples_ready(u8 *ctx, s32 *out_ready)
{
    s32 min_r = 0x7fff;
    s32 nch = *(u16 *)(ctx + 0x1c);
    u8 *ch_base = *(u8 **)(ctx + 0x9c);
    { s32 i; for (i = 0; i < nch; i++) {
        u8 *ch = ch_base + i * 0xb0;
        s16 *p = (s16 *)(*(s16 *)(ch + 0x78) * 2 + *(u32 *)(ch + 0xa4));
        s16 prev = p[-1];
        s16 b0 = 0, b1 = 0;
        wma_subframe_advance_bounds(prev, p[0], prev, &b0, &b1);
        s32 flen = *(s32 *)(ctx + 0xa610);
        s32 r = ((flen + b0) - (prev * 3) / 2) + flen / 2;
        if (r < min_r) min_r = r;
    } }
    *out_ready = min_r - *(s32 *)(ctx + 0x63e0);
}

// @target 0x88324a90 0xf8 wma_shift_pcm_overlap
void wma_shift_pcm_overlap(u8 *ctx)
{
    s32 pos = *(s32 *)(ctx + 0x63e0);
    s32 flen_cur = *(s32 *)(ctx + 0xa610);
    if (pos < flen_cur) return;

    s32 half = flen_cur >> 1;
    s32 flen = *(s32 *)(ctx + 0x70);
    s32 nch = *(u16 *)(ctx + 0x1c);
    u8 *p = ctx + 0xa0 + (flen >> 1) * 4 - half * 4;
    s32 stride = ((flen * 3) / 2) * 4;
    { s32 i; for (i = 0; i < nch; i++, p += stride) {
        sas_fn_25cb8(p, p + flen_cur * 4, (u32)(half * 4));
    } }
    *(s32 *)(ctx + 0x63e4) -= flen_cur;
    *(s32 *)(ctx + 0x63e0) -= flen_cur;
}

// @target 0x88324b88 0x2dc wma_get_pcm_samples
s32 wma_get_pcm_samples(u8 *ctx, u16 *pcount, u32 *pbuf)
{
    s32 ret = 0;
    u32 avail = ((u32)*(u16 *)(ctx + 0x63e4) - (u32)*(u16 *)(ctx + 0x63e0)) & 0xffffu;
    if (avail > *pcount) avail = *pcount;

    s32 flen = *(s32 *)(ctx + 0x70);
    if (avail == 0) {
        *pcount = 0;
    } else {
        u32 nch = *(u16 *)(ctx + 0x1c);
        u8 *ch_base = *(u8 **)(ctx + 0x9c);
        u32 cur_ptr = (u32)(ctx + 0xa0 + (flen >> 1) * 4 -
                            (*(s32 *)(ctx + 0xa610) >> 1) * 4 +
                            *(s32 *)(ctx + 0x63e0) * 4);
        u32 stride = (u32)(((flen * 3) / 2) * 4);
        { u32 i; for (i = 0; i < nch; i++) {
            *(u32 *)(ch_base + i * 0xb0 + 0x38) = cur_ptr;
            cur_ptr += stride;
        } }
        ret = sas_flt_252d4(ctx, *pbuf, avail);
        if (ret < 0) return ret;

        u32 avail2 = ((u32)*(u16 *)(ctx + 0x63e4) - (u32)*(u16 *)(ctx + 0x63e0)) & 0xffffu;
        if (avail2 < avail) return (s32)0x80000008u;

        s32 pos = *(s32 *)(ctx + 0x63e0) + (s32)avail;
        s32 flen_cur = *(s32 *)(ctx + 0xa610);
        *pcount = (u16)avail;
        *(s32 *)(ctx + 0x63e0) = pos;
        if (pos >= flen_cur) {
            pos -= flen_cur;
            *(s32 *)(ctx + 0x63e0) = pos;
            *(s32 *)(ctx + 0x63e4) -= flen_cur;
            if (pos < 0 || pos >= flen_cur / 2) return (s32)0x80000008u;

            u8 *p = ctx + 0xa0 + (flen >> 1) * 4 - (flen_cur >> 1) * 4;
            { u32 i; for (i = 0; i < nch; i++, p += stride) {
                s32 cur = *(s32 *)(ctx + 0x63e0);
                sas_fn_25cb8(p + cur * 4, p + (*(s32 *)(ctx + 0xa610) + cur) * 4,
                             (u32)(((flen_cur >> 1) - cur) * 4));
            } }
        }
    }
    if (*(s32 *)(ctx + 0x34) == 3) {
        *(u32 *)(ctx + 0x34) = 1;
    }
    return ret;
}

// @target 0x88324e64 0x10 wma_set_subframe_len
void wma_set_subframe_len(u8 *ch)
{
    s16 len = *(s16 *)(ch + 0x5c);
    *(s32 *)(ch + 0x68) = (s32)len;
    *(s16 *)(ch + 0x5e) = len;
}

// @target 0x88324e74 0x24 wma_sync_frame_size
void wma_sync_frame_size(u8 *ctx)
{
    *(u32 *)(ctx + 0xa614) = *(u32 *)(ctx + 0x78);
    *(u32 *)(ctx + 0xa60c) = *(u32 *)(ctx + 0x6c);
    *(u32 *)(ctx + 0xa610) = *(u32 *)(ctx + 0x70);
}

// @target 0x88324e98 0x264 wma_update_subframe_config
u32 wma_update_subframe_config(u8 *ctx)
{
    s16 nactive = *(s16 *)(ctx + 0xa624);
    { s16 i; for (i = 0; i < nactive; i++) {
        s16 ch_id = *(s16 *)(ctx + 0xa626 + i * 2);
        u8 *ch = *(u8 **)(ctx + 0x9c) + ch_id * 0xb0;
        if (*(s16 *)(ch + 0x78) > 16) return 0x80000022u;

        s16 *p = (s16 *)(*(s16 *)(ch + 0x58) * 2 + *(u32 *)(ch + 0xa4));
        s16 cur_len = p[0];
        *(s16 *)(ch + 0x62) = cur_len;
        *(s16 *)(ch + 0x60) = p[-1];
        *(s16 *)(ch + 0x64) = p[1];

        s32 flen = *(s32 *)(ctx + 0x70);
        s32 band_idx = 0;
        if (*(s16 *)(ch + 0x78) < 2) {
            *(u32 *)(ctx + 0x94) = *(u32 *)(ctx + 0x6180);
            *(u8 **)(ctx + 0x98) = ctx + 0x6194;
        } else {
            u32 ratio = (u32)(flen / (s32)cur_len);
            if (ratio > 1u) {
                u32 k;
                for (k = 1; (ratio >> k) > 1u; k++) {}
                band_idx = (s32)(s16)k;
            }
            if (band_idx >= *(s32 *)(ctx + 0x64)) return 0x80000022u;
            *(u32 *)(ctx + 0x94) = *(u32 *)(ctx + 0x6180 + band_idx * 4);
            *(u8 **)(ctx + 0x98) = ctx + 0x6194 + band_idx * 0x74;
        }

        s32 lo = ((s32)cur_len * *(s32 *)(ctx + 0x7c)) / flen;
        s32 hi = ((s32)cur_len * *(s32 *)(ctx + 0x80)) / flen;
        *(s32 *)(ctx + 0x74) = lo;
        *(s16 *)(ch + 0x5c) = cur_len;
        *(s32 *)(ctx + 0x78) = hi;
        *(s32 *)(ch + 0x24) = hi - lo;

        if (*(s32 *)(ctx + 0x20) == 1) {
            float x = *(float *)(ctx + 0x63e8) * (float)cur_len;
            s32 nlim = (s32)((x + x) / (float)*(s32 *)(ctx + 0x38) + g_wma_const_34001c);
            if (nlim > cur_len) nlim = cur_len;
            *(s32 *)(ctx + 0x63f0) = nlim;
            *(u32 *)(ctx + 0x63ec) = *(u32 *)(ctx + 0x63f8 + band_idx * 4);
        }
        wma_set_subframe_len(ch);
        if (i == 0) wma_sync_frame_size(ctx);
    } }
    return wma_set_window_sin_cos(ctx);
}

// @target 0x883250fc 0xe8 wma_check_nonzero_l
void wma_check_nonzero_l(const s32 *buf, s32 count, u8 *ch, s32 mode)
{
    *(u32 *)(ch + 0x2c) = 0;
    if (mode != 3 || *(s32 *)(ch + 0x28) == 0 || !buf || count < 1) return;
    { s32 i; for (i = 0; i < count; i++) {
        if (buf[i] != 0) {
            *(u32 *)(ch + 0x2c) = 1;
            return;
        }
    } }
}

// @target 0x883251e8 0xe8 wma_check_nonzero_r
void wma_check_nonzero_r(const s32 *buf, s32 count, u8 *ch, s32 mode)
{
    *(u32 *)(ch + 0x2c) = 0;
    if (mode != 3 || *(s32 *)(ch + 0x28) == 0 || !buf || count < 1) return;
    { s32 i; for (i = 0; i < count; i++) {
        if (buf[i] != 0) {
            *(u32 *)(ch + 0x2c) = 1;
            return;
        }
    } }
}
