#include "me_types.h"

extern void me_dcache_writeback_invalidate_all(void);
extern void me_dcache_writeback_range(void *addr, u32 size);
extern void me_bus_clk_enable(void);
extern void me_bus_clk_disable(void);
extern void me_vme_bus_enable(void);
extern void me_vme_bus_disable(void);
extern void vme_cmd_21(u32 addr, u32 len);
extern void vme_dma_2d_c(u32 src, u32 dst, u32 w, u32 h, u32 a4, u32 a5, u32 a6, u32 stride);
extern void vme_kick_mode_a(u32 desc_addr, u32 count);
extern void jpeg_csc_helper_209b4(void);
extern void jpeg_csc_helper_209d0(void);

extern u32  mpeg4_arena_init_from_buf(u32 buf, u32 size);
extern s32  mpeg4_arena_check_space(u32 arena, u32 size);
extern u32  mpeg4_arena_alloc_raw(u32 size, u32 arena);
extern void mpeg4_arena_free_raw(u32 ptr);
extern u32  mpeg4_arena_alloc(u32 owner, u32 size, u32 arena);
extern void mpeg4_arena_free(u32 owner, u32 ptr, u32 arena);
extern u32  mpeg4_arena_get_end(u32 arena);
extern void mpeg4_arena_set_range(u32 arena, u32 base, u32 size);

extern u32  mpeg4_frame_decode_entry(u32 ctx, u32 frame_io);
extern void mpeg4_vme_load_constants(void);
extern void mpeg4_vme_build_intra_in_desc(u32 luma_list, u32 chroma_list, u32 n_luma, u32 n_chroma, u32 desc);
extern void mpeg4_vme_kick_dma_in(u32 count, u32 desc);
extern void mpeg4_vme_build_intra_out_desc(u32 luma_list, u32 chroma_list, u32 n_luma, u32 n_chroma, u32 desc);
extern void mpeg4_vme_kick_intra_out(u32 count, u32 stride, u32 desc);
extern void mpeg4_vme_clear_coeff_out(u32 count, u32 desc);
extern void mpeg4_vme_patch_intra_ucode(u32 count, u32 ucode_ptrs);
extern void mpeg4_vme_build_inter16_pred_in(u32 count, u32 stride, u32 desc, u32 list);
extern void mpeg4_vme_kick_inter16_pred_in(u32 count, u32 stride, u32 desc);
extern void mpeg4_vme_build_inter16_coeff_in(u32 list, u32 count, u32 desc);
extern void mpeg4_vme_kick_inter16_coeff_in(u32 count, u32 desc);
extern void mpeg4_vme_build_inter16_out_desc(u32 count, u32 desc);
extern void mpeg4_vme_kick_inter16_out(u32 count, u32 stride, u32 desc);
extern void mpeg4_vme_clear_inter16_coeff(u32 count, u32 desc, u32 clear_desc);
extern void mpeg4_vme_run_inter16_sync(u32 ctx);
extern u32  mpeg4_vme_step_inter8(u32 ctx);
extern void mpeg4_vme_run_inter8_sync(u32 ctx);
extern void mpeg4_queue_intra_mb_blocks(u32 ctx, u32 mb_x, u32 mb_y);
extern void mpeg4_queue_inter_mb_blocks(u32 ctx, u32 mb_x, u32 mb_y);
extern void mpeg4_copy_skipped_mb(u32 ctx, s32 mb_idx);

extern s32  mpeg4_check_frame_skip_policy(u32 ctx);
extern void mpeg4_parse_mcbpc(u32 ctx, u32 bs);
extern void mpeg4_parse_cbpy(u32 ctx, u32 bs);

extern void mpeg4_bs_restore(u32 bs, const u32 *saved);
extern void mpeg4_bs_refill(u32 bs, s32 need);
extern s32  mpeg4_bs_check_next_resync(u32 bs, u32 marker_bits);
extern void mpeg4_bs_seek_resync(u32 bs, u32 marker_bits);

extern void mpeg4_acdc_init(u32 acdc, u32 arena);
extern void mpeg4_acdc_destroy(u32 acdc);
extern u32  mpeg4_acdc_alloc_rows(u32 acdc, s32 mb_width);
extern void mpeg4_acdc_reset_frame(u32 acdc);
extern void mpeg4_acdc_reset_row(u32 acdc);
extern void mpeg4_acdc_reset_block_pred(u32 acdc, u32 mb_x);
extern u32  mpeg4_acdc_decode_dp_dc(u32 acdc, u32 bs, u32 qp, u32 mb_x, u32 dc_out, u32 dir_out);
extern u32  mpeg4_acdc_decode_intra_dp_ac(u32 acdc, u32 bs, u32 coeff_buf, u32 mask_out, u32 qp, u32 cbp, u32 dc_in, u32 dir_in, u32 mb_x, u32 use_dp);
extern u32  mpeg4_acdc_decode_inter_dp(u32 acdc, u32 bs, u32 coeff_buf, u32 mask_out, u32 qp, u32 cbp, u32 mb_x);
extern u32  mpeg4_acdc_decode_intra_mb(u32 acdc, u32 bs, u32 coeff_buf, u32 mask_out, u32 qp, u32 use_dc_vlc, u32 cbp, u32 ac_pred, u32 mb_x);
extern u32  mpeg4_acdc_decode_inter_mb(u32 acdc, u32 bs, u32 coeff_buf, u32 mask_out, u32 qp, u32 cbp, u32 mb_x);

extern void mpeg4_framebuf_init(u32 fb, u32 arena);
extern void mpeg4_framebuf_destroy(u32 fb);
extern u32  mpeg4_framebuf_alloc(u32 fb, u32 w, u32 h, u32 pad);
extern void mpeg4_idct_put_mb(u32 fb, u32 coeff_buf, s32 x, s32 y, u32 mask_ptr);
extern void mpeg4_idct_add_block(u32 fb, u32 coeff_buf, u32 mask, u32 dst, u32 stride);

extern void mpeg4_mc_init(u32 mc, u32 arena);
extern void mpeg4_mc_destroy(u32 mc);
extern u32  mpeg4_mc_alloc_rows(u32 mc, s32 mb_w, s32 mb_h);
extern void mpeg4_mc_reset_frame(u32 mc);
extern void mpeg4_mc_reset_row(u32 mc);
extern u32  mpeg4_mc_decode_4mv(u32 mc, u32 bs, u32 mb_x, u32 mb_y);
extern u32  mpeg4_mc_decode_1mv(u32 mc, u32 bs, u32 mb_x, u32 mb_y);
extern u32  mpeg4_mc_set_zero_mv(u32 mc, u32 mb_x, u32 mb_y);
extern u32  mpeg4_mc_parse_dp_1mv(u32 mc, u32 bs, u32 mb_x, u32 mb_y, u32 mv_out);
extern u32  mpeg4_mc_apply_dp_1mv(u32 mc, u32 mb_x, u32 mb_y, u32 mv_in);
extern u32  mpeg4_mc_parse_dp_4mv(u32 mc, u32 bs, u32 mb_x, u32 mb_y, u32 mv_out);
extern u32  mpeg4_mc_apply_dp_4mv(u32 mc, u32 mb_x, u32 mb_y, u32 mv_in);

extern const u32 g_mpeg4_intra_dc_thr_tbl[8];
extern const u32 g_mpeg4_dquant_tbl[4];
extern const u32 g_mpeg4_cbpy_vlc_tbl[64];
extern const u32 g_mpeg4_mcbpc_i_vlc_tbl[64];
extern const u32 g_mpeg4_mcbpc_p_hi_vlc_tbl[64];
extern const u32 g_mpeg4_mcbpc_p_lo_vlc_tbl[32];
extern const u32 g_mpeg4_vme_ucode_tbl[13][0x69];

/* Forward declarations for internal functions in this file */
u32  me_cmd_mpeg4_get_ctx_size(void);
u32  me_cmd_mpeg4_get_buf_size(s32 w, s32 h, s32 extra);
void mpeg4_ctx_init(u32 *ctx, u32 arena);
void mpeg4_ctx_destroy(u32 *ctx);
void mpeg4_ctx_free_resources(u32 *ctx);
u32  mpeg4_ctx_setup(u32 *ctx, u32 param);
void mpeg4_ctx_reset_vol_state(u32 ctx);
void mpeg4_vop_decode_std(u32 ctx, u32 *bs);
void mpeg4_vop_decode_dp(u32 ctx, u32 bs);
void mpeg4_vop_decode_dp_i(u32 ctx, u32 *bs);
void mpeg4_vop_decode_dp_p(u32 ctx, u32 *bs);
void mpeg4_set_resync_marker_len(u32 ctx);
void mpeg4_set_intra_dc_vlc_thr(u32 ctx);
void mpeg4_update_use_intra_dc_vlc(u32 ctx);
void mpeg4_init_vme_ucode_tables(u32 ctx);
void mpeg4_vme_clear_coeff_buf_all(u32 ctx);
u32  mpeg4_vme_step_intra(u32 ctx);
void mpeg4_vme_run_intra_sync(u32 ctx);
u32  mpeg4_vme_step_inter16(u32 ctx);

#define VME_STATUS_REG  (*(volatile u32 *)0x440ff000)
#define VME_CTRL_REG    (*(volatile u32 *)0x440ff004)

/* @target 0x8834f0d4 0x10c me_cmd_mpeg4_create */
s32 me_cmd_mpeg4_create(u32 *out_ctx, u32 buf, u32 buf_size, u32 param)
{
    u32 need;
    u32 ctx;
    s32 err;

    if (out_ctx == NULL) {
        return 0x100000;
    }
    me_dcache_writeback_invalidate_all();
    need = me_cmd_mpeg4_get_ctx_size();
    if (buf == 0 || buf_size < need) {
        return 0x100000;
    }
    mpeg4_arena_init_from_buf(buf, buf_size);
    if (mpeg4_arena_check_space(buf, 0x76c) == 0) {
        ctx = mpeg4_arena_alloc_raw(0x76c, buf);
        mpeg4_ctx_init((u32 *)ctx, buf);
        if (ctx != 0) {
            err = (s32)mpeg4_ctx_setup((u32 *)ctx, param);
            if (err == 0) {
                *(u32 *)(ctx + 4) = buf;
                *(u32 *)(ctx + 8) = buf_size;
                *out_ctx = ctx;
                return 0;
            }
            mpeg4_ctx_destroy((u32 *)ctx);
            mpeg4_arena_free_raw(ctx);
            *out_ctx = 0;
            return err;
        }
    }
    *out_ctx = 0;
    return (s32)0x81000000;
}

/* @target 0x8834f21c 0xcc me_cmd_mpeg4_decode */
s32 me_cmd_mpeg4_decode(u32 *ctx, void *frame_io, u32 work_buf, u32 work_size)
{
    s32 ret = 0x100000;
    u32 need;

    if (ctx != NULL) {
        need = me_cmd_mpeg4_get_buf_size(
            *(s32 *)((u8 *)frame_io + 0x30),
            *(s32 *)((u8 *)frame_io + 0x34),
            *(s32 *)((u8 *)frame_io + 0x38));
        if (work_buf != 0 && need <= work_size) {
            ctx[3] = work_buf;
            ctx[4] = work_size;
            if (mpeg4_arena_get_end(ctx[0]) != ctx[3] + ctx[4]) {
                mpeg4_arena_set_range(ctx[0], ctx[3], ctx[4]);
            }
            ret = (s32)mpeg4_frame_decode_entry((u32)ctx, (u32)frame_io);
            if (ret != 0) {
                *(u32 *)((u8 *)frame_io + 0x40) = 0;
            }
            me_dcache_writeback_range(frame_io, 0x100);
        }
    }
    return ret;
}

/* @target 0x8834f3b0 0x8 me_cmd_mpeg4_get_ctx_size */
u32 me_cmd_mpeg4_get_ctx_size(void)
{
    return 0x264c;
}

/* @target 0x8834f3b8 0xe4 me_cmd_mpeg4_get_buf_size */
u32 me_cmd_mpeg4_get_buf_size(s32 w, s32 h, s32 extra)
{
    u32 mb_w, mb_h, stride_y, height_y, n_mb;

    if (w == 0 || h == 0 || extra == 0) {
        return 0;
    }
    mb_w = (u32)(w + 15) >> 4;
    stride_y = mb_w * 16 + 32;
    mb_h = (u32)(h + 15) >> 4;
    if ((stride_y & 0x7f) == 0x70) {
        stride_y = mb_w * 16 + 48;
    }
    height_y = mb_h * 16 + 32;
    n_mb = mb_w * mb_h;
    return (u32)extra + n_mb * 8
         + (stride_y * height_y + (stride_y >> 1) * (height_y >> 1) * 2 + 0xd0) * 2
         + mb_w * 0xd8 + n_mb * 0x3a8 + 0x2f8b;
}

/* @target 0x8834f890 0x3f4 mpeg4_ctx_init */
void mpeg4_ctx_init(u32 *ctx, u32 arena)
{
    s32 i;

    for (i = 0; i < 0x1a7; i++) {
        ctx[i] = 0;
    }
    ctx[0] = arena;
    for (i = 0; i < 4; i++) {
        ctx[0x0e + i] = g_mpeg4_dquant_tbl[i];
    }
    for (i = 0; i < 0x40; i++) {
        ctx[0x12 + i] = g_mpeg4_cbpy_vlc_tbl[i];
    }
    for (i = 0; i < 0x40; i++) {
        ctx[0x52 + i] = g_mpeg4_mcbpc_i_vlc_tbl[i];
    }
    for (i = 0; i < 0x40; i++) {
        ctx[0x92 + i] = g_mpeg4_mcbpc_p_hi_vlc_tbl[i];
    }
    for (i = 0; i < 0x20; i++) {
        ctx[0xd2 + i] = g_mpeg4_mcbpc_p_lo_vlc_tbl[i];
    }
}

/* @target 0x8834fc84 0x1c mpeg4_ctx_destroy_alt */
void mpeg4_ctx_destroy_alt(u32 *ctx)
{
    mpeg4_ctx_free_resources(ctx);
}

/* @target 0x8834fca0 0x1c mpeg4_ctx_destroy */
void mpeg4_ctx_destroy(u32 *ctx)
{
    mpeg4_ctx_free_resources(ctx);
}

/* @target 0x8834fcbc 0x280 mpeg4_ctx_free_resources */
void mpeg4_ctx_free_resources(u32 *ctx)
{
    s32 i;
    u32 p;

    ctx[0x102] = 0;
    ctx[0x103] = 0;
    if (ctx[0xf5] != 0) {
        mpeg4_acdc_destroy(ctx[0xf5]);
        mpeg4_arena_free_raw(ctx[0xf5]);
        ctx[0xf5] = 0;
    }
    if (ctx[0xf6] != 0) {
        mpeg4_mc_destroy(ctx[0xf6]);
        mpeg4_arena_free_raw(ctx[0xf6]);
        ctx[0xf6] = 0;
    }
    if (ctx[0xf7] != 0) {
        mpeg4_arena_free_raw(ctx[0xf7]);
        ctx[0xf7] = 0;
    }
    for (i = 0; i < 2; i++) {
        p = ctx[0xf3 + i];
        if (p != 0) {
            mpeg4_framebuf_destroy(p);
            mpeg4_arena_free_raw(p);
            ctx[0xf3 + i] = 0;
        }
    }
    ctx[0x101] = 0;
    if (ctx[0xf8] != 0) { mpeg4_arena_free((u32)ctx, ctx[0xf8], ctx[0]); ctx[0xf8] = 0; }
    if (ctx[0xf9] != 0) { mpeg4_arena_free((u32)ctx, ctx[0xf9], ctx[0]); ctx[0xf9] = 0; }
    if (ctx[0xfa] != 0) { mpeg4_arena_free((u32)ctx, ctx[0xfa], ctx[0]); ctx[0xfa] = 0; }
    ctx[0xfe] = 0;
    for (i = 0x105; i <= 0x10a; i++) {
        ctx[i] = 0;
    }
    if (ctx[0x18d] != 0) { mpeg4_arena_free((u32)ctx, ctx[0x18d], ctx[0]); ctx[0x18d] = 0; }
    if (ctx[0x18e] != 0) { mpeg4_arena_free((u32)ctx, ctx[0x18e], ctx[0]); ctx[0x18e] = 0; }
    if (ctx[0x18f] != 0) { mpeg4_arena_free((u32)ctx, ctx[0x18f], ctx[0]); ctx[0x18f] = 0; }
    if (ctx[0x190] != 0) { mpeg4_arena_free((u32)ctx, ctx[0x190], ctx[0]); ctx[0x190] = 0; }
    if (ctx[7] != 0)     { mpeg4_arena_free((u32)ctx, ctx[7],     ctx[0]); ctx[7] = 0; }
    if (ctx[0x185] != 0) { mpeg4_arena_free((u32)ctx, ctx[0x185], ctx[0]); ctx[0x185] = 0; }
    if (ctx[0x186] != 0) { mpeg4_arena_free((u32)ctx, ctx[0x186], ctx[0]); ctx[0x186] = 0; }
    if (ctx[0x18a] != 0) { mpeg4_arena_free((u32)ctx, ctx[0x18a], ctx[0]); ctx[0x18a] = 0; }
    if (ctx[0x18b] != 0) { mpeg4_arena_free((u32)ctx, ctx[0x18b], ctx[0]); ctx[0x18b] = 0; }
    if (ctx[0x18c] != 0) { mpeg4_arena_free((u32)ctx, ctx[0x18c], ctx[0]); ctx[0x18c] = 0; }
    if (ctx[0x19a] != 0) { mpeg4_arena_free((u32)ctx, ctx[0x19a], ctx[0]); ctx[0x19a] = 0; }
}

/* @target 0x8834ff3c 0x214 mpeg4_ctx_setup */
u32 mpeg4_ctx_setup(u32 *ctx, u32 param)
{
    s32 i;
    u32 obj;

    mpeg4_ctx_free_resources(ctx);
    ctx[0x17b] = 4;
    ctx[0x12e] = 5;
    ctx[0x17c] = 0xf;
    ctx[0x139] = 0xffffffffU;
    ctx[0x12f] = 8;
    ctx[0x170] = 6;
    ctx[0xfb] = 0;
    ctx[0x102] = 0;
    ctx[0x10c] = 0;
    ctx[0x10d] = 0;
    ctx[0x10e] = 0xffffffffU;
    ctx[0x10f] = 0xffffffffU;
    ctx[0x17a] = 0xf;
    ctx[0x169] = 0;
    ctx[0x17e] = 0;
    ctx[0x17f] = 0;
    ctx[5] = param;

    for (i = 0; i < 2; i++) {
        if (mpeg4_arena_check_space(ctx[0], 0x68) != 0) {
            goto fail;
        }
        obj = mpeg4_arena_alloc_raw(0x68, ctx[0]);
        mpeg4_framebuf_init(obj, ctx[0]);
        ctx[0xf3 + i] = obj;
        if (obj == 0) {
            goto fail;
        }
    }
    if (mpeg4_arena_check_space(ctx[0], 0x190c) != 0) {
        goto fail;
    }
    obj = mpeg4_arena_alloc_raw(0x190c, ctx[0]);
    mpeg4_acdc_init(obj, ctx[0]);
    ctx[0xf5] = obj;
    if (obj == 0) {
        goto fail;
    }
    if (mpeg4_arena_check_space(ctx[0], 0x498) != 0) {
        goto fail;
    }
    obj = mpeg4_arena_alloc_raw(0x498, ctx[0]);
    mpeg4_mc_init(obj, ctx[0]);
    ctx[0xf6] = obj;
    if (obj == 0) {
        goto fail;
    }
    if (mpeg4_arena_check_space(ctx[0], 0x18) != 0) {
        goto fail;
    }
    obj = mpeg4_arena_alloc_raw(0x18, ctx[0]);
    ctx[0xf7] = obj;
    *(u32 *)obj = ctx[0];
    if (ctx[0x102] != 0) {
        mpeg4_ctx_free_resources(ctx);
        return ctx[0x102];
    }
    *(u32 *)(ctx[0xf6] + 0x58) = param;
    ctx[0xff] = ctx[0xf5];
    ctx[0xfc] = ctx[0xf3];
    ctx[0xfe] = ctx[0xf4];
    ctx[0xfd] = ctx[0xf4];
    ctx[0x100] = ctx[0xf6];
    ctx[0xf8] = 0;
    ctx[0xf9] = 0;
    ctx[0xfa] = 0;
    for (i = 0x105; i <= 0x10a; i++) {
        ctx[i] = 0;
    }
    mpeg4_ctx_reset_vol_state((u32)ctx);
    return 0;

fail:
    ctx[0x102] |= 0x81000000U;
    return ctx[0x102];
}

/* @target 0x88350150 0xf0 mpeg4_ctx_reset_vol_state */
void mpeg4_ctx_reset_vol_state(u32 ctx)
{
    s32 i;
    u32 *p;

    *(u32 *)(ctx + 0x410) = 0;
    for (i = 0x450; i <= 0x4ac; i += 4) {
        *(u32 *)(ctx + i) = 0;
    }
    *(u32 *)(ctx + 0x4b0) = 0;
    *(u32 *)(ctx + 0x4b4) = 0;
    *(u32 *)(ctx + 0x4c0) = 0;
    *(u32 *)(ctx + 0x4c8) = 0;
    *(u32 *)(ctx + 0x4d0) = 0;
    *(u32 *)(ctx + 0x4d4) = 0;
    *(u32 *)(ctx + 0x4d8) = 0;
    *(u32 *)(ctx + 0x4dc) = 0;
    *(u32 *)(ctx + 0x508) = 0;
    *(u32 *)(ctx + 0x50c) = 0;
    *(u32 *)(ctx + 0x4b8) = 5;
    *(u32 *)(ctx + 0x44c) = 1;
    *(u32 *)(ctx + 0x4bc) = 8;
    *(u32 *)(ctx + 0x5c0) = 6;
    *(u32 *)(ctx + 0x4f4) = 0xffffffffU;
    *(u32 *)(ctx + 0x444) = 1;
    *(u32 *)(ctx + 0x448) = 1;
    *(u32 *)(ctx + 0x5a4) = 0;
    *(u32 *)(ctx + 0x4e4) = 0xffffffffU;
    *(u32 *)(ctx + 0x4f0) = 0xffffffffU;
    *(u32 *)(ctx + 0x60c) = 0;
    *(u32 *)(ctx + 0x610) = 0;
    p = (u32 *)(ctx + 0x61c);
    for (i = 0; i < 3; i++) {
        p[i] = 0;
    }
}

/* @target 0x88350240 0xe0 mpeg4_ctx_reset_decoder */
s32 mpeg4_ctx_reset_decoder(u32 ctx)
{
    u32 err, sub;
    u32 *fb_ptr;
    s32 i;

    *(u32 *)(ctx + 0x408) &= 0x80000000U;
    sub = *(u32 *)(ctx + 0x400);
    if (sub != 0) {
        err = *(u32 *)(sub + 0x494) & 0x80000000U;
        *(u32 *)(sub + 0x494) = err;
        *(u32 *)(ctx + 0x408) |= err;
    }
    sub = *(u32 *)(ctx + 0x3fc);
    if (sub != 0) {
        err = *(u32 *)(sub + 0x1908) & 0x80000000U;
        *(u32 *)(sub + 0x1908) = err;
        *(u32 *)(ctx + 0x408) |= err;
    }
    fb_ptr = (u32 *)(ctx + 0x3cc);
    for (i = 0; i < 2; i++) {
        if (fb_ptr[i] != 0) {
            err = *(u32 *)(fb_ptr[i] + 0x64) & 0x80000000U;
            *(u32 *)(fb_ptr[i] + 0x64) = err;
            *(u32 *)(ctx + 0x408) |= err;
        }
    }
    err = *(u32 *)(ctx + 0x408);
    *(u32 *)(ctx + 0x40c) = err;
    if (err == 0) {
        u32 fb0 = *(u32 *)(ctx + 0x3f0);
        u32 fb1 = *(u32 *)(ctx + 0x3f4);
        *(u32 *)(ctx + 0x410) = 0;
        *(u32 *)(ctx + 0x4e4) = 0;
        *(u32 *)(ctx + 0x4f0) = 0;
        *(u32 *)(ctx + 0x4f4) = 0;
        *(u32 *)(ctx + 0x5f8) = 0;
        *(u32 *)(ctx + 0x5fc) = 0;
        *(u32 *)(fb0 + 0x50) = 0;
        *(u32 *)(fb0 + 0x48) = 0;
        *(u32 *)(fb0 + 0x4c) = 0;
        *(u32 *)(fb1 + 0x50) = 0;
        *(u32 *)(fb1 + 0x48) = 0;
        *(u32 *)(fb1 + 0x4c) = 0;
    }
    return (s32)err;
}

/* @target 0x88350320 0xd0 mpeg4_ctx_reset_frames */
s32 mpeg4_ctx_reset_frames(u32 ctx)
{
    u32 err, sub;
    u32 *fb_ptr;
    s32 i;

    *(u32 *)(ctx + 0x408) &= 0x80000000U;
    sub = *(u32 *)(ctx + 0x400);
    if (sub != 0) {
        err = *(u32 *)(sub + 0x494) & 0x80000000U;
        *(u32 *)(sub + 0x494) = err;
        *(u32 *)(ctx + 0x408) |= err;
    }
    sub = *(u32 *)(ctx + 0x3fc);
    if (sub != 0) {
        err = *(u32 *)(sub + 0x1908) & 0x80000000U;
        *(u32 *)(sub + 0x1908) = err;
        *(u32 *)(ctx + 0x408) |= err;
    }
    fb_ptr = (u32 *)(ctx + 0x3cc);
    for (i = 0; i < 2; i++) {
        if (fb_ptr[i] != 0) {
            err = *(u32 *)(fb_ptr[i] + 0x64) & 0x80000000U;
            *(u32 *)(fb_ptr[i] + 0x64) = err;
            *(u32 *)(ctx + 0x408) |= err;
        }
    }
    err = *(u32 *)(ctx + 0x408);
    *(u32 *)(ctx + 0x40c) = err;
    if (err == 0) {
        u32 fb0 = *(u32 *)(ctx + 0x3f0);
        u32 fb1 = *(u32 *)(ctx + 0x3f4);
        *(u32 *)(fb0 + 0x50) = 0;
        *(u32 *)(fb0 + 0x48) = 0;
        *(u32 *)(fb0 + 0x4c) = 0;
        *(u32 *)(fb1 + 0x50) = 0;
        *(u32 *)(fb1 + 0x48) = 0;
        *(u32 *)(fb1 + 0x4c) = 0;
        *(u32 *)(ctx + 0x5fc) = 0;
        *(u32 *)(ctx + 0x5f8) = 0;
    }
    return (s32)err;
}

/* @target 0x883503f0 0x38 mpeg4_decode_video_packet */
void mpeg4_decode_video_packet(u32 ctx, u32 *bs)
{
    if (*(s32 *)(ctx + 0x4d4) == 0) {
        mpeg4_vop_decode_std(ctx, bs);
    } else {
        mpeg4_vop_decode_dp(ctx, (u32)bs);
    }
}

static void bs_skip_inline(u32 *bs, u32 n)
{
    s32 rem = (s32)bs[4] - (s32)n;
    if (rem > 0) {
        bs[1] = (bs[1] << (n & 31)) | (bs[2] >> ((u32)rem & 31));
        bs[4] = (u32)rem;
    } else {
        mpeg4_bs_refill((u32)bs, -rem);
    }
}

/* @target 0x88350428 0x498 mpeg4_parse_video_packet_header */
void mpeg4_parse_video_packet_header(u32 ctx, u32 *bs)
{
    u32 nbits, val;
    s32 prev_mb, cur_mb, hec, bit;

    mpeg4_bs_seek_resync((u32)bs, *(u32 *)(ctx + 0x430));
    bs_skip_inline(bs, *(u32 *)(ctx + 0x430));

    nbits = *(u32 *)(ctx + 0x434);
    val = bs[1] >> ((0U - nbits) & 31);
    prev_mb = *(s32 *)(ctx + 0x560);
    bs_skip_inline(bs, nbits);

    *(u32 *)(ctx + 0x560) = val;
    if (*(s32 *)(ctx + 0x41c) < (s32)val) {
        *(s32 *)(ctx + 0x560) = *(s32 *)(ctx + 0x41c);
        *(u32 *)(ctx + 0x408) |= 4;
    }
    cur_mb = *(s32 *)(ctx + 0x560);
    while (prev_mb < cur_mb) {
        mpeg4_copy_skipped_mb(ctx, prev_mb);
        prev_mb++;
    }

    mpeg4_acdc_reset_frame(*(u32 *)(ctx + 0x3fc));
    mpeg4_acdc_reset_row(*(u32 *)(ctx + 0x3fc));
    mpeg4_mc_reset_frame(*(u32 *)(ctx + 0x400));
    mpeg4_mc_reset_row(*(u32 *)(ctx + 0x400));
    *(u32 *)(ctx + 0x43c) = 0;

    if (*(s32 *)(ctx + 0x48c) != 2) {
        nbits = *(u32 *)(ctx + 0x4b8);
        val = bs[1];
        bs_skip_inline(bs, nbits);
        *(u32 *)(ctx + 0x5a4) = val >> ((0U - nbits) & 31);
    }
    hec = (s32)bs[1];
    bs_skip_inline(bs, 1);
    if (hec >= 0) {
        return;
    }
    do {
        bit = (s32)bs[1];
        bs_skip_inline(bs, 1);
    } while (bit < 0);

    bit = (s32)bs[1];
    bs_skip_inline(bs, 1);
    if (bit >= 0) {
        *(u32 *)(ctx + 0x408) |= 0x10;
    }
    nbits = *(u32 *)(ctx + 0x42c);
    val = bs[1];
    bs_skip_inline(bs, nbits);
    *(u32 *)(ctx + 0x4fc) = val >> ((0U - nbits) & 31);

    bit = (s32)bs[1];
    bs_skip_inline(bs, 1);
    if (bit >= 0) {
        *(u32 *)(ctx + 0x408) |= 0x10;
    }
    val = bs[1];
    bs_skip_inline(bs, 2);
    *(u32 *)(ctx + 0x4f8) = val >> 30;

    if (*(s32 *)(ctx + 0x48c) == 2) {
        return;
    }
    val = bs[1];
    bs_skip_inline(bs, 3);
    *(u32 *)(ctx + 0x518) = val >> 29;
    mpeg4_set_intra_dc_vlc_thr(ctx);

    if (*(s32 *)(ctx + 0x4f8) != 0) {
        val = bs[1] >> 29;
        bs_skip_inline(bs, 3);
        *(u32 *)(ctx + 0x530) = val;
        if (val == 0) {
            *(u32 *)(ctx + 0x408) |= 4;
            return;
        }
        *(u32 *)(*(u32 *)(ctx + 0x400) + 0x3dc) = val - 1;
    }
    if (*(s32 *)(ctx + 0x4f8) == 2) {
        val = bs[1] >> 29;
        bs_skip_inline(bs, 3);
        *(u32 *)(ctx + 0x534) = val;
        if (val == 0) {
            *(u32 *)(ctx + 0x408) |= 4;
            return;
        }
        *(u32 *)(*(u32 *)(ctx + 0x400) + 0x3e0) = val - 1;
    }
}

/* @target 0x883508c0 0x294 mpeg4_vme_pipeline_step */
void mpeg4_vme_pipeline_step(u32 ctx)
{
    u32 state = *(u32 *)(ctx + 0x570);
    u32 cnt;

    switch (state) {
    case 0x10000000:
        if ((u32)((*(s32 *)(ctx + 0x60c) - *(s32 *)(ctx + 0x574))
                + (*(s32 *)(ctx + 0x610) - *(s32 *)(ctx + 0x578))) >= 0x3c) {
            goto kick_intra;
        }
        if ((u32)(*(s32 *)(ctx + 0x61c) - *(s32 *)(ctx + 0x57c)) >= 0xf) {
            goto kick_inter16;
        }
        if ((u32)((*(s32 *)(ctx + 0x620) - *(s32 *)(ctx + 0x580))
                + (*(s32 *)(ctx + 0x624) - *(s32 *)(ctx + 0x584))) >= 0x3c) {
            goto kick_inter8;
        }
        break;
    case 0x10000001:
        if ((u32)((*(s32 *)(ctx + 0x60c) - *(s32 *)(ctx + 0x574))
                + (*(s32 *)(ctx + 0x610) - *(s32 *)(ctx + 0x578))) >= 0x3c) {
            goto kick_intra;
        }
        if ((u32)((*(s32 *)(ctx + 0x620) - *(s32 *)(ctx + 0x580))
                + (*(s32 *)(ctx + 0x624) - *(s32 *)(ctx + 0x584))) >= 0x3c) {
            goto kick_inter8;
        }
        if ((u32)(*(s32 *)(ctx + 0x61c) - *(s32 *)(ctx + 0x57c)) >= 0xf) {
            goto kick_inter16;
        }
        break;
    case 0x10000002:
        if (mpeg4_vme_step_intra(ctx) == 0) {
            *(u32 *)(ctx + 0x570) = 0x10000000;
            *(s32 *)(ctx + 0x574) += *(s32 *)(ctx + 0x588);
            *(s32 *)(ctx + 0x578) += *(s32 *)(ctx + 0x58c);
        }
        break;
    case 0x10000004:
        if (mpeg4_vme_step_inter16(ctx) == 0) {
            *(u32 *)(ctx + 0x570) = 0x10000001;
            *(s32 *)(ctx + 0x57c) += *(s32 *)(ctx + 0x590);
        }
        break;
    case 0x10000008:
        if (mpeg4_vme_step_inter8(ctx) == 0) {
            *(u32 *)(ctx + 0x570) = 0x10000000;
            *(s32 *)(ctx + 0x580) += *(s32 *)(ctx + 0x594);
            *(s32 *)(ctx + 0x584) += *(s32 *)(ctx + 0x598);
        }
        break;
    default:
        break;
    }
    return;

kick_intra:
    me_dcache_writeback_invalidate_all();
    cnt = (u32)(*(s32 *)(ctx + 0x60c) - *(s32 *)(ctx + 0x574));
    if (cnt > 0x3c) {
        cnt = 0x3c;
    }
    *(u32 *)(ctx + 0x588) = cnt;
    *(s32 *)(ctx + 0x58c) = 0x3c - (s32)cnt;
    mpeg4_vme_step_intra(ctx);
    *(u32 *)(ctx + 0x570) = 0x10000002;
    return;

kick_inter16:
    me_dcache_writeback_invalidate_all();
    *(u32 *)(ctx + 0x590) = 0xf;
    mpeg4_vme_step_inter16(ctx);
    *(u32 *)(ctx + 0x570) = 0x10000004;
    return;

kick_inter8:
    me_dcache_writeback_invalidate_all();
    cnt = (u32)(*(s32 *)(ctx + 0x620) - *(s32 *)(ctx + 0x580));
    if (cnt > 0x3c) {
        cnt = 0x3c;
    }
    *(u32 *)(ctx + 0x594) = cnt;
    *(s32 *)(ctx + 0x598) = 0x3c - (s32)cnt;
    mpeg4_vme_step_inter8(ctx);
    *(u32 *)(ctx + 0x570) = 0x10000008;
}

/* @target 0x88350b54 0x354 mpeg4_vme_pipeline_flush */
u32 mpeg4_vme_pipeline_flush(u32 ctx)
{
    u32 state = *(u32 *)(ctx + 0x570);
    s32 busy = 0;
    s32 total_a, done_a, total_b, done_b;

    if (state == 0x10000002) {
        do {
            if ((VME_STATUS_REG & 0xa00) == 0) {
                busy = (s32)mpeg4_vme_step_intra(ctx);
            }
        } while (busy != 0);
        jpeg_csc_helper_209b4();
        *(s32 *)(ctx + 0x574) += *(s32 *)(ctx + 0x588);
        *(s32 *)(ctx + 0x578) += *(s32 *)(ctx + 0x58c);
    } else if (state == 0x10000004) {
        do {
            if ((VME_STATUS_REG & 0xa00) == 0) {
                busy = (s32)mpeg4_vme_step_inter16(ctx);
            }
        } while (busy != 0);
        jpeg_csc_helper_209b4();
        *(s32 *)(ctx + 0x57c) += *(s32 *)(ctx + 0x590);
    } else if (state == 0x10000008) {
        do {
            if ((VME_STATUS_REG & 0xa00) == 0) {
                busy = (s32)mpeg4_vme_step_inter8(ctx);
            }
        } while (busy != 0);
        jpeg_csc_helper_209b4();
        *(s32 *)(ctx + 0x580) += *(s32 *)(ctx + 0x594);
        *(s32 *)(ctx + 0x584) += *(s32 *)(ctx + 0x598);
    }

    total_a = *(s32 *)(ctx + 0x60c);
    done_a  = *(s32 *)(ctx + 0x574);
    total_b = *(s32 *)(ctx + 0x610);
    done_b  = *(s32 *)(ctx + 0x578);
    while ((u32)((total_a - done_a) + (total_b - done_b)) >= 0x3c) {
        u32 n = (u32)(total_a - done_a);
        if (n > 0x3c) { n = 0x3c; }
        *(u32 *)(ctx + 0x588) = n;
        *(s32 *)(ctx + 0x58c) = 0x3c - (s32)n;
        mpeg4_vme_run_intra_sync(ctx);
        done_a += *(s32 *)(ctx + 0x588);
        done_b += *(s32 *)(ctx + 0x58c);
        *(s32 *)(ctx + 0x574) = done_a;
        *(s32 *)(ctx + 0x578) = done_b;
        total_a = *(s32 *)(ctx + 0x60c);
        total_b = *(s32 *)(ctx + 0x610);
    }
    if (total_a != done_a || total_b != done_b) {
        *(s32 *)(ctx + 0x588) = total_a - done_a;
        *(s32 *)(ctx + 0x58c) = total_b - done_b;
        mpeg4_vme_run_intra_sync(ctx);
    }

    total_a = *(s32 *)(ctx + 0x61c);
    done_a  = *(s32 *)(ctx + 0x57c);
    while ((u32)(total_a - done_a) >= 0xf) {
        *(u32 *)(ctx + 0x590) = 0xf;
        mpeg4_vme_run_inter16_sync(ctx);
        done_a += *(s32 *)(ctx + 0x590);
        *(s32 *)(ctx + 0x57c) = done_a;
        total_a = *(s32 *)(ctx + 0x61c);
    }
    if (total_a != done_a) {
        *(s32 *)(ctx + 0x590) = total_a - done_a;
        mpeg4_vme_run_inter16_sync(ctx);
    }

    total_a = *(s32 *)(ctx + 0x620);
    done_a  = *(s32 *)(ctx + 0x580);
    total_b = *(s32 *)(ctx + 0x624);
    done_b  = *(s32 *)(ctx + 0x584);
    while ((u32)((total_a - done_a) + (total_b - done_b)) >= 0x3c) {
        u32 n = (u32)(total_a - done_a);
        if (n > 0x3c) { n = 0x3c; }
        *(u32 *)(ctx + 0x594) = n;
        *(s32 *)(ctx + 0x598) = 0x3c - (s32)n;
        mpeg4_vme_run_inter8_sync(ctx);
        done_a += *(s32 *)(ctx + 0x594);
        done_b += *(s32 *)(ctx + 0x598);
        *(s32 *)(ctx + 0x580) = done_a;
        *(s32 *)(ctx + 0x584) = done_b;
        total_a = *(s32 *)(ctx + 0x620);
        total_b = *(s32 *)(ctx + 0x624);
    }
    if (total_a != done_a || total_b != done_b) {
        *(s32 *)(ctx + 0x594) = total_a - done_a;
        *(s32 *)(ctx + 0x598) = total_b - done_b;
        mpeg4_vme_run_inter8_sync(ctx);
    }

    *(u32 *)(ctx + 0x570) = 0x10000000;
    return 0;
}

/* @target 0x88350ea8 0x830 mpeg4_vop_decode_std */
void mpeg4_vop_decode_std(u32 ctx, u32 *bs)
{
    s32 skip, n_mb, mb_idx, err, resync;
    u32 mb_x, mb_y, mcbpc, v;
    u32 saved[6];

    mpeg4_set_resync_marker_len(ctx);
    *(u32 *)(ctx + 0x5f4) = *(u32 *)(*(u32 *)(ctx + 0x404) + 8);
    skip = mpeg4_check_frame_skip_policy(ctx);
    *(s32 *)(ctx + 0x5fc) = skip;
    if (skip == 0) {
        *(u32 *)(ctx + 0x568) = 0;
        *(u32 *)(ctx + 0x3c8) = 0;
        n_mb = *(s32 *)(ctx + 0x41c);
        *(u32 *)(ctx + 0x59c) = *(u32 *)(*(u32 *)(ctx + 0x3f8) + 0x34);
        *(u32 *)(ctx + 0x5a0) = *(u32 *)(*(u32 *)(ctx + 0x3f8) + 0x3c);
        *(u32 *)(ctx + 0x600) = 2;
        *(u32 *)(ctx + 0x570) = 0x10000000;
        *(u32 *)(ctx + 0x608) = 1;
        *(u32 *)(ctx + 0x604) = 1;
        *(u32 *)(ctx + 0x574) = 0;
        *(u32 *)(ctx + 0x578) = 0;
        *(u32 *)(ctx + 0x57c) = 0;
        *(u32 *)(ctx + 0x580) = 0;
        *(u32 *)(ctx + 0x584) = 0;
        me_bus_clk_enable();
        me_vme_bus_enable();
        mpeg4_vme_load_constants();
        *(u32 *)(ctx + 0x564) = 0;

        if (n_mb > 0) {
            do {
                mb_idx = *(s32 *)(ctx + 0x560);
                saved[0] = bs[0]; saved[1] = bs[1]; saved[2] = bs[2];
                saved[3] = bs[3]; saved[4] = bs[4]; saved[5] = bs[5];
                mb_x = 0;
                mb_y = 0;
                if (mb_idx < *(s32 *)(ctx + 0x41c)) {
                    if (*(s32 *)(*(u32 *)(ctx + 0x3e4) + mb_idx * 4) == 0) {
                        mpeg4_acdc_reset_row(*(u32 *)(ctx + 0x3fc));
                        mpeg4_mc_reset_row(*(u32 *)(ctx + 0x400));
                        mb_idx = *(s32 *)(ctx + 0x560);
                    }
                    mb_x = *(u32 *)(*(u32 *)(ctx + 0x3e4) + mb_idx * 4);
                    mb_y = *(u32 *)(*(u32 *)(ctx + 0x3e8) + mb_idx * 4);
                }

                if (*(s32 *)(ctx + 0x4f8) == 2) {
                    *(u32 *)(ctx + 0x408) |= 2;
                    mpeg4_bs_restore((u32)bs, saved);
                    mpeg4_bs_seek_resync((u32)bs, *(u32 *)(ctx + 0x430));
                    mb_idx = *(s32 *)(ctx + 0x560);
                    err = *(s32 *)(ctx + 0x408);
                } else if (*(s32 *)(ctx + 0x48c) == 2 || *(s32 *)(ctx + 0x5e8) == 0) {
                    err = *(s32 *)(ctx + 0x408);
                } else {
                    if (*(s32 *)(ctx + 0x4f8) == 0 ||
                        (*(s32 *)(ctx + 0x4b0) != 0 && *(s32 *)(ctx + 0x524) == 1)) {
                        *(u32 *)(ctx + 0x5ac) = 0;
                    } else {
                        v = bs[1];
                        bs_skip_inline(bs, 1);
                        *(u32 *)(ctx + 0x5ac) = v >> 31;
                    }
                    if (*(s32 *)(ctx + 0x5ac) != 0) {
                        mb_idx = *(s32 *)(ctx + 0x560);
                        if (mb_idx < *(s32 *)(ctx + 0x41c)) {
                            mpeg4_copy_skipped_mb(ctx, mb_idx);
                            mb_idx = *(s32 *)(ctx + 0x560);
                        }
                        err = *(s32 *)(ctx + 0x408);
                    } else {
                        mpeg4_parse_mcbpc(ctx, (u32)bs);
                        mcbpc = *(u32 *)(ctx + 0x5e0);
                        if (*(s32 *)(ctx + 0x41c) <= *(s32 *)(ctx + 0x560) && mcbpc != 0) {
                            *(u32 *)(ctx + 0x408) |= 4;
                            mpeg4_bs_restore((u32)bs, saved);
                            mpeg4_bs_seek_resync((u32)bs, *(u32 *)(ctx + 0x430));
                            goto finish_err;
                        }
                        if ((mcbpc & 4) == 0) {
                            if (mcbpc != 0) {
                                mpeg4_parse_cbpy(ctx, (u32)bs);
                                if ((*(u32 *)(ctx + 0x5e0) & 8) != 0) {
                                    s32 dq;
                                    v = bs[1];
                                    bs_skip_inline(bs, 2);
                                    dq = *(s32 *)(ctx + 0x38 + (v >> 30) * 4);
                                    *(s32 *)(ctx + 0x5b8) = dq;
                                    *(s32 *)(ctx + 0x5a4) += dq;
                                    if ((u32)(*(s32 *)(ctx + 0x5a4) - 1) > 0x1e) {
                                        *(u32 *)(ctx + 0x5a4) = 0x10;
                                        *(u32 *)(ctx + 0x408) |= 4;
                                    }
                                }
                                if (*(s32 *)(ctx + 0x43c) == 0) {
                                    *(u32 *)(ctx + 0x43c) = *(u32 *)(ctx + 0x5a4);
                                }
                                if (*(s32 *)(ctx + 0x454) == 0) {
                                    mpeg4_update_use_intra_dc_vlc(ctx);
                                }
                                *(u32 *)(ctx + 0x43c) = *(u32 *)(ctx + 0x5a4);
                                if (*(s32 *)(ctx + 0x4a4) != 0) {
                                    *(u32 *)(ctx + 0x408) |= 2;
                                }
                                if (*(s32 *)(ctx + 0x4f8) != 3) {
                                    mcbpc = *(u32 *)(ctx + 0x5e0);
                                    if ((mcbpc & 1) != 0) {
                                        *(u32 *)(ctx + 0x408) |= mpeg4_mc_decode_1mv(*(u32 *)(ctx + 0x400), (u32)bs, mb_x, mb_y);
                                        if (*(s32 *)(ctx + 0x4a4) != 0 && *(s32 *)(ctx + 0x4a8) != 0) {
                                            *(u32 *)(ctx + 0x408) |= 2;
                                            goto check_mb_err;
                                        }
                                        mcbpc = *(u32 *)(ctx + 0x5e0);
                                    }
                                    if ((mcbpc & 2) != 0 && *(s32 *)(ctx + 0x5e8) == 0xf) {
                                        *(u32 *)(ctx + 0x408) |= mpeg4_mc_decode_4mv(*(u32 *)(ctx + 0x400), (u32)bs, mb_x, mb_y);
                                    }
                                }
                                if (*(s32 *)(ctx + 0x454) == 0) {
                                    *(u32 *)(ctx + 0x408) |= mpeg4_acdc_decode_inter_mb(
                                        *(u32 *)(ctx + 0x3fc), (u32)bs,
                                        *(u32 *)(ctx + 0x1c) + *(u32 *)(ctx + 0x564) * 0x300,
                                        ctx + 0x20, *(u32 *)(ctx + 0x5a4), *(u32 *)(ctx + 0x5e4), mb_x);
                                } else {
                                    *(u32 *)(ctx + 0x408) |= 2;
                                }
                                if (*(s32 *)(ctx + 0x408) != 0) {
                                    goto restore_mb;
                                }
                                mpeg4_queue_inter_mb_blocks(ctx, mb_x, mb_y);
                                if ((VME_STATUS_REG & 0xa00) == 0) {
                                    if (*(s32 *)(ctx + 0x61c) >= 0xf ||
                                        *(s32 *)(ctx + 0x620) + *(s32 *)(ctx + 0x624) >= 0x3c) {
                                        mpeg4_vme_pipeline_step(ctx);
                                    }
                                }
                            }
                        } else {
                            if (*(s32 *)(ctx + 0x454) == 0) {
                                v = bs[1];
                                bs_skip_inline(bs, 1);
                                *(u32 *)(ctx + 0x5b4) = v >> 31;
                                mcbpc = *(u32 *)(ctx + 0x5e0);
                            }
                            if (mcbpc != 0) {
                                mpeg4_parse_cbpy(ctx, (u32)bs);
                                if ((*(u32 *)(ctx + 0x5e0) & 8) != 0) {
                                    s32 dq;
                                    v = bs[1];
                                    bs_skip_inline(bs, 2);
                                    dq = *(s32 *)(ctx + 0x38 + (v >> 30) * 4);
                                    *(s32 *)(ctx + 0x5b8) = dq;
                                    *(s32 *)(ctx + 0x5a4) += dq;
                                    if ((u32)(*(s32 *)(ctx + 0x5a4) - 1) > 0x1e) {
                                        *(u32 *)(ctx + 0x5a4) = 0x10;
                                        *(u32 *)(ctx + 0x408) |= 4;
                                    }
                                }
                                if (*(s32 *)(ctx + 0x43c) == 0) {
                                    *(u32 *)(ctx + 0x43c) = *(u32 *)(ctx + 0x5a4);
                                }
                                if (*(s32 *)(ctx + 0x454) == 0) {
                                    mpeg4_update_use_intra_dc_vlc(ctx);
                                }
                                *(u32 *)(ctx + 0x43c) = *(u32 *)(ctx + 0x5a4);
                                if (*(s32 *)(ctx + 0x4a4) != 0) {
                                    *(u32 *)(ctx + 0x408) |= 2;
                                }
                                *(u32 *)(ctx + 0x408) |= mpeg4_mc_set_zero_mv(*(u32 *)(ctx + 0x400), mb_x, mb_y);
                                if (*(s32 *)(ctx + 0x5e8) == 0xf) {
                                    if (*(s32 *)(ctx + 0x454) == 0) {
                                        *(u32 *)(ctx + 0x408) |= mpeg4_acdc_decode_intra_mb(
                                            *(u32 *)(ctx + 0x3fc), (u32)bs,
                                            *(u32 *)(ctx + 0x1c) + *(u32 *)(ctx + 0x564) * 0x300,
                                            ctx + 0x20, *(u32 *)(ctx + 0x5a4), *(u32 *)(ctx + 0x5cc),
                                            *(u32 *)(ctx + 0x5e4), *(u32 *)(ctx + 0x5b4), mb_x);
                                    } else {
                                        *(u32 *)(ctx + 0x408) |= 2;
                                    }
                                    if (*(s32 *)(ctx + 0x408) != 0) {
                                        goto restore_mb;
                                    }
                                    mpeg4_queue_intra_mb_blocks(ctx, mb_x, mb_y);
                                    if ((VME_STATUS_REG & 0xa00) == 0 &&
                                        *(s32 *)(ctx + 0x60c) + *(s32 *)(ctx + 0x610) >= 0x3c) {
                                        mpeg4_vme_pipeline_step(ctx);
                                    }
                                }
                            }
                        }
check_mb_err:
                        if (*(u32 *)(ctx + 0x408) != 0) {
restore_mb:
                            mpeg4_bs_restore((u32)bs, saved);
                            mpeg4_bs_seek_resync((u32)bs, *(u32 *)(ctx + 0x430));
                        }
                        mb_idx = *(s32 *)(ctx + 0x560);
                        err = *(s32 *)(ctx + 0x408);
                    }
                }

                *(s32 *)(ctx + 0x560) = mb_idx + 1;
                if (err != 0) {
                    mpeg4_bs_seek_resync((u32)bs, *(u32 *)(ctx + 0x430));
                }
                resync = mpeg4_bs_check_next_resync((u32)bs, *(u32 *)(ctx + 0x430) - 1);
                *(s32 *)(ctx + 0x56c) = resync;
                if (resync == 0) {
                    break;
                }
                *(s32 *)(ctx + 0x564) += 1;
            } while (*(s32 *)(ctx + 0x564) < n_mb);
        }

        me_dcache_writeback_invalidate_all();
        do {
            if ((VME_STATUS_REG & 0xa00) == 0) {
                err = (s32)mpeg4_vme_pipeline_flush(ctx);
            } else {
                err = 1;
            }
        } while (err != 0);
        me_vme_bus_disable();
        me_bus_clk_disable();
        *(u32 *)(ctx + 0x60c) = 0;
        *(u32 *)(ctx + 0x610) = 0;
        *(u32 *)(ctx + 0x61c) = 0;
        *(u32 *)(ctx + 0x620) = 0;
        *(u32 *)(ctx + 0x624) = 0;
    }

finish_err:
    if (*(s32 *)(ctx + 0x408) != 0) {
        jpeg_csc_helper_209d0();
        jpeg_csc_helper_209b4();
        VME_CTRL_REG &= 0xffff7fffU;
        me_vme_bus_disable();
        me_bus_clk_disable();
    }
}

/* @target 0x883516d8 0x10 mpeg4_set_unsupported_err */
void mpeg4_set_unsupported_err(u32 ctx)
{
    *(u32 *)(ctx + 0x408) |= 2;
}

/* @target 0x883516e8 0x3c mpeg4_calc_time_inc_bits */
void mpeg4_calc_time_inc_bits(u32 ctx)
{
    s32 bits = 16;
    u32 val = *(u32 *)(ctx + 0x490) - 1;

    *(s32 *)(ctx + 0x42c) = 16;
    if ((val & 0x8000) == 0) {
        do {
            val <<= 1;
            bits--;
            val |= 1;
        } while (((val - 1) & 0x8000) == 0);
        *(s32 *)(ctx + 0x42c) = bits;
    }
}

/* @target 0x88351724 0x2c mpeg4_calc_mb_num_bits */
void mpeg4_calc_mb_num_bits(u32 ctx)
{
    s32 bits = 0;
    u32 n = (u32)(*(s32 *)(ctx + 0x414) * *(s32 *)(ctx + 0x418) - 1);

    do {
        n >>= 1;
        bits++;
    } while (n != 0);
    *(s32 *)(ctx + 0x434) = bits;
}

/* @target 0x88351750 0x6c mpeg4_set_resync_marker_len */
void mpeg4_set_resync_marker_len(u32 ctx)
{
    s32 vop_type = *(s32 *)(ctx + 0x4f8);
    s32 len = 17;

    if (vop_type != 0 && *(s32 *)(ctx + 0x48c) != 2) {
        if (vop_type == 1) {
            len = *(s32 *)(ctx + 0x530) + 16;
        } else if (vop_type == 2) {
            s32 f = *(s32 *)(ctx + 0x530);
            s32 b = *(s32 *)(ctx + 0x534);
            len = (b < f ? f : b) + 16;
        } else {
            return;
        }
    }
    *(s32 *)(ctx + 0x430) = len;
}

/* @target 0x883517bc 0x48 mpeg4_set_intra_dc_vlc_thr */
void mpeg4_set_intra_dc_vlc_thr(u32 ctx)
{
    u32 idx = *(u32 *)(ctx + 0x518);
    if (idx > 7) {
        idx = 7;
        *(u32 *)(ctx + 0x518) = 7;
        *(u32 *)(ctx + 0x408) |= 4;
    }
    *(u32 *)(ctx + 0x438) = g_mpeg4_intra_dc_thr_tbl[idx];
}

/* Helper macro replaced below with direct table indexing */
/* @target 0x88351804 0x24 mpeg4_update_use_intra_dc_vlc */
void mpeg4_update_use_intra_dc_vlc(u32 ctx)
{
    *(u32 *)(ctx + 0x5cc) = (*(s32 *)(ctx + 0x43c) < *(s32 *)(ctx + 0x438)) ? 1U : 0U;
}

/* @target 0x88351828 0x608 mpeg4_alloc_frame_buffers */
u32 mpeg4_alloc_frame_buffers(u32 *ctx, s32 w, s32 h)
{
    u32 mb_w = (u32)(w + 15) >> 4;
    u32 mb_h = (u32)(h + 15) >> 4;
    u32 p, u, x, y, idx;
    s32 i;

    if (ctx[5] == 0) {
        ctx[5] = mb_w * mb_h;
    }
    if (ctx[0x109] < mb_w || ctx[0x10a] < mb_h) {
        ctx[0x109] = mb_w;
        ctx[0x10a] = mb_h;
        ctx[0x105] = mb_w;
        ctx[0x106] = mb_h;
        ctx[0x107] = mb_w * mb_h;
        if (ctx[0xf9] != 0) { mpeg4_arena_free((u32)ctx, ctx[0xf9], ctx[0]); ctx[0xf9] = 0; }
        if (ctx[0xfa] != 0) { mpeg4_arena_free((u32)ctx, ctx[0xfa], ctx[0]); ctx[0xfa] = 0; }
        ctx[0xf9] = mpeg4_arena_alloc((u32)ctx, ctx[0x107] * 4, ctx[0]);
        if (ctx[0xf9] == 0) { goto oom; }
        ctx[0xfa] = mpeg4_arena_alloc((u32)ctx, ctx[0x107] * 4, ctx[0]);
        if (ctx[0xfa] == 0) { goto oom; }
        if (ctx[7] != 0)     { mpeg4_arena_free((u32)ctx, ctx[7],     ctx[0]); ctx[7] = 0; }
        if (ctx[0x185] != 0) { mpeg4_arena_free((u32)ctx, ctx[0x185], ctx[0]); ctx[0x185] = 0; }
        if (ctx[0x186] != 0) { mpeg4_arena_free((u32)ctx, ctx[0x186], ctx[0]); ctx[0x186] = 0; }
        if (ctx[0x18a] != 0) { mpeg4_arena_free((u32)ctx, ctx[0x18a], ctx[0]); ctx[0x18a] = 0; }
        if (ctx[0x18b] != 0) { mpeg4_arena_free((u32)ctx, ctx[0x18b], ctx[0]); ctx[0x18b] = 0; }
        if (ctx[0x18c] != 0) { mpeg4_arena_free((u32)ctx, ctx[0x18c], ctx[0]); ctx[0x18c] = 0; }
        p = mpeg4_arena_alloc((u32)ctx, ctx[0x107] * 0x300 + 0x40, ctx[0]);
        ctx[7] = p;
        if (p == 0) { goto oom; }
        ctx[7] = (p + 0x3fU) & 0xffffffc0U;
        for (i = 0x18d; i <= 0x190; i++) {
            if (ctx[i] != 0) { mpeg4_arena_free((u32)ctx, ctx[i], ctx[0]); ctx[i] = 0; }
        }
        for (i = 0x18d; i <= 0x190; i++) {
            p = mpeg4_arena_alloc((u32)ctx, 0x5e8, ctx[0]);
            ctx[i] = p;
            if (p == 0) { goto oom; }
        }
        for (i = 0x18d; i <= 0x190; i++) {
            ctx[i] = (ctx[i] + 0x3fU) & 0xffffffc0U;
        }
        ctx[0x185] = mpeg4_arena_alloc((u32)ctx, ctx[0x107] << 5, ctx[0]); if (ctx[0x185] == 0) { goto oom; }
        ctx[0x186] = mpeg4_arena_alloc((u32)ctx, ctx[0x107] << 4, ctx[0]); if (ctx[0x186] == 0) { goto oom; }
        ctx[0x18a] = mpeg4_arena_alloc((u32)ctx, ctx[0x107] << 3, ctx[0]); if (ctx[0x18a] == 0) { goto oom; }
        ctx[0x18b] = mpeg4_arena_alloc((u32)ctx, ctx[0x107] << 5, ctx[0]); if (ctx[0x18b] == 0) { goto oom; }
        ctx[0x18c] = mpeg4_arena_alloc((u32)ctx, ctx[0x107] << 4, ctx[0]); if (ctx[0x18c] == 0) { goto oom; }
        if (ctx[0x19a] != 0) { mpeg4_arena_free((u32)ctx, ctx[0x19a], ctx[0]); ctx[0x19a] = 0; }
        p = mpeg4_arena_alloc((u32)ctx, 0x1700, ctx[0]);
        ctx[0x19a] = p;
        if (p == 0) { goto oom; }
        u = (p + 0x3fU) & 0xffffffc0U;
        for (i = 0; i < 13; i++) {
            ctx[0x19a + i] = u + (u32)i * 0x1c0;
        }
        mpeg4_init_vme_ucode_tables((u32)ctx);
        me_bus_clk_enable();
        me_vme_bus_enable();
        mpeg4_vme_clear_coeff_buf_all((u32)ctx);
        me_vme_bus_disable();
        me_bus_clk_disable();
        ctx[0x178] = 0;
        ctx[0x179] = 0;
        for (i = 0; i < 6; i++) {
            ctx[8 + i] = 0;
        }
        idx = 0;
        for (y = 0; y < ctx[0x106]; y++) {
            for (x = 0; x < ctx[0x105]; x++) {
                ((u32 *)ctx[0xf9])[idx] = x;
                ((u32 *)ctx[0xfa])[idx] = y;
                idx++;
            }
        }
    } else if (mb_w != ctx[0x105] || mb_h != ctx[0x106]) {
        ctx[0x105] = mb_w;
        ctx[0x106] = mb_h;
        ctx[0x107] = mb_w * mb_h;
        idx = 0;
        for (y = 0; y < mb_h; y++) {
            for (x = 0; x < mb_w; x++) {
                ((u32 *)ctx[0xf9])[idx] = x;
                ((u32 *)ctx[0xfa])[idx] = y;
                idx++;
            }
        }
    }
    for (i = 0; i < 2; i++) {
        if (ctx[0xf3 + i] != 0) {
            ctx[0x102] |= mpeg4_framebuf_alloc(ctx[0xf3 + i], ctx[0x105] << 4, ctx[0x106] << 4, 16);
        }
    }
    ctx[0x102] |= mpeg4_acdc_alloc_rows(ctx[0xff], (s32)ctx[0x105]);
    ctx[0x102] |= mpeg4_mc_alloc_rows(ctx[0x100], (s32)ctx[0x105], (s32)ctx[0x106]);
    mpeg4_calc_mb_num_bits((u32)ctx);
    return ctx[0x102];

oom:
    ctx[0x102] |= 0x81000000U;
    return ctx[0x102];
}

/* @target 0x88351e30 0x8c mpeg4_alloc_dp_mb_buf */
u32 mpeg4_alloc_dp_mb_buf(u32 *ctx)
{
    u32 n = ctx[0x107];
    if (ctx[0x108] != n) {
        if (ctx[0xf8] != 0) {
            mpeg4_arena_free((u32)ctx, ctx[0xf8], ctx[0]);
            ctx[0xf8] = 0;
        }
        ctx[0xf8] = mpeg4_arena_alloc((u32)ctx, n << 6, ctx[0]);
        if (ctx[0xf8] == 0) {
            ctx[0x102] |= 0x81000000U;
            return ctx[0x102];
        }
        ctx[0x108] = n;
    }
    return ctx[0x102];
}

/* @target 0x88351ebc 0x40 mpeg4_free_dp_mb_buf */
void mpeg4_free_dp_mb_buf(u32 *ctx)
{
    if (ctx[0xf8] != 0) {
        mpeg4_arena_free((u32)ctx, ctx[0xf8], ctx[0]);
        ctx[0xf8] = 0;
    }
    ctx[0x108] = 0;
}

/* @target 0x88351efc 0x550 mpeg4_init_vme_ucode_tables */
void mpeg4_init_vme_ucode_tables(u32 ctx)
{
    s32 t, i;
    u32 *dst;
    u32 addrs[13];

    for (t = 0; t < 13; t++) {
        dst = *(u32 **)(ctx + 0x668 + t * 4);
        for (i = 0; i < 0x69; i++) {
            dst[i] = g_mpeg4_vme_ucode_tbl[t][i];
        }
        addrs[t] = ((u32)dst & 0x0fffffffU) | 0x40000000U;
    }

    *(u32 *)(ctx + 0x69c) = 0x403c22d4U;
    *(u32 *)(ctx + 0x6a0) = 0x403c2478U;
    *(u32 *)(ctx + 0x6a4) = 0x403c261cU;
    *(u32 *)(ctx + 0x6a8) = 0x403c27c0U;
    *(u32 *)(ctx + 0x6ac) = 0x403c2964U;
    *(u32 *)(ctx + 0x6b0) = 0x403c2b08U;
    *(u32 *)(ctx + 0x6b4) = 0x403c2cacU;
    *(u32 *)(ctx + 0x6b8) = 0x403c2e50U;

    *(u32 *)(ctx + 0x6bc) = 0x403c2130U;
    *(u32 *)(ctx + 0x6c0) = 0x403c2478U;
    *(u32 *)(ctx + 0x6c4) = 0x403c261cU;
    *(u32 *)(ctx + 0x6c8) = 0x403c27c0U;
    *(u32 *)(ctx + 0x6cc) = 0x403c2964U;
    *(u32 *)(ctx + 0x6d0) = 0x403c2b08U;
    *(u32 *)(ctx + 0x6d4) = 0x403c2cacU;
    *(u32 *)(ctx + 0x6d8) = 0x403c2ff4U;
    *(u32 *)(ctx + 0x6dc) = 0x403c3198U;

    *(u32 *)(ctx + 0x6e0) = 0x403c22d4U;
    *(u32 *)(ctx + 0x6e4) = 0x403c2478U;
    *(u32 *)(ctx + 0x6e8) = 0x403c261cU;
    *(u32 *)(ctx + 0x6ec) = 0x403c27c0U;
    *(u32 *)(ctx + 0x6f0) = 0x403c2964U;
    *(u32 *)(ctx + 0x6f4) = 0x403c2b08U;
    *(u32 *)(ctx + 0x6f8) = 0x403c2cacU;
    *(u32 *)(ctx + 0x6fc) = 0x403c333cU;
    *(u32 *)(ctx + 0x700) = 0x403c34e0U;

    *(u32 *)(ctx + 0x704) = addrs[1];
    *(u32 *)(ctx + 0x708) = addrs[2];
    *(u32 *)(ctx + 0x70c) = addrs[3];
    *(u32 *)(ctx + 0x710) = addrs[4];
    *(u32 *)(ctx + 0x714) = addrs[5];
    *(u32 *)(ctx + 0x718) = addrs[6];
    *(u32 *)(ctx + 0x71c) = addrs[7];
    *(u32 *)(ctx + 0x720) = addrs[8];

    *(u32 *)(ctx + 0x724) = addrs[0];
    *(u32 *)(ctx + 0x728) = addrs[2];
    *(u32 *)(ctx + 0x72c) = addrs[3];
    *(u32 *)(ctx + 0x730) = addrs[4];
    *(u32 *)(ctx + 0x734) = addrs[5];
    *(u32 *)(ctx + 0x738) = addrs[6];
    *(u32 *)(ctx + 0x73c) = addrs[7];
    *(u32 *)(ctx + 0x740) = addrs[9];
    *(u32 *)(ctx + 0x744) = addrs[10];

    *(u32 *)(ctx + 0x748) = addrs[1];
    *(u32 *)(ctx + 0x74c) = addrs[2];
    *(u32 *)(ctx + 0x750) = addrs[3];
    *(u32 *)(ctx + 0x754) = addrs[4];
    *(u32 *)(ctx + 0x758) = addrs[5];
    *(u32 *)(ctx + 0x75c) = addrs[6];
    *(u32 *)(ctx + 0x760) = addrs[7];
    *(u32 *)(ctx + 0x764) = addrs[11];
    *(u32 *)(ctx + 0x768) = addrs[12];

    me_dcache_writeback_range(*(void **)(ctx + 0x668), 0x16c0);
    me_dcache_writeback_range((void *)(ctx + 0x704), 0x20);
    me_dcache_writeback_range((void *)(ctx + 0x724), 0x24);
    me_dcache_writeback_range((void *)(ctx + 0x748), 0x24);
    me_dcache_writeback_range((void *)(ctx + 0x69c), 0x20);
    me_dcache_writeback_range((void *)(ctx + 0x6bc), 0x24);
    me_dcache_writeback_range((void *)(ctx + 0x6e0), 0x24);
}

/* @target 0x8835244c 0x28 mpeg4_clear_ac_pred_dirs */
void mpeg4_clear_ac_pred_dirs(u32 ctx, u32 *dirs, s32 ac_pred_flag)
{
    (void)ctx;
    if (ac_pred_flag == 0) {
        dirs[0] = 0; dirs[1] = 0; dirs[2] = 0;
        dirs[3] = 0; dirs[4] = 0; dirs[5] = 0;
    }
}

/* @target 0x88352474 0x94 mpeg4_vop_decode_dp */
void mpeg4_vop_decode_dp(u32 ctx, u32 bs)
{
    s32 vop_type;

    mpeg4_set_resync_marker_len(ctx);
    vop_type = *(s32 *)(ctx + 0x4f8);
    if (vop_type == 0) {
        mpeg4_vop_decode_dp_i(ctx, (u32 *)bs);
    } else if (vop_type == 1) {
        mpeg4_vop_decode_dp_p(ctx, (u32 *)bs);
    } else if (vop_type == 2) {
        *(u32 *)(ctx + 0x408) |= 2;
        mpeg4_bs_seek_resync(bs, *(u32 *)(ctx + 0x430));
    }
}

/* @target 0x88352508 0x530 mpeg4_vop_decode_dp_i */
void mpeg4_vop_decode_dp_i(u32 ctx, u32 *bs)
{
    s32 count = 0;
    s32 mb_base, i, dq;
    u32 saved[6];
    u32 v, entry;

    *(u32 *)(ctx + 0x564) = 0;
    saved[0] = bs[0]; saved[1] = bs[1]; saved[2] = bs[2];
    saved[3] = bs[3]; saved[4] = bs[4]; saved[5] = bs[5];

    do {
        mb_base = *(s32 *)(ctx + 0x560);
        if (mb_base + count < *(s32 *)(ctx + 0x41c)) {
            if (*(s32 *)(*(u32 *)(ctx + 0x3e4) + (mb_base + count) * 4) == 0) {
                mpeg4_acdc_reset_row(*(u32 *)(ctx + 0x3fc));
            }
        }
        if (*(s32 *)(ctx + 0x48c) != 0) {
            *(u32 *)(ctx + 0x408) |= 2;
            goto err_restore;
        }
        if (*(s32 *)(ctx + 0x5e8) != 0) {
            mpeg4_parse_mcbpc(ctx, (u32)bs);
            if (*(s32 *)(ctx + 0x5e0) != 0) {
                if (count + *(s32 *)(ctx + 0x560) >= *(s32 *)(ctx + 0x41c)) {
                    *(u32 *)(ctx + 0x408) |= 4;
                    goto err_restore;
                }
                entry = *(u32 *)(ctx + 0x3e0) + (u32)count * 0x40;
                *(u32 *)entry = *(u32 *)(ctx + 0x5e0);
                *(u32 *)(entry + 4) = *(u32 *)(ctx + 0x5e4);
                if ((*(u32 *)(ctx + 0x5e0) & 8) != 0) {
                    v = bs[1];
                    bs_skip_inline(bs, 2);
                    dq = *(s32 *)(ctx + 0x38 + (v >> 30) * 4);
                    *(s32 *)(ctx + 0x5b8) = dq;
                    *(s32 *)(ctx + 0x5a4) += dq;
                    if ((u32)(*(s32 *)(ctx + 0x5a4) - 1) > 0x1e) {
                        *(u32 *)(ctx + 0x5a4) = 0x10;
                        *(u32 *)(ctx + 0x408) |= 4;
                    }
                }
                if (*(s32 *)(ctx + 0x43c) == 0) {
                    *(u32 *)(ctx + 0x43c) = *(u32 *)(ctx + 0x5a4);
                }
                mpeg4_update_use_intra_dc_vlc(ctx);
                *(u32 *)(ctx + 0x43c) = *(u32 *)(ctx + 0x5a4);
                *(u32 *)(entry + 0x3c) = *(u32 *)(ctx + 0x5cc);
                *(u32 *)(entry + 8) = *(u32 *)(ctx + 0x5a4);
                if (*(s32 *)(ctx + 0x5cc) != 0) {
                    *(u32 *)(ctx + 0x408) |= mpeg4_acdc_decode_dp_dc(
                        *(u32 *)(ctx + 0x3fc), (u32)bs, *(u32 *)(ctx + 0x5a4),
                        *(u32 *)(*(u32 *)(ctx + 0x3e4) + (*(s32 *)(ctx + 0x560) + count) * 4),
                        entry + 0x24, entry + 0xc);
                }
                count++;
                if (*(u32 *)(ctx + 0x408) != 0) {
                    goto err_restore;
                }
            }
        } else {
            count++;
            if (*(u32 *)(ctx + 0x408) != 0) {
                goto err_restore;
            }
        }
    } while ((bs[1] >> 13) != 0x6b001U);

    bs_skip_inline(bs, 19);

    for (i = 0; i < count; i++) {
        if (*(s32 *)(ctx + 0x5e8) != 0) {
            u32 ac_pred = bs[1] >> 31;
            bs_skip_inline(bs, 1);
            *(u32 *)(ctx + 0x5b4) = ac_pred;
            entry = *(u32 *)(ctx + 0x3e0) + (u32)i * 0x40;
            if (*(s32 *)(entry + 0x3c) == 0) {
                *(u32 *)(entry + 0xc) = ac_pred;
            } else {
                mpeg4_clear_ac_pred_dirs(ctx, (u32 *)(entry + 0xc), (s32)ac_pred);
            }
            *(u32 *)(ctx + 0x5e4) = *(u32 *)(entry + 4);
            *(u32 *)(ctx + 0x5e0) = *(u32 *)entry;
            mpeg4_parse_cbpy(ctx, (u32)bs);
            *(u32 *)(entry + 4) = *(u32 *)(ctx + 0x5e4);
        }
    }

    for (i = 0; i < count; i++) {
        if (*(s32 *)(ctx + 0x5e8) != 0) {
            s32 idx = *(s32 *)(ctx + 0x560) + i;
            if (*(s32 *)(*(u32 *)(ctx + 0x3e4) + idx * 4) == 0) {
                mpeg4_acdc_reset_row(*(u32 *)(ctx + 0x3fc));
            }
            entry = *(u32 *)(ctx + 0x3e0) + (u32)i * 0x40;
            *(u32 *)(ctx + 0x408) |= mpeg4_acdc_decode_intra_dp_ac(
                *(u32 *)(ctx + 0x3fc), (u32)bs,
                *(u32 *)(ctx + 0x1c) + *(u32 *)(ctx + 0x564) * 0x300,
                ctx + 0x20, *(u32 *)(entry + 8), *(u32 *)(entry + 4),
                entry + 0x24, entry + 0xc,
                *(u32 *)(*(u32 *)(ctx + 0x3e4) + idx * 4),
                *(u32 *)(entry + 0x3c));
            if (*(u32 *)(ctx + 0x408) != 0) {
                goto err_restore;
            }
            mpeg4_idct_put_mb(
                *(u32 *)(ctx + 0x3f8),
                *(u32 *)(ctx + 0x1c) + *(u32 *)(ctx + 0x564) * 0x300,
                *(s32 *)(*(u32 *)(ctx + 0x3e4) + idx * 4) << 4,
                *(s32 *)(*(u32 *)(ctx + 0x3e8) + idx * 4) << 4,
                ctx + 0x20);
        }
    }

    if (mpeg4_bs_check_next_resync((u32)bs, *(u32 *)(ctx + 0x430) - 1) == 0) {
        *(s32 *)(ctx + 0x560) += count;
        return;
    }
    *(u32 *)(ctx + 0x408) |= 1;

err_restore:
    mpeg4_bs_restore((u32)bs, saved);
    mpeg4_bs_seek_resync((u32)bs, *(u32 *)(ctx + 0x430));
}

/* @target 0x88352a38 0xa0c mpeg4_vop_decode_dp_p */
void mpeg4_vop_decode_dp_p(u32 ctx, u32 *bs)
{
    s32 count = 0;
    s32 i, idx, dq;
    u32 saved[6];
    u32 *entry;
    u32 v, mcbpc, b;

    *(u32 *)(ctx + 0x564) = 0;
    saved[0] = bs[0]; saved[1] = bs[1]; saved[2] = bs[2];
    saved[3] = bs[3]; saved[4] = bs[4]; saved[5] = bs[5];

    do {
        idx = *(s32 *)(ctx + 0x560) + count;
        if (idx < *(s32 *)(ctx + 0x41c) && *(s32 *)(*(u32 *)(ctx + 0x3e4) + idx * 4) == 0) {
            mpeg4_mc_reset_row(*(u32 *)(ctx + 0x400));
        }
        if (*(s32 *)(ctx + 0x48c) != 0) {
            *(u32 *)(ctx + 0x408) |= 2;
            goto err_restore;
        }
        if (*(s32 *)(ctx + 0x5e8) == 0) {
            count++;
            if (*(u32 *)(ctx + 0x408) != 0) { goto err_restore; }
        } else {
            s32 not_coded = -((s32)bs[1] >> 31);
            bs_skip_inline(bs, 1);
            *(s32 *)(ctx + 0x5ac) = not_coded;
            if (not_coded != 0) {
                *(u32 *)(*(u32 *)(ctx + 0x3e0) + (u32)count * 0x40) = 0;
                if (idx >= *(s32 *)(ctx + 0x41c)) {
                    *(u32 *)(ctx + 0x408) |= 4;
                    goto err_restore;
                }
                mpeg4_mc_set_zero_mv(*(u32 *)(ctx + 0x400),
                    *(u32 *)(*(u32 *)(ctx + 0x3e4) + idx * 4),
                    *(u32 *)(*(u32 *)(ctx + 0x3e8) + idx * 4));
                count++;
                if (*(u32 *)(ctx + 0x408) != 0) { goto err_restore; }
            } else {
                mpeg4_parse_mcbpc(ctx, (u32)bs);
                mcbpc = *(u32 *)(ctx + 0x5e0);
                if (idx >= *(s32 *)(ctx + 0x41c) && mcbpc != 0) {
                    *(u32 *)(ctx + 0x408) |= 4;
                    goto err_restore;
                }
                entry = (u32 *)(*(u32 *)(ctx + 0x3e0) + (u32)count * 0x40);
                entry[0] = mcbpc;
                entry[1] = *(u32 *)(ctx + 0x5e4);
                if (mcbpc != 0) {
                    u32 mx = *(u32 *)(*(u32 *)(ctx + 0x3e4) + idx * 4);
                    u32 my = *(u32 *)(*(u32 *)(ctx + 0x3e8) + idx * 4);
                    if ((mcbpc & 1) != 0) {
                        *(u32 *)(ctx + 0x408) |= mpeg4_mc_parse_dp_1mv(*(u32 *)(ctx + 0x400), (u32)bs, mx, my, (u32)(entry + 3));
                    } else if ((mcbpc & 2) != 0) {
                        *(u32 *)(ctx + 0x408) |= mpeg4_mc_parse_dp_4mv(*(u32 *)(ctx + 0x400), (u32)bs, mx, my, (u32)(entry + 3));
                    } else {
                        *(u32 *)(ctx + 0x408) |= mpeg4_mc_set_zero_mv(*(u32 *)(ctx + 0x400), mx, my);
                    }
                    count++;
                    if (*(u32 *)(ctx + 0x408) != 0) { goto err_restore; }
                }
            }
        }
    } while ((bs[1] >> 15) != 0x1f001U);

    bs_skip_inline(bs, 17);

    for (i = 0; i < count; i++) {
        idx = *(s32 *)(ctx + 0x560) + i;
        if (*(s32 *)(*(u32 *)(ctx + 0x3e4) + idx * 4) == 0) {
            mpeg4_acdc_reset_row(*(u32 *)(ctx + 0x3fc));
        }
        if (*(s32 *)(ctx + 0x5e8) == 0) {
            continue;
        }
        entry = (u32 *)(*(u32 *)(ctx + 0x3e0) + (u32)i * 0x40);
        if (entry[0] != 0) {
            if ((entry[0] & 4) != 0) {
                v = bs[1];
                bs_skip_inline(bs, 1);
                *(u32 *)(ctx + 0x5b4) = v >> 31;
            }
            *(u32 *)(ctx + 0x5e4) = entry[1];
            *(u32 *)(ctx + 0x5e0) = entry[0];
            mpeg4_parse_cbpy(ctx, (u32)bs);
            entry[1] = *(u32 *)(ctx + 0x5e4);
            if ((entry[0] & 8) != 0) {
                v = bs[1];
                bs_skip_inline(bs, 2);
                dq = *(s32 *)(ctx + 0x38 + (v >> 30) * 4);
                *(s32 *)(ctx + 0x5b8) = dq;
                *(s32 *)(ctx + 0x5a4) += dq;
                if ((u32)(*(s32 *)(ctx + 0x5a4) - 1) > 0x1e) {
                    *(u32 *)(ctx + 0x5a4) = 0x10;
                    *(u32 *)(ctx + 0x408) |= 4;
                    goto err_restore;
                }
            }
            if (*(s32 *)(ctx + 0x43c) == 0) {
                *(u32 *)(ctx + 0x43c) = *(u32 *)(ctx + 0x5a4);
            }
            mpeg4_update_use_intra_dc_vlc(ctx);
            *(u32 *)(ctx + 0x43c) = *(u32 *)(ctx + 0x5a4);
            entry[2] = *(u32 *)(ctx + 0x5a4);
            if ((entry[0] & 4) != 0) {
                entry[0xf] = *(u32 *)(ctx + 0x5cc);
                if (*(s32 *)(ctx + 0x5cc) == 0) {
                    entry[3] = *(u32 *)(ctx + 0x5b4);
                } else {
                    *(u32 *)(ctx + 0x408) |= mpeg4_acdc_decode_dp_dc(
                        *(u32 *)(ctx + 0x3fc), (u32)bs, *(u32 *)(ctx + 0x5a4),
                        *(u32 *)(*(u32 *)(ctx + 0x3e4) + idx * 4),
                        (u32)(entry + 9), (u32)(entry + 3));
                    mpeg4_clear_ac_pred_dirs(ctx, entry + 3, *(s32 *)(ctx + 0x5b4));
                }
                continue;
            }
        }
        mpeg4_acdc_reset_block_pred(*(u32 *)(ctx + 0x3fc), *(u32 *)(*(u32 *)(ctx + 0x3e4) + idx * 4));
    }

    for (i = 0; i < count; i++) {
        if (*(s32 *)(ctx + 0x5e8) == 0) {
            continue;
        }
        idx = *(s32 *)(ctx + 0x560) + i;
        if (*(s32 *)(*(u32 *)(ctx + 0x3e4) + idx * 4) == 0) {
            mpeg4_acdc_reset_row(*(u32 *)(ctx + 0x3fc));
        }
        entry = (u32 *)(*(u32 *)(ctx + 0x3e0) + (u32)i * 0x40);
        if (entry[0] == 0) {
            mpeg4_copy_skipped_mb(ctx, idx);
        } else if ((entry[0] & 4) == 0) {
            u32 mx = *(u32 *)(*(u32 *)(ctx + 0x3e4) + idx * 4);
            u32 my = *(u32 *)(*(u32 *)(ctx + 0x3e8) + idx * 4);
            u32 fb = *(u32 *)(ctx + 0x3f8);
            u32 stride_y = *(u32 *)(fb + 0x34);
            u32 stride_c = *(u32 *)(fb + 0x3c);
            u32 y_ptrs[4];

            *(u32 *)(ctx + 0x408) |= mpeg4_acdc_decode_inter_dp(
                *(u32 *)(ctx + 0x3fc), (u32)bs,
                *(u32 *)(ctx + 0x1c) + *(u32 *)(ctx + 0x564) * 0x300,
                ctx + 0x20, entry[2], entry[1], mx);
            if ((entry[0] & 1) != 0) {
                *(u32 *)(ctx + 0x408) |= mpeg4_mc_apply_dp_1mv(*(u32 *)(ctx + 0x400), mx, my, (u32)(entry + 3));
            } else {
                *(u32 *)(ctx + 0x408) |= mpeg4_mc_apply_dp_4mv(*(u32 *)(ctx + 0x400), mx, my, (u32)(entry + 3));
            }
            if (*(u32 *)(ctx + 0x408) != 0) { goto err_restore; }

            y_ptrs[0] = *(u32 *)(fb + 8) + my * 16 * stride_y + mx * 16;
            y_ptrs[1] = y_ptrs[0] + 8;
            y_ptrs[2] = y_ptrs[0] + stride_y * 8;
            y_ptrs[3] = y_ptrs[2] + 8;
            for (b = 0; b < 6; b++) {
                if ((entry[1] >> ((11 - b) & 31)) & 1) {
                    u32 dst, st;
                    if (b < 4) {
                        dst = y_ptrs[b];
                        st = stride_y;
                    } else if (b == 4) {
                        dst = *(u32 *)(fb + 0xc) + my * 8 * stride_c + mx * 8;
                        st = stride_c;
                    } else {
                        dst = *(u32 *)(fb + 0x10) + my * 8 * stride_c + mx * 8;
                        st = stride_c;
                    }
                    mpeg4_idct_add_block(fb,
                        *(u32 *)(ctx + 0x1c) + (*(u32 *)(ctx + 0x564) * 6 + b) * 0x80,
                        *(u32 *)(ctx + 0x20 + b * 4), dst, st);
                }
            }
        } else {
            u32 mx = *(u32 *)(*(u32 *)(ctx + 0x3e4) + idx * 4);
            u32 my = *(u32 *)(*(u32 *)(ctx + 0x3e8) + idx * 4);
            *(u32 *)(ctx + 0x408) |= mpeg4_acdc_decode_intra_dp_ac(
                *(u32 *)(ctx + 0x3fc), (u32)bs,
                *(u32 *)(ctx + 0x1c) + *(u32 *)(ctx + 0x564) * 0x300,
                ctx + 0x20, entry[2], entry[1], (u32)(entry + 9), (u32)(entry + 3),
                mx, entry[0xf]);
            if (*(u32 *)(ctx + 0x408) != 0) { goto err_restore; }
            mpeg4_idct_put_mb(*(u32 *)(ctx + 0x3f8),
                *(u32 *)(ctx + 0x1c) + *(u32 *)(ctx + 0x564) * 0x300,
                (s32)(mx << 4), (s32)(my << 4), ctx + 0x20);
        }
    }

    if (mpeg4_bs_check_next_resync((u32)bs, *(u32 *)(ctx + 0x430) - 1) == 0) {
        *(s32 *)(ctx + 0x560) += count;
        return;
    }
    *(u32 *)(ctx + 0x408) |= 1;

err_restore:
    mpeg4_bs_restore((u32)bs, saved);
    mpeg4_bs_seek_resync((u32)bs, *(u32 *)(ctx + 0x430));
}

/* @target 0x88353444 0x9c mpeg4_vme_clear_coeff_buf_all */
void mpeg4_vme_clear_coeff_buf_all(u32 ctx)
{
    u32 addr = *(u32 *)(ctx + 0x1c);
    s32 rem = *(s32 *)(ctx + 0x41c);
    s32 chunk = rem < 0x155 ? rem : 0x155;

    vme_cmd_21(0, 1);
    jpeg_csc_helper_209b4();
    do {
        rem -= chunk;
        vme_dma_2d_c(addr, 0, (u32)(chunk * 0xc0), 1, 0, 0, 0, (u32)(chunk * 0xc0));
        addr += (u32)(chunk * 0x300);
        jpeg_csc_helper_209b4();
        if (rem < chunk) { chunk = rem; }
    } while (rem != 0);
}

/* @target 0x883534e0 0xa0 mpeg4_vme_clear_coeff_buf_used */
void mpeg4_vme_clear_coeff_buf_used(u32 ctx)
{
    u32 addr = *(u32 *)(ctx + 0x1c);
    s32 rem = *(s32 *)(ctx + 0x564) + 1;
    s32 chunk = rem < 0x155 ? rem : 0x155;

    vme_cmd_21(0, 1);
    jpeg_csc_helper_209b4();
    do {
        rem -= chunk;
        vme_dma_2d_c(addr, 0, (u32)(chunk * 0xc0), 1, 0, 0, 0, (u32)(chunk * 0xc0));
        addr += (u32)(chunk * 0x300);
        jpeg_csc_helper_209b4();
        if (rem < chunk) { chunk = rem; }
    } while (rem != 0);
}

/* @target 0x88353580 0x1e8 mpeg4_vme_step_intra */
u32 mpeg4_vme_step_intra(u32 ctx)
{
    u32 ret = 1;
    u32 next_state = 2;
    s32 st = *(s32 *)(ctx + 0x600);

    if (st == 2) {
        VME_CTRL_REG &= 0xffff7fffU;
        mpeg4_vme_build_intra_in_desc(
            *(u32 *)(ctx + 0x614) + *(u32 *)(ctx + 0x574) * 8,
            *(u32 *)(ctx + 0x618) + *(u32 *)(ctx + 0x578) * 8,
            *(u32 *)(ctx + 0x588), *(u32 *)(ctx + 0x58c),
            *(u32 *)(ctx + 0x63c));
        mpeg4_vme_kick_dma_in(0x3c, *(u32 *)(ctx + 0x63c));
        *(u32 *)(ctx + 0x600) = 4;
        return 1;
    } else if (st == 4) {
        VME_CTRL_REG = (VME_CTRL_REG & 0xffff7fffU) | 0x8000U;
        vme_kick_mode_a(ctx + 0x69c, 8);
        next_state = 8;
    } else if (st == 8) {
        VME_CTRL_REG &= 0xffff7fffU;
        mpeg4_vme_build_intra_out_desc(
            *(u32 *)(ctx + 0x614) + *(u32 *)(ctx + 0x574) * 8,
            *(u32 *)(ctx + 0x618) + *(u32 *)(ctx + 0x578) * 8,
            *(u32 *)(ctx + 0x588), *(u32 *)(ctx + 0x58c),
            *(u32 *)(ctx + 0x638));
        if (*(s32 *)(ctx + 0x588) != 0) {
            mpeg4_vme_kick_intra_out(*(u32 *)(ctx + 0x588), *(u32 *)(ctx + 0x59c), *(u32 *)(ctx + 0x638));
        }
        if (*(s32 *)(ctx + 0x58c) != 0) {
            jpeg_csc_helper_209b4();
            mpeg4_vme_kick_intra_out(*(u32 *)(ctx + 0x58c), *(u32 *)(ctx + 0x5a0),
                *(u32 *)(ctx + 0x638) + *(u32 *)(ctx + 0x588) * 0xc);
        }
        jpeg_csc_helper_209b4();
        next_state = 0x10;
    } else if (st == 0x10) {
        VME_CTRL_REG &= 0xffff7fffU;
        ret = 0;
        mpeg4_vme_clear_coeff_out(0x3c, *(u32 *)(ctx + 0x63c));
        next_state = 2;
    }
    *(u32 *)(ctx + 0x600) = next_state;
    return ret;
}

/* @target 0x88353768 0x198 mpeg4_vme_run_intra_sync */
void mpeg4_vme_run_intra_sync(u32 ctx)
{
    u32 n_luma = *(u32 *)(ctx + 0x588);
    u32 n_chroma = *(u32 *)(ctx + 0x58c);

    mpeg4_vme_build_intra_in_desc(
        *(u32 *)(ctx + 0x614) + *(u32 *)(ctx + 0x574) * 8,
        *(u32 *)(ctx + 0x618) + *(u32 *)(ctx + 0x578) * 8,
        n_luma, n_chroma, *(u32 *)(ctx + 0x63c));
    mpeg4_vme_kick_dma_in(n_luma + n_chroma, *(u32 *)(ctx + 0x63c));
    mpeg4_vme_patch_intra_ucode(n_luma + n_chroma, ctx + 0x704);
    jpeg_csc_helper_209b4();
    VME_CTRL_REG |= 0x8000U;
    vme_kick_mode_a(ctx + 0x704, 8);
    mpeg4_vme_build_intra_out_desc(
        *(u32 *)(ctx + 0x614) + *(u32 *)(ctx + 0x574) * 8,
        *(u32 *)(ctx + 0x618) + *(u32 *)(ctx + 0x578) * 8,
        n_luma, n_chroma, *(u32 *)(ctx + 0x638));
    jpeg_csc_helper_209d0();
    VME_CTRL_REG &= 0xffff7fffU;
    if (n_luma != 0) {
        mpeg4_vme_kick_intra_out(n_luma, *(u32 *)(ctx + 0x59c), *(u32 *)(ctx + 0x638));
        jpeg_csc_helper_209b4();
        VME_CTRL_REG &= 0xffff7fffU;
    }
    if (n_chroma != 0) {
        mpeg4_vme_kick_intra_out(n_chroma, *(u32 *)(ctx + 0x5a0),
            *(u32 *)(ctx + 0x638) + n_luma * 0xc);
        jpeg_csc_helper_209b4();
        VME_CTRL_REG &= 0xffff7fffU;
    }
    mpeg4_vme_clear_coeff_out(n_luma + n_chroma, *(u32 *)(ctx + 0x63c));
    jpeg_csc_helper_209b4();
    VME_CTRL_REG &= 0xffff7fffU;
}

/* @target 0x88353900 0x1a8 mpeg4_vme_step_inter16 */
u32 mpeg4_vme_step_inter16(u32 ctx)
{
    u32 ret = 1;
    u32 next_state = 1;

    switch (*(u32 *)(ctx + 0x604)) {
    case 1:
        VME_CTRL_REG &= 0xffff7fffU;
        mpeg4_vme_build_inter16_pred_in(*(u32 *)(ctx + 0x590), *(u32 *)(ctx + 0x59c),
            *(u32 *)(ctx + 0x634), *(u32 *)(ctx + 0x628) + *(u32 *)(ctx + 0x57c) * 8);
        mpeg4_vme_kick_inter16_pred_in(*(u32 *)(ctx + 0x590), *(u32 *)(ctx + 0x59c), *(u32 *)(ctx + 0x634));
        next_state = 2;
        break;
    case 2:
        VME_CTRL_REG &= 0xffff7fffU;
        mpeg4_vme_build_inter16_coeff_in(*(u32 *)(ctx + 0x628) + *(u32 *)(ctx + 0x57c) * 8,
            *(u32 *)(ctx + 0x590), *(u32 *)(ctx + 0x63c));
        mpeg4_vme_kick_inter16_coeff_in(*(u32 *)(ctx + 0x590), *(u32 *)(ctx + 0x63c));
        next_state = 4;
        break;
    case 4:
        VME_CTRL_REG = (VME_CTRL_REG & 0xffff7fffU) | 0x8000U;
        vme_kick_mode_a(ctx + 0x6bc, 9);
        next_state = 8;
        break;
    case 8:
        VME_CTRL_REG &= 0xffff7fffU;
        mpeg4_vme_build_inter16_out_desc(*(u32 *)(ctx + 0x590), *(u32 *)(ctx + 0x634));
        mpeg4_vme_kick_inter16_out(*(u32 *)(ctx + 0x590), *(u32 *)(ctx + 0x59c), *(u32 *)(ctx + 0x634));
        jpeg_csc_helper_209b4();
        next_state = 0x10;
        break;
    case 0x10:
        VME_CTRL_REG &= 0xffff7fffU;
        ret = 0;
        mpeg4_vme_clear_inter16_coeff(*(u32 *)(ctx + 0x590), *(u32 *)(ctx + 0x63c), *(u32 *)(ctx + 0x640));
        next_state = 1;
        break;
    default:
        break;
    }
    *(u32 *)(ctx + 0x604) = next_state;
    return ret;
}
