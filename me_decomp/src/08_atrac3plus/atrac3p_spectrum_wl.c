/*
 * ATRAC3plus bitstream reader, VME Huffman/VLC spectrum decoder, word-length
 * decoder, stereo swap/polarity, spectral noise-fill, and channel-unit setup.
 * Covers 0x88340294 .. 0x88342a30 (30 functions).
 */
#include "me_types.h"

extern void vme_load_microcode(const void *ucode);
extern void jpeg_csc_helper_209b4(void);
extern void jpeg_csc_helper_209d0(void);
extern void vme_cmd_18_sync(void);
extern void vme_cmd_03_start(void);
extern void vme_cmd_08(void);
extern void vme_set_ctrl_1c(s32 val);
extern void vme_clear_ctrl_1c(void);
extern void vme_cmd_21(s32 addr, s32 len);
extern void vme_dma_load_a(const void *src, s32 vme_dst, s32 len);
extern void vme_dma_2d_c(void *addr, s32 vme_off, s32 w, s32 h, s32 stride_a, s32 stride_b, s32 mode, s32 flags);
extern void me_vme_bus_enable(void);
extern void me_vme_bus_disable(void);
extern void me_dcache_writeback_range(void *addr, s32 size);
extern void me_dcache_invalidate_range(void *addr, s32 size);

extern s32  atrac3_fn_38734(s32 lo, s32 hi, s32 shift);
extern void atrac3p_init_synth_bufs(u32 *ptrs, s32 count, u32 base_addr);
extern void atrac3p_synth_channel_unit(s32 **shifts_arr, void *pcm_out, s32 out_ch,
                                       s32 sample_bytes, s32 block_samples,
                                       u32 **buf_pair, s32 num_bands, s32 num_ch);
extern void atrac3p_vme_copy_subband_cfg(s32 src_off, s32 dst_off, s32 len);
extern void atrac3p_vme_dequant_scale(s32 *qu_shifts, const s32 *wordlens,
                                      const s32 *sf_indices, s32 num_qus, s32 ch);
extern void atrac3p_vme_normalize_qu(s32 *qu_shifts, s32 spec_off, s32 num_qus);

#define VME_REG32(addr) (*(volatile u32 *)(addr))
#define VME_S32(addr)   (*(volatile s32 *)(addr))

/* Forward declarations */
void atrac3p_get_bits(s32 nbits, const u8 *buf, u32 *bit_pos, u32 *out);
s32  atrac3p_vme_vlc_decode_qu(const u32 *vlc_desc, u32 vme_dst, s32 count,
                               u32 src_addr, u32 *bit_pos);
s32  atrac3p_vlc_read_sym(const u32 *vlc_tbl, const u8 *buf, u32 *bit_pos);
s32  atrac3p_decode_wl_dispatch(u8 *ch_ctx, const u8 *buf, u32 *bit_pos);
s32  atrac3p_wl_read_tail_hdr(u8 *ch_ctx, const u8 *buf, u32 *bit_pos);
s32  atrac3p_wl_fill_tail(u8 *ch_ctx, const u8 *buf, u32 *bit_pos);
void atrac3p_wl_apply_delta(u8 *ch_ctx);
void atrac3p_wl_count_active_qus(u8 **chs, s32 num_ch);
void atrac3p_vme_load_tables(void);
void atrac3p_reconstruct_spectrum(u8 **chs, s32 **shifts_arr, s32 num_ch);
void atrac3p_calc_noise_seeds(u8 **chs, s32 num_ch, u16 *seeds_out);
void atrac3p_apply_band_noise(u8 **chs, s32 *qu_shifts, s16 seed, s32 ch_idx, s32 band);
s32  atrac3p_max_gain_shift(const s32 *prev_gain, const s32 *cur_gain);
void atrac3p_vme_band_rshift_cfg(s32 shift, s32 len_m1, s32 dst_off);
void atrac3p_vme_noise_fill_cfg(s32 seed_off, s32 len_q, s32 shift);
void atrac3p_vme_noise_add_cfg(s32 dst_off, s32 len_q, s32 stride);

/* @target 0x88340294 0x9c atrac3p_parse_noise_info */
s32 atrac3p_parse_noise_info(u8 **chs, const u8 *buf, u32 *bit_pos)
{
    u8 *cu = *(u8 **)(chs[0] + 0x208);
    atrac3p_get_bits(1, buf, bit_pos, (u32 *)(cu + 0x94));
    if (*(s32 *)(cu + 0x94) != 0) {
        atrac3p_get_bits(4, buf, bit_pos, (u32 *)(cu + 0x98));
        atrac3p_get_bits(4, buf, bit_pos, (u32 *)(cu + 0x9c));
    }
    return 1;
}

/* @target 0x88340330 0xe4 atrac3p_parse_band_flags */
void atrac3p_parse_band_flags(s32 *flags_struct, const u8 *buf, u32 *bit_pos, s32 num_bands)
{
    s32 i;
    atrac3p_get_bits(1, buf, bit_pos, (u32 *)&flags_struct[0]);
    if (flags_struct[0] == 0) {
        for (i = 0; i < num_bands; i++)
            flags_struct[2 + i] = 0;
    } else {
        atrac3p_get_bits(1, buf, bit_pos, (u32 *)&flags_struct[1]);
        if (flags_struct[1] == 0) {
            for (i = 0; i < num_bands; i++)
                flags_struct[2 + i] = 1;
        } else {
            for (i = 0; i < num_bands; i++)
                atrac3p_get_bits(1, buf, bit_pos, (u32 *)&flags_struct[2 + i]);
        }
    }
}

/* @target 0x88340414 0x308 atrac3p_decode_spectrum */
s32 atrac3p_decode_spectrum(u8 **chs, void *bitbuf, u32 *bit_pos, s32 num_ch)
{
    const u8  *qu_sizes    = (const u8  *)0x8839db84;
    const u16 *qu_offs     = (const u16 *)0x8839dba4;
    const u8  *noise_bands = (const u8  *)0x88376883;
    u8 *cu = *(u8 **)(chs[0] + 0x208);
    s32 ch;

    vme_set_ctrl_1c(0xe);
    vme_cmd_21(0, 0x400);
    jpeg_csc_helper_209b4();
    vme_clear_ctrl_1c();
    me_dcache_writeback_range(bitbuf, 0x1000);

    for (ch = 0; ch < num_ch; ch++) {
        u8 *ch_ctx = chs[ch];
        s32 i, num_qus;
        u32 *rng = (u32 *)(ch_ctx + 0x2f4);

        *(u32 *)(ch_ctx + 0x2f0) = (u32)(0x44000000 + (1 - ch) * 0x800);
        for (i = 0; i < 5; i++)
            rng[i] = 0xf;

        num_qus = *(s32 *)(cu + 0xac);
        for (i = 0; i < num_qus; i++) {
            s32 wl = *(s32 *)(ch_ctx + 0x100 + i * 4);
            u8  qlen = qu_sizes[i];
            u16 qoff = qu_offs[i];

            if (wl < 1) {
                vme_set_ctrl_1c(0xe);
                vme_cmd_21((1 - ch) * 0x200 + (s32)(qoff >> 2), (s32)(qlen >> 2));
                jpeg_csc_helper_209b4();
                vme_clear_ctrl_1c();
            } else {
                u32 tbl_sel = *(u32 *)(ch_ctx + 0x80 + i * 4);
                s32 grp = *(s32 *)(ch_ctx + 0x22c);
                const u32 *vlc_desc;
                if (*(s32 *)(cu + 0x90) == 0)
                    tbl_sel = *(const u8 *)(0x88375f88 + grp * 0x1c + wl * 4 + tbl_sel);
                vlc_desc = (const u32 *)(0x88375fb0 + grp * 0x460 + tbl_sel * 0x8c + wl * 20);
                atrac3p_vme_vlc_decode_qu(vlc_desc,
                                          *(u32 *)(ch_ctx + 0x2f0) + (qoff & 0xfffcU),
                                          (s32)qlen, (u32)bitbuf, bit_pos);
            }
        }

        if (num_qus > 2) {
            u8 nb = noise_bands[*(s32 *)(cu + 0xb8)];
            if (nb != 0xff) {
                for (i = 0; i < (s32)nb + 1; i++)
                    atrac3p_get_bits(4, (const u8 *)bitbuf, bit_pos, (u32 *)(ch_ctx + 0x2f4 + i * 4));
            }
        }
    }

    if (num_ch == 2) {
        atrac3p_parse_band_flags((s32 *)(cu + 0x48), (const u8 *)bitbuf, bit_pos, *(s32 *)(cu + 0xb8));
        atrac3p_parse_band_flags((s32 *)cu,          (const u8 *)bitbuf, bit_pos, *(s32 *)(cu + 0xb8));
    }
    return 1;
}

/* @target 0x8834071c 0x84 atrac3p_parse_window_shapes */
s32 atrac3p_parse_window_shapes(u8 **chs, const u8 *buf, u32 *bit_pos, s32 num_ch)
{
    u8 *cu = *(u8 **)(chs[0] + 0x208);
    s32 i;
    for (i = 0; i < num_ch; i++) {
        u8 *cur_gain = *(u8 **)(chs[i] + 0x20c);
        atrac3p_parse_band_flags((s32 *)(cur_gain + 0x400), buf, bit_pos, *(s32 *)(cu + 0xb4));
    }
    return 1;
}

/* @target 0x883407a0 0x124 atrac3p_vme_vlc_decode_qu */
s32 atrac3p_vme_vlc_decode_qu(const u32 *vlc_desc, u32 vme_dst, s32 count,
                              u32 src_addr, u32 *bit_pos)
{
    const u8 *b = (const u8 *)vlc_desc;
    if (count == 0)
        return 0;

    VME_REG32(0x44100008) = b[0x0e];
    VME_REG32(0x4410000c) = b[0x0d];
    VME_REG32(0x4410001c) = (src_addr & 0x0fffffffU) | 0x40000000U;
    VME_REG32(0x44100010) = b[0x11];
    VME_REG32(0x44100014) = b[0x0c];
    VME_REG32(0x44100018) = 0;
    VME_REG32(0x44100000) = ((s8)b[0x10] == 1) ? 0x000106c1U : 0x000105c1U;
    VME_REG32(0x44100020) = *bit_pos;
    VME_REG32(0x44100030) = ((((vme_dst & 0x1fffU) << 2) + ((vme_dst & 0x7fffU) >> 13) +
                              (vme_dst & 0xffff8000U)) & 0x0fffffffU) | 0x40000000U;
    VME_REG32(0x44100024) = (vlc_desc[1] & 0x0fffffffU) | 0x40000000U;
    VME_REG32(0x44100028) = (vlc_desc[0] & 0x0fffffffU) | 0x40000000U;
    VME_REG32(0x4410002c) = 0;
    VME_REG32(0x4410003c) = 0x2000;
    while ((VME_REG32(0x44100000) & 1U) != 0)
        ;
    VME_REG32(0x44100004) = (u32)count;
    *bit_pos = VME_REG32(0x44100020);
    return count;
}

/* @target 0x883408c4 0x68 atrac3p_vlc_read_sym */
s32 atrac3p_vlc_read_sym(const u32 *vlc_tbl, const u8 *buf, u32 *bit_pos)
{
    u32 max_bits = ((const u8 *)vlc_tbl)[12];
    const u8 *len_tbl = (const u8 *)vlc_tbl[0];
    const u8 *sym_tbl = (const u8 *)vlc_tbl[1];
    u32 code = 0;
    u8 sym;

    atrac3p_get_bits((s32)max_bits, buf, bit_pos, &code);
    sym = sym_tbl[code];
    *bit_pos -= (max_bits - (u32)len_tbl[sym]);
    return (s32)sym;
}

/* @target 0x8834092c 0x78 atrac3p_vlc_read_sym_alt */
s32 atrac3p_vlc_read_sym_alt(const u32 *vlc_tbl, const u8 *sym_tbl,
                             const u8 *buf, u32 *bit_pos)
{
    u32 max_bits = ((const u8 *)vlc_tbl)[12];
    const u8 *len_tbl = (const u8 *)vlc_tbl[0];
    u32 code = 0;
    u8 sym;

    atrac3p_get_bits((s32)max_bits, buf, bit_pos, &code);
    sym = sym_tbl[code];
    *bit_pos -= (max_bits - (u32)len_tbl[sym]);
    return (s32)sym;
}

/* @target 0x883409a4 0x174 atrac3p_decode_wordlens */
s32 atrac3p_decode_wordlens(u8 **chs, const u8 *buf, u32 *bit_pos, s32 num_ch)
{
    s32 ch, i;

    for (ch = 0; ch < num_ch; ch++) {
        u8 *ch_ctx = chs[ch];
        me_dcache_writeback_range(ch_ctx + 0x100, 0x80);
        vme_dma_2d_c(ch_ctx + 0x100, 0x9c00, 0x20, 1, 0, 0, 0, 0xffff);
        jpeg_csc_helper_209b4();
        me_dcache_invalidate_range(ch_ctx + 0x100, 0x80);

        atrac3p_get_bits(2, buf, bit_pos, (u32 *)(ch_ctx + 0x308));
        if (atrac3p_decode_wl_dispatch(ch_ctx, buf, bit_pos) == 0)
            return 0;
    }

    atrac3p_wl_count_active_qus(chs, num_ch);
    for (ch = 0; ch < num_ch; ch++) {
        u32 *wl = (u32 *)(chs[ch] + 0x100);
        for (i = 0; i < 32; i++) {
            if (wl[i] > 7U) {
                *(u32 *)(*(u8 **)(chs[0] + 0x224) + 8) = 0x10b;
                return 0;
            }
        }
    }
    return 1;
}

/* @target 0x88340b18 0x88 atrac3p_decode_wl_dispatch */
s32 atrac3p_decode_wl_dispatch(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    typedef s32 (*wl_fn_t)(u8 *, const u8 *, u32 *);
    const wl_fn_t *tbl = (const wl_fn_t *)0x88373548;
    u32 idx = ((*(u32 *)(ch_ctx + 0x200) & 1U) << 2) | (*(u32 *)(ch_ctx + 0x308) & 3U);
    return tbl[idx](ch_ctx, buf, bit_pos);
}

/* @target 0x88340ba0 0x8c atrac3p_wl_mode0_raw */
s32 atrac3p_wl_mode0_raw(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    s32 n = *(s32 *)(*(u8 **)(ch_ctx + 0x208) + 0xb0);
    s32 i;
    for (i = 0; i < n; i++)
        atrac3p_get_bits(3, buf, bit_pos, (u32 *)(ch_ctx + 0x100 + i * 4));
    return 1;
}

/* @target 0x88340c2c 0x200 atrac3p_wl_mode1_ch0 */
s32 atrac3p_wl_mode1_ch0(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    s32 n, split, bits, base, i;

    atrac3p_get_bits(2, buf, bit_pos, (u32 *)(ch_ctx + 0x318));
    atrac3p_get_bits(2, buf, bit_pos, (u32 *)(ch_ctx + 0x320));
    if (atrac3p_wl_read_tail_hdr(ch_ctx, buf, bit_pos) == 0)
        return 0;

    n = *(s32 *)(ch_ctx + 0x324);
    if (n > 0) {
        atrac3p_get_bits(5, buf, bit_pos, (u32 *)(ch_ctx + 0x30c));
        split = *(s32 *)(ch_ctx + 0x30c);
        if (split < 0 || split > n) {
            *(u32 *)(*(u8 **)(ch_ctx + 0x224) + 8) = 0x10d;
            return 0;
        }
        atrac3p_get_bits(2, buf, bit_pos, (u32 *)(ch_ctx + 0x310));
        atrac3p_get_bits(3, buf, bit_pos, (u32 *)(ch_ctx + 0x314));
        for (i = 0; i < split; i++)
            atrac3p_get_bits(3, buf, bit_pos, (u32 *)(ch_ctx + 0x100 + i * 4));

        bits = *(s32 *)(ch_ctx + 0x310);
        base = *(s32 *)(ch_ctx + 0x314);
        if (bits < 1) {
            for (i = split; i < n; i++)
                *(s32 *)(ch_ctx + 0x100 + i * 4) = base;
        } else {
            for (i = split; i < n; i++) {
                u32 v = 0;
                atrac3p_get_bits(bits, buf, bit_pos, &v);
                *(s32 *)(ch_ctx + 0x100 + i * 4) = (s32)v + base;
            }
        }
    }

    if (atrac3p_wl_fill_tail(ch_ctx, buf, bit_pos) == 0)
        return 0;
    if (*(s32 *)(ch_ctx + 0x318) != 0)
        atrac3p_wl_apply_delta(ch_ctx);
    return 1;
}

/* @target 0x883412f8 0x150 atrac3p_wl_mode2_ch1 */
s32 atrac3p_wl_mode2_ch1(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    const u32 *huff_base = (const u32 *)0x8839d2ac;
    s32 n, i;

    atrac3p_get_bits(2, buf, bit_pos, (u32 *)(ch_ctx + 0x320));
    if (atrac3p_wl_read_tail_hdr(ch_ctx, buf, bit_pos) == 0)
        return 0;

    n = *(s32 *)(ch_ctx + 0x324);
    if (n > 0) {
        u8 *ref_ch = *(u8 **)(ch_ctx + 0x21c);
        s32 tbl_id, d;
        atrac3p_get_bits(2, buf, bit_pos, (u32 *)(ch_ctx + 0x31c));
        tbl_id = *(s32 *)(ch_ctx + 0x31c);
        d = atrac3p_vlc_read_sym(huff_base + tbl_id * 5, buf, bit_pos);
        *(u32 *)(ch_ctx + 0x100) = (u32)(*(s32 *)(ref_ch + 0x100) + d) & 7U;
        for (i = 1; i < n; i++) {
            s32 prev_diff;
            d = atrac3p_vlc_read_sym(huff_base + tbl_id * 5, buf, bit_pos);
            prev_diff = (*(s32 *)(ch_ctx + 0xfc + i * 4) - *(s32 *)(ref_ch + 0xfc + i * 4)) & 7;
            *(u32 *)(ch_ctx + 0x100 + i * 4) =
                (u32)(*(s32 *)(ref_ch + 0x100 + i * 4) + ((d + prev_diff) & 7)) & 7U;
        }
    }
    return atrac3p_wl_fill_tail(ch_ctx, buf, bit_pos) != 0;
}

/* @target 0x88341448 0xcc atrac3p_wl_read_tail_hdr */
s32 atrac3p_wl_read_tail_hdr(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    u8 *cu = *(u8 **)(ch_ctx + 0x208);
    s32 mode = *(s32 *)(ch_ctx + 0x320);

    if (mode == 0) {
        *(s32 *)(ch_ctx + 0x324) = *(s32 *)(cu + 0xb0);
    } else {
        atrac3p_get_bits(5, buf, bit_pos, (u32 *)(ch_ctx + 0x324));
        if (*(s32 *)(ch_ctx + 0x324) > *(s32 *)(cu + 0xb0)) {
            *(u32 *)(*(u8 **)(ch_ctx + 0x224) + 8) = 0x10f;
            return 0;
        }
        if (mode == 3) {
            u32 cnt = 0;
            atrac3p_get_bits(2, buf, bit_pos, &cnt);
            *(s32 *)(ch_ctx + 0x328) = (s32)cnt + ((*(s32 *)(ch_ctx + 0x200) == 0) ? 1 : 3);
        }
    }
    return 1;
}

/* @target 0x88341514 0x228 atrac3p_wl_fill_tail */
s32 atrac3p_wl_fill_tail(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    u8 *cu = *(u8 **)(ch_ctx + 0x208);
    s32 total = *(s32 *)(cu + 0xb0);
    s32 mode  = *(s32 *)(ch_ctx + 0x320);
    s32 start = *(s32 *)(ch_ctx + 0x324);
    s32 i, mid;

    if (mode == 1) {
        for (i = start; i < total; i++)
            *(s32 *)(ch_ctx + 0x100 + i * 4) = 0;
        return 1;
    }
    if (mode == 2) {
        if (*(s32 *)(ch_ctx + 0x200) == 0) {
            for (i = start; i < total; i++)
                *(s32 *)(ch_ctx + 0x100 + i * 4) = 1;
        } else {
            for (i = start; i < total; i++)
                atrac3p_get_bits(1, buf, bit_pos, (u32 *)(ch_ctx + 0x100 + i * 4));
        }
        return 1;
    }
    if (mode != 3)
        return 1;

    if (*(s32 *)(ch_ctx + 0x200) == 0) {
        mid = total - *(s32 *)(ch_ctx + 0x328);
        if (mid < start || mid >= total) {
            *(u32 *)(*(u8 **)(ch_ctx + 0x224) + 8) = 0x10c;
            return 0;
        }
    } else {
        mid = start + *(s32 *)(ch_ctx + 0x328);
        if (mid <= start || mid > total) {
            *(u32 *)(*(u8 **)(ch_ctx + 0x224) + 8) = 0x10e;
            return 0;
        }
    }

    for (i = start; i < mid; i++)
        *(s32 *)(ch_ctx + 0x100 + i * 4) = 1;
    for (i = mid; i < total; i++)
        *(s32 *)(ch_ctx + 0x100 + i * 4) = 0;
    return 1;
}

/* @target 0x8834173c 0xcc atrac3p_wl_apply_weights */
void atrac3p_wl_apply_weights(u8 *ch_ctx)
{
    const u8 *qu_to_grp = (const u8 *)0x883a0af8;
    const s8 *weight_tbl = (const s8 *)0x8839d367;
    s32 n = *(s32 *)(ch_ctx + 0x324);
    s32 w[12];
    s32 i, n_grp, mode;

    w[0] = *(s32 *)(ch_ctx + 0x330);
    if (n <= 0)
        return;

    n_grp = (s32)qu_to_grp[n - 1] + 1;
    mode = *(s32 *)(ch_ctx + 0x32c);
    for (i = 1; i < n_grp; i++)
        w[i] = w[0] - (s32)weight_tbl[w[0] * 0x90 + mode * 9 + i];

    for (i = 0; i < n; i++)
        *(s32 *)(ch_ctx + 0x100 + i * 4) = w[qu_to_grp[i]];
}

/* @target 0x88341808 0x64 atrac3p_wl_apply_delta */
void atrac3p_wl_apply_delta(u8 *ch_ctx)
{
    const s8 *delta_tbl = (const s8 *)0x8839d7c8;
    s32 n = *(s32 *)(*(u8 **)(ch_ctx + 0x208) + 0xb0);
    s32 ch_id = *(s32 *)(ch_ctx + 0x200);
    s32 mode  = *(s32 *)(ch_ctx + 0x318);
    s32 i;

    for (i = 0; i < n; i++)
        *(s32 *)(ch_ctx + 0x100 + i * 4) += (s32)delta_tbl[(mode + ch_id * 3) * 0x20 + i];
}

/* @target 0x8834186c 0xa8 atrac3p_wl_count_active_qus */
void atrac3p_wl_count_active_qus(u8 **chs, s32 num_ch)
{
    const u8 *qu_to_band = (const u8 *)0x8839dbe8;
    u8 *ch0 = chs[0];
    u8 *cu  = *(u8 **)(ch0 + 0x208);
    s32 n   = *(s32 *)(cu + 0xb0);
    s32 i;

    if (num_ch == 2) {
        u8 *ch1 = chs[1];
        for (i = n - 1; i >= 0; i--) {
            if (*(s32 *)(ch0 + 0x100 + i * 4) != 0 || *(s32 *)(ch1 + 0x100 + i * 4) != 0)
                break;
            n--;
        }
    } else {
        for (i = n - 1; i >= 0; i--) {
            if (*(s32 *)(ch0 + 0x100 + i * 4) != 0)
                break;
            n--;
        }
    }
    *(s32 *)(cu + 0xac) = n;
    *(u32 *)(cu + 0xb8) = (u32)qu_to_band[n] + 1U;
}

/* @target 0x88341914 0x68 atrac3p_get_bits */
void atrac3p_get_bits(s32 nbits, const u8 *buf, u32 *bit_pos, u32 *out)
{
    u32 pos = *bit_pos;
    if ((s32)pos < 0x8000) {
        const u8 *p = buf + ((s32)pos >> 3);
        u32 v = ((u32)p[0] << 16) | ((u32)p[1] << 8) | (u32)p[2];
        *out = ((v << (pos & 7U)) & 0xffffffU) >> ((24U - (u32)nbits) & 31U);
    } else {
        *out = 0;
    }
    *bit_pos = pos + (u32)nbits;
}

/* @target 0x8834197c 0x124 atrac3p_build_qu_mask */
void atrac3p_build_qu_mask(u8 *ch_ctx, s32 *mask_out)
{
    u8 *cu = *(u8 **)(ch_ctx + 0x208);
    s32 num_qus = *(s32 *)(cu + 0xac);
    s32 i;

    if (num_qus != 0) {
        me_dcache_writeback_range(mask_out, 0x80);
        vme_dma_2d_c(mask_out, 0x9c00, 0x20, 1, 0, 0, 0, 0xffff);
        jpeg_csc_helper_209b4();
        me_dcache_invalidate_range(mask_out, 0x80);
        num_qus = *(s32 *)(cu + 0xac);
    }

    if (*(s32 *)(ch_ctx + 0x200) == 0) {
        for (i = 0; i < num_qus; i++) {
            if (*(s32 *)(ch_ctx + 0x100 + i * 4) > 0)
                mask_out[i] = 1;
        }
    } else {
        u8 *ref_ch = *(u8 **)(ch_ctx + 0x21c);
        for (i = 0; i < num_qus; i++) {
            if (*(s32 *)(ch_ctx + 0x100 + i * 4) > 0)
                mask_out[i] = 1;
            else if (*(s32 *)(ref_ch + 0x100 + i * 4) > 0)
                mask_out[i] = 2;
        }
    }
}

/* @target 0x88341aa0 0x40 atrac3p_vme_reset_and_load_tables */
void atrac3p_vme_reset_and_load_tables(void)
{
    vme_set_ctrl_1c(0xe);
    vme_cmd_21(0, 0x800);
    jpeg_csc_helper_209b4();
    vme_clear_ctrl_1c();
    atrac3p_vme_load_tables();
}

/* @target 0x88341ae0 0xa8 atrac3p_vme_load_tables */
void atrac3p_vme_load_tables(void)
{
    vme_set_ctrl_1c(0xe0);
    vme_cmd_21(0x8000, 0x800);
    jpeg_csc_helper_209b4();
    vme_clear_ctrl_1c();
    vme_dma_load_a((const void *)0x883a0b28, 0x83f8, 0x408);
    jpeg_csc_helper_209b4();
    vme_dma_load_a((const void *)0x883a1b48, 0x8bf8, 0x408);
    jpeg_csc_helper_209b4();
    vme_dma_load_a((const void *)0x883a2b68, 0x9440, 0x3c0);
    jpeg_csc_helper_209b4();
    vme_dma_load_a((const void *)0x883a3a68, 0x9c00, 0x400);
    jpeg_csc_helper_209b4();
}

/* @target 0x88341b88 0x130 atrac3p_init_channel_unit */
void atrac3p_init_channel_unit(u32 *cu_pair, s32 num_ch, u32 work_addr)
{
    u32 cu_meta = work_addr + 0x40;
    u32 gha_a   = work_addr + 0x200;
    u32 gha_b   = work_addr + 0x600;
    u32 *ch_ptrs;
    s32 i, j;

    cu_pair[0] = work_addr;
    cu_pair[1] = work_addr + 0x20;
    atrac3p_init_synth_bufs((u32 *)(work_addr + 0x20), num_ch, work_addr + 0x1c80);
    *(s32 *)(work_addr + 0xe8) = num_ch;

    ch_ptrs = (u32 *)cu_pair[0];
    for (i = 0; i < num_ch; i++) {
        u32 base = work_addr + (u32)i * 0x3880;
        u32 ch0;
        ch_ptrs[i] = base + 0xa00;
        ch0 = ch_ptrs[0];
        *(s32 *)(base + 0xc00) = i;
        *(u32 *)(base + 0xc0c) = base + 0xe00;
        *(u32 *)(base + 0xc10) = base + 0x1280;
        *(u32 *)(base + 0xc18) = base + 0x1700;
        *(u32 *)(base + 0xc14) = base + 0x19c0;
        *(u32 *)(base + 0xc1c) = ch0;
        *(u32 *)(base + 0xc28) = base + 0x3cc0;
        *(u32 *)(base + 0xc08) = cu_meta;
        *(u32 *)(base + 0x1980) = gha_a;
        *(u32 *)(base + 0x1c40) = gha_b;
        *(u32 *)(base + 0xc24) = (u32)cu_pair;
    }

    for (i = 0; i < num_ch; i++) {
        u8 *ch_ctx = (u8 *)ch_ptrs[i];
        u32 *src = *(u32 **)(ch_ctx + 0x20c);
        u32 *dst = *(u32 **)(ch_ctx + 0x210);
        for (j = 0; j < 0x120; j++)
            dst[j] = src[j];
    }
}

/* @target 0x88341cb8 0x124 atrac3p_decode_and_synth_unit */
s32 atrac3p_decode_and_synth_unit(void *pcm_out, s32 out_ch, s32 sample_bytes,
                                  s32 block_samples, u32 **cu_pair)
{
    u8 **chs = (u8 **)cu_pair[0];
    u8 *cu   = *(u8 **)(chs[0] + 0x208);
    s32 num_ch    = *(s32 *)(cu + 0xa8);
    s32 num_bands = *(s32 *)(cu + 0xb4);
    s32 shifts_buf[32];
    s32 *shifts_ptrs[4];
    s32 i;

    for (i = 0; i < num_ch; i++)
        shifts_ptrs[i] = shifts_buf + i * 16;

    atrac3p_reconstruct_spectrum(chs, shifts_ptrs, num_ch);
    atrac3p_synth_channel_unit(shifts_ptrs, pcm_out, out_ch, sample_bytes,
                               block_samples, cu_pair, num_bands, num_ch);

    for (i = 0; i < num_ch; i++) {
        u8 *ch_ctx = chs[i];
        u32 tmp_gain = *(u32 *)(ch_ctx + 0x210);
        u32 tmp_gha  = *(u32 *)(ch_ctx + 0x218);
        *(u32 *)(ch_ctx + 0x210) = *(u32 *)(ch_ctx + 0x20c);
        *(u32 *)(ch_ctx + 0x218) = *(u32 *)(ch_ctx + 0x214);
        *(u32 *)(ch_ctx + 0x20c) = tmp_gain;
        *(u32 *)(ch_ctx + 0x214) = tmp_gha;
    }
    return 1;
}

/* @target 0x88341ddc 0x6b4 atrac3p_reconstruct_spectrum */
void atrac3p_reconstruct_spectrum(u8 **chs, s32 **shifts_arr, s32 num_ch)
{
    const u8  *qu_sizes   = (const u8  *)0x8839db84;
    const u16 *qu_offs    = (const u16 *)0x8839dba4;
    const u8  *band_qu_st = (const u8  *)0x8839dc0c;
    u8 *cu = *(u8 **)(chs[0] + 0x208);
    s32 qu_shifts[64];
    u16 noise_seeds[16];
    s32 ch, i, b, num_qus, num_bands;

    atrac3p_calc_noise_seeds(chs, num_ch, noise_seeds);
    for (i = 0; i < 64; i++)
        qu_shifts[i] = 0x17;

    if (num_ch == 2) {
        u8 *ch1 = chs[1];
        u8 *ch0 = *(u8 **)(ch1 + 0x21c);
        me_vme_bus_enable();
        vme_load_microcode((const void *)0x883a4a68);
        jpeg_csc_helper_209b4();
        num_qus = *(s32 *)(cu + 0xb0);
        for (i = 0; i < num_qus; i++) {
            if (*(s32 *)(ch1 + 0x100 + i * 4) == 0 &&
                *(s32 *)(ch0 + 0x100 + i * 4) > 0 &&
                *(s32 *)(ch1 + 0x80  + i * 4) == 0) {
                atrac3p_vme_copy_subband_cfg((s32)(qu_offs[i] >> 2) + 0x200,
                                             (s32)(qu_offs[i] >> 2),
                                             (s32)qu_sizes[i]);
                vme_cmd_18_sync();
                jpeg_csc_helper_209d0();
                vme_cmd_08();
                *(s32 *)(ch1 + 0x100 + i * 4) = *(s32 *)(ch0 + 0x100 + i * 4);
            }
        }
        me_vme_bus_disable();
    }

    for (ch = 0; ch < num_ch; ch++) {
        u8  *ch_ctx = chs[ch];
        s32 *band_shifts = shifts_arr[ch];
        s32 *ch_qsh = qu_shifts + ch * 32;
        s32 spec_off = (1 - ch) * 0x200;
        s32 lim;

        me_vme_bus_enable();
        atrac3p_vme_dequant_scale(ch_qsh, (const s32 *)(ch_ctx + 0x100),
                                  (const s32 *)(ch_ctx + 0x180),
                                  *(s32 *)(cu + 0xb0), ch);
        atrac3p_vme_normalize_qu(ch_qsh, spec_off, *(s32 *)(cu + 0xb0));
        vme_load_microcode((const void *)0x883a871c);
        jpeg_csc_helper_209b4();
        vme_cmd_08();
        vme_load_microcode((const void *)0x883a88c0);
        jpeg_csc_helper_209b4();
        vme_cmd_08();
        me_vme_bus_disable();

        num_bands = *(s32 *)(cu + 0xb4);
        for (b = 0; b < num_bands; b++)
            atrac3p_apply_band_noise(chs, ch_qsh, (s16)noise_seeds[b], ch, b);

        me_vme_bus_enable();
        vme_load_microcode((const void *)0x883a8a64);
        jpeg_csc_helper_209b4();
        me_vme_bus_disable();
        VME_REG32(0x44024000) = 1;

        num_bands = *(s32 *)(cu + 0xb4);
        lim = (num_bands < 7) ? num_bands : 6;
        for (b = 0; b < lim; b++) {
            u32 q0 = band_qu_st[b];
            u32 q1 = band_qu_st[b + 1];
            s32 min_sh = ch_qsh[q0];
            u32 q;
            for (q = q0 + 1; q < q1; q++) {
                if (ch_qsh[q] < min_sh)
                    min_sh = ch_qsh[q];
            }
            band_shifts[b] = min_sh;

            me_vme_bus_enable();
            for (q = q0; q < q1; q++) {
                s32 diff = ch_qsh[q] - min_sh;
                if (diff > 0) {
                    atrac3p_vme_band_rshift_cfg(diff, (s32)(qu_sizes[q] >> 2) - 1,
                                                (s32)(qu_offs[q] >> 2) + spec_off);
                    vme_cmd_18_sync();
                    jpeg_csc_helper_209d0();
                    vme_cmd_08();
                }
            }
            me_vme_bus_disable();
        }
        for (b = 6; b < num_bands; b++)
            band_shifts[b] = ch_qsh[band_qu_st[b]];
    }

    if (num_ch == 2) {
        me_vme_bus_enable();
        vme_load_microcode((const void *)0x883a4a68);
        jpeg_csc_helper_209b4();
        vme_cmd_08();
        vme_cmd_03_start();
        num_bands = *(s32 *)(cu + 0xb4);
        for (b = 0; b < num_bands; b++) {
            if (*(s32 *)(cu + 0x50 + b * 4) == 1) {
                s32 boff = b * 0x20;
                s32 tmp;
                atrac3p_vme_copy_subband_cfg(boff + 0x200, 0x400, 0x80);
                vme_cmd_18_sync();
                atrac3p_vme_copy_subband_cfg(boff, boff + 0x200, 0x80);
                jpeg_csc_helper_209d0();
                vme_cmd_18_sync();
                atrac3p_vme_copy_subband_cfg(0x400, boff, 0x80);
                jpeg_csc_helper_209d0();
                vme_cmd_18_sync();
                jpeg_csc_helper_209d0();
                vme_cmd_08();
                tmp = shifts_arr[0][b];
                shifts_arr[0][b] = shifts_arr[1][b];
                shifts_arr[1][b] = tmp;
            }
            if (*(s32 *)(cu + 8 + b * 4) == 1) {
                s32 base = b * 0x80;
                for (i = 0; i < 32; i++) {
                    s32 off = base + i * 4;
                    VME_S32(0x44000000 + off) = -VME_S32(0x44000000 + off);
                    VME_S32(0x44002000 + off) = -VME_S32(0x44002000 + off);
                    VME_S32(0x44004000 + off) = -VME_S32(0x44004000 + off);
                    VME_S32(0x44006000 + off) = -VME_S32(0x44006000 + off);
                }
            }
        }
        me_vme_bus_disable();
    }

    if (*(s32 *)(cu + 0xc0) == 1) {
        vme_set_ctrl_1c(0xe);
        vme_cmd_21(0, 0x400);
        jpeg_csc_helper_209b4();
        vme_clear_ctrl_1c();
    }
}

/* @target 0x88342490 0x9c atrac3p_calc_noise_seeds */
void atrac3p_calc_noise_seeds(u8 **chs, s32 num_ch, u16 *seeds_out)
{
    u16 sum = 0;
    s32 ch, i, num_bands;

    for (ch = 0; ch < num_ch; ch++) {
        s32 num_qus = *(s32 *)(*(u8 **)(chs[ch] + 0x208) + 0xac);
        const s16 *sf = (const s16 *)(chs[ch] + 0x180);
        for (i = 0; i < num_qus; i++)
            sum = (u16)(sum + (u16)sf[i * 2]);
    }

    num_bands = *(s32 *)(*(u8 **)(chs[0] + 0x208) + 0xb4);
    for (i = 0; i < num_bands; i++) {
        u16 seed = sum & 0x3fcU;
        seeds_out[i] = seed;
        sum = (u16)(seed + 0x80U);
    }
}

/* @target 0x8834252c 0x35c atrac3p_apply_band_noise */
void atrac3p_apply_band_noise(u8 **chs, s32 *qu_shifts, s16 seed, s32 ch_idx, s32 band)
{
    const u8  *band_to_rng = (const u8  *)0x88376884;
    const u8  *rng_gain    = (const u8  *)0x8839dca0;
    const u8  *band_qu_end = (const u8  *)0x8839dc0d;
    const u8  *band_qu_beg = (const u8  *)0x8839dcb0;
    const s16 *qu_offs     = (const s16 *)0x8839dba4;
    const u8  *sf_mod_tbl  = (const u8  *)0x883a0064;
    const s32 *sf_mant_tbl = (const s32 *)0x883a00a0;
    const s16 *sf_exp_tbl  = (const s16 *)0x8839ffe4;
    const u8  *wl_exp_tbl  = (const u8  *)0x8839ffdb;
    u8 *ch0 = chs[0];
    u8 *ch_cur = chs[ch_idx];
    u8 *cu = *(u8 **)(ch0 + 0x208);
    u8 *src_ch;
    u32 gain;
    s32 gshift, q, q_end;

    if (*(s32 *)(cu + 0xa8) == 2 && *(s32 *)(cu + 0x50 + band * 4) != 0)
        src_ch = chs[1 - ch_idx];
    else
        src_ch = ch_cur;

    gain = rng_gain[*(s32 *)(src_ch + 0x2f4 + (u32)band_to_rng[band] * 4)];
    if (gain == 0)
        return;

    VME_REG32(0x44020000) = 1;
    VME_REG32(0x44020004) = 4;
    gshift = atrac3p_max_gain_shift((const s32 *)(*(u8 **)(src_ch + 0x210) + band * 0x40),
                                    (const s32 *)(*(u8 **)(src_ch + 0x20c) + band * 0x40));
    q_end = (s32)band_qu_end[band];
    me_vme_bus_enable();

    for (q = (s32)band_qu_beg[band]; q < q_end; q++) {
        s32 wl = *(const s16 *)(ch_cur + 0x100 + q * 4);
        if (wl > 0) {
            s32 sf = *(const s16 *)(ch_cur + 0x180 + q * 4);
            s64 prod = (s64)(s32)gain * (s64)sf_mant_tbl[(u32)sf_mod_tbl[sf] * 7 + wl];
            s32 qsh, diff;
            VME_S32(0x44001000) = atrac3_fn_38734((s32)prod, (s32)((u64)prod >> 32), 0x11);
            qsh = qu_shifts[q];
            diff = (qsh - (gshift + (s32)sf_exp_tbl[sf] + (s32)wl_exp_tbl[wl] - 11 + wl)) - 16;
            if (diff < 0) {
                s32 q0 = qu_offs[q];
                s32 qlen = (qu_offs[q + 1] - q0) >> 2;
                s32 dst_off;
                qu_shifts[q] = qsh - 2;
                atrac3p_vme_noise_fill_cfg(((s32)seed / 4) + 0x440, qlen, -diff);
                vme_cmd_18_sync();
                dst_off = (1 - ch_idx) * 0x200 + (q0 / 4);
                atrac3p_vme_noise_add_cfg(dst_off, qlen, 0x401 - dst_off);
                jpeg_csc_helper_209d0();
                vme_cmd_18_sync();
                jpeg_csc_helper_209d0();
            }
        }
    }
    me_vme_bus_disable();
}

/* @target 0x88342888 0xcc atrac3p_max_gain_shift */
s32 atrac3p_max_gain_shift(const s32 *prev_gain, const s32 *cur_gain)
{
    const s16 *gain_exp = (const s16 *)0x8839dc40;
    s32 n_cur  = cur_gain[0];
    s32 n_prev = prev_gain[0];
    s16 base   = (n_cur > 0) ? (s16)(-gain_exp[cur_gain[8]]) : 0;
    s16 best   = 0;
    s32 i;

    for (i = 0; i < n_prev; i++) {
        s16 v = (s16)(base - gain_exp[prev_gain[8 + i]]);
        if (best < v) best = v;
    }
    for (i = 0; i < n_cur; i++) {
        s16 v = (s16)(-gain_exp[cur_gain[8 + i]]);
        if (best < v) best = v;
    }
    return (s32)(s8)best;
}

/* @target 0x88342954 0x70 atrac3p_vme_band_rshift_cfg */
void atrac3p_vme_band_rshift_cfg(s32 shift, s32 len_m1, s32 dst_off)
{
    u32 cnt = (u32)(len_m1 + 0x10000);
    VME_REG32(0x440f80a0) = cnt;
    VME_REG32(0x440f8000) = (u32)(shift + 0x22200c40);
    VME_REG32(0x440f8004) = (u32)(shift + 0x22a00c40);
    VME_REG32(0x440f8008) = (u32)(shift + 0x23200c40);
    VME_REG32(0x440f800c) = (u32)(shift + 0x23a00c40);
    VME_REG32(0x440f80ac) = (u32)(dst_off + 0x20000);
    VME_REG32(0x440f80b8) = cnt;
    VME_REG32(0x440f80c4) = (u32)(dst_off + 0x20000);
    VME_REG32(0x440f8118) = cnt;
}

/* @target 0x883429c4 0x6c atrac3p_vme_noise_fill_cfg */
void atrac3p_vme_noise_fill_cfg(s32 seed_off, s32 len_q, s32 shift)
{
    u32 cnt = (u32)(len_q + 0xffff);
    VME_REG32(0x440f8088) = cnt;
    VME_REG32(0x440f8000) = (u32)(shift + 0x02200c40);
    VME_REG32(0x440f8004) = (u32)(shift + 0x12200c40);
    VME_REG32(0x440f8008) = (u32)(shift + 0x22200c40);
    VME_REG32(0x440f800c) = (u32)(shift + 0x32200c40);
    VME_REG32(0x440f8094) = (u32)(seed_off + 0x20000);
    VME_REG32(0x440f80a0) = cnt;
    VME_REG32(0x440f80b8) = cnt;
}

/* @target 0x88342a30 0x48 atrac3p_vme_noise_add_cfg */
void atrac3p_vme_noise_add_cfg(s32 dst_off, s32 len_q, s32 stride)
{
    u32 cnt = (u32)(0x00017fff + len_q);
    VME_REG32(0x440f808c) = cnt;
    VME_REG32(0x440f80a0) = (u32)(stride * 0x10001);
    VME_REG32(0x440f80a4) = cnt;
    VME_REG32(0x440f80ac) = (u32)(dst_off + 0x04020000);
    VME_REG32(0x440f80bc) = cnt;
    VME_REG32(0x440f80c4) = (u32)(dst_off + 0x20000);
}
