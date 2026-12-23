#include "me_avc_hw.h"

extern void avc_ctx_construct(void *ctx);
extern void avc_clear_error(void);
extern void avc_set_error(u32 code);
extern void avc_set_mbinfo_enabled(u8 en);
extern void avc_set_max_mbs(u32 mbs);
extern void avc_bind_linebuf_pool(void *ctx, AvcEdramPoolEntry *tbl);
extern int  avc_pool_manager_check_free(void);
extern int  avc_pool_manager_init(AvcEdramPoolEntry *tbl);
extern void avc_pool_adjust_split(u32 id, u32 a1, u32 a2, u32 a3);
extern void avc_pool_query_stats(u32 pool_id, void *out);

extern void *g_avc_ctx;                  /* @ 0x003d0460 */
extern u32   g_avc_error;
extern AvcSps g_sps;
extern AvcEdramPoolEntry g_avc_init_pool_table[]; /* @ 0x003ce774 */
extern AvcEdramPoolEntry g_avc_pool_table[];      /* @ 0x003ce7ec */
extern u32   g_avc_mbinfo_stride0;       /* @ 0x003d2f4c */
extern u32   g_avc_mbinfo_stride1;       /* @ 0x003d2f50 */
extern u32   g_avc_mbinfo_stride2;       /* @ 0x003d2f54 */

// @target 0x88365f70 0x50 avc_claim_global_ctx
void *avc_claim_global_ctx(void *ctx_mem)
{
    if (g_avc_ctx != NULL) {
        return NULL;
    }
    if (ctx_mem != NULL) {
        avc_ctx_construct(ctx_mem);
    }
    g_avc_ctx = ctx_mem;
    return ctx_mem;
}

// @target 0x88365fc0 0x14 avc_get_edram_req
void avc_get_edram_req(u32 *out)
{
    out[0] = 0x0020c000u;
    out[1] = 0;
}

// @target 0x88365fd4 0x104 avc_ctx_init
int avc_ctx_init(u8 *ctx, u32 edram_base)
{
    avc_clear_error();
    avc_set_mbinfo_enabled(0);
    avc_set_max_mbs(0);
    avc_bind_linebuf_pool(ctx, g_avc_init_pool_table);
    avc_bind_linebuf_pool(ctx, g_avc_pool_table);
    if (avc_pool_manager_check_free() == 0) {
        return 0;
    }
    if (avc_pool_manager_init(g_avc_init_pool_table) == 0) {
        return 0;
    }
    *(u32 *)(ctx + 0x8300) = edram_base;
    *(u32 *)(ctx + 0x82f0) = 0x100u;
    *(u32 *)(ctx + 0x82ec) = 0x200u;
    *(u32 *)(ctx + 0x82f4) = 0x300u;
    *(u32 *)(ctx + 0x82e8) = 0;
    g_avc_mbinfo_stride0 = 0x00006540u;
    g_avc_mbinfo_stride1 = 0x0000ca80u;
    g_avc_mbinfo_stride2 = 0x0000e3d0u;
    return (g_avc_error == 0) ? 1 : 0;
}

// @target 0x88366644 0x1c0 avc_alloc_dpb_edram
int avc_alloc_dpb_edram(u8 *ctx, AvcDpbSizeOut *size_out, u32 width, u32 height,
                        u32 max_refs, u32 edram_mode_flag)
{
    u32 mb_w = (width + 15u) >> 4;
    u32 slots = max_refs * 2u + 2u;
    if (avc_pool_manager_check_free() == 0) {
        return -8;
    }
    if (slots >= 9u) {
        return -5;
    }

    u32 area = (mb_w + (mb_w & 1u)) * height;
    u32 y_field = ((area & 0x0fffffffu) * 8u + 0x3ffu) & ~0x3ffu;
    u32 c_field = ((area & 0x0fffffffu) * 4u + 0x3ffu) & ~0x3ffu;

    ctx[0x8314] = (u8)max_refs;
    *(u32 *)(ctx + 0x8310) = y_field;

    u32 total = (y_field + c_field) * slots + 0x4000u;
    if ((edram_mode_flag == 0 && total > 0x00200000u) || total > 0x00400000u) {
        return -5;
    }

    size_out->total_bytes = total;
    size_out->split_flag = 0;

    AvcEdramPoolEntry *p_y = g_avc_pool_table;
    while (p_y->id != 2u) {
        p_y++;
    }
    p_y->num_slots = slots;
    p_y->step_units = y_field >> 4;

    AvcEdramPoolEntry *p_c = g_avc_pool_table;
    while (p_c->id != 3u) {
        p_c++;
    }
    u32 c_step = c_field >> 4;
    p_c->num_slots = slots;
    p_c->base_units = (y_field >> 4) * slots + 0x400u;
    p_c->step_units = c_step;

    if (avc_pool_manager_init(g_avc_pool_table) == 0) {
        return -8;
    }
    if (size_out->split_flag != 0) {
        avc_pool_adjust_split(3, 0x40000u - c_step, 0x40000u, c_step);
    }
    ctx[0x206f] = (u8)max_refs;
    *(u32 *)(ctx + 0x8304) = edram_mode_flag;
    return 1;
}

// @target 0x88366804 0x58 avc_copy_sei_info
int avc_copy_sei_info(u8 *ctx, u32 *out_a4)
{
    const u32 *src = *(const u32 **)(ctx + 0x8308);
    if (src == NULL) {
        return -7;
    }
    const u32 *end = src + 40;
    do {
        out_a4[0] = src[0];
        out_a4[1] = src[1];
        out_a4[2] = src[2];
        out_a4[3] = src[3];
        src += 4;
        out_a4 += 4;
    } while (src != end);
    *out_a4 = *src;
    return 1;
}

// @target 0x8836685c 0x108 avc_set_mbinfo_buf
int avc_set_mbinfo_buf(u8 *ctx, int enable, u32 buf, u32 width, u32 height)
{
    if (enable == 0) {
        avc_set_mbinfo_enabled(0);
        avc_set_max_mbs(0);
        return 1;
    }
    u32 mbs = (width >> 4) * (height >> 4);
    if (mbs < 1350u) {
        mbs <<= 1;
    }
    avc_set_max_mbs(mbs);
    AvcEdramPoolEntry *p = g_avc_pool_table;
    while (p->id != 4u) {
        p++;
    }
    p->step_units = mbs * 0x28u;
    p->base_units = buf;
    if (avc_pool_manager_check_free() == 0) {
        return -8;
    }
    if (avc_pool_manager_init(g_avc_pool_table) == 0) {
        return -8;
    }
    g_avc_mbinfo_stride0 = (mbs & 0x07ffffffu) << 4;
    g_avc_mbinfo_stride1 = mbs * 0x20u;
    g_avc_mbinfo_stride2 = g_avc_mbinfo_stride1 + ((mbs & 0x1fffffffu) << 2);
    avc_set_mbinfo_enabled(1);
    return 1;
}

// @target 0x88366964 0x14 avc_set_option
int avc_set_option(u8 *ctx, u32 value)
{
    *(u32 *)(ctx + 0x830c) = value;
    return 1;
}

// @target 0x88366978 0x58 avc_get_crop_rect
int avc_get_crop_rect(void *ctx, s32 *out_rect4)
{
    u32 mult_v = (2u - (u32)g_sps.frame_mbs_only_flag) * 2u;
    out_rect4[0] = (s32)(g_sps.frame_crop_left_offset << 1);
    out_rect4[1] = (s32)(g_sps.frame_crop_right_offset << 1);
    out_rect4[2] = (s32)(g_sps.frame_crop_top_offset * mult_v);
    out_rect4[3] = (s32)(g_sps.frame_crop_bottom_offset * mult_v);
    return 1;
}

// @target 0x883669d0 0x0c avc_get_last_error
u32 avc_get_last_error(void)
{
    return g_avc_error;
}

// @target 0x883669dc 0x34 avc_get_pool_stats
void *avc_get_pool_stats(u8 *ctx, u32 pool_id)
{
    avc_pool_query_stats(pool_id, ctx + 0x8320);
    return ctx + 0x8320;
}

// @target 0x88366a10 0x08 avc_stub_return_zero
int avc_stub_return_zero(void)
{
    return 0;
}

// @target 0x88366be8 0x68 avc_on_new_sps
void avc_on_new_sps(u8 *ctx)
{
    *(u32 *)(ctx + 0x82c8) = g_sps.pic_width_in_mbs_minus1 * 16u + 16u;
    u32 h = g_sps.pic_height_in_map_units_minus1 * 16u + 16u;
    *(u32 *)(ctx + 0x82d0) = g_sps.frame_crop_left_offset;
    *(u32 *)(ctx + 0x82d4) = g_sps.frame_crop_right_offset;
    *(u32 *)(ctx + 0x82d8) = g_sps.frame_crop_top_offset;
    *(u32 *)(ctx + 0x82dc) = g_sps.frame_crop_bottom_offset;
    *(u32 *)(ctx + 0x82cc) = h << (1u - g_sps.frame_mbs_only_flag);
}

// @target 0x88366c50 0x44 avc_fill_output_dimensions
void avc_fill_output_dimensions(u8 *ctx, u32 *out)
{
    out[2] = *(u32 *)(ctx + 0x82c8);
    out[3] = *(u32 *)(ctx + 0x82cc);
    out[4] = *(u32 *)(ctx + 0x82d0);
    out[5] = *(u32 *)(ctx + 0x82d4);
    out[6] = *(u32 *)(ctx + 0x82d8);
    out[7] = *(u32 *)(ctx + 0x82dc);
}

// @target 0x88366eb8 0x5c avc_check_resources
int avc_check_resources(u8 *ctx)
{
    u32 w = *(u32 *)(ctx + 0x82c8);
    u32 h = *(u32 *)(ctx + 0x82cc);
    u32 need = (((((w + 31u) >> 5) * h) & 0x07ffffffu) * 16u + 0x3ffu) & ~0x3ffu;
    if (need > *(u32 *)(ctx + 0x8310)) {
        return 0;
    }
    return g_sps.num_ref_frames <= ctx[0x8314];
}

// @target 0x88366f14 0x50 avc_au_addr_ok
int avc_au_addr_ok(u8 *ctx, u32 au_addr)
{
    u32 base = *(u32 *)(ctx + 0x8300) & 0x0fffffffu;
    if (au_addr < 0x00400000u || (au_addr >= base && au_addr < base + 0x00400000u)) {
        return 1;
    }
    return 0;
}

// @target 0x883670a8 0x6c avc_stream_dma_start
void avc_stream_dma_start(u32 src, u32 len16, u32 flags)
{
    int i = 0x1000;
    do {
        if ((AVC_RD(0x0200) & 1u) != 0) {
            goto ready;
        }
        i--;
    } while (i != 0);
    avc_set_error(0xd);
ready:
    AVC_WR(0x0200, src);
    AVC_WR(0x0201, len16);
    AVC_WR(0x0202, flags);
    AVC_WR0(0x0203);
}

// @target 0x88367114 0xf0 avc_write_dpb_and_buf_regs
void avc_write_dpb_and_buf_regs(const AvcPicBufs *out_pic, const AvcPicBufs *line_bufs,
                                u32 y_base, u32 y_step, u32 c_base, u32 c_step)
{
    int i = 0x1000;
    do {
        if ((AVC_RD(0x0400) & 1u) != 0) {
            goto ready;
        }
        i--;
    } while (i != 0);
    avc_set_error(10);
ready:
    AVC_WR(0x0403, y_base);
    AVC_WR(0x0404, y_step);
    AVC_WR(0x0405, c_base);
    AVC_WR(0x0406, c_step);
    AVC_WR(0x0413, line_bufs->y_even);
    AVC_WR(0x0414, line_bufs->y_odd);
    AVC_WR(0x0415, line_bufs->c_even);
    AVC_WR(0x0416, line_bufs->c_odd);
    AVC_WR(0x0417, out_pic->y_even);
    AVC_WR(0x0418, out_pic->y_odd);
    AVC_WR(0x0419, out_pic->c_even);
    AVC_WR(0x041a, out_pic->c_odd);
    AVC_WR0(0x0430);
    AVC_WR0(0x0431);
    AVC_WR0(0x0432);
    AVC_WR0(0x0433);
    AVC_WR0(0x0434);
    AVC_WR0(0x0436);
    AVC_WR0(0x0437);
    AVC_WR0(0x0438);
}
