#include "me_types.h"

extern void me_bus_clk_enable(void);
extern void me_bus_clk_disable(void);
extern void me_vme_bus_enable(void);
extern void me_vme_bus_disable(void);
extern void vme_load_microcode(const void *ucode);
extern void jpeg_csc_helper_209b4(void);
extern void jpeg_csc_helper_209d0(void);
extern void vme_dma_words_a(u32 src, u32 vme_addr, u32 n);
extern void vme_dma_words_b(void *dst, u32 vme_addr, u32 n);
extern void vme_dma_load_d(u32 src, u32 vme_addr, s32 n);
extern void vme_dma_stride_c(u32 dst, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5, u32 a6, u32 a7);
extern void vme_cmd_18_sync(void);
extern void vme_set_ctrl_1c(u32 val);
extern void vme_clear_ctrl_1c(void);

#define VME_REG(off) (*(volatile u32 *)(0x440f0000U + (off)))

/* @target 0x8831d128 0x20c jpeg_csc_vme_ycbcr_to_rgba_444 */
u32 jpeg_csc_vme_ycbcr_to_rgba_444(u8 *ctx, s32 row) {
    s32 y_stride = *(s32 *)(ctx + 0x18);
    u8 *rgba = *(u8 **)(ctx + 4);
    u32 y_ptr = *(u32 *)(ctx + 0x14) + (u32)(y_stride * row);
    *(u8 **)(ctx + 4) = rgba + *(s32 *)(ctx + 8) * 4;
    u32 width = *(u16 *)(ctx + 2);

    me_bus_clk_enable();
    me_vme_bus_enable();
    vme_load_microcode((const void *)0x003c9a04);
    jpeg_csc_helper_209b4();
    VME_REG(0x804c) = (u32)ctx[0] << 8;

    u8 *in_c = rgba;
    u32 rem = width;
    do {
        u8 *cb_ptr = in_c + 0x400;
        u32 chunk = 0x400;
        if ((s32)rem < 0x400) {
            cb_ptr += *(s32 *)(ctx + 0x10);
            chunk = rem;
        }
        vme_dma_words_a(y_ptr, 0x8000, chunk);
        jpeg_csc_helper_209b4();
        vme_dma_words_a((u32)cb_ptr, 0x8800, chunk);
        jpeg_csc_helper_209b4();
        vme_dma_words_a((u32)in_c, 0x9000, chunk);

        u32 c1 = chunk + 0xffffU;
        u32 c2 = chunk * 2 + 0x1fffeU;
        in_c += 0x1000;
        VME_REG(0x8088) = c1;
        VME_REG(0x80b8) = c1;
        VME_REG(0x80d0) = c1;
        VME_REG(0x8100) = c2;
        VME_REG(0x8118) = c1;
        jpeg_csc_helper_209b4();
        vme_cmd_18_sync();

        if (rem == width) {
            vme_load_microcode((const void *)0x003c9ba8);
            jpeg_csc_helper_209b4();
        }
        rem -= chunk;
        VME_REG(0x8088) = c1;
        VME_REG(0x80a0) = c1;
        VME_REG(0x80d0) = c1;
        VME_REG(0x8100) = c2;
        VME_REG(0x8118) = c1;
        jpeg_csc_helper_209d0();
        vme_cmd_18_sync();
        jpeg_csc_helper_209d0();
        vme_dma_words_b(rgba, 0x800, chunk << 2);
        rgba += 0x1000;
        jpeg_csc_helper_209b4();
        y_ptr += 0x400;
    } while (rem != 0);

    me_vme_bus_disable();
    me_bus_clk_disable();
    return 0;
}

/* @target 0x8831d334 0x2b0 jpeg_csc_vme_ycbcr_to_rgba_sub */
u32 jpeg_csc_vme_ycbcr_to_rgba_sub(u8 *ctx, s32 row) {
    u32 c_row_off = (u32)(*(s32 *)(ctx + 0x20) * (row >> (((ctx[1] & 3U) - 1U) & 31U)));
    u8 *rgba = *(u8 **)(ctx + 4);
    *(u8 **)(ctx + 4) = rgba + *(s32 *)(ctx + 8) * 4;
    u32 h_div = (ctx[1] & 0x0fU) >> 2;
    u32 y_ptr = *(u32 *)(ctx + 0x14) + (u32)(*(s32 *)(ctx + 0x18) * row);
    u32 cb_ptr = *(u32 *)(ctx + 0x24) + c_row_off;
    u32 cr_ptr = *(u32 *)(ctx + 0x1c) + c_row_off;
    u32 rem = *(u16 *)(ctx + 2);

    me_bus_clk_enable();
    me_vme_bus_enable();
    if (row == 0) {
        vme_load_microcode((const void *)0x003c9a04);
        jpeg_csc_helper_209b4();
        VME_REG(0x80d4) = h_div + 0xffffU;
        VME_REG(0x804c) = (u32)ctx[0] << 8;
        VME_REG(0x811c) = VME_REG(0x80d4);
    }

    u32 c_step = 0x400U >> ((h_div - 1U) & 31U);
    do {
        u32 chunk = (rem < 0x400U) ? rem : 0x400U;
        vme_dma_words_a(y_ptr, 0x8000, chunk);
        u32 c_cnt = (chunk + 1U) >> ((h_div - 1U) & 31U);
        u32 c1 = chunk + 0xffffU;
        u32 c2 = chunk * 2 + 0x1fffeU;
        u32 cc = c_cnt + 0x17fffU;

        VME_REG(0x8088) = c1;
        VME_REG(0x80b8) = c1;
        VME_REG(0x80d0) = cc;
        VME_REG(0x8100) = c2;
        VME_REG(0x8118) = cc;
        y_ptr += 0x400;
        jpeg_csc_helper_209b4();

        vme_dma_words_a(cb_ptr, 0x8800, c_cnt);
        jpeg_csc_helper_209b4();
        cb_ptr += c_step;
        vme_dma_words_a(cr_ptr, 0x9000, c_cnt);
        jpeg_csc_helper_209b4();
        vme_cmd_18_sync();

        if (row == 0) {
            vme_load_microcode((const void *)0x003c9ba8);
            jpeg_csc_helper_209b4();
            VME_REG(0x80d4) = h_div + 0xffffU;
            VME_REG(0x811c) = h_div + 0xffffU;
        }
        VME_REG(0x8088) = c1;
        VME_REG(0x80a0) = c1;
        VME_REG(0x80d0) = cc;
        VME_REG(0x8100) = c2;
        VME_REG(0x8118) = cc;
        jpeg_csc_helper_209d0();
        vme_cmd_18_sync();
        jpeg_csc_helper_209d0();
        vme_dma_words_b(rgba, 0x800, chunk << 2);
        rgba += 0x1000;
        jpeg_csc_helper_209b4();
        cr_ptr += c_step;
        rem -= chunk;
    } while (rem != 0);

    me_vme_bus_disable();
    me_bus_clk_disable();
    return 0;
}

/* @target 0x8831d5e4 0x524 jpeg_csc_vme_chroma_upsample */
u32 jpeg_csc_vme_chroma_upsample(u8 *ctx, u32 row) {
    u32 ch;
    if ((s8)ctx[1] == (s8)-0x76) {
        u32 out_base = *(u32 *)(ctx + 4);
        me_bus_clk_enable();
        me_vme_bus_enable();
        for (ch = 0; ch < 2; ch++, out_base += 0x400) {
            s32 stride = *(s32 *)(ctx + 0x20 + ch * 8);
            u8 *row0 = (u8 *)(*(u32 *)(ctx + 0x1c + ch * 8) + (u32)(stride * ((s32)row >> 1)));
            u8 *row1 = row0 - stride;
            if (row == 0) row1 = row0;
            if (row & 1U) {
                row1 = ((s32)row < *(s32 *)(ctx + 0x0c) - 1) ? (row0 + stride) : row0;
            }
            s32 tail_off = (ch != 0) ? *(s32 *)(ctx + 0x10) : 0;
            u32 cw = ((u32)(*(u16 *)(ctx + 2)) + 1U) >> 1;
            if (tail_off == 0) {
                vme_load_microcode((const void *)0x003c9ef0);
                jpeg_csc_helper_209b4();
            }
            u32 rem = cw;
            u32 dst = out_base;
            u8 *p0_edge = row0, *p0 = row0;
            u8 *p1_edge = row1, *p1 = row1;
            do {
                u32 chunk = 0x400;
                u32 cur_dst = dst;
                if (rem < 0x400U) {
                    cur_dst += (u32)tail_off;
                    chunk = rem;
                }
                s32 half = (s32)chunk / 2 + 1;
                vme_set_ctrl_1c(0x20);
                vme_dma_load_d((u32)p0_edge, 0x8000, 1);
                jpeg_csc_helper_209b4();
                vme_dma_load_d((u32)p0, 0x8001, half);
                jpeg_csc_helper_209b4();
                vme_clear_ctrl_1c();

                vme_set_ctrl_1c(0x80);
                vme_dma_load_d((u32)p1_edge, 0x9000, 1);
                jpeg_csc_helper_209b4();
                vme_dma_load_d((u32)p1, 0x9001, half);
                jpeg_csc_helper_209b4();
                vme_clear_ctrl_1c();

                u32 c1 = chunk + 0xffffU;
                p0_edge = p0 + 0x3fe;
                p1_edge = p1 + 0x3fe;
                p0 += 0x400;
                p1 += 0x400;
                VME_REG(0x8088) = c1;
                VME_REG(0x80d0) = c1;
                VME_REG(0x8100) = c1;
                VME_REG(0x8118) = c1;
                VME_REG(0x8160) = c1;
                vme_cmd_18_sync();

                if (rem == cw && tail_off == 0) {
                    vme_load_microcode((const void *)0x003ca094);
                    jpeg_csc_helper_209b4();
                }
                rem -= chunk;
                VME_REG(0x8088) = c1;
                VME_REG(0x80b8) = c1;
                VME_REG(0x80d0) = c1;
                VME_REG(0x8118) = c1;
                VME_REG(0x8160) = c1;
                jpeg_csc_helper_209d0();
                vme_cmd_18_sync();
                jpeg_csc_helper_209d0();
                vme_dma_stride_c(cur_dst, 0, chunk << 1, 1, 0, 0x800, 1, 2);
                jpeg_csc_helper_209b4();
                dst = cur_dst + 0x1000;
            } while (rem != 0);

            *(u8 *)((out_base & 0x1fffffffU | 0x40000000U) + cw * 2 - 1) =
                (u8)((((u32)row0[cw - 1] * 3 + (u32)row1[cw - 1]) * 4 + 7) >> 4);
        }
    } else {
        u8 *out_base = *(u8 **)(ctx + 4);
        me_bus_clk_enable();
        me_vme_bus_enable();
        for (ch = 0; ch < 2; ch++, out_base += 0x400) {
            u32 src_base = *(u32 *)(ctx + 0x1c + ch * 8) + (u32)(*(s32 *)(ctx + 0x20 + ch * 8) * (s32)row);
            s32 tail_off = (ch != 0) ? *(s32 *)(ctx + 0x10) : 0;
            u32 cw = ((u32)(*(u16 *)(ctx + 2)) + 1U) >> 1;
            vme_set_ctrl_1c(0xe0);
            u32 rem = cw;
            u32 p_edge = src_base, p = src_base;
            u8 *dst = out_base;
            u32 last_chunk = 0;
            do {
                u32 chunk = 0x400;
                if (rem < 0x400U) {
                    dst += tail_off;
                    chunk = rem;
                }
                last_chunk = chunk;
                vme_dma_load_d(p_edge, 0x8000, 1);
                jpeg_csc_helper_209b4();
                vme_dma_load_d(p, 0x8001, (s32)chunk / 2 + 1);
                jpeg_csc_helper_209b4();
                vme_load_microcode((const void *)0x003c9d4c);
                jpeg_csc_helper_209b4();
                u32 c1 = chunk + 0xffffU;
                VME_REG(0x8088) = c1;
                VME_REG(0x80b8) = c1;
                VME_REG(0x80d0) = c1;
                VME_REG(0x8100) = c1;
                VME_REG(0x8118) = c1;
                VME_REG(0x8160) = c1;
                rem -= chunk;
                vme_cmd_18_sync();
                jpeg_csc_helper_209d0();
                vme_dma_stride_c((u32)dst, 0, chunk << 1, 1, 0, 0x800, 1, 2);
                dst += 0x1000;
                jpeg_csc_helper_209b4();
                p_edge = p + 0x3fe;
                p += 0x400;
            } while (rem != 0);
            vme_clear_ctrl_1c();
            *(u8 *)(((u32)out_base & 0x1fffffffU | 0x40000000U) + last_chunk - 1) =
                *(u8 *)((src_base & 0x1fffffffU | 0x40000000U) + cw - 1);
        }
    }
    me_vme_bus_disable();
    me_bus_clk_disable();
    return 0;
}
