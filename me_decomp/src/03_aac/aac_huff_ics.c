#include "me_types.h"

extern void me_memset_fast(void *dst, s32 val, u32 len);
extern void me_dcache_writeback_range(void *addr, u32 size);
extern void me_vme_bus_enable(void);
extern void me_vme_bus_disable(void);
extern void vme_cmd_02(void);
extern void vme_cmd_03_start(void);
extern void vme_cmd_08(void);
extern void vme_cmd_18_sync(void);
extern void vme_cmd_21(u32 addr, u32 len);
extern void vme_dma_load_a(const void *src, u32 vme_addr, u32 len);
extern void jpeg_csc_helper_209b4(void);
extern void jpeg_csc_helper_209d0(void);
extern s32 jpeg_csc_dispatch_1f79c(s32 a, s32 b, s32 c, s32 d, s32 e);
extern s32 jpeg_csc_dispatch_1fcd8(s32 a, s32 b, s32 c);
extern void me_tail_helper_8be28(u32 env, s32 val);
extern u32 me_udivdi3(u32 n_lo, u32 n_hi, u32 d_lo, u32 d_hi);
extern u32 aac_fn_089e4(u32 win_type);
extern u32 aac_helper_089c0(u32 win_type, u32 chmap);
u8 aac_huff_decode_sf(u32 bs, u32 hcb_tbl);
extern void aac_vme_hw_0d580(s32 ch, u32 len, u32 start, u32 seed_ptr, s32 shift);
extern void aac_vme_hw_0d79c(s32 ch, u32 len, u32 start, s32 a3, s32 a4);
extern void aac_helper_0d85c(s32 ch, u32 len, u32 start, s32 shift);

/* External ROM tables for AAC Huffman, scalefactor, dequant, TNS, PNS */
extern const u32 g_aac_sr_table[];
extern const s32 g_aac_sf_pow2_frac[4];
extern const s8 g_aac_iq_shift_tbl[];
extern const s32 g_aac_iq_mant_tbl[];
extern const u8 g_aac_sf_huff_idx_tbl[];
extern const u8 g_aac_huff_sign_tbl_11[];
extern const s16 g_aac_huff_pair_tbl_11[];
extern const s32 g_aac_huff_quad_tbl_1_2[];
extern const s32 g_aac_huff_quad_tbl_3_4[];
extern const u8 g_aac_huff_sign_tbl_3_4[];
extern const s16 g_aac_huff_pair_tbl_5_6[];
extern const u8 g_aac_huff_sign_tbl_7_8[];
extern const s16 g_aac_huff_pair_tbl_9_10[];
extern const u8 g_aac_huff_sign_tbl_9_10[];
extern const u8 g_aac_huff_esc_bits_tbl[];
extern const u8 g_aac_huff_cb_max_tbl[];
extern const s32 g_aac_is_gain_tbl[];
extern const s32 g_aac_tns_coef_tbl[];
extern const u32 g_aac_pns_inv_n_tbl[];
extern const u8 g_aac_hcb_rom_base[];

/* Forward declarations within this file */
u32 aac_bs_get_bits_ics(u32 bs, u32 nbits);
u32 aac_bs_get_bits_sfb(u32 bs, u32 nbits);
u32 aac_bs_get_bits_huff(u32 bs, u32 nbits);
u32 aac_bs_peek16_huff(u32 bs);
u32 aac_bs_peek19_sf(u32 bs);
void aac_bs_skip_bits(u32 bs, s32 nbits);
void aac_parse_window_group_len(u32 bs, u32 info, s8 *group_end);
s32 aac_build_short_sfb_offsets(s32 *info, const u8 *group_end);
s32 aac_parse_section_data(u32 bs, u8 *sect_out, u32 *sect_bits, s32 total_sfb, s32 sfb_per_grp, u32 max_sfb);
s32 aac_parse_scalefactors(u32 ctx, s32 *info, const u8 *group_end, s32 nsect, const u8 *sect, s16 global_gain, s16 *sf_out);
s32 aac_decode_spectral_data(u32 ctx, s32 *info, s32 nsect, const u8 *sect, s32 ch);
s32 aac_huff_decode_section(u32 ctx, u32 bs, u32 cb_desc, s32 cb_idx, s32 *spec, s16 **sfb_ptr, s32 start_sfb, s32 end_sfb, s32 *coef_pos);
void aac_dequant_spectrum(u32 ctx, u32 info, s32 *spec_unused, s32 ch);
void aac_vme_upload_spectrum(u32 ctx, s32 ch);
void aac_init_sfb_info(u32 ctx, const u32 *sr_entry);

/* @target 0x8830a204 0x174 aac_parse_ics_info */
s32 aac_parse_ics_info(u32 ctx, u32 chmap, s32 ch_idx, s32 *ics_out)
{
    u32 bs = *(u32 *)(ctx + 0x5508);
    u32 *pred_ptr = *(u32 **)(ctx + 0x44a8 + (u32)ch_idx * 4);
    u8 *grp_ptr = *(u8 **)(ctx + 0x4470 + (u32)ch_idx * 4);
    s32 *info;
    s32 k;
    u32 err = 0x103;

    (void)chmap;
    aac_bs_get_bits_ics(bs, 1);
    *(u8 *)(ctx + 0x5246 + (u32)ch_idx) = (u8)aac_bs_get_bits_ics(bs, 2);
    *(u8 *)(ctx + 0x544a + (u32)ch_idx * 2) = (u8)aac_bs_get_bits_ics(bs, 1);
    info = *(s32 **)(ctx + 0x5bcc + (u32)(*(u8 *)(ctx + 0x5246 + (u32)ch_idx)) * 4);
    if (info != 0) {
        for (k = 0; k < 146; k++) {
            ics_out[k] = info[k];
        }
        *pred_ptr = 0;
        if (info[0] == 0) {
            *(u8 *)(ctx + 0x5248 + (u32)ch_idx) = (u8)aac_bs_get_bits_ics(bs, 4);
            aac_parse_window_group_len(bs, (u32)info, (s8 *)grp_ptr);
            return 0;
        }
        *(u8 *)(ctx + 0x5248 + (u32)ch_idx) = (u8)aac_bs_get_bits_ics(bs, 6);
        *grp_ptr = 1;
        if (aac_bs_get_bits_ics(bs, 1) == 0) {
            return 0;
        }
        err = 0x115;
    }
    *(u32 *)(ctx + 0x2084) = err;
    return -1;
}

/* @target 0x8830a378 0xa4 aac_bs_get_bits_ics */
u32 aac_bs_get_bits_ics(u32 bs, u32 nbits)
{
    s32 avail;
    s32 pos;
    const u8 *p;

    if (nbits == 0) return 0;
    avail = *(s32 *)(bs + 0x18);
    if (avail < 0x11) {
        pos = *(s32 *)(bs + 4);
        if (pos > 0x600) me_tail_helper_8be28(bs + 0x24, 1);
        p = (const u8 *)(*(u32 *)(bs + 0x10) + (u32)pos);
        *(s32 *)(bs + 4) = pos + 2;
        *(u32 *)(bs + 0x1c) = (*(u32 *)(bs + 0x1c) << 16) | ((u32)p[0] << 8) | (u32)p[1];
        avail += 16;
        *(s32 *)(bs + 0x18) = avail;
    }
    avail -= (s32)nbits;
    *(s32 *)(bs + 0x18) = avail;
    return (*(u32 *)(bs + 0x1c) >> (avail & 0x1f)) & ((1U << (nbits & 0x1f)) - 1U);
}

/* @target 0x8830a41c 0x98 aac_bs_peek_bits */
u32 aac_bs_peek_bits(u32 bs, u32 nbits)
{
    s32 avail = *(s32 *)(bs + 0x18);
    s32 pos;
    const u8 *p;

    if (avail < 0x11) {
        pos = *(s32 *)(bs + 4);
        if (pos > 0x600) me_tail_helper_8be28(bs + 0x24, 1);
        p = (const u8 *)(*(u32 *)(bs + 0x10) + (u32)pos);
        *(s32 *)(bs + 4) = pos + 2;
        *(u32 *)(bs + 0x1c) = (*(u32 *)(bs + 0x1c) << 16) | ((u32)p[0] << 8) | (u32)p[1];
        avail += 16;
        *(s32 *)(bs + 0x18) = avail;
    }
    return (*(u32 *)(bs + 0x1c) >> ((avail - (s32)nbits) & 0x1f)) & ((1U << (nbits & 0x1f)) - 1U);
}

/* @target 0x8830a4b4 0x168 aac_deinterleave_short_spec */
void aac_deinterleave_short_spec(const u32 *src, u32 *dst, s16 ngrp, const s16 *grp_len,
                                 const s32 *num_sfb, const s16 *sfb_width)
{
    s32 g, sfb, w, k;

    for (g = 0; g < (s32)ngrp; g++) {
        s32 nsfb = num_sfb[g];
        s32 total_w = 0;
        s32 sfb_off = 0;
        const u32 *cur_src = src;

        for (sfb = 0; sfb < nsfb; sfb++) {
            total_w = (s16)(total_w + sfb_width[sfb]);
        }
        for (sfb = 0; sfb < nsfb; sfb++) {
            s32 width = sfb_width[sfb];
            for (w = 0; w < (s32)grp_len[g]; w++) {
                u32 *out = dst + w * total_w + sfb_off;
                for (k = 0; k < width; k++) {
                    *out++ = *cur_src++;
                }
            }
            sfb_off = (s16)(sfb_off + width);
        }
        dst += (cur_src - src);
        src = cur_src;
    }
}

/* @target 0x8830a61c 0xbc aac_build_short_sfb_offsets */
s32 aac_build_short_sfb_offsets(s32 *info, const u8 *group_end)
{
    s32 g = 0;
    u16 prev = 0;
    u16 *grp_len = (u16 *)(info + 0x8a);
    s16 *sfb_off;
    s16 acc = 0;
    s32 i, sfb;

    if (info[0] != 0) {
        return 0;
    }
    do {
        u16 cur = group_end[g];
        grp_len[g] = (u16)(cur - prev);
        prev = cur;
        g++;
    } while (prev < 8 && g < 8);

    if (prev < 8) {
        return -1;
    }
    info[0x89] = g;
    sfb_off = (s16 *)(info + 0x25);
    for (i = 0; i < g; i++) {
        s32 nsfb = info[0xc + i];
        s16 len = (s16)grp_len[i];
        const s16 *widths = (const s16 *)info[0x24];
        for (sfb = 0; sfb < nsfb; sfb++) {
            acc = (s16)(acc + widths[sfb] * len);
            *sfb_off++ = acc;
        }
    }
    return 0;
}

/* @target 0x8830a6d8 0xc0 aac_parse_window_group_len */
void aac_parse_window_group_len(u32 bs, u32 info, s8 *group_end)
{
    s32 first = 1;
    s32 nwin = *(s32 *)(info + 4);
    s32 i;

    for (i = 0; i < nwin; i++) {
        if (*(s32 *)(info + 0x10 + (u32)i * 4) < 0x81) {
            if (first) {
                first = 0;
            } else if (aac_bs_get_bits_sfb(bs, 1) == 0) {
                *group_end++ = (s8)i;
            }
        } else {
            *group_end++ = (s8)(i + 1);
        }
    }
    *group_end = (s8)i;
}

/* @target 0x8830a798 0x160 aac_parse_ms_mask */
u32 aac_parse_ms_mask(u32 bs, u32 info, const u8 *group_end, u32 max_sfb, u8 *ms_used)
{
    s32 mode;
    s32 nwin = *(s32 *)(info + 4);
    s32 w = 0;
    s32 sfb;

    max_sfb &= 0xffU;
    mode = (s32)aac_bs_get_bits_sfb(bs, 2);
    if (mode == 0) {
        return 0;
    }
    if (mode == 2) {
        while (w < nwin) {
            s32 nsfb = *(s32 *)(info + 0x30 + (u32)w * 4);
            for (sfb = 0; sfb < nsfb; sfb++) {
                *ms_used++ = 1;
            }
            w = *group_end++;
        }
        return 2;
    }
    while (w < nwin) {
        s32 nsfb = *(s32 *)(info + 0x30 + (u32)w * 4);
        for (sfb = 0; sfb < (s32)max_sfb; sfb++) {
            *ms_used++ = (u8)aac_bs_get_bits_sfb(bs, 1);
        }
        for (; sfb < nsfb; sfb++) {
            *ms_used++ = 0;
        }
        w = *group_end++;
    }
    return 1;
}

/* @target 0x8830a8f8 0x34 aac_clear_tns_data */
void aac_clear_tns_data(u32 info, u8 *tns_out)
{
    u8 nwin = *(u8 *)(info + 4);
    s32 i;

    *tns_out = nwin;
    for (i = 0; i < (s32)nwin; i++) {
        tns_out[2 + i * 200] = 0;
    }
}

/* @target 0x8830a92c 0x1d8 aac_parse_tns_data */
s32 aac_parse_tns_data(u32 bs, const s32 *info, u8 *tns_out)
{
    u8 nwin = (u8)info[1];
    s32 is_long = (info[0] != 0);
    s32 w, f, c;

    *tns_out = nwin;
    for (w = 0; w < (s32)nwin; w++) {
        u8 *wptr = tns_out + 2 + w * 200;
        u8 nfilt = (u8)aac_bs_get_bits_sfb(bs, is_long ? 2U : 1U);
        *wptr = nfilt;
        if (nfilt != 0) {
            s32 coef_res = (s32)aac_bs_get_bits_sfb(bs, 1) + 3;
            u32 top_sfb = (u32)info[0xc + w];
            u8 *fptr = wptr + 2;

            wptr[1] = (u8)coef_res;
            for (f = 0; f < (s32)nfilt; f++) {
                s32 len = (s32)aac_bs_get_bits_sfb(bs, is_long ? 6U : 4U);
                u8 order;

                fptr[1] = (u8)top_sfb;
                top_sfb = (top_sfb - (u32)len) & 0xffU;
                fptr[0] = (u8)top_sfb;
                order = (u8)aac_bs_get_bits_sfb(bs, is_long ? 5U : 3U);
                fptr[2] = order;
                if (order != 0) {
                    s32 compress;
                    s32 bits;
                    s16 *coefs = (s16 *)(fptr + 4);

                    fptr[3] = (u8)aac_bs_get_bits_sfb(bs, 1);
                    compress = (s32)aac_bs_get_bits_sfb(bs, 1);
                    bits = coef_res - compress;
                    for (c = 0; c < (s32)order; c++) {
                        s32 val = (s32)aac_bs_get_bits_sfb(bs, (u32)bits);
                        s32 shift = 32 - bits;
                        coefs[c] = (s16)((val << shift) >> shift);
                    }
                }
                fptr += 0x42;
            }
        }
    }
    return 1;
}

/* @target 0x8830ab04 0xa4 aac_parse_pulse_data */
void aac_parse_pulse_data(u32 bs, u32 pulse)
{
    s32 npulse;
    s32 i;

    npulse = (s32)aac_bs_get_bits_sfb(bs, 2);
    *(s32 *)(pulse + 4) = npulse;
    *(u32 *)(pulse + 8) = aac_bs_get_bits_sfb(bs, 6);
    for (i = 0; i <= npulse; i++) {
        *(u32 *)(pulse + 0x1c + (u32)i * 4) = aac_bs_get_bits_sfb(bs, 5);
        *(u32 *)(pulse + 0x2c + (u32)i * 4) = aac_bs_get_bits_sfb(bs, 4);
    }
}

/* @target 0x8830aba8 0x88 aac_apply_pulse_data */
void aac_apply_pulse_data(u32 ctx, s32 *spec, u32 pulse)
{
    s32 sfb = *(s32 *)(pulse + 8);
    s32 k = 0;
    s32 i;

    if (sfb > 0 && sfb <= *(s32 *)(ctx + 0x576c)) {
        const s16 *tbl = *(const s16 **)(ctx + 0x57ac);
        k = tbl[sfb - 1];
    }
    for (i = 0; i <= *(s32 *)(pulse + 4); i++) {
        s32 amp;
        k += *(s32 *)(pulse + 0x1c + (u32)i * 4);
        amp = *(s32 *)(pulse + 0x2c + (u32)i * 4);
        spec[k] += (spec[k] > 0) ? amp : -amp;
    }
}

/* @target 0x8830ac30 0x344 aac_parse_ics */
s32 aac_parse_ics(u32 ctx, u32 chmap, s32 *ics, s32 common_win, s32 ch_idx, s32 ch, s16 *gain_out)
{
    u32 bs = *(u32 *)(ctx + 0x5508);
    u8 *max_sfb_ptr = (u8 *)(ctx + 0x5248 + (u32)ch_idx);
    const u8 *grp_ptr = *(const u8 **)(ctx + 0x4470 + (u32)ch_idx * 4);
    u8 *cb_map = *(u8 **)(ctx + 0x4458 + (u32)ch * 4);
    u8 *tns_buf = *(u8 **)(ctx + 0x523c + (u32)ch * 4);
    s16 *sf_buf = *(s16 **)(ctx + 0x4350 + (u32)ch * 4);
    u8 sect[272];
    s32 total_sfb = 0;
    s32 nsect;
    s32 i;
    u32 err;

    me_memset_fast(sect, 0, 0x102);
    *gain_out = (s16)aac_bs_get_bits_sfb(bs, 8);
    if (common_win == 0 && aac_parse_ics_info(ctx, chmap, ch_idx, ics) < 0) {
        return -1;
    }

    if (*max_sfb_ptr != 0) {
        s32 g = 0;
        s32 per_grp = ics[0xc];
        total_sfb = per_grp;
        if ((s32)grp_ptr[0] < ics[1]) {
            for (g = 1; g < 8; g++) {
                total_sfb += per_grp;
                if ((s32)grp_ptr[g] >= ics[1]) {
                    break;
                }
            }
            if (g >= 8) {
                err = 0x12d;
                goto fail_detail;
            }
        }
    }

    nsect = aac_parse_section_data(bs, sect, (u32 *)(ics + 0x14), total_sfb, ics[0xc], *max_sfb_ptr);
    if (*(s32 *)(bs + 0xa4) == 1) {
        err = 0x12e;
        goto fail_detail;
    }
    if (nsect == 0) {
        if (*max_sfb_ptr != 0) {
            *(u32 *)(ctx + 0x2084) = 0x12f;
            return -1;
        }
        me_memset_fast(cb_map, 0, 0x80);
    } else {
        u32 prev = 0;
        u8 *dst = cb_map;
        for (i = 0; i < nsect; i++) {
            u8 cb = sect[i * 2];
            u32 end = sect[i * 2 + 1];
            while (prev < end) {
                *dst++ = cb;
                prev++;
            }
        }
    }

    if (aac_build_short_sfb_offsets(ics, grp_ptr) != 0) {
        err = 0x12f;
        goto fail_detail;
    }
    if (aac_parse_scalefactors(ctx, ics, grp_ptr, nsect, sect, *gain_out, sf_buf) < 0) {
        return -1;
    }

    *(s32 *)(ctx + 0x5d14) = (s32)aac_bs_get_bits_sfb(bs, 1);
    if (*(s32 *)(ctx + 0x5d14) > 0) {
        if (ics[0] == 0) {
            *(u32 *)(ctx + 0x2084) = 0x120;
            return -1;
        }
        aac_parse_pulse_data(bs, ctx + 0x5d14);
    }

    *(u8 *)(ctx + 0x20c6 + (u32)ch) = (u8)aac_bs_get_bits_sfb(bs, 1);
    if (*(u8 *)(ctx + 0x20c6 + (u32)ch) == 0) {
        aac_clear_tns_data((u32)ics, tns_buf);
    } else {
        aac_parse_tns_data(bs, ics, tns_buf);
    }

    if (aac_bs_get_bits_sfb(bs, 1) != 0) {
        *(u32 *)(ctx + 0x2084) = 0x111;
        return -1;
    }
    return aac_decode_spectral_data(ctx, ics, nsect, sect, ch);

fail_detail:
    *(u32 *)(ctx + 0x18984) = err;
    *(u32 *)(ctx + 0x2084) = 0x138;
    return -1;
}

/* @target 0x8830af74 0x1ac aac_parse_section_data */
s32 aac_parse_section_data(u32 bs, u8 *sect_out, u32 *sect_bits, s32 total_sfb, s32 sfb_per_grp, u32 max_sfb)
{
    u32 bits = *sect_bits;
    s32 esc = (1 << (bits & 0x1f)) - 1;
    s32 sfb = 0;
    s32 nsect = 0;
    u32 bytes_used = 2;

    *(u32 *)(bs + 0xa4) = 0;
    while (sfb < total_sfb && nsect < total_sfb) {
        s32 len;
        if (bytes_used > 0x102U) {
            *(u32 *)(bs + 0xa4) = 1;
            return 0;
        }
        sect_out[0] = (u8)aac_bs_get_bits_sfb(bs, 4);
        len = (s32)aac_bs_get_bits_sfb(bs, bits);
        while (len == esc && sfb < total_sfb) {
            sfb += esc;
            len = (s32)aac_bs_get_bits_sfb(bs, bits);
        }
        sfb += len;
        sect_out[1] = (u8)sfb;
        sect_out += 2;
        nsect++;
        if ((s32)sect_out[-1] % sfb_per_grp == (s32)(max_sfb & 0xffU)) {
            bytes_used += 2;
            nsect++;
            if (bytes_used > 0x102U) {
                *(u32 *)(bs + 0xa4) = 1;
                return 0;
            }
            sect_out[0] = 0;
            sfb += sfb_per_grp - (s32)(max_sfb & 0xffU);
            sect_out[1] = (u8)sfb;
            sect_out += 2;
        }
        bytes_used += 2;
    }
    return (sfb == total_sfb && nsect <= total_sfb) ? nsect : 0;
}

/* @target 0x8830b120 0x310 aac_parse_scalefactors */
s32 aac_parse_scalefactors(u32 ctx, s32 *info, const u8 *group_end, s32 nsect, const u8 *sect,
                           s16 global_gain, s16 *sf_out)
{
    u32 bs = *(u32 *)(ctx + 0x5508);
    u32 sf_hcb = *(u32 *)(ctx + 0x5724);
    u32 cb_arr[128];
    u32 *cb_ptr = cb_arr;
    s32 sf = (s32)global_gain;
    s32 noise_nrg = sf - 90;
    s32 is_pos = 0;
    s32 noise_pcm_flag = 1;
    s32 w = 0;
    s32 g_end = 0;
    u32 prev = 0;
    s32 i, sfb;

    me_memset_fast(cb_arr, 0, sizeof(cb_arr));
    me_memset_fast(sf_out, 0, 0x100);
    for (i = 0; i < nsect; i++) {
        u32 cb = sect[i * 2];
        u32 end = sect[i * 2 + 1];
        while (prev < end) {
            cb_arr[prev++] = cb;
        }
    }

    while (g_end < info[1]) {
        s32 nsfb = info[0xc + g_end];
        g_end = *group_end++;
        for (sfb = 0; sfb < nsfb; sfb++) {
            u32 cb = cb_ptr[sfb];
            switch (cb) {
            case 0:
                break;
            case 12:
                *(u32 *)(ctx + 0x2084) = 0x12e;
                return -1;
            case 13:
                if (noise_pcm_flag) {
                    noise_nrg += (s32)aac_bs_get_bits_sfb(bs, 9) - 256;
                    noise_pcm_flag = 0;
                } else {
                    noise_nrg += (s32)(u8)aac_huff_decode_sf(bs, sf_hcb) - 60;
                }
                sf_out[sfb] = (s16)noise_nrg;
                *(u8 *)(ctx + 0x20c4) = 1;
                break;
            case 14:
            case 15:
                is_pos += (s32)(u8)aac_huff_decode_sf(bs, sf_hcb) - 60;
                sf_out[sfb] = (s16)is_pos;
                *(u8 *)(ctx + 0x20c5) = 1;
                break;
            default:
                sf += (s32)(u8)aac_huff_decode_sf(bs, sf_hcb) - 60;
                if (sf < 0 || sf >= (*(s32 *)(ctx + 0x550c) << 1)) {
                    *(u32 *)(ctx + 0x2084) = 0x133;
                    return -1;
                }
                sf_out[sfb] = (s16)sf;
                break;
            }
        }
        if (info[0] == 0) {
            while (++w < g_end) {
                for (sfb = 0; sfb < nsfb; sfb++) {
                    sf_out[nsfb + sfb] = sf_out[sfb];
                }
                sf_out += nsfb;
            }
        }
        cb_ptr += nsfb;
        sf_out += nsfb;
    }
    return 1;
}

/* @target 0x8830b430 0x27c aac_dequant_spectrum */
void aac_dequant_spectrum(u32 ctx, u32 info, s32 *spec_unused, s32 ch)
{
    u32 *spec = *(u32 **)(ctx + 0x414c);
    s32 *exp_buf = *(s32 **)(ctx + 0x2098);
    const s16 *sf_ptr = *(const s16 **)(ctx + 0x4350 + (u32)ch * 4);
    s32 nwin = *(s32 *)(info + 4);
    s32 w, sfb, k;

    (void)spec_unused;
    for (w = 0; w < nwin; w++) {
        s32 nsfb = *(s32 *)(info + 0x30 + (u32)w * 4);
        const s16 *sfb_top = *(const s16 **)(info + 0x70 + (u32)w * 4);
        s32 prev_top = 0;

        for (sfb = 0; sfb < nsfb; sfb++) {
            s32 gain = (s32)(*sf_ptr++) - 100;
            s32 top = (s32)sfb_top[sfb];
            s32 cnt = top - prev_top;

            if (gain < -80) {
                me_memset_fast(spec, 0, (u32)cnt * 4);
                me_memset_fast(exp_buf, 0, (u32)cnt * 4);
                spec += cnt;
                exp_buf += cnt;
            } else {
                s32 frac = g_aac_sf_pow2_frac[gain & 3];
                s32 base_sh = (gain < 0) ? ((~gain >> 2) + 20) : (19 - (gain >> 2));

                for (k = 0; k < cnt; k++) {
                    s32 q = (s32)(*spec);
                    if (q == 0) {
                        *spec = 0;
                        *exp_buf = 0;
                    } else {
                        s32 aq = (q < 0) ? -q : q;
                        s32 sh = (s32)g_aac_iq_shift_tbl[aq] + base_sh;
                        s32 ex = 0;
                        s64 prod;

                        if (sh < 18) {
                            ex = sh - 17;
                            sh = 17;
                        }
                        prod = (s64)g_aac_iq_mant_tbl[aq] * (s64)((q < 0) ? -frac : frac);
                        *spec = (u32)(prod >> (sh & 0x3f));
                        *exp_buf = ex;
                    }
                    spec++;
                    exp_buf++;
                }
            }
            prev_top = top;
        }
    }
    aac_vme_upload_spectrum(ctx, ch);
}

/* @target 0x8830b6ac 0xa0 aac_vme_upload_spectrum */
void aac_vme_upload_spectrum(u32 ctx, s32 ch)
{
    me_dcache_writeback_range(*(void **)(ctx + 0x414c), 0x2000);
    me_vme_bus_enable();
    if (ch == 0) {
        vme_dma_load_a(*(const void **)(ctx + 0x414c), 0x0000, 0x400);
        jpeg_csc_helper_209b4();
        vme_dma_load_a(*(const void **)(ctx + 0x2098), 0x1000, 0x400);
    } else {
        vme_dma_load_a(*(const void **)(ctx + 0x414c), 0x0800, 0x400);
        jpeg_csc_helper_209b4();
        vme_dma_load_a(*(const void **)(ctx + 0x2098), 0x1800, 0x400);
    }
    jpeg_csc_helper_209b4();
    me_vme_bus_disable();
}

/* @target 0x8830b74c 0x22c aac_decode_spectral_data */
s32 aac_decode_spectral_data(u32 ctx, s32 *info, s32 nsect, const u8 *sect, s32 ch)
{
    s16 *sfb_base = (s16 *)(info + 0x25);
    s16 *sfb_cur = sfb_base;
    s32 *spec = *(s32 **)(ctx + 0x414c);
    u32 bs = *(u32 *)(ctx + 0x5508);
    s32 tmp_spec[1024];
    s32 coef_pos = 0;
    u32 prev_sfb = 0;
    s32 i;

    for (i = 0; i < nsect; i++) {
        u32 cb = sect[i * 2];
        u32 end_sfb = sect[i * 2 + 1];
        s16 *sfb_end = sfb_base + end_sfb;

        if (end_sfb > 200U) {
            *(u32 *)(ctx + 0x18984) = 0x130;
            *(u32 *)(ctx + 0x2084) = 0x138;
            return -1;
        }
        if (cb == 0 || cb == 13 || cb == 14 || cb == 15) {
            coef_pos = (s32)sfb_end[-1];
            sfb_cur = sfb_end;
        } else if (cb > 13U) {
            *(u32 *)(ctx + 0x18984) = 0x131;
            *(u32 *)(ctx + 0x2084) = 0x138;
            return -1;
        } else {
            if (aac_huff_decode_section(ctx, bs, ctx + cb * 0x24 + 0x5510, (s32)cb,
                                        spec, &sfb_cur, (s32)prev_sfb, (s32)end_sfb, &coef_pos) != 0) {
                return -1;
            }
        }
        prev_sfb = end_sfb;
    }

    if (*(s32 *)(ctx + 0x2084) != 0) {
        return -1;
    }
    if (info[0] != 0 && *(s32 *)(ctx + 0x5d14) != 0) {
        aac_apply_pulse_data(ctx, spec, ctx + 0x5d14);
    }
    if (info[0] == 0) {
        aac_deinterleave_short_spec((const u32 *)spec, (u32 *)tmp_spec, (s16)info[0x89],
                                    (const s16 *)(info + 0x8a), info + 0xc, (const s16 *)info[0x24]);
        for (i = 0; i < 1024; i++) {
            spec[i] = tmp_spec[i];
        }
    }
    aac_dequant_spectrum(ctx, (u32)info, spec, ch);
    return 1;
}

/* @target 0x8830b978 0x30 aac_bs_byte_align */
u32 aac_bs_byte_align(u32 bs)
{
    u32 rem = *(u32 *)(bs + 0x18) & 7U;
    aac_bs_get_bits_sfb(bs, rem);
    return rem;
}

/* @target 0x8830b9a8 0x100 aac_huff_decode_escape */
s32 aac_huff_decode_escape(u32 bs, s32 val)
{
    s32 neg = 0;
    u32 n = 4;
    u32 mag;

    if (val < 0) {
        if (val != -16) return val;
        neg = 1;
    } else if (val != 16) {
        return val;
    }

    while (aac_bs_get_bits_sfb(bs, 1) != 0) {
        n++;
    }
    if (n < 31U) {
        if (n >= 17U && n < 31U) {
            u32 hi = aac_bs_get_bits_sfb(bs, n - 16U);
            u32 lo = aac_bs_get_bits_sfb(bs, 16U);
            mag = ((hi << 16) | lo) + (1U << (n & 0x1f));
        } else {
            mag = aac_bs_get_bits_sfb(bs, n) + (1U << (n & 0x1f));
        }
        if (mag >= 0x2000U) {
            mag = 0x1fffU;
        }
    } else {
        mag = 0x1fffU;
    }
    return neg ? -(s32)mag : (s32)mag;
}

/* @target 0x8830baa8 0xa4 aac_bs_get_bits_sfb */
u32 aac_bs_get_bits_sfb(u32 bs, u32 nbits)
{
    s32 avail;
    s32 pos;
    const u8 *p;

    if (nbits == 0) return 0;
    avail = *(s32 *)(bs + 0x18);
    if (avail < 0x11) {
        pos = *(s32 *)(bs + 4);
        if (pos > 0x600) me_tail_helper_8be28(bs + 0x24, 1);
        p = (const u8 *)(*(u32 *)(bs + 0x10) + (u32)pos);
        *(s32 *)(bs + 4) = pos + 2;
        *(u32 *)(bs + 0x1c) = (*(u32 *)(bs + 0x1c) << 16) | ((u32)p[0] << 8) | (u32)p[1];
        avail += 16;
        *(s32 *)(bs + 0x18) = avail;
    }
    avail -= (s32)nbits;
    *(s32 *)(bs + 0x18) = avail;
    return (*(u32 *)(bs + 0x1c) >> (avail & 0x1f)) & ((1U << (nbits & 0x1f)) - 1U);
}

/* @target 0x8830bb4c 0x60 aac_init_huff_codebook */
void aac_init_huff_codebook(s32 *cb, u32 tbl_ptr, s32 dim, s32 lav, s32 is_signed)
{
    s32 mod;
    s32 total = 1;
    s32 i;

    if (is_signed == 0) {
        mod = lav + 1;
        cb[4] = 0;
    } else {
        mod = lav * 2 + 1;
        cb[4] = lav;
    }
    cb[3] = mod;
    for (i = 0; i < dim; i++) {
        total *= mod;
    }
    cb[0] = total;
    cb[1] = dim;
    cb[2] = lav;
    cb[5] = is_signed;
    cb[6] = (s32)tbl_ptr;
}

/* @target 0x8830bbac 0xe0 aac_huff_decode_sf */
u8 aac_huff_decode_sf(u32 bs, u32 hcb_tbl)
{
    u32 bits = aac_bs_peek19_sf(bs);
    u32 mask = 0x80000000U;
    u32 lz = 0;
    u32 lo, mid;

    while (lz < 32U && ((bits << 13) & mask) != 0) {
        mask >>= 1;
        lz++;
    }
    lo = g_aac_sf_huff_idx_tbl[lz];
    mid = (lo + g_aac_sf_huff_idx_tbl[lz + 1]) >> 1;
    if (*(const u32 *)(hcb_tbl + mid * 8 + 4) < bits) {
        lo = mid;
    }
    lo++;
    while (lo < 0x79U && bits >= *(const u32 *)(hcb_tbl + lo * 8 + 4)) {
        lo++;
    }
    aac_bs_skip_bits(bs, *(const u8 *)(hcb_tbl + lo * 8 - 7));
    return *(const u8 *)(hcb_tbl + lo * 8 - 8);
}

/* @target 0x8830bc8c 0x524 aac_unpack_huff_tuple */
void aac_unpack_huff_tuple(s32 *out, u32 idx, s32 cb_idx, u32 bs)
{
    s32 word;
    u8 smask;
    u32 sbits;

    switch (cb_idx) {
    case 1:
    case 2:
        word = g_aac_huff_quad_tbl_1_2[idx];
        out[0] = word >> 24;
        out[1] = (s8)(word >> 16);
        out[2] = (s8)(word >> 8);
        out[3] = (s8)word;
        break;
    case 3:
    case 4:
        word = g_aac_huff_quad_tbl_3_4[idx];
        out[0] = word >> 24;
        out[1] = (s8)(word >> 16);
        out[2] = (s8)(word >> 8);
        out[3] = (s8)word;
        smask = g_aac_huff_sign_tbl_3_4[idx];
        if (smask != 0) {
            s32 nbits = ((smask >> 3) & 1) + ((smask >> 2) & 1) + ((smask >> 1) & 1) + (smask & 1);
            sbits = aac_bs_get_bits_huff(bs, (u32)nbits);
            if (smask & 8) { if (sbits & (1U << (--nbits))) out[0] = -out[0]; }
            if (smask & 4) { if (sbits & (1U << (--nbits))) out[1] = -out[1]; }
            if (smask & 2) { if (sbits & (1U << (--nbits))) out[2] = -out[2]; }
            if (smask & 1) { if (sbits & 1U) out[3] = -out[3]; }
        }
        break;
    case 5:
    case 6:
        word = g_aac_huff_pair_tbl_5_6[idx];
        out[0] = (s8)(word >> 8);
        out[1] = (s8)word;
        break;
    case 7:
    case 8:
        out[0] = (s32)(idx >> 3);
        out[1] = (s32)(idx & 7U);
        smask = g_aac_huff_sign_tbl_7_8[idx];
        goto apply_pair_sign;
    case 9:
    case 10:
        word = g_aac_huff_pair_tbl_9_10[idx];
        out[0] = (s8)(word >> 8);
        out[1] = (s8)word;
        smask = g_aac_huff_sign_tbl_9_10[idx];
    apply_pair_sign:
        if (smask == 1) {
            if (aac_bs_get_bits_huff(bs, 1)) out[1] = -out[1];
        } else if (smask == 2) {
            if (aac_bs_get_bits_huff(bs, 1)) out[0] = -out[0];
        } else if (smask == 3) {
            sbits = aac_bs_get_bits_huff(bs, 2);
            if (sbits & 2) out[0] = -out[0];
            if (sbits & 1) out[1] = -out[1];
        }
        break;
    default:
        word = g_aac_huff_pair_tbl_11[idx];
        out[0] = (s8)(word >> 8);
        out[1] = (s8)word;
        smask = g_aac_huff_sign_tbl_11[idx];
        if (smask == 1) {
            if (aac_bs_get_bits_huff(bs, 1)) out[1] = -out[1];
        } else if (smask == 2) {
            if (aac_bs_get_bits_huff(bs, 1)) out[0] = -out[0];
        } else if (smask == 3) {
            sbits = aac_bs_get_bits_huff(bs, 2);
            if (sbits & 2) out[0] = -out[0];
            if (sbits & 1) out[1] = -out[1];
        }
        out[0] = aac_huff_decode_escape(bs, out[0]);
        out[1] = aac_huff_decode_escape(bs, out[1]);
        break;
    }
}

/* @target 0x8830c1b0 0x10 aac_bs_skip_bits */
void aac_bs_skip_bits(u32 bs, s32 nbits)
{
    *(s32 *)(bs + 0x18) -= nbits;
}

/* @target 0x8830c1c0 0x2a0 aac_huff_decode_section */
s32 aac_huff_decode_section(u32 ctx, u32 bs, u32 cb_desc, s32 cb_idx, s32 *spec,
                            s16 **sfb_ptr, s32 start_sfb, s32 end_sfb, s32 *coef_pos)
{
    s32 dim = *(s32 *)(cb_desc + 4);
    s32 pos = *coef_pos;
    s16 *sfb = *sfb_ptr;
    s32 s;

    for (s = start_sfb; s < end_sfb; s++) {
        s32 top = (s32)(*sfb++);
        if (top > 0x800) {
            *(u32 *)(ctx + 0x2084) = 0x138;
            *(u32 *)(ctx + 0x18984) = 0x191;
            return -1;
        }
        while (pos < top) {
            u32 lut = *(u32 *)(cb_desc + 0x20);
            u32 tbl = *(u32 *)(cb_desc + 0x18);
            u32 bits = aac_bs_peek16_huff(bs);
            const u8 *ent = (const u8 *)(lut + ((bits & 0xffffU) >> 8) * 2);
            u32 blen = ent[1];
            u32 sym;

            if (blen >= 100U) {
                aac_bs_skip_bits(bs, g_aac_huff_esc_bits_tbl[blen]);
                sym = (u32)ent[0] + 200U;
            } else if (blen >= 1U) {
                aac_bs_skip_bits(bs, (s32)blen);
                sym = (u32)ent[0];
            } else {
                u32 mask = 0x80000000U;
                u32 lz = 0;
                u32 lo, mid, max_n;
                const u8 *idx_row = g_aac_huff_cb_max_tbl + cb_idx * 0x12;

                while (lz < 32U && ((bits << 16) & mask) != 0) {
                    mask >>= 1;
                    lz++;
                }
                lo = idx_row[lz];
                mid = (lo + idx_row[lz + 1]) >> 1;
                if ((u32)(*(const u16 *)(tbl + mid * 6 + 4)) < (bits & 0xffffU)) {
                    lo = mid;
                }
                lo++;
                max_n = idx_row[0];
                while (lo < max_n && (bits & 0xffffU) >= (u32)(*(const u16 *)(tbl + lo * 6 + 4))) {
                    lo++;
                }
                aac_bs_skip_bits(bs, *(const u8 *)(tbl + lo * 6 - 4));
                sym = (u32)(*(const s16 *)(tbl + lo * 6 - 6));
            }
            aac_unpack_huff_tuple(spec + pos, sym, cb_idx, bs);
            pos += dim;
        }
    }
    *sfb_ptr = sfb;
    *coef_pos = pos;
    return 0;
}

/* @target 0x8830c460 0x88 aac_bs_peek16_huff */
u32 aac_bs_peek16_huff(u32 bs)
{
    s32 avail = *(s32 *)(bs + 0x18);
    s32 pos;
    const u8 *p;

    if (avail < 0x11) {
        pos = *(s32 *)(bs + 4);
        if (pos > 0x600) me_tail_helper_8be28(bs + 0x24, 1);
        p = (const u8 *)(*(u32 *)(bs + 0x10) + (u32)pos);
        *(s32 *)(bs + 4) = pos + 2;
        *(u32 *)(bs + 0x1c) = (*(u32 *)(bs + 0x1c) << 16) | ((u32)p[0] << 8) | (u32)p[1];
        avail += 16;
        *(s32 *)(bs + 0x18) = avail;
    }
    return (*(u32 *)(bs + 0x1c) >> ((avail - 16) & 0x1f)) & 0xffffU;
}

/* @target 0x8830c4e8 0xa4 aac_bs_get_bits_huff */
u32 aac_bs_get_bits_huff(u32 bs, u32 nbits)
{
    s32 avail;
    s32 pos;
    const u8 *p;

    if (nbits == 0) return 0;
    avail = *(s32 *)(bs + 0x18);
    if (avail < 0x11) {
        pos = *(s32 *)(bs + 4);
        if (pos > 0x600) me_tail_helper_8be28(bs + 0x24, 1);
        p = (const u8 *)(*(u32 *)(bs + 0x10) + (u32)pos);
        *(s32 *)(bs + 4) = pos + 2;
        *(u32 *)(bs + 0x1c) = (*(u32 *)(bs + 0x1c) << 16) | ((u32)p[0] << 8) | (u32)p[1];
        avail += 16;
        *(s32 *)(bs + 0x18) = avail;
    }
    avail -= (s32)nbits;
    *(s32 *)(bs + 0x18) = avail;
    return (*(u32 *)(bs + 0x1c) >> (avail & 0x1f)) & ((1U << (nbits & 0x1f)) - 1U);
}

/* @target 0x8830c58c 0xcc aac_bs_peek19_sf */
u32 aac_bs_peek19_sf(u32 bs)
{
    s32 avail = *(s32 *)(bs + 0x18);
    s32 pos;
    const u8 *p;

    if (avail < 0x11) {
        pos = *(s32 *)(bs + 4);
        if (pos > 0x600) me_tail_helper_8be28(bs + 0x24, 1);
        p = (const u8 *)(*(u32 *)(bs + 0x10) + (u32)pos);
        *(s32 *)(bs + 4) = pos + 2;
        *(u32 *)(bs + 0x1c) = (*(u32 *)(bs + 0x1c) << 16) | ((u32)p[0] << 8) | (u32)p[1];
        avail += 16;
        *(s32 *)(bs + 0x18) = avail;
    }
    if (avail < 0x14) {
        pos = *(s32 *)(bs + 4);
        if (pos > 0x600) me_tail_helper_8be28(bs + 0x24, 1);
        p = (const u8 *)(*(u32 *)(bs + 0x10) + (u32)pos);
        *(s32 *)(bs + 4) = pos + 1;
        *(u32 *)(bs + 0x1c) = (*(u32 *)(bs + 0x1c) << 8) | (u32)p[0];
        avail += 8;
        *(s32 *)(bs + 0x18) = avail;
    }
    return (*(u32 *)(bs + 0x1c) >> ((avail - 19) & 0x1f)) & 0x7ffffU;
}

/* @target 0x8830c658 0x218 aac_init_huff_tables */
void aac_init_huff_tables(u32 ctx)
{
    u32 base = (u32)g_aac_hcb_rom_base;
    s32 i;

    aac_init_huff_codebook((s32 *)(ctx + 0x5534), base + 0x0000, 4, 1, 1);
    aac_init_huff_codebook((s32 *)(ctx + 0x5558), base + 0x0128, 4, 1, 1);
    aac_init_huff_codebook((s32 *)(ctx + 0x557c), base + 0x0184, 4, 2, 0);
    aac_init_huff_codebook((s32 *)(ctx + 0x55a0), base + 0x02f4, 4, 2, 0);
    aac_init_huff_codebook((s32 *)(ctx + 0x55c4), base + 0x03cc, 2, 4, 1);
    aac_init_huff_codebook((s32 *)(ctx + 0x55e8), base + 0x0524, 2, 4, 1);
    aac_init_huff_codebook((s32 *)(ctx + 0x560c), base + 0x05fc, 2, 7, 0);
    aac_init_huff_codebook((s32 *)(ctx + 0x5630), base + 0x06f8, 2, 7, 0);
    aac_init_huff_codebook((s32 *)(ctx + 0x5654), base + 0x0748, 2, 12, 0);
    aac_init_huff_codebook((s32 *)(ctx + 0x5678), base + 0x0ad4, 2, 12, 0);
    aac_init_huff_codebook((s32 *)(ctx + 0x569c), base + 0x0d40, 2, 16, 0);

    *(u32 *)(ctx + 0x5724) = base + 0x11f0;
    for (i = 0; i < 11; i++) {
        *(u32 *)(ctx + 0x5554 + (u32)i * 0x24) = base + 0x15c0 + (u32)i * 0x200;
    }
    *(u32 *)(ctx + 0x550c) = 0x80;
    aac_init_sfb_info(ctx, g_aac_sr_table + *(s32 *)(ctx + 0x147b0) * 5);
}

/* @target 0x8830c870 0x188 aac_init_sfb_info */
void aac_init_sfb_info(u32 ctx, const u32 *sr_entry)
{
    s32 i, w, sfb;
    s16 prev = 0;
    s16 *short_w = (s16 *)(ctx + 0x5bdc);
    const s16 *short_top = (const s16 *)sr_entry[4];

    *(u32 *)(ctx + 0x573c) = 1;
    *(u32 *)(ctx + 0x5740) = 1;
    *(u32 *)(ctx + 0x5744) = 0x400;
    *(u32 *)(ctx + 0x576c) = sr_entry[1];
    *(u32 *)(ctx + 0x578c) = 5;
    *(u32 *)(ctx + 0x57ac) = sr_entry[2];
    *(u32 *)(ctx + 0x57cc) = 0;
    *(u32 *)(ctx + 0x5960) = 1;
    *(u16 *)(ctx + 0x5964) = 1;
    *(u16 *)(ctx + 0x5974) = 0;
    *(u32 *)(ctx + 0x572c) = ctx + 0x573c;

    *(u32 *)(ctx + 0x5984) = 0;
    *(u32 *)(ctx + 0x5988) = 8;
    *(u32 *)(ctx + 0x598c) = 0x400;
    *(u32 *)(ctx + 0x5734) = ctx + 0x5984;

    for (i = 0; i < 8; i++) {
        *(u32 *)(ctx + 0x59b4 + (u32)i * 4) = sr_entry[3];
        *(u32 *)(ctx + 0x59d4 + (u32)i * 4) = 3;
        *(u32 *)(ctx + 0x59f4 + (u32)i * 4) = sr_entry[4];
    }

    *(s16 **)(ctx + 0x5a14) = short_w;
    for (i = 0; i < (s32)sr_entry[3]; i++) {
        s16 cur = short_top[i];
        short_w[i] = (s16)(cur - prev);
        prev = cur;
    }

    for (i = 0; i < 4; i++) {
        u32 info = *(u32 *)(ctx + 0x572c + (u32)i * 4);
        if (info != 0) {
            s32 nwin = *(s32 *)(info + 4);
            s32 nbins = *(s32 *)(info + 8);
            s32 sfb_idx = 0;
            s32 bin_off = 0;
            *(s32 *)(info + 0xc) = 0;
            for (w = 0; w < nwin; w++) {
                s32 nsfb = *(s32 *)(info + 0x30 + (u32)w * 4);
                const s16 *src_top = *(const s16 **)(info + 0x70 + (u32)w * 4);
                s16 *dst_top = (s16 *)(info + 0x94 + (u32)sfb_idx * 2);
                *(s32 *)(info + 0xc) += nsfb;
                *(s32 *)(info + 0x10 + (u32)w * 4) = nbins / nwin;
                for (sfb = 0; sfb < nsfb; sfb++) {
                    dst_top[sfb] = (s16)(src_top[sfb] + (s16)bin_off);
                }
                bin_off += *(s32 *)(info + 0x10 + (u32)w * 4);
                sfb_idx += nsfb;
            }
        }
    }
}

/* @target 0x8830c9f8 0x2c4 aac_vme_intensity_stereo */
void aac_vme_intensity_stereo(u32 ctx, u32 chmap, u32 info, s32 ch, s32 ch_idx)
{
    u32 slot = chmap + (u32)ch * 0x2c;
    const u8 *grp_ptr;
    const s16 *sf_ptr;
    const u8 *cb_ptr;
    s32 nwin, w = 0, g_end = 0, bin_base = 0;

    if (*(s32 *)(slot + 0xc0) == 0 || *(s32 *)(slot + 0xc8) != 0) {
        return;
    }
    grp_ptr = *(const u8 **)(ctx + 0x4470 + (u32)ch_idx * 4);
    sf_ptr = *(const s16 **)(ctx + 0x4350 + (u32)ch * 4);
    cb_ptr = *(const u8 **)(ctx + 0x4458 + (u32)ch * 4);

    me_vme_bus_enable();
    vme_cmd_02();
    vme_cmd_08();
    vme_cmd_03_start();
    nwin = *(s32 *)(info + 4);

    while (g_end < nwin) {
        s32 nsfb = *(s32 *)(info + 0x30 + (u32)g_end * 4);
        const s16 *sfb_top = *(const s16 **)(info + 0x70 + (u32)g_end * 4);
        g_end = *grp_ptr++;
        while (w < g_end) {
            s32 prev = 0;
            s32 sfb;
            for (sfb = 0; sfb < nsfb; sfb++) {
                s32 top = (s32)sfb_top[sfb];
                u8 cb = cb_ptr[sfb];
                if (cb == 14 || cb == 15) {
                    s32 sign = (cb == 15) ? 1 : -1;
                    s16 is_pos = sf_ptr[sfb];
                    s32 sh = 0x16;
                    s32 scale;
                    if ((u16)is_pos < 0x80U) {
                        scale = g_aac_is_gain_tbl[is_pos];
                    } else {
                        scale = jpeg_csc_dispatch_1f79c(0x400000, (s32)is_pos << 15, 0x17, 0x11, 0x10);
                        sh = 0x10;
                    }
                    *(volatile s32 *)0x440f802c = sign * scale;
                    *(volatile u32 *)0x440f80a0 = (u32)(top - prev) + 0xffffU;
                    *(volatile u32 *)0x440f80fc = (u32)(bin_base + prev) + 0x84060000U;
                    *(volatile u32 *)0x440f809c = (u32)(bin_base + prev) + 0x84000000U;
                    *(volatile u32 *)0x440f8004 = (u32)sh + 0x02204040U;
                    *(volatile u32 *)0x440f8100 = *(volatile u32 *)0x440f80a0;
                    jpeg_csc_helper_209d0();
                    vme_cmd_18_sync();
                }
                prev = top;
            }
            bin_base += *(s32 *)(info + 0x10 + (u32)w * 4);
            sf_ptr += nsfb;
            w++;
        }
        cb_ptr += *(s32 *)(info + 0x2c + (u32)w * 4);
    }
    jpeg_csc_helper_209d0();
    me_vme_bus_disable();
}

/* @target 0x8830ccbc 0x20c aac_vme_ms_stereo */
void aac_vme_ms_stereo(u32 info, const u8 *grp_ptr, const u8 *ms_mask)
{
    s32 nwin, w = 0, g_end = 0, bin_base = 0;

    me_vme_bus_enable();
    vme_cmd_02();
    *(volatile u32 *)0x440f8060 = 0xc0000150;
    *(volatile u32 *)0x440f8074 = 0x00003211;
    *(volatile u32 *)0x440f8078 = 0x00003211;
    vme_cmd_08();
    vme_cmd_03_start();
    nwin = *(s32 *)(info + 4);

    while (g_end < nwin) {
        s32 nsfb = *(s32 *)(info + 0x30 + (u32)g_end * 4);
        const s16 *sfb_top = *(const s16 **)(info + 0x70 + (u32)g_end * 4);
        g_end = *grp_ptr++;
        while (w < g_end) {
            s32 prev = 0;
            s32 sfb;
            for (sfb = 0; sfb < nsfb; sfb++) {
                s32 top = (s32)sfb_top[sfb];
                u32 len_reg = (u32)(top - prev) + 0xffffU;
                if (ms_mask[sfb] != 0) {
                    *(volatile u32 *)0x440f80e4 = (u32)(bin_base + prev) + 0x84000000U;
                    *(volatile u32 *)0x440f80e8 = len_reg;
                    *(volatile u32 *)0x440f80fc = (u32)(bin_base + prev) + 0x84030000U;
                    *(volatile u32 *)0x440f8100 = len_reg;
                    jpeg_csc_helper_209d0();
                    vme_cmd_18_sync();
                }
                prev = top;
            }
            bin_base += *(s32 *)(info + 0x10 + (u32)w * 4);
            w++;
        }
        ms_mask += *(s32 *)(info + 0x2c + (u32)w * 4);
    }
    jpeg_csc_helper_209d0();
    me_vme_bus_disable();
}

/* @target 0x8830cec8 0xdc aac_resolve_ms_is_pns_mask */
void aac_resolve_ms_is_pns_mask(u32 info, const u8 *grp_ptr, u8 *ms_mask, u8 *cb_map, s8 ms_present)
{
    s32 nwin = *(s32 *)(info + 4);
    s32 g_end = 0;
    s32 sfb;

    while (g_end < nwin) {
        s32 nsfb = *(s32 *)(info + 0x30 + (u32)g_end * 4);
        for (sfb = 0; sfb < nsfb; sfb++) {
            if (ms_mask[sfb] != 0) {
                u8 cb = cb_map[sfb];
                if (cb == 15) {
                    if (ms_present == 1) cb_map[sfb] = 14;
                    ms_mask[sfb] = 0;
                } else if (cb == 14) {
                    if (ms_present == 1) cb_map[sfb] = 15;
                    ms_mask[sfb] = 0;
                } else if (cb == 13) {
                    cb_map[sfb] = 'q';
                    ms_mask[sfb] = 0;
                }
            }
        }
        g_end = *grp_ptr++;
        cb_map += nsfb;
        ms_mask += nsfb;
    }
}

/* @target 0x8830cfa4 0x488 aac_vme_tns_filter */
void aac_vme_tns_filter(u32 ctx, u32 chmap, u32 max_sfb, const s16 *sfb_top, u32 win_type, const u8 *tns)
{
    u32 nfilt = tns[0];
    u32 max_order = aac_fn_089e4(win_type);
    s32 base_bin = *(s32 *)(ctx + 0x20b4) + *(s32 *)(ctx + 0x20b0) * 0x800;
    u32 lim_sfb = aac_helper_089c0(win_type, chmap);
    s32 lpc[33];
    s32 tmp[32];
    u32 f;

    *(u32 *)(ctx + 0x5504) = 0;
    if (lim_sfb < max_sfb) {
        max_sfb = lim_sfb;
    }

    for (f = 0; f < nfilt; f++) {
        const u8 *fp = tns + f * 0x42;
        u32 order = fp[4];
        u32 sfb_lo, sfb_hi, start_bin, end_bin;
        s32 len;

        if (order == 0) continue;
        sfb_lo = fp[2];
        sfb_hi = fp[3];
        if (sfb_lo > max_sfb) sfb_lo = max_sfb;
        if (sfb_hi > max_sfb) sfb_hi = max_sfb;
        if (order > max_order) order = max_order;

        start_bin = (sfb_lo > 0) ? (u32)sfb_top[sfb_lo - 1] : 0U;
        end_bin = (sfb_hi > 0) ? (u32)sfb_top[sfb_hi - 1] : 0U;
        len = (s32)(end_bin - start_bin);
        if (len <= 0) continue;
        if (start_bin > 0x400U || end_bin > 0x400U) {
            *(u32 *)(ctx + 0x5504) = 1;
            return;
        }

        /* Reflection coefficients to LPC via Levinson recursion */
        {
            u32 res = tns[1];
            const s16 *rc_idx = (const s16 *)(fp + 6);
            u32 m, k;
            s32 max_abs = 0;
            s32 shift;
            u32 vme_ord;

            for (m = 0; m < order; m++) {
                s32 rc = g_aac_tns_coef_tbl[res * 16 + rc_idx[m]];
                for (k = 0; k < m; k++) {
                    s64 p = (s64)rc * (s64)lpc[m - k];
                    tmp[k] = (s32)(p >> 19);
                }
                for (k = 0; k < m; k++) {
                    lpc[k + 1] += tmp[k];
                }
                lpc[m + 1] = rc;
            }

            for (m = 1; m <= order; m++) {
                s32 a = (lpc[m] < 0) ? -lpc[m] : lpc[m];
                if (a > max_abs) max_abs = a;
            }
            {
                u32 v = (u32)max_abs;
                s32 lz = 0;
                if (v == 0) {
                    lz = 32;
                } else {
                    while ((v & 0x80000000U) == 0) { v <<= 1; lz++; }
                }
                shift = 10 - lz;
                if (shift < 0) shift = 0;
            }

            for (m = order; m < 32U; m++) {
                *(volatile u32 *)(0x44004000U + m * 4U) = 0;
            }
            for (m = order; m > 0; m--) {
                *(volatile s32 *)(0x44004000U + m * 4U) = lpc[m] >> (shift & 0x1f);
            }
            *(volatile u32 *)0x44004000U = 1U << ((19 - shift) & 0x1f);

            vme_ord = (order < 7U) ? 7U : order;
            me_vme_bus_enable();
            vme_cmd_21(0x1c00, 0x20);
            jpeg_csc_helper_209b4();
            vme_cmd_02();
            *(volatile u32 *)0x440f80a0 = vme_ord + 0xffffU;
            *(volatile u32 *)0x440f80b4 = (u32)(base_bin + (s32)start_bin) + 0x82060000U;
            *(volatile u32 *)0x440f809c = (u32)(base_bin + (s32)start_bin) + 0x82000000U;
            *(volatile u32 *)0x440f8000 = 0x02008000U;
            *(volatile u32 *)0x440f80ac = (u32)(fp[5] != 0) * 0x20000000U + 0x20000U;
            *(volatile u32 *)0x440f8004 = (u32)(-shift) + 0x63a40053U;
            *(volatile u32 *)0x440f8060 = 0x82;
            *(volatile u32 *)0x440f8068 = 0x20000400U;
            *(volatile u32 *)0x440f8074 = 0x00003288U;
            *(volatile u32 *)0x440f8078 = 0x00003288U;
            *(volatile u32 *)0x440f80c8 = 0x08030000U;
            *(volatile u32 *)0x440f812c = 0x84000001U;
            *(volatile u32 *)0x440f813c = 0x10020000U;
            *(volatile u32 *)0x440f8184 = 0x34020000U;
            *(volatile u32 *)0x440f819c = 0x20020000U;
            *(volatile u32 *)0x440f81a0 = 0x08030000U;
            *(volatile u32 *)0x440f80a4 = 0x00017fffU + (u32)len;
            *(volatile u32 *)0x440f8174 = 0x86000402U - (u32)len;
            *(volatile u32 *)0x440f818c = 0x82060401U - (u32)len;
            *(volatile u32 *)0x440f80b8 = *(volatile u32 *)0x440f80a0;
            *(volatile u32 *)0x440f80bc = *(volatile u32 *)0x440f80a4;
            *(volatile u32 *)0x440f80c4 = *(volatile u32 *)0x440f80ac;
            *(volatile u32 *)0x440f8130 = *(volatile u32 *)0x440f80a0;
            *(volatile u32 *)0x440f8134 = *(volatile u32 *)0x440f80a4;
            *(volatile u32 *)0x440f8178 = *(volatile u32 *)0x440f80a0;
            *(volatile u32 *)0x440f817c = *(volatile u32 *)0x440f80a4;
            *(volatile u32 *)0x440f8190 = *(volatile u32 *)0x440f80a0;
            *(volatile u32 *)0x440f8194 = *(volatile u32 *)0x440f80a4;
            vme_cmd_18_sync();
            jpeg_csc_helper_209d0();
            me_vme_bus_disable();
        }
    }
}

/* @target 0x8830d42c 0x154 aac_vme_pns_gen_band */
void aac_vme_pns_gen_band(u32 start_bin, s32 ch, u32 len, u32 seed_ptr)
{
    s32 rms;
    s32 shift = 20;

    *(volatile u32 *)0x440238e0 = g_aac_pns_inv_n_tbl[len >> 2];
    aac_vme_hw_0d580(ch, len, start_bin, seed_ptr, 20);
    aac_vme_hw_0d79c(ch, len, start_bin, 20, 20);
    rms = jpeg_csc_dispatch_1fcd8(*(volatile s32 *)0x44004000, 20, 20);
    if (rms == 0) {
        *(volatile u32 *)0x440238e8 = 0;
    } else {
        u64 num;
        if (rms < 0x20001) {
            shift = 18;
            if (rms < 0x8001) rms = 0x8001;
            *(volatile u32 *)0x440f8000 = 0x12200052U;
        }
        num = ((u64)0x100000U) << shift;
        *(volatile u32 *)0x440238e8 = me_udivdi3((u32)num, (u32)(num >> 32), (u32)rms, (u32)(rms >> 31));
    }
    aac_helper_0d85c(ch, len, start_bin, shift);
}
