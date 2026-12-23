#include "me_types.h"

extern void me_bus_clk_enable(void);
extern void me_bus_clk_disable(void);
extern void me_vme_bus_enable(void);
extern void me_vme_bus_disable(void);
extern void me_dcache_writeback_range(void *addr, u32 size);
extern void me_dcache_invalidate_range(void *addr, u32 size);
extern void jpeg_csc_helper_209b4(void);
extern void jpeg_csc_helper_209d0(void);
extern void vme_dma_load_c(u32 src, u32 vme_addr, u32 count);
extern void vme_dma_stride_c(u32 dst, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5, u32 a6, u32 a7);
extern void vme_dma_2d_c(void *dst, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5, u32 a6, u32 a7);
extern void vme_cmd_18_sync(void);
extern void vme_cmd_08(void);

extern s32 me_cmd_mp3_get_param_b(const u32 *hdr, s32 *out);
extern s32 me_cmd_mp3_init(const u32 *hdr, s32 *out);
extern void mp3_fn_4b1a8(void *bs, const void *buf);
extern void mp3_helper_4b1c4(void *bs);
extern void mp3_helper_4b198(void *fr, void *hdr);
extern u32 mp3_helper_46b68(void *bs);
extern u32 mp3_helper_46adc(void *bs);
extern u32 mp3_fn_46af8(void *bs, u32 n);
extern u32 mp3_helper_46c94(u8 *ctx);
extern void mp3_helper_46ebc(s32 n, u8 *ctx);
extern void mp3_helper_46edc(s32 n, u8 *ctx);
extern void mp3_fn_46a60(void *fr, void *sfb);
extern void mp3_fn_4aa6c(void);
extern void mp3_fn_4ab20(void);
extern s32 mp3_fn_48efc(void *sf, void *si, s32 gr, s32 ch, void *fr, u8 *ctx);
extern void mp3_fn_4870c(void *sf, void *si, s32 gr, s32 ch, u8 *ctx);
extern s32 mp3_fn_497f4(void *fr, void *si, s32 ch, s32 gr, u32 part2_start, u32 sfb, s32 *nz_out, u8 *ctx);
extern void mp3_fn_47dac(void *sf, void *gr_info, s32 ch, u32 sfb, s32 nz);
extern s32 mp3_fn_4b4f8(void *sf, void *gr0, void *gr1, void *fr, u32 sfb);
extern void mp3_fn_4b304(void *gr_info, u32 sfb, s32 ch);
extern void mp3_fn_4c7fc(void *gr_info);
extern void mp3_fn_4a068(s32 ch, void *gr_info, u8 *ctx);
extern void mp3_fn_4c58c(s32 ch, u8 *ctx);
extern void mp3_fn_4b1d0(void *pcm_out, s32 gr, s32 ch, s32 nch, u32 stride);

s32 mp3_find_sync(void *bs, u32 sync, u32 bits, s32 max_bytes);
u32 mp3_hbuf_get_bits(s32 n, u8 *ctx);
void mp3_hbuf_append(s32 nbytes, u32 *bs, u8 *ctx);
s32 mp3_decode_frame_inner(const void *in, u32 max_search, void *out, u32 *nch_out, s32 *ngr_out, u8 *ctx);
void mp3_vme_subband_synth(void);
s32 mp3_parse_hdr_bits(void *bs, u32 **fr, s32 is_mpeg25);
s32 mp3_parse_side_info(void *bs, u32 *si, u32 **fr);
s32 mp3_calc_main_data_bytes(u32 **fr);
s32 mp3_frame_setup(const void *in, void *bs, u32 **fr, u8 *hdr, u32 *nch_out, u32 *ngr_out,
                    void *sfb, s32 *si, u32 *nch_ret, u32 *ngr_ret, u32 max_search, u8 *ctx);

/* @target 0x88346258 0x218 me_cmd_mp3_parse_header */
s32 me_cmd_mp3_parse_header(const void *in, s32 *bit_off, u32 *hdr, u8 *ctx) {
    u8 bs[32];
    s32 max_search = *(s32 *)(ctx + 0x3b60);
    mp3_fn_4b1a8(bs, in);
    mp3_helper_4b1c4(bs);

    *bit_off = -1;
    s32 i;
    for (i = 0; i < 12; i++) hdr[i] = 0xffffffffU;
    if (max_search < 0) return -21;

    s32 sync = mp3_find_sync(bs, 0xfffU, 12, max_search);
    if (sync == 0) return -2;
    *bit_off = (s32)mp3_helper_46b68(bs) - 12;
    if (sync != 1 && sync != 2) return -2;

    u32 ver = mp3_helper_46adc(bs);
    hdr[0] = (sync == 2) ? 2U : ver;
    hdr[1] = 4U - mp3_fn_46af8(bs, 2);
    hdr[2] = (mp3_helper_46adc(bs) == 0) ? 1U : 0U;
    hdr[3] = mp3_fn_46af8(bs, 4);
    hdr[4] = mp3_fn_46af8(bs, 2);
    hdr[5] = mp3_helper_46adc(bs);
    hdr[6] = mp3_helper_46adc(bs);
    hdr[7] = mp3_fn_46af8(bs, 2);
    hdr[8] = mp3_fn_46af8(bs, 2);
    hdr[9] = mp3_helper_46adc(bs);
    hdr[10] = mp3_helper_46adc(bs);
    hdr[11] = mp3_fn_46af8(bs, 2);

    if (hdr[1] != 3) return -3;
    if (hdr[0] >= 3) return -10;
    if (hdr[3] - 1U >= 14U) return -4;
    if (hdr[4] >= 3) return -5;
    if (hdr[11] >= 4) return -6;
    if (hdr[7] >= 4) return -11;
    if (hdr[8] >= 4) return -12;
    return 0;
}

/* @target 0x883464ec 0xf8 me_cmd_mp3_reset */
s32 me_cmd_mp3_reset(const u32 *hdr, s32 *sr_idx_out) {
    *sr_idx_out = -1;
    if (hdr[0] > 2) return -10;
    if (hdr[4] > 2) return -5;
    u16 sr = ((const u16 *)0x003a8c34)[hdr[0] * 4 + hdr[4]];
    s32 idx;
    switch (sr) {
    case 48000: idx = 0; break;
    case 24000: idx = 1; break;
    case 12000: idx = 2; break;
    case 32000: idx = 3; break;
    case 16000: idx = 4; break;
    case 8000:  idx = 5; break;
    case 22050: idx = 6; break;
    case 11025: idx = 7; break;
    case 44100: idx = 8; break;
    default: return -5;
    }
    *sr_idx_out = idx;
    return 0;
}

/* @target 0x8834665c 0xfc me_cmd_mp3_set_param */
s32 me_cmd_mp3_set_param(const u32 *hdr, s32 *frame_bytes_out) {
    s32 ver_flag, bitrate;
    *frame_bytes_out = -1;
    if (me_cmd_mp3_get_param_b(hdr, &ver_flag) < 0) return -10;
    if (me_cmd_mp3_init(hdr, &bitrate) < 0) return -4;
    if (hdr[0] >= 3 || (s32)hdr[4] < 0 || hdr[4] > 2) return -5;
    u16 sr = ((const u16 *)0x003a8c34)[hdr[0] * 4 + hdr[4]];
    if (sr == 0) return -5;
    if (hdr[5] >= 2) return -22;
    s32 mult = (ver_flag == 1) ? 144000 : 72000;
    *frame_bytes_out = (bitrate * mult) / (s32)sr + (s32)hdr[5];
    return 0;
}

/* @target 0x883467a4 0x1b0 me_cmd_mp3_decode_frame */
s32 me_cmd_mp3_decode_frame(u8 *ctx) {
    me_bus_clk_enable();
    *(u32 *)(ctx + 0x3b60) = 0x5a0;
    *(u32 *)(ctx + 0x3b58) = 0x40;
    *(u32 *)(ctx + 0x3b5c) = 1;
    *(u32 *)(ctx + 0x3b54) = 0x40;
    *(u32 *)(ctx + 0x3b40) = 0;
    *(u32 *)(ctx + 0x3b44) = 0;
    *(u32 *)(ctx + 0x3b50) = 0;
    *(u32 *)(ctx + 0x3b48) = 0;
    *(u32 *)(ctx + 0x3b4c) = 0;
    *(u32 *)(ctx + 0x3b64) = 0;

    *(volatile u32 *)0x44020000 = 0;
    me_dcache_writeback_range(ctx + 0x3300, 0x80a);
    vme_dma_stride_c((u32)(ctx + 0x3300), 0x8000, 0x80a, 1, 0, 0, 0, 0xffff);
    jpeg_csc_helper_209b4();
    me_dcache_invalidate_range(ctx + 0x3300, 0x80a);

    me_dcache_writeback_range(ctx, 0x1200);
    vme_dma_2d_c(ctx, 0x8000, 0x480, 1, 0, 0, 0, 0xffff);
    jpeg_csc_helper_209b4();
    me_dcache_invalidate_range(ctx, 0x1200);

    me_dcache_writeback_range(ctx + 0x1200, 0x2000);
    vme_dma_2d_c(ctx + 0x1200, 0x8000, 0x800, 1, 0, 0, 0, 0xffff);
    jpeg_csc_helper_209b4();
    me_dcache_invalidate_range(ctx + 0x1200, 0x2000);

    me_dcache_writeback_range(ctx + 0x3200, 0xd8);
    vme_dma_stride_c((u32)(ctx + 0x3200), 0x8000, 0x36, 1, 0, 0, 0, 0xffff);
    jpeg_csc_helper_209b4();
    me_dcache_invalidate_range(ctx + 0x3200, 0xd8);

    mp3_fn_4aa6c();
    mp3_fn_4ab20();
    me_bus_clk_disable();
    return 0;
}

/* @target 0x88346988 0xd8 mp3_decode_frame_api */
s32 mp3_decode_frame_api(const void *in, void *out, u32 *nch_out, s32 *ngr_out,
                         u32 *bytes_out, s32 *samples_out, u8 *ctx) {
    me_bus_clk_enable();
    mp3_fn_4ab20();
    s32 ret = mp3_decode_frame_inner(in, *(u32 *)(ctx + 0x3b60), out, nch_out, ngr_out, ctx);
    *bytes_out = *(u32 *)(ctx + 0x3b64);
    if (ret == 0) {
        *samples_out = (*ngr_out) * 0x480;
    } else {
        *bytes_out = 0;
        *samples_out = 0;
        *nch_out = 0xffffffffU;
        *ngr_out = -1;
    }
    me_bus_clk_disable();
    return ret;
}

/* @target 0x88346b70 0x124 mp3_find_sync */
s32 mp3_find_sync(void *bs, u32 sync, u32 bits, s32 max_bytes) {
    u32 pos = mp3_helper_46b68(bs);
    if (pos & 7U) mp3_fn_46af8(bs, 8U - (pos & 7U));
    u32 start = mp3_helper_46b68(bs);
    u32 val = mp3_fn_46af8(bs, bits);
    u32 mask = (1U << (bits & 31U)) - 1U;
    u32 masked;
    for (;;) {
        masked = val & mask;
        if (masked == sync || masked == 0xffeU) break;
        if (mp3_helper_46b68(bs) - start >= (u32)(max_bytes << 3)) break;
        val = (val << 8) | mp3_fn_46af8(bs, 8);
    }
    if (mp3_helper_46b68(bs) - start >= (u32)(max_bytes << 3)) return 0;
    return (masked == sync) ? 1 : 2;
}

/* @target 0x88346c9c 0x80 mp3_hbuf_get_bits */
u32 mp3_hbuf_get_bits(s32 n, u8 *ctx) {
    if (n == 0) return 0;
    u32 bit = *(u32 *)(ctx + 0x3b48);
    *(s32 *)(ctx + 0x3b44) += n;
    u32 byte_pos = *(u32 *)(ctx + 0x3b4c);
    u8 b0 = ctx[0x3300 + byte_pos];
    u8 b1 = ctx[0x3301 + byte_pos];
    u8 b2 = ctx[0x3302 + byte_pos];
    u32 nb = bit + (u32)n;
    *(u32 *)(ctx + 0x3b4c) = (byte_pos + (nb >> 3)) & 0x7ffU;
    *(u32 *)(ctx + 0x3b48) = nb & 7U;
    u32 v = ((((u32)b0 << bit) & 0xffU) << (8U - bit)) + (u32)b1;
    return ((v << 8) + (u32)b2) >> (24U - nb);
}

/* @target 0x88346d1c 0x120 mp3_hbuf_append */
void mp3_hbuf_append(s32 nbytes, u32 *bs, u8 *ctx) {
    s32 wpos = *(s32 *)(ctx + 0x3b40);
    const u8 *src = (const u8 *)bs[0] + bs[3];
    s32 i;
    if (0x800 - wpos < nbytes) {
        s32 first = 0x800 - wpos;
        s32 rest = nbytes - first;
        for (i = 0; i < first; i++) ctx[0x3300 + wpos + i] = src[i];
        for (i = 0; i < rest; i++) ctx[0x3300 + i] = src[first + i];
        *(s32 *)(ctx + 0x3b40) = rest;
    } else {
        for (i = 0; i < nbytes; i++) ctx[0x3300 + wpos + i] = src[i];
        *(s32 *)(ctx + 0x3b40) = wpos + nbytes;
    }
    for (i = 0; i < 10; i++) ctx[0x3b00 + i] = ctx[0x3300 + i];
    bs[3] += (u32)nbytes;
    bs[1] += (u32)(nbytes * 8);
}

/* @target 0x88346e3c 0x80 mp3_hbuf_rewind_bits */
void mp3_hbuf_rewind_bits(u32 n, u8 *ctx) {
    u32 bit = *(u32 *)(ctx + 0x3b48);
    s32 diff = (s32)bit - (s32)n;
    *(u32 *)(ctx + 0x3b44) -= n;
    if (bit < n) {
        s32 ad = (diff < 0) ? -diff : diff;
        *(s32 *)(ctx + 0x3b48) = (8 - (ad % 8)) % 8;
        *(u32 *)(ctx + 0x3b4c) -= ((n - bit - 1U) >> 3) + 1U;
    } else {
        *(s32 *)(ctx + 0x3b48) = diff;
    }
}

/* @target 0x88346f3c 0x320 mp3_decode_frame_inner */
s32 mp3_decode_frame_inner(const void *in, u32 max_search, void *out, u32 *nch_out,
                           s32 *ngr_out, u8 *ctx) {
    u8 sf_buf[496];
    u8 si_buf[336];
    u8 bs[32];
    u32 *fr[8];
    u8 hdr[48];
    s32 nz_max[4];
    u32 nch = 0, ngr = 0;
    u32 sfb = 0;

    s32 ret = mp3_frame_setup(in, bs, fr, hdr, nch_out, (u32 *)ngr_out, &sfb, (s32 *)si_buf,
                              &nch, &ngr, max_search, ctx);
    if (ret < 0) return ret;

    s32 gr, ch;
    for (gr = 0; gr < (s32)ngr; gr++) {
        for (ch = 0; ch < (s32)nch; ch++) {
            u32 part2_start = mp3_helper_46c94(ctx);
            if (fr[0][0] == 0 || fr[0][0] == 2) {
                ret = mp3_fn_48efc(sf_buf, si_buf, gr, ch, fr, ctx);
                if (ret < 0) return ret;
            } else {
                mp3_fn_4870c(sf_buf, si_buf, gr, ch, ctx);
            }
            me_dcache_writeback_range(ctx + 0x3300, 0x80a);
            ret = mp3_fn_497f4(fr, si_buf, ch, gr, part2_start, sfb, &nz_max[ch], ctx);
            if (ret < 0) return ret;
            if (nz_max[ch] > 575) nz_max[ch] = 575;
            mp3_fn_47dac(sf_buf, si_buf + 0x18 + ch * 0xa0 + gr * 0x48, ch, sfb, nz_max[ch]);
            if (ch == 0) {
                volatile u32 *d = (volatile u32 *)0x44000f00;
                s32 i;
                for (i = 0; i < 576; i++) d[i] = d[i + 0x800];
            }
        }

        ret = mp3_fn_4b4f8(sf_buf, si_buf + 0x18 + gr * 0x48, si_buf + 0xb8 + gr * 0x48, fr, sfb);
        if (ret < 0) return ret;

        for (ch = 0; ch < (s32)nch; ch++) {
            u8 *gr_info = si_buf + 0x18 + gr * 0x48 + ch * 0xa0;
            mp3_fn_4b304(gr_info, sfb, ch);
            mp3_fn_4c7fc(gr_info);
            s32 k = 575;
            volatile s32 *sp = (volatile s32 *)0x440017fc;
            while (k >= 0 && *sp-- == 0) k--;
            nz_max[ch] = k;
            mp3_fn_4a068(ch, gr_info, ctx);
            *(volatile u32 *)0x44002000 = 0xffffffffU;
            mp3_vme_subband_synth();
            mp3_fn_4c58c(ch, ctx);
            mp3_fn_4b1d0(out, gr, ch, (s32)nch, *(u32 *)(ctx + 0x3b5c));
        }
    }
    return 0;
}

/* @target 0x8834725c 0xb0 mp3_vme_subband_synth */
void mp3_vme_subband_synth(void) {
    me_vme_bus_enable();
    vme_dma_load_c(0x003b2280U, 0, 0x69); jpeg_csc_helper_209b4(); vme_cmd_18_sync();
    vme_dma_load_c(0x003b2424U, 0, 0x69); jpeg_csc_helper_209b4(); jpeg_csc_helper_209d0(); vme_cmd_18_sync();
    vme_dma_load_c(0x003b25c8U, 0, 0x69); jpeg_csc_helper_209b4(); jpeg_csc_helper_209d0(); vme_cmd_18_sync();
    jpeg_csc_helper_209d0();
    vme_cmd_08();
    me_vme_bus_disable();
}

/* @target 0x8834730c 0x16c mp3_parse_hdr_bits */
s32 mp3_parse_hdr_bits(void *bs, u32 **fr, s32 is_mpeg25) {
    u32 *h = fr[0];
    u32 ver = mp3_helper_46adc(bs);
    h[0] = is_mpeg25 ? 2U : ver;
    h[1] = 4U - mp3_fn_46af8(bs, 2);
    h[2] = (mp3_helper_46adc(bs) == 0) ? 1U : 0U;
    h[3] = mp3_fn_46af8(bs, 4);
    h[4] = mp3_fn_46af8(bs, 2);
    h[5] = mp3_helper_46adc(bs);
    h[6] = mp3_helper_46adc(bs);
    h[7] = mp3_fn_46af8(bs, 2);
    h[8] = mp3_fn_46af8(bs, 2);
    h[9] = mp3_helper_46adc(bs);
    h[10] = mp3_helper_46adc(bs);
    h[11] = mp3_fn_46af8(bs, 2);

    if (h[1] != 3) return -3;
    if (h[0] >= 3) return -10;
    if (h[3] - 1U >= 14U) return -4;
    if (h[4] >= 3) return -5;
    if (h[11] >= 4) return -6;
    if (h[7] >= 5) return -11;
    if (h[8] >= 5) return -12;
    return 0;
}

/* @target 0x88347478 0x524 mp3_parse_side_info */
s32 mp3_parse_side_info(void *bs, u32 *si, u32 **fr) {
    s32 nch = (s32)fr[3];
    u32 ver = fr[0][0];
    s32 ch, gr, i;

    if (ver == 0 || ver == 2) {
        si[0] = mp3_fn_46af8(bs, 8);
        si[1] = mp3_fn_46af8(bs, (nch == 1) ? 1U : 2U);
        for (ch = 0; ch < nch; ch++) {
            u32 *g = si + ch * 0x28;
            g[6]  = mp3_fn_46af8(bs, 12);
            g[7]  = mp3_fn_46af8(bs, 9);
            g[8]  = mp3_fn_46af8(bs, 8);
            g[9]  = mp3_fn_46af8(bs, 9);
            g[10] = mp3_helper_46adc(bs);
            if (g[10] == 0) {
                for (i = 0; i < 3; i++) g[13 + i] = mp3_fn_46af8(bs, 5);
                g[19] = mp3_fn_46af8(bs, 4);
                g[20] = mp3_fn_46af8(bs, 3);
                g[11] = 0;
            } else {
                g[11] = mp3_fn_46af8(bs, 2);
                g[12] = mp3_helper_46adc(bs);
                for (i = 0; i < 2; i++) g[13 + i] = mp3_fn_46af8(bs, 5);
                for (i = 0; i < 3; i++) g[16 + i] = mp3_fn_46af8(bs, 3);
                if (g[11] == 0) return -7;
                g[19] = (g[11] == 2 && g[12] == 0) ? 8U : 7U;
                g[20] = 20U - g[19];
            }
            g[22] = mp3_helper_46adc(bs);
            g[23] = mp3_helper_46adc(bs);
        }
    } else {
        si[0] = mp3_fn_46af8(bs, 9);
        si[1] = mp3_fn_46af8(bs, (nch == 1) ? 5U : 3U);
        for (ch = 0; ch < nch; ch++) {
            for (i = 0; i < 4; i++) si[2 + ch * 40 + i] = mp3_helper_46adc(bs);
        }
        for (gr = 0; gr < 2; gr++) {
            for (ch = 0; ch < nch; ch++) {
                u32 *g = si + gr * 0x12 + ch * 0x28;
                g[6]  = mp3_fn_46af8(bs, 12);
                g[7]  = mp3_fn_46af8(bs, 9);
                g[8]  = mp3_fn_46af8(bs, 8);
                g[9]  = mp3_fn_46af8(bs, 4);
                g[10] = mp3_helper_46adc(bs);
                if (g[10] == 0) {
                    for (i = 0; i < 3; i++) g[13 + i] = mp3_fn_46af8(bs, 5);
                    g[19] = mp3_fn_46af8(bs, 4);
                    g[20] = mp3_fn_46af8(bs, 3);
                    g[11] = 0;
                } else {
                    g[11] = mp3_fn_46af8(bs, 2);
                    g[12] = mp3_helper_46adc(bs);
                    for (i = 0; i < 2; i++) g[13 + i] = mp3_fn_46af8(bs, 5);
                    for (i = 0; i < 3; i++) g[16 + i] = mp3_fn_46af8(bs, 3);
                    if (g[11] == 0) return -7;
                    g[19] = (g[11] == 2 && g[12] == 0) ? 8U : 7U;
                    g[20] = 20U - g[19];
                }
                g[21] = mp3_helper_46adc(bs);
                g[22] = mp3_helper_46adc(bs);
                g[23] = mp3_helper_46adc(bs);
            }
        }
    }
    return 0;
}

/* @target 0x8834799c 0x118 mp3_calc_main_data_bytes */
s32 mp3_calc_main_data_bytes(u32 **fr) {
    const u32 *h = fr[0];
    s32 ver = (s32)h[0];
    s32 br = ((const s16 *)0x003a8c4c)[(ver % 2) * 15 + h[3]];
    s32 sr = ((const u16 *)0x003a8c34)[ver * 4 + h[4]];
    s32 frame = (br * 144000) / sr;
    s32 n;
    if (ver == 0 || ver == 2) {
        n = frame / 2 - ((fr[3] == (u32 *)1) ? 9 : 17);
    } else {
        n = frame - ((fr[3] == (u32 *)1) ? 17 : 32);
    }
    n += (h[5] != 0) ? 1 : 0;
    n -= (h[2] != 0) ? 6 : 4;
    return n;
}

/* @target 0x88347ab4 0x2f8 mp3_frame_setup */
s32 mp3_frame_setup(const void *in, void *bs, u32 **fr, u8 *hdr, u32 *nch_out, u32 *ngr_out,
                    void *sfb, s32 *si, u32 *nch_ret, u32 *ngr_ret, u32 max_search, u8 *ctx) {
    mp3_fn_4b1a8(bs, in);
    mp3_helper_4b198(fr, hdr);
    s32 sync = mp3_find_sync(bs, 0xfffU, 12, (s32)max_search);
    if (sync != 1 && sync != 2) return -2;

    s32 ret = mp3_parse_hdr_bits(bs, fr, (sync == 2) ? 1 : 0);
    if (ret < 0) return ret;

    const u32 *h = fr[0];
    s32 ver = (s32)h[0];
    s32 mult = (ver == 1) ? 144000 : 72000;
    s32 br = ((const s16 *)0x003a8c4c)[(ver % 2) * 15 + h[3]];
    s32 sr = ((const u16 *)0x003a8c34)[ver * 4 + h[4]];
    *(s32 *)(ctx + 0x3b64) = (br * mult) / sr + (s32)h[5];

    mp3_fn_46a60(fr, sfb);
    *nch_ret = (u32)fr[3];
    *ngr_ret = (h[0] == 0 || h[0] == 2) ? 1U : 2U;
    *ngr_out = *ngr_ret;
    *nch_out = *nch_ret;

    if (*(u32 *)(hdr + 8) != 0) mp3_fn_46af8(bs, 16);

    ret = mp3_parse_side_info(bs, (u32 *)si, fr);
    if (ret < 0) return ret;

    s32 main_bytes = mp3_calc_main_data_bytes(fr);
    mp3_hbuf_append(main_bytes, (u32 *)bs, ctx);

    u32 bits = mp3_helper_46c94(ctx);
    u32 used_bytes = bits >> 3;
    if (bits & 7U) {
        mp3_hbuf_get_bits((s32)(8U - (bits & 7U)), ctx);
        used_bytes++;
    }

    s32 avail = *(s32 *)(ctx + 0x3b50);
    s32 skip = (avail - (s32)used_bytes) - si[0];
    if (used_bytes > 0x800U) {
        avail -= 0x800;
        *(s32 *)(ctx + 0x3b50) = avail;
        mp3_helper_46ebc(0x800, ctx);
    }
    *(s32 *)(ctx + 0x3b50) = avail + main_bytes;
    if (skip < 0) return -8;
    mp3_helper_46edc(skip, ctx);
    return 0;
}
