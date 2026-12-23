/*
 * G.729 / G.729B / G.729D / G.729E voice codec ME commands, bitstream
 * pack/unpack, comfort-noise SID gain & LSP decoding/prediction/conversion.
 * Covers 0x8837bb54 .. 0x8837da1c (30 functions).
 */
#include "me_types.h"

extern void  jpeg_csc_fn_1e44c(void *dst, s32 val, s32 len);
extern float jpeg_csc_flt_1de30(float x);
extern float jpeg_csc_flt_1db08(float x);
extern float jpeg_csc_flt_1e0f4(float x);

/* Existing / sibling functions in 15_voice */
extern void voice_fn_7c38c(void *api_ctx, void *dec_state);
extern void voice_fn_7c5a0(void *api_ctx, void *enc_state);
extern void voice_flt_7d588(float min_gap, float *lsf);
extern void voice_fn_7d78c(const float *lsf_q, float *freq_prev);
extern void voice_fn_7da3c(const void *src, void *dst, s32 n);
extern void voice_fn_7db7c(void *dec_core);
extern void voice_flt_7dca8(u32 *prm, u32 vo, u32 *synth_buf, void *az_buf,
                            u32 *t0_first, u32 *bwd_flag, u32 *lp_order,
                            u32 *rate_out, void *dec_core);
extern void voice_flt_7ee50(void *synth, void *az_buf, u32 *t0_first, void *dec_core);
extern void voice_flt_7eda8(float *sig, s32 len, void *dec_core);
extern void voice_helper_7ee3c(void *dec_core);
extern void voice_helper_7f3f4(void *dec_core);
extern void voice_fn_7f44c(void *dec_core);
extern void voice_fn_7f4f4(u32 g1, u32 g2, u32 g3, u32 t0, void *synth_sub,
                           void *az_sub, float *out_sub, u32 *vo_out,
                           u32 sub_mode, u32 lp_order, u32 rate, void *dec_core);
extern void voice_fn_802f8(u32 vad_en, void *enc_core);
extern s32  voice_flt_805ac(u32 *prm, s32 frame_cnt, u32 vad_en, u32 rate, void *enc_core);
extern void voice_fn_81988(void *enc_core);
extern void voice_helper_83148(void *enc_core);
extern void voice_flt_8315c(u32 sig_ptr, s32 len, void *enc_core);
extern void voice_flt_860e0(float sid_gain, void *exc, void *seed, s32 mode, void *cng_state);

#define R_F32(addr) (*(const float *)(addr))
#define R_U32(addr) (*(const u32 *)(addr))
#define R_S32(addr) (*(const s32 *)(addr))

/* Forward declarations */
s32  g729_dec_frame(const u8 *bitstream, s16 *pcm_out, u32 *state);
s32  g729_dec_init_state(void *api_ctx, u8 *state);
s32  g729_dec_set_params(const s32 *api_ctx, s32 *state);
s32  g729_enc_frame(const s16 *pcm_in, u8 *bitstream, u32 *state);
s32  g729_enc_init_state(const u32 *api_ctx, u32 *state);
s32  g729_enc_sync_status(u8 *api_ctx, const u32 *state);
s32  g729_pack_bitstream(const u32 *prm, u8 *out_bytes, u32 *out_bits, u8 *err_ctx);
void g729_put_bits(s32 val, s32 nbits, u8 *buf, u32 bit_pos);
s32  g729_unpack_bitstream(u8 *in_bytes, u8 *prm_out, u32 nbits, u32 *bfi, u8 *err_ctx);
u32  g729_get_bits(s32 nbits, const u8 *buf, u32 bit_pos);
void g729_cng_lsp_decode(const s32 *idx, float *lsp_out, float *freq_prev, u8 *err_ctx);
void g729_cng_init(u8 *cng_state);
void g729_lsp_to_lpc(const float *lsp, float *a);
void g729_get_lsp_pol(const float *lsp, float *f);
void g729_int_lpc_2sub(const float *lsp_old, const float *lsp_new, float *az_out);
void g729_lsp_prev_compose(const float *lsf_ele, float *lsf_out, const float *fg,
                           const float *freq_prev, const float *fg_sum);
void g729_lsp_stability(float *lsf, u8 *err_ctx);
u32  g729_check_parity_pitch(u32 pitch_idx, s32 parity);
void g729_qua_sid_gain_avg(const float *ener, s32 count, float *enerq, s32 *idx_out);
s32  g729_qua_sid_gain(float ener, float *enerq);

/* @target 0x8837bb54 0x9c me_cmd_voice_enc_init */
u32 me_cmd_voice_enc_init(u32 *ctx, u32 rate, u32 vad_en)
{
    if (ctx == (u32 *)0)
        return 0x80680001U;
    ctx[0] = rate;
    ctx[1] = vad_en;
    if (g729_enc_init_state(ctx, ctx + 6) == 0) {
        g729_enc_sync_status((u8 *)ctx, ctx + 6);
        return 0;
    }
    {
        u32 e = ctx[5];
        if (e >= 0x65U && e <= 0x67U)
            return 0;
        if (e - 0x101U <= 2U)
            return 0x80680000U;
        return 0x80680004U;
    }
}

/* @target 0x8837bbf0 0xac me_cmd_voice_enc_run */
u32 me_cmd_voice_enc_run(u8 *ctx, const s16 *pcm_in, u8 *bitstream)
{
    s32 rc;
    if (ctx == (u8 *)0)
        return 0x80680001U;
    rc = g729_enc_frame(pcm_in, bitstream, (u32 *)(ctx + 0x18));
    g729_enc_sync_status(ctx, (const u32 *)(ctx + 0x18));
    voice_fn_7c5a0(ctx, ctx + 0x18);
    if (rc == 0)
        return *(u32 *)(ctx + 0x10);
    {
        u32 e = *(u32 *)(ctx + 0x14);
        if (e >= 0x65U && e <= 0x67U)
            return 0;
        if (e - 0x101U <= 2U)
            return 0x80680000U;
        return 0x80680004U;
    }
}

/* @target 0x8837bc9c 0x94 me_cmd_voice_dec_init */
u32 me_cmd_voice_dec_init(u8 *ctx)
{
    if (ctx == (u8 *)0)
        return 0x80680001U;
    if (g729_dec_init_state(ctx, ctx + 0x14) == 0) {
        voice_fn_7c38c(ctx, ctx + 0x14);
        return 0;
    }
    {
        u32 e = *(u32 *)(ctx + 0x10);
        if (e >= 0x65U && e <= 0x67U)
            return 0;
        if (e - 0x101U <= 2U)
            return 0x80680000U;
        return 0x80680004U;
    }
}

/* @target 0x8837bd30 0xc0 me_cmd_voice_dec_run */
u32 me_cmd_voice_dec_run(u32 *ctx, u32 nbits, u32 bfi, const u8 *bitstream, s16 *pcm_out)
{
    s32 rc;
    if (ctx == (u32 *)0)
        return 0x80680001U;
    ctx[0] = nbits;
    ctx[1] = bfi;
    g729_dec_set_params((const s32 *)ctx, (s32 *)(ctx + 5));
    rc = g729_dec_frame(bitstream, pcm_out, ctx + 5);
    voice_fn_7c38c(ctx, ctx + 5);
    if (rc == 0)
        return ctx[2];
    {
        u32 e = ctx[4];
        if (e >= 0x65U && e <= 0x67U)
            return 0;
        if (e - 0x101U <= 2U)
            return 0x80680000U;
        return 0x80680004U;
    }
}

/* @target 0x8837bdf0 0x428 g729_dec_frame */
s32 g729_dec_frame(const u8 *bitstream, s16 *pcm_out, u32 *state)
{
    u8 az_buf[256];
    float pst_out[80];
    u32 t0_first[4];
    u32 bfi = state[1];
    u32 nbits = state[0];
    u32 lp_order = 10, rate_out = 0, vo_sub = 0;
    u32 *prm = state + 0x477;
    u32 *dec_core = state + 2;
    u32 *synth = state + 0x427;
    u32 sub_mode, i;
    float *fstate = (float *)state;

    state[0x4ae] = 0;
    if (g729_unpack_bitstream((u8 *)bitstream, (u8 *)prm, nbits, &bfi, (u8 *)(state + 0x493)) != 0)
        return -1;

    state[1] = bfi;
    if (nbits == 0x50U) {
        state[0x47c] = g729_check_parity_pitch(state[0x47b], (s32)state[0x47c]);
    } else if (nbits == 0x76U) {
        if (state[0x479] == 0) {
            state[0x47d] -= (u32)((s32)(state[0x47c] << 30) >> 31);
            state[0x47d] = g729_check_parity_pitch(state[0x47c], (s32)state[0x47d]);
        } else {
            state[0x47b] -= (u32)((s32)(state[0x47a] << 30) >> 31);
            state[0x47b] = g729_check_parity_pitch(state[0x47a], (s32)state[0x47b]);
        }
    }

    prm[0] = bfi;
    if (bfi == 1U && state[0x491] < 0x40U)
        nbits = 0;
    else if (bfi == 1U)
        nbits = state[0x491];

    voice_flt_7dca8(prm, state[0x48c], state + 0x3e6, az_buf, t0_first,
                    state + 0x492, &lp_order, &rate_out, dec_core);

    if (lp_order != state[0x490]) {
        voice_fn_7f44c(dec_core);
        voice_helper_7f3f4(dec_core);
    }

    if (nbits == 0x76U) {
        sub_mode = 0x20U;
        if (state[0x479] == 1U && state[0x492] == 1U) {
            fstate[0x48f] -= R_F32(0x8835a908);
            if (fstate[0x48f] < 0.0f) fstate[0x48f] = 0.0f;
            fstate[0x48d] -= R_F32(0x8835a90c);
            if (fstate[0x48d] < 0.0f) fstate[0x48d] = 0.0f;
            fstate[0x48e] -= R_F32(0x8835a910);
            if (fstate[0x48e] < 0.0f) fstate[0x48e] = 0.0f;
        } else {
            fstate[0x48f] += R_F32(0x8835a908);
            if (fstate[0x48f] > R_F32(0x88340028)) fstate[0x48f] = R_F32(0x88340028);
            fstate[0x48d] += R_F32(0x8835a90c);
            if (fstate[0x48d] > R_F32(0x88340054)) fstate[0x48d] = R_F32(0x88340054);
            fstate[0x48e] += R_F32(0x8835a910);
            if (fstate[0x48e] > R_F32(0x8834006c)) fstate[0x48e] = R_F32(0x8834006c);
        }
    } else {
        sub_mode = 0x14U;
        fstate[0x48d] = R_F32(0x88340054);
        state[0x48e]  = R_U32(0x8835a904);
        fstate[0x48f] = R_F32(0x8834001c);
    }

    for (i = 0; i < 80U; i++)
        pst_out[i] = ((float *)synth)[i];

    if (lp_order == 10U) {
        voice_flt_7ee50(synth, az_buf, t0_first, dec_core);
    } else {
        u8 *az_p = az_buf;
        state[0x48c] = 0;
        for (i = 0; i < 80U; i += 40U) {
            voice_fn_7f4f4(state[0x48d], state[0x48e], state[0x48f], t0_first[0],
                           synth + i, az_p, pst_out + i, &vo_sub,
                           sub_mode, lp_order, rate_out, dec_core);
            az_p += lp_order * 4U + 4U;
            if (vo_sub != 0)
                state[0x48c] = vo_sub;
        }
    }

    voice_flt_7eda8(pst_out, 80, dec_core);
    state[0x490] = lp_order;
    state[0x491] = nbits;

    for (i = 0; i < 80U; i++) {
        float v = pst_out[i];
        float rnd = R_F32(0x8834001c);
        float hi  = R_F32(0x8835a914);
        float lo  = R_F32(0x8835a918);
        v = (v >= 0.0f) ? (v + rnd) : (v - rnd);
        if (v > hi) v = hi;
        if (v < lo) v = lo;
        pcm_out[i] = (s16)(s32)v;
    }

    return (state[0x4ae] == 0) ? 0 : -1;
}

/* @target 0x8837c220 0x10c g729_dec_init_state */
s32 g729_dec_init_state(void *api_ctx, u8 *state)
{
    const u32 *init_lsp = (const u32 *)0x8835a91c;
    u32 g_init = R_U32(0x8835a944);
    s32 i;
    (void)api_ctx;

    jpeg_csc_fn_1e44c(state, 0, 0x12bc);
    for (i = 0; i < 10; i++)
        *(u32 *)(state + 0x3b4 + i * 4) = init_lsp[i];
    *(u32 *)(state + 0x7ec) = g_init;
    *(u32 *)(state + 0x7f0) = g_init;
    *(u32 *)(state + 0x7f4) = g_init;
    *(u32 *)(state + 0x7f8) = g_init;
    *(u32 *)(state + 0x1240) = 10;
    *(u32 *)(state + 0x1244) = 0x50;

    voice_fn_7db7c(state + 8);
    voice_fn_7f44c(state + 8);
    voice_helper_7f3f4(state + 8);
    voice_helper_7ee3c(state + 8);
    g729_cng_init(state + 0x124c);
    return 0;
}

/* @target 0x8837c32c 0x60 g729_dec_set_params */
s32 g729_dec_set_params(const s32 *api_ctx, s32 *state)
{
    s32 nbits = api_ctx[0];
    if (nbits != 0 && nbits != 0x10 && nbits != 0x40 && nbits != 0x50 && nbits != 0x76)
        return -1;
    if ((u32)api_ctx[1] >= 2U)
        return -1;
    state[0] = nbits;
    state[1] = api_ctx[1];
    return 0;
}

/* @target 0x8837c3ec 0xfc g729_enc_frame */
s32 g729_enc_frame(const s16 *pcm_in, u8 *bitstream, u32 *state)
{
    u32 prm[20];
    u32 out_bits = 0;
    float *speech;
    s32 i;

    for (i = 0; i < 18; i++)
        prm[i] = 0;
    state[0x5db] = 0;
    state[2] = 0;
    state[0x5dc] = (state[0x5dc] == 0x7fffU) ? 0x100U : (state[0x5dc] + 1U);

    speech = (float *)state[0xf6];
    for (i = 0; i < 80; i++)
        speech[i] = (float)pcm_in[i];

    voice_flt_8315c(state[0xf6], 80, state + 3);
    if (voice_flt_805ac(prm, (s32)state[0x5dc], state[1], state[0], state + 3) != 0)
        return -1;
    if (g729_pack_bitstream(prm, bitstream, &out_bits, (u8 *)(state + 0x5c0)) != 0)
        return -1;
    state[2] = out_bits;
    return (state[0x5db] == 0) ? 0 : -1;
}

/* @target 0x8837c4e8 0xb0 g729_enc_init_state */
s32 g729_enc_init_state(const u32 *api_ctx, u32 *state)
{
    jpeg_csc_fn_1e44c(state, 0, 0x1774);
    if (api_ctx[0] >= 3U || api_ctx[1] >= 2U)
        return -1;
    state[0] = api_ctx[0];
    state[1] = api_ctx[1];
    state[0x5dc] = 0;
    voice_helper_83148(state + 3);
    voice_fn_802f8(state[1], state + 3);
    if (state[1] == 1U)
        voice_fn_81988(state + 3);
    return 0;
}

/* @target 0x8837c5c8 0x88 g729_enc_sync_status */
s32 g729_enc_sync_status(u8 *api_ctx, const u32 *state)
{
    if (api_ctx == (u8 *)0 || state == (const u32 *)0)
        return -1;
    jpeg_csc_fn_1e44c(api_ctx + 8, 0, 0x10);
    *(u32 *)(api_ctx + 0x08) = state[0];
    *(u32 *)(api_ctx + 0x0c) = state[1];
    *(u32 *)(api_ctx + 0x10) = state[2];
    *(u32 *)(api_ctx + 0x14) = state[0x5db];
    return 0;
}

/* @target 0x8837c650 0x240 g729_pack_bitstream */
s32 g729_pack_bitstream(const u32 *prm, u8 *out_bytes, u32 *out_bits, u8 *err_ctx)
{
    const s32 *bits_tbl;
    s32 i, n, pos = 0;

    switch (prm[0]) {
    case 0:
        *out_bits = 0;
        return 0;
    case 1:
        *out_bits = 0x10;
        bits_tbl = (const s32 *)0x883cd630;
        n = 4;
        break;
    case 2:
        *out_bits = 0x40;
        bits_tbl = (const s32 *)0x883cd640;
        n = 10;
        break;
    case 3:
        *out_bits = 0x50;
        bits_tbl = (const s32 *)0x883cd5d4;
        n = 11;
        break;
    case 4:
        *out_bits = 0x76;
        pos = 2;
        if (prm[1] == 0) {
            out_bytes[0] = 0x00;
            bits_tbl = (const s32 *)0x883cd668;
            n = 17;
        } else {
            out_bytes[0] = 0xc0;
            bits_tbl = (const s32 *)0x883cd6ac;
            n = 15;
        }
        for (i = 0; i < n; i++) {
            g729_put_bits((s32)prm[i + 2], bits_tbl[i], out_bytes, (u32)pos);
            pos += bits_tbl[i];
        }
        return 0;
    default:
        *(u32 *)(err_ctx + 0x6c) = 0x101;
        return -1;
    }

    for (i = 0; i < n; i++) {
        g729_put_bits((s32)prm[i + 1], bits_tbl[i], out_bytes, (u32)pos);
        pos += bits_tbl[i];
    }
    return 0;
}

/* @target 0x8837c890 0x88 g729_put_bits */
void g729_put_bits(s32 val, s32 nbits, u8 *buf, u32 bit_pos)
{
    u8 *dst = buf + (bit_pos >> 3);
    u32 rem = 8U - (bit_pos & 7U);
    u32 shifted = ((u32)(val << ((16U - (u32)nbits) & 31U)) & 0xffffU) << (rem & 31U);
    s32 total = (s32)(bit_pos & 7U) + nbits;
    u8 tmp[4];
    s32 i = 0;

    tmp[0] = (u8)((((u32)*dst >> (rem & 31U)) << (rem & 31U)) | (shifted >> 16));
    tmp[1] = (u8)(shifted >> 8);
    tmp[2] = (u8)shifted;
    while (total > 0) {
        *dst++ = tmp[i++];
        total -= 8;
    }
}

/* @target 0x8837c918 0x294 g729_unpack_bitstream */
s32 g729_unpack_bitstream(u8 *in_bytes, u8 *prm_out, u32 nbits, u32 *bfi, u8 *err_ctx)
{
    const s32 *bits_tbl;
    u32 *prm = (u32 *)prm_out;
    u32 i, n, pos = 0;

    if (nbits == 0U) {
        prm[1] = 0;
        return 0;
    } else if (nbits == 0x10U) {
        prm[1] = 1;
        bits_tbl = (const s32 *)0x883cd630;
        n = 4;
    } else if (nbits == 0x40U) {
        prm[1] = 2;
        bits_tbl = (const s32 *)0x883cd640;
        n = 10;
    } else if (nbits == 0x50U) {
        prm[1] = 3;
        bits_tbl = (const s32 *)0x883cd5d4;
        n = 11;
    } else if (nbits == 0x76U) {
        u32 b0, b1;
        prm[1] = 4;
        b0 = (g729_get_bits(1, in_bytes, 0) != 0U) ? 1U : 0U;
        b1 = (g729_get_bits(1, in_bytes, 1) != 0U) ? 1U : 0U;
        if (b0 != b1) {
            *bfi = 1;
            in_bytes[0] &= 0xc0U;
            for (i = 1; i < 15U; i++)
                in_bytes[i] = 0;
        }
        prm[2] = b0;
        pos = 2;
        if (b0 == 0U) {
            bits_tbl = (const s32 *)0x883cd668;
            n = 17;
        } else {
            bits_tbl = (const s32 *)0x883cd6ac;
            n = 15;
        }
        for (i = 0; i < n; i++) {
            prm[3 + i] = g729_get_bits(bits_tbl[i], in_bytes, pos);
            pos += (u32)bits_tbl[i];
        }
        return 0;
    } else {
        *(u32 *)(err_ctx + 0x6c) = 0x102;
        return -1;
    }

    for (i = 0; i < n; i++) {
        prm[2 + i] = g729_get_bits(bits_tbl[i], in_bytes, pos);
        pos += (u32)bits_tbl[i];
    }
    return 0;
}

/* @target 0x8837cbac 0x88 g729_get_bits */
u32 g729_get_bits(s32 nbits, const u8 *buf, u32 bit_pos)
{
    u32 total = (bit_pos & 7U) + (u32)nbits;
    const u8 *p = buf + (bit_pos >> 3);
    u32 v;

    if (total < 9U)
        v = (u32)p[0] << 16;
    else if (total < 17U)
        v = ((u32)p[0] << 16) | ((u32)p[1] << 8);
    else
        v = ((u32)p[0] << 16) | ((u32)p[1] << 8) | (u32)p[2];

    return ((v << (bit_pos & 7U)) & 0xffffffU) >> ((24U - (u32)nbits) & 31U);
}

/* @target 0x8837cc34 0x164 g729_dec_cng */
void g729_dec_cng(float cur_ener, s32 past_ftype, const s32 *prm, void *exc,
                  float *lsp_old, float *az_out, void *seed, float *freq_prev, u8 *cng_state)
{
    const float *sid_gain_tbl = (const float *)0x883cdf44;
    float *lsp_sid = (float *)(cng_state + 0x0c);
    float enerq = 0.0f;
    s32 idx = 0;

    if (prm[0] == 0) {
        if (past_ftype >= 2) {
            g729_qua_sid_gain_avg(&cur_ener, 0, &enerq, &idx);
            *(float *)(cng_state + 0x34) = sid_gain_tbl[idx];
        }
    } else {
        *(float *)(cng_state + 0x34) = sid_gain_tbl[prm[4]];
        g729_cng_lsp_decode(prm + 1, lsp_sid, freq_prev, cng_state);
    }

    if (past_ftype < 2) {
        *(float *)(cng_state + 8) =
            *(float *)(cng_state + 8) * R_F32(0x8835a948) +
            *(float *)(cng_state + 0x34) * R_F32(0x88340018);
    } else {
        *(float *)(cng_state + 8) = *(float *)(cng_state + 0x34);
    }

    voice_flt_860e0(*(float *)(cng_state + 8), exc, seed, 0, cng_state);
    g729_int_lpc_2sub(lsp_old, lsp_sid, az_out);
    voice_fn_7da3c(lsp_sid, lsp_old, 10);
}

/* @target 0x8837cd98 0x1d0 g729_cng_lsp_decode */
void g729_cng_lsp_decode(const s32 *idx, float *lsp_out, float *freq_prev, u8 *err_ctx)
{
    const float *cb1    = (const float *)0x883cb504;
    const float *cb2    = (const float *)0x883cc904;
    const s32   *map1   = (const s32   *)0x883cdfc4;
    const s32   *map2_l = (const s32   *)0x883ce044;
    const s32   *map2_h = (const s32   *)0x883ce084;
    const float *fg     = (const float *)0x883ccf44;
    const float *fg_sum = (const float *)0x883ce0c4;
    float lsf_ele[10];
    float lsf_q[10];
    s32 i, i2 = idx[2];

    voice_fn_7da3c(cb1 + map1[idx[1]] * 10, lsf_ele, 10);
    for (i = 0; i < 5; i++)
        lsf_ele[i] += cb2[map2_l[i2] * 10 + i];
    for (i = 0; i < 5; i++)
        lsf_ele[5 + i] += cb2[map2_h[i2] * 10 + 5 + i];

    voice_flt_7d588(R_F32(0x8835a94c), lsf_ele);
    g729_lsp_prev_compose(lsf_ele, lsf_q, fg + idx[0] * 40, freq_prev, fg_sum + idx[0] * 10);
    voice_fn_7d78c(lsf_ele, freq_prev);
    g729_lsp_stability(lsf_q, err_ctx);
    for (i = 0; i < 10; i++)
        lsp_out[i] = jpeg_csc_flt_1de30(lsf_q[i]);
}

/* @target 0x8837cf68 0x74 g729_cng_init */
void g729_cng_init(u8 *cng_state)
{
    const float *init_lsf = (const float *)0x883cdeac;
    float *lsp = (float *)(cng_state + 0x0c);
    s32 i;
    for (i = 0; i < 10; i++)
        lsp[i] = jpeg_csc_flt_1de30(init_lsf[i]);
    *(u32 *)(cng_state + 0x34) = R_U32(0x883cdf44);
}

/* @target 0x8837cfdc 0xd0 g729_lsp_to_lpc */
void g729_lsp_to_lpc(const float *lsp, float *a)
{
    float f1[8], f2[8];
    float half = R_F32(0x8834001c);
    s32 i;

    g729_get_lsp_pol(lsp, f1);
    g729_get_lsp_pol(lsp + 1, f2);
    for (i = 5; i > 0; i--) {
        f1[i] += f1[i - 1];
        f2[i] -= f2[i - 1];
    }
    a[0] = R_F32(0x88340024);
    for (i = 1; i <= 5; i++) {
        a[i]      = (f1[i] + f2[i]) * half;
        a[11 - i] = (f1[i] - f2[i]) * half;
    }
}

/* @target 0x8837d0ac 0xb8 g729_get_lsp_pol */
void g729_get_lsp_pol(const float *lsp, float *f)
{
    float m2 = R_F32(0x8835a950);
    s32 i, j;

    f[0] = R_F32(0x88340024);
    f[1] = lsp[0] * m2;
    for (i = 2; i <= 5; i++) {
        float b = lsp[(i - 1) * 2] * m2;
        f[i] = b * f[i - 1] + 2.0f * f[i - 2];
        for (j = i - 1; j > 1; j--)
            f[j] += b * f[j - 1] + f[j - 2];
        f[1] += b;
    }
}

/* @target 0x8837d234 0x88 g729_int_lpc_2sub */
void g729_int_lpc_2sub(const float *lsp_old, const float *lsp_new, float *az_out)
{
    float half = R_F32(0x8834001c);
    float lsp_mid[10];
    s32 i;
    for (i = 0; i < 10; i++)
        lsp_mid[i] = lsp_old[i] * half + lsp_new[i] * half;
    g729_lsp_to_lpc(lsp_mid, az_out);
    g729_lsp_to_lpc(lsp_new, az_out + 11);
}

/* @target 0x8837d2bc 0xf4 g729_int_qlpc_lsf */
void g729_int_qlpc_lsf(const float *lsp_old, const float *lsp_new,
                       float *lsf_int, float *lsf_new, float *az_out)
{
    float half = R_F32(0x8834001c);
    float lsp_mid[10];
    s32 i;
    for (i = 0; i < 10; i++)
        lsp_mid[i] = lsp_old[i] * half + lsp_new[i] * half;
    g729_lsp_to_lpc(lsp_mid, az_out);
    for (i = 0; i < 10; i++)
        lsf_int[i] = jpeg_csc_flt_1db08(lsp_mid[i]);
    for (i = 0; i < 10; i++)
        lsf_new[i] = jpeg_csc_flt_1db08(lsp_new[i]);
}

/* @target 0x8837d3b0 0x128 g729_lsp_get_quant */
void g729_lsp_get_quant(const float *cb1, const float *cb2, s32 code0, s32 code1, s32 code2,
                        const float *fg, const float *freq_prev, float *lsf_out,
                        const float *fg_sum, float *lsf_ele_out, u8 *err_ctx)
{
    float lsf_ele[10];
    s32 i;
    for (i = 0; i < 5; i++)
        lsf_ele[i] = cb1[code0 * 10 + i] + cb2[code1 * 10 + i];
    for (i = 0; i < 5; i++)
        lsf_ele[5 + i] = cb1[code0 * 10 + 5 + i] + cb2[code2 * 10 + 5 + i];

    voice_flt_7d588(R_F32(0x8835a94c), lsf_ele);
    voice_flt_7d588(R_F32(0x8835a954), lsf_ele);
    g729_lsp_prev_compose(lsf_ele, lsf_out, fg, freq_prev, fg_sum);
    voice_fn_7da3c(lsf_ele, lsf_ele_out, 10);
    g729_lsp_stability(lsf_out, err_ctx);
}

/* @target 0x8837d5e0 0x70 g729_lsp_prev_compose */
void g729_lsp_prev_compose(const float *lsf_ele, float *lsf_out, const float *fg,
                           const float *freq_prev, const float *fg_sum)
{
    s32 i, j;
    for (i = 0; i < 10; i++) {
        float acc = lsf_ele[i] * fg_sum[i];
        for (j = 0; j < 4; j++)
            acc += freq_prev[j * 10 + i] * fg[j * 10 + i];
        lsf_out[i] = acc;
    }
}

/* @target 0x8837d650 0x74 g729_lsp_prev_extract */
void g729_lsp_prev_extract(const float *lsf, float *lsf_ele, const float *fg,
                           const float *freq_prev, const float *fg_sum_inv)
{
    s32 i, j;
    for (i = 0; i < 10; i++) {
        float acc = lsf[i];
        for (j = 0; j < 4; j++)
            acc -= freq_prev[j * 10 + i] * fg[j * 10 + i];
        lsf_ele[i] = acc * fg_sum_inv[i];
    }
}

/* @target 0x8837d6c4 0xc8 g729_lsp_stability */
void g729_lsp_stability(float *lsf, u8 *err_ctx)
{
    float min_gap = R_F32(0x8835a95c);
    s32 i;

    for (i = 0; i < 9; i++) {
        if (lsf[i + 1] - lsf[i] < 0.0f) {
            float t = lsf[i + 1];
            lsf[i + 1] = lsf[i];
            lsf[i] = t;
        }
    }
    if (lsf[0] < R_F32(0x8835a958)) {
        lsf[0] = R_F32(0x8835a958);
        *(u32 *)(err_ctx + 0x6c) = 0x65;
    }
    for (i = 0; i < 9; i++) {
        if (lsf[i + 1] - lsf[i] < min_gap)
            lsf[i + 1] = lsf[i] + min_gap;
    }
    if (lsf[9] > R_F32(0x8835a960)) {
        lsf[9] = R_F32(0x8835a960);
        *(u32 *)(err_ctx + 0x6c) = 0x66;
    }
}

/* @target 0x8837d7fc 0x30 g729_parity_pitch */
u32 g729_parity_pitch(u32 pitch_idx)
{
    u32 v = pitch_idx >> 1;
    u32 sum = 1;
    u32 i;
    for (i = 0; i < 6U; i++) {
        v >>= 1;
        sum += v & 1U;
    }
    return sum & 1U;
}

/* @target 0x8837d82c 0x34 g729_check_parity_pitch */
u32 g729_check_parity_pitch(u32 pitch_idx, s32 parity)
{
    u32 v = pitch_idx >> 1;
    s32 sum = 1;
    u32 i;
    for (i = 0; i < 6U; i++) {
        v >>= 1;
        sum += (s32)(v & 1U);
    }
    return (u32)(sum + parity) & 1U;
}

/* @target 0x8837d860 0x7c g729_qua_sid_gain_avg */
void g729_qua_sid_gain_avg(const float *ener, s32 count, float *enerq, s32 *idx_out)
{
    const float *fact = (const float *)0x883cdf38;
    float avg = 0.0f;
    s32 i;

    if (count == 0) {
        avg = ener[0] * fact[0];
    } else {
        for (i = 0; i < count; i++)
            avg += ener[i];
        avg *= fact[count];
    }
    *idx_out = g729_qua_sid_gain(avg, enerq);
}

/* @target 0x8837d8dc 0x140 g729_qua_sid_gain */
s32 g729_qua_sid_gain(float ener, float *enerq)
{
    s32 idx;
    float db;

    if (ener <= R_F32(0x8835a964)) {
        *enerq = R_F32(0x8835a968);
        return 0;
    }
    db = jpeg_csc_flt_1e0f4(ener) * R_F32(0x88340034);
    if (db <= R_F32(0x8835a96c)) {
        *enerq = R_F32(0x8835a968);
        return 0;
    }
    if (db >= R_F32(0x8835a970)) {
        *enerq = R_F32(0x8835a974);
        return 31;
    }
    if (db <= R_F32(0x8835a978)) {
        idx = (s32)((db + R_F32(0x88340034)) * R_F32(0x88340028));
        if (idx < 1) idx = 1;
        *enerq = (float)idx * R_F32(0x8835a97c) - R_F32(0x88340004);
        return idx;
    }
    idx = (s32)((db - R_F32(0x8835a980)) * R_F32(0x8834001c));
    if (idx < 6) idx = 6;
    *enerq = (float)idx * 2.0f + R_F32(0x8835a97c);
    return idx;
}

/* @target 0x8837da1c 0x20 g729_set_zero */
void g729_set_zero(u32 *dst, s32 n)
{
    while (n > 0) {
        *dst++ = 0;
        n--;
    }
}
