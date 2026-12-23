/*
 * ATRAC3plus VME synthesis backend: IMDCT, IPQF 16-band synthesis,
 * quantization-unit dequant/normalization, and GHA amplitude/phase helpers.
 * Covers 0x88344d48 .. 0x88346234 (25 functions).
 */
#include "me_types.h"

extern void vme_load_microcode(const void *ucode);
extern void jpeg_csc_helper_209b4(void);
extern void jpeg_csc_helper_209d0(void);
extern void vme_cmd_18_sync(void);
extern void vme_cmd_03_start(void);
extern void vme_cmd_08(void);
extern void me_vme_bus_enable(void);
extern void me_vme_bus_disable(void);

#define VME_REG32(addr) (*(volatile u32 *)(addr))
#define VME_S32(addr)   (*(volatile s32 *)(addr))

/* @target 0x88344f28 0x14 atrac3p_vme_set_imdct_src_a */
void atrac3p_vme_set_imdct_src_a(s32 offset)
{
    VME_REG32(0x440f80ac) = (u32)(offset + 0x20000);
}

/* @target 0x88344f3c 0x14 atrac3p_vme_set_imdct_src_b */
void atrac3p_vme_set_imdct_src_b(s32 offset)
{
    VME_REG32(0x440f80f4) = (u32)(offset + 0x10020000);
}

/* @target 0x88344f50 0x14 atrac3p_vme_set_imdct_win */
void atrac3p_vme_set_imdct_win(s32 offset)
{
    VME_REG32(0x440f8094) = (u32)(offset + 0x20000);
}

/* @target 0x88344d48 0x1e0 atrac3p_vme_imdct_subband */
void atrac3p_vme_imdct_subband(u32 unused, s32 *out_shift, s32 src_off,
                               const s32 *in_shift, s32 win_off, s32 reverse)
{
    (void)unused;
    if (reverse == 0) {
        vme_load_microcode((const void *)0x883a6cdc);
        jpeg_csc_helper_209b4();
        atrac3p_vme_set_imdct_src_a(src_off);
        vme_cmd_18_sync();
        vme_load_microcode((const void *)0x883a7024);
        jpeg_csc_helper_209b4();
        atrac3p_vme_set_imdct_src_b(src_off);
    } else {
        vme_load_microcode((const void *)0x883a6e80);
        jpeg_csc_helper_209b4();
        atrac3p_vme_set_imdct_src_b(src_off);
        vme_cmd_18_sync();
        vme_load_microcode((const void *)0x883a71c8);
        jpeg_csc_helper_209b4();
        atrac3p_vme_set_imdct_src_a(src_off);
    }
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();

    vme_load_microcode((const void *)0x883a736c);
    jpeg_csc_helper_209b4();
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();

    vme_load_microcode((const void *)0x883a7510);
    jpeg_csc_helper_209b4();
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();

    vme_load_microcode((const void *)0x883a76b4);
    jpeg_csc_helper_209b4();
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();

    vme_load_microcode((const void *)0x883a7858);
    jpeg_csc_helper_209b4();
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();

    vme_load_microcode((const void *)0x883a79fc);
    jpeg_csc_helper_209b4();
    atrac3p_vme_set_imdct_win(win_off + 0x10);
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();

    vme_load_microcode((const void *)0x883a7ba0);
    jpeg_csc_helper_209b4();
    atrac3p_vme_set_imdct_win(win_off);
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();

    *out_shift = *in_shift - 6;
    jpeg_csc_helper_209d0();
}

/* @target 0x88344f64 0x13c atrac3p_vme_clz_scale */
s32 atrac3p_vme_clz_scale(u32 peak)
{
    s32 lo, hi;
    u32 mask;

    if ((peak & 0xfffff000U) == 0) {
        if ((peak & 0xffffffc0U) == 0) {
            if ((peak & 0xfffffff8U) == 0) {
                if ((peak & 0xfffffffcU) != 0)
                    return 6;
                return ((peak & 0xfffffffeU) == 0) ? 4 : 5;
            }
            if ((peak & 0xffffffe0U) != 0)
                return 9;
            mask = peak & 0xfffffff0U;
            lo = 7; hi = 8;
        } else if ((peak & 0xfffffe00U) == 0) {
            if ((peak & 0xffffff00U) != 0)
                return 12;
            mask = peak & 0xffffff80U;
            lo = 10; hi = 11;
        } else {
            if ((peak & 0xfffff800U) != 0)
                return 15;
            mask = peak & 0xfffffc00U;
            lo = 13; hi = 14;
        }
    } else if ((peak & 0xfffc0000U) == 0) {
        if ((peak & 0xffff8000U) == 0) {
            if ((peak & 0xffffc000U) != 0)
                return 18;
            mask = peak & 0xffffe000U;
            lo = 16; hi = 17;
        } else {
            if ((peak & 0xfffe0000U) != 0)
                return 21;
            mask = peak & 0xffff0000U;
            lo = 19; hi = 20;
        }
    } else if ((peak & 0xffe00000U) == 0) {
        if ((peak & 0xfff00000U) != 0)
            return 24;
        mask = peak & 0xfff80000U;
        lo = 22; hi = 23;
    } else {
        mask = peak & 0xffc00000U;
        lo = 25; hi = 26;
    }
    return (mask == 0) ? lo : hi;
}

/* @target 0x88345304 0xa4 atrac3p_vme_ipqf_peak_scale */
s32 atrac3p_vme_ipqf_peak_scale(void)
{
    s32 p0, p1, p2, p3, m;

    vme_load_microcode((const void *)0x883a83d4);
    jpeg_csc_helper_209b4();
    vme_cmd_18_sync();
    vme_load_microcode((const void *)0x883a7d44);
    jpeg_csc_helper_209b4();
    jpeg_csc_helper_209d0();

    p0 = VME_S32(0x44000bb0);
    p1 = VME_S32(0x44002bb0);
    p2 = VME_S32(0x44004bb0);
    p3 = VME_S32(0x44006bb0);
    m = (p1 < p0) ? p0 : p1;
    if (m < p2) m = p2;
    if (m <= p3) m = p3;
    return atrac3p_vme_clz_scale((u32)m);
}

/* @target 0x883453a8 0x4c atrac3p_vme_ipqf_set_shift_a */
void atrac3p_vme_ipqf_set_shift_a(s32 shift)
{
    VME_REG32(0x440f8000) = (u32)(shift + 0x02240c40);
    VME_REG32(0x440f8004) = (u32)(shift + 0x12240c40);
    VME_REG32(0x440f8008) = (u32)(shift + 0x22240c40);
    VME_REG32(0x440f800c) = (u32)(shift + 0x32240c40);
}

/* @target 0x883453f4 0x4c atrac3p_vme_ipqf_set_shift_b */
void atrac3p_vme_ipqf_set_shift_b(s32 shift)
{
    VME_REG32(0x440f8000) = (u32)(shift + 0x02240840);
    VME_REG32(0x440f8004) = (u32)(shift + 0x12a40840);
    VME_REG32(0x440f8008) = (u32)(shift + 0x23240840);
    VME_REG32(0x440f800c) = (u32)(shift + 0x33a40840);
}

/* @target 0x88345440 0x60 atrac3p_vme_ipqf_stage1 */
void atrac3p_vme_ipqf_stage1(s32 shift)
{
    VME_REG32(0x440f8000) = (u32)(shift + 0x02a40c40);
    VME_REG32(0x440f8004) = (u32)(shift + 0x12a40c40);
    VME_REG32(0x440f8008) = (u32)(shift + 0x22a40c40);
    VME_REG32(0x440f800c) = (u32)(shift + 0x32a40c40);
    VME_REG32(0x440f8074) = 0x00003201U;
    VME_REG32(0x440f80c4) = 0x0002034cU;
}

/* @target 0x883454a0 0x60 atrac3p_vme_ipqf_stage2 */
void atrac3p_vme_ipqf_stage2(s32 shift)
{
    VME_REG32(0x440f8000) = (u32)(shift + 0x03240c40);
    VME_REG32(0x440f8004) = (u32)(shift + 0x13240c40);
    VME_REG32(0x440f8008) = (u32)(shift + 0x23240c40);
    VME_REG32(0x440f800c) = (u32)(shift + 0x33240c40);
    VME_REG32(0x440f8074) = 0x00003011U;
    VME_REG32(0x440f80c4) = 0x00020350U;
}

/* @target 0x88345500 0x60 atrac3p_vme_ipqf_stage3 */
void atrac3p_vme_ipqf_stage3(s32 shift)
{
    VME_REG32(0x440f8000) = (u32)(shift + 0x03a40c40);
    VME_REG32(0x440f8004) = (u32)(shift + 0x13a40c40);
    VME_REG32(0x440f8008) = (u32)(shift + 0x23a40c40);
    VME_REG32(0x440f800c) = (u32)(shift + 0x33a40c40);
    VME_REG32(0x440f8074) = 0x00000111U;
    VME_REG32(0x440f80c4) = 0x00020354U;
}

/* @target 0x88345560 0x80 atrac3p_vme_ipqf_poly_even */
void atrac3p_vme_ipqf_poly_even(s32 phase, s32 shift)
{
    VME_REG32(0x440f8000) = (u32)(shift + 0x02240840);
    VME_REG32(0x440f8004) = (u32)(shift + 0x12a40840);
    VME_REG32(0x440f8008) = (u32)(shift + 0x23240840);
    VME_REG32(0x440f800c) = (u32)(shift + 0x33a40840);
    VME_REG32(0x440f8094) = (u32)(0x000207a0 + phase * 2);
    VME_REG32(0x440f80ac) = (u32)(0x360202ee + phase);
    VME_REG32(0x440f80c4) = (u32)(0x00020548 + phase);
}

/* @target 0x883455e0 0x70 atrac3p_vme_ipqf_poly_odd */
void atrac3p_vme_ipqf_poly_odd(s32 phase, s32 shift)
{
    VME_REG32(0x440f8000) = (u32)(shift + 0x33a40840);
    VME_REG32(0x440f8004) = (u32)(shift + 0x23240840);
    VME_REG32(0x440f8008) = (u32)(shift + 0x12a40840);
    VME_REG32(0x440f800c) = (u32)(shift + 0x02240840);
    VME_REG32(0x440f8094) = (u32)(0x000207d0 + phase * 2);
    VME_REG32(0x440f80c4) = (u32)(0x0002054b - phase);
}

/* @target 0x88345650 0x68 atrac3p_vme_ipqf_hist_rescale */
void atrac3p_vme_ipqf_hist_rescale(s32 ch, s32 delta_shift)
{
    VME_REG32(0x440f8000) = (u32)(delta_shift + 0x02200c40);
    VME_REG32(0x440f8004) = (u32)(delta_shift + 0x02a00c40);
    VME_REG32(0x440f8008) = (u32)(delta_shift + 0x03200c40);
    VME_REG32(0x440f800c) = (u32)(delta_shift + 0x03a00c40);
    VME_REG32(0x440f80ac) = (u32)(ch * 0x5c + 0x20748);
}

/* @target 0x883456b8 0x24 atrac3p_vme_ipqf_set_hist_src */
void atrac3p_vme_ipqf_set_hist_src(s32 ch)
{
    VME_REG32(0x440f80ac) = (u32)(ch * 0x5c + 0x20748);
}

/* @target 0x883456dc 0x24 atrac3p_vme_ipqf_set_hist_dst */
void atrac3p_vme_ipqf_set_hist_dst(s32 ch)
{
    VME_REG32(0x440f80c4) = (u32)(ch * 0x5c + 0x20748);
}

/* @target 0x883450a0 0x264 atrac3p_vme_ipqf_synth */
void atrac3p_vme_ipqf_synth(s32 *ipqf_state, s32 ch)
{
    s32 prev_shift = ipqf_state[1];
    s32 cur_shift, out_shift;

    me_vme_bus_enable();
    cur_shift = atrac3p_vme_ipqf_peak_scale();
    if (prev_shift < cur_shift) {
        atrac3p_vme_ipqf_set_shift_a(cur_shift);
        vme_cmd_18_sync();
        vme_cmd_03_start();
        atrac3p_vme_ipqf_stage1(cur_shift);
        jpeg_csc_helper_209d0();
        vme_cmd_18_sync();
        atrac3p_vme_ipqf_stage2(cur_shift);
        jpeg_csc_helper_209d0();
        vme_cmd_18_sync();
        atrac3p_vme_ipqf_stage3(cur_shift);
        jpeg_csc_helper_209d0();
        vme_cmd_18_sync();
        vme_load_microcode((const void *)0x883a8578);
        jpeg_csc_helper_209b4();
        atrac3p_vme_ipqf_hist_rescale(ch, cur_shift - prev_shift);
        jpeg_csc_helper_209d0();
        VME_REG32(0x44020000) = 1;
        vme_cmd_18_sync();
        vme_load_microcode((const void *)0x883a7ee8);
    } else {
        atrac3p_vme_ipqf_set_shift_a(prev_shift);
        vme_cmd_18_sync();
        vme_cmd_03_start();
        atrac3p_vme_ipqf_stage1(prev_shift);
        jpeg_csc_helper_209d0();
        vme_cmd_18_sync();
        atrac3p_vme_ipqf_stage2(prev_shift);
        jpeg_csc_helper_209d0();
        vme_cmd_18_sync();
        atrac3p_vme_ipqf_stage3(prev_shift);
        jpeg_csc_helper_209d0();
        vme_cmd_18_sync();
        vme_load_microcode((const void *)0x883a808c);
        jpeg_csc_helper_209b4();
        atrac3p_vme_ipqf_set_hist_src(ch);
        jpeg_csc_helper_209d0();
        vme_cmd_18_sync();
        vme_load_microcode((const void *)0x883a7ee8);
        cur_shift = prev_shift;
    }

    out_shift = 0x32 - cur_shift;
    jpeg_csc_helper_209b4();
    atrac3p_vme_ipqf_set_shift_b(out_shift);
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
    vme_cmd_03_start();
    atrac3p_vme_ipqf_poly_odd(0, out_shift);
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
    atrac3p_vme_ipqf_poly_even(1, out_shift);
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
    vme_cmd_03_start();
    atrac3p_vme_ipqf_poly_odd(1, out_shift);
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();

    vme_load_microcode((const void *)0x883a8230);
    jpeg_csc_helper_209b4();
    atrac3p_vme_ipqf_set_hist_dst(ch);
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();

    ipqf_state[1] = cur_shift;
    me_vme_bus_disable();
}

/* @target 0x88345700 0x8 atrac3p_max_s32 */
s32 atrac3p_max_s32(s32 a, s32 b)
{
    return (a < b) ? b : a;
}

/* @target 0x883460c4 0x6c atrac3p_vme_qu_scale_cfg */
void atrac3p_vme_qu_scale_cfg(s32 spec_off, s32 qu_idx, s32 qu_len_q, s32 count)
{
    u32 stride = (u32)(qu_len_q * 0x10000 + qu_len_q * (count - 1) + 0x8000);
    u32 len_m1 = (u32)(qu_len_q + 0xffff);
    VME_REG32(0x440f80a4) = stride;
    VME_REG32(0x440f8088) = len_m1;
    VME_REG32(0x440f808c) = (u32)(0x00017fff + count);
    VME_REG32(0x440f8094) = (u32)(qu_idx + 0x20000);
    VME_REG32(0x440f80a0) = len_m1;
    VME_REG32(0x440f80ac) = (u32)(spec_off + 0x20000);
    VME_REG32(0x440f80b8) = len_m1;
    VME_REG32(0x440f80bc) = stride;
    VME_REG32(0x440f80c4) = (u32)(spec_off + 0x20000);
}

/* @target 0x88346130 0x68 atrac3p_vme_qu_peak_cfg */
void atrac3p_vme_qu_peak_cfg(s32 spec_off, s32 qu_idx, s32 qu_len_q, s32 count)
{
    u32 len_m1 = (u32)(qu_len_q + 0xffff);
    VME_REG32(0x440f80a0) = len_m1;
    VME_REG32(0x440f80a4) = (u32)(qu_len_q * 0x10000 + qu_len_q * (count - 1) + 0x8000);
    VME_REG32(0x440f80ac) = (u32)(spec_off + 0x04020000);
    VME_REG32(0x440f80b8) = len_m1;
    VME_REG32(0x440f80bc) = (u32)(0x00017fff + count);
    VME_REG32(0x440f80c4) = (u32)(qu_idx + 0x20400);
}

/* @target 0x88346198 0x3c atrac3p_vme_qu_norm_init */
void atrac3p_vme_qu_norm_init(void)
{
    VME_REG32(0x440f8000) = 0x02200c00U;
    VME_REG32(0x440f8004) = 0x02a00c00U;
    VME_REG32(0x440f8008) = 0x03200c00U;
    VME_REG32(0x440f800c) = 0x03a00c00U;
}

/* @target 0x88345708 0x33c atrac3p_vme_dequant_scale */
void atrac3p_vme_dequant_scale(s32 *qu_shifts, const s32 *wordlens,
                               const s32 *sf_indices, s32 num_qus, s32 ch)
{
    const u8 *wl_shift_tbl = (const u8 *)0x8839dc38;
    const u8 *sf_mod_tbl   = (const u8 *)0x883a0064;
    const s32 *sf_mant_tbl = (const s32 *)0x883a00a0;
    const s16 *sf_exp_tbl  = (const s16 *)0x8839ffe4;
    const u8 *wl_exp_tbl   = (const u8 *)0x8839ffdb;
    const u8 *qu_sizes     = (const u8 *)0x8839db84;
    const u8 *qu_offs      = (const u8 *)0x8839dbb4;
    s32 i, base_off, rem, start_qu;
    u32 qlen;

    for (i = 0; i < num_qus; i++) {
        s32 wl = wordlens[i];
        if (wl < 1) {
            VME_S32(0x44020000 + i * 4) = 0;
        } else {
            u32 sh = wl_shift_tbl[wl];
            s32 sf = sf_indices[i];
            VME_S32(0x44020000 + i * 4) =
                (sf_mant_tbl[(u32)sf_mod_tbl[sf] * 7 + wl] + (1 << ((sh + 4) & 31))) >> ((sh + 5) & 31);
            qu_shifts[i] = ((s32)sf_exp_tbl[sf] + (s32)wl_exp_tbl[wl] - (s32)sh) - 6;
        }
    }

    vme_load_microcode((const void *)0x883a4c0c);
    jpeg_csc_helper_209b4();
    vme_cmd_08();
    vme_cmd_03_start();

    base_off = (1 - ch) * 0x200;
    if (num_qus < 9) {
        atrac3p_vme_qu_scale_cfg(base_off, 0, qu_sizes[0] >> 2, num_qus);
    } else {
        if (num_qus < 17) {
            atrac3p_vme_qu_scale_cfg(base_off, 0, qu_sizes[0] >> 2, 8);
            vme_cmd_18_sync();
            rem = num_qus - 8;
            base_off += qu_offs[0] >> 2;
            qlen = qu_sizes[8] >> 2;
            start_qu = 8;
        } else if (num_qus < 23) {
            atrac3p_vme_qu_scale_cfg(base_off, 0, qu_sizes[0] >> 2, 8);
            vme_cmd_18_sync();
            atrac3p_vme_qu_scale_cfg(base_off + (qu_offs[0] >> 2), 8, qu_sizes[8] >> 2, 8);
            jpeg_csc_helper_209d0();
            vme_cmd_18_sync();
            rem = num_qus - 16;
            base_off += qu_offs[16] >> 2;
            qlen = qu_sizes[16] >> 2;
            start_qu = 16;
        } else {
            atrac3p_vme_qu_scale_cfg(base_off, 0, qu_sizes[0] >> 2, 8);
            vme_cmd_18_sync();
            atrac3p_vme_qu_scale_cfg(base_off + (qu_offs[0] >> 2), 8, qu_sizes[8] >> 2, 8);
            jpeg_csc_helper_209d0();
            vme_cmd_18_sync();
            atrac3p_vme_qu_scale_cfg(base_off + (qu_offs[16] >> 2), 16, qu_sizes[16] >> 2, 6);
            jpeg_csc_helper_209d0();
            vme_cmd_18_sync();
            rem = num_qus - 22;
            base_off += qu_offs[28] >> 2;
            qlen = qu_sizes[22] >> 2;
            start_qu = 22;
        }
        atrac3p_vme_qu_scale_cfg(base_off, start_qu, (s32)qlen, rem);
        jpeg_csc_helper_209d0();
    }
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();
}

/* @target 0x88345a44 0x680 atrac3p_vme_normalize_qu */
void atrac3p_vme_normalize_qu(s32 *qu_shifts, s32 spec_off, s32 num_qus)
{
    const u8 *qu_sizes = (const u8 *)0x8839db84;
    const u8 *qu_offs  = (const u8 *)0x8839dbb4;
    s32 i, rem, off, start_qu;
    u32 qlen;

    vme_load_microcode((const void *)0x883a4db0);
    jpeg_csc_helper_209b4();
    vme_cmd_08();
    vme_cmd_03_start();

    if (num_qus <= 8) {
        atrac3p_vme_qu_peak_cfg(spec_off, 0, qu_sizes[0] >> 2, num_qus);
    } else {
        if (num_qus <= 16) {
            atrac3p_vme_qu_peak_cfg(spec_off, 0, qu_sizes[0] >> 2, 8);
            vme_cmd_18_sync();
            off = spec_off + (qu_offs[0] >> 2);
            qlen = qu_sizes[8] >> 2;
            rem = num_qus - 8;
            start_qu = 8;
        } else if (num_qus <= 22) {
            atrac3p_vme_qu_peak_cfg(spec_off, 0, qu_sizes[0] >> 2, 8);
            vme_cmd_18_sync();
            atrac3p_vme_qu_peak_cfg(spec_off + (qu_offs[0] >> 2), 8, qu_sizes[8] >> 2, 8);
            jpeg_csc_helper_209d0();
            vme_cmd_18_sync();
            off = spec_off + (qu_offs[16] >> 2);
            qlen = qu_sizes[16] >> 2;
            rem = num_qus - 16;
            start_qu = 16;
        } else {
            atrac3p_vme_qu_peak_cfg(spec_off, 0, qu_sizes[0] >> 2, 8);
            vme_cmd_18_sync();
            atrac3p_vme_qu_peak_cfg(spec_off + (qu_offs[0] >> 2), 8, qu_sizes[8] >> 2, 8);
            jpeg_csc_helper_209d0();
            vme_cmd_18_sync();
            atrac3p_vme_qu_peak_cfg(spec_off + (qu_offs[16] >> 2), 16, qu_sizes[16] >> 2, 6);
            jpeg_csc_helper_209d0();
            vme_cmd_18_sync();
            off = spec_off + (qu_offs[28] >> 2);
            qlen = qu_sizes[22] >> 2;
            rem = num_qus - 22;
            start_qu = 22;
        }
        atrac3p_vme_qu_peak_cfg(off, start_qu, (s32)qlen, rem);
        jpeg_csc_helper_209d0();
    }
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();

    for (i = 0; i < num_qus; i++) {
        volatile u32 *p = (volatile u32 *)(0x44001000 + i * 4);
        u32 v = (u32)atrac3p_max_s32((s32)*p, VME_S32(0x44003000 + i * 4));
        *p = v;
        v = (u32)atrac3p_max_s32((s32)*p, VME_S32(0x44005000 + i * 4));
        *p = v;
        v = (u32)atrac3p_max_s32((s32)*p, VME_S32(0x44007000 + i * 4));
        *p = v;

        if (v == 0 || (s32)v > 0x3fffff) {
            VME_REG32(0x44020000 + i * 4) = 1;
        } else {
            s32 sh = 1;
            u32 bit = 0x200000U;
            while (sh < 22 && (v & bit) == 0) {
                sh++;
                bit >>= 1;
            }
            VME_REG32(0x44020000 + i * 4) = (u32)(1 << sh);
            qu_shifts[i] += sh;
        }
    }

    vme_load_microcode((const void *)0x883a4c0c);
    jpeg_csc_helper_209b4();
    atrac3p_vme_qu_norm_init();
    vme_cmd_08();
    vme_cmd_03_start();

    if (num_qus <= 8) {
        atrac3p_vme_qu_scale_cfg(spec_off, 0, qu_sizes[0] >> 2, num_qus);
    } else {
        if (num_qus <= 16) {
            atrac3p_vme_qu_scale_cfg(spec_off, 0, qu_sizes[0] >> 2, 8);
            vme_cmd_18_sync();
            spec_off += qu_offs[0] >> 2;
            qlen = qu_sizes[8] >> 2;
            num_qus -= 8;
            start_qu = 8;
        } else if (num_qus <= 22) {
            atrac3p_vme_qu_scale_cfg(spec_off, 0, qu_sizes[0] >> 2, 8);
            vme_cmd_18_sync();
            atrac3p_vme_qu_scale_cfg(spec_off + (qu_offs[0] >> 2), 8, qu_sizes[8] >> 2, 8);
            jpeg_csc_helper_209d0();
            vme_cmd_18_sync();
            spec_off += qu_offs[16] >> 2;
            qlen = qu_sizes[16] >> 2;
            num_qus -= 16;
            start_qu = 16;
        } else {
            atrac3p_vme_qu_scale_cfg(spec_off, 0, qu_sizes[0] >> 2, 8);
            vme_cmd_18_sync();
            atrac3p_vme_qu_scale_cfg(spec_off + (qu_offs[0] >> 2), 8, qu_sizes[8] >> 2, 8);
            jpeg_csc_helper_209d0();
            vme_cmd_18_sync();
            atrac3p_vme_qu_scale_cfg(spec_off + (qu_offs[16] >> 2), 16, qu_sizes[16] >> 2, 6);
            jpeg_csc_helper_209d0();
            vme_cmd_18_sync();
            spec_off += qu_offs[28] >> 2;
            qlen = qu_sizes[22] >> 2;
            num_qus -= 22;
            start_qu = 22;
        }
        atrac3p_vme_qu_scale_cfg(spec_off, start_qu, (s32)qlen, num_qus);
        jpeg_csc_helper_209d0();
    }
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();
}

/* @target 0x883461d4 0x60 atrac3p_gh_amp_lookup */
s32 atrac3p_gh_amp_lookup(s32 amp_sf, s32 amp_idx)
{
    const s16 *sf_mant  = (const s16 *)0x8839de7c;
    const s16 *idx_mant = (const s16 *)0x8839df7c;
    const s16 *sf_exp   = (const s16 *)0x8839defc;
    const s16 *idx_exp  = (const s16 *)0x8839df9c;
    u32 sh = (u32)((s32)sf_exp[amp_sf] + (s32)idx_exp[amp_idx] - 7) & 31U;
    return ((s32)sf_mant[amp_sf] * (s32)idx_mant[amp_idx]) >> sh;
}

/* @target 0x88346234 0xc atrac3p_gh_phase_scale */
s32 atrac3p_gh_phase_scale(u32 phase_idx)
{
    return (s32)((phase_idx & 0x1fU) << 6);
}
