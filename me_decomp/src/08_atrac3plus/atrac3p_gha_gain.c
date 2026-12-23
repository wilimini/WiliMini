/*
 * ATRAC3plus channel-unit synthesis, gain compensation, tonal noise, and
 * GHA (Gain-Controlled Harmonic/Sine) synthesis on VME.
 * Covers 0x88342a78 .. 0x88344c68 (30 functions).
 */
#include "me_types.h"

extern void vme_load_microcode(const void *ucode);
extern void jpeg_csc_helper_209b4(void);
extern void jpeg_csc_helper_209d0(void);
extern void vme_cmd_18_sync(void);
extern void vme_cmd_08(void);
extern void vme_set_ctrl_1c(s32 val);
extern void vme_clear_ctrl_1c(void);
extern void vme_cmd_21(s32 addr, s32 len);
extern void vme_dma_2d_a(void *addr, s32 vme_off, s32 w, s32 h, s32 stride_a, s32 stride_b, s32 mode, s32 flags);
extern void vme_dma_2d_c(void *addr, s32 vme_off, s32 w, s32 h, s32 stride_a, s32 stride_b, s32 mode, s32 flags);
extern void vme_dma_2d_d(void *addr, s32 vme_off, s32 w, s32 h, s32 stride_a, s32 stride_b, s32 mode, s32 flags);
extern void vme_dma_raw_b(s32 dst, s32 src, s32 len);
extern void me_vme_bus_enable(void);
extern void me_vme_bus_disable(void);
extern void me_dcache_writeback_range(void *addr, s32 size);
extern void me_dcache_invalidate_range(void *addr, s32 size);

extern void atrac3p_vme_imdct_subband(u32 unused, s32 *out_shift, s32 src_off,
                                      const s32 *in_shift, s32 win_off, s32 reverse);
extern void atrac3p_vme_ipqf_synth(s32 *ipqf_state, s32 ch);
extern s32  atrac3p_gh_amp_lookup(s32 amp_sf, s32 amp_idx);
extern s32  atrac3p_gh_phase_scale(u32 phase_idx);

#define VME_REG32(addr) (*(volatile u32 *)(addr))
#define VME_S32(addr)   (*(volatile s32 *)(addr))

/* Forward declarations */
void atrac3p_vme_imdct_gain_all_bands(s32 *shifts, s32 *prev_gain, u8 *cur_gain,
                                      s32 num_bands, void *overlap_buf, s32 ch);
void atrac3p_vme_noise_gen(u8 *ch_ctx);
void atrac3p_vme_pcm_dma_out(void *pcm_out, s32 out_ch, s32 sample_bytes,
                             s32 unit_ch, s32 ch_idx, s32 block_samples);
s32  atrac3p_build_gain_curve(s32 *prev_pts, s32 *cur_pts, s32 *curve_out, s32 *out_shift);
void atrac3p_gha_synth_all_bands(u8 *ch_ctx, s32 ch_idx);
void atrac3p_gha_vme_add_band(u8 *prev_gha, u8 *cur_gha, s32 band, s32 ch_idx);
void atrac3p_gha_vme_window_edges(s32 vme_off, s32 *env);
void atrac3p_gha_calc_envelope(s32 *cur_env, u8 *prev_env);

/* @target 0x88342a78 0x2c atrac3p_init_synth_bufs */
void atrac3p_init_synth_bufs(u32 *ptrs, s32 count, u32 base_addr)
{
    while (count > 0) {
        count--;
        *ptrs++ = base_addr;
        *(u32 *)(base_addr + 0x2004) = 0xffffffffU;
        base_addr += 0x3880;
    }
}

/* @target 0x88342aa4 0x218 atrac3p_synth_channel_unit */
void atrac3p_synth_channel_unit(s32 **shifts_arr, void *pcm_out, s32 out_ch,
                                s32 sample_bytes, s32 block_samples,
                                u32 **buf_pair, s32 num_bands, s32 num_ch)
{
    s32 ch, vme_hist = 0x748;

    for (ch = 0; ch < num_ch; ch++) {
        u8 *ch_ctx  = (u8 *)buf_pair[0][ch];
        s32 *shifts = shifts_arr[ch];
        u8 *ovl_buf = (u8 *)buf_pair[1][ch];
        void *hist_addr = *(void **)(ch_ctx + 0x228);
        u8 *cur_gain = *(u8 **)(ch_ctx + 0x20c);
        s32 b;

        if (num_bands > 0) {
            u32 *src = (u32 *)(cur_gain + 0x408);
            u32 *dst = (u32 *)(cur_gain + 0x3c);
            for (b = 0; b < num_bands; b++) {
                *dst = *src++;
                dst += 16;
            }
        }

        atrac3p_vme_imdct_gain_all_bands(shifts, *(s32 **)(ch_ctx + 0x210),
                                         cur_gain, num_bands, ovl_buf, ch);
        if (num_bands != 16) {
            vme_set_ctrl_1c(0xe);
            vme_cmd_21(num_bands * 0x20 + 0x548, (16 - num_bands) * 0x20);
            jpeg_csc_helper_209b4();
            vme_clear_ctrl_1c();
        }
        atrac3p_gha_synth_all_bands(ch_ctx, ch);
        atrac3p_vme_noise_gen(ch_ctx);

        me_dcache_writeback_range(hist_addr, 0x5c0);
        vme_dma_2d_a(hist_addr, vme_hist, 0x170, 1, 0, 0x800, 1, 4);
        jpeg_csc_helper_209b4();
        me_dcache_invalidate_range(hist_addr, 0x5c0);

        atrac3p_vme_ipqf_synth((s32 *)(ovl_buf + 0x2000), ch);

        me_dcache_writeback_range(hist_addr, 0x5c0);
        vme_dma_2d_c(hist_addr, vme_hist, 0x170, 1, 0, 0x800, 1, 4);
        jpeg_csc_helper_209b4();
        me_dcache_invalidate_range(hist_addr, 0x5c0);

        atrac3p_vme_pcm_dma_out(pcm_out, out_ch, sample_bytes, num_ch,
                                *(s32 *)(ch_ctx + 0x204), block_samples);
        vme_hist += 0x5c;
    }
}

/* @target 0x883430ac 0xbc atrac3p_vme_gain_tail_cfg */
void atrac3p_vme_gain_tail_cfg(s32 start_q, s32 shift)
{
    u32 len;
    if (shift < 1) {
        VME_REG32(0x440f8000) = 0x22200c00U;
        VME_REG32(0x440f8004) = 0x22a00c00U;
        VME_REG32(0x440f8008) = 0x23200c00U;
        VME_REG32(0x440f800c) = 0x23a00c00U;
    } else {
        VME_REG32(0x440f800c) = (u32)(shift + 0x23a00c40);
        VME_REG32(0x440f8000) = (u32)(shift + 0x22200c40);
        VME_REG32(0x440f8004) = (u32)(shift + 0x22a00c40);
        VME_REG32(0x440f8008) = (u32)(shift + 0x23200c40);
    }
    len = (u32)(0x10040 - start_q);
    VME_REG32(0x440f80a0) = len;
    VME_REG32(0x440f80ac) = (u32)(start_q + 0x204a0);
    VME_REG32(0x440f80b8) = len;
    VME_REG32(0x440f80c4) = (u32)(start_q + 0x204a0);
    VME_REG32(0x440f8118) = len;
}

/* @target 0x88343168 0x4c atrac3p_vme_gain_mul_shift */
void atrac3p_vme_gain_mul_shift(s32 shift)
{
    VME_REG32(0x440f8000) = (u32)(shift + 0x02200c40);
    VME_REG32(0x440f8004) = (u32)(shift + 0x12a00c40);
    VME_REG32(0x440f8008) = (u32)(shift + 0x23200c40);
    VME_REG32(0x440f800c) = (u32)(shift + 0x33a00c40);
}

/* @target 0x883431b4 0x28 atrac3p_vme_gain_len_cfg */
void atrac3p_vme_gain_len_cfg(s32 last_sample)
{
    u32 cnt = (u32)(((last_sample - 0x7f) >> 2) + 0xffff);
    VME_REG32(0x440f8088) = cnt;
    VME_REG32(0x440f80a0) = cnt;
    VME_REG32(0x440f80b8) = cnt;
}

/* @target 0x883431dc 0x14 atrac3p_vme_set_subband_dst */
void atrac3p_vme_set_subband_dst(s32 dst_off)
{
    VME_REG32(0x440f80c4) = (u32)(dst_off + 0x20000);
}

/* @target 0x88342cbc 0x3f0 atrac3p_vme_imdct_gain_all_bands */
void atrac3p_vme_imdct_gain_all_bands(s32 *shifts, s32 *prev_gain, u8 *cur_gain,
                                      s32 num_bands, void *overlap_buf, s32 ch)
{
    const s32 *band_rev = (const s32 *)0x8839dc20;
    s32 gain_curve[256];
    s32 band, imdct_shift, gain_shift, last_idx, tail_start;
    s32 src_off = (1 - ch) * 0x200;
    s32 dst_off = 0x548;
    u8 *ovl_ptr = (u8 *)overlap_buf;

    me_vme_bus_enable();
    for (band = 0; band < num_bands; band++) {
        s32 *cur_band = (s32 *)(cur_gain + (band << 6));
        s32 prev_win = prev_gain[15];
        s32 cur_win  = cur_band[15];
        s32 win_mode = (prev_win != 0 ? 2 : 0) | (cur_win != 0 ? 1 : 0);
        s32 eff_shift;

        atrac3p_vme_imdct_subband(0, &imdct_shift, src_off, shifts,
                                  win_mode * 0x40 + 0x600, band_rev[band]);
        eff_shift = imdct_shift - 6;

        if (prev_gain[0] == 0 && cur_band[0] == 0) {
            vme_load_microcode((const void *)0x883a5440);
            jpeg_csc_helper_209b4();
            atrac3p_vme_gain_tail_cfg(0, eff_shift);
        } else {
            last_idx = atrac3p_build_gain_curve(prev_gain, cur_band, gain_curve, &gain_shift);
            me_dcache_writeback_range(gain_curve, 0x400);
            vme_dma_2d_a(gain_curve, 0x8020, 0x100, 1, 0, 0x800, 1, 4);
            jpeg_csc_helper_209b4();

            if (last_idx < 0x81) {
                vme_load_microcode((const void *)0x883a50f8);
                jpeg_csc_helper_209b4();
                tail_start = 0x80;
                atrac3p_vme_gain_mul_shift(gain_shift + eff_shift);
            } else {
                vme_load_microcode((const void *)0x883a4f54);
                jpeg_csc_helper_209b4();
                tail_start = last_idx + 1;
                atrac3p_vme_gain_mul_shift(gain_shift + eff_shift);
                atrac3p_vme_gain_len_cfg(last_idx);
                vme_cmd_18_sync();
                vme_load_microcode((const void *)0x883a50f8);
                jpeg_csc_helper_209b4();
                atrac3p_vme_gain_mul_shift(gain_shift + eff_shift);
                jpeg_csc_helper_209d0();
            }
            vme_cmd_18_sync();
            vme_load_microcode((const void *)0x883a5440);
            jpeg_csc_helper_209b4();
            atrac3p_vme_gain_tail_cfg(tail_start >> 2, eff_shift);
            jpeg_csc_helper_209d0();
        }

        VME_REG32(0x44024000) = (eff_shift < 1) ? (1U << ((u32)(-eff_shift) & 31U)) : 1U;
        vme_cmd_18_sync();

        vme_load_microcode((const void *)0x883a529c);
        jpeg_csc_helper_209b4();
        atrac3p_vme_set_subband_dst(dst_off);
        jpeg_csc_helper_209d0();

        me_dcache_writeback_range(ovl_ptr, 0x200);
        vme_dma_2d_a(ovl_ptr, 0x480, 0x80, 1, 0, 0x800, 1, 4);
        jpeg_csc_helper_209b4();
        VME_REG32(0x44026000) = 2;
        vme_cmd_18_sync();
        jpeg_csc_helper_209d0();

        vme_dma_2d_c(ovl_ptr, 0x4c0, 0x80, 1, 0, 0x800, 1, 4);
        jpeg_csc_helper_209b4();
        me_dcache_invalidate_range(ovl_ptr, 0x200);

        shifts++;
        prev_gain += 16;
        src_off += 0x20;
        dst_off += 0x20;
        ovl_ptr += 0x200;
    }
    me_vme_bus_disable();

    me_dcache_writeback_range(overlap_buf, 0x2000);
    if (num_bands != 16) {
        vme_dma_2d_c((u8 *)overlap_buf + num_bands * 0x200, 0x9c00,
                     (16 - num_bands) * 0x80, 1, 0, 0, 0, 0xffff);
        jpeg_csc_helper_209b4();
    }
    me_dcache_invalidate_range(overlap_buf, 0x2000);
}

/* @target 0x883431f0 0x60 atrac3p_vme_noise_phase0 */
void atrac3p_vme_noise_phase0(s32 seed_off)
{
    VME_REG32(0x440f8000) = 0x02200c48U;
    VME_REG32(0x440f8004) = 0x12200c48U;
    VME_REG32(0x440f8008) = 0x22200c48U;
    VME_REG32(0x440f800c) = 0x32200c48U;
    VME_REG32(0x440f8070) = 0;
    VME_REG32(0x440f8094) = (u32)(seed_off + 0x20440);
    VME_REG32(0x440f80cc) = 0x04000000U;
    VME_REG32(0x440f8114) = 0x04000000U;
    VME_REG32(0x440f815c) = 0x04000000U;
}

/* @target 0x88343250 0x78 atrac3p_vme_noise_phase1 */
void atrac3p_vme_noise_phase1(s32 seed_off)
{
    VME_REG32(0x440f8000) = 0x12200c48U;
    VME_REG32(0x440f8004) = 0x22200c48U;
    VME_REG32(0x440f8008) = 0x32200c48U;
    VME_REG32(0x440f800c) = 0x02200c48U;
    VME_REG32(0x440f8070) = 0x00001110U;
    VME_REG32(0x440f8094) = (u32)(seed_off + 0x20441);
    VME_REG32(0x440f80cc) = 0x84000000U;
    VME_REG32(0x440f80dc) = (u32)(seed_off + 0x20440);
    VME_REG32(0x440f8114) = 0x04000000U;
    VME_REG32(0x440f815c) = 0x04000000U;
}

/* @target 0x883432c8 0x78 atrac3p_vme_noise_phase2 */
void atrac3p_vme_noise_phase2(s32 seed_off)
{
    VME_REG32(0x440f8000) = 0x22200c48U;
    VME_REG32(0x440f8004) = 0x32200c48U;
    VME_REG32(0x440f8008) = 0x02200c48U;
    VME_REG32(0x440f800c) = 0x12200c48U;
    VME_REG32(0x440f8070) = 0x00002200U;
    VME_REG32(0x440f8094) = (u32)(seed_off + 0x20441);
    VME_REG32(0x440f8114) = 0x84000000U;
    VME_REG32(0x440f8124) = (u32)(seed_off + 0x20440);
    VME_REG32(0x440f80cc) = 0x04000000U;
    VME_REG32(0x440f815c) = 0x04000000U;
}

/* @target 0x88343340 0x78 atrac3p_vme_noise_phase3 */
void atrac3p_vme_noise_phase3(s32 seed_off)
{
    VME_REG32(0x440f8000) = 0x32200c48U;
    VME_REG32(0x440f8004) = 0x02200c48U;
    VME_REG32(0x440f8008) = 0x12200c48U;
    VME_REG32(0x440f800c) = 0x22200c48U;
    VME_REG32(0x440f8070) = 0x00003000U;
    VME_REG32(0x440f8094) = (u32)(seed_off + 0x20441);
    VME_REG32(0x440f815c) = 0x84000000U;
    VME_REG32(0x440f816c) = (u32)(seed_off + 0x20440);
    VME_REG32(0x440f80cc) = 0x04000000U;
    VME_REG32(0x440f8114) = 0x04000000U;
}

/* @target 0x883433b8 0x24 atrac3p_vme_noise_band_dst */
void atrac3p_vme_noise_band_dst(s32 dst_off, s32 src_off)
{
    VME_REG32(0x440f80a0) = (u32)(src_off * 0x10001);
    VME_REG32(0x440f80c4) = (u32)(dst_off + 0x20000);
}

/* @target 0x883433dc 0x184 atrac3p_vme_noise_gen */
void atrac3p_vme_noise_gen(u8 *ch_ctx)
{
    const u16 *noise_tbl = (const u16 *)0x8839dcc0;
    s32 *cu = *(s32 **)(ch_ctx + 0x208);
    s32 band;

    if (cu[0x25] == 0)
        return;

    VME_REG32(0x44001000) = 1U << ((u32)cu[0x26] & 31U);
    VME_REG32(0x44020000) = 1;
    me_vme_bus_enable();
    vme_load_microcode((const void *)0x883a6b38);
    jpeg_csc_helper_209b4();
    vme_cmd_08();
    vme_load_microcode((const void *)0x883a6994);
    jpeg_csc_helper_209b4();

    for (band = 0; band < 16; band++) {
        u16 entry = noise_tbl[cu[0x27]++];
        s32 seed = (s32)(entry >> 2);
        switch (entry & 3) {
        case 0: atrac3p_vme_noise_phase0(seed); break;
        case 1: atrac3p_vme_noise_phase1(seed); break;
        case 2: atrac3p_vme_noise_phase2(seed); break;
        default: atrac3p_vme_noise_phase3(seed); break;
        }
        vme_cmd_18_sync();
        atrac3p_vme_noise_band_dst(band * 0x20 + 0x548, band * 0x20 + 0x20);
        jpeg_csc_helper_209d0();
        vme_cmd_18_sync();
        jpeg_csc_helper_209d0();
    }
    me_vme_bus_disable();
}

/* @target 0x88343560 0x130 atrac3p_vme_pcm_dma_out */
void atrac3p_vme_pcm_dma_out(void *pcm_out, s32 out_ch, s32 sample_bytes,
                             s32 unit_ch, s32 ch_idx, s32 block_samples)
{
    if (sample_bytes == 2) {
        me_dcache_writeback_range(pcm_out, out_ch << 12);
        vme_dma_2d_d((u8 *)pcm_out + ch_idx * block_samples * 2, 0x548,
                     block_samples, 0x800 / block_samples,
                     out_ch * block_samples, 0x800, 1, 4);
        jpeg_csc_helper_209b4();
        if (unit_ch == 1 && out_ch == 2) {
            vme_dma_2d_d((u8 *)pcm_out + block_samples * 2, 0x548,
                         block_samples, 0x800 / block_samples,
                         out_ch * block_samples, 0x800, 1, 4);
            jpeg_csc_helper_209b4();
        }
        me_dcache_invalidate_range(pcm_out, out_ch << 12);
    }
}

/* @target 0x88343690 0x68 atrac3p_vme_copy_subband_cfg */
void atrac3p_vme_copy_subband_cfg(s32 src_off, s32 dst_off, s32 len)
{
    u32 cnt = (u32)((len >> 2) + 0xffff);
    u32 src = (u32)(src_off - 0x7c000000);
    u32 dst = (u32)(dst_off - 0x7bfa0000);
    VME_REG32(0x440f80a0) = cnt;
    VME_REG32(0x440f809c) = src;
    VME_REG32(0x440f80b4) = dst;
    VME_REG32(0x440f80b8) = cnt;
    VME_REG32(0x440f80e4) = src;
    VME_REG32(0x440f80e8) = cnt;
    VME_REG32(0x440f80fc) = dst;
    VME_REG32(0x440f8100) = cnt;
    VME_REG32(0x440f812c) = src;
    VME_REG32(0x440f8130) = cnt;
    VME_REG32(0x440f8144) = dst;
    VME_REG32(0x440f8148) = cnt;
    VME_REG32(0x440f8174) = src;
    VME_REG32(0x440f8178) = cnt;
    VME_REG32(0x440f818c) = dst;
    VME_REG32(0x440f8190) = cnt;
}

/* @target 0x883436f8 0x78 atrac3p_vme_copy_subband */
void atrac3p_vme_copy_subband(s32 src_off, s32 dst_off, s32 len)
{
    vme_load_microcode((const void *)0x883a4a68);
    jpeg_csc_helper_209b4();
    atrac3p_vme_copy_subband_cfg(src_off, dst_off, len);
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();
    vme_cmd_08();
}

/* @target 0x883437c8 0x340 atrac3p_build_gain_curve */
s32 atrac3p_build_gain_curve(s32 *prev_pts, s32 *cur_pts, s32 *curve_out, s32 *out_shift)
{
    const s16 *gain_exp_tbl = (const s16 *)0x8839dc40;
    const s16 *interp_tbl   = (const s16 *)0x8839dd20;
    s32 exp_arr[64];
    s32 i, n, pos, min_exp, cur_val, prev_level, last_change;
    s32 *dst;

    me_dcache_writeback_range(exp_arr, 0x100);
    vme_dma_2d_c(exp_arr, 0x9c00, 0x40, 1, 0, 0, 0, 0xffff);
    jpeg_csc_helper_209b4();
    me_dcache_invalidate_range(exp_arr, 0x100);

    n = cur_pts[0];
    pos = 0;
    dst = exp_arr;
    for (i = 0; i < n; i++) {
        s32 loc = cur_pts[1 + i];
        s32 g   = (s32)gain_exp_tbl[cur_pts[8 + i]];
        s32 cnt = (loc + 0x20) - pos;
        for (; cnt >= 0; cnt--)
            *dst++ = g;
        pos = loc + 0x21;
    }

    n = prev_pts[0];
    pos = 0;
    dst = exp_arr;
    for (i = 0; i < n; i++) {
        s32 loc = prev_pts[1 + i];
        s32 g   = (s32)gain_exp_tbl[prev_pts[8 + i]];
        s32 cnt = loc - pos;
        for (; cnt >= 0; cnt--) {
            *dst += g;
            dst++;
        }
        pos = loc + 1;
    }

    min_exp = 0;
    for (i = 0; i < 64; i++) {
        if (exp_arr[i] < min_exp)
            min_exp = exp_arr[i];
    }

    {
        s32 sh = (min_exp - exp_arr[63]) + 0x16;
        cur_val = (sh < 1) ? 0 : (1 << ((u32)sh & 31U));
    }

    last_change = 0x100;
    prev_level = -min_exp;
    dst = curve_out + 255;

    for (i = 63; i >= 0; i--) {
        s32 level = exp_arr[i] - min_exp;
        if (level == prev_level) {
            dst[0] = cur_val;
            dst[-1] = cur_val;
            dst[-2] = cur_val;
            dst[-3] = cur_val;
        } else {
            if (last_change == 0x100)
                last_change = i * 4 + 3;
            if (level < prev_level) {
                s32 idx = ((prev_level - level) - 1) * 3;
                s32 sh = 7 - level;
                if (sh < 1) {
                    u32 rsh = (u32)(-sh) & 31U;
                    dst[0]  = (s32)interp_tbl[idx + 0] >> rsh;
                    dst[-1] = (s32)interp_tbl[idx + 1] >> rsh;
                    dst[-2] = (s32)interp_tbl[idx + 2] >> rsh;
                } else {
                    u32 lsh = (u32)sh & 31U;
                    dst[0]  = (s32)interp_tbl[idx + 0] << lsh;
                    dst[-1] = (s32)interp_tbl[idx + 1] << lsh;
                    dst[-2] = (s32)interp_tbl[idx + 2] << lsh;
                }
            } else {
                s32 idx = ((level - prev_level) - 1) * 3;
                s32 sh = 7 - prev_level;
                if (sh < 1) {
                    u32 rsh = (u32)(-sh) & 31U;
                    dst[0]  = (s32)interp_tbl[idx + 2] >> rsh;
                    dst[-1] = (s32)interp_tbl[idx + 1] >> rsh;
                    dst[-2] = (s32)interp_tbl[idx + 0] >> rsh;
                } else {
                    u32 lsh = (u32)sh & 31U;
                    dst[0]  = (s32)interp_tbl[idx + 2] << lsh;
                    dst[-1] = (s32)interp_tbl[idx + 1] << lsh;
                    dst[-2] = (s32)interp_tbl[idx + 0] << lsh;
                }
            }
            cur_val = ((0x16 - level) < 1) ? 0 : (1 << ((u32)(0x16 - level) & 31U));
            dst[-3] = cur_val;
        }
        dst -= 4;
        prev_level = level;
    }

    *out_shift = min_exp + 0x16;
    return (last_change == 0x100) ? 0xff : last_change;
}

/* @target 0x88343b08 0x198 atrac3p_gha_match_prev_waves */
void atrac3p_gha_match_prev_waves(u8 *ch_ctx)
{
    u8 *cur_gha = *(u8 **)(ch_ctx + 0x218);
    u8 *cur_hdr = *(u8 **)(cur_gha + 0x280);
    s32 num_bands = *(s32 *)(cur_hdr + 8);
    u8 *prev_ch = *(u8 **)(ch_ctx + 0x21c);
    u8 *prev_gha = *(u8 **)(prev_ch + 0x218);
    s32 *band_flags = (s32 *)(ch_ctx + 0x3ac);
    s32 *cu = *(s32 **)(ch_ctx + 0x208);
    s32 prev_freqs[16];
    s32 out_idx = 0;
    s32 b;

    for (b = 0; b < num_bands; b++) {
        u8 *cb = cur_gha + b * 0x28;
        u8 *pb = prev_gha + b * 0x28;
        s32 cur_cnt, prev_cnt, i, j;

        if (band_flags[b] == 0)
            continue;
        cur_cnt = *(s32 *)(cb + 0x20);
        if (cur_cnt <= 0)
            continue;
        prev_cnt = *(s32 *)(pb + 0x20);
        for (i = 0; i < prev_cnt; i++)
            prev_freqs[i] = *(s32 *)(*(u8 **)(pb + 0x24) + i * 0x10 + 0xc);

        for (i = 0; i < cur_cnt; i++) {
            s32 freq = *(s32 *)(*(u8 **)(cb + 0x24) + i * 0x10 + 0xc);
            s32 best_diff = 0x400;
            s32 best_j = 0;
            for (j = 0; j < prev_cnt; j++) {
                s32 d = freq - prev_freqs[j];
                if (d < 0) d = -d;
                if (d < best_diff) {
                    best_diff = d;
                    best_j = j;
                }
            }
            if (prev_cnt > 0 && best_diff <= 7) {
                cu[0x31 + out_idx] = best_j;
            } else {
                cu[0x31 + out_idx] = (i < prev_cnt) ? i : -1;
            }
            out_idx++;
        }
    }
}

/* @target 0x88343ca0 0x98 atrac3p_gha_setup_band_flags */
void atrac3p_gha_setup_band_flags(u8 *ch_ctx)
{
    u8 *cur_gha = *(u8 **)(ch_ctx + 0x218);
    u8 *cur_hdr = *(u8 **)(cur_gha + 0x280);
    s32 num_bands = *(s32 *)(cur_hdr + 8);
    s32 *flags = (s32 *)(ch_ctx + 0x3ac);
    s32 i;

    if (*(s32 *)(ch_ctx + 0x200) == 0) {
        for (i = 0; i < num_bands; i++)
            flags[i] = 1;
    } else {
        s32 *sharing = (s32 *)(cur_hdr + 0x318);
        for (i = 0; i < num_bands; i++)
            flags[i] = (sharing[i] == 0) ? 1 : 0;
    }
}

/* @target 0x88343d38 0xd0 atrac3p_gha_synth_all_bands */
void atrac3p_gha_synth_all_bands(u8 *ch_ctx, s32 ch_idx)
{
    u8 *prev_gha = *(u8 **)(ch_ctx + 0x214);
    u8 *cur_gha  = *(u8 **)(ch_ctx + 0x218);
    s32 b;

    if (**(s32 **)(prev_gha + 0x280) == 0 && **(s32 **)(cur_gha + 0x280) == 0)
        return;

    for (b = 0; b < 16; b++) {
        u8 *pb = prev_gha + b * 0x28;
        u8 *cb = cur_gha  + b * 0x28;
        atrac3p_gha_calc_envelope((s32 *)cb, pb);
        if (*(s32 *)(cb + 0x20) != 0 || *(s32 *)(pb + 0x20) != 0)
            atrac3p_gha_vme_add_band(prev_gha, cur_gha, b, ch_idx);
    }
}

/* @target 0x88343e08 0xec atrac3p_gha_vme_osc_prev */
void atrac3p_gha_vme_osc_prev(s32 freq, u32 phase)
{
    const s32 *sin_tbl = (const s32 *)0x8839dfbc;
    u32 s0 = (u32)sin_tbl[phase & 0x7ffU];
    u32 s2 = (u32)sin_tbl[(phase + (u32)(freq * 2)) & 0x7ffU];
    u32 s1 = (u32)sin_tbl[(phase + (u32)freq) & 0x7ffU];
    u32 s3 = (u32)sin_tbl[(phase + (u32)(freq * 3)) & 0x7ffU];
    VME_REG32(0x44000c90) = s0;
    VME_S32(0x44020ff0)   = sin_tbl[((u32)(freq * 2) + 0x200U) & 0x7ffU] << 1;
    VME_REG32(0x44000c94) = s2;
    VME_REG32(0x44002c90) = s1;
    VME_REG32(0x44002c94) = s3;
    VME_REG32(0x44004c90) = s0;
    VME_REG32(0x44004c94) = s2;
    VME_REG32(0x44006c90) = s1;
    VME_REG32(0x44006c94) = s3;
    vme_cmd_18_sync();
}

/* @target 0x88343ef4 0xf4 atrac3p_gha_vme_osc_cur */
void atrac3p_gha_vme_osc_cur(s32 freq, s32 phase)
{
    const s32 *sin_tbl = (const s32 *)0x8839dfbc;
    u32 s2 = (u32)sin_tbl[(u32)(phase - freq * 2) & 0x7ffU];
    u32 s4 = (u32)sin_tbl[(u32)(phase - freq * 4) & 0x7ffU];
    u32 s1 = (u32)sin_tbl[(u32)(phase - freq)     & 0x7ffU];
    u32 s3 = (u32)sin_tbl[(u32)(phase - freq * 3) & 0x7ffU];
    VME_REG32(0x44000d8c) = s2;
    VME_S32(0x44020ff0)   = sin_tbl[((u32)(freq * 2) + 0x200U) & 0x7ffU] << 1;
    VME_REG32(0x44000d88) = s4;
    VME_REG32(0x44002d8c) = s1;
    VME_REG32(0x44002d88) = s3;
    VME_REG32(0x44004d88) = s4;
    VME_REG32(0x44004d8c) = s2;
    VME_REG32(0x44006d88) = s3;
    VME_REG32(0x44006d8c) = s1;
    vme_cmd_18_sync();
}

/* @target 0x88343fe8 0x164 atrac3p_gha_vme_osc_pair */
void atrac3p_gha_vme_osc_pair(s32 freq_a, s32 freq_b, u32 phase_a, s32 phase_b)
{
    const s32 *sin_tbl = (const s32 *)0x8839dfbc;
    VME_S32(0x44020ff0)   = sin_tbl[((u32)(freq_a * 2) + 0x200U) & 0x7ffU] << 1;
    VME_REG32(0x44000c90) = (u32)sin_tbl[phase_a & 0x7ffU];
    VME_REG32(0x44000c94) = (u32)sin_tbl[(phase_a + (u32)(freq_a * 2)) & 0x7ffU];
    VME_REG32(0x44002c90) = (u32)sin_tbl[(phase_a + (u32)freq_a) & 0x7ffU];
    VME_REG32(0x44002c94) = (u32)sin_tbl[(phase_a + (u32)(freq_a * 3)) & 0x7ffU];

    VME_S32(0x44022ff0)   = sin_tbl[((u32)(freq_b * 2) + 0x200U) & 0x7ffU] << 1;
    VME_REG32(0x44004d8c) = (u32)sin_tbl[(u32)(phase_b - freq_b * 2) & 0x7ffU];
    VME_REG32(0x44004d88) = (u32)sin_tbl[(u32)(phase_b - freq_b * 4) & 0x7ffU];
    VME_REG32(0x44006d8c) = (u32)sin_tbl[(u32)(phase_b - freq_b)     & 0x7ffU];
    VME_REG32(0x44006d88) = (u32)sin_tbl[(u32)(phase_b - freq_b * 3) & 0x7ffU];
}

/* @target 0x8834414c 0x764 atrac3p_gha_vme_gen_sines */
void atrac3p_gha_vme_gen_sines(u8 *prev_gha, u8 *cur_gha, s32 band, s32 ch_idx)
{
    const s32 *amp_tbl = (const s32 *)0x8839dd7c;
    u8 *pb = prev_gha + band * 0x28;
    u8 *cb = cur_gha  + band * 0x28;
    s32 prev_cnt = *(s32 *)(pb + 0x20);
    s32 cur_cnt  = *(s32 *)(cb + 0x20);
    s32 common   = (prev_cnt < cur_cnt) ? prev_cnt : cur_cnt;
    s32 prev_mode = *(s32 *)(*(u8 **)(prev_gha + 0x280) + 4);
    s32 cur_mode  = *(s32 *)(*(u8 **)(cur_gha  + 0x280) + 4);
    s32 prev_inv  = *(s32 *)(*(u8 **)(prev_gha + 0x280) + 0x360 + band * 4);
    s32 cur_inv   = *(s32 *)(*(u8 **)(cur_gha  + 0x280) + 0x360 + band * 4);
    s32 sign_p = 1, sign_c = 1;
    s32 i;

    VME_REG32(0x44026000) = 0x200000U;
    VME_REG32(0x44024000) = 0x200000U;
    vme_set_ctrl_1c(0xe);
    vme_cmd_21(0x2a5, 0x7f);

    if (ch_idx != 0) {
        if (prev_inv != 0) sign_p = -1;
        if (cur_inv  != 0) sign_c = -1;
    }

    jpeg_csc_helper_209b4();
    vme_clear_ctrl_1c();
    me_vme_bus_enable();

    if (common > 0) {
        vme_load_microcode((const void *)0x883a5788);
        jpeg_csc_helper_209b4();
        vme_cmd_08();
        vme_load_microcode((const void *)0x883a5fbc);
        jpeg_csc_helper_209b4();

        for (i = 0; i < common; i++) {
            s32 *wp = (s32 *)(*(u8 **)(pb + 0x24) + i * 0x10);
            s32 *wc = (s32 *)(*(u8 **)(cb + 0x24) + i * 0x10);
            u32 ph_p = (u32)atrac3p_gh_phase_scale((u32)wp[2]);
            s32 ph_c = atrac3p_gh_phase_scale((u32)wc[2]);
            s32 amp_p, amp_c;
            atrac3p_gha_vme_osc_pair(wp[3], wc[3], ph_p, ph_c);
            vme_cmd_18_sync();
            amp_p = (prev_mode == 0) ? atrac3p_gh_amp_lookup(wp[0], wp[1]) : amp_tbl[wp[0]];
            amp_c = (cur_mode  == 0) ? atrac3p_gh_amp_lookup(wc[0], wc[1]) : amp_tbl[wc[0]];
            jpeg_csc_helper_209d0();
            VME_S32(0x44024004) = sign_p * amp_p;
            VME_S32(0x44026004) = sign_c * amp_c;
            vme_cmd_18_sync();
            jpeg_csc_helper_209d0();
        }
    }

    if (prev_cnt > common) {
        vme_load_microcode((const void *)0x883a592c);
        jpeg_csc_helper_209b4();
        vme_cmd_08();
        vme_load_microcode((const void *)0x883a5c74);
        jpeg_csc_helper_209b4();

        for (i = common; i < prev_cnt; i++) {
            s32 *wp = (s32 *)(*(u8 **)(pb + 0x24) + i * 0x10);
            u32 ph_p = (u32)atrac3p_gh_phase_scale((u32)wp[2]);
            s32 amp_p;
            atrac3p_gha_vme_osc_prev(wp[3], ph_p);
            amp_p = (prev_mode == 0) ? atrac3p_gh_amp_lookup(wp[0], wp[1]) : amp_tbl[wp[0]];
            jpeg_csc_helper_209d0();
            VME_S32(0x44024004) = sign_p * amp_p;
            vme_cmd_18_sync();
            jpeg_csc_helper_209d0();
        }
    }

    if (cur_cnt > common) {
        vme_load_microcode((const void *)0x883a5ad0);
        jpeg_csc_helper_209b4();
        vme_cmd_08();
        vme_load_microcode((const void *)0x883a5e18);
        jpeg_csc_helper_209b4();

        for (i = common; i < cur_cnt; i++) {
            s32 *wc = (s32 *)(*(u8 **)(cb + 0x24) + i * 0x10);
            s32 ph_c = atrac3p_gh_phase_scale((u32)wc[2]);
            s32 amp_c;
            atrac3p_gha_vme_osc_cur(wc[3], ph_c);
            amp_c = (cur_mode == 0) ? atrac3p_gh_amp_lookup(wc[0], wc[1]) : amp_tbl[wc[0]];
            jpeg_csc_helper_209d0();
            VME_S32(0x44026004) = sign_c * amp_c;
            vme_cmd_18_sync();
            jpeg_csc_helper_209d0();
        }
    }
    me_vme_bus_disable();
}

/* @target 0x88344a80 0x14 atrac3p_vme_gha_set_stride */
void atrac3p_vme_gha_set_stride(s32 off)
{
    VME_REG32(0x440f80b8) = (u32)(off * 0x10001);
}

/* @target 0x88344a94 0x28 atrac3p_vme_gha_add_cfg_a */
void atrac3p_vme_gha_add_cfg_a(s32 dst_off, s32 src_off)
{
    VME_REG32(0x440f80a0) = (u32)(src_off * 0x10002);
    VME_REG32(0x440f80c4) = (u32)(dst_off + 0x20000);
}

/* @target 0x88344abc 0x28 atrac3p_vme_gha_add_cfg_b */
void atrac3p_vme_gha_add_cfg_b(s32 dst_off, s32 src_off)
{
    VME_REG32(0x440f80a0) = (u32)(src_off * 0x10002);
    VME_REG32(0x440f80c4) = (u32)(dst_off + 0x20000);
}

/* @target 0x883448b0 0x1d0 atrac3p_gha_vme_add_band */
void atrac3p_gha_vme_add_band(u8 *prev_gha, u8 *cur_gha, s32 band, s32 ch_idx)
{
    s32 *pb = (s32 *)(prev_gha + band * 0x28);
    s32 *cb = (s32 *)(cur_gha  + band * 0x28);
    s32 half_off = (band * 0x20 + 0x224) >> 1;
    s32 dst_off  = band * 0x20 + 0x548;
    s32 use_alt  = 0;

    atrac3p_gha_vme_gen_sines(prev_gha, cur_gha, band, ch_idx);
    me_vme_bus_enable();

    vme_load_microcode((const void *)0x883a6160);
    jpeg_csc_helper_209b4();
    vme_cmd_18_sync();

    vme_load_microcode((const void *)0x883a6304);
    jpeg_csc_helper_209b4();
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();

    vme_load_microcode((const void *)0x883a64a8);
    jpeg_csc_helper_209b4();
    atrac3p_vme_gha_set_stride(half_off);
    jpeg_csc_helper_209d0();

    vme_set_ctrl_1c(0xe0);
    vme_dma_raw_b(0x4000, 0x8000, 0x80);
    jpeg_csc_helper_209b4();
    vme_clear_ctrl_1c();

    atrac3p_gha_vme_window_edges(0, pb);
    atrac3p_gha_vme_window_edges(0x40, cb);
    vme_cmd_18_sync();

    if (pb[1] == 0) {
        if (cb[0] != 0 && pb[8] == 0)
            use_alt = 1;
    } else if (cb[0] == 0) {
        if (cb[8] == 0)
            use_alt = 1;
    } else if (cb[2] > pb[3] - 0x80 || cb[8] == 0) {
        use_alt = 1;
    }

    if (use_alt == 0) {
        vme_load_microcode((const void *)0x883a664c);
        jpeg_csc_helper_209b4();
        atrac3p_vme_gha_add_cfg_a(dst_off, half_off);
    } else {
        vme_load_microcode((const void *)0x883a67f0);
        jpeg_csc_helper_209b4();
        atrac3p_vme_gha_add_cfg_b(dst_off, half_off);
    }
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();
    vme_cmd_08();
    me_vme_bus_disable();
}

/* @target 0x88344ae4 0x184 atrac3p_gha_vme_window_edges */
void atrac3p_gha_vme_window_edges(s32 vme_off, s32 *env)
{
    const u32 *edge_win = (const u32 *)0x8839ffbc;
    s32 stop_q  = env[3] >> 2;
    s32 start_q = env[2] >> 2;
    s32 byte_off;

    if (env[0] != 0) {
        if (start_q != 0) {
            vme_set_ctrl_1c(0xe0);
            vme_cmd_21(vme_off + 0x8000, start_q);
            jpeg_csc_helper_209b4();
            vme_clear_ctrl_1c();
        }
        byte_off = (vme_off + start_q) * 4;
        VME_REG32(0x44020000 + byte_off) = edge_win[0];
        VME_REG32(0x44022000 + byte_off) = edge_win[1];
        VME_REG32(0x44024000 + byte_off) = edge_win[2];
        VME_REG32(0x44026000 + byte_off) = edge_win[3];
    }

    if (env[1] != 0) {
        byte_off = (vme_off + stop_q) * 4;
        VME_REG32(0x4401fffc + byte_off) = edge_win[3];
        VME_REG32(0x44021ffc + byte_off) = edge_win[2];
        VME_REG32(0x44023ffc + byte_off) = edge_win[1];
        VME_REG32(0x44025ffc + byte_off) = edge_win[0];
        if (stop_q != 0x40) {
            vme_set_ctrl_1c(0xe0);
            vme_cmd_21(vme_off + stop_q + 0x8000, 0x40 - stop_q);
            jpeg_csc_helper_209b4();
            vme_clear_ctrl_1c();
        }
    }
}

/* @target 0x88344c68 0xe0 atrac3p_gha_calc_envelope */
void atrac3p_gha_calc_envelope(s32 *cur_env, u8 *prev_env_raw)
{
    s32 *prev_env = (s32 *)prev_env_raw;
    s32 end_pos;

    if (cur_env[4] != 0 && cur_env[7] > cur_env[6]) {
        cur_env[2] = cur_env[6] * 4 + 0x80;
        cur_env[0] = 1;
    } else if (prev_env[4] == 0) {
        cur_env[2] = 0;
        cur_env[0] = 0;
    } else {
        cur_env[0] = 1;
        cur_env[2] = prev_env[6] << 2;
    }

    if (prev_env[5] != 0 && cur_env[2] <= (prev_env[7] << 2)) {
        cur_env[3] = prev_env[7] << 2;
        cur_env[1] = 1;
    } else if (cur_env[5] == 0) {
        cur_env[3] = 0x100;
        cur_env[1] = 0;
    } else {
        cur_env[1] = 1;
        cur_env[3] = cur_env[7] * 4 + 0x80;
    }

    end_pos = cur_env[3] + 4;
    if (end_pos > 0x100)
        end_pos = 0x100;
    cur_env[3] = end_pos;
}
