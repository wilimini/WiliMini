#include "me_types.h"

extern void me_dcache_writeback_range(void *addr, u32 size);
extern void me_dcache_invalidate_range(void *addr, u32 size);
extern void me_vme_bus_enable(void);
extern void me_vme_bus_disable(void);
extern void vme_load_microcode(const void *ucode);
extern void vme_cmd_02(void);
extern void vme_cmd_18_sync(void);
extern void vme_cmd_21(u32 addr, u32 len);
extern void vme_dma_load_a(const void *src, u32 vme_addr, u32 len);
extern void vme_dma_load_b(void *dst, u32 vme_addr, u32 len);
extern void vme_dma_load_c(const void *src, u32 vme_addr, u32 len);
extern void vme_dma_raw_a(u32 vme_dst, u32 vme_src, u32 len);
extern void jpeg_csc_helper_209b4(void);
extern void jpeg_csc_helper_209d0(void);
extern void jpeg_csc_helper_209ec(void);
extern void jpeg_csc_fn_1e44c(u32 dst, s32 val, u32 len);

extern u32 aac_fn_07794(u32 ctx, s32 ch);
extern void aac_vme_hw_0d42c(u32 start_bin, s32 ch, u32 len, u32 seed_ptr);
extern s32 aac_fn_1a810(u32 ctx, u32 sbr_elem, u32 sbr_state);
extern s32 aac_fn_14bb8(u32 ctx, u32 sbr_elem, u32 sbr_state);
extern s32 aac_fn_10688(u32 ctx, u32 sbr_elem, u32 sbr_state);
extern void aac_fn_19894(u32 ctx, u32 sbr_elem, u32 sbr_state, s32 mode, u32 vme_out);

extern const s32 g_aac_sf_pow2_frac[4];
extern const u32 g_aac_vme_ucode_pns[];
extern const u32 g_aac_vme_ucode_imdct_l_pre[];
extern const u32 g_aac_vme_ucode_imdct_l_fft[];
extern const u32 g_aac_vme_ucode_imdct_l_post0[];
extern const u32 g_aac_vme_ucode_imdct_l_post1[];
extern const u32 g_aac_vme_ucode_imdct_l_post2[];
extern const u32 g_aac_vme_ucode_imdct_l_post3[];
extern const u32 g_aac_vme_ucode_imdct_l_tail0[];
extern const u32 g_aac_vme_ucode_imdct_l_tail1[];
extern const u32 g_aac_vme_ucode_imdct_s_pre[];
extern const u32 g_aac_vme_ucode_imdct_s_fft[];
extern const u32 g_aac_vme_ucode_imdct_s_post0[];
extern const u32 g_aac_vme_ucode_imdct_s_post1[];
extern const u32 g_aac_vme_tbl_cos_l[];
extern const u32 g_aac_vme_tbl_sin_l[];
extern const u32 g_aac_vme_tbl_win_l[];
extern const u32 g_aac_vme_tbl_win_s[];
extern const u32 g_aac_sbr_qmf_tbl0[];
extern const u32 g_aac_sbr_qmf_tbl1[];
extern const u32 g_aac_sbr_qmf_tbl2[];
extern const u32 g_aac_sbr_qmf_tbl3[];
extern const u32 g_aac_sbr_qmf_tbl4[];
extern const u32 g_aac_sbr_qmf_tbl5[];

/* Forward declarations */
void aac_vme_imdct_long_pre(u32 ctx);
void aac_vme_imdct_long_fft(void);
void aac_vme_imdct_long_post(u32 ctx);
void aac_vme_window_long(u32 ctx, u32 win_seq, u8 *prev_shape);
void aac_vme_overlap_add_long(u32 ctx);
void aac_vme_save_overlap_long(u32 ctx);
void aac_vme_imdct_short_pre(u32 ctx);
void aac_vme_imdct_short_fft(void);
void aac_vme_imdct_short_post(u32 ctx);
void aac_vme_window_short(u32 ctx, u8 *prev_shape);
void aac_vme_accum_short(u32 ctx);
void aac_vme_overlap_add_short(u32 ctx);
void aac_sbr_load_qmf_tables_0(void);
void aac_sbr_load_qmf_tables_1(void);
void aac_sbr_load_imdct_tables(void);
s32 aac_sbr_calc_msb_pos(u32 val);
void aac_sbr_update_prev_state(u32 ctx, u32 sbr_elem, u8 *sbr_state);

/* @target 0x8830d580 0x21c aac_vme_pns_lcg_run */
void aac_vme_pns_lcg_run(s32 ch, s32 len, s32 start_bin, u32 *seed, s32 shift)
{
    s32 base = (ch == 0) ? 0 : 0x800;
    s32 addr = base + start_bin;

    *(volatile u32 *)0x44004000 = *seed & 0xffffU;
    *(volatile u32 *)0x44006000 = (*seed >> 8) & 0xffff00U;
    *(volatile u32 *)0x440238f0 = 0x0019660dU;
    *(volatile u32 *)0x440238f4 = 0x19660d00U;
    jpeg_csc_helper_209ec();
    vme_load_microcode(g_aac_vme_ucode_pns);
    jpeg_csc_helper_209b4();
    *(volatile u32 *)0x440f80b4 = (u32)addr + 0x81090000U;
    *(volatile u32 *)0x440f80c0 = 0x0001bfffU + (u32)len;
    *(volatile u32 *)0x440f80d8 = *(volatile u32 *)0x440f80c0;
    *(volatile u32 *)0x440f8138 = *(volatile u32 *)0x440f80c0;
    *(volatile u32 *)0x440f8150 = *(volatile u32 *)0x440f80c0;
    vme_cmd_18_sync();
    jpeg_csc_helper_209ec();
    vme_cmd_02();
    *(volatile u32 *)0x440f80a4 = 0x00017fffU + (u32)len;
    *(volatile u32 *)0x440f80b4 = (u32)addr + 0x82060000U;
    *(volatile u32 *)0x440f809c = (u32)addr + 0x82000000U;
    *(volatile u32 *)0x440f8000 = 0x40a00056U;
    *(volatile u32 *)0x440f8008 = (u32)shift + 0x9c640040U;
    *(volatile u32 *)0x440f8004 = 0x40a00056U;
    *(volatile u32 *)0x440f800c = 0x40a00056U;
    *(volatile u32 *)0x440f8074 = 0x00003288U;
    *(volatile u32 *)0x440f8078 = 0x00003288U;
    *(volatile u32 *)0x440f80a0 = 0x00010000U;
    *(volatile u32 *)0x440f80b8 = 0x00010000U;
    *(volatile u32 *)0x440f80cc = 0x84000638U;
    *(volatile u32 *)0x440f80d0 = 0x00010000U;
    *(volatile u32 *)0x440f8144 = 0x80090000U;
    *(volatile u32 *)0x440f8148 = 0x00010000U;
    *(volatile u32 *)0x440f8158 = 0x04030000U;
    *(volatile u32 *)0x440f80bc = *(volatile u32 *)0x440f80a4;
    *(volatile u32 *)0x440f80d4 = *(volatile u32 *)0x440f80a4;
    *(volatile u32 *)0x440f814c = *(volatile u32 *)0x440f80a4;
    jpeg_csc_helper_209d0();
    *seed = (*(volatile u32 *)0x44004000 & 0xffffU) | ((*(volatile u32 *)0x44006000 & 0xffff00U) << 8);
}

/* @target 0x8830d79c 0xc0 aac_vme_pns_energy_norm */
void aac_vme_pns_energy_norm(s32 ch, s32 len, s32 start_bin, s32 unused, s32 shift)
{
    s32 base = (ch == 0) ? 0 : 0x800;

    (void)unused;
    vme_cmd_18_sync();
    jpeg_csc_helper_209ec();
    vme_cmd_02();
    *(volatile u32 *)0x440f8000 = (u32)shift + 0x12200040U;
    *(volatile u32 *)0x440f80a0 = (u32)len + 0xffffU;
    *(volatile u32 *)0x440f80b4 = (u32)(start_bin + base) + 0x84060000U;
    *(volatile u32 *)0x440f809c = (u32)(start_bin + base) + 0x84000000U;
    *(volatile u32 *)0x440f8074 = 0x00003288U;
    *(volatile u32 *)0x440f8078 = 0x00003288U;
    *(volatile u32 *)0x440f80cc = 0x8400063aU;
    *(volatile u32 *)0x440f80d0 = 0x00010000U;
    *(volatile u32 *)0x440f80b8 = *(volatile u32 *)0x440f80a0;
    jpeg_csc_helper_209d0();
}

/* @target 0x8830d85c 0x24 aac_vme_pns_sync */
void aac_vme_pns_sync(void)
{
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();
}

/* @target 0x8830d880 0x3ac aac_vme_pns_process */
void aac_vme_pns_process(u32 ctx, u32 info, s32 ch, s32 ch_idx)
{
    const s16 *sf_ptr = *(const s16 **)(ctx + 0x4350 + (u32)ch * 4);
    const u8 *grp_ptr = *(const u8 **)(ctx + 0x4470 + (u32)ch_idx * 4);
    const u8 *cb_ptr = *(const u8 **)(ctx + 0x4458 + (u32)ch * 4);
    u32 *corr_seeds = (u32 *)(ctx + 0x5d54);
    s32 ch_off = (ch == 0) ? 0 : 0x800;
    s32 nwin = *(s32 *)(info + 4);
    s32 w = 0, g_end = 0, bin_base = 0;

    me_vme_bus_enable();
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
                if (cb == 13 || cb == 'q') {
                    u32 *seed_p;
                    s32 len = top - prev;
                    s32 nrg;
                    s32 sh;

                    jpeg_csc_helper_209d0();
                    if (cb == 13) {
                        corr_seeds[sfb] = *(u32 *)(ctx + 0x5d50);
                        seed_p = (u32 *)(ctx + 0x5d50);
                    } else {
                        seed_p = &corr_seeds[sfb];
                    }
                    aac_vme_hw_0d42c((u32)(bin_base + prev), ch, (u32)len, (u32)seed_p);
                    nrg = (s32)sf_ptr[sfb];
                    if (nrg < 0) {
                        if (nrg < -60) {
                            sh = 0;
                            *(volatile u32 *)0x440238ec = 0;
                        } else {
                            *(volatile s32 *)0x440238ec = g_aac_sf_pow2_frac[nrg & 3];
                            sh = (~nrg >> 2) + 20;
                        }
                    } else {
                        *(volatile s32 *)0x440238ec = g_aac_sf_pow2_frac[nrg & 3];
                        sh = 19 - (nrg >> 2);
                    }
                    vme_cmd_02();
                    *(volatile u32 *)0x440f8000 = (u32)(sh - *(s32 *)(ctx + 0x2094)) + 0x40a00054U;
                    *(volatile u32 *)0x440f80b4 = (u32)(bin_base + prev + ch_off) + 0x84060000U;
                    *(volatile u32 *)0x440f809c = (u32)(bin_base + prev + ch_off) + 0x84000000U;
                    *(volatile u32 *)0x440f8074 = 0x00003288U;
                    *(volatile u32 *)0x440f80a0 = (u32)len + 0xffffU;
                    *(volatile u32 *)0x440f8078 = 0x00003288U;
                    *(volatile u32 *)0x440f80cc = 0x8400063bU;
                    *(volatile u32 *)0x440f80d0 = 0x00010000U;
                    *(volatile u32 *)0x440f80b8 = *(volatile u32 *)0x440f80a0;
                    jpeg_csc_helper_209d0();
                    vme_cmd_18_sync();
                }
                prev = top;
            }
            bin_base += *(s32 *)(info + 0x10 + (u32)w * 4);
            sf_ptr += nsfb;
            w++;
        }
        {
            s32 step = *(s32 *)(info + 0x2c + (u32)w * 4);
            corr_seeds += step;
            cb_ptr += step;
        }
    }
    jpeg_csc_helper_209d0();
    me_vme_bus_disable();
}

/* @target 0x8830dc2c 0x94 aac_vme_load_imdct_tables */
void aac_vme_load_imdct_tables(void)
{
    me_vme_bus_enable();
    vme_dma_load_a(g_aac_vme_tbl_cos_l, 0x8000, 0x3e0);
    jpeg_csc_helper_209b4();
    vme_dma_load_a(g_aac_vme_tbl_sin_l, 0x8800, 0x3e0);
    jpeg_csc_helper_209b4();
    vme_dma_load_a(g_aac_vme_tbl_win_l, 0x9000, 0x800);
    jpeg_csc_helper_209b4();
    vme_dma_load_a(g_aac_vme_tbl_win_s, 0x9800, 0x800);
    jpeg_csc_helper_209b4();
    me_vme_bus_disable();
}

/* @target 0x8830dcc0 0x234 aac_vme_window_long */
void aac_vme_window_long(u32 ctx, u32 win_seq, u8 *prev_shape)
{
    s32 left_win = (win_seq <= 1U) ? 0 : ((win_seq == 3U) ? 2 : 1);
    s32 right_win = (win_seq == 0U || win_seq == 3U) ? 0 : ((win_seq == 1U) ? 2 : 1);
    s32 neg_sh = -*(s32 *)(ctx + 0x20a8);

    vme_cmd_02();
    if (left_win == 0) {
        *(volatile u32 *)0x440f8008 = (u32)neg_sh + 0x61200c57U;
        *(volatile u32 *)0x440f8114 = (u32)prev_shape[1] * 0x400U + 0x84000000U;
        *(volatile u32 *)0x440f8118 = 0x000103ffU;
        *(volatile u32 *)0x440f812c = 0x84000400U;
        *(volatile u32 *)0x440f8130 = 0x000103ffU;
        *(volatile u32 *)0x440f8144 = 0x84060400U;
        *(volatile u32 *)0x440f8148 = 0x000103ffU;
    } else if ((u32)(left_win - 2) < 2U) {
        *(volatile u32 *)0x440f8008 = (u32)neg_sh + 0x61a00c57U;
        *(volatile u32 *)0x440f815c = (u32)prev_shape[1] * 0x400U + 0x84000000U;
        *(volatile u32 *)0x440f8160 = 0x000103ffU;
        *(volatile u32 *)0x440f812c = 0x84000400U;
        *(volatile u32 *)0x440f8130 = 0x000103ffU;
        *(volatile u32 *)0x440f8144 = 0x84060400U;
        *(volatile u32 *)0x440f8148 = 0x000103ffU;
    }
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();

    vme_cmd_02();
    if (right_win == 0) {
        *(volatile u32 *)0x440f800c = (u32)neg_sh + 0x71200c57U;
        *(volatile u32 *)0x440f8114 = (u32)prev_shape[0] * 0x400U + 0x84000000U;
        *(volatile u32 *)0x440f8118 = 0x000103ffU;
        *(volatile u32 *)0x440f8124 = 0x10020000U;
        *(volatile u32 *)0x440f8174 = 0x84000400U;
        *(volatile u32 *)0x440f8178 = 0x000103ffU;
        *(volatile u32 *)0x440f818c = 0x84060400U;
        *(volatile u32 *)0x440f8190 = 0x000103ffU;
    } else if ((u32)(right_win - 2) < 2U) {
        *(volatile u32 *)0x440f800c = (u32)neg_sh + 0x71a00c57U;
        *(volatile u32 *)0x440f815c = (u32)prev_shape[0] * 0x400U + 0x84000000U;
        *(volatile u32 *)0x440f8160 = 0x000103ffU;
        *(volatile u32 *)0x440f816c = 0x10020000U;
        *(volatile u32 *)0x440f8174 = 0x84000400U;
        *(volatile u32 *)0x440f8178 = 0x000103ffU;
        *(volatile u32 *)0x440f818c = 0x84060400U;
        *(volatile u32 *)0x440f8190 = 0x000103ffU;
    }
    prev_shape[1] = prev_shape[0];
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
}

/* @target 0x8830def4 0x164 aac_vme_window_short */
void aac_vme_window_short(u32 ctx, u8 *prev_shape)
{
    s32 neg_sh = -*(s32 *)(ctx + 0x20a8);

    vme_cmd_02();
    *(volatile u32 *)0x440f812c = 0x84000400U;
    *(volatile u32 *)0x440f8130 = 0x0001007fU;
    *(volatile u32 *)0x440f8144 = 0x84060400U;
    *(volatile u32 *)0x440f8148 = 0x0001007fU;
    if (prev_shape[1] == 0) {
        *(volatile u32 *)0x440f8084 = 0x84000360U;
        *(volatile u32 *)0x440f8088 = 0x0001007fU;
        *(volatile u32 *)0x440f8008 = (u32)neg_sh + 0x60200c57U;
    } else {
        *(volatile u32 *)0x440f80cc = 0x84000360U;
        *(volatile u32 *)0x440f80d0 = 0x0001007fU;
        *(volatile u32 *)0x440f8008 = (u32)neg_sh + 0x60a00c57U;
    }
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();

    vme_cmd_02();
    *(volatile u32 *)0x440f812c = 0x84000480U;
    *(volatile u32 *)0x440f8130 = 0x0001007fU;
    *(volatile u32 *)0x440f8144 = 0x84060480U;
    *(volatile u32 *)0x440f8148 = 0x0001007fU;
    if (prev_shape[0] == 0) {
        *(volatile u32 *)0x440f8084 = 0x84000360U;
        *(volatile u32 *)0x440f8088 = 0x0001007fU;
        *(volatile u32 *)0x440f8094 = 0x10020000U;
        *(volatile u32 *)0x440f8008 = (u32)neg_sh + 0x60200c57U;
    } else {
        *(volatile u32 *)0x440f80cc = 0x84000360U;
        *(volatile u32 *)0x440f80d0 = 0x0001007fU;
        *(volatile u32 *)0x440f80dc = 0x10020000U;
        *(volatile u32 *)0x440f8008 = (u32)neg_sh + 0x60a00c57U;
    }
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
    prev_shape[1] = prev_shape[0];
}

/* @target 0x8830e058 0x250 aac_vme_imdct_channel */
s32 aac_vme_imdct_channel(u32 ctx, s32 ch_idx, s32 ch)
{
    u8 win_seq = *(u8 *)(ctx + 0x5246 + (u32)ch_idx);
    s32 i;

    aac_fn_07794(ctx, ch);
    *(s32 *)(ctx + 0x20b0) = ch;
    me_vme_bus_enable();
    if (*(s32 *)(ctx + 0x20ac) == 2 && ch == 0) {
        if (*(u8 *)(ctx + 0x5f74) == 0) {
            vme_dma_raw_a(0x8c00, 0x800, 0x400);
        } else {
            me_dcache_writeback_range((void *)(ctx + 0x210c), 0x1000);
            vme_dma_load_b((void *)(ctx + 0x210c), 0x800, 0x400);
        }
        jpeg_csc_helper_209b4();
    }

    if (win_seq < 2 || win_seq == 3) {
        aac_vme_imdct_long_pre(ctx);
        aac_vme_imdct_long_fft();
        aac_vme_imdct_long_post(ctx);
        aac_vme_window_long(ctx, win_seq, (u8 *)(ctx + 0x544e + (u32)ch * 2));
        aac_vme_overlap_add_long(ctx);
        aac_vme_save_overlap_long(ctx);
    } else {
        vme_dma_load_a((const void *)(ctx + (u32)ch * 0x1000 + 0x240), 0x1880, 0x380);
        jpeg_csc_helper_209b4();
        vme_cmd_21(0x1c00, 0x400);
        jpeg_csc_helper_209b4();
        *(u32 *)(ctx + 0x20c0) = 0x1c0;
        *(u32 *)(ctx + 0x20bc) = 0;
        for (i = 0; i < 8; i++) {
            aac_vme_imdct_short_pre(ctx);
            aac_vme_imdct_short_fft();
            aac_vme_imdct_short_post(ctx);
            aac_vme_window_short(ctx, (u8 *)(ctx + 0x544e + (u32)ch * 2));
            *(s32 *)(ctx + 0x20bc) += 0x80;
            aac_vme_accum_short(ctx);
            *(s32 *)(ctx + 0x20c0) += 0x80;
        }
        aac_vme_overlap_add_short(ctx);
    }

    if (*(u8 *)(ctx + 0x5f74) == 0 && *(s32 *)(ctx + 0x20ac) == 2 && ch == 0) {
        vme_cmd_02();
        *(volatile u32 *)0x440f8004 = 0x40808000U;
        *(volatile u32 *)0x440f80cc = 0x84000400U;
        *(volatile u32 *)0x440f80d0 = 0x000103ffU;
        *(volatile u32 *)0x440f80fc = 0x84060000U;
        *(volatile u32 *)0x440f8100 = 0x000103ffU;
        vme_cmd_18_sync();
        jpeg_csc_helper_209d0();
    }
    me_vme_bus_disable();
    return 0;
}

/* @target 0x8830e2a8 0x218 aac_vme_overlap_add_long */
void aac_vme_overlap_add_long(u32 ctx)
{
    s32 ch = *(s32 *)(ctx + 0x20b0);
    s32 bps = *(s32 *)(ctx + 0x545c);

    jpeg_csc_helper_209d0();
    vme_dma_load_a((const void *)(ctx + (u32)ch * 0x1000 + 0x40), (ch == 0) ? 0x400U : 0xc00U, 0x400);
    jpeg_csc_helper_209b4();
    vme_cmd_02();

    if (*(u8 *)(ctx + 0x5f74) == 0) {
        if (bps == 24) {
            if (ch == 0) {
                *(volatile u32 *)0x440f8000 = 0x43020000U;
                *(volatile u32 *)0x440f8074 = 0x00003010U;
                *(volatile u32 *)0x440f809c = 0x84000400U;
                *(volatile u32 *)0x440f80a0 = 0x000103ffU;
            } else {
                *(volatile u32 *)0x440f8000 = 0x53020000U;
                *(volatile u32 *)0x440f8074 = 0x00003110U;
                *(volatile u32 *)0x440f80e4 = 0x84000400U;
                *(volatile u32 *)0x440f80e8 = 0x000103ffU;
            }
            *(volatile u32 *)0x440f8008 = 0x044a4c00U;
            *(volatile u32 *)0x440f8004 = 0x04024000U;
            *(volatile u32 *)0x440f8144 = 0x840c0000U;
            *(volatile u32 *)0x440f802c = 0x40;
            *(volatile u32 *)0x440f8034 = 1;
            *(volatile u32 *)0x440f8148 = 0x000103ffU;
            vme_cmd_18_sync();
            jpeg_csc_helper_209d0();
            return;
        }
        *(volatile u32 *)0x440f8008 = (u32)(bps * 0x80) + ((ch == 0) ? 0x43020047U : 0x53020047U);
    } else {
        *(volatile u32 *)0x440f8008 = (ch == 0) ? 0x43020c00U : 0x53020c00U;
    }

    if (ch == 0) {
        *(volatile u32 *)0x440f8074 = 0x00003010U;
        *(volatile u32 *)0x440f809c = 0x84000400U;
        *(volatile u32 *)0x440f80a0 = 0x000103ffU;
    } else {
        *(volatile u32 *)0x440f8074 = 0x00003110U;
        *(volatile u32 *)0x440f80e4 = 0x84000400U;
        *(volatile u32 *)0x440f80e8 = 0x000103ffU;
    }
    *(volatile u32 *)0x440f8144 = 0x84060000U;
    *(volatile u32 *)0x440f8148 = 0x000103ffU;
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();
}

/* @target 0x8830e4c0 0x54 aac_vme_save_overlap_long */
void aac_vme_save_overlap_long(u32 ctx)
{
    s32 ch = *(s32 *)(ctx + 0x20b0);
    jpeg_csc_helper_209d0();
    vme_dma_load_b((void *)(ctx + (u32)ch * 0x1000 + 0x40), 0x1c00, 0x400);
    jpeg_csc_helper_209b4();
}

/* @target 0x8830e514 0x90 aac_vme_accum_short */
void aac_vme_accum_short(u32 ctx)
{
    u32 off = *(u32 *)(ctx + 0x20c0);
    vme_cmd_02();
    *(volatile u32 *)0x440f8060 = 0x00600001U;
    *(volatile u32 *)0x440f8064 = 0xc0600040U;
    *(volatile u32 *)0x440f812c = 0x84000400U;
    *(volatile u32 *)0x440f8130 = 0x000100ffU;
    *(volatile u32 *)0x440f8174 = off + 0x84000000U;
    *(volatile u32 *)0x440f8178 = 0x000100ffU;
    *(volatile u32 *)0x440f818c = off + 0x84030000U;
    *(volatile u32 *)0x440f8190 = 0x000100ffU;
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
}

/* @target 0x8830e5a4 0x188 aac_vme_overlap_add_short */
void aac_vme_overlap_add_short(u32 ctx)
{
    s32 ch = *(s32 *)(ctx + 0x20b0);
    s32 bps = *(s32 *)(ctx + 0x545c);

    jpeg_csc_helper_209d0();
    vme_dma_load_a((const void *)(ctx + (u32)ch * 0x1000 + 0x40), 0x1800, 0x80);
    jpeg_csc_helper_209b4();
    if (*(u8 *)(ctx + 0x5f74) == 0) {
        vme_cmd_02();
        if (bps == 24) {
            *(volatile u32 *)0x440f8000 = 0x03824000U;
            *(volatile u32 *)0x440f8008 = 0x040a4c00U;
            *(volatile u32 *)0x440f8144 = 0x84090000U;
            *(volatile u32 *)0x440f8024 = 0x40;
            *(volatile u32 *)0x440f8034 = 1;
        } else {
            *(volatile u32 *)0x440f8000 = (u32)(bps * 0x80) + 0x03a04047U;
            *(volatile u32 *)0x440f8008 = 0x04008000U;
            *(volatile u32 *)0x440f8144 = 0x84090000U;
            *(volatile u32 *)0x440f8024 = 1;
        }
    } else {
        *(volatile u32 *)0x440f8008 = 0x03808000U;
        *(volatile u32 *)0x440f8144 = 0x84060000U;
    }
    *(volatile u32 *)0x440f8178 = 0x000103ffU;
    *(volatile u32 *)0x440f8174 = 0x84000000U;
    *(volatile u32 *)0x440f8148 = 0x000103ffU;
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();
    vme_dma_load_b((void *)(ctx + (u32)ch * 0x1000 + 0x40), 0x1c00, 0x400);
    jpeg_csc_helper_209b4();
}

/* @target 0x8830e72c 0x1dc aac_vme_imdct_long_pre */
void aac_vme_imdct_long_pre(u32 ctx)
{
    s32 sh = *(s32 *)(ctx + 0x20a8);

    vme_cmd_02();
    if (*(s32 *)(ctx + 0x20b0) == 0) {
        *(volatile u32 *)0x440f8004 = 0x02008000U;
        *(volatile u32 *)0x440f809c = 0x84000001U;
        *(volatile u32 *)0x440f80a0 = 0x000203feU;
        *(volatile u32 *)0x440f80ac = 0x10020000U;
        *(volatile u32 *)0x440f80fc = 0x84060001U;
        *(volatile u32 *)0x440f8100 = 0x000203feU;
        *(volatile u32 *)0x440f810c = 0x10020000U;
    } else {
        *(volatile u32 *)0x440f8000 = 0x02808000U;
        *(volatile u32 *)0x440f80b4 = 0x84060000U;
        *(volatile u32 *)0x440f80b8 = 0x000203feU;
        *(volatile u32 *)0x440f80e4 = 0x84000000U;
        *(volatile u32 *)0x440f80e8 = 0x000203feU;
    }
    vme_cmd_18_sync();
    jpeg_csc_helper_209ec();
    vme_load_microcode(g_aac_vme_ucode_imdct_l_pre);
    jpeg_csc_helper_209b4();
    if (sh != 1) {
        *(volatile u32 *)0x440f8000 = (u32)sh + 0x50200054U;
        *(volatile u32 *)0x440f8004 = (u32)sh + 0x40a00054U;
        *(volatile u32 *)0x440f8008 = (u32)sh + 0x40208054U;
        *(volatile u32 *)0x440f800c = (u32)sh + 0x50a00054U;
    }
    *(volatile u32 *)0x440f81a0 = 0x20030009U;
    *(volatile u32 *)0x440f8158 = 0x20030009U;
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
}

/* @target 0x8830e908 0x27c aac_vme_imdct_long_post */
void aac_vme_imdct_long_post(u32 ctx)
{
    s32 sh = *(s32 *)(ctx + 0x2094);

    vme_load_microcode(g_aac_vme_ucode_imdct_l_post0);
    jpeg_csc_helper_209b4();
    if (sh != 0) {
        *(volatile u32 *)0x440f8000 = (u32)sh + 0x40200c56U;
        *(volatile u32 *)0x440f8004 = (u32)sh + 0x60a00c56U;
        *(volatile u32 *)0x440f8008 = (u32)sh + 0x60200c56U;
        *(volatile u32 *)0x440f800c = (u32)sh + 0x40a00c56U;
    }
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();

    vme_load_microcode(g_aac_vme_ucode_imdct_l_post1);
    jpeg_csc_helper_209b4();
    if (sh != 0) {
        *(volatile u32 *)0x440f8000 = (u32)sh + 0x50200c56U;
        *(volatile u32 *)0x440f8004 = (u32)sh + 0x70a00c56U;
        *(volatile u32 *)0x440f8008 = (u32)sh + 0x70200c56U;
        *(volatile u32 *)0x440f800c = (u32)sh + 0x50a00c56U;
    }
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();

    vme_load_microcode(g_aac_vme_ucode_imdct_l_post2);
    jpeg_csc_helper_209b4();
    if (sh != 0) {
        *(volatile u32 *)0x440f8000 = (u32)sh + 0x40200c56U;
        *(volatile u32 *)0x440f8004 = (u32)sh + 0x60a00c56U;
        *(volatile u32 *)0x440f8008 = (u32)sh + 0x60200c56U;
        *(volatile u32 *)0x440f800c = (u32)sh + 0x40a00c56U;
    }
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();

    vme_load_microcode(g_aac_vme_ucode_imdct_l_post3);
    jpeg_csc_helper_209b4();
    if (sh != 0) {
        *(volatile u32 *)0x440f8000 = (u32)sh + 0x50200c56U;
        *(volatile u32 *)0x440f8004 = (u32)sh + 0x70a00c56U;
        *(volatile u32 *)0x440f8008 = (u32)sh + 0x70200c56U;
        *(volatile u32 *)0x440f800c = (u32)sh + 0x50a00c56U;
    }
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();

    vme_cmd_02();
    vme_dma_load_c(g_aac_vme_ucode_imdct_l_tail0, 0x4b, 0x1e);
    jpeg_csc_helper_209b4();
    *(volatile u32 *)0x440f8008 = 0x0302c000U;
    *(volatile u32 *)0x440f800c = 0x03808000U;
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();

    vme_cmd_02();
    vme_dma_load_c(g_aac_vme_ucode_imdct_l_tail1, 0x4b, 0x1e);
    jpeg_csc_helper_209b4();
    *(volatile u32 *)0x440f8008 = 0x0302c000U;
    *(volatile u32 *)0x440f800c = 0x03808000U;
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
}

/* @target 0x8830eb84 0xa0 aac_vme_imdct_long_fft */
void aac_vme_imdct_long_fft(void)
{
    vme_cmd_02();
    *(volatile u32 *)0x440f8000 = 0x03808000U;
    *(volatile u32 *)0x440f8004 = 0x03808000U;
    *(volatile u32 *)0x440f800c = 0x03008000U;
    *(volatile u32 *)0x440f8074 = 0x00002210U;
    *(volatile u32 *)0x440f8078 = 0x00000200U;
    *(volatile u32 *)0x440f80b4 = 0x84060000U;
    *(volatile u32 *)0x440f80b8 = 0x000101ffU;
    *(volatile u32 *)0x440f812c = 0x84000000U;
    *(volatile u32 *)0x440f8130 = 0x000101ffU;
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
    vme_load_microcode(g_aac_vme_ucode_imdct_l_fft);
    jpeg_csc_helper_209b4();
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
}

/* @target 0x8830ec24 0x23c aac_vme_imdct_short_pre */
void aac_vme_imdct_short_pre(u32 ctx)
{
    s32 sh = *(s32 *)(ctx + 0x20a8);
    u32 off = *(u32 *)(ctx + 0x20bc);

    jpeg_csc_helper_209d0();
    vme_cmd_02();
    if (*(s32 *)(ctx + 0x20b0) == 0) {
        *(volatile u32 *)0x440f8004 = 0x02008000U;
        *(volatile u32 *)0x440f809c = off + 0x84000001U;
        *(volatile u32 *)0x440f80a0 = 0x0002007eU;
        *(volatile u32 *)0x440f80ac = 0x10020000U;
        *(volatile u32 *)0x440f80fc = off + 0x84060001U;
        *(volatile u32 *)0x440f8100 = 0x0002007eU;
        *(volatile u32 *)0x440f810c = 0x10020000U;
    } else {
        *(volatile u32 *)0x440f8000 = 0x02808000U;
        *(volatile u32 *)0x440f80b4 = off + 0x84060000U;
        *(volatile u32 *)0x440f80b8 = 0x0002007eU;
        *(volatile u32 *)0x440f80e4 = off + 0x84000000U;
        *(volatile u32 *)0x440f80e8 = 0x0002007eU;
    }
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
    vme_load_microcode(g_aac_vme_ucode_imdct_s_pre);
    jpeg_csc_helper_209b4();
    if (sh != 1) {
        *(volatile u32 *)0x440f8000 = (u32)sh + 0x50200054U;
        *(volatile u32 *)0x440f8004 = (u32)sh + 0x40a00054U;
        *(volatile u32 *)0x440f8008 = (u32)sh + 0x40208054U;
        *(volatile u32 *)0x440f800c = (u32)sh + 0x50a00054U;
    }
    *(volatile u32 *)0x440f809c = off + 0x84000000U;
    *(volatile u32 *)0x440f80e4 = off + 0x84000001U;
    *(volatile u32 *)0x440f81a0 = 0x20030006U;
    *(volatile u32 *)0x440f8158 = 0x20030006U;
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
}

/* @target 0x8830ee60 0x2fc aac_vme_imdct_short_post */
void aac_vme_imdct_short_post(u32 ctx)
{
    s32 sh = *(s32 *)(ctx + 0x2094);

    vme_load_microcode(g_aac_vme_ucode_imdct_s_post0);
    jpeg_csc_helper_209b4();
    if (sh != 3) {
        *(volatile u32 *)0x440f8000 = (u32)sh + 0x60200c53U;
        *(volatile u32 *)0x440f8004 = (u32)sh + 0x40a00c53U;
        *(volatile u32 *)0x440f8008 = (u32)sh + 0x40200c53U;
        *(volatile u32 *)0x440f800c = (u32)sh + 0x60a00c53U;
    }
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();

    vme_load_microcode(g_aac_vme_ucode_imdct_s_post1);
    jpeg_csc_helper_209b4();
    if (sh != 3) {
        *(volatile u32 *)0x440f8000 = (u32)sh + 0x70200c53U;
        *(volatile u32 *)0x440f8004 = (u32)sh + 0x50a00c53U;
        *(volatile u32 *)0x440f8008 = (u32)sh + 0x50200c53U;
        *(volatile u32 *)0x440f800c = (u32)sh + 0x70a00c53U;
    }
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();

    vme_cmd_02();
    *(volatile u32 *)0x440f8008 = 0x03008000U;
    *(volatile u32 *)0x440f812c = 0x84000481U;
    *(volatile u32 *)0x440f8130 = 0x0002003eU;
    *(volatile u32 *)0x440f813c = 0x10020000U;
    *(volatile u32 *)0x440f8144 = 0x840604c0U;
    *(volatile u32 *)0x440f8148 = 0x0002003eU;
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();

    vme_cmd_02();
    *(volatile u32 *)0x440f8000 = 0x02964000U;
    *(volatile u32 *)0x440f8004 = 0x84da8000U;
    *(volatile u32 *)0x440f8008 = 0x0442c000U;
    *(volatile u32 *)0x440f800c = 0x02808000U;
    *(volatile u32 *)0x440f8024 = 0x00800000U;
    *(volatile u32 *)0x440f802c = 0x00800001U;
    *(volatile u32 *)0x440f80e4 = 0x84000440U;
    *(volatile u32 *)0x440f80e8 = 0x0002003eU;
    *(volatile u32 *)0x440f8144 = 0x840c0401U;
    *(volatile u32 *)0x440f8148 = 0x0002003eU;
    *(volatile u32 *)0x440f8154 = 0x10020000U;
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();

    vme_cmd_02();
    *(volatile u32 *)0x440f8000 = 0x03164000U;
    *(volatile u32 *)0x440f8004 = 0x84da8000U;
    *(volatile u32 *)0x440f8008 = 0x0442c000U;
    *(volatile u32 *)0x440f800c = 0x03008000U;
    *(volatile u32 *)0x440f8024 = 0x00800000U;
    *(volatile u32 *)0x440f802c = 0x00800001U;
    *(volatile u32 *)0x440f812c = 0x84000441U;
    *(volatile u32 *)0x440f8130 = 0x0002003eU;
    *(volatile u32 *)0x440f813c = 0x10020000U;
    *(volatile u32 *)0x440f8144 = 0x840c0400U;
    *(volatile u32 *)0x440f8148 = 0x0002003eU;
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();

    vme_cmd_02();
    *(volatile u32 *)0x440f8008 = 0x02808000U;
    *(volatile u32 *)0x440f80e4 = 0x84000480U;
    *(volatile u32 *)0x440f80e8 = 0x0002003eU;
    *(volatile u32 *)0x440f8144 = 0x840604c1U;
    *(volatile u32 *)0x440f8148 = 0x0002003eU;
    *(volatile u32 *)0x440f8154 = 0x10020000U;
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();

    vme_cmd_02();
    *(volatile u32 *)0x440f8008 = 0x02808000U;
    *(volatile u32 *)0x440f80e4 = 0x84000440U;
    *(volatile u32 *)0x440f80e8 = 0x0002007eU;
    *(volatile u32 *)0x440f8144 = 0x84060440U;
    *(volatile u32 *)0x440f8148 = 0x0002007eU;
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
}

/* @target 0x8830f15c 0xa0 aac_vme_imdct_short_fft */
void aac_vme_imdct_short_fft(void)
{
    vme_cmd_02();
    *(volatile u32 *)0x440f8000 = 0x03808000U;
    *(volatile u32 *)0x440f8004 = 0x03808000U;
    *(volatile u32 *)0x440f800c = 0x03008000U;
    *(volatile u32 *)0x440f8074 = 0x00002210U;
    *(volatile u32 *)0x440f8078 = 0x00000200U;
    *(volatile u32 *)0x440f80b4 = 0x84060000U;
    *(volatile u32 *)0x440f80b8 = 0x0001003fU;
    *(volatile u32 *)0x440f812c = 0x84000000U;
    *(volatile u32 *)0x440f8130 = 0x0001003fU;
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
    vme_load_microcode(g_aac_vme_ucode_imdct_s_fft);
    jpeg_csc_helper_209b4();
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
}

/* @target 0x8830f1fc 0xe8 aac_sbr_sr_to_idx */
s32 aac_sbr_sr_to_idx(u32 sr, u32 *idx_out)
{
    static const u32 s_sr[13] = {
        96000, 88200, 64000, 48000, 44100, 32000, 24000,
        22050, 16000, 12000, 11025, 8000, 7
    };
    u32 i;
    for (i = 0; i < 13U; i++) {
        if (sr == s_sr[i]) {
            *idx_out = i;
            return 0;
        }
    }
    *idx_out = 0;
    return -1;
}

/* @target 0x8830f2e4 0x168 aac_sbr_init_context */
void aac_sbr_init_context(u32 ctx)
{
    s32 i, j;

    for (i = 0; i < 2; i++) {
        u32 e = ctx + 0x8bb4 + (u32)i * 0x1f0;
        *(u8 *)(e + 5) = 1;
        *(u8 *)(e + 6) = 5;
        *(u8 *)(e + 9) = 2;
        *(u8 *)(e + 10) = 1;
        *(u8 *)(e + 11) = 2;
        *(u8 *)(e + 12) = 2;
        *(u8 *)(e + 13) = 2;
        *(u8 *)(e + 14) = 1;
        *(u8 *)(e + 15) = 1;
        *(u8 *)(e + 0x1de) = 2;
        *(u8 *)(e + 0x1df) = 8;
        *(u8 *)(e + 0x1e1) = 0;
        *(u8 *)(e + 0x1e5) = 0xff;
        *(u8 *)(e + 0x1eb) = 0x20;
        if (*(s32 *)(ctx + 0x5f54) == 0x3c0) {
            *(u8 *)(e + 0x15b) = 0x0f;
            *(u8 *)(e + 0x15c) = 0x1e;
        } else {
            *(u8 *)(e + 0x15b) = 0x10;
            *(u8 *)(e + 0x15c) = 0x20;
        }
    }

    for (i = 0; i < 2; i++) {
        u32 *p = (u32 *)(ctx + 0xabd0 + (u32)i * 0x5b40);
        *(u8 *)(p - 0x3d6) = 0xff;
        p[-0x46d] = ctx + 0x61f8;
        p[-0x46c] = 0;
        p[0] = 0x17;
        p[1] = 7;
        p[0x6b2] = 0x16;
        p[0x96f] = 0x17;
        p[0x970] = 0x17;
    }

    *(u32 *)(ctx + 0x14d80) = 0x16;
    for (i = 0; i < 5; i++) {
        u32 *q = (u32 *)(ctx + 0x157ac + (u32)i * 0x100);
        for (j = 0; j < 64; j++) {
            q[j] = 0;
            q[j - 0x285] = 0;
            q[j + 0x502] = 0;
        }
        *(u32 *)(ctx + 0x15298 + (u32)i * 4) = 0;
    }
    *(u32 *)(ctx + 0x61f8) = 0x17;
    *(u32 *)(ctx + 0x15cac) = 0x17;
    *(u32 *)(ctx + 0x8abc) = 0x17;
}

/* @target 0x8830f44c 0x38 aac_sbr_load_qmf_tables_0 */
void aac_sbr_load_qmf_tables_0(void)
{
    vme_dma_load_a(g_aac_sbr_qmf_tbl0, 0x8400, 0x400);
    jpeg_csc_helper_209b4();
    aac_sbr_load_qmf_tables_1();
}

/* @target 0x8830f484 0x30 aac_sbr_load_qmf_tables_1 */
void aac_sbr_load_qmf_tables_1(void)
{
    vme_dma_load_a(g_aac_sbr_qmf_tbl1, 0x8800, 0x180);
    jpeg_csc_helper_209b4();
}

/* @target 0x8830f4b4 0x68 aac_sbr_load_qmf_synth_tables */
void aac_sbr_load_qmf_synth_tables(void)
{
    vme_dma_load_a(g_aac_sbr_qmf_tbl2, 0x8200, 0x40);
    jpeg_csc_helper_209b4();
    vme_dma_load_a(g_aac_sbr_qmf_tbl3, 0x8000, 0x200);
    jpeg_csc_helper_209b4();
    vme_dma_load_a(g_aac_sbr_qmf_tbl4, 0x8800, 0x200);
    jpeg_csc_helper_209b4();
}

/* @target 0x8830f51c 0x30 aac_sbr_load_qmf_aux_table */
void aac_sbr_load_qmf_aux_table(void)
{
    vme_dma_load_a(g_aac_sbr_qmf_tbl5, 0x8880, 0x100);
    jpeg_csc_helper_209b4();
}

/* @target 0x8830f54c 0x84 aac_sbr_load_imdct_tables */
void aac_sbr_load_imdct_tables(void)
{
    vme_dma_load_a(g_aac_vme_tbl_cos_l, 0x8000, 0x3e0);
    jpeg_csc_helper_209b4();
    vme_dma_load_a(g_aac_vme_tbl_sin_l, 0x8800, 0x3e0);
    jpeg_csc_helper_209b4();
    vme_dma_load_a(g_aac_vme_tbl_win_l, 0x9000, 0x800);
    jpeg_csc_helper_209b4();
    vme_dma_load_a(g_aac_vme_tbl_win_s, 0x9800, 0x800);
    jpeg_csc_helper_209b4();
}

/* @target 0x8830f5d0 0x4d0 aac_sbr_vme_merge_qmf */
s32 aac_sbr_vme_merge_qmf(u32 ctx, u32 sbr_elem, u32 sbr_state)
{
    u32 kx_prev = 0x20, t_start = 0x20, kx_cur = 0x20;
    s32 e_hi_cur, e_hi_prev, e_lo_cur, e_lo_prev, e_min;
    s32 s_hi_cur, s_hi_prev, s_lo_cur, s_lo_prev;
    const s32 *qmf_hdr;

    if (*(s32 *)(sbr_state + 0xa8c) == 1) {
        kx_cur = *(u8 *)(sbr_elem + 0xd7);
        t_start = *(u8 *)(sbr_state + 0x78);
        kx_prev = *(u8 *)(sbr_elem + 0x1eb);
    }
    qmf_hdr = *(const s32 **)(sbr_state + 0xa88);
    e_hi_cur = qmf_hdr[0];
    e_lo_cur = qmf_hdr[0xa31];
    e_lo_prev = *(s32 *)(sbr_state + 0x41f8);
    e_hi_prev = *(s32 *)(sbr_state + 0x41fc);

    e_min = e_hi_cur;
    if (e_hi_prev < e_min) e_min = e_hi_prev;
    if (e_lo_prev < e_min) e_min = e_lo_prev;
    if (e_lo_cur < e_min) e_min = e_lo_cur;

    s_hi_cur = e_hi_cur - e_min; if (s_hi_cur > 23) s_hi_cur = 23;
    s_lo_prev = e_lo_prev - e_min; if (s_lo_prev > 23) s_lo_prev = 23;
    s_lo_cur = e_lo_cur - e_min; if (s_lo_cur > 23) s_lo_cur = 23;
    s_hi_prev = e_hi_prev - e_min; if (s_hi_prev > 23) s_hi_prev = 23;

    if (t_start < 32U) {
        u32 base = t_start * 64U + kx_cur;
        vme_cmd_02();
        *(volatile u32 *)0x440f80a0 = 0x0001003fU - kx_cur;
        *(volatile u32 *)0x440f80a4 = (31U - t_start) * 64U + 0x00408000U;
        *(volatile u32 *)0x440f809c = base + 0x8600067eU;
        *(volatile u32 *)0x440f812c = base + 0x8600167eU;
        *(volatile u32 *)0x440f80b4 = base + 0x86060800U;
        *(volatile u32 *)0x440f8144 = base + 0x86061800U;
        *(volatile u32 *)0x440f8000 = 0x020ac000U;
        *(volatile u32 *)0x440f8008 = 0x030ac000U;
        *(volatile u32 *)0x440f8074 = 0x0000aa88U;
        *(volatile u32 *)0x440f8078 = 0x0000aa88U;
        *(volatile u32 *)0x440f80ac = 0x20020000U;
        *(volatile u32 *)0x440f813c = 0x20020000U;
        *(volatile u32 *)0x440f80c4 = 0x20020000U;
        *(volatile u32 *)0x440f8154 = 0x20020000U;
        *(volatile u32 *)0x440f8024 = (u32)s_hi_cur;
        *(volatile u32 *)0x440f8034 = (u32)s_hi_cur;
        *(volatile u32 *)0x440f80b8 = *(volatile u32 *)0x440f80a0;
        *(volatile u32 *)0x440f80bc = *(volatile u32 *)0x440f80a4;
        *(volatile u32 *)0x440f8130 = *(volatile u32 *)0x440f80a0;
        *(volatile u32 *)0x440f8134 = *(volatile u32 *)0x440f80a4;
        *(volatile u32 *)0x440f8148 = *(volatile u32 *)0x440f80a0;
        *(volatile u32 *)0x440f814c = *(volatile u32 *)0x440f80a4;
        vme_cmd_18_sync();
        jpeg_csc_helper_209d0();
    }
    if (t_start != 0) {
        vme_cmd_02();
        *(volatile u32 *)0x440f80a4 = (t_start - 1U) * 64U + 0x00408000U;
        *(volatile u32 *)0x440f80a0 = 0x0001003fU - kx_prev;
        *(volatile u32 *)0x440f809c = kx_prev + 0x8600067eU;
        *(volatile u32 *)0x440f812c = kx_prev + 0x8600167eU;
        *(volatile u32 *)0x440f80b4 = kx_prev + 0x86060800U;
        *(volatile u32 *)0x440f8144 = kx_prev + 0x86061800U;
        *(volatile u32 *)0x440f8000 = 0x020ac000U;
        *(volatile u32 *)0x440f8008 = 0x030ac000U;
        *(volatile u32 *)0x440f8074 = 0x0000aa88U;
        *(volatile u32 *)0x440f8078 = 0x0000aa88U;
        *(volatile u32 *)0x440f80ac = 0x20020000U;
        *(volatile u32 *)0x440f813c = 0x20020000U;
        *(volatile u32 *)0x440f80c4 = 0x20020000U;
        *(volatile u32 *)0x440f8154 = 0x20020000U;
        *(volatile u32 *)0x440f8024 = (u32)s_hi_prev;
        *(volatile u32 *)0x440f8034 = (u32)s_hi_prev;
        *(volatile u32 *)0x440f80b8 = *(volatile u32 *)0x440f80a0;
        *(volatile u32 *)0x440f80bc = *(volatile u32 *)0x440f80a4;
        *(volatile u32 *)0x440f8130 = *(volatile u32 *)0x440f80a0;
        *(volatile u32 *)0x440f8134 = *(volatile u32 *)0x440f80a4;
        *(volatile u32 *)0x440f8148 = *(volatile u32 *)0x440f80a0;
        *(volatile u32 *)0x440f814c = *(volatile u32 *)0x440f80a4;
        vme_cmd_18_sync();
        jpeg_csc_helper_209d0();
    }
    if (t_start < 32U) {
        vme_cmd_02();
        *(volatile u32 *)0x440f80a0 = kx_cur + 0xffffU;
        *(volatile u32 *)0x440f80bc = (31U - t_start) * 64U + 0x00408000U;
        *(volatile u32 *)0x440f80a4 = (31U - t_start) * 32U + 0x00208000U;
        *(volatile u32 *)0x440f809c = t_start * 32U + 0x86000040U;
        *(volatile u32 *)0x440f812c = t_start * 32U + 0x86001040U;
        *(volatile u32 *)0x440f80b4 = t_start * 64U + 0x86060800U;
        *(volatile u32 *)0x440f8144 = t_start * 64U + 0x86061800U;
        *(volatile u32 *)0x440f8000 = 0x020ac000U;
        *(volatile u32 *)0x440f8008 = 0x030ac000U;
        *(volatile u32 *)0x440f8074 = 0x0000aa88U;
        *(volatile u32 *)0x440f8078 = 0x0000aa88U;
        *(volatile u32 *)0x440f80ac = 0x20020000U;
        *(volatile u32 *)0x440f813c = 0x20020000U;
        *(volatile u32 *)0x440f80c4 = 0x20020000U;
        *(volatile u32 *)0x440f8154 = 0x20020000U;
        *(volatile u32 *)0x440f8024 = (u32)s_lo_cur;
        *(volatile u32 *)0x440f8034 = (u32)s_lo_cur;
        *(volatile u32 *)0x440f80b8 = *(volatile u32 *)0x440f80a0;
        *(volatile u32 *)0x440f8130 = *(volatile u32 *)0x440f80a0;
        *(volatile u32 *)0x440f8134 = *(volatile u32 *)0x440f80a4;
        *(volatile u32 *)0x440f8148 = *(volatile u32 *)0x440f80a0;
        *(volatile u32 *)0x440f814c = *(volatile u32 *)0x440f80bc;
        vme_cmd_18_sync();
        jpeg_csc_helper_209d0();
    }
    if (t_start != 0) {
        vme_cmd_02();
        *(volatile u32 *)0x440f80a0 = kx_prev + 0xffffU;
        *(volatile u32 *)0x440f80a4 = (t_start - 1U) * 32U + 0x00208000U;
        *(volatile u32 *)0x440f80bc = (t_start - 1U) * 64U + 0x00408000U;
        *(volatile u32 *)0x440f8000 = 0x020ac000U;
        *(volatile u32 *)0x440f8008 = 0x030ac000U;
        *(volatile u32 *)0x440f8074 = 0x0000aa88U;
        *(volatile u32 *)0x440f8078 = 0x0000aa88U;
        *(volatile u32 *)0x440f809c = 0x86000040U;
        *(volatile u32 *)0x440f80ac = 0x20020000U;
        *(volatile u32 *)0x440f812c = 0x86001040U;
        *(volatile u32 *)0x440f813c = 0x20020000U;
        *(volatile u32 *)0x440f80b4 = 0x86060800U;
        *(volatile u32 *)0x440f80c4 = 0x20020000U;
        *(volatile u32 *)0x440f8144 = 0x86061800U;
        *(volatile u32 *)0x440f8154 = 0x20020000U;
        *(volatile u32 *)0x440f8024 = (u32)s_lo_prev;
        *(volatile u32 *)0x440f8034 = (u32)s_lo_prev;
        *(volatile u32 *)0x440f80b8 = *(volatile u32 *)0x440f80a0;
        *(volatile u32 *)0x440f8130 = *(volatile u32 *)0x440f80a0;
        *(volatile u32 *)0x440f8134 = *(volatile u32 *)0x440f80a4;
        *(volatile u32 *)0x440f8148 = *(volatile u32 *)0x440f80a0;
        *(volatile u32 *)0x440f814c = *(volatile u32 *)0x440f80bc;
        vme_cmd_18_sync();
        jpeg_csc_helper_209d0();
    }
    *(s32 *)(ctx + 0x17ac0) = e_min;
    return e_min;
}

/* @target 0x8830faa0 0x208 aac_sbr_vme_save_low_delay */
s32 aac_sbr_vme_save_low_delay(u32 sbr_state)
{
    s32 exp = *(s32 *)(*(u32 *)(sbr_state + 0xa88) + 0x28c4);
    s32 shifted = 0;

    vme_cmd_02();
    *(volatile u32 *)0x440f8000 = 0x8c940000U;
    *(volatile u32 *)0x440f8004 = 0x0210c000U;
    *(volatile u32 *)0x440f8008 = 0x0310c000U;
    *(volatile u32 *)0x440f8074 = 0x00003010U;
    *(volatile u32 *)0x440f809c = 0x86000400U;
    *(volatile u32 *)0x440f80a0 = 0x0001001fU;
    *(volatile u32 *)0x440f80a4 = 0x002080e0U;
    *(volatile u32 *)0x440f80b4 = 0x80090500U;
    *(volatile u32 *)0x440f80b8 = 0x0001001fU;
    *(volatile u32 *)0x440f80bc = 0x00018007U;
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();

    if (*(volatile u32 *)0x44001400 == 0) {
        exp = 23;
    } else {
        s32 d = 23 - aac_sbr_calc_msb_pos(*(volatile u32 *)0x44001400);
        if (d != 0) {
            vme_cmd_02();
            shifted = 1;
            exp += d;
            *(volatile u32 *)0x440f8000 = 0x020a4000U;
            *(volatile u32 *)0x440f8008 = 0x030a4000U;
            *(volatile u32 *)0x440f8074 = 0x00003010U;
            *(volatile u32 *)0x440f8078 = 0x00003010U;
            *(volatile u32 *)0x440f809c = 0x86000400U;
            *(volatile u32 *)0x440f80a0 = 0x0001001fU;
            *(volatile u32 *)0x440f80a4 = 0x002080e0U;
            *(volatile u32 *)0x440f80b4 = 0x86060000U;
            *(volatile u32 *)0x440f80b8 = 0x0001001fU;
            *(volatile u32 *)0x440f80bc = 0x002080e0U;
            *(volatile u32 *)0x440f8024 = (u32)d;
            *(volatile u32 *)0x440f8034 = (u32)d;
            vme_cmd_18_sync();
            jpeg_csc_helper_209d0();
        }
    }
    me_dcache_invalidate_range((void *)(sbr_state + 0x4240), 0x400);
    me_dcache_invalidate_range((void *)(sbr_state + 0x4680), 0x400);
    vme_dma_load_b((void *)(sbr_state + 0x4240), shifted ? 0x0000U : 0x0400U, 0x100);
    jpeg_csc_helper_209b4();
    vme_dma_load_b((void *)(sbr_state + 0x4680), shifted ? 0x1000U : 0x1400U, 0x100);
    jpeg_csc_helper_209b4();
    return exp;
}

/* @target 0x8830fca8 0x2c8 aac_sbr_vme_save_high_delay */
s32 aac_sbr_vme_save_high_delay(u32 sbr_state)
{
    s32 exp = **(s32 **)(sbr_state + 0xa88);
    s32 nslots = (*(s32 *)(sbr_state + 0xa8c) == 1)
               ? ((s32)(*(u8 *)(sbr_state + 0x78 + *(u8 *)(sbr_state + 0x6c))) - 0x1e)
               : 8;
    s32 nwords = nslots * 64;
    u32 stride_reg = (u32)nwords + 0x00407fc0U;
    s32 shifted = 0;

    vme_cmd_02();
    *(volatile u32 *)0x440f8000 = 0x8c940000U;
    *(volatile u32 *)0x440f80bc = 0x00017fffU + (u32)nslots;
    *(volatile u32 *)0x440f8004 = 0x0210c000U;
    *(volatile u32 *)0x440f8008 = 0x0310c000U;
    *(volatile u32 *)0x440f8074 = 0x0000aa88U;
    *(volatile u32 *)0x440f809c = 0x86000dfeU;
    *(volatile u32 *)0x440f80a0 = 0x0001003fU;
    *(volatile u32 *)0x440f812c = 0x86001dfeU;
    *(volatile u32 *)0x440f8130 = 0x0001003fU;
    *(volatile u32 *)0x440f80b4 = 0x80090500U;
    *(volatile u32 *)0x440f80b8 = 0x0001003fU;
    *(volatile u32 *)0x440f80a4 = stride_reg;
    *(volatile u32 *)0x440f8134 = stride_reg;
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();

    if (*(volatile u32 *)0x44001400 == 0) {
        exp = 23;
    } else {
        s32 d = 23 - aac_sbr_calc_msb_pos(*(volatile u32 *)0x44001400);
        if (d != 0) {
            vme_cmd_02();
            shifted = 1;
            exp += d;
            *(volatile u32 *)0x440f8000 = 0x020a4000U;
            *(volatile u32 *)0x440f8008 = 0x030a4000U;
            *(volatile u32 *)0x440f8074 = 0x0000aa88U;
            *(volatile u32 *)0x440f8078 = 0x0000aa88U;
            *(volatile u32 *)0x440f809c = 0x86000dfeU;
            *(volatile u32 *)0x440f80a0 = 0x0001003fU;
            *(volatile u32 *)0x440f812c = 0x86001dfeU;
            *(volatile u32 *)0x440f8130 = 0x0001003fU;
            *(volatile u32 *)0x440f80b4 = 0x86060000U;
            *(volatile u32 *)0x440f80b8 = 0x0001003fU;
            *(volatile u32 *)0x440f8144 = 0x86061000U;
            *(volatile u32 *)0x440f8148 = 0x0001003fU;
            *(volatile u32 *)0x440f8024 = (u32)d;
            *(volatile u32 *)0x440f8034 = (u32)d;
            *(volatile u32 *)0x440f80a4 = stride_reg;
            *(volatile u32 *)0x440f80bc = stride_reg;
            *(volatile u32 *)0x440f8134 = stride_reg;
            *(volatile u32 *)0x440f814c = stride_reg;
            vme_cmd_18_sync();
            jpeg_csc_helper_209d0();
        }
    }
    me_dcache_invalidate_range((void *)(sbr_state + 0x4ac0), 0x800);
    me_dcache_invalidate_range((void *)(sbr_state + 0x5300), 0x800);
    vme_dma_load_b((void *)(sbr_state + 0x4ac0), shifted ? 0x0000U : 0x0dfeU, (u32)nwords);
    jpeg_csc_helper_209b4();
    vme_dma_load_b((void *)(sbr_state + 0x5300), shifted ? 0x1000U : 0x1dfeU, (u32)nwords);
    jpeg_csc_helper_209b4();

    while (nslots < 8) {
        jpeg_csc_fn_1e44c(sbr_state + 0x4ac0 + (u32)nslots * 0x100, 0, 0x100);
        jpeg_csc_fn_1e44c(sbr_state + 0x5300 + (u32)nslots * 0x100, 0, 0x100);
        nslots++;
    }
    return exp;
}

/* @target 0x8830ff70 0x44 aac_sbr_vme_copy_qmf_head */
void aac_sbr_vme_copy_qmf_head(void)
{
    vme_dma_raw_a(0x9000, 0x0000, 0x200);
    jpeg_csc_helper_209b4();
    vme_dma_raw_a(0x9800, 0x1000, 0x200);
    jpeg_csc_helper_209b4();
}

/* @target 0x8830ffb4 0x78 aac_sbr_vme_restore_qmf_head */
void aac_sbr_vme_restore_qmf_head(void)
{
    vme_cmd_02();
    *(volatile u32 *)0x440f8000 = 0x01008000U;
    *(volatile u32 *)0x440f8008 = 0x01808000U;
    *(volatile u32 *)0x440f8070 = 0x00002210U;
    *(volatile u32 *)0x440f8078 = 0x00003010U;
    *(volatile u32 *)0x440f8114 = 0x84000000U;
    *(volatile u32 *)0x440f8118 = 0x000101ffU;
    *(volatile u32 *)0x440f80b4 = 0x84060000U;
    *(volatile u32 *)0x440f80b8 = 0x000101ffU;
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();
}

/* @target 0x8831002c 0x58 aac_sbr_vme_clear_highband */
void aac_sbr_vme_clear_highband(u32 sbr_state)
{
    vme_cmd_21(0x05fe, 0xa00);
    jpeg_csc_helper_209b4();
    vme_cmd_21(0x15fe, 0xa00);
    jpeg_csc_helper_209b4();
    **(u32 **)(sbr_state + 0xa88) = 23;
    *(u32 *)(sbr_state + 0x41fc) = 23;
}

/* @target 0x88310084 0x2c8 aac_sbr_decode_channel */
s32 aac_sbr_decode_channel(u32 ctx, u32 sbr_elem, u32 sbr_state)
{
    s32 ret;
    u32 qmf_hdr;

    me_vme_bus_enable();
    if (*(s32 *)(ctx + 0x20b0) == 0) {
        aac_sbr_load_qmf_tables_0();
    } else {
        aac_sbr_load_qmf_tables_1();
    }
    ret = aac_fn_1a810(ctx, sbr_elem, sbr_state);
    if (ret != 0) return ret;

    if (*(s32 *)(sbr_state + 0xa8c) == 1) {
        ret = aac_fn_14bb8(ctx, sbr_elem, sbr_state);
        if (ret != 0) return ret;
        ret = aac_fn_10688(ctx, sbr_elem, sbr_state);
        if (ret != 0) return ret;
    } else {
        aac_sbr_vme_clear_highband(sbr_state);
    }

    qmf_hdr = *(u32 *)(sbr_state + 0xa88);
    me_dcache_writeback_range((void *)(qmf_hdr + 0x44), 0x1400);
    vme_dma_load_a((const void *)(qmf_hdr + 0x44), 0x0000, 0x500);
    jpeg_csc_helper_209b4();
    me_dcache_writeback_range((void *)(qmf_hdr + 0x1484), 0x1400);
    vme_dma_load_a((const void *)(qmf_hdr + 0x1484), 0x1000, 0x500);
    jpeg_csc_helper_209b4();

    if (*(s32 *)(sbr_state + 0xa8c) == 1) {
        u32 err = 0;
        if (*(u8 *)(sbr_state + 0x78) >= 0x21U) err = 0x835;
        else if (*(u8 *)(sbr_elem + 0x1eb) >= 0x41U) err = 0x836;
        else if (*(u8 *)(sbr_elem + 0xd7) >= 0x41U) err = 0x837;
        else if ((u8)(*(u8 *)(sbr_state + 0x78 + *(u8 *)(sbr_state + 0x6c)) - 0x1eU) >= 9U) err = 0x838;
        if (err != 0) {
            *(u32 *)(ctx + 0x18984) = err;
            *(u32 *)(ctx + 0x2084) = 0x138;
            return -1;
        }
    }

    aac_sbr_vme_copy_qmf_head();
    {
        s32 e_lo = aac_sbr_vme_save_low_delay(sbr_state);
        s32 e_hi = aac_sbr_vme_save_high_delay(sbr_state);
        aac_sbr_vme_restore_qmf_head();
        *(s32 *)(ctx + 0x17ac0) = aac_sbr_vme_merge_qmf(ctx, sbr_elem, sbr_state);
        *(s32 *)(sbr_state + 0x41f8) = e_lo;
        *(s32 *)(sbr_state + 0x41fc) = e_hi;
    }
    aac_fn_19894(ctx, sbr_elem, sbr_state, 0, 0x44004000U);
    if (*(s32 *)(sbr_state + 0xa8c) == 1) {
        aac_sbr_update_prev_state(ctx, sbr_elem, (u8 *)sbr_state);
    }
    if (*(s32 *)(ctx + 0x20ac) == 2 && *(s32 *)(ctx + 0x20b0) == 0) {
        me_dcache_writeback_range((void *)(ctx + 0x210c), 0x1000);
        vme_dma_load_a((const void *)(ctx + 0x210c), 0x800, 0x400);
        jpeg_csc_helper_209b4();
        aac_sbr_load_imdct_tables();
    }
    me_vme_bus_disable();
    return 0;
}

/* @target 0x8831034c 0x14c aac_sbr_update_prev_state */
void aac_sbr_update_prev_state(u32 ctx, u32 sbr_elem, u8 *sbr_state)
{
    s32 i;
    u8 nenv;

    if (*(u8 *)(sbr_elem + 0x1e4) == 0 || sbr_state[0] == 1) {
        *(u8 *)(sbr_elem + 0x1eb) = *(u8 *)(sbr_elem + 0xd7);
        *(u8 *)(sbr_elem + 0x1ec) = *(u8 *)(sbr_elem + 0xd6);
    }
    nenv = sbr_state[0x6c];
    sbr_state[0xad6] = nenv;
    sbr_state[0xad7] = sbr_state[0x6d];
    for (i = 0; i < 5; i++) sbr_state[0xa90 + i] = sbr_state[0x23 + i];
    for (i = 0; i < 64; i++) sbr_state[0xa95 + i] = sbr_state[0x28 + i];
    sbr_state[0xad5] = sbr_state[1];
    for (i = 0; i < 6; i++) sbr_state[0xade + i] = sbr_state[0x78 + i];
    for (i = 0; i < (s32)sbr_state[0x6e]; i++) {
        *(u32 *)(sbr_state + 0x3604 + i * 4) = *(u32 *)(ctx + 0x14c80 + (u32)i * 4);
    }
    for (i = 0; i < (s32)(*(u8 *)(sbr_elem + 0xd6)); i++) {
        sbr_state[0xcf5 + i] = *(u8 *)(ctx + 0x5f35 + (u32)nenv * 0x40 + (u32)i);
    }
    for (i = 0; i < 8; i++) sbr_state[0xced + i] = sbr_state[4 + i];
    sbr_state[0xce4] = ((s32)nenv == (s32)(s8)sbr_state[0xa84]) ? 0 : (u8)0xff;
}

/* @target 0x88310498 0x158 aac_sbr_select_frame_len */
s32 aac_sbr_select_frame_len(u32 ctx)
{
    s32 *chmap = (s32 *)(ctx + 0x14710);
    s32 target_len = 0x400;

    if (*(u8 *)(ctx + 0x5f74) != 0 && *(s32 *)(ctx + 0x147c4) != 0) {
        s32 ds = *(s32 *)(ctx + 0x147bc);
        if (*(s32 *)(ctx + 0x2088) != 0) {
            s32 level = *(s32 *)(ctx + 0x147c0);
            s32 sr = *(s32 *)(ctx + 0x147b4);
            if (level == 2) {
                if (sr > 24000 || chmap[0] >= 3) return -1;
            } else if (level == 3) {
                if (sr > 24000) *(s32 *)(ctx + 0x147bc) = 1;
                if (chmap[0] >= 3) return -1;
            } else if (level == 4) {
                if (chmap[0] > 2) {
                    if (sr > 24000 || chmap[0] >= 6) return -1;
                } else {
                    if (sr > 48000) return -1;
                    if (sr > 24000) *(s32 *)(ctx + 0x147bc) = 1;
                }
            } else if (level == 5) {
                if (sr > 48000 || chmap[0] >= 6) return -1;
            } else {
                return -1;
            }
            ds = *(s32 *)(ctx + 0x147bc);
        }
        *(float *)(ctx + 0x147b8) = (float)(2 - ds);
        if ((float)(2 - ds) == 2.0f) {
            target_len = 0x800;
        }
    }
    if (*(s32 *)(ctx + 0x5f54) != target_len) {
        *(s32 *)(ctx + 0x5f54) = target_len;
    }
    return 0;
}

/* @target 0x883105f0 0x98 aac_sbr_calc_msb_pos */
s32 aac_sbr_calc_msb_pos(u32 val)
{
    s32 pos;

    if ((s32)val < (s32)(0U - val)) {
        val = 0U - val;
    }
    if (val & 0x400000U) return 0x17;
    if (val & 0x200000U) return 0x16;
    if (val & 0x100000U) return 0x15;
    if (val & 0x080000U) return 0x14;
    if (val & 0x040000U) return 0x13;
    if (val & 0x020000U) return 0x12;
    if (val & 0x010000U) return 0x11;

    pos = 0;
    while ((s32)val > 0) {
        val = (u32)((s32)val >> 1);
        pos++;
    }
    return pos;
}
