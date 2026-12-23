#include "me_types.h"

extern void me_vme_bus_enable(void);
extern void me_vme_bus_disable(void);
extern void me_dcache_writeback_range(void *addr, u32 size);
extern void me_dcache_invalidate_range(void *addr, u32 size);
extern void jpeg_csc_helper_209b4(void);
extern void jpeg_csc_helper_209d0(void);
extern void vme_dma_load_a(const void *src, u32 vme_addr, u32 size);
extern void vme_dma_load_b(void *dst, u32 vme_addr, u32 size);
extern void vme_dma_load_c(u32 src, u32 vme_addr, u32 count);
extern void vme_cmd_18_sync(void);
extern void vme_cmd_08(void);
extern void vme_cmd_21(u32 vme_addr, s32 count);

extern u32 mp3_helper_46c94(u8 *ctx);
extern u32 mp3_hbuf_get_bits(s32 n, u8 *ctx);
extern void mp3_hbuf_rewind_bits(u32 n, u8 *ctx);
extern void mp3_helper_46f00(s32 bits, s32 flag, u8 *ctx);
extern void mp3_vme_hw_4a88c(u32 val);
extern void mp3_vme_hw_4a8a0(u32 val);
extern void mp3_vme_hw_4a8c4(u32 val);
extern void mp3_vme_hw_4a8f0(u32 val);
extern void mp3_vme_hw_4a91c(void);
extern void mp3_vme_hw_4a940(void);
extern void mp3_vme_hw_4a964(void);
extern void mp3_vme_hw_4a988(void);
extern void mp3_vme_hw_4a9ac(void);
extern void mp3_vme_hw_4a9dc(void);
extern void mp3_vme_hw_4aa0c(void);
extern void mp3_vme_hw_4aa3c(void);

void mp3_dequant_short(const s16 *sfb_w, const s32 *sub_gain, const s32 *sf_s, s32 nz, s32 g_exp, u32 sf_scale);
void mp3_dequant_long(const s16 *sfb_w, const s32 *sf_l, s32 nz, s32 preflag, s32 g_exp, u32 sf_scale);
void mp3_dequant_mixed(const s16 *sfb_w, const s32 *sub_gain, const s32 *sf_l, const s32 *sf_s,
                       s32 nz, s32 preflag, s32 g_exp, u32 sf_scale);
s32 mp3_parse_mpeg2_sf_raw(const u8 *si, s32 gr, s32 ch, u32 **fr, u8 *ctx);
s32 mp3_huff_decode_sw(s32 *dst, s32 count, s32 tbl_idx, u8 *ctx);
s32 mp3_huff_decode_hw(void *dst, s32 count, const void *tbl, u8 flags, u8 linbits, u8 mode,
                       const u8 *src, s32 *bit_pos, s32 *bit_lim);
void mp3_vme_imdct_block(s32 block_type);

/* @target 0x88347dac 0x308 mp3_dequantize */
void mp3_dequantize(u8 *sf, const s32 *gr, s32 ch, s32 sfb, s32 nz) {
    s32 preflag = gr[15];
    s32 is_short = (gr[4] != 0 && gr[5] == 2);
    s32 is_mixed = gr[6];
    s32 g_exp = gr[2] - 210;
    u32 sf_scale = (gr[16] == 0) ? 1U : 2U;

    const s16 *sfb_w;
    if (!is_short) sfb_w = (const s16 *)(0x003a965c + sfb * 0xc8);
    else if (!is_mixed) sfb_w = (const s16 *)(0x003a9688 + sfb * 0xc8);
    else sfb_w = (const s16 *)(0x003a96d6 + sfb * 0xc8);

    me_vme_bus_enable();
    vme_dma_load_c(0x003b276cU, 0, 0x69); jpeg_csc_helper_209b4();
    vme_cmd_18_sync(); jpeg_csc_helper_209d0(); vme_cmd_08();
    me_vme_bus_disable();

    s32 *sf_ch = (s32 *)(sf + ch * 0xf4);
    if (!is_short) {
        mp3_dequant_long(sfb_w, sf_ch, nz, preflag, g_exp, sf_scale);
    } else if (is_mixed) {
        mp3_dequant_mixed(sfb_w, gr + 10, sf_ch, sf_ch + 22, nz, preflag, g_exp, sf_scale);
    } else {
        mp3_dequant_short(sfb_w, gr + 10, sf_ch + 22, nz, g_exp, sf_scale);
    }

    if (nz < 575) {
        vme_cmd_21((u32)(nz + 0x1800), 576 - nz);
        jpeg_csc_helper_209b4();
    }

    me_vme_bus_enable();
    vme_dma_load_c(0x003b2910U, 0, 0x69); jpeg_csc_helper_209b4(); vme_cmd_18_sync();
    vme_dma_load_c(0x003b2fa0U, 0, 0x69); jpeg_csc_helper_209b4(); jpeg_csc_helper_209d0();
    *(volatile u32 *)0x44000000 = 0;
    vme_cmd_18_sync(); jpeg_csc_helper_209d0(); vme_cmd_08();
    vme_dma_load_c(0x003b2ab4U, 0, 0x69); jpeg_csc_helper_209b4();
    *(volatile u32 *)0x44000efc = 0x16;
    vme_cmd_18_sync();
    vme_dma_load_c(0x003b2c58U, 0, 0x69); jpeg_csc_helper_209b4(); jpeg_csc_helper_209d0(); vme_cmd_18_sync();
    vme_dma_load_c(0x003b2dfcU, 0, 0x69); jpeg_csc_helper_209b4(); jpeg_csc_helper_209d0();
    *(volatile u32 *)0x44004000 = 1;
    vme_cmd_18_sync(); jpeg_csc_helper_209d0(); vme_cmd_08();
    me_vme_bus_disable();
}

static inline void dequant_emit_band(s32 w, s32 e_tot, volatile u32 **frac_p,
                                     volatile s32 **in_p, volatile s32 **exp_p, volatile s32 **man_p) {
    s32 q = e_tot / 4;
    u32 frac = ((const u32 *)0x003aa00c)[e_tot - q * 4];
    s32 k;
    for (k = 0; k < w; k++) *(*frac_p)++ = frac;
    const s16 *pow43_m = (const s16 *)0x003abe04;
    const s8  *pow43_e = (const s8  *)0x003afe24;
    for (k = 0; k < w; k++) {
        s32 v = *(*in_p)++;
        *(*exp_p)++ = q + (s32)pow43_e[v];
        *(*man_p)++ = (s32)pow43_m[v];
    }
}

/* @target 0x883480b4 0x1c4 mp3_dequant_short */
void mp3_dequant_short(const s16 *sfb_w, const s32 *sub_gain, const s32 *sf_s,
                       s32 nz, s32 g_exp, u32 sf_scale) {
    volatile s32 *exp_out = (volatile s32 *)0x44021700;
    volatile s32 *in_val  = (volatile s32 *)0x44000600;
    volatile s32 *man_out = (volatile s32 *)0x44006000;
    volatile u32 *frac_out = (volatile u32 *)0x44004000;
    s32 wg[3] = { g_exp - sub_gain[0] * 8, g_exp - sub_gain[1] * 8, g_exp - sub_gain[2] * 8 };
    s32 sb = 0, pos = 0;

    while (pos < nz) {
        s32 w;
        for (w = 0; w < 3; w++) {
            s32 n = *sfb_w++;
            s32 e = wg[w] - (sf_s[w * 13 + sb] << (sf_scale & 31U));
            dequant_emit_band(n, e, &frac_out, &in_val, &exp_out, &man_out);
            pos += n;
        }
        sb++;
    }
}

/* @target 0x88348278 0x198 mp3_dequant_long */
void mp3_dequant_long(const s16 *sfb_w, const s32 *sf_l, s32 nz, s32 preflag,
                      s32 g_exp, u32 sf_scale) {
    volatile s32 *exp_out = (volatile s32 *)0x44021700;
    volatile s32 *in_val  = (volatile s32 *)0x44000600;
    volatile s32 *man_out = (volatile s32 *)0x44006000;
    volatile u32 *frac_out = (volatile u32 *)0x44004000;
    const s8 *pretab = (const s8 *)0x003a8ccc;
    s32 sb = 0, pos = 0;

    while (pos < nz) {
        s32 n = *sfb_w++;
        s32 e = g_exp - ((sf_l[sb] + preflag * (s32)pretab[sb]) << (sf_scale & 31U));
        dequant_emit_band(n, e, &frac_out, &in_val, &exp_out, &man_out);
        pos += n;
        sb++;
    }
}

/* @target 0x88348410 0x2fc mp3_dequant_mixed */
void mp3_dequant_mixed(const s16 *sfb_w, const s32 *sub_gain, const s32 *sf_l, const s32 *sf_s,
                       s32 nz, s32 preflag, s32 g_exp, u32 sf_scale) {
    volatile s32 *exp_out = (volatile s32 *)0x44021700;
    volatile s32 *in_val  = (volatile s32 *)0x44000600;
    volatile s32 *man_out = (volatile s32 *)0x44006000;
    volatile u32 *frac_out = (volatile u32 *)0x44004000;
    const s8 *pretab = (const s8 *)0x003a8ccc;
    s32 sb = 0, pos = 0;

    while (pos < 36) {
        s32 n = *sfb_w++;
        s32 e = g_exp - ((sf_l[sb] + preflag * (s32)pretab[sb]) << (sf_scale & 31U));
        dequant_emit_band(n, e, &frac_out, &in_val, &exp_out, &man_out);
        pos += n;
        sb++;
    }

    s32 wg[3] = { g_exp - sub_gain[0] * 8, g_exp - sub_gain[1] * 8, g_exp - sub_gain[2] * 8 };
    sb = 3;
    while (pos < nz) {
        s32 w;
        for (w = 0; w < 3; w++) {
            s32 n = *sfb_w++;
            s32 e = wg[w] - (sf_s[w * 13 + sb] << (sf_scale & 31U));
            dequant_emit_band(n, e, &frac_out, &in_val, &exp_out, &man_out);
            pos += n;
        }
        sb++;
    }
}

/* @target 0x8834870c 0x3b4 mp3_parse_mpeg1_scalefactors */
void mp3_parse_mpeg1_scalefactors(u8 *sf_base, const u8 *si, s32 gr, s32 ch, u8 *ctx) {
    const s32 *g = (const s32 *)(si + ch * 0xa0 + gr * 0x48);
    const s32 *scfsi = (const s32 *)(si + ch * 0xa0 + 8);
    u32 *sf_l = (u32 *)(sf_base + ch * 0xf4);
    u32 *sf_s = sf_l + 22;
    s32 comp = g[9];
    s32 slen0 = ((const s8 *)0x003a8c88)[comp];
    s32 slen1 = ((const s8 *)0x003a8c98)[comp];
    s32 i;

    if (g[10] == 0 || g[11] != 2) {
        if (gr == 0) {
            for (i = 0; i < 11; i++) sf_l[i] = mp3_hbuf_get_bits(slen0, ctx);
            for (i = 11; i < 21; i++) sf_l[i] = mp3_hbuf_get_bits(slen1, ctx);
        } else {
            if (scfsi[0] == 0) for (i = 0; i < 6; i++)   sf_l[i] = mp3_hbuf_get_bits(slen0, ctx);
            if (scfsi[1] == 0) for (i = 6; i < 11; i++)  sf_l[i] = mp3_hbuf_get_bits(slen0, ctx);
            if (scfsi[2] == 0) for (i = 11; i < 16; i++) sf_l[i] = mp3_hbuf_get_bits(slen1, ctx);
            if (scfsi[3] == 0) for (i = 16; i < 21; i++) sf_l[i] = mp3_hbuf_get_bits(slen1, ctx);
        }
        sf_l[21] = 0;
    } else {
        if (g[12] == 0) {
            for (i = 0; i < 6; i++) {
                sf_s[i + 0]  = mp3_hbuf_get_bits(slen0, ctx);
                sf_s[i + 13] = mp3_hbuf_get_bits(slen0, ctx);
                sf_s[i + 26] = mp3_hbuf_get_bits(slen0, ctx);
            }
            for (i = 6; i < 12; i++) {
                sf_s[i + 0]  = mp3_hbuf_get_bits(slen1, ctx);
                sf_s[i + 13] = mp3_hbuf_get_bits(slen1, ctx);
                sf_s[i + 26] = mp3_hbuf_get_bits(slen1, ctx);
            }
        } else {
            for (i = 0; i < 8; i++) sf_l[i] = mp3_hbuf_get_bits(slen0, ctx);
            for (i = 3; i < 6; i++) {
                sf_s[i + 0]  = mp3_hbuf_get_bits(slen0, ctx);
                sf_s[i + 13] = mp3_hbuf_get_bits(slen0, ctx);
                sf_s[i + 26] = mp3_hbuf_get_bits(slen0, ctx);
            }
            for (i = 6; i < 12; i++) {
                sf_s[i + 0]  = mp3_hbuf_get_bits(slen1, ctx);
                sf_s[i + 13] = mp3_hbuf_get_bits(slen1, ctx);
                sf_s[i + 26] = mp3_hbuf_get_bits(slen1, ctx);
            }
        }
        sf_s[12] = sf_s[25] = sf_s[38] = 0;
    }

    for (i = 0; i < 39; i++) ((volatile u32 *)0x44025870)[i] = 7;
}

/* @target 0x88348ac0 0x43c mp3_parse_mpeg2_sf_raw */
s32 mp3_parse_mpeg2_sf_raw(const u8 *si, s32 gr, s32 ch, u32 **fr, u8 *ctx) {
    u32 *g = (u32 *)(si + ch * 0xa0 + gr * 0x48);
    u32 comp = g[9];
    s32 blk_idx = (g[11] == 2) ? ((g[12] == 0) ? 1 : 2) : 0;
    u32 mode_ext = fr[0][8];
    s32 is_ch1 = ((mode_ext == 1 || mode_ext == 3) && ch == 1);
    u32 slen[4] = { 0, 0, 0, 0 };
    s32 nr_idx = 0;

    if (!is_ch1) {
        if (comp < 400) {
            slen[0] = (comp >> 4) / 5; slen[1] = (comp >> 4) % 5;
            slen[2] = (comp & 15U) >> 2; slen[3] = comp & 3U;
            nr_idx = 0; g[21] = 0;
        } else if (comp < 500) {
            u32 t = comp - 400;
            slen[0] = (t >> 2) / 5; slen[1] = (t >> 2) % 5; slen[2] = t & 3U;
            nr_idx = 1; g[21] = 0;
        } else if (comp < 512) {
            u32 t = comp - 500;
            slen[0] = t / 3; slen[1] = t % 3;
            nr_idx = 2; g[21] = 1;
        } else {
            return -17;
        }
    } else {
        comp >>= 1;
        if (comp < 180) {
            slen[0] = comp / 36; slen[1] = (comp % 36) / 6; slen[2] = comp % 6;
            nr_idx = 3;
        } else if (comp < 244) {
            u32 t = comp - 180;
            slen[0] = (t >> 4) & 3U; slen[1] = (t >> 2) & 3U; slen[2] = t & 3U;
            nr_idx = 4;
        } else if (comp < 256) {
            u32 t = comp - 244;
            slen[0] = t / 3; slen[1] = t % 3;
            nr_idx = 5;
        } else {
            return -17;
        }
        g[21] = 0;
    }

    u32 *tmp = (u32 *)(ctx + 0x3200);
    s32 i;
    for (i = 0; i < 45; i++) tmp[i] = 0;

    const s8 *nr_tbl = (const s8 *)(0x003a8ce4 + (nr_idx * 3 + blk_idx) * 4);
    const u32 *max_tbl = (const u32 *)0x003a8c10;
    s32 idx = 0;
    for (i = 0; i < 4; i++) {
        s32 j;
        for (j = 0; j < (s32)nr_tbl[i]; j++) {
            tmp[idx] = mp3_hbuf_get_bits((s32)slen[i], ctx);
            ((volatile u32 *)0x44025870)[idx] = max_tbl[slen[i]];
            idx++;
        }
    }
    return 0;
}

/* @target 0x88348efc 0x290 mp3_parse_mpeg2_scalefactors */
s32 mp3_parse_mpeg2_scalefactors(u8 *sf_base, const u8 *si, s32 gr, s32 ch, u32 **fr, u8 *ctx) {
    const s32 *g = (const s32 *)(si + ch * 0xa0 + gr * 0x48);
    s32 ret = mp3_parse_mpeg2_sf_raw(si, gr, ch, fr, ctx);
    if (ret < 0) return ret;

    u32 *sf_l = (u32 *)(sf_base + ch * 0xf4);
    u32 *sf_s = sf_l + 22;
    const u32 *tmp = (const u32 *)(ctx + 0x3200);
    s32 i, w;

    if (g[10] == 0 || g[11] != 2) {
        for (i = 0; i < 21; i++) sf_l[i] = tmp[i];
        sf_l[21] = 0;
    } else if (g[12] == 0) {
        s32 k = 0;
        for (i = 0; i < 12; i++) {
            for (w = 0; w < 3; w++) sf_s[w * 13 + i] = tmp[k++];
        }
        sf_s[12] = sf_s[25] = sf_s[38] = 0;
    } else {
        s32 k = 0;
        for (i = 0; i < 6; i++) sf_l[i] = tmp[k++];
        for (i = 3; i < 12; i++) {
            for (w = 0; w < 3; w++) sf_s[w * 13 + i] = tmp[k++];
        }
        sf_s[12] = sf_s[25] = sf_s[38] = 0;
        volatile u32 *ill = (volatile u32 *)0x44025870;
        for (i = 11; i >= 3; i--) {
            for (w = 2; w >= 0; w--) ill[i * 3 + w] = ill[i * 3 + w - 3];
        }
    }
    return 0;
}

/* @target 0x8834918c 0x524 mp3_huff_decode_sw */
s32 mp3_huff_decode_sw(s32 *dst, s32 count, s32 tbl_idx, u8 *ctx) {
    const u8 *hbuf = ctx + 0x3300;
    u32 bpos = *(u32 *)(ctx + 0x3b4c);
    u32 bit_total = *(u32 *)(ctx + 0x3b44);
    u32 acc, bits_avail, rpos;

    if ((bpos & 1U) == 0) {
        acc = ((u32)hbuf[bpos & 0x7ffU] << 24) | ((u32)hbuf[(bpos + 1) & 0x7ffU] << 16) |
              ((u32)hbuf[(bpos + 2) & 0x7ffU] << 8) | (u32)hbuf[(bpos + 3) & 0x7ffU];
        rpos = bpos + 4;
        bits_avail = 32;
    } else {
        acc = ((u32)hbuf[bpos & 0x7ffU] << 16) | ((u32)hbuf[(bpos + 1) & 0x7ffU] << 8) |
              (u32)hbuf[(bpos + 2) & 0x7ffU];
        rpos = bpos + 3;
        bits_avail = 24;
    }
    if (bit_total & 7U) {
        bits_avail -= (bit_total & 7U);
        acc &= (1U << bits_avail) - 1U;
    }

    const u8 *tbl = *(const u8 **)(0x003abb5c + tbl_idx * 12);
    s32 linbits = *(const s32 *)(0x003abb60 + tbl_idx * 12);
    s32 kind = *(const s32 *)(0x003abb64 + tbl_idx * 12);
    s32 pairs = count >> 1;

    if (kind == 0) {
        while (pairs-- > 0) { *dst++ = 0; *dst++ = 0; }
    } else if (kind == 1) {
        while (pairs-- > 0) {
            if ((s32)bits_avail < (s32)tbl[0] + 2) {
                acc = (acc << 16) | ((u32)hbuf[rpos & 0x7ffU] << 8) | (u32)hbuf[(rpos + 1) & 0x7ffU];
                rpos += 2; bits_avail += 16;
            }
            u32 idx = acc >> (bits_avail - tbl[0]);
            s32 x = tbl[idx * 4 + 5], y = tbl[idx * 4 + 6];
            bits_avail -= tbl[idx * 4 + 7];
            acc -= (acc >> bits_avail) << bits_avail;
            if (x != 0) { bits_avail--; u32 s = acc >> bits_avail; if (s) x = -x; acc -= s << bits_avail; }
            if (y != 0) { bits_avail--; u32 s = acc >> bits_avail; if (s) y = -y; acc -= s << bits_avail; }
            *dst++ = x; *dst++ = y;
        }
    } else if (kind == 2 || kind == 3) {
        while (pairs-- > 0) {
            const u8 *t = tbl;
            u32 idx;
            for (;;) {
                if ((s32)bits_avail < (s32)t[0] + 2) {
                    acc = (acc << 16) | ((u32)hbuf[rpos & 0x7ffU] << 8) | (u32)hbuf[(rpos + 1) & 0x7ffU];
                    rpos += 2; bits_avail += 16;
                }
                bits_avail -= t[0];
                idx = acc >> bits_avail;
                if (t[idx * 4 + 7] != 0) break;
                acc -= idx << bits_avail;
                t += (*(const s32 *)(t + idx * 4 + 4)) * 4;
            }
            bits_avail = (bits_avail + t[0]) - t[idx * 4 + 7];
            s32 x = t[idx * 4 + 5], y = t[idx * 4 + 6];
            acc -= (acc >> bits_avail) << bits_avail;
            if (kind == 3 && x == 15) {
                if ((s32)bits_avail < linbits + 2) {
                    acc = (acc << 16) | ((u32)hbuf[rpos & 0x7ffU] << 8) | (u32)hbuf[(rpos + 1) & 0x7ffU];
                    rpos += 2; bits_avail += 16;
                }
                bits_avail -= (u32)linbits;
                u32 ex = acc >> bits_avail;
                acc -= ex << bits_avail;
                x += (s32)ex;
            }
            if (x != 0) { bits_avail--; u32 s = acc >> bits_avail; if (s) x = -x; acc -= s << bits_avail; }
            if (kind == 3 && y == 15) {
                if ((s32)bits_avail < linbits + 2) {
                    acc = (acc << 16) | ((u32)hbuf[rpos & 0x7ffU] << 8) | (u32)hbuf[(rpos + 1) & 0x7ffU];
                    rpos += 2; bits_avail += 16;
                }
                bits_avail -= (u32)linbits;
                u32 ey = acc >> bits_avail;
                acc -= ey << bits_avail;
                y += (s32)ey;
            }
            if (y != 0) { bits_avail--; u32 s = acc >> bits_avail; if (s) y = -y; acc -= s << bits_avail; }
            *dst++ = x; *dst++ = y;
        }
    } else {
        return -16;
    }

    u32 new_total = bit_total + ((rpos - bpos) * 8U - bits_avail - (bit_total & 7U));
    *(u32 *)(ctx + 0x3b48) = new_total & 7U;
    *(u32 *)(ctx + 0x3b44) = new_total;
    *(u32 *)(ctx + 0x3b4c) = (new_total & 0x3fffU) >> 3;
    return 0;
}

/* @target 0x883496b0 0x144 mp3_huff_decode_hw */
s32 mp3_huff_decode_hw(void *dst, s32 count, const void *tbl, u8 flags, u8 linbits, u8 mode,
                       const u8 *src, s32 *bit_pos, s32 *bit_lim) {
    if (count == 0) return 0;
    if (count < 0) return -15;
    u32 step;
    if (mode == 2) step = 4;
    else if (mode == 4) step = 1;
    else return -9;

    volatile u32 *hw = (volatile u32 *)0x44100000U;
    hw[2] = 1;
    hw[4] = step;
    hw[1] = (u32)count;
    if (mode == 4 && *bit_lim <= 0) hw[1] = 4;

    u32 dst_uc = ((u32)dst & 0x0fffffffU) | 0x40000000U;
    u32 tbl_uc = ((u32)tbl & 0x0fffffffU) | 0x40000000U;
    u32 src_uc = ((u32)src & 0x0fffffffU) | 0x40000000U;

    hw[3]  = mode;
    hw[5]  = linbits;
    hw[6]  = flags;
    hw[9]  = tbl_uc;
    hw[8]  = (u32)(*bit_pos);
    hw[11] = (u32)(*bit_lim);
    hw[7]  = src_uc;
    hw[12] = dst_uc;
    hw[15] = 0;
    hw[0]  = 0x000202c1U;

    while (hw[0] & 1U) {}

    u32 end_ptr = hw[12];
    s32 decoded = (s32)(end_ptr - dst_uc) >> 2;
    if ((hw[0] & 2U) || decoded < 0) {
        hw[0] &= ~2U;
        return -9;
    }
    *bit_pos = (s32)hw[8];
    return decoded;
}

static s32 mp3_huff_region(s32 *dst, s32 count, s32 tbl_idx, u8 *ctx) {
    const void *hw_tbl = ((const void *const *)0x003abcf4)[tbl_idx * 2];
    if (hw_tbl == 0) {
        return mp3_huff_decode_sw(dst, count, tbl_idx, ctx);
    }
    const u8 *meta = (const u8 *)(0x003abcf8 + tbl_idx * 8);
    s32 bpos = *(s32 *)(ctx + 0x3b48);
    s32 blim = (0x800 - *(s32 *)(ctx + 0x3b4c)) * 8;
    s32 n = mp3_huff_decode_hw(dst, count, hw_tbl, meta[0], meta[1], meta[2],
                               ctx + 0x3300 + *(s32 *)(ctx + 0x3b4c), &bpos, &blim);
    if (n < 0) return -9;
    mp3_helper_46f00(bpos - *(s32 *)(ctx + 0x3b48), 1, ctx);
    if (bpos >= blim) {
        if (n > count) return -15;
        bpos = *(s32 *)(ctx + 0x3b48);
        blim = (0x800 - *(s32 *)(ctx + 0x3b4c)) * 8;
        s32 n2 = mp3_huff_decode_hw(dst + n, count - n, hw_tbl, meta[0], meta[1], meta[2],
                                    ctx + 0x3300 + *(s32 *)(ctx + 0x3b4c), &bpos, &blim);
        if (n2 < 0) return -9;
        mp3_helper_46f00(bpos - *(s32 *)(ctx + 0x3b48), 1, ctx);
    }
    return 0;
}

/* @target 0x883497f4 0x874 mp3_huffman_decode */
s32 mp3_huffman_decode(u32 **fr, const u8 *si, s32 ch, s32 gr, s32 part2_start, s32 sfb,
                       s32 *nz_out, u8 *ctx) {
    const s32 *g = (const s32 *)(si + ch * 0xa0 + gr * 0x48);
    s32 r1, r2;
    if (g[10] == 0 || g[11] != 2) {
        r1 = *(const s16 *)(0x003a9d66 + (sfb * 0x25 + g[19]) * 2);
        r2 = *(const s16 *)(0x003a9d68 + (sfb * 0x25 + g[19] + g[20]) * 2);
    } else {
        if (g[12] == 0) {
            r1 = *(const s16 *)(0x003a9d98 + sfb * 0x4a) * 3;
        } else if (fr[0][0] == 1) {
            r1 = *(const s16 *)(0x003a9d66 + (sfb * 0x25 + g[19]) * 2);
        } else {
            r1 = *(const s16 *)(0x003a9d70 + sfb * 0x4a) +
                 (*(const s16 *)(0x003a9d9a + sfb * 0x4a) - *(const s16 *)(0x003a9d98 + sfb * 0x4a)) * 2;
        }
        r2 = 576;
    }

    s32 big_vals = g[7] * 2;
    if (big_vals > 576) return -15;
    if (r2 > big_vals) r2 = big_vals;
    if (r1 > big_vals) r1 = big_vals;
    s32 reg0 = r1, reg1 = r2 - r1, reg2 = big_vals - r2;
    s32 *spec = (s32 *)0x44006f00;

    if (reg0 > 0) { s32 e = mp3_huff_region(spec, reg0, g[13], ctx); if (e < 0) return e; }
    if (reg1 > 0) { s32 e = mp3_huff_region(spec + r1, reg1, g[14], ctx); if (e < 0) return e; }
    if (reg2 > 0) { s32 e = mp3_huff_region(spec + r2, reg2, g[15], ctx); if (e < 0) return e; }

    /* Count1 quad region */
    s32 part23_len = g[6];
    s32 rem_bits = part23_len - ((s32)mp3_helper_46c94(ctx) - part2_start);
    s32 q_tbl = g[23] + 32;
    s32 q_cnt = 0;
    u32 max_q = (u32)(576 - big_vals);

    if (big_vals < 576 && rem_bits > 0) {
        const void *hw_tbl = ((const void *const *)0x003abcf4)[q_tbl * 2];
        const u8 *meta = (const u8 *)(0x003abcf8 + q_tbl * 8);
        s32 bpos = *(s32 *)(ctx + 0x3b48);
        s32 blim = (0x800 - *(s32 *)(ctx + 0x3b4c)) * 8;
        s32 target_lim = bpos + rem_bits - 1;
        if (target_lim > blim) {
            if ((s32)(max_q & ~3U) < 0) return -15;
            q_cnt = mp3_huff_decode_hw(spec + big_vals, (s32)(max_q & ~3U), hw_tbl, meta[0], meta[1], meta[2],
                                       ctx + 0x3300 + *(s32 *)(ctx + 0x3b4c), &bpos, &blim);
            if (q_cnt < 0) return -9;
            mp3_helper_46f00(bpos - *(s32 *)(ctx + 0x3b48), 1, ctx);
            if (bpos >= blim) {
                bpos = *(s32 *)(ctx + 0x3b48);
                blim = bpos + (part23_len - ((s32)mp3_helper_46c94(ctx) - part2_start)) - 1;
                u32 rem_q = (max_q - (u32)q_cnt) & ~3U;
                if ((s32)rem_q < 0) return -15;
                s32 q2 = mp3_huff_decode_hw(spec + big_vals + q_cnt, (s32)rem_q, hw_tbl, meta[0], meta[1], meta[2],
                                            ctx + 0x3300 + *(s32 *)(ctx + 0x3b4c), &bpos, &blim);
                if (q2 < 0) return -9;
                mp3_helper_46f00(bpos - *(s32 *)(ctx + 0x3b48), 1, ctx);
                q_cnt += q2;
            }
        } else {
            if ((s32)(max_q & ~3U) < 0) return -15;
            blim = target_lim;
            q_cnt = mp3_huff_decode_hw(spec + big_vals, (s32)(max_q & ~3U), hw_tbl, meta[0], meta[1], meta[2],
                                       ctx + 0x3300 + *(s32 *)(ctx + 0x3b4c), &bpos, &blim);
            if (q_cnt < 0) return -9;
            mp3_helper_46f00(bpos - *(s32 *)(ctx + 0x3b48), 1, ctx);
        }
    }

    s32 total = big_vals + q_cnt;
    u32 cur_bit = mp3_helper_46c94(ctx);
    if (cur_bit > (u32)(part2_start + part23_len)) {
        total -= 4;
        mp3_hbuf_rewind_bits(cur_bit - (u32)(part2_start + part23_len), ctx);
    }
    cur_bit = mp3_helper_46c94(ctx);
    if (cur_bit < (u32)(part2_start + part23_len)) {
        mp3_hbuf_get_bits((part2_start + part23_len) - (s32)cur_bit, ctx);
    }
    if (total > 576) return -15;
    *nz_out = total;
    if (total < 576) {
        vme_cmd_21((u32)(0x1bc0 + total), 576 - total);
        jpeg_csc_helper_209b4();
    }
    return 0;
}

/* @target 0x8834a068 0x48c mp3_vme_hybrid_imdct */
void mp3_vme_hybrid_imdct(s32 ch, const s32 *gr, u8 *ctx) {
    u8 *prev = ctx + ch * 0x900;
    s32 block_type = gr[5];
    s32 win_switch = gr[4];
    s32 mixed = gr[6];

    me_vme_bus_enable();
    vme_dma_load_c(0x003b41acU, 0, 0x69); jpeg_csc_helper_209b4(); vme_cmd_18_sync();
    vme_dma_load_c(0x003b4350U, 0, 0x69); jpeg_csc_helper_209b4(); jpeg_csc_helper_209d0(); vme_cmd_18_sync();
    vme_dma_load_c(0x003b44f4U, 0, 0x69); jpeg_csc_helper_209b4(); jpeg_csc_helper_209d0(); vme_cmd_18_sync();
    vme_dma_load_c(0x003b4698U, 0, 0x69); jpeg_csc_helper_209b4(); jpeg_csc_helper_209d0(); vme_cmd_18_sync();
    jpeg_csc_helper_209d0(); vme_cmd_08();

    me_dcache_writeback_range(prev, 0x900);
    vme_dma_load_a(prev, 0x240, 0x240); jpeg_csc_helper_209b4();

    mp3_vme_hw_4a91c(); vme_cmd_18_sync();
    vme_dma_load_c(0x003b44f4U, 0, 0x69); jpeg_csc_helper_209b4(); mp3_vme_hw_4a940(); jpeg_csc_helper_209d0(); vme_cmd_18_sync();
    vme_dma_load_c(0x003b4350U, 0, 0x69); jpeg_csc_helper_209b4(); mp3_vme_hw_4a964(); jpeg_csc_helper_209d0(); vme_cmd_18_sync();
    vme_dma_load_c(0x003b41acU, 0, 0x69); jpeg_csc_helper_209b4(); mp3_vme_hw_4a988(); jpeg_csc_helper_209d0(); vme_cmd_18_sync();
    jpeg_csc_helper_209d0(); vme_cmd_08();

    mp3_vme_imdct_block(block_type);
    if (win_switch != 0 && mixed != 0) {
        vme_dma_load_c(0x003b32e8U, 0, 0x69); jpeg_csc_helper_209b4(); vme_cmd_18_sync();
        vme_dma_load_c(0x003b3b1cU, 0, 0x69); jpeg_csc_helper_209b4(); jpeg_csc_helper_209d0(); vme_cmd_18_sync();
        jpeg_csc_helper_209d0(); vme_cmd_08();
    }

    vme_dma_load_c(0x003b3e64U, 0, 0x69); jpeg_csc_helper_209b4(); vme_cmd_18_sync();
    vme_dma_load_c(0x003b4008U, 0, 0x69); jpeg_csc_helper_209b4(); jpeg_csc_helper_209d0(); vme_cmd_18_sync();
    jpeg_csc_helper_209d0(); vme_cmd_08();

    vme_dma_load_c(0x003b483cU, 0, 0x69); jpeg_csc_helper_209b4(); vme_cmd_18_sync();
    vme_dma_load_c(0x003b49e0U, 0, 0x69); jpeg_csc_helper_209b4(); jpeg_csc_helper_209d0(); vme_cmd_18_sync();
    vme_dma_load_c(0x003b4b84U, 0, 0x69); jpeg_csc_helper_209b4(); jpeg_csc_helper_209d0(); vme_cmd_18_sync();
    vme_dma_load_c(0x003b4d28U, 0, 0x69); jpeg_csc_helper_209b4(); jpeg_csc_helper_209d0(); vme_cmd_18_sync();
    jpeg_csc_helper_209d0(); vme_cmd_08();

    vme_dma_load_b(prev, 0x240, 0x240); jpeg_csc_helper_209b4();
    me_dcache_invalidate_range(prev, 0x900);

    mp3_vme_hw_4aa3c(); vme_cmd_18_sync();
    vme_dma_load_c(0x003b4b84U, 0, 0x69); jpeg_csc_helper_209b4(); mp3_vme_hw_4aa0c(); jpeg_csc_helper_209d0(); vme_cmd_18_sync();
    vme_dma_load_c(0x003b49e0U, 0, 0x69); jpeg_csc_helper_209b4(); mp3_vme_hw_4a9dc(); jpeg_csc_helper_209d0(); vme_cmd_18_sync();
    vme_dma_load_c(0x003b483cU, 0, 0x69); jpeg_csc_helper_209b4(); mp3_vme_hw_4a9ac(); jpeg_csc_helper_209d0(); vme_cmd_18_sync();
    jpeg_csc_helper_209d0(); vme_cmd_08();
    me_vme_bus_disable();
}

/* @target 0x8834a4f4 0x398 mp3_vme_imdct_block */
void mp3_vme_imdct_block(s32 block_type) {
    if (block_type == 0) {
        vme_dma_load_c(0x003b3144U, 0, 0x69); jpeg_csc_helper_209b4(); vme_cmd_18_sync();
        vme_dma_load_c(0x003b3978U, 0, 0x69); jpeg_csc_helper_209b4();
    } else if (block_type == 2) {
        vme_cmd_21(0x0090, 0x120); jpeg_csc_helper_209b4();
        vme_cmd_21(0x0890, 0x120); jpeg_csc_helper_209b4();
        vme_cmd_21(0x1090, 0x120); jpeg_csc_helper_209b4();
        vme_cmd_21(0x1890, 0x120); jpeg_csc_helper_209b4();

        vme_dma_load_c(0x003b348cU, 0, 0x69); jpeg_csc_helper_209b4(); vme_cmd_18_sync();
        vme_dma_load_c(0x003b3cc0U, 0, 0x69); jpeg_csc_helper_209b4(); jpeg_csc_helper_209d0(); vme_cmd_18_sync();
        vme_dma_load_c(0x003b3630U, 0, 0x69); jpeg_csc_helper_209b4(); jpeg_csc_helper_209d0(); vme_cmd_18_sync();
        vme_dma_load_c(0x003b37d4U, 0, 0x69); jpeg_csc_helper_209b4(); jpeg_csc_helper_209d0(); vme_cmd_18_sync();

        vme_dma_load_c(0x003b348cU, 0, 0x69); jpeg_csc_helper_209b4(); mp3_vme_hw_4a8a0(1); jpeg_csc_helper_209d0(); vme_cmd_18_sync();
        vme_dma_load_c(0x003b3cc0U, 0, 0x69); jpeg_csc_helper_209b4(); jpeg_csc_helper_209d0(); vme_cmd_18_sync();
        vme_dma_load_c(0x003b3630U, 0, 0x69); jpeg_csc_helper_209b4(); mp3_vme_hw_4a8c4(0x9c); jpeg_csc_helper_209d0(); vme_cmd_18_sync();
        vme_dma_load_c(0x003b37d4U, 0, 0x69); jpeg_csc_helper_209b4(); mp3_vme_hw_4a8f0(0x9c); jpeg_csc_helper_209d0(); vme_cmd_18_sync();

        vme_dma_load_c(0x003b348cU, 0, 0x69); jpeg_csc_helper_209b4(); mp3_vme_hw_4a8a0(2); jpeg_csc_helper_209d0(); vme_cmd_18_sync();
        vme_dma_load_c(0x003b3cc0U, 0, 0x69); jpeg_csc_helper_209b4(); jpeg_csc_helper_209d0(); vme_cmd_18_sync();
        vme_dma_load_c(0x003b3630U, 0, 0x69); jpeg_csc_helper_209b4(); mp3_vme_hw_4a8c4(0xa2); jpeg_csc_helper_209d0(); vme_cmd_18_sync();
        vme_dma_load_c(0x003b37d4U, 0, 0x69); jpeg_csc_helper_209b4(); mp3_vme_hw_4a8f0(0xa2);
    } else {
        vme_dma_load_c(0x003b3144U, 0, 0x69); jpeg_csc_helper_209b4(); vme_cmd_18_sync();
        vme_dma_load_c(0x003b3978U, 0, 0x69); jpeg_csc_helper_209b4();
        mp3_vme_hw_4a88c((block_type == 1) ? 0x2a4U : 0x2d4U);
    }
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();
    vme_cmd_08();
}

/* @target 0x8834aa6c 0xb4 mp3_vme_clear_sram */
void mp3_vme_clear_sram(void) {
    vme_cmd_21(0x0000, 0x800); jpeg_csc_helper_209b4();
    vme_cmd_21(0x0800, 0x800); jpeg_csc_helper_209b4();
    vme_cmd_21(0x1000, 0x800); jpeg_csc_helper_209b4();
    vme_cmd_21(0x1800, 0x800); jpeg_csc_helper_209b4();
    vme_cmd_21(0x8000, 0x800); jpeg_csc_helper_209b4();
    vme_cmd_21(0x8800, 0x800); jpeg_csc_helper_209b4();
    vme_cmd_21(0x9000, 0x800); jpeg_csc_helper_209b4();
    vme_cmd_21(0x9800, 0x800); jpeg_csc_helper_209b4();
}

/* @target 0x8834ab20 0x678 mp3_vme_load_tables */
void mp3_vme_load_tables(void) {
    const u32 *cos144 = (const u32 *)0x003b1e34;
    const u32 *cos128 = (const u32 *)0x003b2074;
    s32 i, j;

    *(volatile u32 *)0x44027fdc = 0x5a827aU;

    /* IMDCT windows into 0x44020a00.. */
    for (i = 0; i < 36; i++) ((volatile u32 *)0x44020a00)[i] = cos144[(0x6d + i * 2) % 144];
    for (i = 0; i < 18; i++) ((volatile u32 *)0x44020a90)[i] = cos144[(0x6d + i * 2) % 144];
    for (i = 0; i < 6;  i++) ((volatile u32 *)0x44020ad8)[i] = 0x400000U;
    for (i = 0; i < 6;  i++) ((volatile u32 *)0x44020af0)[i] = cos144[(0x93 + i * 6) % 144];
    for (i = 0; i < 6;  i++) ((volatile u32 *)0x44020b08)[i] = 0;
    for (i = 0; i < 12; i++) ((volatile u32 *)0x44020b20)[i] = cos144[(0x6f + i * 6) % 144];
    for (i = 0; i < 6;  i++) ((volatile u32 *)0x44020b50)[i] = 0;
    for (i = 0; i < 6;  i++) ((volatile u32 *)0x44020b68)[i] = cos144[(0x6f + i * 6) % 144];
    for (i = 0; i < 6;  i++) ((volatile u32 *)0x44020b80)[i] = 0x400000U;
    for (i = 0; i < 18; i++) ((volatile u32 *)0x44020b98)[i] = cos144[(0x91 + i * 2) % 144];

    /* 36-point and 12-point IMDCT cosine matrices */
    for (i = 0; i < 36; i++) {
        volatile u32 *row = (volatile u32 *)(0x44024e50U + (u32)i * 0x48U);
        s32 step = 0x13 + i * 2;
        s32 ang = step;
        for (j = 0; j < 18; j++, ang += step * 2) row[j] = cos144[ang % 144];
    }
    for (i = 0; i < 12; i++) {
        volatile u32 *row = (volatile u32 *)(0x44020be0U + (u32)i * 0x18U);
        s32 step = 0x15 + i * 6;
        s32 ang = step;
        for (j = 0; j < 6; j++, ang += step * 2) row[j] = cos144[ang % 144];
    }

    /* Antialias butterflies */
    for (i = 0; i < 8; i++) {
        ((volatile u32 *)0x44025fe0)[i] = ((const u32 *)0x003a952c)[i];
        ((volatile u32 *)0x44027fe0)[i] = ((const u32 *)0x003a954c)[i];
    }

    /* 64x32 synthesis DCT matrix across 4 VME banks */
    for (i = 0; i < 64; i += 4) {
        s32 base = (i >> 2) * 32;
        s32 a0 = i + 16, a1 = i + 17, a2 = i + 18, a3 = i + 19;
        s32 s0 = a0 * 2, s1 = a1 * 2, s2 = a2 * 2, s3 = a3 * 2;
        for (j = 0; j < 32; j++) {
            ((volatile u32 *)0x44020000)[base + j] = cos128[a0 % 128]; a0 += s0;
            ((volatile u32 *)0x44022000)[base + j] = cos128[a1 % 128]; a1 += s1;
            ((volatile u32 *)0x44024000)[base + j] = cos128[a2 % 128]; a2 += s2;
            ((volatile u32 *)0x44026000)[base + j] = cos128[a3 % 128]; a3 += s3;
        }
    }

    /* 512-tap synthesis polyphase window across 4 VME banks */
    const u32 *win = (const u32 *)0x003a8d2c;
    for (i = 0; i < 32; i += 4) {
        s32 base = (i >> 2) * 16;
        const u32 *w = win + i;
        for (j = 0; j < 16; j++, w += 32) {
            ((volatile u32 *)0x44020800)[base + j] = w[0];
            ((volatile u32 *)0x44022800)[base + j] = w[1];
            ((volatile u32 *)0x44024800)[base + j] = w[2];
            ((volatile u32 *)0x44026800)[base + j] = w[3];
        }
    }
}

/* @target 0x8834b198 0x10 mp3_frame_init */
void mp3_frame_init(u32 *fr, u32 hdr) {
    fr[0] = hdr;
    fr[2] = 0xffffffffU;
}
