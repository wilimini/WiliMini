#include "me_types.h"

extern void me_tail_cache_8bd4c(void *addr, u32 size);
extern void jpeg_csc_helper_209ec(void);
extern void vme_kick_mode_b(void *ucode, u32 count);

/* @target 0x8830315c 0x4a0 jpeg_vme_patch_ucode */
void jpeg_vme_patch_ucode(u8 *u, s32 mcu_cnt, u32 blk_per_mcu, u32 y_blks, s32 mode_nz) {
    if (mcu_cnt == 0) return;

    s32 total_blks = mcu_cnt * (s32)blk_per_mcu;
    u32 half_blk = blk_per_mcu >> 1;
    s32 v1 = total_blks * 0x10 + 0x1fffe;
    s32 v2 = total_blks * 0x10 + 0x2bffe;
    u32 v3 = 0x0008bff8U + (u32)(total_blks * 0x40);
    s32 s0 = (s32)blk_per_mcu * 0x100000 + (s32)blk_per_mcu * (mcu_cnt - 1) * 0x10 + 0x8000;
    s32 s1 = (s32)half_blk * 0x20 + 0x20bfe0;
    s32 s2 = (s32)half_blk * mcu_cnt * 0x20 + 0x20bfe0;

    *(s32 *)(u + 0x0a0) = v1;
    *(s32 *)(u + 0x0b8) = v1;
    *(s32 *)(u + 0x0e8) = v1;
    *(s32 *)(u + 0x100) = v1;
    *(s32 *)(u + 0x244) = v1;
    *(s32 *)(u + 0x25c) = v1;
    *(s32 *)(u + 0x28c) = v1;
    *(s32 *)(u + 0x2a4) = v1;
    *(s32 *)(u + 0x3e8) = v1;
    *(s32 *)(u + 0x400) = v1;

    *(u32 *)(u + 0x574) = v3;
    *(u32 *)(u + 0x5bc) = v3;
    *(s32 *)(u + 0x58c) = v2;
    *(s32 *)(u + 0x5a4) = v2;
    *(s32 *)(u + 0x5d4) = v2;
    *(s32 *)(u + 0x5ec) = v2;
    *(s32 *)(u + 0x61c) = v2;
    *(s32 *)(u + 0x634) = v2;
    *(s32 *)(u + 0x664) = v2;
    *(s32 *)(u + 0x67c) = v2;

    s32 i;
    u8 *p = u + 0x690;
    for (i = 0; i < 4; i++, p += 0x1a4) {
        *(s32 *)(p + 0x08c) = s0; *(s32 *)(p + 0x090) = s1;
        *(s32 *)(p + 0x0a4) = s0; *(s32 *)(p + 0x0a8) = s1;
        *(s32 *)(p + 0x0c0) = s2;
        *(s32 *)(p + 0x0d4) = s0; *(s32 *)(p + 0x0d8) = s1;
        *(s32 *)(p + 0x0ec) = s0; *(s32 *)(p + 0x0f0) = s1;
        *(s32 *)(p + 0x108) = s2;
        *(s32 *)(p + 0x11c) = s0; *(s32 *)(p + 0x120) = s1;
        *(s32 *)(p + 0x134) = s0; *(s32 *)(p + 0x138) = s1;
        *(s32 *)(p + 0x150) = s2;
        *(s32 *)(p + 0x164) = s0; *(s32 *)(p + 0x168) = s1;
        *(s32 *)(p + 0x17c) = s0; *(s32 *)(p + 0x180) = s1;
        *(s32 *)(p + 0x198) = s2;
    }

    *(u32 *)(u + 0x834) = 0x038ac000U;
    *(u32 *)(u + 0x838) = 0x020ac000U;
    *(u32 *)(u + 0x83c) = 0x028ac000U;
    *(u32 *)(u + 0x840) = 0x030ac000U;
    *(u32 *)(u + 0x8ac) = 0x00002103U;
    *(u32 *)(u + 0x8b8) = 0x84000608U;
    *(u32 *)(u + 0x900) = 0x84000630U;
    *(u32 *)(u + 0x948) = 0x84000658U;
    *(u32 *)(u + 0x990) = 0x84000660U;

    *(u32 *)(u + 0x9d8) = 0x030ac000U;
    *(u32 *)(u + 0x9dc) = 0x038ac000U;
    *(u32 *)(u + 0x9e0) = 0x020ac000U;
    *(u32 *)(u + 0x9e4) = 0x028ac000U;
    *(u32 *)(u + 0xa50) = 0x00001032U;
    *(u32 *)(u + 0xa5c) = 0x84000610U;
    *(u32 *)(u + 0xaa4) = 0x84000638U;
    *(u32 *)(u + 0xaec) = 0x84000640U;
    *(u32 *)(u + 0xb34) = 0x84000668U;

    *(u32 *)(u + 0xb7c) = 0x028ac000U;
    *(u32 *)(u + 0xb80) = 0x030ac000U;
    *(u32 *)(u + 0xb84) = 0x038ac000U;
    *(u32 *)(u + 0xb88) = 0x020ac000U;
    *(u32 *)(u + 0xbf4) = 0x00000321U;
    *(u32 *)(u + 0xc00) = 0x84000618U;
    *(u32 *)(u + 0xc48) = 0x84000620U;
    *(u32 *)(u + 0xc90) = 0x84000648U;
    *(u32 *)(u + 0xcd8) = 0x84000670U;

    s32 c0 = mcu_cnt * 0x200000 + mcu_cnt * ((s32)half_blk - 1) * 0x20 + 0x8000;
    s32 c1 = mcu_cnt * 0x20 + 0x20bfe0;
    p = u + 0xd20;
    *(s32 *)(u + 0xdc4) = c0;
    for (;;) {
        *(s32 *)(p + 0x0a8) = c1;
        *(s32 *)(p + 0x0bc) = c0;
        *(s32 *)(p + 0x0c0) = c1;
        *(s32 *)(p + 0x104) = c0;
        *(s32 *)(p + 0x108) = c1;
        if (p + 0x1a4 >= u + 0x1068) break;
        *(s32 *)(p + 0x248) = c0;
        p += 0x1a4;
    }

    u32 c_blks = (blk_per_mcu - y_blks) >> 1;
    s32 y_off = (s32)(y_blks >> 1) * mcu_cnt * 0x20;
    s32 m_step = mcu_cnt * 0x20 + 0x1fffe;
    *(u32 *)(u + 0x10f0) = v3;
    *(u32 *)(u + 0x1138) = v3;
    *(s32 *)(u + 0x1108) = v2;
    *(s32 *)(u + 0x1120) = v2;
    *(s32 *)(u + 0x1150) = v2;
    *(s32 *)(u + 0x1168) = v2;
    *(s32 *)(u + 0x1198) = v2;
    *(s32 *)(u + 0x11b0) = v2;
    *(s32 *)(u + 0x11e0) = v2;
    *(s32 *)(u + 0x11f8) = v2;

    *(s32 *)(u + 0x12ac) = m_step;
    *(u32 *)(u + 0x12b4) = (u32)(mcu_cnt * 0x200000 + mcu_cnt * ((s32)(y_blks >> 1) - 1) * 0x20 + 0xc000);
    *(u32 *)(u + 0x12c4) = ((((u32)mcu_cnt * y_blks) & 0x3ffffffU) * 0x20U) + 0xffffU;
    *(s32 *)(u + 0x144c) = y_off - 0x78fffc00;
    *(s32 *)(u + 0x1450) = m_step;
    *(u32 *)(u + 0x1458) = (u32)(mcu_cnt * 0x200000 + mcu_cnt * ((s32)c_blks - 1) * 0x20 + 0xc000);
    *(s32 *)(u + 0x1464) = y_off - 0x7bf70000;
    *(u32 *)(u + 0x1468) = (u32)(mcu_cnt * (s32)c_blks * 0x40 + 0xffff);

    u32 flag = (mode_nz == 1) ? 1U : 0U;
    *(u32 *)(u + 0x13f4) = flag;
    *(u32 *)(u + 0x13fc) = flag;
    *(u32 *)(u + 0x1404) = flag;
    *(u32 *)(u + 0x140c) = flag;

    *(u32 *)(u + 0x15f0) = (u32)(mcu_cnt * (s32)y_blks * 8) - 0x79000000U;
    *(s32 *)(u + 0x15f8) = mcu_cnt * 0x10 + 0x87ff8;
    *(s32 *)(u + 0x1610) = mcu_cnt * 8 + 0x47ffc;
    *(s32 *)(u + 0x1614) = mcu_cnt * 0x80008 + 0xc000;
    me_tail_cache_8bd4c(u, 0x16f8);
}

/* @target 0x883035fc 0x300 jpeg_vme_build_dma_desc */
void jpeg_vme_build_dma_desc(u8 *ctx, s32 mcu_cnt, u8 *desc_base, s32 slot) {
    u32 y_base = *(u32 *)(ctx + 0x1b9c);
    u32 cb_base = *(u32 *)(ctx + 0x1bc8);
    u32 cr_base = *(u32 *)(ctx + 0x1bf4);
    u32 h_samp = *(u32 *)(ctx + 0x1b94);
    u32 batch = *(u32 *)(ctx + 0x1c50);
    u32 y_vme_off = 0, c_vme_off = 0;

    if (slot == 1) {
        y_vme_off = ((u32)((s32)batch - mcu_cnt) * h_samp & 0x1fffffffU) << 2;
        c_vme_off = ((u32)((s32)batch - mcu_cnt) * *(u32 *)(ctx + 0x1bc0) & 0x1fffffffU) << 2;
    }

    u32 i;
    u32 y_stride = *(u32 *)(ctx + 0x1b88);
    for (i = 0; i < 4; i++) {
        u32 *d = (u32 *)(desc_base + ((u32)slot * 16 + i) * 12);
        d[0] = ((y_base + (((y_stride * i) & 0x7fffffffU) >> 1) * 4) & 0x1fffffffU) | 0x40000000U;
        d[1] = ((((u32)mcu_cnt * h_samp & 0x1fffffffU) * 2 - 1) & 0xffffU) + 0x10000U;
        d[2] = i * 0x800 + y_vme_off;
    }

    if (*(s32 *)(ctx + 0x1b98) == 2) {
        u8 *p = desc_base + slot * 0xc0;
        for (i = 0; i < 4; i++, p += 12) {
            u32 *d = (u32 *)(p + 0x30);
            d[0] = ((y_base + ((((y_stride * i) & 0x7fffffffU) >> 1) + (y_stride & 0x1fffffffU) * 2) * 4) & 0x1fffffffU) | 0x40000000U;
            d[1] = ((((u32)mcu_cnt * h_samp & 0x1fffffffU) * 2 - 1) & 0xffffU) + 0x10000U;
            d[2] = (i * 0x100 + batch * h_samp) * 8 + y_vme_off;
        }
    }

    u32 cb_stride = *(u32 *)(ctx + 0x1bb4);
    u32 cb_h = *(u32 *)(ctx + 0x1bc0);
    {
        u8 *p = desc_base + slot * 0xc0;
        for (i = 0; i < 4; i++, p += 12) {
            u32 *d = (u32 *)(p + 0x60);
            d[0] = ((cb_base + (((cb_stride * i) & 0x7fffffffU) >> 1) * 4) & 0x1fffffffU) | 0x40000000U;
            d[1] = ((((u32)mcu_cnt * cb_h & 0x1fffffffU) * 2 - 1) & 0xffffU) + 0x10000U;
            d[2] = c_vme_off + 0x200 + i * 0x800;
        }
    }

    u32 cr_stride = *(u32 *)(ctx + 0x1be0);
    u32 cr_h = *(u32 *)(ctx + 0x1bec);
    {
        u8 *p = desc_base + slot * 0xc0;
        for (i = 0; i < 4; i++, p += 12) {
            u32 *d = (u32 *)(p + 0x90);
            d[0] = ((cr_base + (((cr_stride * i) & 0x7fffffffU) >> 1) * 4) & 0x1fffffffU) | 0x40000000U;
            d[1] = ((((u32)mcu_cnt * cr_h & 0x1fffffffU) * 2 - 1) & 0xffffU) + 0x10000U;
            d[2] = (i * 0x100 + batch * cr_h) * 8 + c_vme_off + 0x200;
        }
    }
    me_tail_cache_8bd4c(desc_base, 0x180);
}

/* @target 0x883038fc 0x4cc jpeg_vme_kick_idct */
void jpeg_vme_kick_idct(s32 mcu_cnt, u8 *ctx) {
    if (mcu_cnt != *(s32 *)(ctx + 0x3358)) {
        jpeg_vme_patch_ucode(ctx + 0x1c58, mcu_cnt, *(u32 *)(ctx + 0x3350), ctx[0x1b75], ctx[0x1c31]);
    }
    *(volatile u32 *)0x440ff004 |= 0x8000U;
    jpeg_csc_helper_209ec();
    vme_kick_mode_b(ctx + 0x1c58, 0x0e);
}
