#include "me_types.h"

typedef struct AvcDetileParams {
    u32 width;       /* +0x00 */
    u32 height;      /* +0x04 */
    u32 frame_mode;  /* +0x08 (0 = interleaved stride 2, nonzero = split field stride 1) */
    u32 y_even_top;  /* +0x0c */
    u32 y_even_bot;  /* +0x10 */
    u32 c_even_top;  /* +0x14 */
    u32 c_even_bot;  /* +0x18 */
    u32 y_odd_top;   /* +0x1c */
    u32 y_odd_bot;   /* +0x20 */
    u32 c_odd_top;   /* +0x24 */
    u32 c_odd_bot;   /* +0x28 */
    u32 out_y;       /* +0x2c */
    u32 out_cb;      /* +0x30 */
    u32 out_cr;      /* +0x34 */
} AvcDetileParams;

extern const u32 g_detile_pad_y[4]; /* @ 0x003ceecc..0x003ceed8 */
extern const u32 g_detile_pad_c[4]; /* @ 0x003ceedc..0x003ceee8 */

// @target 0x88300c64 0x158 avc_detile_luma
void avc_detile_luma(AvcDetileParams *p, u32 src_addr, s32 num_cols,
                     s32 is_odd_col, s32 is_bot_field, s32 row_step, u32 pad_extra)
{
    u32 stride = (u32)row_step * p->width;
    u32 field_off = 0;
    if (row_step == 1) {
        if (is_bot_field == 1) {
            field_off = (p->width * p->height) >> 1;
        }
        is_bot_field = 0;
    }

    s32 col;
    for (col = 0; col < num_cols; col++) {
        const u32 *src = (const u32 *)(src_addr + (((u32)col * p->height) & 0x0fffffffu) * 8u);
        u32 *dst = (u32 *)(p->out_y + (u32)is_bot_field * p->width + (u32)(is_odd_col << 4) + (u32)(col * 32) + field_off);
        u32 rows = p->height >> 1;
        u32 r;
        for (r = 0; r < rows; r++) {
            dst[0] = src[0];
            dst[1] = src[1];
            dst[2] = src[2];
            dst[3] = src[3];
            src += 4;
            dst = (u32 *)((u8 *)dst + stride);
        }
    }

    if (is_odd_col == 1 && (pad_extra & 1u) != 0) {
        u32 *dst = (u32 *)(p->out_y + (u32)is_bot_field * p->width + (u32)(num_cols * 32) + 16u + field_off);
        u32 rows = p->height >> 1;
        u32 r;
        for (r = 0; r < rows; r++) {
            dst[0] = g_detile_pad_y[0];
            dst[1] = g_detile_pad_y[1];
            dst[2] = g_detile_pad_y[2];
            dst[3] = g_detile_pad_y[3];
            dst = (u32 *)((u8 *)dst + stride);
        }
    }
}

static inline u32 pack_even_bytes(u32 w0, u32 w1)
{
    u32 lo0 = w0 & 0x00ff00ffu;
    u32 lo1 = w1 & 0x00ff00ffu;
    return (((lo1 & 0x00ff0000u) | ((lo1 & 0xffu) << 8)) << 8) |
           (((lo0 & 0x00ff0000u) | ((lo0 & 0xffu) << 8)) >> 8);
}

static inline u32 pack_odd_bytes(u32 w0, u32 w1)
{
    return ((w1 & 0xff000000u) | ((w1 & 0xff00u) << 8)) |
           (((w0 & 0xff000000u) | ((w0 & 0xff00u) << 8)) >> 16);
}

// @target 0x88300dbc 0x298 avc_detile_chroma
void avc_detile_chroma(AvcDetileParams *p, u32 src_addr, s32 num_cols,
                       s32 is_odd_col, s32 is_bot_field, s32 row_step, u32 pad_extra)
{
    u32 stride = ((u32)row_step * p->width) >> 1;
    u32 field_off = 0;
    if (row_step == 1) {
        if (is_bot_field == 1) {
            field_off = ((p->width >> 1) * (p->height >> 1)) >> 1;
        }
        is_bot_field = 0;
    }

    s32 col;
    for (col = 0; col < num_cols; col++) {
        u32 base = (((u32)is_bot_field * p->width) >> 1) + (u32)(is_odd_col << 3) + (u32)(col * 16) + field_off;
        u32 *dst_cb = (u32 *)(p->out_cb + base);
        u32 *dst_cr = (u32 *)(p->out_cr + base);
        const u32 *src = (const u32 *)(src_addr + (((u32)col * p->height) & 0x0fffffffu) * 4u);
        u32 rows = p->height >> 2;
        u32 r;
        for (r = 0; r < rows; r++) {
            u32 w0 = src[0], w1 = src[1], w2 = src[2], w3 = src[3];
            src += 4;
            dst_cb[0] = pack_even_bytes(w0, w1);
            dst_cr[0] = pack_odd_bytes(w0, w1);
            dst_cb[1] = pack_even_bytes(w2, w3);
            dst_cr[1] = pack_odd_bytes(w2, w3);
            dst_cb = (u32 *)((u8 *)dst_cb + stride);
            dst_cr = (u32 *)((u8 *)dst_cr + stride);
        }
    }

    if (is_odd_col == 1 && (pad_extra & 1u) != 0) {
        u32 base = (((u32)is_bot_field * p->width) >> 1) + (u32)(num_cols * 16) + 8u + field_off;
        u32 *dst_cb = (u32 *)(p->out_cb + base);
        u32 *dst_cr = (u32 *)(p->out_cr + base);
        u32 rows = p->height >> 2;
        u32 r;
        for (r = 0; r < rows; r++) {
            u32 w0 = g_detile_pad_c[0], w1 = g_detile_pad_c[1];
            u32 w2 = g_detile_pad_c[2], w3 = g_detile_pad_c[3];
            dst_cb[0] = pack_even_bytes(w0, w1);
            dst_cr[0] = pack_odd_bytes(w0, w1);
            dst_cb[1] = pack_even_bytes(w2, w3);
            dst_cr[1] = pack_odd_bytes(w2, w3);
            dst_cb = (u32 *)((u8 *)dst_cb + stride);
            dst_cr = (u32 *)((u8 *)dst_cr + stride);
        }
    }
}

// @target 0x88301054 0x180 avc_detile_yuv420
int avc_detile_yuv420(AvcDetileParams *p)
{
    u32 w = p->width;
    s32 row_step = (p->frame_mode != 0) ? 1 : 2;
    s32 odd_cols = (s32)(w >> 5);
    s32 even_cols = odd_cols + (s32)((w >> 4) & 1u);
    u32 pad_extra = (((w >> 4) & 7u) == 7u) ? 1u : 0u;
    if (pad_extra != 0) {
        p->width = w + 16u;
    }

    avc_detile_luma(p, p->y_even_top, even_cols, 0, 0, row_step, pad_extra);
    avc_detile_luma(p, p->y_odd_top,  odd_cols,  1, 0, row_step, pad_extra);
    avc_detile_luma(p, p->y_even_bot, even_cols, 0, 1, row_step, pad_extra);
    avc_detile_luma(p, p->y_odd_bot,  odd_cols,  1, 1, row_step, pad_extra);

    avc_detile_chroma(p, p->c_even_top, even_cols, 0, 0, row_step, pad_extra);
    avc_detile_chroma(p, p->c_odd_top,  odd_cols,  1, 0, row_step, pad_extra);
    avc_detile_chroma(p, p->c_even_bot, even_cols, 0, 1, row_step, pad_extra);
    avc_detile_chroma(p, p->c_odd_bot,  odd_cols,  1, 1, row_step, pad_extra);
    return 0;
}
