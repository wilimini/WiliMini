/*
 * ATRAC3plus gain-location VLC decoders, GHA (tonal sine-wave) bitstream
 * parser, scale-factor decoders, and channel-unit header parser.
 * Covers 0x8833cc18 .. 0x883401e4 (30 functions).
 */
#include "me_types.h"

extern void jpeg_csc_helper_209b4(void);
extern void vme_dma_2d_c(void *addr, s32 vme_off, s32 w, s32 h, s32 stride_a, s32 stride_b, s32 mode, s32 flags);
extern void me_dcache_writeback_range(void *addr, s32 size);
extern void me_dcache_invalidate_range(void *addr, s32 size);

extern void atrac3p_get_bits(s32 nbits, const u8 *buf, u32 *bit_pos, u32 *out);
extern s32  atrac3p_vlc_read_sym(const u32 *vlc_tbl, const u8 *buf, u32 *bit_pos);
extern void atrac3p_parse_band_flags(s32 *flags_struct, const u8 *buf, u32 *bit_pos, s32 num_bands);
extern void atrac3p_gha_setup_band_flags(u8 *ch_ctx);
extern void atrac3p_gha_match_prev_waves(u8 *ch_ctx);
extern void atrac3p_gain_loc_raw_band(s32 *band, const u8 *buf, u32 *bit_pos, s32 idx);

/* Forward declarations */
void atrac3p_gain_loc_band_diff(s32 *gain_base, const u8 *buf, u32 *bit_pos, s32 band);
void atrac3p_gain_loc_ch1_band(s32 *cur_band, const s32 *ref_band, const u8 *buf, u32 *bit_pos);
s32  atrac3p_parse_gha_channel(u8 *ch_ctx, const u8 *buf, u32 *bit_pos);
void atrac3p_parse_gha_envelopes(u8 *ch_ctx, const u8 *buf, u32 *bit_pos);
s32  atrac3p_parse_gha_counts(u8 *ch_ctx, const u8 *buf, u32 *bit_pos);
void atrac3p_parse_gha_params(u8 *ch_ctx, const u8 *buf, u32 *bit_pos);
void atrac3p_parse_gha_freqs_dispatch(u8 *ch_ctx, const u8 *buf, u32 *bit_pos);
void atrac3p_parse_gha_amps_dispatch(u8 *ch_ctx, const u8 *buf, u32 *bit_pos);
void atrac3p_parse_gha_amp_sf_dispatch(u8 *ch_ctx, const u8 *buf, u32 *bit_pos);
void atrac3p_parse_gha_phases_wrap(u8 *ch_ctx, const u8 *buf, u32 *bit_pos);
void atrac3p_parse_gha_freqs_asc(u8 *band, const u8 *buf, u32 *bit_pos);
void atrac3p_parse_gha_freqs_desc(u8 *band, const u8 *buf, u32 *bit_pos);
void atrac3p_parse_gha_phases(u8 *ch_ctx, const u8 *buf, u32 *bit_pos);
s32  atrac3p_decode_sf_dispatch(u8 *ch_ctx, const u8 *buf, u32 *bit_pos);
void atrac3p_sf_apply_weights(u8 *ch_ctx);
void atrac3p_sf_apply_slope(u8 *ch_ctx);

/* @target 0x8833cc18 0xd0 atrac3p_gain_loc_band_vlc */
void atrac3p_gain_loc_band_vlc(s32 *band, const u8 *buf, u32 *bit_pos)
{
    s32 n = band[0];
    s32 i;
    if (n <= 0)
        return;

    atrac3p_get_bits(5, buf, bit_pos, (u32 *)&band[1]);
    for (i = 1; i < n; i++) {
        const u32 *tbl = (band[8 + i] - band[7 + i] > 0)
                         ? (const u32 *)0x8837369c : (const u32 *)0x88373688;
        s32 d = atrac3p_vlc_read_sym(tbl, buf, bit_pos);
        band[1 + i] = band[i] + d;
    }
}

/* @target 0x8833cce8 0xc0 atrac3p_gain_loc_ch0_diff */
void atrac3p_gain_loc_ch0_diff(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    s32 *gain_base = *(s32 **)(ch_ctx + 0x20c);
    s32 n_bands = *(s32 *)(ch_ctx + 0x248);
    s32 i;

    for (i = 0; i < gain_base[0]; i++)
        atrac3p_gain_loc_raw_band(gain_base, buf, bit_pos, i);
    for (i = 1; i < n_bands; i++)
        atrac3p_gain_loc_band_diff(gain_base, buf, bit_pos, i);
}

/* @target 0x8833cda8 0x16c atrac3p_gain_loc_band_diff */
void atrac3p_gain_loc_band_diff(s32 *gain_base, const u8 *buf, u32 *bit_pos, s32 band_idx)
{
    const u32 *tbl_neg[2];
    const u32 *tbl_pos[2];
    s32 *cur  = gain_base + band_idx * 16;
    s32 *prev = cur - 16;
    s32 n = cur[0];
    s32 i;

    tbl_neg[0] = (const u32 *)0x883736b0;
    tbl_neg[1] = (const u32 *)0x88373688;
    tbl_pos[0] = (const u32 *)0x883736c4;
    tbl_pos[1] = (const u32 *)0x8837369c;

    if (n <= 0)
        return;

    if (prev[0] < 1) {
        cur[1] = atrac3p_vlc_read_sym(tbl_neg[1], buf, bit_pos);
    } else {
        s32 d = atrac3p_vlc_read_sym(tbl_neg[0], buf, bit_pos);
        cur[1] = (prev[1] + d) & 0x1f;
    }

    for (i = 1; i < n; i++) {
        u32 no_prev = (prev[0] <= i) ? 1U : 0U;
        const u32 *tbl = (cur[8 + i] - cur[7 + i] > 0) ? tbl_pos[no_prev] : tbl_neg[no_prev];
        s32 d = atrac3p_vlc_read_sym(tbl, buf, bit_pos);
        cur[1 + i] = (no_prev == 0) ? ((prev[1 + i] + d) & 0x1f) : (cur[i] + d);
    }
}

/* @target 0x8833d048 0x94 atrac3p_gain_loc_ch1_all */
void atrac3p_gain_loc_ch1_all(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    u8 *cur_gain = *(u8 **)(ch_ctx + 0x20c);
    u8 *ref_gain = *(u8 **)(*(u8 **)(ch_ctx + 0x21c) + 0x20c);
    s32 n_bands = *(s32 *)(ch_ctx + 0x248);
    s32 b;

    for (b = 0; b < n_bands; b++)
        atrac3p_gain_loc_ch1_band((s32 *)(cur_gain + b * 0x40),
                                  (const s32 *)(ref_gain + b * 0x40), buf, bit_pos);
}

/* @target 0x8833d0dc 0x1b0 atrac3p_gain_loc_ch1_band */
void atrac3p_gain_loc_ch1_band(s32 *cur_band, const s32 *ref_band, const u8 *buf, u32 *bit_pos)
{
    const u32 *tbl_neg[2];
    s32 n = cur_band[0];
    s32 i;

    tbl_neg[0] = (const u32 *)0x883736d8;
    tbl_neg[1] = (const u32 *)0x88373688;

    if (n <= 0)
        return;

    if (ref_band[0] < 1) {
        cur_band[1] = atrac3p_vlc_read_sym(tbl_neg[0], buf, bit_pos);
    } else {
        s32 d = atrac3p_vlc_read_sym(tbl_neg[0], buf, bit_pos);
        cur_band[1] = (ref_band[1] + d) & 0x1f;
    }

    for (i = 1; i < n; i++) {
        u32 no_ref = (ref_band[0] <= i) ? 1U : 0U;
        if (cur_band[8 + i] - cur_band[7 + i] < 1) {
            s32 d = atrac3p_vlc_read_sym(tbl_neg[no_ref], buf, bit_pos);
            cur_band[1 + i] = (no_ref == 0) ? ((ref_band[1 + i] + d) & 0x1f) : (cur_band[i] + d);
        } else if (no_ref != 0) {
            s32 d = atrac3p_vlc_read_sym((const u32 *)0x8837369c, buf, bit_pos);
            cur_band[1 + i] = cur_band[i] + d;
        } else {
            u32 flag = 0;
            atrac3p_get_bits(1, buf, bit_pos, &flag);
            if (flag == 0)
                cur_band[1 + i] = ref_band[1 + i];
            else
                atrac3p_gain_loc_raw_band(cur_band, buf, bit_pos, i);
        }
    }
}

/* @target 0x8833d494 0x47c atrac3p_parse_gha_unit */
s32 atrac3p_parse_gha_unit(u8 **chs, const u8 *buf, u32 *bit_pos, s32 num_ch)
{
    s32 *hdr = *(s32 **)(*(u8 **)(chs[0] + 0x218) + 0x280);
    s32 *share_flags = hdr + 0xc4;
    s32 *inv_flags   = hdr + 0xd6;
    s32 *swap_flags  = hdr + 0xe8;
    s32 ch, b, num_bands;

    me_dcache_writeback_range(share_flags, 0x48);
    me_dcache_writeback_range(inv_flags,   0x48);
    me_dcache_writeback_range(swap_flags,  0x48);
    vme_dma_2d_c(share_flags, 0x9c00, 0x12, 1, 0, 0, 0, 0xffff);
    jpeg_csc_helper_209b4();
    vme_dma_2d_c(inv_flags,   0x9c00, 0x12, 1, 0, 0, 0, 0xffff);
    jpeg_csc_helper_209b4();
    vme_dma_2d_c(swap_flags,  0x9c00, 0x12, 1, 0, 0, 0, 0xffff);
    jpeg_csc_helper_209b4();
    me_dcache_invalidate_range(share_flags, 0x48);
    me_dcache_invalidate_range(inv_flags,   0x48);
    me_dcache_invalidate_range(swap_flags,  0x48);

    for (ch = 0; ch < num_ch; ch++) {
        u8 *gha = *(u8 **)(chs[ch] + 0x218);
        me_dcache_writeback_range(gha, 0x280);
        vme_dma_2d_c(gha, 0x9c00, 0xa0, 1, 0, 0, 0, 0xffff);
        jpeg_csc_helper_209b4();
        me_dcache_invalidate_range(gha, 0x280);
        for (b = 0; b < 16; b++) {
            *(s32 *)(gha + b * 0x28 + 0x18) = 0;
            *(s32 *)(gha + b * 0x28 + 0x1c) = 0x20;
        }
    }

    hdr[0xc3] = (s32)(hdr + 3);
    atrac3p_get_bits(1, buf, bit_pos, (u32 *)&hdr[0]);
    if (hdr[0] == 0)
        return 1;

    atrac3p_get_bits(1, buf, bit_pos, (u32 *)&hdr[1]);
    num_bands = atrac3p_vlc_read_sym((const u32 *)0x8837425c, buf, bit_pos) + 1;
    hdr[2] = num_bands;

    if (num_ch == 2) {
        atrac3p_parse_band_flags(share_flags, buf, bit_pos, num_bands);
        atrac3p_parse_band_flags(swap_flags,  buf, bit_pos, num_bands);
        atrac3p_parse_band_flags(inv_flags,   buf, bit_pos, num_bands);
    }

    for (ch = 0; ch < num_ch; ch++) {
        if (atrac3p_parse_gha_channel(chs[ch], buf, bit_pos) == 0)
            return 0;
    }

    if (num_ch == 2) {
        u32 *g0 = *(u32 **)(chs[0] + 0x218);
        u32 *g1 = *(u32 **)(chs[1] + 0x218);
        u32 *p0 = *(u32 **)(chs[0] + 0x214);
        u32 *p1 = *(u32 **)(chs[1] + 0x214);
        u32 tmp[10];
        s32 i;

        for (b = 0; b < num_bands; b++) {
            u32 *b0 = g0 + b * 10;
            u32 *b1 = g1 + b * 10;
            if (share_flags[2 + b] != 0) {
                for (i = 0; i < 10; i++)
                    b1[i] = b0[i];
                for (i = 4; i < 8; i++)
                    p1[b * 10 + i] = p0[b * 10 + i];
            }
            if (swap_flags[2 + b] != 0) {
                for (i = 0; i < 10; i++) tmp[i] = b1[i];
                for (i = 0; i < 10; i++) b1[i]  = b0[i];
                for (i = 0; i < 10; i++) b0[i]  = tmp[i];
            }
        }
    }
    return 1;
}

/* @target 0x8833d910 0x84 atrac3p_parse_gha_channel */
s32 atrac3p_parse_gha_channel(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    s32 ok;
    atrac3p_gha_setup_band_flags(ch_ctx);
    atrac3p_parse_gha_envelopes(ch_ctx, buf, bit_pos);
    ok = atrac3p_parse_gha_counts(ch_ctx, buf, bit_pos);
    if (ok != 0)
        atrac3p_parse_gha_params(ch_ctx, buf, bit_pos);
    return ok != 0;
}

/* @target 0x8833d994 0x9c atrac3p_parse_gha_envelopes */
void atrac3p_parse_gha_envelopes(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    typedef void (*env_fn_t)(u8 *, const u8 *, u32 *);
    const env_fn_t *tbl = (const env_fn_t *)0x883734dc;
    *(u32 *)(ch_ctx + 0x358) = 0;
    if (*(s32 *)(ch_ctx + 0x200) == 1)
        atrac3p_get_bits(1, buf, bit_pos, (u32 *)(ch_ctx + 0x358));
    tbl[*(u32 *)(ch_ctx + 0x358) & 1U](ch_ctx, buf, bit_pos);
}

/* @target 0x8833da30 0x128 atrac3p_parse_gha_counts */
s32 atrac3p_parse_gha_counts(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    typedef void (*cnt_fn_t)(u8 *, const u8 *, u32 *);
    const u8 *nbits_tbl = (const u8 *)0x883734e4;
    const cnt_fn_t *tbl = (const cnt_fn_t *)0x883734e8;
    s32 total = 0, b;

    atrac3p_get_bits((s32)nbits_tbl[*(s32 *)(ch_ctx + 0x200)], buf, bit_pos,
                     (u32 *)(ch_ctx + 0x35c));
    tbl[*(u32 *)(ch_ctx + 0x35c) & 3U](ch_ctx, buf, bit_pos);

    if (*(s32 *)(ch_ctx + 0x200) == 0) {
        u8 *gha = *(u8 **)(ch_ctx + 0x218);
        for (b = 0; b < 16; b++)
            total += *(s32 *)(gha + b * 0x28 + 0x20);
    } else {
        u8 *gha  = *(u8 **)(ch_ctx + 0x218);
        u8 *gha0 = *(u8 **)(*(u8 **)(ch_ctx + 0x21c) + 0x218);
        for (b = 0; b < 16; b++)
            total += *(s32 *)(gha0 + b * 0x28 + 0x20) + *(s32 *)(gha + b * 0x28 + 0x20);
    }
    if (total > 48) {
        *(u32 *)(*(u8 **)(ch_ctx + 0x224) + 8) = 0x11a;
        return 0;
    }
    return 1;
}

/* @target 0x8833db58 0xfc atrac3p_parse_gha_params */
void atrac3p_parse_gha_params(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    u8 *gha = *(u8 **)(ch_ctx + 0x218);
    u8 *hdr = *(u8 **)(gha + 0x280);
    s32 num_bands = *(s32 *)(hdr + 8);
    s32 total = 0, b;

    for (b = 0; b < num_bands; b++) {
        *(u32 *)(gha + b * 0x28 + 0x24) = *(u32 *)(hdr + 0x30c) + (u32)(total * 0x10);
        total += *(s32 *)(gha + b * 0x28 + 0x20);
    }
    *(u32 *)(hdr + 0x30c) += (u32)(total * 0x10);

    atrac3p_parse_gha_freqs_dispatch(ch_ctx, buf, bit_pos);
    if (*(s32 *)(ch_ctx + 0x200) == 1)
        atrac3p_gha_match_prev_waves(ch_ctx);
    atrac3p_parse_gha_amps_dispatch(ch_ctx, buf, bit_pos);
    if (*(s32 *)(hdr + 4) == 0)
        atrac3p_parse_gha_amp_sf_dispatch(ch_ctx, buf, bit_pos);
    atrac3p_parse_gha_phases_wrap(ch_ctx, buf, bit_pos);
}

/* @target 0x8833dc54 0x9c atrac3p_parse_gha_freqs_dispatch */
void atrac3p_parse_gha_freqs_dispatch(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    typedef void (*fn_t)(u8 *, const u8 *, u32 *);
    const fn_t *tbl = (const fn_t *)0x883734f8;
    *(u32 *)(ch_ctx + 0x360) = 0;
    if (*(s32 *)(ch_ctx + 0x200) == 1)
        atrac3p_get_bits(1, buf, bit_pos, (u32 *)(ch_ctx + 0x360));
    tbl[*(u32 *)(ch_ctx + 0x360) & 1U](ch_ctx, buf, bit_pos);
}

/* @target 0x8833dcf0 0xa0 atrac3p_parse_gha_amps_dispatch */
void atrac3p_parse_gha_amps_dispatch(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    typedef void (*fn_t)(u8 *, const u8 *, u32 *);
    const u8 *nbits_tbl = (const u8 *)0x88373500;
    const fn_t *tbl = (const fn_t *)0x88373504;
    atrac3p_get_bits((s32)nbits_tbl[*(s32 *)(ch_ctx + 0x200)], buf, bit_pos,
                     (u32 *)(ch_ctx + 0x364));
    tbl[*(u32 *)(ch_ctx + 0x364) & 3U](ch_ctx, buf, bit_pos);
}

/* @target 0x8833dd90 0xa0 atrac3p_parse_gha_amp_sf_dispatch */
void atrac3p_parse_gha_amp_sf_dispatch(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    typedef void (*fn_t)(u8 *, const u8 *, u32 *);
    const u8 *nbits_tbl = (const u8 *)0x88373514;
    const fn_t *tbl = (const fn_t *)0x88373518;
    atrac3p_get_bits((s32)nbits_tbl[*(s32 *)(ch_ctx + 0x200)], buf, bit_pos,
                     (u32 *)(ch_ctx + 0x368));
    tbl[*(u32 *)(ch_ctx + 0x368) & 3U](ch_ctx, buf, bit_pos);
}

/* @target 0x8833de30 0x1c atrac3p_parse_gha_phases_wrap */
void atrac3p_parse_gha_phases_wrap(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    atrac3p_parse_gha_phases(ch_ctx, buf, bit_pos);
}

/* @target 0x8833de4c 0x134 atrac3p_parse_gha_env_raw */
void atrac3p_parse_gha_env_raw(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    u8 *gha = *(u8 **)(ch_ctx + 0x218);
    s32 num_bands = *(s32 *)(*(u8 **)(gha + 0x280) + 8);
    s32 b;

    for (b = 0; b < num_bands; b++) {
        u8 *bd = gha + b * 0x28;
        if (*(s32 *)(ch_ctx + 0x3ac + b * 4) == 0)
            continue;
        atrac3p_get_bits(1, buf, bit_pos, (u32 *)(bd + 0x10));
        if (*(s32 *)(bd + 0x10) == 0)
            *(s32 *)(bd + 0x18) = -1;
        else
            atrac3p_get_bits(5, buf, bit_pos, (u32 *)(bd + 0x18));
        atrac3p_get_bits(1, buf, bit_pos, (u32 *)(bd + 0x14));
        if (*(s32 *)(bd + 0x14) == 0)
            *(s32 *)(bd + 0x1c) = 0x20;
        else
            atrac3p_get_bits(5, buf, bit_pos, (u32 *)(bd + 0x1c));
    }
}

/* @target 0x8833dff8 0xb4 atrac3p_parse_gha_cnt_raw */
void atrac3p_parse_gha_cnt_raw(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    u8 *gha = *(u8 **)(ch_ctx + 0x218);
    s32 num_bands = *(s32 *)(*(u8 **)(gha + 0x280) + 8);
    s32 b;

    for (b = 0; b < num_bands; b++) {
        if (*(s32 *)(ch_ctx + 0x3ac + b * 4) != 0)
            atrac3p_get_bits(4, buf, bit_pos, (u32 *)(gha + b * 0x28 + 0x20));
    }
}

/* @target 0x8833e2d4 0x134 atrac3p_parse_gha_freqs_mode0 */
void atrac3p_parse_gha_freqs_mode0(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    u8 *gha = *(u8 **)(ch_ctx + 0x218);
    s32 num_bands = *(s32 *)(*(u8 **)(gha + 0x280) + 8);
    s32 b;

    for (b = 0; b < num_bands; b++) {
        u8 *bd = gha + b * 0x28;
        s32 dir;
        if (*(s32 *)(ch_ctx + 0x3ac + b * 4) == 0)
            continue;
        if (*(s32 *)(bd + 0x20) < 2) {
            *(s32 *)(ch_ctx + 0x36c + b * 4) = 0;
        } else {
            atrac3p_get_bits(1, buf, bit_pos, (u32 *)(ch_ctx + 0x36c + b * 4));
        }
        dir = *(s32 *)(ch_ctx + 0x36c + b * 4);
        if (dir == 0)
            atrac3p_parse_gha_freqs_asc(bd, buf, bit_pos);
        else if (dir == 1)
            atrac3p_parse_gha_freqs_desc(bd, buf, bit_pos);
    }
}

/* @target 0x8833e408 0x220 atrac3p_parse_gha_freqs_asc */
void atrac3p_parse_gha_freqs_asc(u8 *band, const u8 *buf, u32 *bit_pos)
{
    s32 cnt = *(s32 *)(band + 0x20);
    u8 *waves = *(u8 **)(band + 0x24);
    s32 i;

    for (i = 0; i < cnt; i++) {
        u32 *dst = (u32 *)(waves + i * 0x10 + 0xc);
        if (i == 0) {
            atrac3p_get_bits(10, buf, bit_pos, dst);
        } else {
            s32 prev = *(s32 *)(waves + (i - 1) * 0x10 + 0xc);
            s32 nbits, base;
            if (prev < 0x200)      { nbits = 10; base = 0;     }
            else if (prev < 0x300) { nbits = 9;  base = 0x200; }
            else if (prev < 0x380) { nbits = 8;  base = 0x300; }
            else if (prev < 0x3c0) { nbits = 7;  base = 0x380; }
            else if (prev < 0x3e0) { nbits = 6;  base = 0x3c0; }
            else if (prev < 0x3f0) { nbits = 5;  base = 0x3e0; }
            else if (prev < 0x3f8) { nbits = 4;  base = 0x3f0; }
            else if (prev < 0x3fc) { nbits = 3;  base = 0x3f8; }
            else if (prev < 0x3fe) { nbits = 2;  base = 0x3fc; }
            else                   { nbits = 1;  base = 0x3fe; }
            atrac3p_get_bits(nbits, buf, bit_pos, dst);
            *dst += (u32)base;
        }
    }
}

/* @target 0x8833e628 0x160 atrac3p_parse_gha_freqs_desc */
void atrac3p_parse_gha_freqs_desc(u8 *band, const u8 *buf, u32 *bit_pos)
{
    s32 cnt = *(s32 *)(band + 0x20);
    u8 *waves = *(u8 **)(band + 0x24);
    s32 i;

    for (i = cnt - 1; i >= 0; i--) {
        u32 *dst = (u32 *)(waves + i * 0x10 + 0xc);
        s32 nbits = 10;
        if (i < cnt - 1) {
            s32 next = *(s32 *)(waves + (i + 1) * 0x10 + 0xc);
            if (next < 2)          nbits = 1;
            else if (next < 4)     nbits = 2;
            else if (next < 8)     nbits = 3;
            else if (next < 0x10)  nbits = 4;
            else if (next < 0x20)  nbits = 5;
            else if (next < 0x40)  nbits = 6;
            else if (next < 0x80)  nbits = 7;
            else if (next < 0x100) nbits = 8;
            else if (next < 0x200) nbits = 9;
            else                   nbits = 10;
        }
        atrac3p_get_bits(nbits, buf, bit_pos, dst);
    }
}

/* @target 0x8833f11c 0x128 atrac3p_parse_gha_amp_sf_vlc */
void atrac3p_parse_gha_amp_sf_vlc(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    u8 *gha = *(u8 **)(ch_ctx + 0x218);
    s32 num_bands = *(s32 *)(*(u8 **)(gha + 0x280) + 8);
    s32 b, i;

    for (b = 0; b < num_bands; b++) {
        u8 *bd = gha + b * 0x28;
        s32 cnt;
        u8 *waves;
        if (*(s32 *)(ch_ctx + 0x3ac + b * 4) == 0)
            continue;
        cnt = *(s32 *)(bd + 0x20);
        waves = *(u8 **)(bd + 0x24);
        if (cnt == 1) {
            *(s32 *)(waves + 4) = atrac3p_vlc_read_sym((const u32 *)0x883742e8, buf, bit_pos);
        } else {
            for (i = 0; i < cnt; i++)
                *(s32 *)(waves + i * 0x10 + 4) =
                    atrac3p_vlc_read_sym((const u32 *)0x883742fc, buf, bit_pos);
        }
    }
}

/* @target 0x8833f4ac 0xd8 atrac3p_parse_gha_phases */
void atrac3p_parse_gha_phases(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    u8 *gha = *(u8 **)(ch_ctx + 0x218);
    s32 num_bands = *(s32 *)(*(u8 **)(gha + 0x280) + 8);
    s32 b, i;

    for (b = 0; b < num_bands; b++) {
        u8 *bd = gha + b * 0x28;
        s32 cnt;
        u8 *waves;
        if (*(s32 *)(ch_ctx + 0x3ac + b * 4) == 0)
            continue;
        cnt = *(s32 *)(bd + 0x20);
        waves = *(u8 **)(bd + 0x24);
        for (i = 0; i < cnt; i++)
            atrac3p_get_bits(5, buf, bit_pos, (u32 *)(waves + i * 0x10 + 8));
    }
}

/* @target 0x8833f584 0x130 atrac3p_decode_scalefactors */
s32 atrac3p_decode_scalefactors(u8 **chs, const u8 *buf, u32 *bit_pos, s32 num_ch)
{
    s32 ch, i;

    if (*(s32 *)(*(u8 **)(chs[0] + 0x208) + 0xac) > 0) {
        for (ch = 0; ch < num_ch; ch++) {
            atrac3p_get_bits(2, buf, bit_pos, (u32 *)(chs[ch] + 0x338));
            if (atrac3p_decode_sf_dispatch(chs[ch], buf, bit_pos) == 0)
                return 0;
        }
    }

    for (ch = 0; ch < num_ch; ch++) {
        u32 *sf = (u32 *)(chs[ch] + 0x180);
        for (i = 0; i < 32; i++) {
            if (sf[i] > 0x3fU) {
                *(u32 *)(*(u8 **)(chs[0] + 0x224) + 8) = 0x110;
                return 0;
            }
        }
    }
    return 1;
}

/* @target 0x8833f6b4 0x88 atrac3p_decode_sf_dispatch */
s32 atrac3p_decode_sf_dispatch(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    typedef s32 (*sf_fn_t)(u8 *, const u8 *, u32 *);
    const sf_fn_t *tbl = (const sf_fn_t *)0x88373528;
    u32 idx = ((*(u32 *)(ch_ctx + 0x200) & 1U) << 2) | (*(u32 *)(ch_ctx + 0x338) & 3U);
    return tbl[idx](ch_ctx, buf, bit_pos);
}

/* @target 0x8833f73c 0x8c atrac3p_sf_mode0_raw */
s32 atrac3p_sf_mode0_raw(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    s32 n = *(s32 *)(*(u8 **)(ch_ctx + 0x208) + 0xac);
    s32 i;
    for (i = 0; i < n; i++)
        atrac3p_get_bits(6, buf, bit_pos, (u32 *)(ch_ctx + 0x180 + i * 4));
    return 1;
}

/* @target 0x8833f7c8 0x39c atrac3p_sf_mode1_ch0 */
s32 atrac3p_sf_mode1_ch0(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    u8 *cu = *(u8 **)(ch_ctx + 0x208);
    s32 n = *(s32 *)(cu + 0xac);
    s32 split, bits, base, i;

    atrac3p_get_bits(2, buf, bit_pos, (u32 *)(ch_ctx + 0x34c));
    if (*(s32 *)(ch_ctx + 0x34c) == 3) {
        atrac3p_get_bits(6, buf, bit_pos, (u32 *)(ch_ctx + 0x354));
        atrac3p_get_bits(6, buf, bit_pos, (u32 *)(ch_ctx + 0x350));
        atrac3p_sf_apply_weights(ch_ctx);
        atrac3p_get_bits(5, buf, bit_pos, (u32 *)(ch_ctx + 0x33c));
        split = *(s32 *)(ch_ctx + 0x33c);
        if (split < 0 || split > n) {
            *(u32 *)(*(u8 **)(ch_ctx + 0x224) + 8) = 0x113;
            return 0;
        }
        atrac3p_get_bits(2, buf, bit_pos, (u32 *)(ch_ctx + 0x340));
        atrac3p_get_bits(4, buf, bit_pos, (u32 *)(ch_ctx + 0x344));
        *(s32 *)(ch_ctx + 0x344) -= 7;
        for (i = 0; i < split; i++) {
            u32 v = 0;
            atrac3p_get_bits(4, buf, bit_pos, &v);
            *(s32 *)(ch_ctx + 0x180 + i * 4) += (s32)v - 7;
        }
        bits = *(s32 *)(ch_ctx + 0x340);
        if (bits > 0) {
            for (i = split; i < n; i++) {
                u32 v = 0;
                atrac3p_get_bits(bits, buf, bit_pos, &v);
                *(s32 *)(ch_ctx + 0x180 + i * 4) += (s32)v;
            }
        }
        base = *(s32 *)(ch_ctx + 0x344);
        for (i = split; i < n; i++)
            *(s32 *)(ch_ctx + 0x180 + i * 4) += base;
        for (i = 0; i < n; i++)
            *(u32 *)(ch_ctx + 0x180 + i * 4) &= 0x3fU;
        return 1;
    }

    atrac3p_get_bits(5, buf, bit_pos, (u32 *)(ch_ctx + 0x33c));
    split = *(s32 *)(ch_ctx + 0x33c);
    if (split < 0 || split > n) {
        *(u32 *)(*(u8 **)(ch_ctx + 0x224) + 8) = 0x112;
        return 0;
    }
    atrac3p_get_bits(3, buf, bit_pos, (u32 *)(ch_ctx + 0x340));
    bits = *(s32 *)(ch_ctx + 0x340);
    if (bits >= 7) {
        *(u32 *)(*(u8 **)(ch_ctx + 0x224) + 8) = 0x111;
        return 0;
    }
    atrac3p_get_bits(6, buf, bit_pos, (u32 *)(ch_ctx + 0x344));
    for (i = 0; i < split; i++)
        atrac3p_get_bits(6, buf, bit_pos, (u32 *)(ch_ctx + 0x180 + i * 4));
    base = *(s32 *)(ch_ctx + 0x344);
    if (bits < 1) {
        for (i = split; i < n; i++)
            *(s32 *)(ch_ctx + 0x180 + i * 4) = base;
    } else {
        for (i = split; i < n; i++) {
            u32 v = 0;
            atrac3p_get_bits(bits, buf, bit_pos, &v);
            *(s32 *)(ch_ctx + 0x180 + i * 4) = (s32)v + base;
        }
    }
    if (*(s32 *)(ch_ctx + 0x34c) != 0)
        atrac3p_sf_apply_slope(ch_ctx);
    return 1;
}

/* @target 0x8833fc78 0x234 atrac3p_sf_mode3_ch0 */
s32 atrac3p_sf_mode3_ch0(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    u8 *cu = *(u8 **)(ch_ctx + 0x208);
    s32 n = *(s32 *)(cu + 0xac);
    s32 tbl_off, i;
    u32 deltas[32];

    atrac3p_get_bits(2, buf, bit_pos, (u32 *)(ch_ctx + 0x34c));
    atrac3p_get_bits(2, buf, bit_pos, (u32 *)(ch_ctx + 0x348));
    tbl_off = *(s32 *)(ch_ctx + 0x348) * 0x14;

    if (*(s32 *)(ch_ctx + 0x34c) == 3) {
        atrac3p_get_bits(6, buf, bit_pos, (u32 *)(ch_ctx + 0x354));
        atrac3p_get_bits(6, buf, bit_pos, (u32 *)(ch_ctx + 0x350));
        atrac3p_sf_apply_weights(ch_ctx);
        atrac3p_get_bits(4, buf, bit_pos, &deltas[0]);
        deltas[0] = (deltas[0] - 8U) & 0x3fU;
        for (i = 1; i < n; i++) {
            u32 d = (u32)atrac3p_vlc_read_sym((const u32 *)(0x8837523c + tbl_off), buf, bit_pos);
            u32 s = d & 0xfU;
            if ((d & 8U) != 0) s |= 0xfffffff0U;
            deltas[i] = (deltas[i - 1] + s) & 0x3fU;
        }
        for (i = 0; i < n; i++)
            *(u32 *)(ch_ctx + 0x180 + i * 4) =
                (*(u32 *)(ch_ctx + 0x180 + i * 4) + deltas[i]) & 0x3fU;
    } else {
        atrac3p_get_bits(6, buf, bit_pos, (u32 *)(ch_ctx + 0x180));
        for (i = 1; i < n; i++) {
            s32 d = atrac3p_vlc_read_sym((const u32 *)(0x883751ec + tbl_off), buf, bit_pos);
            *(u32 *)(ch_ctx + 0x180 + i * 4) =
                (u32)(*(s32 *)(ch_ctx + 0x17c + i * 4) + d) & 0x3fU;
        }
        if (*(s32 *)(ch_ctx + 0x34c) != 0)
            atrac3p_sf_apply_slope(ch_ctx);
    }
    return 1;
}

/* @target 0x8833ff78 0x114 atrac3p_sf_mode2_ch1 */
s32 atrac3p_sf_mode2_ch1(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    u8 *ref_ch = *(u8 **)(ch_ctx + 0x21c);
    s32 n = *(s32 *)(*(u8 **)(ch_ctx + 0x208) + 0xac);
    const u32 *tbl;
    s32 d, i;

    atrac3p_get_bits(2, buf, bit_pos, (u32 *)(ch_ctx + 0x348));
    tbl = (const u32 *)(0x883751ec + *(s32 *)(ch_ctx + 0x348) * 0x14);
    d = atrac3p_vlc_read_sym(tbl, buf, bit_pos);
    *(u32 *)(ch_ctx + 0x180) = (u32)(*(s32 *)(ref_ch + 0x180) + d) & 0x3fU;

    for (i = 1; i < n; i++) {
        s32 prev_diff;
        d = atrac3p_vlc_read_sym(tbl, buf, bit_pos);
        prev_diff = (*(s32 *)(ch_ctx + 0x17c + i * 4) - *(s32 *)(ref_ch + 0x17c + i * 4)) & 0x3f;
        *(u32 *)(ch_ctx + 0x180 + i * 4) =
            (u32)(*(s32 *)(ref_ch + 0x180 + i * 4) + ((d + prev_diff) & 0x3f)) & 0x3fU;
    }
    return 1;
}

/* @target 0x883400d0 0xcc atrac3p_sf_apply_weights */
void atrac3p_sf_apply_weights(u8 *ch_ctx)
{
    const u8 *qu_to_grp  = (const u8 *)0x883a0af8;
    const s8 *weight_tbl = (const s8 *)0x88375d4b;
    s32 n = *(s32 *)(*(u8 **)(ch_ctx + 0x208) + 0xac);
    s32 w[12];
    s32 i, n_grp, mode;

    w[0] = *(s32 *)(ch_ctx + 0x354);
    if (n <= 0)
        return;

    n_grp = (s32)qu_to_grp[n - 1] + 1;
    mode = *(s32 *)(ch_ctx + 0x350);
    for (i = 1; i < n_grp; i++)
        w[i] = w[0] - (s32)weight_tbl[mode * 9 + i];

    for (i = 0; i < n; i++)
        *(s32 *)(ch_ctx + 0x180 + i * 4) = w[qu_to_grp[i]];
}

/* @target 0x8834019c 0x48 atrac3p_sf_apply_slope */
void atrac3p_sf_apply_slope(u8 *ch_ctx)
{
    s32 n = *(s32 *)(*(u8 **)(ch_ctx + 0x208) + 0xac);
    s32 div = *(s32 *)(ch_ctx + 0x34c) + 1;
    s32 i;
    for (i = 0; i < n; i++)
        *(s32 *)(ch_ctx + 0x180 + i * 4) -= i / div;
}

/* @target 0x883401e4 0xb0 atrac3p_parse_cu_header */
s32 atrac3p_parse_cu_header(u8 **chs, const u8 *buf, u32 *bit_pos)
{
    const u8 *qu_to_band = (const u8 *)0x8839dbe8;
    u8 *ch0 = chs[0];
    u8 *cu  = *(u8 **)(ch0 + 0x208);
    u32 raw_qus = 0;

    atrac3p_get_bits(5, buf, bit_pos, &raw_qus);
    *(u32 *)(cu + 0xb0) = raw_qus + 1U;
    if (raw_qus - 0x1cU < 3U)
        *(u32 *)(*(u8 **)(ch0 + 0x224) + 8) = 4;
    *(u32 *)(cu + 0xb4) = (u32)qu_to_band[raw_qus + 1U] + 1U;
    atrac3p_get_bits(1, buf, bit_pos, (u32 *)(cu + 0xc0));
    return 1;
}
