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
extern void vme_dma_raw_b(u32 val, u32 vme_addr, s32 count);
extern void vme_cmd_18_sync(void);
extern void vme_cmd_21(u32 vme_addr, s32 count);

extern u32 atrac3_vlc_decode_coeffs(const s32 *vlc, s32 *out, s32 count, const u8 *bs, u32 *bitpos, u8 *su);
extern void atrac3_fn_36bb4(s32 *buf, s32 count, u32 scale);
extern s32 atrac3_fn_38cf4(s32 peak);
extern void atrac3_vme_hw_37e1c(u32 vme_off);
extern void atrac3_vme_hw_37e40(u32 vme_off, s32 sh);
extern void atrac3_vme_hw_37ea4(u32 vme_off, s32 sh);
extern void atrac3_vme_hw_37f08(u32 vme_off, s32 sh);
extern void atrac3_vme_hw_37f6c(u32 vme_off, s32 sh);
extern void atrac3_vme_hw_374e8(void);

void atrac3_vme_set_gain_reg_a(s32 shift, s32 ch, u32 band);
void atrac3_vme_set_unity_gain(void);
void atrac3_vme_set_gain_reg_b(s32 shift, s32 ch, u32 band);
void atrac3_build_gain_envelope(const s32 *prev_g, const s32 *cur_g, u32 *out_prev, u32 *out_cur);
void atrac3_vme_imdct_band(u32 a0, s32 *exp_out, u32 vme_off, s32 *exp_in, u32 a4, s32 rev, s32 ch, s32 band);
s32 atrac3_vme_band_peak(u32 count, u32 vme_off, s32 idx);

static inline u32 bs_get_bits(const u8 *bs, u32 *bitpos, u32 n) {
    u32 pos = *bitpos;
    const u8 *p = bs + (pos >> 3);
    u32 v = ((((u32)p[0] << 8) | p[1]) << (pos & 7U) & 0xffffU) >> (16U - n);
    *bitpos = pos + n;
    return v;
}

/* @target 0x88335c0c 0xd78 atrac3_decode_sound_unit */
u32 atrac3_decode_sound_unit(u32 *su, const u8 *bs, u32 dst_vme, u32 *bitpos, u8 *ctx) {
    u32 tonal_mask[4];
    u32 sf_idx[32];
    s32 spec_buf[1024];

    *bitpos = 0;
    s32 ch = (s32)su[0xd0];
    u32 *cfg = (u32 *)su[0x82];

    if (su[0xce] == 1) {
        u8 *g = (u8 *)su[ch];
        *(u32 *)(g + 0x134) = bs_get_bits(bs, bitpos, 4);
        s32 i;
        for (i = 0; i < 4; i++) {
            u32 v = bs_get_bits(bs, bitpos, 2);
            *(u32 *)(g + 0x104 + i * 4) = v;
            if (v == 2) { cfg[12] = 0x18a; return 0x80004005U; }
        }
        if (bs_get_bits(bs, bitpos, 2) != 3) { cfg[12] = 0x183; return 0x80004005U; }
    } else {
        if (bs_get_bits(bs, bitpos, 6) != 0x28) { cfg[12] = 0x182; return 0x80004005U; }
    }

    s32 num_qmf = (s32)bs_get_bits(bs, bitpos, 2) + 1;
    su[ch + 199] = (u32)num_qmf;

    u32 *gain_base = (u32 *)(su[ch] + 4);
    s32 b;
    for (b = 0; b < 4; b++) gain_base[b * 16] = 0;

    for (b = 0; b < num_qmf; b++) {
        u32 *gb = gain_base + b * 16;
        u32 n_pts = bs_get_bits(bs, bitpos, 3);
        gb[0] = n_pts;
        s32 prev_loc = -1;
        u32 p;
        for (p = 0; p < n_pts; p++) {
            gb[8 + p] = bs_get_bits(bs, bitpos, 4);
            s32 loc = (s32)bs_get_bits(bs, bitpos, 5);
            gb[1 + p] = (u32)loc;
            if (loc <= prev_loc) { cfg[12] = 0x185; return 0x80004005U; }
            prev_loc = loc;
        }
    }

    /* Tonal components */
    s32 num_tonal_groups = (s32)bs_get_bits(bs, bitpos, 5);
    su[0xcc] = (u32)num_tonal_groups;
    u32 coding_mode = 0xffffffffU;
    if (num_tonal_groups != 0) {
        coding_mode = bs_get_bits(bs, bitpos, 2);
        su[0xca] = coding_mode;
        if (coding_mode == 2 || coding_mode > 3) { cfg[12] = 0x184; return 0x80004005U; }
    }

    su[0xcd] = 0;
    s32 g;
    for (g = 0; g < num_tonal_groups; g++) {
        for (b = 0; b < num_qmf; b++) tonal_mask[b] = bs_get_bits(bs, bitpos, 1);
        u32 n_coefs_m1 = bs_get_bits(bs, bitpos, 3);
        u32 vlc_sel = bs_get_bits(bs, bitpos, 3);
        if (vlc_sel < 2 || vlc_sel > 7) { cfg[12] = 0x181; return 0x80004005U; }
        u32 tbl_set = (coding_mode == 3) ? bs_get_bits(bs, bitpos, 1) : coding_mode;
        if (n_coefs_m1 > 7) { cfg[12] = 0x1c1; return 0x80004005U; }
        if (tbl_set > 1) { cfg[12] = 0x1c3; return 0x80004005U; }

        const s32 *vlc_tbl = (const s32 *)(*(u32 *)(cfg[11] + tbl_set * 4) + vlc_sel * 16);
        s32 n_coefs = (s32)n_coefs_m1 + 1;
        const s32 *band_map = (const s32 *)0x00369e50;
        s32 sub;
        for (sub = 0; sub < num_qmf * 4; sub++) {
            if (tonal_mask[band_map[sub]] == 0) continue;
            u32 n_comp = bs_get_bits(bs, bitpos, 3);
            u32 c;
            for (c = 0; c < n_comp; c++) {
                u32 idx = su[0xcd];
                if (idx > 63) { cfg[12] = 0x180; return 0x80004005U; }
                su[3 + idx * 2] = n_coefs_m1;
                u32 sf = bs_get_bits(bs, bitpos, 6);
                s32 pos = sub * 64 + (s32)bs_get_bits(bs, bitpos, 6);
                su[2 + idx * 2] = (u32)pos;
                s32 rem = 0x400 - pos;
                if (rem > n_coefs) rem = n_coefs;
                s32 *dst = (s32 *)(ctx + 0x2b80 + idx * 0x20);
                if ((s32)atrac3_vlc_decode_coeffs(vlc_tbl, dst, rem, bs, bitpos, (u8 *)su) < 0)
                    return 0x80004005U;
                atrac3_fn_36bb4(dst, rem, ((const u32 *)0x0036b1b4)[vlc_sel * 64 + sf]);
                su[0xcd] = idx + 1;
            }
        }
    }

    /* Spectral subbands */
    s32 num_sub = (s32)bs_get_bits(bs, bitpos, 5) + 1;
    su[0xc9] = (u32)num_sub;
    u32 spec_mode = bs_get_bits(bs, bitpos, 1);
    su[0xcb] = spec_mode;
    u32 *vlc_sel_arr = su + 0x83;
    s32 i;
    for (i = 0; i < num_sub; i++) vlc_sel_arr[i] = bs_get_bits(bs, bitpos, 3);

    u32 max_sf = 0;
    for (i = 0; i < num_sub; i++) {
        sf_idx[i] = (vlc_sel_arr[i] != 0) ? bs_get_bits(bs, bitpos, 6) : 0;
        if (sf_idx[i] > max_sf) max_sf = sf_idx[i];
    }
    if (max_sf > 0x1d) {
        *(u32 *)(ctx + 0x3ddc) = 0;
    } else {
        for (i = 0; i < num_sub; i++) sf_idx[i] += 0x21;
        *(u32 *)(ctx + 0x3ddc) = 11;
    }

    /* Upload dequant scale factors to VME 0x8000 */
    const s32 *sb_off = (const s32 *)cfg[7];
    s32 vme_pos = 0;
    for (i = 0; i < num_sub; i++) {
        s32 n4 = (sb_off[i + 1] - sb_off[i]) / 4;
        if (n4 > 0) {
            if (vlc_sel_arr[i] == 0) {
                vme_cmd_21((u32)(vme_pos + 0x8000), n4);
            } else {
                u32 sf_val = ((const u32 *)0x0036b1b4)[vlc_sel_arr[i] * 64 + sf_idx[i]];
                me_dcache_writeback_range((void *)sf_val, 4);
                vme_dma_raw_b(sf_val, (u32)(vme_pos + 0x8000), n4);
            }
            jpeg_csc_helper_209b4();
        }
        vme_pos += n4;
    }

    /* Decode spectral coefficients into 4-bank interleaved EDRAM */
    const s32 *sb_len = (const s32 *)cfg[6];
    const s32 *vlc_active = (const s32 *)cfg[9];
    for (i = 0; i < num_sub; i++) {
        u32 sel = vlc_sel_arr[i];
        s32 start = sb_off[i];
        if (vlc_active[sel] < 1) {
            s32 n4 = (sb_off[i + 1] - start) / 4;
            if (n4 > 0) {
                u32 s4 = (u32)(start / 4);
                vme_cmd_21(s4 + 0x0300U, n4); jpeg_csc_helper_209b4();
                vme_cmd_21(s4 + 0x0b00U, n4); jpeg_csc_helper_209b4();
                vme_cmd_21(s4 + 0x1300U, n4); jpeg_csc_helper_209b4();
                vme_cmd_21(s4 + 0x1b00U, n4); jpeg_csc_helper_209b4();
            }
        } else {
            if (spec_mode > 1) { cfg[12] = 0x1c3; return 0x80004005U; }
            if (sel < 1 || sel > 7) { cfg[12] = 0x181; return 0x80004005U; }
            const s32 *vlc_tbl = (const s32 *)(*(u32 *)(cfg[10] + spec_mode * 4) + sel * 16);
            s32 r = (s32)atrac3_vlc_decode_coeffs(vlc_tbl, spec_buf, sb_len[i], bs, bitpos, (u8 *)su);
            s32 n4 = sb_len[i] / 4;
            u32 *dst = (u32 *)(dst_vme + (u32)(start / 4) * 4);
            s32 k;
            for (k = 0; k < n4; k++, dst++) {
                dst[0x0000] = (u32)spec_buf[k * 4 + 0];
                dst[0x0800] = (u32)spec_buf[k * 4 + 1];
                dst[0x1000] = (u32)spec_buf[k * 4 + 2];
                dst[0x1800] = (u32)spec_buf[k * 4 + 3];
            }
            if (r < 0) return 0x80004005U;
        }
    }

    s32 tail = sb_off[num_sub];
    s32 rem4 = (0x400 - tail) >> 2;
    if (rem4 > 0) {
        u32 s4 = (u32)(tail >> 2);
        vme_cmd_21(s4 + 0x0300U, rem4); jpeg_csc_helper_209b4();
        vme_cmd_21(s4 + 0x0b00U, rem4); jpeg_csc_helper_209b4();
        vme_cmd_21(s4 + 0x1300U, rem4); jpeg_csc_helper_209b4();
        vme_cmd_21(s4 + 0x1b00U, rem4); jpeg_csc_helper_209b4();
    }
    return 0;
}

/* @target 0x88336fa0 0x418 atrac3_vme_imdct_and_gain */
void atrac3_vme_imdct_and_gain(u8 *prev_gain, u8 *cur_gain, s32 num_bands, s32 ch, u8 *ctx) {
    const u32 *vme_addrs = (const u32 *)0x0036c1c4;
    const u32 *edram_prev = (const u32 *)0x0036c1e4;
    const u32 *edram_out  = (const u32 *)0x0036c204;
    const u32 *rev_flags  = (const u32 *)0x0036b9b4;
    u8 *hist_base = ctx + 0xb80 + ch * 0x1000;
    s32 b;

    for (b = 0; b < 4; b++) {
        void *p = hist_base + b * 0x400;
        me_dcache_writeback_range(p, 0x400);
        vme_dma_load_a(p, vme_addrs[ch * 4 + b], 0x100);
        jpeg_csc_helper_209b4();
    }

    u32 ucode = 0x0036cf44U + (u32)ch * 0x690U;
    for (b = 0; b < num_bands; b++, ucode += 0x1a4U) {
        s32 exp_val = 7;
        atrac3_vme_imdct_band(0, &exp_val, (u32)(b * 0x40 + 0x300), &exp_val, 0x240, (s32)rev_flags[b], ch, b);
        s32 shift = exp_val + 9;
        const s32 *pg = (const s32 *)(prev_gain + b * 0x40);
        const s32 *cg = (const s32 *)(cur_gain + b * 0x40);
        if (pg[0] == 0 && cg[0] == 0) {
            *(volatile u32 *)0x44020000 = 0x8000;
            *(volatile u32 *)0x44022000 = 0x8000;
            me_vme_bus_enable();
            atrac3_vme_set_gain_reg_a(shift, ch, (u32)b);
            atrac3_vme_set_unity_gain();
            vme_cmd_18_sync();
            vme_dma_load_c(ucode, 0, 0x69);
            jpeg_csc_helper_209b4();
            atrac3_vme_set_gain_reg_b(shift, ch, (u32)b);
            atrac3_vme_hw_374e8();
        } else {
            atrac3_build_gain_envelope(pg, cg, (u32 *)0x44020000, (u32 *)0x44022000);
            me_vme_bus_enable();
            atrac3_vme_set_gain_reg_a(shift, ch, (u32)b);
            vme_cmd_18_sync();
            vme_dma_load_c(ucode, 0, 0x69);
            jpeg_csc_helper_209b4();
            atrac3_vme_set_gain_reg_b(shift, ch, (u32)b);
        }
        jpeg_csc_helper_209d0();
        vme_cmd_18_sync();
        jpeg_csc_helper_209d0();
        me_vme_bus_disable();
    }

    for (b = num_bands; b < 4; b++) {
        u32 *src = (u32 *)edram_prev[ch * 4 + b];
        u32 *dst = (u32 *)edram_out[ch * 4 + b];
        s32 i;
        for (i = 0; i < 0x100; i++) {
            dst[i] = src[i];
            src[i] = 0;
        }
    }

    for (b = 0; b < 4; b++) {
        void *p = hist_base + b * 0x400;
        me_dcache_writeback_range(p, 0x400);
        vme_dma_load_b(p, vme_addrs[ch * 4 + b], 0x100);
        jpeg_csc_helper_209b4();
        me_dcache_invalidate_range(p, 0x400);
    }
}

/* @target 0x883373b8 0x90 atrac3_vme_set_gain_reg_a */
void atrac3_vme_set_gain_reg_a(s32 shift, s32 ch, u32 band) {
    if (ch == 0) {
        if (band < 2) *(volatile s32 *)0x440f8004 = shift + 0x2a00c40;
        else if (band < 4) *(volatile s32 *)0x440f800c = shift + 0x2a00c40;
    } else {
        if (band < 2) *(volatile s32 *)0x440f8000 = shift + 0x2200c40;
        else if (band < 4) *(volatile s32 *)0x440f8008 = shift + 0x2200c40;
    }
}

/* @target 0x88337448 0x10 atrac3_vme_set_unity_gain */
void atrac3_vme_set_unity_gain(void) {
    *(volatile u32 *)0x440f8084 = 0x80000000U;
}

/* @target 0x88337458 0x90 atrac3_vme_set_gain_reg_b */
void atrac3_vme_set_gain_reg_b(s32 shift, s32 ch, u32 band) {
    if (ch == 0) {
        if (band < 2) *(volatile s32 *)0x440f8000 = shift + 0x13a00c40;
        else if (band < 4) *(volatile s32 *)0x440f8008 = shift + 0x13a00c40;
    } else {
        if (band < 2) *(volatile s32 *)0x440f8004 = shift + 0x13200c40;
        else if (band < 4) *(volatile s32 *)0x440f800c = shift + 0x13200c40;
    }
}

static void fill_gain_curve(const s32 *g, u32 *out, u32 *cur_level_p, s32 *last_code_p, s32 is_prev) {
    const u32 *gain_tbl = (const u32 *)0x0036ad70;
    s32 n = g[0];
    u32 cur_val = *cur_level_p;
    s32 prev_code = *last_code_p;
    s32 base_code = *last_code_p;
    u32 *p = out + 255;
    s32 i;

    for (i = n - 1; i >= 0; i--) {
        u32 *stop = out + g[1 + i] * 8 + 7;
        while (p > stop) {
            s32 k;
            for (k = 0; k < 8; k++) p[-k] = cur_val;
            p -= 8;
        }
        s32 code = is_prev ? (4 - (g[8 + i] - base_code)) : (4 - g[8 + i]);
        s32 diff = prev_code - code;
        const u32 *tp = gain_tbl + (diff * 7 + code * 8 + 0xb0);
        s32 k;
        for (k = 0; k < 8; k++) p[-k] = tp[-k * diff];
        p -= 8;
        cur_val = gain_tbl[code * 8 + 0xb0];
        prev_code = code;
        if (!is_prev) *last_code_p = code;
    }
    while (p >= out) {
        s32 k;
        for (k = 0; k < 8; k++) p[-k] = cur_val;
        p -= 8;
    }
    *cur_level_p = cur_val;
}

/* @target 0x883374f8 0x484 atrac3_build_gain_envelope */
void atrac3_build_gain_envelope(const s32 *prev_g, const s32 *cur_g, u32 *out_prev, u32 *out_cur) {
    u32 level = 0x8000U;
    s32 last_code = 0;
    if (cur_g[0] == 0) {
        vme_dma_raw_b(0x8000U, 0x8800, 0x100);
        jpeg_csc_helper_209b4();
    } else {
        fill_gain_curve(cur_g, out_cur, &level, &last_code, 0);
    }
    if (prev_g[0] == 0) {
        vme_dma_raw_b(level, 0x8000, 0x100);
        jpeg_csc_helper_209b4();
    } else {
        fill_gain_curve(prev_g, out_prev, &level, &last_code, 1);
    }
}

/* @target 0x8833797c 0x400 atrac3_vme_imdct_band */
void atrac3_vme_imdct_band(u32 a0, s32 *exp_out, u32 vme_off, s32 *exp_in, u32 a4,
                           s32 rev, s32 ch, s32 band) {
    (void)a0; (void)a4;
    me_vme_bus_enable();
    s32 peak = atrac3_vme_band_peak(0x40, vme_off, 0);
    s32 sh = 0x11 - atrac3_fn_38cf4(peak);
    *exp_out = *exp_in + sh - 2;

    if (rev == 1) {
        vme_dma_load_c(0x0036de08U, 0, 0x69); jpeg_csc_helper_209b4();
        atrac3_vme_hw_37e40(vme_off, sh);
        vme_cmd_18_sync();
        vme_dma_load_c(0x0036dfacU, 0, 0x69); jpeg_csc_helper_209b4();
        atrac3_vme_hw_37ea4(vme_off, sh);
    } else {
        vme_dma_load_c(0x0036e150U, 0, 0x69); jpeg_csc_helper_209b4();
        atrac3_vme_hw_37f08(vme_off, sh);
        vme_cmd_18_sync();
        vme_dma_load_c(0x0036e2f4U, 0, 0x69); jpeg_csc_helper_209b4();
        atrac3_vme_hw_37f6c(vme_off, sh);
    }
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
    vme_dma_load_c(0x0036e498U, 0, 0x69); jpeg_csc_helper_209b4(); jpeg_csc_helper_209d0();
    vme_cmd_18_sync();

    static const u32 ch0_stages[6] = {
        0x0036e63cU, 0x0036e7e0U, 0x0036e984U, 0x0036eb28U, 0x0036f35cU, 0x0036f500U
    };
    static const u32 ch1_stages[6] = {
        0x0036ecccU, 0x0036ee70U, 0x0036f014U, 0x0036f1b8U, 0x0036f6a4U, 0x0036f848U
    };
    const u32 *stages = (ch == 0) ? ch0_stages : ch1_stages;
    s32 i;
    for (i = 0; i < 6; i++) {
        vme_dma_load_c(stages[i], 0, 0x69);
        jpeg_csc_helper_209b4();
        jpeg_csc_helper_209d0();
        vme_cmd_18_sync();
    }

    vme_dma_load_c(0x0036c224U + (u32)(ch * 0x690 + band * 0x1a4), 0, 0x69);
    jpeg_csc_helper_209b4();
    jpeg_csc_helper_209d0();
    me_vme_bus_disable();
}

/* @target 0x88337d7c 0xa0 atrac3_vme_band_peak */
s32 atrac3_vme_band_peak(u32 count, u32 vme_off, s32 idx) {
    (void)count;
    vme_dma_load_c(0x0036dc64U, 0, 0x69);
    jpeg_csc_helper_209b4();
    atrac3_vme_hw_37e1c(vme_off);
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();

    u32 off = (u32)(idx * 4);
    s32 mx = *(volatile s32 *)(0x44000000U + off);
    s32 v1 = *(volatile s32 *)(0x44002000U + off);
    s32 v2 = *(volatile s32 *)(0x44004000U + off);
    s32 v3 = *(volatile s32 *)(0x44006000U + off);
    if (v1 > mx) mx = v1;
    if (v2 > mx) mx = v2;
    if (v3 > mx) mx = v3;
    return mx;
}

static void qmf_dma_load(void *buf, u32 vme_addr) {
    me_dcache_writeback_range(buf, 0x5c);
    vme_dma_load_a(buf, vme_addr, 0x17);
    jpeg_csc_helper_209b4();
}

static void qmf_dma_store(void *buf, u32 vme_addr) {
    vme_dma_load_b(buf, vme_addr, 0x17);
    jpeg_csc_helper_209b4();
    me_dcache_invalidate_range(buf, 0x5c);
}

/* @target 0x88338048 0x5ac atrac3_vme_qmf_synthesis */
void atrac3_vme_qmf_synthesis(u32 a0, u32 a1, u32 a2, u32 a3, s32 ch, u8 *ctx) {
    (void)a0; (void)a1; (void)a2; (void)a3;
    u8 *tmp = ctx + 0x3980;
    u8 *d4  = ctx + 0x3380 + ch * 0x200;
    u8 *d2  = ctx + 0x3780 + ch * 0x100;

    if (ch == 0) {
        me_dcache_writeback_range(tmp + 0x000, 0x5c); qmf_dma_store(tmp + 0x000, 0x01e9);
        me_dcache_writeback_range(tmp + 0x080, 0x5c); qmf_dma_store(tmp + 0x080, 0x09e9);
        me_dcache_writeback_range(tmp + 0x100, 0x5c); qmf_dma_store(tmp + 0x100, 0x11e9);
        me_dcache_writeback_range(tmp + 0x180, 0x5c); qmf_dma_store(tmp + 0x180, 0x19e9);

        qmf_dma_load(d4 + 0x000, 0x01e9);
        qmf_dma_load(d4 + 0x080, 0x09e9);
        qmf_dma_load(d4 + 0x100, 0x19e9);
        qmf_dma_load(d4 + 0x180, 0x11e9);
        qmf_dma_store(d4 + 0x000, 0x02e9);
        qmf_dma_store(d4 + 0x080, 0x0ae9);
        qmf_dma_store(d4 + 0x100, 0x1ae9);
        qmf_dma_store(d4 + 0x180, 0x12e9);
    } else {
        qmf_dma_load(tmp + 0x000, 0x01e9);
        qmf_dma_load(tmp + 0x080, 0x09e9);
        qmf_dma_load(tmp + 0x100, 0x11e9);
        qmf_dma_load(tmp + 0x180, 0x19e9);

        qmf_dma_load(d4 + 0x000, 0x08e9);
        qmf_dma_load(d4 + 0x080, 0x00e9);
        qmf_dma_load(d4 + 0x100, 0x10e9);
        qmf_dma_load(d4 + 0x180, 0x18e9);
        qmf_dma_store(d4 + 0x000, 0x09e9);
        qmf_dma_store(d4 + 0x080, 0x01e9);
        qmf_dma_store(d4 + 0x100, 0x11e9);
        qmf_dma_store(d4 + 0x180, 0x19e9);
    }

    me_vme_bus_enable();
    vme_dma_load_c((ch == 0) ? 0x0036f9ecU : 0x0036fb90U, 0, 0x69);
    jpeg_csc_helper_209b4();
    vme_cmd_18_sync();
    vme_dma_load_c(0x0036fd34U, 0, 0x69);
    jpeg_csc_helper_209b4(); jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
    vme_dma_load_c(0x0036fed8U, 0, 0x69);
    jpeg_csc_helper_209b4(); jpeg_csc_helper_209d0();
    me_vme_bus_disable();

    qmf_dma_load(d2 + 0x00, 0x01e9);
    qmf_dma_load(d2 + 0x80, 0x09e9);
    qmf_dma_load(d2 + 0x00, 0x11e9);
    qmf_dma_load(d2 + 0x80, 0x19e9);
    me_dcache_writeback_range(d2 + 0x00, 0x5c); qmf_dma_store(d2 + 0x00, 0x03e9);
    me_dcache_writeback_range(d2 + 0x80, 0x5c); qmf_dma_store(d2 + 0x80, 0x0be9);

    me_vme_bus_enable();
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();
    me_vme_bus_disable();
}

/* @target 0x88338734 0x94 atrac3_round_shr64 */
s32 atrac3_round_shr64(u32 lo, s32 hi, s32 shift) {
    if (shift <= 0) return (s32)lo;
    s64 val = ((s64)hi << 32) | (s64)lo;
    val += 1LL << (shift - 1);
    return (s32)(val >> shift);
}
