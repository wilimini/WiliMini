#include "me_types.h"

extern void me_bus_clk_enable(void);
extern void me_bus_clk_disable(void);
extern void me_vme_bus_enable(void);
extern void me_vme_bus_disable(void);
extern void vme_kick_mode_a(u32 desc_addr, u32 count);
extern void jpeg_csc_helper_209b4(void);
extern void jpeg_csc_helper_209d0(void);

extern void mpeg4_vme_build_inter16_pred_in(s32 count, s32 stride, u32 *desc, const u32 *list);
extern void mpeg4_vme_kick_inter16_pred_in(u32 count, u32 stride, u32 desc);
extern void mpeg4_vme_build_inter16_coeff_in(u32 list, u32 count, u32 *desc);
extern void mpeg4_vme_kick_inter16_coeff_in(u32 count, u32 desc);
extern void mpeg4_vme_patch_inter16_ucode(s32 count, u32 *ptrs);
extern void mpeg4_vme_build_inter16_out_desc(s32 count, u32 desc);
extern void mpeg4_vme_kick_inter16_out(u32 count, u32 stride, u32 desc);
extern void mpeg4_vme_clear_inter16_coeff(u32 count, const u32 *in_desc, u32 *clear_desc);

extern void mpeg4_vme_build_inter8_pred_in(s32 count0, s32 count1, s32 stride0, s32 stride1, u32 *desc, const u32 *list0, const u32 *list1);
extern void mpeg4_vme_kick_inter8_pred_in(s32 count, u32 stride, u32 desc);
extern void mpeg4_vme_build_inter8_coeff_in(u32 list0, u32 list1, u32 count0, u32 count1, u32 *desc);
extern void mpeg4_vme_kick_dma_in(u32 count, u32 desc);
extern void mpeg4_vme_patch_inter8_ucode(s32 count, u32 *ptrs);
extern void mpeg4_vme_build_inter8_out_desc(u32 count0, u32 count1, u32 desc);
extern void mpeg4_vme_kick_inter8_out(s32 count, u32 stride, u32 desc);
extern void mpeg4_vme_clear_coeff_out(u32 count, u32 *desc);

extern void mpeg4_idct_put_luma_block(u32 fb, u32 coeff, u32 dst, u32 mask);
extern void mpeg4_idct_put_chroma_block(u32 fb, u32 coeff, u32 dst, u32 mask);
extern void mpeg4_idct_add_luma_mb(u32 fb, u32 coeff, s32 x, s32 y, u32 mask_ptr);
extern void mpeg4_idct_add_block(u32 fb, u32 coeff, u32 mask, u32 dst, u32 stride);
extern void mpeg4_copy_mb_from_ref(u32 cur_fb, u32 ref_fb, s32 x, s32 y);
extern void mpeg4_pad_frame_edges(u32 fb);

extern void mpeg4_mc_set_zero_mv(u32 mc, u32 mb_x, u32 mb_y);
extern void mpeg4_mc_set_framebufs(u32 mc, u32 cur, u32 ref0, u32 ref1);
extern void mpeg4_mc_reset_frame(u32 mc);
extern void mpeg4_mc_reset_row(u32 mc);
extern void mpeg4_acdc_reset_block_pred(u32 acdc, u32 mb_x);
extern void mpeg4_acdc_reset_frame(u32 acdc);
extern void mpeg4_acdc_reset_row(u32 acdc);
extern void mpeg4_acdc_set_rvlc(u32 acdc, u32 rvlc);

extern void mpeg4_bs_init(u32 bs, u32 start, s32 bit_off, u32 end);
extern void mpeg4_bs_get_pos(u32 bs, u32 *byte_pos, u32 *bit_pos);
extern u32  mpeg4_bs_byte_align(u32 bs);
extern s32  mpeg4_bs_check_next_resync(u32 bs, u32 marker_bits);
extern u32  mpeg4_bs_find_next_start_code(u32 bs);
extern void mpeg4_bs_skip_bits(u32 bs, u32 n);
extern void mpeg4_bs_refill(u32 bs, s32 need);

extern void mpeg4_calc_time_inc_bits(u32 ctx);
extern u32  mpeg4_alloc_frame_buffers(u32 *ctx, s32 w, s32 h);
extern u32  mpeg4_alloc_dp_mb_buf(u32 *ctx);
extern void mpeg4_free_dp_mb_buf(u32 *ctx);
extern void mpeg4_set_intra_dc_vlc_thr(u32 ctx);
extern void mpeg4_vop_decode_std(u32 ctx, u32 *bs);
extern void mpeg4_decode_video_packet(u32 ctx, u32 *bs);
extern void mpeg4_parse_video_packet_header(u32 ctx, u32 *bs);
extern void mpeg4_vme_clear_coeff_buf_all(u32 ctx);
extern void mpeg4_vme_clear_coeff_buf_used(u32 ctx);

#define VME_CTRL_REG (*(volatile u32 *)0x440ff004)

static void bs_skip_1(u32 bs)
{
    s32 rem = *(s32 *)(bs + 0x10) - 1;
    if (rem > 0) {
        *(u32 *)(bs + 4) = (*(u32 *)(bs + 4) << 1) | (*(u32 *)(bs + 8) >> ((u32)rem & 31));
        *(u32 *)(bs + 0x10) = (u32)rem;
    } else {
        mpeg4_bs_refill(bs, -rem);
    }
}

static void bs_skip_n(u32 bs, u32 n)
{
    s32 rem = *(s32 *)(bs + 0x10) - (s32)n;
    if (rem > 0) {
        *(u32 *)(bs + 4) = (*(u32 *)(bs + 4) << (n & 31)) | (*(u32 *)(bs + 8) >> ((u32)rem & 31));
        *(u32 *)(bs + 0x10) = (u32)rem;
    } else {
        mpeg4_bs_refill(bs, -rem);
    }
}

/* Forward declarations */
void mpeg4_queue_inter8_luma(u32 ctx, s32 x, s32 y, s32 blk);
void mpeg4_queue_inter8_chroma(u32 ctx, s32 x, s32 y, u32 blk);
void mpeg4_validate_frame_params(u32 ctx, s32 *io);
void mpeg4_clear_frame_output_info(u32 ctx, u32 io);
void mpeg4_bind_bitstream(u32 ctx, u32 *io);
void mpeg4_update_consumed_bytes(u32 ctx, u32 *io);
u32  mpeg4_seek_start_code(u32 ctx, u32 bs, s32 mode);
u32  mpeg4_fill_output_frame_info(u32 ctx, u32 io);
void mpeg4_parse_vo_start_code(u32 ctx, u32 bs);
void mpeg4_parse_vol_header(u32 ctx, u32 bs, s32 alloc_flag);
void mpeg4_parse_complexity_est_header(u32 ctx, u32 bs);
void mpeg4_parse_gov_header(u32 ctx, u32 bs);
void mpeg4_parse_vop_header(u32 ctx, u32 bs);
void mpeg4_parse_vop_end_code(u32 ctx, u32 bs);
void mpeg4_decode_vop(u32 ctx, u32 bs);
void mpeg4_parse_vop_complexity_est(u32 ctx, u32 bs);
s32  mpeg4_arena_set_ptr(u32 *arena, u32 ptr);
u32  mpeg4_arena_alloc_core(u32 *arena, s32 size);
void mpeg4_arena_free_noop(u32 a0, u32 a1);

/* @target 0x88353aa8 0x13c mpeg4_vme_run_inter16_sync */
void mpeg4_vme_run_inter16_sync(u32 ctx)
{
    u32 cnt = *(u32 *)(ctx + 0x590);
    u32 list = *(u32 *)(ctx + 0x628) + *(u32 *)(ctx + 0x57c) * 8;

    mpeg4_vme_build_inter16_pred_in((s32)cnt, *(s32 *)(ctx + 0x59c), *(u32 **)(ctx + 0x634), (const u32 *)list);
    mpeg4_vme_kick_inter16_pred_in(cnt, *(u32 *)(ctx + 0x59c), *(u32 *)(ctx + 0x634));
    mpeg4_vme_build_inter16_coeff_in(list, cnt, *(u32 **)(ctx + 0x63c));
    jpeg_csc_helper_209b4();
    VME_CTRL_REG &= 0xffff7fffU;
    mpeg4_vme_kick_inter16_coeff_in(cnt, *(u32 *)(ctx + 0x63c));
    mpeg4_vme_patch_inter16_ucode((s32)cnt, (u32 *)(ctx + 0x724));
    jpeg_csc_helper_209b4();
    vme_kick_mode_a(ctx + 0x724, 9);
    mpeg4_vme_build_inter16_out_desc((s32)cnt, *(u32 *)(ctx + 0x634));
    jpeg_csc_helper_209d0();
    VME_CTRL_REG &= 0xffff7fffU;
    mpeg4_vme_kick_inter16_out(cnt, *(u32 *)(ctx + 0x59c), *(u32 *)(ctx + 0x634));
    jpeg_csc_helper_209b4();
    VME_CTRL_REG &= 0xffff7fffU;
    mpeg4_vme_clear_inter16_coeff(cnt, *(const u32 **)(ctx + 0x63c), *(u32 **)(ctx + 0x640));
    jpeg_csc_helper_209b4();
    VME_CTRL_REG &= 0xffff7fffU;
}

/* @target 0x88353be4 0x1f8 mpeg4_vme_step_inter8 */
u32 mpeg4_vme_step_inter8(u32 ctx)
{
    u32 ret = 1;
    u32 next_state = 1;

    switch (*(u32 *)(ctx + 0x608)) {
    case 1:
        mpeg4_vme_build_inter8_pred_in(*(s32 *)(ctx + 0x598), *(s32 *)(ctx + 0x594),
            *(s32 *)(ctx + 0x5a0), *(s32 *)(ctx + 0x59c), *(u32 **)(ctx + 0x634),
            (const u32 *)(*(u32 *)(ctx + 0x630) + *(u32 *)(ctx + 0x584) * 8),
            (const u32 *)(*(u32 *)(ctx + 0x62c) + *(u32 *)(ctx + 0x580) * 8));
        if (*(s32 *)(ctx + 0x598) != 0) {
            mpeg4_vme_kick_inter8_pred_in(*(s32 *)(ctx + 0x598), *(u32 *)(ctx + 0x5a0), *(u32 *)(ctx + 0x634));
        }
        if (*(s32 *)(ctx + 0x594) != 0) {
            jpeg_csc_helper_209b4();
            mpeg4_vme_kick_inter8_pred_in(*(s32 *)(ctx + 0x594), *(u32 *)(ctx + 0x59c),
                *(u32 *)(ctx + 0x634) + *(u32 *)(ctx + 0x598) * 0x18);
        }
        next_state = 2;
        break;
    case 2:
        mpeg4_vme_build_inter8_coeff_in(
            *(u32 *)(ctx + 0x630) + *(u32 *)(ctx + 0x584) * 8,
            *(u32 *)(ctx + 0x62c) + *(u32 *)(ctx + 0x580) * 8,
            *(u32 *)(ctx + 0x598), *(u32 *)(ctx + 0x594), *(u32 **)(ctx + 0x63c));
        mpeg4_vme_kick_dma_in(0x3c, *(u32 *)(ctx + 0x63c));
        next_state = 4;
        break;
    case 4:
        VME_CTRL_REG |= 0x8000U;
        vme_kick_mode_a(ctx + 0x6e0, 9);
        next_state = 8;
        break;
    case 8:
        mpeg4_vme_build_inter8_out_desc(*(u32 *)(ctx + 0x598), *(u32 *)(ctx + 0x594), *(u32 *)(ctx + 0x634));
        if (*(s32 *)(ctx + 0x598) != 0) {
            mpeg4_vme_kick_inter8_out(*(s32 *)(ctx + 0x598), *(u32 *)(ctx + 0x5a0), *(u32 *)(ctx + 0x634));
        }
        if (*(s32 *)(ctx + 0x594) != 0) {
            jpeg_csc_helper_209b4();
            mpeg4_vme_kick_inter8_out(*(s32 *)(ctx + 0x594), *(u32 *)(ctx + 0x59c),
                *(u32 *)(ctx + 0x634) + *(u32 *)(ctx + 0x598) * 0x18);
        }
        jpeg_csc_helper_209b4();
        next_state = 0x10;
        break;
    case 0x10:
        ret = 0;
        mpeg4_vme_clear_coeff_out(0x3c, *(u32 **)(ctx + 0x63c));
        next_state = 1;
        break;
    default:
        break;
    }
    *(u32 *)(ctx + 0x608) = next_state;
    return ret;
}

/* @target 0x88353ddc 0x1d4 mpeg4_vme_run_inter8_sync */
void mpeg4_vme_run_inter8_sync(u32 ctx)
{
    s32 n_c = *(s32 *)(ctx + 0x598);
    s32 n_l = *(s32 *)(ctx + 0x594);

    mpeg4_vme_build_inter8_pred_in(n_c, n_l, *(s32 *)(ctx + 0x5a0), *(s32 *)(ctx + 0x59c),
        *(u32 **)(ctx + 0x634),
        (const u32 *)(*(u32 *)(ctx + 0x630) + *(u32 *)(ctx + 0x584) * 8),
        (const u32 *)(*(u32 *)(ctx + 0x62c) + *(u32 *)(ctx + 0x580) * 8));
    if (n_c != 0) {
        mpeg4_vme_kick_inter8_pred_in(n_c, *(u32 *)(ctx + 0x5a0), *(u32 *)(ctx + 0x634));
        jpeg_csc_helper_209b4();
    }
    if (n_l != 0) {
        mpeg4_vme_kick_inter8_pred_in(n_l, *(u32 *)(ctx + 0x59c),
            *(u32 *)(ctx + 0x634) + (u32)n_c * 0x18);
        jpeg_csc_helper_209b4();
    }
    mpeg4_vme_build_inter8_coeff_in(
        *(u32 *)(ctx + 0x630) + *(u32 *)(ctx + 0x584) * 8,
        *(u32 *)(ctx + 0x62c) + *(u32 *)(ctx + 0x580) * 8,
        (u32)n_c, (u32)n_l, *(u32 **)(ctx + 0x63c));
    mpeg4_vme_kick_dma_in((u32)(n_c + n_l), *(u32 *)(ctx + 0x63c));
    mpeg4_vme_patch_inter8_ucode(n_c + n_l, (u32 *)(ctx + 0x748));
    jpeg_csc_helper_209b4();
    VME_CTRL_REG |= 0x8000U;
    vme_kick_mode_a(ctx + 0x748, 9);
    mpeg4_vme_build_inter8_out_desc((u32)n_c, (u32)n_l, *(u32 *)(ctx + 0x634));
    jpeg_csc_helper_209d0();
    if (n_c != 0) {
        mpeg4_vme_kick_inter8_out(n_c, *(u32 *)(ctx + 0x5a0), *(u32 *)(ctx + 0x634));
        jpeg_csc_helper_209b4();
    }
    if (n_l != 0) {
        mpeg4_vme_kick_inter8_out(n_l, *(u32 *)(ctx + 0x59c),
            *(u32 *)(ctx + 0x634) + (u32)n_c * 0x18);
        jpeg_csc_helper_209b4();
    }
    mpeg4_vme_clear_coeff_out((u32)(n_c + n_l), *(u32 **)(ctx + 0x63c));
    jpeg_csc_helper_209b4();
}

/* @target 0x88353fb0 0x4e8 mpeg4_queue_intra_mb_blocks */
void mpeg4_queue_intra_mb_blocks(u32 ctx, s32 mb_x, s32 mb_y)
{
    s32 cx = mb_x * 8, cy = mb_y * 8;
    s32 lx = mb_x * 16, ly = mb_y * 16;
    u32 base_l = *(u32 *)(ctx + 0x614);
    u32 base_c = *(u32 *)(ctx + 0x618);
    u32 *pl = (u32 *)(base_l + *(u32 *)(ctx + 0x60c) * 8);
    u32 *pc = (u32 *)(base_c + *(u32 *)(ctx + 0x610) * 8);
    u32 fb = *(u32 *)(ctx + 0x3f8);
    u32 coeff_base = *(u32 *)(ctx + 0x1c) + *(u32 *)(ctx + 0x564) * 0x300;
    s32 b;
    static const s32 lx_off[4] = { 0, 8, 0, 8 };
    static const s32 ly_off[4] = { 0, 0, 8, 8 };

    *(u32 **)(ctx + 0x614) = pl;
    *(u32 **)(ctx + 0x618) = pc;

    for (b = 0; b < 4; b++) {
        u32 mask = *(u32 *)(ctx + 0x20 + b * 4);
        u32 dst = *(u32 *)(fb + 8) + (u32)((ly + ly_off[b]) * *(s32 *)(fb + 0x34) + lx + lx_off[b]);
        u32 src = coeff_base + (u32)b * 0x80;
        if (mask == 1 || (mask & 0xfffffff0U) == 0) {
            mpeg4_idct_put_luma_block(fb, src, dst, mask);
        } else {
            pl = *(u32 **)(ctx + 0x614);
            pl[0] = dst;
            pl[1] = src;
            *(s32 *)(ctx + 0x60c) += 1;
            *(u32 **)(ctx + 0x614) = pl + 2;
        }
    }
    for (b = 4; b < 6; b++) {
        u32 mask = *(u32 *)(ctx + 0x20 + b * 4);
        u32 plane = *(u32 *)(fb + (b == 4 ? 0xc : 0x10));
        u32 dst = plane + (u32)(cy * *(s32 *)(fb + 0x3c) + cx);
        u32 src = coeff_base + (u32)b * 0x80;
        if (mask == 1 || (mask & 0xfffffff0U) == 0) {
            mpeg4_idct_put_chroma_block(fb, src, dst, mask);
        } else {
            pc = *(u32 **)(ctx + 0x618);
            pc[0] = dst;
            pc[1] = src;
            *(s32 *)(ctx + 0x610) += 1;
            *(u32 **)(ctx + 0x618) = pc + 2;
        }
    }
    *(u32 *)(ctx + 0x614) = base_l;
    *(u32 *)(ctx + 0x618) = base_c;
}

/* @target 0x88354498 0x220 mpeg4_queue_inter_mb_blocks */
void mpeg4_queue_inter_mb_blocks(u32 ctx, s32 mb_x, s32 mb_y)
{
    s32 lx = mb_x * 16, ly = mb_y * 16;
    u32 cbp = *(u32 *)(ctx + 0x5e4);

    if ((cbp >> 8) == 0xf) {
        u32 m0 = *(u32 *)(ctx + 0x20), m1 = *(u32 *)(ctx + 0x24);
        u32 m2 = *(u32 *)(ctx + 0x28), m3 = *(u32 *)(ctx + 0x2c);
        if ((m0 == 1 || (m0 & 0xfffffff0U) == 0) &&
            (m1 == 1 || (m1 & 0xfffffff0U) == 0) &&
            (m2 == 1 || (m2 & 0xfffffff0U) == 0) &&
            (m3 == 1 || (m3 & 0xfffffff0U) == 0)) {
            mpeg4_idct_add_luma_mb(*(u32 *)(ctx + 0x3f8),
                *(u32 *)(ctx + 0x1c) + *(u32 *)(ctx + 0x564) * 0x300,
                lx, ly, ctx + 0x20);
        } else {
            u32 fb = *(u32 *)(ctx + 0x3f8);
            s32 idx = *(s32 *)(ctx + 0x61c);
            u32 *entry = (u32 *)(*(u32 *)(ctx + 0x628) + idx * 8);
            entry[0] = *(u32 *)(fb + 8) + (u32)(ly * *(s32 *)(fb + 0x34) + lx);
            entry[1] = *(u32 *)(ctx + 0x1c) + *(u32 *)(ctx + 0x564) * 0x300;
            *(s32 *)(ctx + 0x61c) = idx + 1;
        }
    } else {
        if ((cbp & 0x800) != 0) { mpeg4_queue_inter8_luma(ctx, lx,     ly,     0); }
        if ((cbp & 0x400) != 0) { mpeg4_queue_inter8_luma(ctx, lx + 8, ly,     1); }
        if ((cbp & 0x200) != 0) { mpeg4_queue_inter8_luma(ctx, lx,     ly + 8, 2); }
        if ((cbp & 0x100) != 0) { mpeg4_queue_inter8_luma(ctx, lx + 8, ly + 8, 3); }
    }
    if ((cbp & 0x80) != 0) { mpeg4_queue_inter8_chroma(ctx, mb_x << 3, mb_y << 3, 4); }
    if ((cbp & 0x40) != 0) { mpeg4_queue_inter8_chroma(ctx, mb_x << 3, mb_y << 3, 5); }
}

/* @target 0x883546b8 0xf0 mpeg4_queue_inter8_luma */
void mpeg4_queue_inter8_luma(u32 ctx, s32 x, s32 y, s32 blk)
{
    u32 mask = *(u32 *)(ctx + 0x20 + blk * 4);
    u32 fb = *(u32 *)(ctx + 0x3f8);
    u32 dst = *(u32 *)(fb + 8) + (u32)(y * *(s32 *)(fb + 0x34) + x);
    u32 src = *(u32 *)(ctx + 0x1c) + (*(u32 *)(ctx + 0x564) * 6 + (u32)blk) * 0x80;

    if (mask != 1 && (mask & 0xfffffff0U) != 0) {
        s32 idx = *(s32 *)(ctx + 0x620);
        u32 *entry = (u32 *)(*(u32 *)(ctx + 0x62c) + idx * 8);
        entry[0] = dst;
        entry[1] = src;
        *(s32 *)(ctx + 0x620) = idx + 1;
        return;
    }
    mpeg4_idct_add_block(fb, src, mask, dst, *(u32 *)(ctx + 0x59c));
}

/* @target 0x883547a8 0xe8 mpeg4_queue_inter8_chroma */
void mpeg4_queue_inter8_chroma(u32 ctx, s32 x, s32 y, u32 blk)
{
    u32 mask = *(u32 *)(ctx + 0x20 + blk * 4);
    u32 fb = *(u32 *)(ctx + 0x3f8);
    u32 plane = *(u32 *)(fb + ((blk & 1) == 0 ? 0xc : 0x10));
    u32 dst = plane + (u32)(y * *(s32 *)(fb + 0x3c) + x);
    u32 src = *(u32 *)(ctx + 0x1c) + (*(u32 *)(ctx + 0x564) * 6 + blk) * 0x80;

    if (mask != 1 && (mask & 0xfffffff0U) != 0) {
        s32 idx = *(s32 *)(ctx + 0x624);
        u32 *entry = (u32 *)(*(u32 *)(ctx + 0x630) + idx * 8);
        entry[0] = dst;
        entry[1] = src;
        *(s32 *)(ctx + 0x624) = idx + 1;
        return;
    }
    mpeg4_idct_add_block(fb, src, mask, dst, *(u32 *)(ctx + 0x5a0));
}

/* @target 0x88354890 0x9c mpeg4_copy_skipped_mb */
void mpeg4_copy_skipped_mb(u32 ctx, s32 mb_idx)
{
    u32 mx = *(u32 *)(*(u32 *)(ctx + 0x3e4) + mb_idx * 4);
    u32 my = *(u32 *)(*(u32 *)(ctx + 0x3e8) + mb_idx * 4);

    if (*(s32 *)(ctx + 0x5e8) != 0) {
        mpeg4_mc_set_zero_mv(*(u32 *)(ctx + 0x400), mx, my);
    }
    mpeg4_acdc_reset_block_pred(*(u32 *)(ctx + 0x3fc), mx);
    mpeg4_copy_mb_from_ref(*(u32 *)(ctx + 0x3f8), *(u32 *)(ctx + 0x3f0), (s32)(mx << 4), (s32)(my << 4));
}

/* @target 0x8835492c 0xe8 mpeg4_validate_frame_params */
void mpeg4_validate_frame_params(u32 ctx, s32 *io)
{
    u32 mode = (u32)io[2];
    s32 bad = 0;

    if (io[0] == 0 || io[1] == 0) {
        bad = 1;
    } else if (mode > 1 && mode != 3 && mode != 7 && mode != 0x10001U) {
        bad = 1;
    } else if ((u32)io[4] == 0x1000000U && io[3] == 0) {
        bad = 1;
    } else if (io[10] != 0 || (u32)(io[6] - 1) < 15U || (u32)(io[7] - 1) < 15U) {
        bad = 1;
    }
    if (bad) {
        *(u32 *)(ctx + 0x408) |= 0x200000U;
    }
    if (((u32)io[4] & 0xfeffffffU) != 0) {
        *(u32 *)(ctx + 0x408) |= 0x400000U;
    }
}

/* @target 0x88354a14 0x50 mpeg4_clear_frame_output_info */
void mpeg4_clear_frame_output_info(u32 ctx, u32 io)
{
    u32 off;
    (void)ctx;
    for (off = 0x2c; off <= 0x6c; off += 4) {
        *(u32 *)(io + off) = 0;
    }
    *(u32 *)(io + 0x74) = 0;
    *(u32 *)(io + 0x78) = 0;
}

/* @target 0x88354a64 0x2c mpeg4_bind_bitstream */
void mpeg4_bind_bitstream(u32 ctx, u32 *io)
{
    mpeg4_bs_init(*(u32 *)(ctx + 0x3dc), io[0], 0, io[0] + io[1]);
}

/* @target 0x88354a90 0x58 mpeg4_update_consumed_bytes */
void mpeg4_update_consumed_bytes(u32 ctx, u32 *io)
{
    u32 byte_pos = 0;
    u32 bit_pos = 0;

    mpeg4_bs_byte_align(*(u32 *)(ctx + 0x3dc));
    mpeg4_bs_get_pos(*(u32 *)(ctx + 0x3dc), &byte_pos, &bit_pos);
    io[0xb] = byte_pos - io[0];
}

/* @target 0x88354ae8 0x2e8 mpeg4_frame_decode_entry */
u32 mpeg4_frame_decode_entry(u32 ctx, u32 io)
{
    u32 err, sub, bs, sc;
    u32 *fb_ptr;
    s32 i;

    mpeg4_clear_frame_output_info(ctx, io);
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
    if (err != 0) {
        return err;
    }
    mpeg4_validate_frame_params(ctx, (s32 *)io);
    if (*(u32 *)(ctx + 0x408) != 0) {
        return *(u32 *)(ctx + 0x408);
    }
    mpeg4_bind_bitstream(ctx, (u32 *)io);
    if (*(u32 *)(ctx + 0x408) != 0) {
        return *(u32 *)(ctx + 0x40c) | *(u32 *)(ctx + 0x408);
    }
    bs = *(u32 *)(ctx + 0x3dc);
    if ((*(u32 *)(bs + 4) >> 10) == 0x20) {
        *(u32 *)(ctx + 0x408) = 2;
    }
    *(u32 *)(ctx + 0x404) = io;
    sc = mpeg4_seek_start_code(ctx, bs, *(s32 *)(ctx + 0x410) != 0 ? 7 : 1);
    if (sc - 0x100U < 0x20U) {
        mpeg4_parse_vo_start_code(ctx, bs);
        sc = mpeg4_bs_find_next_start_code(bs);
    }
    if (sc - 0x120U < 0x10U) {
        mpeg4_parse_vol_header(ctx, bs, 1);
        *(u32 *)(io + 0x30) = *(u32 *)(ctx + 0x49c);
        *(u32 *)(io + 0x34) = *(u32 *)(ctx + 0x4a0);
    }
    sc = mpeg4_seek_start_code(ctx, bs, 6);
    if (sc == 0x1b3U) {
        mpeg4_parse_gov_header(ctx, bs);
    }
    sc = mpeg4_seek_start_code(ctx, bs, 4);
    if (sc == 0x1b6U) {
        mpeg4_decode_vop(ctx, bs);
        *(s32 *)(io + 0x3c) = *(s32 *)(ctx + 0x4f8) + 1;
        *(u32 *)(io + 0x48) = *(u32 *)(ctx + 0x4e4);
        *(u32 *)(io + 0x4c) = *(u32 *)(ctx + 0x4fc);
        *(u32 *)(io + 0x50) = *(u32 *)(ctx + 0x490);
        *(u32 *)(io + 0x6c) = 0;
        *(u32 *)(io + 0x70) = 0;
        mpeg4_fill_output_frame_info(ctx, io);
    } else if (sc == 0x1b7U) {
        mpeg4_parse_vop_end_code(ctx, bs);
        *(u32 *)(io + 0x50) = 0x7fffffffU;
        *(u32 *)(io + 0x3c) = 0;
        *(u32 *)(io + 0x48) = 0x7fffffffU;
        *(u32 *)(io + 0x4c) = 0x7fffffffU;
        *(u32 *)(io + 0x6c) = 0;
        *(u32 *)(io + 0x70) = 0;
        mpeg4_fill_output_frame_info(ctx, io);
    } else {
        *(u32 *)(ctx + 0x408) |= 0x200;
    }
    *(u32 *)(io + 0x30) = *(u32 *)(ctx + 0x508);
    *(u32 *)(io + 0x34) = *(u32 *)(ctx + 0x50c);
    if (mpeg4_bs_find_next_start_code(bs) == 0x1b1U) {
        mpeg4_bs_skip_bits(bs, 32);
    }
    mpeg4_update_consumed_bytes(ctx, (u32 *)io);
    return *(u32 *)(ctx + 0x40c) | *(u32 *)(ctx + 0x408);
}

/* @target 0x88354dd0 0x204 mpeg4_parse_vol_only */
u32 mpeg4_parse_vol_only(u32 ctx, u32 *io)
{
    u32 err, sub, bs, sc;
    u32 *fb_ptr;
    s32 i;

    mpeg4_clear_frame_output_info(ctx, (u32)io);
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
    if (err != 0) {
        return err;
    }
    if (io[0] == 0 || io[1] == 0) {
        *(u32 *)(ctx + 0x408) = 0x200000U;
        return 0x200000U;
    }
    mpeg4_bind_bitstream(ctx, io);
    if (*(u32 *)(ctx + 0x408) != 0) {
        return *(u32 *)(ctx + 0x40c) | *(u32 *)(ctx + 0x408);
    }
    bs = *(u32 *)(ctx + 0x3dc);
    if ((*(u32 *)(bs + 4) >> 10) == 0x20) {
        io[0x1b] = 1;
        *(u32 *)(ctx + 0x408) |= 2;
        return *(u32 *)(ctx + 0x40c) | *(u32 *)(ctx + 0x408);
    }
    sc = mpeg4_seek_start_code(ctx, bs, 1);
    if (sc - 0x100U < 0x20U) {
        mpeg4_parse_vo_start_code(ctx, bs);
        sc = mpeg4_bs_find_next_start_code(bs);
    }
    if (sc - 0x120U < 0x10U) {
        mpeg4_parse_vol_header(ctx, bs, 0);
        mpeg4_bs_find_next_start_code(bs);
        io[0xe] = (*(s32 *)(ctx + 0x408) == 0) ? 0x14000U : 0U;
        io[0x1b] = 0;
    } else {
        *(u32 *)(ctx + 0x408) |= 0x200;
    }
    io[0xc] = *(u32 *)(ctx + 0x49c);
    io[0xd] = *(u32 *)(ctx + 0x4a0);
    mpeg4_update_consumed_bytes(ctx, io);
    return *(u32 *)(ctx + 0x40c) | *(u32 *)(ctx + 0x408);
}

/* @target 0x883551cc 0x134 mpeg4_seek_start_code */
u32 mpeg4_seek_start_code(u32 ctx, u32 bs, s32 mode)
{
    u32 sc;
    (void)ctx;

    for (;;) {
        sc = mpeg4_bs_find_next_start_code(bs);
        if (mode == 4) {
            if (sc - 0x1b6U < 2U) { return sc; }
        } else if (mode == 1) {
            if (sc - 0x100U < 0x30U || sc == 0x1b7U) { return sc; }
        } else if (mode == 6) {
            if (sc == 0x1b3U || sc == 0x1b6U || sc == 0x1b7U) { return sc; }
        } else if (mode == 7) {
            if (sc - 0x100U < 0x30U || sc == 0x1b3U || sc == 0x1b6U || sc == 0x1b7U) { return sc; }
        }
        mpeg4_bs_skip_bits(bs, 32);
        if (*(u32 *)(bs + 0x14) <= (u32)(*(s32 *)(bs + 0xc) - ((*(s32 *)(bs + 0x10) + 7) >> 3))) {
            return mpeg4_bs_find_next_start_code(bs);
        }
    }
}

/* @target 0x88355300 0x80 mpeg4_check_frame_skip_policy */
s32 mpeg4_check_frame_skip_policy(u32 ctx)
{
    u32 policy = *(u32 *)(ctx + 0x5f4);
    s32 vop_type = *(s32 *)(ctx + 0x4f8);
    u32 mask_match;

    if (vop_type == 0) {
        if ((policy & 1) == 0) { return 1; }
        mask_match = 1;
    } else if (vop_type == 1) {
        if ((policy & 2) == 0) { return 1; }
        mask_match = 3;
    } else {
        return 1;
    }
    if ((policy & 7) == mask_match) {
        s32 cnt = *(s32 *)(ctx + 0x5f8);
        *(s32 *)(ctx + 0x5f8) = cnt + 1;
        if ((s32)(policy >> 16) < cnt + 1) {
            *(u32 *)(ctx + 0x5f8) = 0;
        }
        return cnt != 0;
    }
    return 0;
}

/* @target 0x88355380 0x14c mpeg4_parse_mcbpc */
void mpeg4_parse_mcbpc(u32 ctx, u32 bs)
{
    u32 bits = *(u32 *)(bs + 4);
    u32 top9 = bits >> 23;
    u32 entry, nbits;

    if (top9 == 1) {
        bs_skip_n(bs, 9);
        *(u32 *)(ctx + 0x5e0) = 0;
        return;
    }
    if (*(s32 *)(ctx + 0x4f8) == 0) {
        entry = *(u32 *)(ctx + 0x148 + (bits >> 26) * 4);
    } else if (*(s32 *)(ctx + 0x4f8) == 1) {
        if (top9 < 0x20) {
            entry = *(u32 *)(ctx + 0x348 + top9 * 4);
        } else {
            entry = *(u32 *)(ctx + 0x248 + (bits >> 26) * 4);
        }
    } else {
        *(u32 *)(ctx + 0x408) |= 2;
        return;
    }
    nbits = entry & 0x3f;
    if (nbits == 0) {
        *(u32 *)(ctx + 0x408) |= 0x100;
        return;
    }
    *(u32 *)(ctx + 0x5e0) = entry >> 24;
    *(u32 *)(ctx + 0x5b0) = (entry >> 16) & 0xff;
    bs_skip_n(bs, nbits);
    *(u32 *)(ctx + 0x5e4) = (*(u32 *)(ctx + 0x5e4) & 0xffffff3fU) | (*(u32 *)(ctx + 0x5b0) << 6);
}

/* @target 0x883554cc 0xc4 mpeg4_parse_cbpy */
void mpeg4_parse_cbpy(u32 ctx, u32 bs)
{
    u32 entry = *(u32 *)(ctx + 0x48 + ((*(u8 *)(bs + 7)) & 0xfcU));
    u32 nbits = entry & 0x3f;
    u32 cbpy = entry >> 16;

    if ((*(u32 *)(ctx + 0x5e0) & 4) == 0) {
        cbpy ^= 0xf;
    }
    *(u32 *)(ctx + 0x5bc) = cbpy;
    if (nbits == 0) {
        *(u32 *)(ctx + 0x408) |= 0x100;
        return;
    }
    bs_skip_n(bs, nbits);
    *(u32 *)(ctx + 0x5e4) = (*(u32 *)(ctx + 0x5e4) & 0xfffff0ffU) | (cbpy << 8);
}

/* @target 0x88355590 0x9c mpeg4_fill_output_frame_info */
u32 mpeg4_fill_output_frame_info(u32 ctx, u32 io)
{
    u32 fb;

    if (io == 0 || (fb = *(u32 *)(ctx + 0x3f8)) == 0) {
        return 0x100000U;
    }
    if (*(s32 *)(fb + 0x4c) == 3) {
        *(u32 *)(io + 0x44) = 0;
        *(u32 *)(io + 0x40) = (*(s32 *)(ctx + 0x5fc) == 0) ? 1U : 0U;
        *(u32 *)(io + 0x54) = *(u32 *)(fb + 8);
        *(u32 *)(io + 0x60) = *(u32 *)(fb + 0x34);
        *(u32 *)(io + 0x58) = *(u32 *)(fb + 0xc);
        *(u32 *)(io + 0x64) = *(u32 *)(fb + 0x3c);
        *(u32 *)(io + 0x5c) = *(u32 *)(fb + 0x10);
        *(u32 *)(io + 0x68) = *(u32 *)(fb + 0x3c);
    } else {
        *(u32 *)(io + 0x40) = 0;
        *(u32 *)(io + 0x44) = 0;
        *(u32 *)(io + 0x54) = 0;
        *(u32 *)(io + 0x58) = 0;
        *(u32 *)(io + 0x5c) = 0;
        *(u32 *)(io + 0x60) = 0;
        *(u32 *)(io + 0x64) = 0;
        *(u32 *)(io + 0x68) = 0;
    }
    return 0;
}

/* @target 0x8835562c 0x44 mpeg4_parse_vo_start_code */
void mpeg4_parse_vo_start_code(u32 ctx, u32 bs)
{
    if (*(u32 *)(bs + 4) - 0x100U < 0x20U) {
        *(u32 *)(ctx + 0x450) = *(u32 *)(bs + 4);
        mpeg4_bs_skip_bits(bs, 32);
    }
}

/* @target 0x88355670 0x914 mpeg4_parse_vol_header */
void mpeg4_parse_vol_header(u32 ctx, u32 bs, s32 alloc_flag)
{
    u32 v, w, h;
    s32 bit;

    if (*(u32 *)(bs + 4) - 0x120U >= 0x10U) {
        *(u32 *)(ctx + 0x454) = 1;
        if (*(s32 *)(ctx + 0x408) == 0) { *(u32 *)(ctx + 0x410) = 1; }
        return;
    }
    *(u32 *)(ctx + 0x458) = *(u32 *)(bs + 4);
    *(u32 *)(ctx + 0x454) = 0;
    mpeg4_bs_skip_bits(bs, 32);

    v = *(u32 *)(bs + 4); mpeg4_bs_skip_bits(bs, 1); *(u32 *)(ctx + 0x45c) = v >> 31;
    v = *(u8 *)(bs + 7);  mpeg4_bs_skip_bits(bs, 8); *(u32 *)(ctx + 0x460) = v;
    bit = -((s32)*(u32 *)(bs + 4) >> 31); mpeg4_bs_skip_bits(bs, 1); *(s32 *)(ctx + 0x464) = bit;
    if (bit == 0) {
        *(u32 *)(ctx + 0x468) = *(u32 *)(ctx + 0x444);
        *(u32 *)(ctx + 0x46c) = *(u32 *)(ctx + 0x448);
    } else {
        v = *(u32 *)(bs + 4); mpeg4_bs_skip_bits(bs, 4); *(u32 *)(ctx + 0x468) = v >> 28;
        v = *(u32 *)(bs + 4); mpeg4_bs_skip_bits(bs, 3); *(u32 *)(ctx + 0x46c) = v >> 29;
    }
    v = *(u32 *)(bs + 4); mpeg4_bs_skip_bits(bs, 4); v >>= 28; *(u32 *)(ctx + 0x470) = v;
    if (v == 0xf) {
        v = *(u8 *)(bs + 7); mpeg4_bs_skip_bits(bs, 8); *(u32 *)(ctx + 0x474) = v;
        v = *(u8 *)(bs + 7); mpeg4_bs_skip_bits(bs, 8); *(u32 *)(ctx + 0x478) = v;
    }
    bit = -((s32)*(u32 *)(bs + 4) >> 31); mpeg4_bs_skip_bits(bs, 1); *(s32 *)(ctx + 0x47c) = bit;
    if (bit != 0) {
        v = *(u32 *)(bs + 4); mpeg4_bs_skip_bits(bs, 2); *(u32 *)(ctx + 0x480) = v >> 30;
        v = *(u32 *)(bs + 4); mpeg4_bs_skip_bits(bs, 1); *(u32 *)(ctx + 0x484) = v >> 31;
        bit = -((s32)*(u32 *)(bs + 4) >> 31); mpeg4_bs_skip_bits(bs, 1); *(s32 *)(ctx + 0x488) = bit;
        if (bit != 0) {
            mpeg4_bs_skip_bits(bs, 15);
            if ((s32)*(u32 *)(bs + 4) >= 0) { *(u32 *)(ctx + 0x408) |= 0x10; } bs_skip_1(bs);
            mpeg4_bs_skip_bits(bs, 15);
            if ((s32)*(u32 *)(bs + 4) >= 0) { *(u32 *)(ctx + 0x408) |= 0x10; } bs_skip_1(bs);
            mpeg4_bs_skip_bits(bs, 15);
            if ((s32)*(u32 *)(bs + 4) >= 0) { *(u32 *)(ctx + 0x408) |= 0x10; } bs_skip_1(bs);
            mpeg4_bs_skip_bits(bs, 3);
            mpeg4_bs_skip_bits(bs, 11);
            if ((s32)*(u32 *)(bs + 4) >= 0) { *(u32 *)(ctx + 0x408) |= 0x10; } bs_skip_1(bs);
            mpeg4_bs_skip_bits(bs, 15);
            if ((s32)*(u32 *)(bs + 4) >= 0) { *(u32 *)(ctx + 0x408) |= 0x10; } bs_skip_1(bs);
        }
    }
    v = *(u32 *)(bs + 4); mpeg4_bs_skip_bits(bs, 2); *(u32 *)(ctx + 0x48c) = v >> 30;
    if ((v >> 30) != 0) {
        *(u32 *)(ctx + 0x48c) = 0;
        *(u32 *)(ctx + 0x408) |= 2;
        return;
    }
    if ((s32)*(u32 *)(bs + 4) >= 0) { *(u32 *)(ctx + 0x408) |= 0x10; } bs_skip_1(bs);
    v = *(u16 *)(bs + 6); mpeg4_bs_skip_bits(bs, 16); *(u32 *)(ctx + 0x490) = v;
    mpeg4_calc_time_inc_bits(ctx);
    if ((s32)*(u32 *)(bs + 4) >= 0) { *(u32 *)(ctx + 0x408) |= 0x10; } bs_skip_1(bs);
    bit = -((s32)*(u32 *)(bs + 4) >> 31); mpeg4_bs_skip_bits(bs, 1); *(s32 *)(ctx + 0x494) = bit;
    if (bit == 0) {
        *(u32 *)(ctx + 0x498) = 0;
    } else {
        s32 nbits = *(s32 *)(ctx + 0x42c);
        v = *(u32 *)(bs + 4);
        mpeg4_bs_skip_bits(bs, (u32)nbits);
        *(u32 *)(ctx + 0x498) = v >> ((32U - (u32)nbits) & 31);
    }
    if (*(s32 *)(ctx + 0x48c) == 2) {
        v = *(u32 *)(bs + 4); mpeg4_bs_skip_bits(bs, 1); *(u32 *)(ctx + 0x4d0) = v >> 31;
        goto skip_user_data;
    }
    if (*(s32 *)(ctx + 0x48c) == 0) {
        if ((s32)*(u32 *)(bs + 4) >= 0) { *(u32 *)(ctx + 0x408) |= 0x10; } bs_skip_1(bs);
        w = *(u32 *)(bs + 4) >> 19; mpeg4_bs_skip_bits(bs, 13);
        if ((s32)*(u32 *)(bs + 4) >= 0) { *(u32 *)(ctx + 0x408) |= 0x10; } bs_skip_1(bs);
        h = *(u32 *)(bs + 4) >> 19; mpeg4_bs_skip_bits(bs, 13);
        if ((s32)*(u32 *)(bs + 4) >= 0) { *(u32 *)(ctx + 0x408) |= 0x10; } bs_skip_1(bs);
        if (*(u32 *)(ctx + 0x49c) == 0 && *(u32 *)(ctx + 0x4a0) == 0) {
            *(u32 *)(ctx + 0x49c) = w;
            *(u32 *)(ctx + 0x4a0) = h;
        } else if (*(u32 *)(ctx + 0x49c) != w || *(u32 *)(ctx + 0x4a0) != h) {
            *(u32 *)(ctx + 0x408) |= 2;
            return;
        }
        if (*(s32 *)(ctx + 0x49c) > 720 || *(s32 *)(ctx + 0x4a0) > 576) {
            *(u32 *)(ctx + 0x408) |= 2;
            return;
        }
        *(u32 *)(ctx + 0x508) = *(u32 *)(ctx + 0x49c);
        *(u32 *)(ctx + 0x50c) = *(u32 *)(ctx + 0x4a0);
        if (alloc_flag != 0) {
            mpeg4_alloc_frame_buffers((u32 *)ctx, (s32)w, (s32)h);
        }
    }
    v = *(u32 *)(bs + 4); mpeg4_bs_skip_bits(bs, 1); *(u32 *)(ctx + 0x4a4) = v >> 31;
    v = *(u32 *)(bs + 4); mpeg4_bs_skip_bits(bs, 1); *(u32 *)(ctx + 0x4ac) = v >> 31;
    if (*(s32 *)(ctx + 0x468) == 1) {
        v = *(u32 *)(bs + 4) >> 31; mpeg4_bs_skip_bits(bs, 1);
    } else {
        v = *(u32 *)(bs + 4) >> 30; mpeg4_bs_skip_bits(bs, 2);
    }
    *(u32 *)(ctx + 0x4b0) = v;
    if (v != 0) { *(u32 *)(ctx + 0x408) |= 2; return; }
    if (*(s32 *)(ctx + 0x468) != 1 && *(s32 *)(ctx + 0x48c) != 0) {
        mpeg4_bs_skip_bits(bs, 1);
        return;
    }
    bit = -((s32)*(u32 *)(bs + 4) >> 31); mpeg4_bs_skip_bits(bs, 1); *(s32 *)(ctx + 0x4b4) = bit;
    if (bit != 0) {
        v = *(u32 *)(bs + 4); mpeg4_bs_skip_bits(bs, 4); *(u32 *)(ctx + 0x4b8) = v >> 28;
        v = *(u32 *)(bs + 4); mpeg4_bs_skip_bits(bs, 4); *(u32 *)(ctx + 0x4bc) = v >> 28;
        *(u32 *)(ctx + 0x408) |= 2;
        return;
    }
    *(u32 *)(ctx + 0x4b8) = 5;
    *(u32 *)(ctx + 0x4bc) = 8;
    if (*(s32 *)(ctx + 0x48c) != 3) {
        bit = -((s32)*(u32 *)(bs + 4) >> 31); mpeg4_bs_skip_bits(bs, 1); *(s32 *)(ctx + 0x4c0) = bit;
        if (bit == 0) {
            if (*(s32 *)(ctx + 0x468) == 1) {
                *(u32 *)(ctx + 0x4c4) = 0;
            } else {
                v = *(u32 *)(bs + 4); mpeg4_bs_skip_bits(bs, 1); *(u32 *)(ctx + 0x4c4) = v >> 31;
            }
            bit = -((s32)*(u32 *)(bs + 4) >> 31); mpeg4_bs_skip_bits(bs, 1); *(s32 *)(ctx + 0x4c8) = bit;
            if (bit == 0) {
                mpeg4_parse_complexity_est_header(ctx, bs);
            }
            v = *(u32 *)(bs + 4); mpeg4_bs_skip_bits(bs, 1); *(u32 *)(ctx + 0x4d0) = v >> 31;
            bit = -((s32)*(u32 *)(bs + 4) >> 31); mpeg4_bs_skip_bits(bs, 1); *(s32 *)(ctx + 0x4d4) = bit;
            if (bit == 0) {
                mpeg4_free_dp_mb_buf((u32 *)ctx);
                *(u32 *)(ctx + 0x4d8) = 0;
            } else {
                mpeg4_alloc_dp_mb_buf((u32 *)ctx);
                v = *(u32 *)(bs + 4); mpeg4_bs_skip_bits(bs, 1); *(u32 *)(ctx + 0x4d8) = v >> 31;
            }
            mpeg4_acdc_set_rvlc(*(u32 *)(ctx + 0x3fc), *(u32 *)(ctx + 0x4d8));
            bit = -((s32)*(u32 *)(bs + 4) >> 31); mpeg4_bs_skip_bits(bs, 1); *(s32 *)(ctx + 0x4dc) = bit;
            if (bit == 0) {
                goto skip_user_data;
            }
        }
    }
    *(u32 *)(ctx + 0x408) |= 2;
    return;

skip_user_data:
    mpeg4_bs_find_next_start_code(bs);
    while (*(u32 *)(bs + 4) == 0x1b2U) {
        mpeg4_bs_skip_bits(bs, 32);
        mpeg4_bs_find_next_start_code(bs);
    }
    if (*(s32 *)(ctx + 0x408) == 0) {
        *(u32 *)(ctx + 0x410) = 1;
    }
}

/* @target 0x88355f84 0x528 mpeg4_parse_complexity_est_header */
void mpeg4_parse_complexity_est_header(u32 ctx, u32 bs)
{
    u32 method;
    s32 i;

    *(u32 *)(ctx + 0x5dc) = 0;
    method = *(u32 *)(bs + 4) >> 30;
    mpeg4_bs_skip_bits(bs, 2);
    *(u32 *)(ctx + 0x4cc) = method;
    if (method > 1) { return; }

    if ((s32)*(u32 *)(bs + 4) >= 0) {
        mpeg4_bs_skip_bits(bs, 1);
        for (i = 0; i < 6; i++) {
            if ((s32)*(u32 *)(bs + 4) < 0) { *(u32 *)(ctx + 0x5dc) |= (1U << i); }
            mpeg4_bs_skip_bits(bs, 1);
        }
    } else {
        mpeg4_bs_skip_bits(bs, 1);
    }
    if ((s32)*(u32 *)(bs + 4) >= 0) {
        mpeg4_bs_skip_bits(bs, 1);
        for (i = 6; i < 10; i++) {
            if ((s32)*(u32 *)(bs + 4) < 0) { *(u32 *)(ctx + 0x5dc) |= (1U << i); }
            mpeg4_bs_skip_bits(bs, 1);
        }
    } else {
        mpeg4_bs_skip_bits(bs, 1);
    }
    if ((s32)*(u32 *)(bs + 4) >= 0) { *(u32 *)(ctx + 0x408) |= 0x10; } bs_skip_1(bs);
    if ((s32)*(u32 *)(bs + 4) >= 0) {
        mpeg4_bs_skip_bits(bs, 1);
        for (i = 10; i < 14; i++) {
            if ((s32)*(u32 *)(bs + 4) < 0) { *(u32 *)(ctx + 0x5dc) |= (1U << i); }
            mpeg4_bs_skip_bits(bs, 1);
        }
    } else {
        mpeg4_bs_skip_bits(bs, 1);
    }
    if ((s32)*(u32 *)(bs + 4) >= 0) {
        mpeg4_bs_skip_bits(bs, 1);
        for (i = 14; i < 20; i++) {
            if ((s32)*(u32 *)(bs + 4) < 0) { *(u32 *)(ctx + 0x5dc) |= (1U << i); }
            mpeg4_bs_skip_bits(bs, 1);
        }
    } else {
        mpeg4_bs_skip_bits(bs, 1);
    }
    if ((s32)*(u32 *)(bs + 4) >= 0) { *(u32 *)(ctx + 0x408) |= 0x10; } bs_skip_1(bs);
    if (method == 1) {
        if ((s32)*(u32 *)(bs + 4) >= 0) {
            mpeg4_bs_skip_bits(bs, 1);
            if ((s32)*(u32 *)(bs + 4) < 0) { *(u32 *)(ctx + 0x5dc) |= 0x100000U; }
            mpeg4_bs_skip_bits(bs, 1);
            if ((s32)*(u32 *)(bs + 4) < 0) { *(u32 *)(ctx + 0x5dc) |= 0x200000U; }
            mpeg4_bs_skip_bits(bs, 1);
        } else {
            mpeg4_bs_skip_bits(bs, 1);
        }
    }
}

/* @target 0x883564ac 0x19c mpeg4_parse_gov_header */
void mpeg4_parse_gov_header(u32 ctx, u32 bs)
{
    u32 h, m, s, sec;

    if (*(u32 *)(bs + 4) != 0x1b3U) {
        *(u32 *)(ctx + 0x408) |= 1;
        return;
    }
    mpeg4_bs_skip_bits(bs, 32);
    h = *(u32 *)(bs + 4) >> 27; mpeg4_bs_skip_bits(bs, 5);
    m = *(u32 *)(bs + 4) >> 26; mpeg4_bs_skip_bits(bs, 6);
    if ((s32)*(u32 *)(bs + 4) >= 0) { *(u32 *)(ctx + 0x408) |= 0x10; } bs_skip_1(bs);
    s = *(u32 *)(bs + 4) >> 26; mpeg4_bs_skip_bits(bs, 6);
    sec = s + (m + h * 60) * 60;
    *(u32 *)(ctx + 0x4f4) = sec;
    *(u32 *)(ctx + 0x4e4) = sec;
    *(u32 *)(ctx + 0x4f0) = sec;
    *(u32 *)(ctx + 0x4e8) = *(u32 *)(bs + 4) >> 31; mpeg4_bs_skip_bits(bs, 1);
    *(u32 *)(ctx + 0x4ec) = *(u32 *)(bs + 4) >> 31; mpeg4_bs_skip_bits(bs, 1);
    mpeg4_bs_find_next_start_code(bs);
    while (*(u32 *)(bs + 4) == 0x1b2U) {
        mpeg4_bs_skip_bits(bs, 32);
        mpeg4_bs_find_next_start_code(bs);
    }
}

/* @target 0x88356648 0x258 mpeg4_parse_vop_header */
void mpeg4_parse_vop_header(u32 ctx, u32 bs)
{
    u32 v;
    s32 bit, nbits;

    if (*(s32 *)(ctx + 0x410) == 0) {
        return;
    }
    if (*(u32 *)(bs + 4) != 0x1b6U) {
        *(u32 *)(ctx + 0x408) |= 1;
        return;
    }
    mpeg4_bs_skip_bits(bs, 32);
    *(u32 *)(ctx + 0x4f8) = *(u32 *)(bs + 4) >> 30; mpeg4_bs_skip_bits(bs, 2);
    *(u32 *)(ctx + 0x4e0) = 0;
    while ((s32)*(u32 *)(bs + 4) < 0) {
        mpeg4_bs_skip_bits(bs, 1);
        *(s32 *)(ctx + 0x4e0) += 1;
    }
    mpeg4_bs_skip_bits(bs, 1);
    if ((s32)*(u32 *)(bs + 4) >= 0) { *(u32 *)(ctx + 0x408) |= 0x10; } bs_skip_1(bs);
    nbits = *(s32 *)(ctx + 0x42c);
    v = *(u32 *)(bs + 4);
    mpeg4_bs_skip_bits(bs, (u32)nbits);
    *(u32 *)(ctx + 0x4fc) = v >> ((0U - (u32)nbits) & 31);
    if ((s32)*(u32 *)(bs + 4) >= 0) { *(u32 *)(ctx + 0x408) |= 0x10; } bs_skip_1(bs);
    bit = -((s32)*(u32 *)(bs + 4) >> 31); mpeg4_bs_skip_bits(bs, 1); *(s32 *)(ctx + 0x500) = bit;
    if (bit == 0) {
        mpeg4_bs_find_next_start_code(bs);
        return;
    }
    if (*(s32 *)(ctx + 0x48c) == 2 || *(s32 *)(ctx + 0x4f8) != 1) {
        *(u32 *)(ctx + 0x504) = 0;
    } else {
        *(u32 *)(ctx + 0x504) = *(u32 *)(bs + 4) >> 31; mpeg4_bs_skip_bits(bs, 1);
    }
    if (*(s32 *)(ctx + 0x48c) != 2) {
        if (*(s32 *)(ctx + 0x4c8) == 0) {
            mpeg4_parse_vop_complexity_est(ctx, bs);
        }
        *(u32 *)(ctx + 0x518) = *(u32 *)(bs + 4) >> 29; mpeg4_bs_skip_bits(bs, 3);
        mpeg4_set_intra_dc_vlc_thr(ctx);
        if (*(s32 *)(ctx + 0x4a4) != 0) {
            *(u32 *)(ctx + 0x51c) = *(u32 *)(bs + 4) >> 31; mpeg4_bs_skip_bits(bs, 1);
            *(u32 *)(ctx + 0x520) = *(u32 *)(bs + 4) >> 31; mpeg4_bs_skip_bits(bs, 1);
        }
    }
}

/* @target 0x883568a0 0x3c mpeg4_parse_vop_end_code */
void mpeg4_parse_vop_end_code(u32 ctx, u32 bs)
{
    u32 fb = *(u32 *)(ctx + 0x3f8);
    mpeg4_bs_skip_bits(bs, 32);
    *(u32 *)(fb + 0x48) = 0;
    *(u32 *)(fb + 0x4c) = 0;
    *(u32 *)(fb + 0x50) = 0;
}

/* @target 0x883568dc 0x430 mpeg4_decode_vop */
void mpeg4_decode_vop(u32 ctx, u32 bs)
{
    u32 acc_err = 0;
    s32 vop_type;
    u32 fb_cur, fb_ref0, fb_ref1, v;

    mpeg4_parse_vop_header(ctx, bs);
    if (*(s32 *)(ctx + 0x500) == 0 || *(s32 *)(ctx + 0x408) != 0) {
        return;
    }
    vop_type = *(s32 *)(ctx + 0x4f8);
    if (vop_type != 0 && *(s32 *)(*(u32 *)(ctx + 0x3f4) + 0x4c) == 0) {
        mpeg4_bs_find_next_start_code(bs);
        return;
    }
    if (*(s32 *)(ctx + 0x48c) != 0) {
        *(u32 *)(ctx + 0x408) = 2;
        return;
    }
    *(u32 *)(ctx + 0x560) = 0;
    *(u32 *)(ctx + 0x43c) = 0;
    *(u32 *)(ctx + 0x564) = 0;
    *(u32 *)(ctx + 0x60c) = 0;
    *(u32 *)(ctx + 0x610) = 0;
    *(u32 *)(ctx + 0x61c) = 0;
    *(u32 *)(ctx + 0x620) = 0;
    *(u32 *)(ctx + 0x624) = 0;

    if (*(s32 *)(ctx + 0x4dc) == 0) {
        if (vop_type == 2) {
            fb_cur = *(u32 *)(ctx + 0x3f8);
            *(u32 *)(fb_cur + 0x48) = 2;
        } else {
            fb_ref0 = *(u32 *)(ctx + 0x3f0);
            fb_ref1 = *(u32 *)(ctx + 0x3f4);
            *(u32 *)(fb_ref0 + 0x48) = 0;
            *(u32 *)(fb_ref0 + 0x4c) = 0;
            *(u32 *)(fb_ref0 + 0x50) = 0;
            *(u32 *)(ctx + 0x3f0) = fb_ref1;
            *(u32 *)(fb_ref0 + 0x44) = (*(s32 *)(ctx + 0x504) == 0) ? 1U : 0U;
            *(u32 *)(ctx + 0x3f8) = fb_ref0;
            *(u32 *)(fb_ref1 + 0x44) = (*(s32 *)(ctx + 0x504) == 0) ? 1U : 0U;
            *(s32 *)(ctx + 0x4f0) = *(s32 *)(ctx + 0x4f4);
            *(s32 *)(ctx + 0x4e4) = *(s32 *)(ctx + 0x4f4) + *(s32 *)(ctx + 0x4e0);
            *(s32 *)(ctx + 0x4f4) = *(s32 *)(ctx + 0x4e4);
            *(u32 *)(fb_ref0 + 0x60) = *(u32 *)(ctx + 0x490);
            *(u32 *)(fb_ref0 + 0x58) = *(u32 *)(ctx + 0x4e4);
            *(u32 *)(fb_ref0 + 0x5c) = *(u32 *)(ctx + 0x4fc);
            *(u32 *)(ctx + 0x3f4) = fb_ref0;
            fb_cur = fb_ref0;
            *(u32 *)(fb_cur + 0x48) = (u32)vop_type;
        }
        *(u32 *)(fb_cur + 0x4c) |= 3;
        mpeg4_mc_set_framebufs(*(u32 *)(ctx + 0x400), fb_cur, *(u32 *)(ctx + 0x3f0), *(u32 *)(ctx + 0x3f4));
    }
    *(s32 *)(*(u32 *)(ctx + 0x3f4) + 0x50) += 2;
    mpeg4_acdc_reset_frame(*(u32 *)(ctx + 0x3fc));
    mpeg4_acdc_reset_row(*(u32 *)(ctx + 0x3fc));
    mpeg4_mc_reset_frame(*(u32 *)(ctx + 0x400));
    mpeg4_mc_reset_row(*(u32 *)(ctx + 0x400));

    if (*(s32 *)(ctx + 0x48c) == 2) {
        mpeg4_vop_decode_std(ctx, (u32 *)bs);
        while (mpeg4_bs_check_next_resync(bs, *(u32 *)(ctx + 0x430)) == 1) {
            mpeg4_parse_video_packet_header(ctx, (u32 *)bs);
            mpeg4_decode_video_packet(ctx, (u32 *)bs);
            if (*(s32 *)(ctx + 0x408) != 0) {
                me_bus_clk_enable(); me_vme_bus_enable();
                mpeg4_vme_clear_coeff_buf_used(ctx);
                me_vme_bus_disable(); me_bus_clk_disable();
                acc_err |= *(u32 *)(ctx + 0x408);
                *(u32 *)(ctx + 0x408) = 0;
            }
        }
    } else {
        u32 qbits = *(u32 *)(ctx + 0x4b8);
        v = *(u32 *)(bs + 4) >> ((0U - qbits) & 31);
        mpeg4_bs_skip_bits(bs, qbits);
        *(u32 *)(ctx + 0x5a4) = v;
        *(u32 *)(ctx + 0x528) = v;
        if (*(s32 *)(ctx + 0x48c) == 3) {
            *(u32 *)(ctx + 0x52c) = *(u32 *)(bs + 4) >> 26;
            mpeg4_bs_skip_bits(bs, 6);
        }
        if (*(s32 *)(ctx + 0x4f8) != 0) {
            v = *(u32 *)(bs + 4) >> 29;
            mpeg4_bs_skip_bits(bs, 3);
            *(u32 *)(ctx + 0x530) = v;
            *(u32 *)(*(u32 *)(ctx + 0x400) + 0x3dc) = v - 1;
        }
        if (*(s32 *)(ctx + 0x4f8) == 2) {
            v = *(u32 *)(bs + 4) >> 29;
            mpeg4_bs_skip_bits(bs, 3);
            *(u32 *)(ctx + 0x534) = v;
            *(u32 *)(*(u32 *)(ctx + 0x400) + 0x3e0) = v - 1;
        }
        if (*(s32 *)(ctx + 0x4dc) == 0) {
            if (*(s32 *)(ctx + 0x48c) == 0 || *(s32 *)(ctx + 0x4f8) == 0) {
                *(u32 *)(ctx + 0x538) = 0;
            } else {
                *(u32 *)(ctx + 0x538) = *(u32 *)(bs + 4) >> 31;
                mpeg4_bs_skip_bits(bs, 1);
            }
            mpeg4_decode_video_packet(ctx, (u32 *)bs);
            while (mpeg4_bs_check_next_resync(bs, *(u32 *)(ctx + 0x430)) == 1) {
                mpeg4_parse_video_packet_header(ctx, (u32 *)bs);
                mpeg4_decode_video_packet(ctx, (u32 *)bs);
                if (*(s32 *)(ctx + 0x408) != 0) {
                    me_bus_clk_enable(); me_vme_bus_enable();
                    mpeg4_vme_clear_coeff_buf_used(ctx);
                    me_vme_bus_disable(); me_bus_clk_disable();
                    acc_err |= *(u32 *)(ctx + 0x408);
                    *(u32 *)(ctx + 0x408) = 0;
                }
            }
        }
    }
    if (acc_err != 0) {
        *(u32 *)(ctx + 0x408) |= acc_err;
    }
    if (mpeg4_bs_find_next_start_code(bs) == 0x1c3U) {
        mpeg4_bs_skip_bits(bs, 32);
        mpeg4_bs_find_next_start_code(bs);
    }
    if (acc_err == 0 && *(s32 *)(ctx + 0x408) != 0) {
        me_bus_clk_enable(); me_vme_bus_enable();
        mpeg4_vme_clear_coeff_buf_all(ctx);
        me_vme_bus_disable(); me_bus_clk_disable();
    }
    mpeg4_pad_frame_edges(*(u32 *)(ctx + 0x3f8));
}

/* @target 0x88356d0c 0x428 mpeg4_parse_vop_complexity_est */
void mpeg4_parse_vop_complexity_est(u32 ctx, u32 bs)
{
    u32 flags;
    s32 vop_type, i;
    static const u32 i_masks[13] = {
        0x1, 0x2, 0x4, 0x8, 0x10, 0x20, 0x40, 0x200, 0x400, 0x800, 0x1000, 0x2000, 0x100000
    };
    static const u32 p_masks[21] = {
        0x1, 0x2, 0x4, 0x8, 0x10, 0x20, 0x40, 0x200, 0x400, 0x800, 0x1000, 0x2000,
        0x80, 0x100, 0x4000, 0x8000, 0x20000, 0x40000, 0x80000, 0x100000, 0x200000
    };

    if (*(s32 *)(ctx + 0x4cc) != 0) {
        return;
    }
    flags = *(u32 *)(ctx + 0x5dc);
    vop_type = *(s32 *)(ctx + 0x4f8);
    if (vop_type == 0) {
        for (i = 0; i < 13; i++) {
            if ((flags & i_masks[i]) != 0) {
                mpeg4_bs_skip_bits(bs, 8);
            }
        }
    } else if (vop_type == 1) {
        for (i = 0; i < 21; i++) {
            if ((flags & p_masks[i]) != 0) {
                mpeg4_bs_skip_bits(bs, 8);
            }
        }
    }
}

/* @target 0x88357134 0x18 mpeg4_arena_set_ptr */
s32 mpeg4_arena_set_ptr(u32 *arena, u32 ptr)
{
    if (ptr != 0) {
        *arena = ptr;
    }
    return ptr != 0;
}

/* @target 0x8835714c 0x3c mpeg4_arena_init */
u32 mpeg4_arena_init(u32 arena, u32 base, u32 size)
{
    if (base == 0 || (base & 3) != 0) {
        return 0;
    }
    *(u32 *)(arena + 4) = base + size;
    return (u32)mpeg4_arena_set_ptr((u32 *)arena, base + 8);
}

/* @target 0x88357188 0x1c mpeg4_arena_alloc_core */
u32 mpeg4_arena_alloc_core(u32 *arena, s32 size)
{
    u32 cur = arena[0];
    u32 next = cur + (u32)size;
    if (arena[1] < next) {
        cur = 0;
    }
    arena[0] = next;
    return cur;
}

/* @target 0x883571a4 0x8 mpeg4_arena_free_noop */
void mpeg4_arena_free_noop(u32 a0, u32 a1)
{
    (void)a0;
    (void)a1;
}

/* @target 0x883571ac 0x24 mpeg4_arena_set_range */
void mpeg4_arena_set_range(u32 arena, u32 base, u32 size)
{
    *(u32 *)(arena + 4) = base + size;
    mpeg4_arena_set_ptr((u32 *)arena, base);
}

/* @target 0x883571d0 0x8 mpeg4_arena_get_end */
u32 mpeg4_arena_get_end(u32 arena)
{
    return *(u32 *)(arena + 4);
}

/* @target 0x883571d8 0x14 mpeg4_arena_check_space */
s32 mpeg4_arena_check_space(u32 *arena, u32 size)
{
    return arena[1] < (arena[0] + size);
}

/* @target 0x883571ec 0x24 mpeg4_arena_alloc_raw */
u32 mpeg4_arena_alloc_raw(u32 size, u32 arena)
{
    return mpeg4_arena_alloc_core((u32 *)arena, (s32)size);
}

/* @target 0x88357234 0x20 mpeg4_arena_free_raw */
void mpeg4_arena_free_raw(u32 *obj)
{
    mpeg4_arena_free_noop(*obj, (u32)obj);
}
