#include "me_types.h"

extern int  me_dcache_invalidate_range(void *addr, u32 size);
extern void vme_wait_interrupt(u32 mask);
extern void jpeg_csc_vme_hw_1d128(void *ctx, s32 row);
extern void jpeg_csc_vme_hw_1d334(void *ctx, s32 row);
extern void jpeg_csc_vme_hw_1d5e4(void *ctx, s32 row);

typedef struct JpegCscCtx {
    u8   flag00;       /* +0x00 */
    s8   mode;         /* +0x01 */
    s16  width_s16;    /* +0x02 */
    void *rgba_out;    /* +0x04 */
    u32  stride_out;   /* +0x08 */
    s32  height;       /* +0x0c */
    s32  pad_width;    /* +0x10 */
    u32  y_plane;      /* +0x14 */
    s32  y_stride;     /* +0x18 */
    u32  cb_plane;     /* +0x1c */
    s32  cb_stride;    /* +0x20 */
    u32  cr_plane;     /* +0x24 */
    s32  cr_stride;    /* +0x28 */
    u32  pad2c[5];     /* total 0x40 */
} JpegCscCtx;

s32 jpeg_csc_row_step(JpegCscCtx *ctx, s32 row, s32 mode);

// @target 0x8831cf14 0xdc me_cmd_jpeg_csc_init
u32 me_cmd_jpeg_csc_init(JpegCscCtx *ctx, void *rgba_out, u32 ycbcr_in,
                         s32 width, s32 height, u32 mode, u8 flag00, u32 stride_out)
{
    u32 m = mode & 0xfu;
    u32 v_sub = mode & 3u;
    u32 h_shift = (m >> 2) - 1u;

    if (m == 5u) {
        mode = 5u;
    } else if (m < 5u || (m - 9u) > 1u) {
        return ~0u;
    }

    s32 area = width * height;
    s32 c_stride = width >> (h_shift & 0x1fu);

    ctx->stride_out = stride_out;
    ctx->flag00 = flag00;
    ctx->mode = (s8)mode;
    ctx->width_s16 = (s16)width;
    ctx->pad_width = (width % 1024) - 1024;
    ctx->cr_plane = ycbcr_in + (u32)area + ((u32)area >> ((h_shift + (v_sub - 1u)) & 0x1fu));
    ctx->cr_stride = c_stride;
    ctx->rgba_out = rgba_out;
    ctx->height = height;
    ctx->y_plane = ycbcr_in;
    ctx->cb_plane = ycbcr_in + (u32)area;
    ctx->y_stride = width;
    ctx->cb_stride = c_stride;

    me_dcache_invalidate_range(rgba_out, (u32)(area * 4));
    return mode;
}

// @target 0x8831cff0 0x60 jpeg_csc_row_step
s32 jpeg_csc_row_step(JpegCscCtx *ctx, s32 row, s32 mode)
{
    if (mode < 0) {
        jpeg_csc_vme_hw_1d5e4(ctx, row);
        jpeg_csc_vme_hw_1d128(ctx, row);
    } else {
        jpeg_csc_vme_hw_1d334(ctx, row);
    }
    return (ctx->height - row) - 1;
}

// @target 0x8831d050 0x6c me_cmd_jpeg_csc_a
void me_cmd_jpeg_csc_a(void *rgba_out, u32 ycbcr_in, u32 wh_packed, u32 stride_out, u32 mode)
{
    JpegCscCtx ctx;
    s32 row = 0;
    me_cmd_jpeg_csc_init(&ctx, rgba_out, ycbcr_in,
                         (s32)(wh_packed >> 16), (s32)(wh_packed & 0xffffu),
                         mode, 0, stride_out);
    while (jpeg_csc_row_step(&ctx, row, (s32)ctx.mode) > 0) {
        row++;
    }
}

// @target 0x8831d0bc 0x6c me_cmd_jpeg_csc_b
s32 me_cmd_jpeg_csc_b(JpegCscCtx *ctx, s32 start_row, s32 mode)
{
    s32 i;
    for (i = 0; i < 16; i++) {
        s32 rem = jpeg_csc_row_step(ctx, start_row + i, mode);
        if (rem < 1) {
            return rem;
        }
    }
    return 1;
}

// @target 0x8831def8 0x14 me_fabsf
u32 me_fabsf(u32 bits)
{
    return bits & 0x7fffffffu;
}

// @target 0x88320074 0x20 me_copysignf
u32 me_copysignf(u32 mag_bits, u32 sign_bits)
{
    return (mag_bits & 0x7fffffffu) | (sign_bits & 0x80000000u);
}

// @target 0x883209b4 0x1c vme_wait_dma
void vme_wait_dma(void)
{
    vme_wait_interrupt(0x200);
}

// @target 0x883209d0 0x1c vme_wait_dsp
void vme_wait_dsp(void)
{
    vme_wait_interrupt(0x800);
}

// @target 0x883209ec 0x1c vme_wait_irq12
void vme_wait_irq12(void)
{
    vme_wait_interrupt(0x1000);
}
