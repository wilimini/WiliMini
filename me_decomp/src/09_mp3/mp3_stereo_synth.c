#include "me_types.h"

extern void me_vme_bus_enable(void);
extern void me_vme_bus_disable(void);
extern void me_dcache_writeback_range(void *addr, u32 size);
extern void me_dcache_invalidate_range(void *addr, u32 size);
extern void jpeg_csc_helper_209b4(void);
extern void jpeg_csc_helper_209d0(void);
extern void vme_dma_load_c(u32 src, u32 vme_addr, u32 count);
extern void vme_dma_2d_a(void *src, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5, u32 a6, u32 a7);
extern void vme_dma_2d_c(void *dst, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5, u32 a6, u32 a7);
extern void vme_dma_2d_d(u32 dst, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5, u32 a6, u32 a7);
extern void vme_cmd_18_sync(void);
extern void vme_cmd_08(void);
extern void vme_cmd_21(u32 vme_addr, s32 count);

void mp3_reorder_short(const s32 *gr, s32 sfb, s32 ch);
void mp3_vme_set_ms_regs(void);
void mp3_build_is_sfb_map(const u8 *sf, const s16 *sfb_w, s32 mode, u8 *is_pos_out, s32 *sf_out);
void mp3_mpeg2_is_ratios(s32 pos, s32 scale_idx, u32 *lr_out);
s32 mp3_intensity_stereo_setup(s32 is_mpeg2, const u8 *sf, const s32 *gr0, const s32 *gr1, u8 *is_pos, s32 sfb);
void mp3_vme_poly_step_a(s32 sb, u32 vme_off);
void mp3_vme_poly_step_b(s32 sb, u32 vme_off);
void mp3_antialias_mixed_prep(void);

/* @target 0x8834b1a8 0x1c mp3_bs_init */
void mp3_bs_init(u32 *bs, u32 buf) {
    bs[0] = buf;
    bs[1] = 0;
    bs[2] = 0x5a0;
    bs[3] = 0;
    *(u8 *)(bs + 4) = 0;
}

/* @target 0x8834b1c4 0xc mp3_bs_reset */
void mp3_bs_reset(u8 *bs) {
    bs[0x10] = 0;
    *(u32 *)(bs + 0x0c) = 0;
}

/* @target 0x8834b1d0 0x134 mp3_pcm_dma_out */
void mp3_pcm_dma_out(u8 *out, s32 gr, s32 ch, s32 nch, s32 stride) {
    u8 *base = out + gr * 0x900;
    me_dcache_writeback_range(base, 0x900);
    vme_dma_2d_d((u32)(out + (gr * 0x480 + stride * ch) * 2), 0x200, (u32)stride,
                 (u32)(0x240 / stride), (u32)(stride << 1), 0x800, 1, 4);
    jpeg_csc_helper_209b4();
    if (nch == 1) {
        vme_dma_2d_d((u32)(out + (gr * 0x480 + stride) * 2), 0x200, (u32)stride,
                     (u32)(0x240 / stride), (u32)(stride << 1), 0x800, 1, 4);
        jpeg_csc_helper_209b4();
    }
    me_dcache_invalidate_range(base, 0x900);
}

/* @target 0x8834b304 0x9c mp3_reorder_dispatch */
void mp3_reorder_dispatch(const s32 *gr, s32 sfb, s32 ch) {
    if (gr[4] == 0 || gr[5] != 2) {
        me_vme_bus_enable();
        vme_dma_load_c((ch == 0) ? 0x003b4eccU : 0x003b5070U, 0, 0x69);
        jpeg_csc_helper_209b4();
        vme_cmd_18_sync();
        jpeg_csc_helper_209d0();
        vme_cmd_08();
        me_vme_bus_disable();
    } else {
        mp3_reorder_short(gr, sfb, ch);
    }
}

/* @target 0x8834b3a0 0x158 mp3_reorder_short */
void mp3_reorder_short(const s32 *gr, s32 sfb, s32 ch) {
    volatile u32 *dst_base = (volatile u32 *)0x44000600;
    volatile u32 *src_base = (volatile u32 *)((ch == 0) ? 0x44004f00U : 0x44006f00U);
    u32 band, idx;
    s32 w;

    if (gr[6] == 0) {
        w = *(const s16 *)(0x003a9d94 + sfb * 0x4a);
        idx = 0;
        band = 0;
    } else {
        s32 i;
        for (i = 0; i < 36; i++) dst_base[i] = src_base[i];
        w = *(const s16 *)(0x003a969a + sfb * 0x32);
        idx = 36;
        band = 3;
    }

    const s16 *w_tbl = (const s16 *)(0x003a9688 + (s32)band * 6 + sfb * 200);
    const s16 *o_tbl = (const s16 *)(0x003a9d92 + (s32)band * 2 + sfb * 0x4a);
    while (band < 13) {
        volatile u32 *d = dst_base + idx;
        volatile u32 *s = src_base + idx;
        s32 k;
        for (k = 0; k < w; k++) {
            d[k * 3 + 0] = s[k];
            d[k * 3 + 1] = s[k + w];
            d[k * 3 + 2] = s[k + w * 2];
        }
        o_tbl++;
        w_tbl += 3;
        band++;
        idx = (u32)(*o_tbl * 3);
        w = *w_tbl;
    }
}

/* @target 0x8834b4f8 0x3a4 mp3_stereo_process */
s32 mp3_stereo_process(const u8 *sf, const s32 *gr0, const s32 *gr1, u32 **fr, s32 sfb) {
    u8 is_pos[576];
    const u32 *hdr = fr[0];
    s32 nch = (s32)fr[3];
    u32 is_on = (hdr[7] == 1) ? (hdr[8] & 1U) : 0U;
    u32 ms_on = (hdr[7] == 1) ? ((hdr[8] & 3U) >> 1) : 0U;
    s32 bound = 0;

    if (nch == 2 && is_on != 0) {
        bound = mp3_intensity_stereo_setup((hdr[0] == 0 || hdr[0] == 2) ? 1 : 0, sf, gr0, gr1, is_pos, sfb);
        if (bound < 0) return -14;
    }

    if (nch != 2) {
        me_vme_bus_enable();
        vme_dma_load_c(0x003b58a4U, 0, 0x69);
        jpeg_csc_helper_209b4();
        vme_cmd_18_sync();
        jpeg_csc_helper_209d0();
        vme_cmd_08();
        me_vme_bus_disable();
        return 0;
    }

    if (is_on != 0) {
        volatile u32 *out_l = (volatile u32 *)0x44004f00;
        volatile u32 *out_r = (volatile u32 *)0x44006f00;
        volatile s32 *is_flag = (volatile s32 *)0x44026a00;
        s32 i;
        if (ms_on == 0) {
            me_vme_bus_enable();
            vme_dma_load_c(0x003b555cU, 0, 0x69);
            jpeg_csc_helper_209b4(); vme_cmd_18_sync(); jpeg_csc_helper_209d0(); vme_cmd_08();
            me_vme_bus_disable();
            volatile u32 *in_l = (volatile u32 *)0x44000f00;
            volatile u32 *in_r = (volatile u32 *)0x44002f00;
            for (i = 0; i < bound; i++) { out_l[i] = in_l[i]; out_r[i] = in_r[i]; }
            for (i = bound; i < 576; i++) {
                if (is_flag[i] == (s32)(s8)is_pos[i]) { out_l[i] = in_l[i]; out_r[i] = in_r[i]; }
            }
        } else {
            me_vme_bus_enable();
            vme_dma_load_c(0x003b5700U, 0, 0x69); jpeg_csc_helper_209b4();
            mp3_vme_set_ms_regs();
            vme_cmd_18_sync();
            vme_dma_load_c(0x003b53b8U, 0, 0x69); jpeg_csc_helper_209b4(); jpeg_csc_helper_209d0();
            vme_cmd_18_sync(); jpeg_csc_helper_209d0(); vme_cmd_08();
            me_vme_bus_disable();
            volatile u32 *ms_l = (volatile u32 *)0x44000600;
            volatile u32 *ms_r = (volatile u32 *)0x44002600;
            for (i = 0; i < bound; i++) { out_l[i] = ms_l[i]; out_r[i] = ms_r[i]; }
            for (i = bound; i < 576; i++) {
                if (is_flag[i] == (s32)(s8)is_pos[i]) { out_l[i] = ms_l[i]; out_r[i] = ms_r[i]; }
            }
        }
        return 0;
    }

    me_vme_bus_enable();
    vme_dma_load_c(ms_on ? 0x003b5214U : 0x003b5700U, 0, 0x69);
    jpeg_csc_helper_209b4();
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();
    vme_cmd_08();
    me_vme_bus_disable();
    return 0;
}

/* @target 0x8834b89c 0x1c mp3_vme_set_ms_regs */
void mp3_vme_set_ms_regs(void) {
    *(volatile u32 *)0x440f8144 = 0x84060180U;
    *(volatile u32 *)0x440f818c = 0x84060180U;
}

/* @target 0x8834b8b8 0x2b4 mp3_build_is_sfb_map */
void mp3_build_is_sfb_map(const u8 *sf, const s16 *sfb_w, s32 mode, u8 *is_pos_out, s32 *sf_out) {
    volatile const s32 *illegal = (volatile const s32 *)0x44025870;
    s32 pos = 0, idx = 0, sb = 0, win = 0;

    if (mode == 1) {
        while (pos < 36) {
            s32 w = *sfb_w++;
            sf_out[idx] = *(const s32 *)(sf + 0xf4 + idx * 4);
            s32 k;
            for (k = 0; k < w; k++) is_pos_out[pos + k] = (u8)illegal[idx];
            pos += w;
            idx++;
        }
        sb = 3;
        while (pos < 576) {
            s32 w = *sfb_w++;
            sf_out[idx] = *(const s32 *)(sf + 0x14c + (win * 13 + sb) * 4);
            s32 k;
            for (k = 0; k < w; k++) is_pos_out[pos + k] = (u8)illegal[sb * 3 + win];
            pos += w;
            idx++;
            if (++win == 3) { win = 0; sb++; }
        }
    } else if (mode == 2) {
        while (pos < 576) {
            s32 w = *sfb_w++;
            sf_out[idx] = *(const s32 *)(sf + 0xf4 + idx * 4);
            s32 k;
            for (k = 0; k < w; k++) is_pos_out[pos + k] = (u8)illegal[idx];
            pos += w;
            idx++;
        }
    } else {
        while (pos < 576) {
            s32 w = *sfb_w++;
            sf_out[idx] = *(const s32 *)(sf + 0x14c + (win * 13 + sb) * 4);
            s32 k;
            for (k = 0; k < w; k++) is_pos_out[pos + k] = (u8)illegal[sb * 3 + win];
            pos += w;
            idx++;
            if (++win == 3) { win = 0; sb++; }
        }
    }
}

/* @target 0x8834bb6c 0xa0 mp3_mpeg2_is_ratios */
void mp3_mpeg2_is_ratios(s32 pos, s32 scale_idx, u32 *lr_out) {
    const u32 *tbl = (const u32 *)0x003a9568;
    if (pos == 0) {
        lr_out[0] = 0x400000U;
        lr_out[1] = 0x400000U;
    } else if (pos & 1) {
        lr_out[0] = tbl[scale_idx * 30 + (pos + 1) / 2];
        lr_out[1] = 0x400000U;
    } else {
        lr_out[0] = 0x400000U;
        lr_out[1] = tbl[scale_idx * 30 + pos / 2];
    }
}

/* @target 0x8834bc0c 0x980 mp3_intensity_stereo_setup */
s32 mp3_intensity_stereo_setup(s32 is_mpeg2, const u8 *sf, const s32 *gr0, const s32 *gr1,
                               u8 *is_pos, s32 sfb) {
    s32 sf_arr[44];
    s32 win_sfb[3];
    s32 win_bound[4] = { 0, 0, 0, 0 };
    win_sfb[0] = *(const s32 *)0x003b2274;
    win_sfb[1] = *(const s32 *)0x003b2278;
    win_sfb[2] = *(const s32 *)0x003b227c;

    s32 mixed_off = is_mpeg2 ? 6 : 8;
    u32 scale_idx = is_mpeg2 ? (((u32)gr1[3] & 1U) ^ 1U) : 0U;
    s32 max_idx = 0x26;
    s32 is_mixed_zero = 0;
    s32 cur_idx = 0;
    s32 rem_lines = 576;
    s32 line_pos = 576;
    s32 bound = 0;
    const s16 *w_tbl;
    volatile const s32 *ch1_spec = (volatile const s32 *)0x44006f00;
    volatile const s32 *illegal = (volatile const s32 *)0x44025870;

    if (gr0[4] == 0 || gr0[5] != 2) {
        w_tbl = (const s16 *)(0x003a965c + sfb * 0xc8);
        mp3_build_is_sfb_map(sf, w_tbl, 2, is_pos, sf_arr);
        bound = 0;
    } else {
        s32 mode;
        if (gr0[6] == 0) {
            mode = 3;
            w_tbl = (const s16 *)(0x003a9688 + sfb * 0xc8);
        } else {
            max_idx = ((const s32 *)0x003a8ca8)[sfb];
            w_tbl = (const s16 *)(0x003a96d6 + sfb * 0xc8);
            mode = 1;
            rem_lines = 540;
        }
        mp3_build_is_sfb_map(sf, w_tbl, mode, is_pos, sf_arr);

        s32 idx = max_idx;
        s32 win = 2;
        do {
            s32 w = w_tbl[idx];
            line_pos -= w;
            rem_lines -= w;
            if (win_bound[win] == 0) {
                s32 k;
                for (k = 0; k < w; k++) {
                    if (ch1_spec[line_pos + k] != 0) {
                        win_bound[win] = line_pos + w;
                        win_bound[3] = line_pos + w;
                        sf_arr[idx] = illegal[idx];
                        if ((u32)(max_idx - idx - 3) < 3U) sf_arr[idx + 3] = illegal[idx];
                        cur_idx = idx + 1;
                        win_sfb[win] = (gr0[6] == 0) ? (idx / 3 + 1) : ((idx - mixed_off) / 3 + 4);
                        break;
                    }
                }
            } else {
                sf_arr[idx] = illegal[idx];
            }
            win = (win == 0) ? 2 : (win - 1);
            idx--;
        } while (rem_lines > 0);

        bound = win_bound[3];
        if (bound != 0 && (win_bound[0] == 0 || win_bound[1] == 0 || win_bound[2] == 0)) {
            win_bound[3] = 1;
            cur_idx = idx + 1;
            bound = (gr0[6] != 0) ? 36 : 0;
        }
    }

    s32 start_line = bound;
    if (win_bound[3] == 0) {
        s32 last_nz = line_pos - 1;
        while (last_nz >= 0 && ch1_spec[last_nz] == 0) last_nz--;
        s32 sfb_cnt = 0;
        start_line = 0;
        if (last_nz >= 0) {
            while (start_line <= last_nz) {
                start_line += w_tbl[sfb_cnt++];
            }
            bound = start_line;
        }
        win_sfb[0] = win_sfb[1] = win_sfb[2] = sfb_cnt;
        cur_idx = sfb_cnt;
        if (gr0[4] != 0 && gr0[5] == 2 && gr0[6] != 0) is_mixed_zero = 1;
    }

    if (start_line > 0) {
        vme_cmd_21(0x85c0, start_line); jpeg_csc_helper_209b4();
        vme_cmd_21(0x8dc0, start_line); jpeg_csc_helper_209b4();
    }

    /* Fill high-band boundary scale factors */
    if (gr0[4] == 0 || gr0[5] != 2) {
        s32 k = *(const s16 *)(0x003a9d64 + (sfb * 0x25 + 21) * 2);
        if (win_sfb[0] < 21) {
            sf_arr[21] = sf_arr[20];
            for (; k < 576; k++) is_pos[k] = (u8)(*(volatile const s32 *)0x440258c0);
        } else if (win_sfb[0] == 21) {
            sf_arr[21] = 0;
            for (; k < 576; k++) is_pos[k] = 1;
        }
    } else {
        const s16 *sb_short = (const s16 *)(0x003a9d92 + (sfb * 0x25 + 12) * 2);
        s32 base_k = sb_short[0] * 3;
        s32 step_k = sb_short[1] - sb_short[0];
        s32 w;
        for (w = 0; w < 3; w++) {
            s32 k = base_k + w * step_k;
            s32 target_idx = (gr0[6] == 0) ? (36 + w) : (max_idx - 2 + w);
            if (win_sfb[w] < 12) {
                sf_arr[target_idx] = sf_arr[target_idx - 3];
                for (; k < 576; k++) is_pos[k] = (u8)(*(volatile const s32 *)(0x440258f4 + w * 4));
            } else if (win_sfb[w] == 12) {
                sf_arr[target_idx] = 0;
                for (; k < 576; k++) is_pos[k] = 1;
            } else if (gr0[6] != 0 && k < 576) {
                sf_arr[target_idx] = (s8)is_pos[575];
            }
        }
    }

    /* Write per-line IS ratios into VME buffers */
    volatile s32 *flag_out = (volatile s32 *)0x44026a00 + start_line;
    volatile u32 *l_ratio  = (volatile u32 *)0x44021700 + start_line;
    volatile u32 *r_ratio  = (volatile u32 *)0x44023700 + start_line;
    while (start_line < 576) {
        s32 pos = sf_arr[cur_idx];
        if ((!is_mpeg2 && pos > 7) || (is_mpeg2 && pos > 31)) return -14;
        s32 w = w_tbl[cur_idx++];
        u32 lr[2];
        if (!is_mpeg2) {
            lr[0] = ((const u32 *)0x003aa01c)[pos];
            lr[1] = ((const u32 *)0x003aa03c)[pos];
        } else {
            mp3_mpeg2_is_ratios(pos, (s32)scale_idx, lr);
        }
        s32 k;
        for (k = 0; k < w; k++) {
            flag_out[k] = pos;
            l_ratio[k] = lr[0];
            r_ratio[k] = lr[1];
        }
        start_line += w;
        flag_out += w;
        l_ratio += w;
        r_ratio += w;
    }

    if (gr0[4] != 0 && gr0[5] == 2 && (!is_mixed_zero || gr0[6] == 0)) {
        s32 w;
        for (w = 0; w < 3; w++) {
            s32 b;
            const s16 *sb_short = (const s16 *)(0x003a9d92 + sfb * 0x4a);
            for (b = 0; b < win_sfb[w]; b++) {
                s32 wlen = sb_short[b + 1] - sb_short[b];
                s32 base = sb_short[b] * 3 + w * wlen;
                s32 k;
                for (k = 0; k < wlen; k++) {
                    ((volatile s32 *)0x44026a00)[base + k] = (s8)is_pos[base + k];
                }
            }
        }
    }
    return bound;
}

/* @target 0x8834c58c 0x1bc mp3_vme_polyphase_synth */
void mp3_vme_polyphase_synth(s32 ch, u8 *ctx) {
    u8 *vbuf = ctx + 0x1200 + ch * 0x1000;
    me_vme_bus_enable();
    vme_dma_load_c(0x003b5a48U, 0, 0x69); jpeg_csc_helper_209b4(); vme_cmd_18_sync();
    vme_dma_load_c(0x003b5becU, 0, 0x69); jpeg_csc_helper_209b4(); jpeg_csc_helper_209d0(); vme_cmd_08();
    vme_dma_load_c(0x003b5d90U, 0, 0x69); jpeg_csc_helper_209b4(); vme_cmd_08();

    me_dcache_writeback_range(vbuf, 0x1000);
    vme_dma_2d_a(vbuf, 0, 0x400, 1, 0, 0x800, 1, 4);
    jpeg_csc_helper_209b4();

    u32 off = (*(u32 *)(ctx + 0x3b54 + ch * 4) - 0x10U) & 0xffU;
    mp3_vme_poly_step_b(0, off);
    s32 sb;
    for (sb = 0; sb < 18; sb++) {
        vme_cmd_18_sync();
        mp3_vme_poly_step_a(sb, off);
        *(u32 *)(ctx + 0x3b54 + ch * 4) = off;
        off = (off - 0x10U) & 0xffU;
        jpeg_csc_helper_209d0();
        vme_cmd_18_sync();
        mp3_vme_poly_step_b(sb + 1, off);
        jpeg_csc_helper_209d0();
    }

    me_dcache_writeback_range(vbuf, 0x1000);
    vme_dma_2d_c(vbuf, 0, 0x400, 1, 0, 0x800, 1, 4);
    jpeg_csc_helper_209b4();
    me_dcache_invalidate_range(vbuf, 0x1000);
    me_vme_bus_disable();
}

/* @target 0x8834c748 0x70 mp3_vme_poly_step_a */
void mp3_vme_poly_step_a(s32 sb, u32 vme_off) {
    u32 b4 = (u32)(sb * 8) - 0x7ef9fe00U;
    u32 ac = vme_off + 0x06020000U;
    *(volatile u32 *)0x440f809c = 0x870000ffU; *(volatile u32 *)0x440f80ac = ac;
    *(volatile u32 *)0x440f80b0 = 0x00630000U; *(volatile u32 *)0x440f80b4 = b4;
    *(volatile u32 *)0x440f80e4 = 0x870000ffU; *(volatile u32 *)0x440f80f4 = ac;
    *(volatile u32 *)0x440f80f8 = 0x00630000U; *(volatile u32 *)0x440f80fc = b4;
    *(volatile u32 *)0x440f812c = 0x870000ffU; *(volatile u32 *)0x440f813c = ac;
    *(volatile u32 *)0x440f8140 = 0x00630000U; *(volatile u32 *)0x440f8144 = b4;
    *(volatile u32 *)0x440f8174 = 0x870000ffU; *(volatile u32 *)0x440f8184 = ac;
    *(volatile u32 *)0x440f8188 = 0x00630000U; *(volatile u32 *)0x440f818c = b4;
}

/* @target 0x8834c7b8 0x44 mp3_vme_poly_step_b */
void mp3_vme_poly_step_b(s32 sb, u32 vme_off) {
    u32 c9 = (u32)(sb * 16) - 0x7bfffe00U;
    u32 b4 = vme_off - 0x7bfa0000U;
    *(volatile u32 *)0x440f809c = c9; *(volatile u32 *)0x440f80b4 = b4;
    *(volatile u32 *)0x440f80e4 = c9; *(volatile u32 *)0x440f80fc = b4;
    *(volatile u32 *)0x440f812c = c9; *(volatile u32 *)0x440f8144 = b4;
    *(volatile u32 *)0x440f8174 = c9; *(volatile u32 *)0x440f818c = b4;
}

/* @target 0x8834c7fc 0x234 mp3_antialias */
void mp3_antialias(const s32 *gr) {
    me_vme_bus_enable();
    vme_dma_load_c(0x003bd1c0U, 0, 0x69); jpeg_csc_helper_209b4();
    vme_cmd_18_sync(); jpeg_csc_helper_209d0(); vme_cmd_08();
    me_vme_bus_disable();

    if (gr[4] != 0 && gr[5] == 2) {
        if (gr[6] == 0) return;
        mp3_antialias_mixed_prep();
        me_vme_bus_enable();
        vme_dma_load_c(0x003bc7e8U, 0, 0x69); jpeg_csc_helper_209b4();
        vme_cmd_18_sync(); jpeg_csc_helper_209d0(); vme_cmd_08();
        me_vme_bus_disable();
        s32 i;
        for (i = 0; i < 8; i++) {
            ((volatile u32 *)0x44000f44)[-i] = ((volatile u32 *)0x44000600)[i];
        }
        for (i = 0; i < 8; i++) {
            ((volatile u32 *)0x44000f48)[i] = ((volatile u32 *)0x44002600)[i];
        }
        return;
    }

    static const u32 aa_stages[5] = {
        0x003bc98cU, 0x003bcb30U, 0x003bccd4U, 0x003bce78U, 0x003bd01cU
    };
    me_vme_bus_enable();
    vme_dma_load_c(aa_stages[0], 0, 0x69); jpeg_csc_helper_209b4(); vme_cmd_18_sync();
    s32 s;
    for (s = 1; s < 5; s++) {
        vme_dma_load_c(aa_stages[s], 0, 0x69);
        jpeg_csc_helper_209b4(); jpeg_csc_helper_209d0();
        vme_cmd_18_sync();
    }
    jpeg_csc_helper_209d0();
    vme_cmd_08();
    me_vme_bus_disable();
}

/* @target 0x8834ca30 0x50 mp3_antialias_mixed_prep */
void mp3_antialias_mixed_prep(void) {
    volatile u32 *rev = (volatile u32 *)0x44000644;
    volatile u32 *fwd = (volatile u32 *)0x44000648;
    volatile u32 *dst0 = (volatile u32 *)0x44004600;
    volatile u32 *dst1 = (volatile u32 *)0x44006600;
    s32 i;
    for (i = 0; i < 8; i++) {
        dst0[i] = rev[-i];
        dst1[i] = fwd[i];
    }
}
