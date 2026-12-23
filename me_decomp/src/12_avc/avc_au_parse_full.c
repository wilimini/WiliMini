#include "me_types.h"

extern u32  avc_rd(u32 reg);
extern void avc_wr(u32 reg, u32 val);
extern void avc_clear_error(void);
extern void avc_set_error(u32 err);
extern u32  avc_bits_u(u32 n);
extern u32  avc_bits_ue(void);
extern s32  avc_bits_se(void);
extern s32  avc_buf_acquire(void **slot, u32 pool_id);
extern void avc_set_dma_window_and_edram_mode(u32 win, u32 mode);
extern u32  avc_encode_stream_dma_addr(void *ctx, u32 addr);
extern void avc_stream_dma_start(u32 addr, u32 qwords, u32 flags);
extern u32  avc_next_nal(void);
extern void avc_dpb_reset_on_sps_or_idr(u8 *dpb, u8 *sps, void *vui);
extern void avc_reset_param_sets(void);
extern void avc_on_new_sps(void *ctx);
extern s32  avc_check_resources(void *ctx);
extern s32  avc_is_unsupported_b_error(void);
extern s32  avc_dpb_begin_picture(u8 *dpb, const u8 *sh, u32 nal_ref_idc, u32 nal_unit_type, void *out);
extern void avc_dpb_prepare_slice(u8 *dpb, const u8 *sh);
extern s32  avc_pic_get_poc(void *pic);
extern u32  avc_dpb_get_cur_mbinfo_addr(u8 *dpb);
extern s32  avc_dpb_get_cur_col_addr(u8 *dpb);
extern void avc_setup_ref_lists(s32 poc, u32 top_poc, u32 bot_poc, u32 field, u32 mbinfo, u32 col);
extern s32  avc_slice_regs_setup(s32 *out_state);
extern s32  avc_is_recoverable_slice_error(void);
extern void avc_fill_output_dimensions(void);
extern u32  avc_dpb_finish_picture(u8 *dpb, void *mmco, void *out, u32 mode);
extern s32  avc_outlist_pop(void *list);
extern void avc_dpb_flush_all(void *dpb, void *out);
extern void avc_reset_sei_state(void);
extern void avc_build_out_pic_bufs(void *dpb, void *bufs);
extern u32  avc_pool_get_base(u32 pool_id);
extern u32  avc_pool_get_step(u32 pool_id);
extern void avc_write_dpb_and_buf_regs(void *cur, void *aux, u32 yb, u32 ys, u32 cb, u32 cs);
extern void avc_reflist_reorder_cmd(u8 *self, u32 list_id, u32 idc, s32 abs_diff, u32 lt_num);
extern u32  avc_edram_slot_to_addr(void *ctx, u32 slot, u32 bank);
extern u8   avc_mbinfo_is_enabled(void);
extern void avc_dpb_pic_dtor(void *pic);
extern void avc_refptr_release(void *slot);
extern void avc_pic_array_dtor(void *arr);
extern void me_tail_fn_8cb88(void *p);
extern void me_tail_fn_8cd30(void *p);
extern void me_tail_fn_8cc48(void *p);
extern void me_tail_fn_8ce48(void *p);

extern void *g_avc_ctx;
extern u32   g_avc_error;
extern u8    g_sps[0x440];
extern u8    g_pps[0x20];
extern u8    g_slice[0x260];
extern u8    g_avc_vui_hrd_present; /* @ 0x003d0464 */
extern u32   g_avc_sei_bit_cnt;     /* @ 0x003d0468 */
extern u32   g_avc_max_mbs;         /* @ 0x003d046c */
extern u8    g_avc_rplr_l0[0xc0];   /* @ 0x003cfa20 */
extern u8    g_avc_rplr_l1[0xc0];   /* @ 0x003cfae0 */
extern u8    g_avc_ref_l0_raw[0x120]; /* @ 0x003cf7e0 */
extern u8    g_avc_ref_l1_raw[0x120]; /* @ 0x003cf900 */
extern u32   g_avc_poc_bot[16];     /* @ 0x003cf6c0 */
extern u32   g_avc_poc_top[16];     /* @ 0x003cf700 */
extern u32   g_avc_hw_ref_codes[16]; /* @ 0x003cf740 */
extern s32   g_avc_hw_ref_map[24];  /* @ 0x003cf780 */
extern const u8 g_avc_sei_num_clock_ts[]; /* @ 0x003c6a40 */

static inline void avc_wait_reg(u32 reg, u32 err)
{
    s32 i = 0x1000;
    while (i-- > 0) {
        if (avc_rd(reg) & 1u) return;
    }
    avc_set_error(err);
}

extern s32  avc_prepare_picture_regs(u8 *ctx, s32 skip_dpb_regs);
extern void avc_apply_ref_pic_list_reordering(u8 *ctx, u32 list_id);
extern s32  avc_build_frame_descs(u8 *ctx, u32 *out_frames, u8 *pic_queue);
extern void avc_build_hw_ref_tables(void);
extern void avc_fill_hw_ref_list(u32 list_mode);
extern s32  avc_parse_sps(u8 *vui_ctx, u32 *vui_present);
extern u32  avc_parse_vui(u8 *vui);
extern s32  avc_parse_pps(void);
extern s32  avc_parse_slice_header(u32 nal_header);
extern s32  avc_parse_ref_pic_list_reordering(u8 *sh);
extern void avc_parse_pred_weight_table(u8 *sh);
extern void avc_parse_dec_ref_pic_marking(u8 *sh, u32 nal_unit_type);
extern s32  avc_parse_sei(u8 *sei_out, u32 option);
extern s32  avc_parse_sei_pic_timing(u8 *sei_out);
extern void avc_parse_pred_weight_list(u8 *sh, s32 list_id, s32 max_idx);

// @target 0x88365b00 0x238 avc_ctx_destructor_d2
void avc_ctx_destructor_d2(u32 *ctx)
{
    u32 *p;
    g_avc_ctx = 0;
    ctx[0] = 0;
    if (ctx[0x209f] != 0) {
        (*(void (**)(void *))(*(u32 *)ctx[0x209f]))((void *)ctx[0x209f]);
    }
    avc_dpb_pic_dtor(ctx + 0x208c);
    me_tail_fn_8ce48(ctx + 0x174e);
    me_tail_fn_8cc48(ctx + 0x12a3);
    me_tail_fn_8cd30(ctx + 0xbb6);
    me_tail_fn_8cb88(ctx + 0x959);

    for (p = ctx + 0x953; p != ctx + 0x823; p -= 0x13) {
        avc_refptr_release(p - 3);
        avc_refptr_release(p - 4);
        avc_refptr_release(p - 5);
        avc_refptr_release(p - 9);
        avc_refptr_release(p - 10);
        avc_refptr_release(p - 14);
        avc_refptr_release(p - 15);
    }
    avc_refptr_release(ctx + 0x81a);
    avc_refptr_release(ctx + 0x817);
    avc_refptr_release(ctx + 0x816);
    avc_refptr_release(ctx + 0x815);
    avc_refptr_release(ctx + 0x811);
    if (ctx[0x810]) (*(s32 *)ctx[0x810])--;
    if (ctx[0x80c]) (*(s32 *)ctx[0x80c])--;
    if (ctx[0x80b]) (*(s32 *)ctx[0x80b])--;

    avc_pic_array_dtor(ctx + 0x52e);
    for (p = ctx + 0x52d; p != ctx + 0x2db; p -= 0x12) {
        if (p[-3])  (*(s32 *)p[-3])--;
        if (p[-4])  (*(s32 *)p[-4])--;
        if (p[-5])  (*(s32 *)p[-5])--;
        if (p[-9])  (*(s32 *)p[-9])--;
        if (p[-10]) (*(s32 *)p[-10])--;
        if (p[-14]) (*(s32 *)p[-14])--;
        if (p[-15]) (*(s32 *)p[-15])--;
    }
    avc_pic_array_dtor(ctx + 1);
}

// @target 0x88365d38 0x238 avc_ctx_destroy
void avc_ctx_destroy(u32 *ctx)
{
    avc_ctx_destructor_d2(ctx);
}

// @target 0x883660d8 0x3f4 avc_decode_au_dispatch
s32 avc_decode_au_dispatch(u8 *ctx, u32 au_addr, u32 au_size, u8 *vui_ctx, u32 *vui_present)
{
    s32 *sei_slot = 0;
    s32 pic_state = 0;
    s32 ret = -8;

    if (!avc_buf_acquire((void **)&sei_slot, 5)) return -8;
    u8 *sei_out = sei_slot ? (u8 *)sei_slot[1] : 0;
    sei_out[0] = 0;
    *(u8 **)(ctx + 0x8308) = sei_out;
    avc_clear_error();

    u32 emode = *(u32 *)(ctx + 0x8304);
    u32 hw_mode = (emode == 2) ? 4u : ((emode == 3) ? 5u : emode);
    avc_set_dma_window_and_edram_mode(*(u32 *)(ctx + 0x8300), hw_mode);

    if (au_size != 0) {
        s32 i;
        for (i = 0; i < 12; i++) *(u8 *)((au_addr + au_size + (u32)i) | 0x40000000u) = 0;
        u32 dma_addr = avc_encode_stream_dma_addr(ctx, au_addr);
        avc_stream_dma_start(dma_addr, ((au_size + 12u) >> 4) + 8u & 0xfffffff8u, 1);
    }

    while (g_avc_error == 0) {
        if (pic_state == 2) { ret = 1; goto out; }
        u32 nal = avc_next_nal();
        if (g_avc_error != 0) goto out;
        u32 ntype = nal & 0x1fu;
        switch (ntype) {
        case 0: case 2: case 3: case 4:
            continue;
        case 5:
            if (pic_state == 0) avc_dpb_reset_on_sps_or_idr(ctx + 4, g_sps, vui_ctx);
            /* fall through */
        case 1: {
            u8 *dpb = ctx + 4;
            if (ctx[0x8291] == 0) avc_dpb_reset_on_sps_or_idr(dpb, g_sps, vui_ctx);
            if (avc_parse_slice_header(nal) != 1) {
                if (avc_is_unsupported_b_error()) { ret = -1; goto out; }
                goto out;
            }
            if (pic_state == 0) {
                if (avc_dpb_begin_picture(dpb, g_slice, (nal & 0x1fffu) >> 5, ntype, &sei_slot) != 1)
                    goto out;
            }
            avc_dpb_prepare_slice(dpb, g_slice);
            avc_prepare_picture_regs(ctx, pic_state);
            if (pic_state == 0) {
                s32 poc = avc_pic_get_poc(ctx + 0x8230);
                u32 fld = ctx[0x8231];
                u32 tp  = *(u32 *)(ctx + 0x8244);
                u32 bp  = *(u32 *)(ctx + 0x8258);
                u32 mbi = avc_dpb_get_cur_mbinfo_addr(dpb);
                u32 col = (u32)avc_dpb_get_cur_col_addr(dpb);
                avc_setup_ref_lists(poc, tp, bp, fld, mbi, col);
            }
            if (avc_slice_regs_setup(&pic_state) != 1) {
                if (avc_is_recoverable_slice_error()) { ret = -3; goto out; }
                goto out;
            }
            break;
        }
        case 6:
            if (avc_parse_sei(sei_out, *(u32 *)(ctx + 0x830c)) != 1) goto out;
            break;
        case 7:
            avc_reset_param_sets();
            if (avc_parse_sps(vui_ctx, vui_present) != 1) goto out;
            avc_on_new_sps(ctx);
            if (avc_check_resources(ctx) != 1) { ret = -5; goto out; }
            break;
        case 8:
            if (avc_parse_pps() != 1) goto out;
            break;
        default:
            break;
        }
    }
out:
    if (sei_slot) (*sei_slot)--;
    return ret;
}

// @target 0x883664cc 0xc4 avc_collect_output_pictures
s32 avc_collect_output_pictures(u8 *ctx, u8 *info, u32 *frames, u32 mode)
{
    u8 mmco[32];
    u32 q[324];
    avc_fill_output_dimensions();
    q[0] = 0x20;
    q[321] = 0xffffffffu;
    q[322] = 0xffffffffu;
    q[323] = 0;
    s32 ok = (s32)avc_dpb_finish_picture(ctx + 4, mmco, q, mode);
    if (ok) {
        *(s32 *)(info + 0x20) = avc_build_frame_descs(ctx, frames, (u8 *)q);
    }
    while (avc_outlist_pop(q) != 0) {}
    return ok ? 1 : 0;
}

// @target 0x88366590 0xb4 avc_flush_output
s32 avc_flush_output(u8 *ctx, u8 *info, u32 *frames)
{
    u32 q[324];
    avc_fill_output_dimensions();
    q[0] = 0x20;
    q[321] = 0xffffffffu;
    q[322] = 0xffffffffu;
    q[323] = 0;
    avc_dpb_flush_all(ctx + 4, q);
    avc_reset_sei_state();
    *(s32 *)(info + 0x20) = avc_build_frame_descs(ctx, frames, (u8 *)q);
    *(u32 *)(ctx + 0x8308) = 0;
    *(u32 *)(ctx + 0x8318) = 0xffffffffu;
    *(u32 *)(ctx + 0x831c) = 0;
    while (avc_outlist_pop(q) != 0) {}
    return 1;
}

// @target 0x88366a18 0x148 avc_prepare_picture_regs
s32 avc_prepare_picture_regs(u8 *ctx, s32 skip_dpb_regs)
{
    u8 bufs[64];
    avc_clear_error();
    if (g_slice[0x34] != 0) avc_apply_ref_pic_list_reordering(ctx, 0);
    if (g_slice[0x35] != 0) avc_apply_ref_pic_list_reordering(ctx, 1);
    avc_build_out_pic_bufs(ctx + 4, bufs);
    {
        u32 *rl = *(u32 **)(ctx + 0x2560);
        void (*export_fn)(void *, void *, u32, u32) =
            *(void (**)(void *, void *, u32, u32))(*rl + 8);
        export_fn(rl, g_avc_ref_l0_raw, 0, 8);
        export_fn(rl, g_avc_ref_l1_raw, 1, 8);
    }
    avc_build_hw_ref_tables();
    if (skip_dpb_regs == 0) {
        u32 yb = avc_pool_get_base(2);
        u32 ys = avc_pool_get_step(2);
        u32 cb = avc_pool_get_base(3);
        u32 cs = avc_pool_get_step(3);
        avc_write_dpb_and_buf_regs(bufs, ctx + 0x82e8, yb, ys, cb, cs);
    }
    return g_avc_error == 0;
}

// @target 0x88366b60 0x88 avc_apply_ref_pic_list_reordering
void avc_apply_ref_pic_list_reordering(u8 *ctx, u32 list_id)
{
    u8 *cmd = (list_id == 0) ? g_avc_rplr_l0 : g_avc_rplr_l1;
    while (cmd[0] != 3) {
        avc_reflist_reorder_cmd(*(u8 **)(ctx + 0x2560), list_id & 0xffu,
                                cmd[0], *(s32 *)(cmd + 4), *(u32 *)(cmd + 8));
        cmd += 0x0c;
    }
}

// @target 0x88366c94 0x224 avc_build_frame_descs
s32 avc_build_frame_descs(u8 *ctx, u32 *out_frames, u8 *pic_queue)
{
    s32 count = 0;
    u8 field_mask = 0;
    while (*(s32 *)(pic_queue + 0x50c) != 0) {
        s32 head = *(s32 *)(pic_queue + 0x504);
        u8 *ent = (head >= 0) ? (pic_queue + head * 0x28) : pic_queue;
        if (field_mask == 0) out_frames[8] = 0;
        field_mask |= ent[4];
        if (field_mask & 1) {
            out_frames[0] = avc_edram_slot_to_addr(ctx, *(u32 *)(ent + 0x14), 0);
            out_frames[1] = avc_edram_slot_to_addr(ctx, *(u32 *)(ent + 0x14), 1);
            out_frames[4] = avc_edram_slot_to_addr(ctx, *(u32 *)(ent + 0x18), 0);
            out_frames[5] = avc_edram_slot_to_addr(ctx, *(u32 *)(ent + 0x18), 1);
            if (out_frames[9] != 0) {
                const u32 *src = *(const u32 **)(ent + 0x0c);
                u32 *dst = (u32 *)out_frames[9];
                s32 k;
                for (k = 0; k < 41; k++) dst[k] = src[k];
            }
        }
        if (field_mask & 2) {
            out_frames[2] = avc_edram_slot_to_addr(ctx, *(u32 *)(ent + 0x1c), 0);
            out_frames[3] = avc_edram_slot_to_addr(ctx, *(u32 *)(ent + 0x1c), 1);
            out_frames[6] = avc_edram_slot_to_addr(ctx, *(u32 *)(ent + 0x20), 0);
            out_frames[7] = avc_edram_slot_to_addr(ctx, *(u32 *)(ent + 0x20), 1);
            if (out_frames[10] != 0) {
                const u32 *src = *(const u32 **)(ent + 0x10);
                u32 *dst = (u32 *)out_frames[10];
                if (!src) {
                    *(u8 *)dst = 0;
                } else {
                    s32 k;
                    for (k = 0; k < 41; k++) dst[k] = src[k];
                }
            }
        }
        out_frames[8] |= ent[5];
        if (field_mask == 3) {
            field_mask = 0;
            out_frames += 11;
            count++;
        }
        avc_outlist_pop(pic_queue);
    }
    return count;
}

// @target 0x88367204 0x134 avc_build_hw_ref_tables
void avc_build_hw_ref_tables(void)
{
    s32 l, i;
    for (l = 0; l < 2; l++) {
        u8 *raw = (l == 0) ? g_avc_ref_l0_raw : g_avc_ref_l1_raw;
        for (i = 0; i < 4; i++) {
            g_avc_poc_top[l * 8 + i * 2]     = *(u32 *)(raw + i * 0x24 + 8);
            g_avc_poc_top[l * 8 + i * 2 + 1] = *(u32 *)(raw + i * 0x24 + 12);
            g_avc_poc_bot[l * 8 + i * 2]     = *(u32 *)(raw + i * 0x24 + 12);
            g_avc_poc_bot[l * 8 + i * 2 + 1] = *(u32 *)(raw + i * 0x24 + 8);
        }
        for (i = 0; i < 8; i++) {
            u8 *p = raw + i * 0x90;
            g_avc_hw_ref_codes[l * 8 + i] =
                (u32)p[2] | ((u32)p[0x26] << 8) | ((u32)p[0x4a] << 16) | ((u32)p[0x6e] << 24);
        }
    }
    for (l = 0; l < 3; l++) avc_fill_hw_ref_list((u32)l);
}

// @target 0x88367338 0x13c avc_fill_hw_ref_list
void avc_fill_hw_ref_list(u32 mode)
{
    s32 i;
    mode &= 0xffu;
    s32 *dst = &g_avc_hw_ref_map[mode * 8];
    for (i = 0; i < 8; i++) dst[i] = 0xff;

    u8 *p = g_avc_ref_l0_raw;
    if (mode == 0) {
        for (i = 0; i < 8 && p[0] != 0; i++, p += 0x24) dst[p[2]] = i;
    } else if (mode == 1) {
        for (i = 0; i < 8 && p[0] != 0; i += 2, p += 0x24) {
            dst[p[2]] = i;
            dst[p[2] + 1] = i + 1;
        }
    } else if (mode == 2) {
        for (i = 0; i < 8 && p[0] != 0; i += 2, p += 0x24) {
            dst[p[2]] = i + 1;
            dst[p[2] + 1] = i;
        }
    }
}

// @target 0x883674dc 0x338 avc_parse_sps
s32 avc_parse_sps(u8 *vui_ctx, u32 *vui_present)
{
    avc_clear_error();
    avc_wait_reg(0x350, 6);
    avc_wr(0x350, 1);

    g_sps[0] = (u8)avc_bits_u(8); /* profile_idc */
    g_sps[1] = (u8)avc_bits_u(1);
    g_sps[2] = (u8)avc_bits_u(1);
    g_sps[3] = (u8)avc_bits_u(1);
    g_sps[4] = (u8)avc_bits_u(5);
    g_sps[5] = (u8)avc_bits_u(8); /* level_idc */
    g_sps[6] = (u8)avc_bits_ue(); /* sps_id */
    g_sps[7] = (u8)avc_bits_ue(); /* log2_max_frame_num_minus4 */
    g_sps[8] = (u8)avc_bits_ue(); /* poc_type */
    if (g_sps[8] == 0) {
        g_sps[9] = (u8)avc_bits_ue();
    } else if (g_sps[8] == 1) {
        s32 i;
        g_sps[10] = (u8)avc_bits_u(1);
        *(s32 *)(g_sps + 0x0c) = avc_bits_se();
        *(s32 *)(g_sps + 0x10) = avc_bits_se();
        g_sps[0x14] = (u8)avc_bits_ue();
        for (i = 0; i < (s32)g_sps[0x14]; i++) {
            *(s32 *)(g_sps + 0x18 + i * 4) = avc_bits_se();
        }
    }
    g_sps[0x430] = (u8)avc_bits_ue(); /* num_ref_frames */
    g_sps[0x431] = (u8)avc_bits_u(1); /* gaps_in_frame_num_value_allowed_flag */
    u32 w_m1 = avc_bits_ue();
    u32 h_m1 = avc_bits_ue();
    *(u32 *)(g_sps + 0x414) = w_m1;
    *(u32 *)(g_sps + 0x418) = h_m1;
    g_sps[0x41c] = (u8)avc_bits_u(1); /* frame_mbs_only_flag */
    if (g_sps[0x41c] == 0) g_sps[0x41d] = (u8)avc_bits_u(1); /* mbaff */
    g_sps[0x41e] = (u8)avc_bits_u(1); /* direct_8x8_inference_flag */
    g_sps[0x41f] = (u8)avc_bits_u(1); /* frame_cropping_flag */
    if (g_sps[0x41f] == 0) {
        *(u32 *)(g_sps + 0x420) = 0; *(u32 *)(g_sps + 0x424) = 0;
        *(u32 *)(g_sps + 0x428) = 0; *(u32 *)(g_sps + 0x42c) = 0;
    } else {
        *(u32 *)(g_sps + 0x420) = avc_bits_ue();
        *(u32 *)(g_sps + 0x424) = avc_bits_ue();
        *(u32 *)(g_sps + 0x428) = avc_bits_ue();
        *(u32 *)(g_sps + 0x42c) = avc_bits_ue();
    }
    g_sps[0x432] = (u8)avc_bits_u(1);
    *vui_present = g_sps[0x432];
    if (g_sps[0x432] != 0) avc_parse_vui(vui_ctx);
    avc_wr(0x360, 0);

    u32 mb_h = (h_m1 + 1u) * (2u - g_sps[0x41c]);
    s32 too_big = (g_avc_max_mbs != 0) &&
                  ((w_m1 + 1u) * mb_h * (2u - g_sps[0x41e]) > g_avc_max_mbs);
    if (too_big || (w_m1 + 1u) > 45u || mb_h > 36u || g_sps[7] > 12u ||
        g_sps[8] > 2u || g_sps[9] > 12u || g_sps[0x430] > 3u) {
        avc_set_error(0x13);
    }
    return g_avc_error == 0;
}

// @target 0x88367814 0x3b8 avc_parse_vui
u32 avc_parse_vui(u8 *vui)
{
    u32 u = avc_bits_u(1);
    vui[0] = (u8)u;
    if (u) {
        u = avc_bits_u(8); vui[1] = (u8)u;
        if ((u & 0xffu) == 0xffu) {
            *(u32 *)(vui + 4) = avc_bits_u(16);
            *(u32 *)(vui + 8) = avc_bits_u(16);
        }
    }
    u = avc_bits_u(1); vui[0x0c] = (u8)u;
    if (u) vui[0x0d] = (u8)avc_bits_u(1);
    u = avc_bits_u(1); vui[0x0e] = (u8)u;
    if (u) {
        vui[0x0f] = (u8)avc_bits_u(3);
        vui[0x10] = (u8)avc_bits_u(1);
        u = avc_bits_u(1); vui[0x11] = (u8)u;
        if (u) {
            vui[0x12] = (u8)avc_bits_u(8);
            vui[0x13] = (u8)avc_bits_u(8);
            vui[0x14] = (u8)avc_bits_u(8);
        }
    }
    u = avc_bits_u(1); vui[0x15] = (u8)u;
    if (u) {
        *(u32 *)(vui + 0x18) = avc_bits_ue();
        *(u32 *)(vui + 0x1c) = avc_bits_ue();
    }
    u = avc_bits_u(1); vui[0x16] = (u8)u;
    if (u) {
        *(u32 *)(vui + 0x20) = avc_bits_u(32);
        *(u32 *)(vui + 0x24) = avc_bits_u(32);
        vui[0x28] = (u8)avc_bits_u(1);
    }
    u = avc_bits_u(1); vui[0x29] = (u8)u;
    if (u) {
        vui[0x4c] = (u8)avc_bits_ue();
        vui[0x4d] = (u8)avc_bits_u(4);
        vui[0x4e] = (u8)avc_bits_u(4);
        if (vui[0x4c] != 0) avc_set_error(0x13);
        *(u32 *)(vui + 0x50) = avc_bits_ue();
        *(u32 *)(vui + 0x54) = avc_bits_ue();
        vui[0x4f] = (u8)avc_bits_u(1);
        vui[0x48] = (u8)avc_bits_u(5);
        vui[0x49] = (u8)avc_bits_u(5);
        vui[0x4a] = (u8)avc_bits_u(5);
        vui[0x4b] = (u8)avc_bits_u(5);
        g_sps[0x434] = vui[0x48]; g_sps[0x435] = vui[0x49];
        g_sps[0x436] = vui[0x4a]; g_sps[0x437] = vui[0x4b];
    }
    u = avc_bits_u(1); vui[0x2a] = (u8)u;
    if (u) {
        vui[0x58] = (u8)avc_bits_ue();
        vui[0x59] = (u8)avc_bits_u(4);
        vui[0x5a] = (u8)avc_bits_u(4);
        if (vui[0x58] != 0) avc_set_error(0x13);
        *(u32 *)(vui + 0x5c) = avc_bits_ue();
        *(u32 *)(vui + 0x60) = avc_bits_ue();
        vui[0x5b] = (u8)avc_bits_u(1);
        vui[0x48] = (u8)avc_bits_u(5);
        vui[0x49] = (u8)avc_bits_u(5);
        vui[0x4a] = (u8)avc_bits_u(5);
        vui[0x4b] = (u8)avc_bits_u(5);
        g_sps[0x434] = vui[0x48]; g_sps[0x435] = vui[0x49];
        g_sps[0x436] = vui[0x4a]; g_sps[0x437] = vui[0x4b];
    }
    if (vui[0x29] || vui[0x2a]) {
        vui[0x2b] = (u8)avc_bits_u(1);
        g_avc_vui_hrd_present = 1;
    }
    vui[0x2c] = (u8)avc_bits_u(1);
    u = avc_bits_u(1); vui[0x2d] = (u8)u;
    if (u) {
        vui[0x2e] = (u8)avc_bits_u(1);
        *(u32 *)(vui + 0x30) = avc_bits_ue();
        *(u32 *)(vui + 0x34) = avc_bits_ue();
        *(u32 *)(vui + 0x38) = avc_bits_ue();
        *(u32 *)(vui + 0x3c) = avc_bits_ue();
        *(u32 *)(vui + 0x40) = avc_bits_ue();
        u = avc_bits_ue();
        *(u32 *)(vui + 0x44) = u;
    }
    g_sps[0x433] = vui[0x2c];
    g_sps[0x438] = vui[0x29];
    g_sps[0x439] = vui[0x2a];
    return u;
}

// @target 0x88367bcc 0x180 avc_parse_pps
s32 avc_parse_pps(void)
{
    avc_clear_error();
    avc_wait_reg(0x350, 6);
    avc_wr(0x350, 1);

    g_pps[0]  = (u8)avc_bits_ue();
    g_pps[1]  = (u8)avc_bits_ue();
    g_pps[2]  = (u8)avc_bits_u(1);
    g_pps[3]  = (u8)avc_bits_u(1);
    g_pps[4]  = (u8)avc_bits_ue();
    g_pps[5]  = (u8)avc_bits_ue();
    g_pps[6]  = (u8)avc_bits_ue();
    g_pps[7]  = (u8)avc_bits_u(1);
    g_pps[8]  = (u8)avc_bits_u(2);
    g_pps[9]  = (u8)(s8)avc_bits_se();
    g_pps[10] = (u8)(s8)avc_bits_se();
    g_pps[11] = (u8)(s8)avc_bits_se();
    g_pps[12] = (u8)avc_bits_u(1);
    g_pps[13] = (u8)avc_bits_u(1);
    g_pps[14] = (u8)avc_bits_u(1);
    avc_wr(0x360, 0);

    if (g_pps[4] != 0 || g_pps[5] > 7u || g_pps[6] > 7u ||
        (s8)g_pps[9] > 25 || (s8)g_pps[9] < -26 ||
        (s8)g_pps[10] > 25 || (s8)g_pps[10] < -26 ||
        (s8)g_pps[11] > 12 || (s8)g_pps[11] < -12) {
        avc_set_error(0x13);
    }
    return g_avc_error == 0;
}

// @target 0x88367d4c 0x59c avc_parse_slice_header
s32 avc_parse_slice_header(u32 nal_header)
{
    avc_clear_error();
    avc_wait_reg(0x350, 6);
    avc_wr(0x350, 1);

    *(u32 *)(g_slice + 0) = avc_bits_ue(); /* first_mb_in_slice */
    u8 stype = (u8)avc_bits_ue();
    g_slice[4] = stype;
    g_slice[5] = (u8)avc_bits_ue(); /* pps_id */
    *(u32 *)(g_slice + 8) = avc_bits_u((u32)g_sps[7] + 4u);
    if (g_sps[0x41c] == 0) {
        g_slice[0x0c] = (u8)avc_bits_u(1);
        if (g_slice[0x0c] != 0) g_slice[0x0d] = (u8)avc_bits_u(1);
    }
    if ((nal_header & 0x1fu) == 5u) *(u32 *)(g_slice + 0x10) = avc_bits_ue();
    if (g_sps[8] == 0) {
        *(u32 *)(g_slice + 0x14) = avc_bits_u((u32)g_sps[9] + 4u);
        if (g_pps[3] != 0 && g_slice[0x0c] == 0) *(s32 *)(g_slice + 0x18) = avc_bits_se();
    }
    if (g_sps[8] == 1 && g_sps[10] == 0) {
        *(s32 *)(g_slice + 0x1c) = avc_bits_se();
        if (g_pps[3] != 0 && g_slice[0x0c] == 0) *(s32 *)(g_slice + 0x20) = avc_bits_se();
    }
    if (g_pps[14] != 0) g_slice[0x24] = (u8)avc_bits_ue();
    s32 is_b  = (stype == 1 || stype == 6);
    s32 is_p  = (stype == 0 || stype == 5);
    s32 is_sp = (stype == 3 || stype == 8);
    s32 is_i  = (stype == 2 || stype == 7);
    s32 is_si = (stype == 4 || stype == 9);
    if (is_b) g_slice[0x25] = (u8)avc_bits_u(1);
    if (is_p || is_sp || is_b) {
        g_slice[0x26] = (u8)avc_bits_u(1);
        if (g_slice[0x26] == 0) {
            g_slice[0x27] = g_pps[5];
            g_slice[0x28] = g_pps[6];
        } else {
            g_slice[0x27] = (u8)avc_bits_ue();
            if (is_b) g_slice[0x28] = (u8)avc_bits_ue();
        }
    }
    if (!avc_parse_ref_pic_list_reordering(g_slice)) return 0;

    if ((g_pps[7] != 0 && (is_p || is_sp)) || (g_pps[8] == 1 && is_b)) {
        avc_parse_pred_weight_table(g_slice);
    } else {
        g_slice[0x36] = 0; g_slice[0x37] = 0;
    }
    if (((nal_header & 0xffu) >> 5) != 0) {
        avc_parse_dec_ref_pic_marking(g_slice, nal_header & 0x1fu);
    }
    if (g_pps[2] != 0 && !is_i && !is_si) {
        g_slice[0x29] = (u8)avc_bits_ue();
    }
    g_slice[0x2a] = (u8)(s8)avc_bits_se();
    if (is_sp) g_slice[0x2b] = (u8)avc_bits_u(1);
    if (is_sp || is_si) g_slice[0x2c] = (u8)(s8)avc_bits_se();
    if (g_pps[12] != 0) {
        g_slice[0x2d] = (u8)avc_bits_ue();
        if (g_slice[0x2d] == 1) {
            g_slice[0x2e] = 0; g_slice[0x2f] = 0;
        } else {
            g_slice[0x2e] = (u8)(s8)avc_bits_se();
            g_slice[0x2f] = (u8)(s8)avc_bits_se();
        }
    }
    avc_wr(0x360, 0);

    s32 qp = (s8)g_pps[9] + (s8)g_slice[0x2a] + 26;
    s32 qs = (s8)g_pps[10] + (s8)g_slice[0x2c] + 26;
    if (*(u32 *)(g_slice + 0x10) > 0xffffu || g_slice[0x27] > 7u || g_slice[0x28] > 7u ||
        qp < 0 || qp > 51 || qs < 0 || qs > 51 || g_slice[0x2d] > 2u ||
        (s8)g_slice[0x2e] < -6 || (s8)g_slice[0x2e] > 6 ||
        (s8)g_slice[0x2f] < -6 || (s8)g_slice[0x2f] > 6) {
        avc_set_error(0x13);
    }
    if (is_b && !avc_mbinfo_is_enabled()) avc_set_error(0x17);
    return g_avc_error == 0;
}

// @target 0x883682e8 0x1d4 avc_parse_ref_pic_list_reordering
s32 avc_parse_ref_pic_list_reordering(u8 *sh)
{
    u8 st = g_slice[4];
    sh[0x34] = 0; sh[0x35] = 0;
    if (st != 2 && st != 7 && st != 4 && st != 9) {
        sh[0x34] = (u8)avc_bits_u(1);
        if (sh[0x34]) {
            u8 *p = g_avc_rplr_l0;
            s32 n = 0;
            u32 idc;
            do {
                if (n++ >= 16) return 0;
                idc = avc_bits_ue() & 0xffu;
                p[0] = (u8)idc;
                if (idc < 2u)      *(u32 *)(p + 4) = avc_bits_ue();
                else if (idc == 2) *(u32 *)(p + 8) = avc_bits_ue();
                p += 0x0c;
            } while (idc != 3u);
        }
    }
    if (st == 1 || st == 6) {
        sh[0x35] = (u8)avc_bits_u(1);
        if (sh[0x35]) {
            u8 *p = g_avc_rplr_l1;
            s32 n = 0;
            u32 idc;
            do {
                if (n++ >= 16) return 0;
                idc = avc_bits_ue() & 0xffu;
                p[0] = (u8)idc;
                if (idc < 2u)      *(u32 *)(p + 4) = avc_bits_ue();
                else if (idc == 2) *(u32 *)(p + 8) = avc_bits_ue();
                p += 0x0c;
            } while (idc != 3u);
        }
    }
    return 1;
}

// @target 0x883684bc 0x9c avc_parse_pred_weight_table
void avc_parse_pred_weight_table(u8 *sh)
{
    sh[0x36] = (u8)avc_bits_ue();
    sh[0x37] = (u8)avc_bits_ue();
    avc_parse_pred_weight_list(sh, 0, sh[0x27]);
    if (g_slice[4] == 1 || g_slice[4] == 6) {
        avc_parse_pred_weight_list(sh, 1, sh[0x28]);
    } else {
        s32 i;
        for (i = 0; i < 32; i++) {
            *(u32 *)(sh + 0xbc + i * 4) = 1;
            *(u32 *)(sh + 0x1bc + i * 4) = 0x00010001u;
        }
    }
}

// @target 0x88368558 0x144 avc_parse_dec_ref_pic_marking
void avc_parse_dec_ref_pic_marking(u8 *sh, u32 nal_unit_type)
{
    if ((nal_unit_type & 0xffu) == 5u) {
        sh[0x23c] = (u8)avc_bits_u(1);
        sh[0x23d] = (u8)avc_bits_u(1);
    } else {
        sh[0x23e] = (u8)avc_bits_u(1);
        if (sh[0x23e]) {
            avc_set_error(0x13);
            u8 op;
            do {
                op = (u8)avc_bits_ue();
                sh[0x23f] = op;
                if (op == 1 || op == 3) *(u32 *)(sh + 0x240) = avc_bits_ue();
                if (op == 2)            *(u32 *)(sh + 0x244) = avc_bits_ue();
                if (op == 3 || op == 6) *(u32 *)(sh + 0x248) = avc_bits_ue();
                if (op == 4)            *(u32 *)(sh + 0x24c) = avc_bits_ue();
            } while (op != 0);
        }
    }
}

// @target 0x8836869c 0x2cc avc_parse_sei
s32 avc_parse_sei(u8 *sei_out, u32 option)
{
    avc_clear_error();
    avc_wait_reg(0x350, 6);
    avc_wr(0x350, 1);

    do {
        u32 ptype = 0, b;
        while ((b = avc_bits_u(8)) == 0xffu) ptype += 0xffu;
        ptype += b;
        if (ptype == 0x80u) break;
        u32 psize = 0;
        while ((b = avc_bits_u(8)) == 0xffu) psize += 0xffu;
        psize += b;
        g_avc_sei_bit_cnt = 0;

        s32 ok;
        if (ptype == 1u) {
            ok = avc_parse_sei_pic_timing(sei_out);
        } else {
            if (ptype == 0u) {
                sei_out[0] |= 1;
                *(u32 *)(sei_out + 4) = avc_bits_ue();
                if (g_sps[0x438]) {
                    *(u32 *)(sei_out + 8)   = avc_bits_u((u32)g_sps[0x434] + 1u);
                    *(u32 *)(sei_out + 0xc) = avc_bits_u((u32)g_sps[0x434] + 1u);
                }
                if (g_sps[0x439]) {
                    *(u32 *)(sei_out + 0x10) = avc_bits_u((u32)g_sps[0x434] + 1u);
                    *(u32 *)(sei_out + 0x14) = avc_bits_u((u32)g_sps[0x434] + 1u);
                }
            } else if (ptype == 2u) {
                sei_out[0] |= 8;
                *(u32 *)(sei_out + 0x68) = avc_bits_ue();
                sei_out[0x6c] = (u8)avc_bits_u(1);
                if (sei_out[0x6c] == 0) {
                    u32 cnt = avc_bits_ue() & 0xffu;
                    sei_out[0x6d] = (u8)cnt;
                    if (cnt > 2u) avc_set_error(0x13);
                    u32 i;
                    for (i = 0; i <= cnt; i++) {
                        *(s32 *)(sei_out + 0x70 + i * 4) = avc_bits_se();
                        *(s32 *)(sei_out + 0x7c + i * 4) = avc_bits_se();
                        *(s32 *)(sei_out + 0x88 + i * 4) = avc_bits_se();
                        *(s32 *)(sei_out + 0x94 + i * 4) = avc_bits_se();
                    }
                    *(u32 *)(sei_out + 0xa0) = avc_bits_ue();
                }
            } else if (ptype == 6u) {
                sei_out[0] |= 4;
                *(u32 *)(sei_out + 0x60) = avc_bits_ue();
                sei_out[0x64] = (u8)avc_bits_u(1);
                sei_out[0x65] = (u8)avc_bits_u(1);
                sei_out[0x66] = (u8)avc_bits_u(2);
            } else {
                u32 i;
                for (i = 0; i < psize; i++) avc_bits_u(8);
            }
            ok = (g_avc_error == 0);
        }
        if (!ok) { avc_wr(0x360, 0); return 0; }
        if (g_avc_sei_bit_cnt & 7u) avc_bits_u(8u - (g_avc_sei_bit_cnt & 7u));
    } while (option != 0);

    avc_wr(0x360, 0);
    return 1;
}

// @target 0x88368a0c 0x268 avc_parse_sei_pic_timing
s32 avc_parse_sei_pic_timing(u8 *sei_out)
{
    sei_out[0] |= 2;
    if (g_avc_vui_hrd_present == 1) {
        *(u32 *)(sei_out + 0x18) = avc_bits_u((u32)g_sps[0x435] + 1u);
        *(u32 *)(sei_out + 0x1c) = avc_bits_u((u32)g_sps[0x436] + 1u);
    } else {
        *(u32 *)(sei_out + 0x18) = 0;
        *(u32 *)(sei_out + 0x1c) = 0;
    }
    if (g_sps[0x433] != 0) {
        u8 ps = (u8)avc_bits_u(4);
        sei_out[0x20] = ps;
        s32 nts = g_avc_sei_num_clock_ts[ps];
        s32 i;
        for (i = 0; i < nts; i++) {
            u8 flg = (u8)avc_bits_u(1);
            sei_out[0x21 + i] = flg;
            if (flg) {
                u8 *ts = sei_out + 0x24 + i * 0x14;
                ts[0] = (u8)avc_bits_u(2);
                ts[1] = (u8)avc_bits_u(1);
                ts[2] = (u8)avc_bits_u(5);
                ts[3] = (u8)avc_bits_u(1);
                ts[4] = (u8)avc_bits_u(1);
                ts[5] = (u8)avc_bits_u(1);
                ts[6] = (u8)avc_bits_u(8);
                if (ts[3] != 0) {
                    ts[7] = (u8)avc_bits_u(6);
                    ts[8] = (u8)avc_bits_u(6);
                    ts[9] = (u8)avc_bits_u(5);
                } else {
                    ts[10] = (u8)avc_bits_u(1);
                    if (ts[10]) {
                        ts[7] = (u8)avc_bits_u(6);
                        ts[11] = (u8)avc_bits_u(1);
                        if (ts[11]) {
                            ts[8] = (u8)avc_bits_u(6);
                            ts[12] = (u8)avc_bits_u(1);
                            if (ts[12]) ts[9] = (u8)avc_bits_u(5);
                        }
                    }
                }
                u32 to_len = g_sps[0x437];
                if (to_len != 0) {
                    u32 sign = avc_bits_u(1);
                    u32 mag  = avc_bits_u(to_len - 1u);
                    *(s32 *)(sei_out + 0x34 + i * 0x14) = sign ? -(s32)mag : (s32)mag;
                }
            }
        }
    }
    return g_avc_error == 0;
}

// @target 0x88368e24 0x140 avc_parse_pred_weight_list
void avc_parse_pred_weight_list(u8 *sh, s32 list_id, s32 max_idx)
{
    u32 def_luma = (sh[0x36] == 7) ? 0x7fu : (1u << (sh[0x36] & 31u));
    u32 def_chr  = (sh[0x37] == 7) ? 0x7f007fu : (0x00010001u << (sh[0x37] & 31u));
    u32 *chr_p = (u32 *)(sh + 0x13c + list_id * 0x80);
    s32 i;
    for (i = 0; i <= max_idx; i++, chr_p++) {
        u8 flg = (u8)avc_bits_u(1);
        sh[0x38 + list_id] = flg;
        if (!flg) {
            chr_p[-0x40] = def_luma;
        } else {
            u32 w = (u32)avc_bits_se() & 0xffu;
            u32 o = (u32)avc_bits_se() & 0xffu;
            chr_p[-0x40] = (o << 8) | w;
        }
        flg = (u8)avc_bits_u(1);
        sh[0x3a + list_id] = flg;
        if (!flg) {
            *chr_p = def_chr;
        } else {
            u32 w0 = (u32)avc_bits_se() & 0xffu;
            u32 o0 = (u32)avc_bits_se() & 0xffu;
            u32 w1 = (u32)avc_bits_se() & 0xffu;
            u32 o1 = (u32)avc_bits_se() & 0xffu;
            *chr_p = (o1 << 24) | (w1 << 16) | (o0 << 8) | w0;
        }
    }
}
