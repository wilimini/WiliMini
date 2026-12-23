#include "me_types.h"

extern void me_dcache_invalidate_range(void *addr, u32 size);
extern void me_bus_clk_enable(void);
extern void me_bus_clk_disable(void);
extern void me_vme_bus_enable(void);
extern void me_vme_bus_disable(void);
extern void jpeg_csc_helper_209b4(void);
extern void jpeg_vme_init_tables(void);
extern void jpeg_vme_load_ucode_tpl(u8 *dst);
extern void jpeg_vme_patch_ucode(u8 *u, s32 mcu_cnt, u32 blk_per_mcu, u32 y_blks, s32 mode_nz);
extern void jpeg_vme_readback_raw(void *dst, u32 size);
extern s32 jpeg_dispatch_05428(u8 *ctx);
extern s32 jpeg_parse_sos(u8 *ctx);
extern s32 jpeg_dispatch_scan(u8 *ctx, s32 mode);
extern s32 jpeg_fn_0618c(u8 *ctx, u32 rows);

/* @target 0x8830259c 0xa20 me_cmd_jpeg_decode_oneshot */
u32 me_cmd_jpeg_decode_oneshot(const u8 *buf, s32 size, u32 out_addr, u32 out_size, s32 mode) {
    u8 ctx[0x3400];
    u8 vme_a0[8192], vme_a1[8320], scr_a0[1152], scr_a1[1152];
    u8 vme_b0[8192], vme_b1[8320], scr_b0[1152], scr_b1[1104];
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

    s32 off = size;
    if (size != 1) {
        u32 pos = 0;
        while (pos < (u32)(size - 1)) {
            if (buf[pos + 1] == 0xd8) {
                if (buf[pos] == 0xff) off = (s32)(pos + 2);
                break;
            }
            pos += (buf[pos + 1] == 0xff) ? 2U : 1U;
        }
    }
    if (off == size) return 0x80650023U;

    *(const u8 **)(ctx + 0x1c24) = buf + off;
    ctx[0x1c31] = (u8)mode;
    *(const u8 **)(ctx + 0x1c28) = buf + size;
    ctx[0x1c45] = 0;

    s32 ret = jpeg_dispatch_05428(ctx);
    if (ret >= 0) {
        if (ret != 0xda) return 0x80650037U;
        *(u16 *)(ctx + 0x1c34) = 0;
        *(u16 *)(ctx + 0x1c38) = *(u16 *)(ctx + 0x1c3c);
        *(u16 *)(ctx + 0x1c3a) = *(u16 *)(ctx + 0x1c3e);
        *(u16 *)(ctx + 0x1c36) = 0;
        *(u16 *)(ctx + 0x1c32) = 0;
        ret = jpeg_parse_sos(ctx);
        if (ret < 0) {
            *(u16 *)(ctx + 0x1c32) = 0xffffU;
        } else {
            u8 sub = ctx[0x1c45];
            ctx[0x1c46] = sub;
            if (mode != 0) {
                if (mode != 3 && (sub & 0x0fU) != 10) return 0x80650016U;
                if ((sub & 0xf0U) != 0x20) return 0x80650013U;
            }
            s32 bytes_per_mcu = 0;
            for (i = 0; i < 4; i++) {
                u8 *c = ctx + i * 0x2c;
                c[0x1b8c] = 1; c[0x1b8d] = 2; c[0x1b8e] = 1; c[0x1b8f] = 1;
                bytes_per_mcu += ((u32)c[0x1b75] << 6) / (((u32)c[0x1b8c] * (u32)c[0x1b8d]) >> 1);
            }
            u32 mcu_w = *(u16 *)(ctx + 0x1c38);
            u32 pad_w = mcu_w + ((ctx[0x1c31] != 0 && (mcu_w & 7U) == 7U) ? 1U : 0U);
            u32 sub_lo = (u32)sub & 0x0fU;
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
                return 0x80650013U;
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
            if ((s32)(total_bytes >> 32) != 0 || (s32)total_bytes < 0) return 0x80650020U;
            ret = (s32)total_bytes;

            u32 blk_per_mcu = *(u32 *)(ctx + 0x3350);
            *(u32 *)(ctx + 0x1c54) = 0x0e;
            u32 batch = (0x1000U / ((blk_per_mcu + (blk_per_mcu & 1U)) * 0x40U)) & ~1U;
            if (total_w < batch) batch = total_w;
            *(u32 *)(ctx + 0x1c50) = batch;
            jpeg_vme_load_ucode_tpl(ctx + 0x1c58);
            jpeg_vme_patch_ucode(ctx + 0x1c58, (s32)batch, blk_per_mcu, ctx[0x1b75], mode != 0);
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
        }
    }

    if (ret < 0) return (u32)ret;
    if (out_size < (u32)ret) return 0x80650041U;
    if ((out_addr & 0x3fU) != 0) return 0x80650010U;

    u32 mcu_w = *(u16 *)(ctx + 0x1c38);
    u32 pad_w = mcu_w + ((ctx[0x1c31] != 0 && (mcu_w & 7U) == 7U) ? 1U : 0U);
    u32 sub_lo = (u32)ctx[0x1c45] & 0x0fU;
    u32 ptr = out_addr;
    if (ptr != 0) {
        for (i = 0; i < 4; i++) {
            u8 *c = ctx + i * 0x2c;
            u32 div = (u32)c[0x1b8c] * (u32)c[0x1b8d];
            if (div == 0) break;
            *(u32 *)(c + 0x1b84) = ptr;
            u32 rows = (u32)(*(u16 *)(ctx + 0x1c3a)) - (u32)(*(u16 *)(ctx + 0x1c36));
            ptr += (u32)((s32)(c[0x1b75] * pad_w * rows * 0x80U) / (s32)div);
        }
    }

    *(u8 **)(ctx + 0x3360) = vme_a0;
    *(u8 **)(ctx + 0x3364) = vme_a1;
    me_dcache_invalidate_range(vme_a0, 0x4000);
    me_bus_clk_enable();
    me_vme_bus_enable();
    jpeg_vme_readback_raw(vme_a0, 0x4000);
    jpeg_csc_helper_209b4();
    me_vme_bus_disable();
    me_bus_clk_disable();
    *(u8 **)(ctx + 0x3370) = scr_a0;
    *(u8 **)(ctx + 0x3374) = scr_a1;

    u32 res = 0;
    switch (sub_lo) {
    case 9:
    case 10:
        res = (u32)jpeg_fn_0618c(ctx, *(u16 *)(ctx + 0x1c3a));
        break;
    default:
        do {
            if ((u32)(s32)(*(s16 *)(ctx + 0x1c32)) >= (u32)(*(u16 *)(ctx + 0x1c3a)) ||
                *(u32 *)(ctx + 0x1c24) >= *(u32 *)(ctx + 0x1c28)) {
                res = 0x80650040U;
                break;
            }
            *(u8 **)(ctx + 0x3360) = vme_b0;
            *(u8 **)(ctx + 0x3364) = vme_b1;
            me_dcache_invalidate_range(vme_b0, 0x4000);
            me_bus_clk_enable();
            me_vme_bus_enable();
            jpeg_vme_init_tables();
            jpeg_vme_readback_raw(vme_b0, 0x4000);
            jpeg_csc_helper_209b4();
            me_vme_bus_disable();
            me_bus_clk_disable();
            *(u8 **)(ctx + 0x3370) = scr_b0;
            *(u8 **)(ctx + 0x3374) = scr_b1;

            s32 s = jpeg_dispatch_scan(ctx, 1);
            res = (u32)s;
            if (s >= 0) {
                if ((s32)(*(s16 *)(ctx + 0x1c32)) == (s32)(u32)(*(u16 *)(ctx + 0x1c3e))) {
                    s32 m = jpeg_dispatch_05428(ctx);
                    res = 0;
                    if (ctx[0x1c47] != 0 || m == 0xd9) break;
                    res = (u32)m;
                    if (m >= 0) {
                        res = 0x80650019U;
                        break;
                    }
                } else {
                    u32 n = *(u32 *)(ctx + 0x3354);
                    u32 k;
                    for (k = 0; k < n; k++) {
                        *(u32 *)(ctx + 0x1b84 + k * 0x2c) += *(u32 *)(ctx + 0x1b90 + k * 0x2c);
                    }
                    res = 1;
                }
            }
        } while ((s32)res > 0);
        break;
    }

    if (res == 0) {
        u32 w_px = (u32)(*(u16 *)(ctx + 0x1c38)) << (((sub_lo >> 2) + 18) & 31U);
        u32 h_px = ((u32)(*(u16 *)(ctx + 0x1c3a)) - (u32)(*(u16 *)(ctx + 0x1c36))) << ((sub_lo & 3U) + 2);
        res = w_px + h_px;
    }
    return res;
}
