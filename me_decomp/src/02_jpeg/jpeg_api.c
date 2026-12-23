#include "me_types.h"

extern void me_dcache_invalidate_range(void *addr, u32 size);
extern void me_tail_cache_8bd4c(void *addr, u32 size);
extern void me_bus_clk_enable(void);
extern void me_bus_clk_disable(void);
extern void me_vme_bus_enable(void);
extern void me_vme_bus_disable(void);
extern void jpeg_csc_helper_209b4(void);
extern void vme_dma_load_a(const void *src, u32 vme_addr, u32 size);
extern void vme_cmd_21(u32 vme_addr, u32 size);
extern void vme_set_ctrl_1c(u32 val);
extern void vme_clear_ctrl_1c(void);
extern void vme_dma_words_2d(void *src, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5, u32 a6, u32 a7);
extern void vme_dma_2d_c(void *dst, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5, u32 a6, u32 a7);
extern void vme_dma_stride_e(u32 a0, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5, u32 a6, u32 a7);
extern void vme_dma_stride_d(u32 a0, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5);

extern void jpeg_fn_0315c(u8 *ucode, s32 mcu_batch, u32 blk_per_mcu, u32 y_blks, s32 mode_nz);
extern void jpeg_vme_hw_038fc(s32 mcu_cnt, u8 *ctx);
extern s32 jpeg_cache_041bc(u8 *ctx);
extern s32 jpeg_dispatch_05428(u8 *ctx);
extern s32 jpeg_fn_0618c(u8 *ctx);

void jpeg_vme_init_tables(void);
void jpeg_vme_load_ucode_tpl(u8 *dst);
void jpeg_vme_upload_coeffs(void *buf, s32 mcu_cnt, s32 blk_per_mcu);
void jpeg_vme_readback_ycbcr(u32 mcu_cnt, u8 *ctx);
void jpeg_vme_readback_raw(void *dst, u32 size);
s32 jpeg_dispatch_scan(u8 *ctx, s32 mode);
s32 jpeg_parse_sos(u8 *ctx);

/* @target 0x88301c0c 0x154 me_cmd_jpeg_init */
s32 me_cmd_jpeg_init(u8 *ctx) {
    u8 vme_buf0[8192];
    u8 vme_buf1[8320];
    u8 scratch0[1152];
    u8 scratch1[1136];

    if ((u32)(s32)(*(s16 *)(ctx + 0x1c32)) >= (u32)(*(u16 *)(ctx + 0x1c3a)) ||
        *(u32 *)(ctx + 0x1c24) >= *(u32 *)(ctx + 0x1c28)) {
        return (s32)0x80650040;
    }

    *(u8 **)(ctx + 0x3364) = vme_buf1;
    *(u8 **)(ctx + 0x3360) = vme_buf0;
    me_dcache_invalidate_range(vme_buf0, 0x4000);
    me_bus_clk_enable();
    me_vme_bus_enable();
    jpeg_vme_init_tables();
    jpeg_vme_readback_raw(*(void **)(ctx + 0x3360), 0x4000);
    jpeg_csc_helper_209b4();
    me_vme_bus_disable();
    me_bus_clk_disable();

    *(u8 **)(ctx + 0x3370) = scratch0;
    *(u8 **)(ctx + 0x3374) = scratch1;

    s32 ret = jpeg_dispatch_scan(ctx, 1);
    if (ret >= 0) {
        if ((s32)(*(s16 *)(ctx + 0x1c32)) == (s32)(u32)(*(u16 *)(ctx + 0x1c3e))) {
            s32 m = jpeg_dispatch_05428(ctx);
            ret = 0;
            if (ctx[0x1c47] == 0 && m != 0xd9) {
                ret = m;
                if (m >= 0) {
                    ret = (s32)0x80650019;
                    *(u16 *)(ctx + 0x1c32) = 0xffffU;
                }
            }
        } else {
            u32 n = *(u32 *)(ctx + 0x3354);
            u32 i;
            for (i = 0; i < n; i++) {
                *(u32 *)(ctx + 0x1b84 + i * 0x2c) += *(u32 *)(ctx + 0x1b90 + i * 0x2c);
            }
            ret = 1;
        }
    }
    return ret;
}

/* @target 0x88301d60 0x550 me_cmd_jpeg_decode_mjpeg */
s32 me_cmd_jpeg_decode_mjpeg(u32 raw_ctx, const u8 *buf, s32 size, s32 fmt, s32 mode) {
    u8 *ctx = (u8 *)((raw_ctx + 0x7fU) & ~0x7fU);
    s32 i;

    ctx[0x1c47] = 0;
    *(u16 *)(ctx + 0x1c42) = 0;
    for (i = 0; i < 4; i++) {
        ctx[i * 0x62c + 0x80d] = 0;
        ctx[i * 0x62c + 0x4f7] = 0;
    }
    for (i = 0; i < 4; i++) {
        ctx[0x1b75 + i * 0x2c] = 0;
    }

    /* Find SOI marker 0xFF 0xD8 */
    s32 off = size;
    if (size != 1) {
        u32 pos = 0;
        while (pos < (u32)(size - 1)) {
            if (buf[pos + 1] == 0xd8) {
                if (buf[pos] == 0xff) {
                    off = (s32)(pos + 2);
                }
                break;
            }
            pos += (buf[pos + 1] == 0xff) ? 2U : 1U;
        }
    }
    if (off == size) {
        return (s32)0x80650023;
    }

    ctx[0x1c31] = (u8)mode;
    if (fmt != 1) {
        return (s32)0x80650002;
    }

    *(const u8 **)(ctx + 0x1c28) = buf + size;
    *(const u8 **)(ctx + 0x1c24) = buf + off;
    ctx[0x1c45] = 0;

    s32 marker = jpeg_dispatch_05428(ctx);
    if (marker < 0) return marker;
    if (marker != 0xda) {
        *(u16 *)(ctx + 0x1c32) = 0xffffU;
        return (s32)0x80650037;
    }

    *(u16 *)(ctx + 0x1c34) = 0;
    *(u16 *)(ctx + 0x1c38) = *(u16 *)(ctx + 0x1c3c);
    *(u16 *)(ctx + 0x1c3a) = *(u16 *)(ctx + 0x1c3e);
    *(u16 *)(ctx + 0x1c36) = 0;
    *(u16 *)(ctx + 0x1c32) = 0;

    s32 ret = jpeg_parse_sos(ctx);
    if (ret < 0) {
        *(u16 *)(ctx + 0x1c32) = 0xffffU;
        return ret;
    }

    u8 sub = ctx[0x1c45];
    ctx[0x1c46] = sub;
    if (mode != 0) {
        if (mode != 3 && (sub & 0x0fU) != 10) return (s32)0x80650016;
        if ((sub & 0xf0U) != 0x20) return (s32)0x80650013;
    }

    s32 bytes_per_mcu = 0;
    for (i = 0; i < 4; i++) {
        u8 *comp = ctx + i * 0x2c;
        comp[0x1b8c] = 1;
        comp[0x1b8d] = 2;
        comp[0x1b8e] = 1;
        comp[0x1b8f] = 1;
        bytes_per_mcu += ((u32)comp[0x1b75] << 6) / (((u32)comp[0x1b8c] * (u32)comp[0x1b8d]) >> 1);
    }

    u32 mcu_w = *(u16 *)(ctx + 0x1c38);
    u32 pad_w = mcu_w;
    if (ctx[0x1c31] != 0 && (mcu_w & 7U) == 7U) pad_w++;

    u32 sub_lo = (u32)ctx[0x1c45] & 0x0fU;
    u32 y_stride = pad_w << ((sub_lo >> 2) + 2);
    *(u32 *)(ctx + 0x1b88) = y_stride;

    u32 y_blks = ctx[0x1b75];
    switch (sub_lo) {
    case 5: case 9: case 13:
        for (i = 0; i < (s32)y_blks; i++) *(u32 *)(ctx + 0x1b14 + i * 4) = 8;
        break;
    case 6: case 7:
        for (i = 0; i < (s32)y_blks - 1; i++) *(u32 *)(ctx + 0x1b14 + i * 4) = y_stride << 3;
        *(s32 *)(ctx + 0x1b14 + i * 4) = (s32)y_stride * i * -8 + 8;
        break;
    case 10:
        *(u32 *)(ctx + 0x1b14) = 8;
        *(s32 *)(ctx + 0x1b18) = (s32)y_stride * 8 - 8;
        *(u32 *)(ctx + 0x1b1c) = 8;
        *(s32 *)(ctx + 0x1b20) = (s32)y_stride * -8 + 8;
        break;
    default:
        return (s32)0x80650013;
    }

    *(u32 *)(ctx + 0x1b90) = (y_stride << ((sub_lo & 3U) + 2)) - (mcu_w << ((sub_lo >> 2) + 2));
    for (i = 0; i < 3; i++) {
        *(u32 *)(ctx + 0x1b14 + (y_blks + (u32)i) * 4) = 8;
        u8 *c = ctx + i * 0x2c;
        *(u32 *)(c + 0x1bb4) = pad_w * 8;
        *(s32 *)(c + 0x1bbc) = (s32)((16U >> ((c[0x1bb9] >> 1) & 31U)) * pad_w * 8) - (s32)(mcu_w * 8);
    }

    u32 total_w = *(u16 *)(ctx + 0x1c3c);
    u32 extra_w = (ctx[0x1c31] != 0 && (total_w & 7U) == 7U) ? 1U : 0U;
    s64 total_bytes = (s64)(total_w + extra_w) * (s64)(*(u16 *)(ctx + 0x1c3e)) * (s64)bytes_per_mcu;
    if ((s32)(total_bytes >> 32) != 0 || (s32)total_bytes < 0) {
        return (s32)0x80650020;
    }

    u32 blk_per_mcu = *(u32 *)(ctx + 0x3350);
    *(u32 *)(ctx + 0x1c54) = 0x0e;
    u32 batch = (0x1000U / ((blk_per_mcu + (blk_per_mcu & 1U)) * 0x40U)) & ~1U;
    if (total_w < batch) batch = total_w;
    *(u32 *)(ctx + 0x1c50) = batch;

    jpeg_vme_load_ucode_tpl(ctx + 0x1c58);
    jpeg_fn_0315c(ctx + 0x1c58, (s32)batch, blk_per_mcu, ctx[0x1b75], mode != 0);

    me_bus_clk_enable();
    me_vme_bus_enable();
    jpeg_vme_init_tables();
    me_vme_bus_disable();
    me_bus_clk_disable();

    *(u32 *)(ctx + 0x1b94) = 1U << (((sub_lo >> 2) - 1U) & 31U);
    *(u32 *)(ctx + 0x1b98) = 1U << (((sub_lo & 3U) - 1U) & 31U);
    u32 n_comp = *(u32 *)(ctx + 0x3354);
    for (i = 1; i < (s32)n_comp; i++) {
        *(u32 *)(ctx + 0x1bc0 + (i - 1) * 0x2c) = 1;
        *(u32 *)(ctx + 0x1bc4 + (i - 1) * 0x2c) = 1;
    }
    return (s32)total_bytes;
}

/* @target 0x883022b8 0x2dc me_cmd_jpeg_decode_ycbcr */
u32 me_cmd_jpeg_decode_ycbcr(u32 raw_ctx, u32 out_addr, u32 x0, u32 y0, s32 x1, s32 y1) {
    u8 *ctx = (u8 *)((raw_ctx + 0x7fU) & ~0x7fU);
    if (out_addr == 0) return 0x80650010U;
    if (*(s16 *)(ctx + 0x1c32) != 0) return 0x80650039U;

    u16 mcu_w;
    if (x0 == 0 && y0 == 0 && x1 == 0 && y1 == 0) {
        mcu_w = *(u16 *)(ctx + 0x1c38);
    } else {
        if ((s32)(x0 | y0) < 0 || x1 > (s32)(*(u16 *)(ctx + 0x1c3c)) ||
            y1 > (s32)(*(u16 *)(ctx + 0x1c3e)) || x1 <= (s32)x0 || y1 <= (s32)y0) {
            return 0x80650038U;
        }
        *(s16 *)(ctx + 0x1c36) = (s16)y0;
        *(s16 *)(ctx + 0x1c38) = (s16)(x1 - (s32)x0);
        *(s16 *)(ctx + 0x1c3a) = (s16)y1;
        *(s16 *)(ctx + 0x1c34) = (s16)x0;
        mcu_w = *(u16 *)(ctx + 0x1c38);
    }

    if ((out_addr & 0x3fU) != 0) return 0x80650010U;

    u32 pad_w = mcu_w;
    if (ctx[0x1c31] != 0 && (mcu_w & 7U) == 7U) pad_w++;
    u32 sub_lo = (u32)ctx[0x1c45] & 0x0fU;
    u32 y_stride = pad_w << ((sub_lo >> 2) + 2);
    *(u32 *)(ctx + 0x1b88) = y_stride;

    u32 y_blks = ctx[0x1b75];
    s32 i;
    switch (sub_lo) {
    case 5: case 9: case 13:
        for (i = 0; i < (s32)y_blks; i++) *(u32 *)(ctx + 0x1b14 + i * 4) = 8;
        break;
    case 6: case 7:
        for (i = 0; i < (s32)y_blks - 1; i++) *(u32 *)(ctx + 0x1b14 + i * 4) = y_stride << 3;
        *(s32 *)(ctx + 0x1b14 + i * 4) = (s32)y_stride * i * -8 + 8;
        break;
    case 10:
        *(u32 *)(ctx + 0x1b14) = 8;
        *(s32 *)(ctx + 0x1b18) = (s32)y_stride * 8 - 8;
        *(u32 *)(ctx + 0x1b1c) = 8;
        *(s32 *)(ctx + 0x1b20) = (s32)y_stride * -8 + 8;
        break;
    default:
        return 0x80650013U;
    }

    *(u32 *)(ctx + 0x1b90) = (y_stride << ((sub_lo & 3U) + 2)) - ((u32)mcu_w << ((sub_lo >> 2) + 2));
    for (i = 0; i < 3; i++) {
        *(u32 *)(ctx + 0x1b14 + (y_blks + (u32)i) * 4) = 8;
        u8 *c = ctx + i * 0x2c;
        *(u32 *)(c + 0x1bb4) = pad_w * 8;
        *(s32 *)(c + 0x1bbc) = (s32)((16U >> ((c[0x1bb9] >> 1) & 31U)) * pad_w * 8) - (s32)((u32)mcu_w * 8);
    }

    u32 ptr = out_addr;
    for (i = 0; i < 4; i++) {
        u8 *c = ctx + i * 0x2c;
        u32 div = (u32)c[0x1b8c] * (u32)c[0x1b8d];
        if (div == 0) return 0;
        *(u32 *)(c + 0x1b84) = ptr;
        u32 rows = (u32)(*(u16 *)(ctx + 0x1c3a)) - (u32)(*(u16 *)(ctx + 0x1c36));
        ptr += (u32)((s32)(c[0x1b75] * pad_w * rows * 0x80U) / (s32)div);
    }
    return 0;
}

/* @target 0x88303000 0x15c jpeg_vme_load_ucode_tpl */
void jpeg_vme_load_ucode_tpl(u8 *dst) {
    u32 *d = (u32 *)dst;
    s32 i;
    for (i = 0; i < 0x69; i++) {
        u32 v4 = ((const u32 *)0x0035c0f4)[i];
        d[i + 0x000] = ((const u32 *)0x0035b8c0)[i];
        d[i + 0x069] = ((const u32 *)0x0035ba64)[i];
        d[i + 0x0d2] = ((const u32 *)0x0035bc08)[i];
        d[i + 0x13b] = ((const u32 *)0x0035bdac)[i];
        d[i + 0x1a4] = v4;
        d[i + 0x20d] = v4;
        d[i + 0x276] = v4;
        d[i + 0x2df] = v4;
        d[i + 0x348] = ((const u32 *)0x0035c298)[i];
        d[i + 0x3b1] = ((const u32 *)0x0035c43c)[i];
        d[i + 0x41a] = ((const u32 *)0x0035bf50)[i];
        d[i + 0x483] = ((const u32 *)0x0035c5e0)[i];
        d[i + 0x4ec] = ((const u32 *)0x0035c784)[i];
        d[i + 0x555] = ((const u32 *)0x0035c928)[i];
    }
}

/* @target 0x88303dc8 0x8c jpeg_vme_init_tables */
void jpeg_vme_init_tables(void) {
    vme_dma_load_a((const void *)0x0035b18c, 0x878c, 8);
    jpeg_csc_helper_209b4();
    vme_dma_load_a((const void *)0x0035b1ac, 0x8f8c, 8);
    jpeg_csc_helper_209b4();
    vme_cmd_21(0x8400, 0x200);
    jpeg_csc_helper_209b4();
    vme_set_ctrl_1c(0xf0);
    vme_dma_load_a((const void *)0x0035b1cc, 0x8600, 0x80);
    jpeg_csc_helper_209b4();
    vme_clear_ctrl_1c();
}

/* @target 0x88303e54 0x5c jpeg_vme_upload_coeffs */
void jpeg_vme_upload_coeffs(void *buf, s32 mcu_cnt, s32 blk_per_mcu) {
    me_tail_cache_8bd4c(buf, (u32)(mcu_cnt * blk_per_mcu * 0x100));
    vme_dma_words_2d(buf, 0x400, (u32)(mcu_cnt * blk_per_mcu * 0x40), 1, 0, 0x400, 1, 4);
}

/* @target 0x88303eb0 0x2b8 jpeg_vme_readback_ycbcr */
void jpeg_vme_readback_ycbcr(u32 mcu_cnt, u8 *ctx) {
    u32 cr_ptr = *(u32 *)(ctx + 0x1bdc);
    u32 y_stride = *(u32 *)(ctx + 0x1b88);
    u32 c_stride = *(u32 *)(ctx + 0x1bb4);
    u32 h_samp = *(u32 *)(ctx + 0x1b94);
    u32 v_samp = *(u32 *)(ctx + 0x1b98);
    u32 y_ptr = *(u32 *)(ctx + 0x1b84);
    u32 cb_ptr = *(u32 *)(ctx + 0x1bb0);
    u32 batch = *(u32 *)(ctx + 0x1c50);
    u32 n_comp = *(u32 *)(ctx + 0x3354);
    u32 i;

    if (mcu_cnt == batch) {
        u32 y_w = mcu_cnt * h_samp * 8;
        vme_dma_stride_e(y_ptr, 0, y_w, 8, y_stride, 1, 0x400, (mcu_cnt * h_samp & 0x1fffffffU) << 2);
        if (v_samp == 2) {
            jpeg_csc_helper_209b4();
            vme_dma_stride_e(y_ptr + y_stride * 8, y_w, y_w, 8, y_stride, 1, 0x400,
                             (mcu_cnt * h_samp & 0x1fffffffU) << 2);
        }
        u32 c_w = mcu_cnt * 8;
        u32 c_w4 = (mcu_cnt & 0x1fffffffU) << 2;
        jpeg_csc_helper_209b4();
        vme_dma_stride_e(cb_ptr, 0x200, c_w, 8, c_stride, 1, 0x400, c_w4);
        jpeg_csc_helper_209b4();
        vme_dma_stride_e(cr_ptr, c_w + 0x200, c_w, 8, c_stride, 1, 0x400, c_w4);
    } else {
        u32 tmp = *(u32 *)(ctx + 0x3374) + ((*(s32 *)(ctx + 0x336c) > 0) ? 0xc0U : 0U);
        u32 y_w4 = (mcu_cnt & 0x1fffffffU) << 2;
        vme_dma_stride_d(tmp, 4, y_stride, 1, (batch & 0x1fffffffU) << 2, y_w4);
        jpeg_csc_helper_209b4();
        if (v_samp == 2) {
            vme_dma_stride_d(tmp + 0x30, 4, y_stride, 1, (batch & 0x1fffffffU) << 2, y_w4);
            jpeg_csc_helper_209b4();
            batch = *(u32 *)(ctx + 0x1c50);
        }
        u32 c_w2 = (mcu_cnt & 0x1fffffffU) << 1;
        vme_dma_stride_d(tmp + 0x60, 4, c_stride, 1, (batch & 0x1fffffffU) << 1, c_w2);
        jpeg_csc_helper_209b4();
        vme_dma_stride_d(tmp + 0x90, 4, c_stride, 1, (*(u32 *)(ctx + 0x1c50) & 0x1fffffffU) << 1, c_w2);
    }

    for (i = 0; i < n_comp; i++) {
        *(u32 *)(ctx + 0x1b84 + i * 0x2c) += *(u32 *)(ctx + 0x1b94 + i * 0x2c) * mcu_cnt * 8;
    }
}

/* @target 0x88304168 0x54 jpeg_vme_readback_raw */
void jpeg_vme_readback_raw(void *dst, u32 size) {
    me_dcache_invalidate_range(dst, size);
    vme_dma_2d_c(dst, 0x8400, size >> 2, 1, 1, 1, 0, 0x200);
}

/* @target 0x883050b8 0xe4 jpeg_handle_rst_marker */
u32 jpeg_handle_rst_marker(u8 *ctx) {
    const u8 *p = *(const u8 **)(ctx + 0x1c24);
    const u8 *end = *(const u8 **)(ctx + 0x1c28);
    s32 lim = 0x600;
    for (;;) {
        if (p + 1 >= end) return 0x80650036U;
        if (*p == 0xff) break;
        p++;
        if (--lim < 1) return 0x80650036U;
    }
    u8 code = p[1];
    u32 ret;
    if (code == ctx[0x1c44]) {
        ctx[0x1c44] = (u8)((code + 1U) & 0xf7U);
        p += 2;
        *(u16 *)(ctx + 0x1b76) = 0;
        *(u16 *)(ctx + 0x1ba2) = 0;
        *(u16 *)(ctx + 0x1bce) = 0;
        *(u16 *)(ctx + 0x1bfa) = 0;
        *(u16 *)(ctx + 0x1c42) = *(u16 *)(ctx + 0x1c40);
        u32 bits = 0;
        s32 sh = 24;
        while (sh >= 0 && p < end) {
            bits |= (u32)(*p) << sh;
            sh -= 8;
            if (*p == 0xff) {
                if (p[1] != 0) p -= 2;
                p++;
            }
            p++;
        }
        *(u32 *)(ctx + 0x1c2c) = bits;
        ret = 0;
    } else if (code == 0xd9) {
        ret = 0xd9;
    } else {
        return 0x80650036U;
    }
    *(const u8 **)(ctx + 0x1c24) = p;
    return ret;
}

/* @target 0x8830519c 0x6c jpeg_dispatch_scan */
s32 jpeg_dispatch_scan(u8 *ctx, s32 mode) {
    (void)mode;
    switch (ctx[0x1c45] & 0x0fU) {
    case 5:
    case 6:
        return jpeg_cache_041bc(ctx);
    case 9:
    case 10:
        return jpeg_fn_0618c(ctx);
    default:
        return (s32)0x80650016;
    }
}

/* @target 0x88305208 0x220 jpeg_parse_sos */
s32 jpeg_parse_sos(u8 *ctx) {
    const u8 *p = *(const u8 **)(ctx + 0x1c24);
    const u8 *end = *(const u8 **)(ctx + 0x1c28);
    s32 len = (((s32)p[0] << 8) | p[1]) - 3;
    u32 ncomp = p[2];

    if (p + 3 + len >= end || len != (s32)(ncomp * 2 + 3) || ncomp - 1 >= 3) {
        return (s32)0x80650028;
    }

    ctx[0x1c48] = 0;
    ctx[0x1c49] = 0x3f;

    s32 total_blks = 0;
    const u8 *cp = p + 3;
    u32 i;
    for (i = 0; i < ncomp; i++, cp += 2) {
        s32 cid_idx = 0;
        while (cid_idx < 4 && ctx[0x1b74 + cid_idx * 0x2c] != cp[0]) cid_idx++;
        if (cid_idx == 4) return (s32)0x80650011;

        u8 td_ta = cp[1];
        u8 *comp = ctx + cid_idx * 0x2c;
        u8 *dc_tbl = ctx + ((u32)td_ta >> 4) * 0x62c;
        u8 *ac_tbl = ctx + (td_ta & 0x0fU) * 0x62c;
        *(u8 **)(comp + 0x1b7c) = dc_tbl + 0x200;
        *(u8 **)(comp + 0x1b80) = ac_tbl + 0x516;

        if ((ctx[0x1c48] == 0 && dc_tbl[0x4f7] == 0) ||
            (ctx[0x1c49] != 0 && ac_tbl[0x80d] == 0)) {
            return (s32)0x80650021;
        }

        s32 j;
        for (j = 0; j < (s32)comp[0x1b75]; j++) {
            *(u8 **)(ctx + 0x1ab0 + total_blks * 4) = comp + 0x1b74;
            total_blks++;
        }
    }

    if (total_blks >= 25) return (s32)0x80650014;

    *(u16 *)(ctx + 0x1b76) = 0;
    *(u16 *)(ctx + 0x1ba2) = 0;
    *(u16 *)(ctx + 0x1bce) = 0;
    *(u16 *)(ctx + 0x1bfa) = 0;
    *(u32 *)(ctx + 0x1ab0 + total_blks * 4) = 0;

    const u8 *bs = cp + 3;
    u32 bits = 0;
    s32 sh = 24;
    while (sh >= 0 && bs < end) {
        bits |= (u32)(*bs) << sh;
        sh -= 8;
        if (*bs == 0xff) {
            if (bs[1] != 0) bs -= 2;
            bs++;
        }
        bs++;
    }
    ctx[0x1c30] = 0xe8;
    *(const u8 **)(ctx + 0x1c24) = bs;
    *(u32 *)(ctx + 0x1c2c) = bits;
    return 0;
}

/* @target 0x88306dac 0x170 jpeg_vme_pipeline_step */
void jpeg_vme_pipeline_step(u8 *ctx, s32 mcu_cnt, void *coeff_buf) {
    u32 state = *(u32 *)(ctx + 0x335c);
    u32 next_state = state;
    u32 n_comp = *(u32 *)(ctx + 0x3354);
    u32 i;

    switch (state) {
    case 0:
        jpeg_vme_upload_coeffs(coeff_buf, mcu_cnt, *(s32 *)(ctx + 0x3350));
        next_state = 1;
        break;
    case 1:
        jpeg_vme_readback_raw(coeff_buf, (u32)(*(s32 *)(ctx + 0x3350) * mcu_cnt * 0x80));
        next_state = 2;
        break;
    case 2:
        jpeg_vme_hw_038fc(mcu_cnt, ctx);
        next_state = 3;
        break;
    case 3: {
        s32 rem = *(s32 *)(ctx + 0x3368);
        if (rem < 0) {
            jpeg_vme_readback_ycbcr((u32)mcu_cnt, ctx);
            next_state = 5;
        } else if (rem != 0) {
            jpeg_vme_readback_ycbcr((u32)(mcu_cnt - rem), ctx);
            for (i = 0; i < n_comp; i++) {
                *(u32 *)(ctx + 0x1b84 + i * 0x2c) += *(u32 *)(ctx + 0x1b90 + i * 0x2c);
            }
            *(u32 *)(ctx + 0x335c) = 4;
            *(s32 *)(ctx + 0x336c) = mcu_cnt - rem;
            return;
        } else {
            jpeg_vme_readback_ycbcr((u32)mcu_cnt, ctx);
            for (i = 0; i < n_comp; i++) {
                *(u32 *)(ctx + 0x1b84 + i * 0x2c) += *(u32 *)(ctx + 0x1b90 + i * 0x2c);
            }
            next_state = 5;
        }
        break;
    }
    case 4:
        jpeg_vme_readback_ycbcr(*(u32 *)(ctx + 0x3368), ctx);
        *(u32 *)(ctx + 0x335c) = 5;
        *(u32 *)(ctx + 0x336c) = 0;
        *(u32 *)(ctx + 0x3368) = 0;
        return;
    default:
        return;
    }
    *(u32 *)(ctx + 0x335c) = next_state;
}
