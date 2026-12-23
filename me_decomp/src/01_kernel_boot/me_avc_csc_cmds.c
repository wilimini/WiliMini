#include "me_types.h"

extern int me_bus_clk_enable(void);
extern int me_bus_clk_disable(void);
extern int me_avc_clk_enable(void);
extern int me_avc_clk_disable(void);
extern int me_avc_bus_enable(void);
extern int me_avc_bus_disable(void);
extern int me_apply_clock_profile(u32 profile);
extern void *me_heap_alloc(u32 size);
extern int me_heap_free(void *ptr);
extern void me_dcache_wb_inv_range(void *addr, u32 size); /* @ 0x8838bc38 */
extern void me_dcache_inv_range(void *addr, u32 size);    /* @ 0x8838bcbc */

extern int peq_stage1_process(void *st, void *in_buf, void *tmp_buf); /* @ 0x8834e120 */
extern int peq_stage2_process(void *st, void *in_buf, void *out_buf); /* @ 0x8834ce28 */

extern u32 avc_calc_workbuf_size(u32 a2, u32 a3); /* @ 0x8836582c */
extern int avc_init_workbuf(void *ctx, u32 flag, u32 buf, u32 a2, u32 a3); /* @ 0x88365854 */
extern int avc_decoder_open(void *ctx, u32 a1, u32 a2, u32 a3, u32 t0, u32 mode); /* @ 0x88365788 */
extern int avc_decoder_close(void *ctx); /* @ 0x88365740 */
extern int avc_decode_frame(void *ctx, u32 a1, u32 a2, void *out_info, void *out_pics, u32 a5, u32 flags); /* @ 0x883655cc */
extern int avc_copy_sei_info(void *ctx, void *dst); /* @ 0x88365908 */
extern int avc_get_crop_info(void *ctx, void *dst); /* @ 0x88365954 */

typedef struct AvcOutInfo {
    u32 pad00[8];
    u32 num_pics; /* +0x20 */
    u32 pad24;    /* total 0x28 = 40 bytes */
} AvcOutInfo;

typedef struct AvcOutPic {
    u32 pad00[9];
    void *sei_top; /* +0x24 */
    void *sei_bot; /* +0x28 */
} AvcOutPic; /* 0x2c = 44 bytes */

// @target 0x88300708 0x218 me_cmd_avc_decode
int me_cmd_avc_decode(void *ctx, u32 a1, u32 a2, AvcOutInfo *out_info,
                      AvcOutPic *out_pics, void *extra_info, u32 flags, AvcOutPic *cur_pic)
{
    u32 want_sei = flags & 0x80000000u;
    u32 rem = flags - want_sei;
    u32 want_crop = rem & 0x40000000u;
    u32 dec_flags = rem - want_crop;

    me_avc_clk_enable();
    me_avc_bus_enable();

    int ret = avc_decode_frame(ctx, a1, a2, out_info, out_pics, (u32)extra_info, dec_flags);
    if (ret == 1) {
        me_avc_clk_disable();
        me_avc_bus_disable();

        u32 i;
        for (i = 0; i < out_info->num_pics; i++) {
            if (out_pics[i].sei_top != NULL) {
                me_dcache_wb_inv_range(out_pics[i].sei_top, 164);
            }
            if (out_pics[i].sei_bot != NULL) {
                me_dcache_wb_inv_range(out_pics[i].sei_bot, 164);
            }
        }
        me_dcache_wb_inv_range(out_pics, out_info->num_pics * sizeof(AvcOutPic));

        if (want_sei != 0 && cur_pic->sei_top != NULL) {
            ret = avc_copy_sei_info(ctx, cur_pic->sei_top);
            if (ret == 1) {
                me_dcache_wb_inv_range(cur_pic->sei_top, 164);
            }
        }
        if (want_crop != 0 && cur_pic->sei_bot != NULL) {
            ret = avc_get_crop_info(ctx, cur_pic->sei_bot);
            if (ret == 1) {
                me_dcache_wb_inv_range(cur_pic->sei_bot, 16);
            }
        }
    } else {
        register u32 one __asm__("$2") = 1;
        __asm__ volatile(".word 0xb0e20000" :: "r"(one) : "memory");
        me_avc_clk_disable();
        me_avc_bus_disable();
    }

    {
        register u32 one __asm__("$2") = 1;
        __asm__ volatile(".word 0xb0e20000" :: "r"(one) : "memory");
    }
    me_avc_clk_enable();
    me_avc_bus_enable();
    me_avc_clk_disable();
    me_avc_bus_disable();

    me_dcache_wb_inv_range(extra_info, 100);
    me_dcache_wb_inv_range(out_info, 40);
    __asm__ volatile(".word 0xb0e00000" ::: "memory");
    return ret;
}

extern void *g_avc_workbuf; /* @ 0x003d0448 */

typedef struct PeqCmdCtx {
    s32 num_samples;
    s32 in_stride;
    s32 out_stride;
    u32 pad0c;
    u8  stage2_state[0x270];
    u8  stage1_state[1];
} PeqCmdCtx;

// @target 0x88300618 0xf0 me_cmd_peq_process
int me_cmd_peq_process(PeqCmdCtx *ctx, void *in_buf, void *out_buf, int do_stage1)
{
    u8 stack_buf[8192 + 64];
    void *aligned = (void *)(((u32)stack_buf + 63u) & ~63u);

    ctx = (PeqCmdCtx *)((u32)ctx & 0x9fffffffu);
    in_buf = (void *)((u32)in_buf & 0x9fffffffu);
    out_buf = (void *)((u32)out_buf & 0x9fffffffu);

    me_bus_clk_enable();
    if (do_stage1 != 0) {
        int r1 = peq_stage1_process(ctx->stage1_state, in_buf, aligned);
        me_dcache_wb_inv_range(in_buf, (u32)(ctx->num_samples * ctx->in_stride));
        in_buf = aligned;
        if (r1 < 0) {
            return r1;
        }
    }

    int r2 = peq_stage2_process(ctx->stage2_state, in_buf, out_buf);
    me_bus_clk_disable();
    me_dcache_wb_inv_range(out_buf, (u32)(ctx->num_samples * ctx->out_stride));
    me_dcache_inv_range(in_buf, (u32)(ctx->num_samples * ctx->in_stride));
    return r2;
}

// @target 0x88300920 0x28 me_cmd_avc_set_edram_clock
int me_cmd_avc_set_edram_clock(u32 profile)
{
    MMIO32(0xbfc00714) = profile;
    return me_apply_clock_profile(profile);
}

// @target 0x88300948 0x54 me_cmd_avc_hw_reset
int me_cmd_avc_hw_reset(void)
{
    register u32 one __asm__("$2") = 1;
    __asm__ volatile(".word 0xb0e20000" :: "r"(one) : "memory");
    me_avc_clk_enable();
    me_avc_bus_enable();
    me_avc_clk_disable();
    me_avc_bus_disable();
    volatile int i;
    for (i = 99; i >= 0; i--) {
    }
    __asm__ volatile(".word 0xb0e00000" ::: "memory");
    return 0;
}

// @target 0x8830099c 0x108 me_cmd_avc_open
int me_cmd_avc_open(void *ctx, u32 a1, u32 a2, u32 a3, u32 t0, u32 t1)
{
    u32 mode = (t1 & 0xffu) ? 3u : 0u;
    u32 sz = avc_calc_workbuf_size(a2, a3);
    void *buf = me_heap_alloc(sz);
    g_avc_workbuf = buf;
    if (buf == NULL) {
        return (int)0x80000022;
    }
    int r = avc_init_workbuf(ctx, 1, (u32)buf | 0x80000000u, a2, a3);
    if (r != 1) {
        me_heap_free(g_avc_workbuf);
        g_avc_workbuf = NULL;
        return r;
    }
    return avc_decoder_open(ctx, a1, a2, a3, t0, mode);
}

// @target 0x88300aa4 0x4c me_cmd_avc_close
int me_cmd_avc_close(void *ctx)
{
    int r = avc_decoder_close(ctx);
    if (g_avc_workbuf != NULL) {
        me_heap_free(g_avc_workbuf);
        g_avc_workbuf = NULL;
    }
    return r;
}

typedef struct AvcCscParams {
    u32 width;
    u32 height;
    u32 flags;
    void *y_even_top;
    void *y_even_bot;
    void *c_even_top;
    void *c_even_bot;
    void *y_odd_top;
    void *y_odd_bot;
    void *c_odd_top;
    void *c_odd_bot;
    u32 out_rgba0;
    u32 out_rgba1;
    u32 out_rgba2;
} AvcCscParams;

extern int csc_run_ycbcr_to_rgba(AvcCscParams *p); /* @ 0x88301054 */
int csc_calc_plane_sizes(u32 width, u32 height, u32 *out_even, u32 *out_odd);

// @target 0x88300af0 0x118 me_cmd_avc_csc
int me_cmd_avc_csc(AvcCscParams *p)
{
    u32 sz_even, sz_odd;
    csc_calc_plane_sizes(p->width, p->height, &sz_even, &sz_odd);

    me_dcache_inv_range(p->y_even_top, sz_even);
    me_dcache_inv_range(p->y_even_bot, sz_even);
    me_dcache_inv_range(p->c_even_top, sz_even >> 1);
    me_dcache_inv_range(p->c_even_bot, sz_even >> 1);
    me_dcache_inv_range(p->y_odd_top, sz_odd);
    me_dcache_inv_range(p->y_odd_bot, sz_odd);
    me_dcache_inv_range(p->c_even_top, sz_odd >> 1);
    me_dcache_inv_range(p->c_odd_bot, sz_odd >> 1);

    p->out_rgba0 |= (u32)((((s32)p->out_rgba0 >> 31) + 2) << 29);
    p->out_rgba1 |= (u32)((((s32)p->out_rgba1 >> 31) + 2) << 29);
    p->out_rgba2 |= (u32)((((s32)p->out_rgba2 >> 31) + 2) << 29);

    int r = csc_run_ycbcr_to_rgba(p);
    me_dcache_wb_inv_range(p, sizeof(AvcCscParams));
    return r;
}

// @target 0x88300c08 0x5c csc_calc_plane_sizes
int csc_calc_plane_sizes(u32 width, u32 height, u32 *out_even, u32 *out_odd)
{
    u32 has_odd_mb = (width >> 4) & 1u;
    u32 w32 = (width >> 5) << 5;
    u32 h_half = (height & ~0xfu) >> 1;

    if (has_odd_mb != 0) {
        *out_even = ((w32 + 32u) >> 1) * h_half;
        *out_odd = (w32 >> 1) * h_half;
    } else {
        u32 sz = ((width >> 5) << 4) * h_half;
        *out_even = sz;
        *out_odd = sz;
    }
    return 0;
}
