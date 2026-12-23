#include "me_types.h"

extern void me_dcache_writeback_range(void *addr, u32 size);
extern void me_dcache_writeback_invalidate_all(void);
extern void me_rt_vme_hw_20f64(u32 desc, u32 count);
extern void vme_dma_load_a(const void *src, u32 vme_addr, u32 len);
extern void vme_dma_stride_a(u32 desc, u32 count, u32 stride, u32 a3, u32 a4, u32 a5);
extern void vme_dma_stride_b(u32 desc, u32 count, u32 a2, u32 a3, u32 a4, u32 a5);
extern void vme_dma_stride_d(u32 desc, u32 count, u32 stride, u32 a3, u32 a4, u32 a5);
extern void vme_cmd_21(u32 addr, u32 len);
extern void jpeg_csc_helper_209b4(void);

extern u32  mpeg4_arena_init(u32 arena, u32 base, u32 size);
extern u32  mpeg4_arena_alloc_core(u32 *arena, s32 size);
extern void mpeg4_arena_free_noop(u32 a0, u32 a1);

extern const u32 g_mpeg4_vme_const_c42dc[];
extern const u32 g_mpeg4_vme_const_c42ec[];
extern const u32 g_mpeg4_vme_const_c429c[];
extern const u32 g_mpeg4_vme_const_c42bc[];
extern const u32 g_mpeg4_vme_const_c438c[];
extern const u32 g_mpeg4_vme_const_c43cc[];
extern const u32 g_mpeg4_vme_const_c444c[];
extern const u32 g_mpeg4_vme_const_c42fc[];
extern const u32 g_mpeg4_vme_const_c430c[];
extern const u32 g_mpeg4_vme_const_c431c[];
extern const u32 g_mpeg4_vme_const_c432c[];
extern const u32 g_mpeg4_vme_const_c433c[];
extern const u32 g_mpeg4_vme_const_c4344[];
extern const u32 g_mpeg4_vme_const_c434c[];
extern const u32 g_mpeg4_vme_const_c436c[];

#define VME_CTRL_REG (*(volatile u32 *)0x440ff004)

/* @target 0x88357254 0x20 mpeg4_arena_free_obj */
void mpeg4_arena_free_obj(u32 *obj)
{
    mpeg4_arena_free_noop(*obj, (u32)obj);
}

/* @target 0x88357274 0x1c mpeg4_arena_alloc */
u32 mpeg4_arena_alloc(u32 owner, u32 size, u32 arena)
{
    (void)owner;
    return mpeg4_arena_alloc_core((u32 *)arena, (s32)size);
}

/* @target 0x88357290 0x1c mpeg4_arena_free */
void mpeg4_arena_free(u32 owner, u32 ptr, u32 arena)
{
    (void)owner;
    mpeg4_arena_free_noop(arena, ptr);
}

/* @target 0x883572ac 0x34 mpeg4_arena_init_from_buf */
u32 mpeg4_arena_init_from_buf(u32 buf, u32 size)
{
    if (buf == 0) {
        return 0;
    }
    return mpeg4_arena_init(buf, buf, size);
}

/* @target 0x883572e0 0xa0 mpeg4_vme_build_inter16_coeff_in */
void mpeg4_vme_build_inter16_coeff_in(u32 list, u32 count, u32 *desc)
{
    u32 i;
    u32 *src = (u32 *)(list + 4);
    u32 *dst = desc;

    for (i = 0; i < count; i++) {
        u32 addr = *src;
        u32 off = i * 0x80;
        dst[0] = (addr & 0x0fffffffU) | 0x40000000U;
        dst[1] = 0x3f;
        dst[2] = off;
        dst[3] = ((addr + 0x100) & 0x0fffffffU) | 0x40000000U;
        dst[4] = 0x3f;
        dst[5] = off + 0x1000;
        src += 2;
        dst += 6;
    }
    me_dcache_writeback_range(desc, count * 0x18);
}

/* @target 0x88357380 0x38 mpeg4_vme_kick_inter16_coeff_in */
void mpeg4_vme_kick_inter16_coeff_in(u32 count, u32 desc)
{
    VME_CTRL_REG |= 0x8000U;
    me_rt_vme_hw_20f64(desc, count << 1);
}

/* @target 0x883573b8 0x11c mpeg4_vme_build_inter8_coeff_in */
void mpeg4_vme_build_inter8_coeff_in(u32 list0, u32 list1, u32 count0, u32 count1, u32 *desc)
{
    u32 i, idx = 0;
    u32 *src, *dst;

    src = (u32 *)(list0 + 4);
    dst = desc;
    for (i = 0; i < count0; i++, idx++) {
        u32 off = (idx >> 1) * 0x40;
        dst[0] = (*src & 0x0fffffffU) | 0x40000000U;
        dst[1] = 0x1f;
        dst[2] = (idx & 1) ? (off + 0x1000) : off;
        src += 2;
        dst += 3;
    }
    src = (u32 *)(list1 + 4);
    for (i = 0; i < count1; i++, idx++) {
        u32 off = (idx >> 1) * 0x40;
        dst[0] = (*src & 0x0fffffffU) | 0x40000000U;
        dst[1] = 0x1f;
        dst[2] = (idx & 1) ? (off + 0x1000) : off;
        src += 2;
        dst += 3;
    }
    me_dcache_writeback_range(desc, (count0 + count1) * 0xc);
}

/* @target 0x883574d4 0x34 mpeg4_vme_kick_dma_in */
void mpeg4_vme_kick_dma_in(u32 count, u32 desc)
{
    VME_CTRL_REG |= 0x8000U;
    me_rt_vme_hw_20f64(desc, count);
}

/* @target 0x88357508 0x11c mpeg4_vme_build_intra_in_desc */
void mpeg4_vme_build_intra_in_desc(u32 list0, u32 list1, u32 count0, u32 count1, u32 *desc)
{
    u32 i, idx = 0;
    u32 *src, *dst;

    src = (u32 *)(list0 + 4);
    dst = desc;
    for (i = 0; i < count0; i++, idx++) {
        u32 off = (idx >> 1) * 0x40;
        dst[0] = (*src & 0x0fffffffU) | 0x40000000U;
        dst[1] = 0x1f;
        dst[2] = (idx & 1) ? (off + 0x1000) : off;
        src += 2;
        dst += 3;
    }
    src = (u32 *)(list1 + 4);
    for (i = 0; i < count1; i++, idx++) {
        u32 off = (idx >> 1) * 0x40;
        dst[0] = (*src & 0x0fffffffU) | 0x40000000U;
        dst[1] = 0x1f;
        dst[2] = (idx & 1) ? (off + 0x1000) : off;
        src += 2;
        dst += 3;
    }
    me_dcache_writeback_range(desc, (count0 + count1) * 0xc);
}

/* @target 0x88357624 0xdc mpeg4_vme_build_intra_out_desc */
void mpeg4_vme_build_intra_out_desc(u32 *list0, u32 *list1, u32 count0, u32 count1, u32 *desc)
{
    u32 i, vme_off = 0x1800;
    u32 *dst = desc;

    for (i = 0; i < count0; i++) {
        dst[0] = (*list0 & 0x0fffffffU) | 0x40000000U;
        dst[1] = 0x00070001U;
        dst[2] = vme_off;
        list0 += 2;
        vme_off += 0x10;
        dst += 3;
    }
    for (i = 0; i < count1; i++) {
        dst[0] = (*list1 & 0x0fffffffU) | 0x40000000U;
        dst[1] = 0x00070001U;
        dst[2] = vme_off;
        list1 += 2;
        vme_off += 0x10;
        dst += 3;
    }
    me_dcache_writeback_invalidate_all();
}

/* @target 0x88357700 0x48 mpeg4_vme_kick_intra_out */
void mpeg4_vme_kick_intra_out(u32 count, u32 stride, u32 desc)
{
    VME_CTRL_REG |= 0x8000U;
    vme_dma_stride_d(desc, count, stride, 1, 0xfffffc00U, 8);
}

/* @target 0x88357748 0xb8 mpeg4_vme_patch_idct_stage0 */
void mpeg4_vme_patch_idct_stage0(s32 count, u32 ucode)
{
    s32 n = count - 1;
    *(s32 *)(ucode + 0x0d8) = n * 0x40 + 0x40c000;
    *(s32 *)(ucode + 0x0f0) = n * 0x20 + 0x20c000;
    *(s32 *)(ucode + 0x108) = n * 0x10 + 0x10c000;
    *(s32 *)(ucode + 0x168) = n * 0x40 + 0x40c000;
    *(s32 *)(ucode + 0x180) = n * 0x20 + 0x20c000;
    *(s32 *)(ucode + 0x198) = n * 0x10 + 0x10c000;
    me_dcache_writeback_range((void *)(ucode + 0x0d8), 4);
    me_dcache_writeback_range((void *)(ucode + 0x0f0), 4);
    me_dcache_writeback_range((void *)(ucode + 0x108), 4);
    me_dcache_writeback_range((void *)(ucode + 0x168), 4);
    me_dcache_writeback_range((void *)(ucode + 0x180), 4);
    me_dcache_writeback_range((void *)(ucode + 0x198), 4);
}

/* @target 0x88357800 0x74 mpeg4_vme_patch_idct_stage1 */
void mpeg4_vme_patch_idct_stage1(s32 count, u32 ucode)
{
    s32 v = count * 0x10 + 0x1fffe;
    *(s32 *)(ucode + 0x0a0) = v;
    *(s32 *)(ucode + 0x0b8) = v;
    *(s32 *)(ucode + 0x0e8) = v;
    *(s32 *)(ucode + 0x100) = v;
    me_dcache_writeback_range((void *)(ucode + 0x0a0), 4);
    me_dcache_writeback_range((void *)(ucode + 0x0b8), 4);
    me_dcache_writeback_range((void *)(ucode + 0x0e8), 4);
    me_dcache_writeback_range((void *)(ucode + 0x100), 4);
}

/* @target 0x88357874 0xe8 mpeg4_vme_patch_idct_stage2 */
void mpeg4_vme_patch_idct_stage2(s32 count, u32 ucode)
{
    s32 v = count * 0x10 + 0x2bffe;
    s32 a = count * 0x40 + 0x8bff8;
    *(s32 *)(ucode + 0x088) = a;
    *(s32 *)(ucode + 0x0a0) = v;
    *(s32 *)(ucode + 0x0b8) = v;
    *(s32 *)(ucode + 0x0d0) = a;
    *(s32 *)(ucode + 0x0e8) = v;
    *(s32 *)(ucode + 0x100) = v;
    *(s32 *)(ucode + 0x130) = v;
    *(s32 *)(ucode + 0x148) = v;
    *(s32 *)(ucode + 0x178) = v;
    *(s32 *)(ucode + 0x190) = v;
    me_dcache_writeback_range((void *)(ucode + 0x088), 4);
    me_dcache_writeback_range((void *)(ucode + 0x0a0), 4);
    me_dcache_writeback_range((void *)(ucode + 0x0b8), 4);
    me_dcache_writeback_range((void *)(ucode + 0x0d0), 4);
    me_dcache_writeback_range((void *)(ucode + 0x0e8), 4);
    me_dcache_writeback_range((void *)(ucode + 0x100), 4);
    me_dcache_writeback_range((void *)(ucode + 0x130), 4);
    me_dcache_writeback_range((void *)(ucode + 0x148), 4);
    me_dcache_writeback_range((void *)(ucode + 0x178), 4);
    me_dcache_writeback_range((void *)(ucode + 0x190), 4);
}

/* @target 0x8835795c 0xc8 mpeg4_vme_patch_idct_stage3 */
void mpeg4_vme_patch_idct_stage3(s32 count, u32 ucode)
{
    s32 v = count * 0x10 + 0x107ff0;
    *(s32 *)(ucode + 0x090) = count + 0x1bfff;
    *(s32 *)(ucode + 0x0a8) = count * 0x10 + 0x10bff0;
    *(s32 *)(ucode + 0x0f0) = count * 0x10 + 0x10bff0;
    *(s32 *)(ucode + 0x11c) = count + 0x17fff;
    *(s32 *)(ucode + 0x14c) = v;
    *(s32 *)(ucode + 0x164) = count + 0x17fff;
    *(s32 *)(ucode + 0x194) = v;
    me_dcache_writeback_range((void *)(ucode + 0x090), 4);
    me_dcache_writeback_range((void *)(ucode + 0x0a8), 4);
    me_dcache_writeback_range((void *)(ucode + 0x0f0), 4);
    me_dcache_writeback_range((void *)(ucode + 0x11c), 4);
    me_dcache_writeback_range((void *)(ucode + 0x14c), 4);
    me_dcache_writeback_range((void *)(ucode + 0x164), 4);
    me_dcache_writeback_range((void *)(ucode + 0x194), 4);
}

/* @target 0x88357a24 0x74 mpeg4_vme_patch_idct_stage4 */
void mpeg4_vme_patch_idct_stage4(s32 count, u32 ucode)
{
    s32 v = count * 0x10 + 0x1fffe;
    *(s32 *)(ucode + 0x0a0) = v;
    *(s32 *)(ucode + 0x0b8) = v;
    *(s32 *)(ucode + 0x0e8) = v;
    *(s32 *)(ucode + 0x100) = v;
    me_dcache_writeback_range((void *)(ucode + 0x0a0), 4);
    me_dcache_writeback_range((void *)(ucode + 0x0b8), 4);
    me_dcache_writeback_range((void *)(ucode + 0x0e8), 4);
    me_dcache_writeback_range((void *)(ucode + 0x100), 4);
}

/* @target 0x88357a98 0xe8 mpeg4_vme_patch_idct_stage5 */
void mpeg4_vme_patch_idct_stage5(s32 count, u32 ucode)
{
    s32 v = count * 0x10 + 0x2bffe;
    s32 a = count * 0x40 + 0x8bff8;
    *(s32 *)(ucode + 0x088) = a;
    *(s32 *)(ucode + 0x0a0) = v;
    *(s32 *)(ucode + 0x0b8) = v;
    *(s32 *)(ucode + 0x0d0) = a;
    *(s32 *)(ucode + 0x0e8) = v;
    *(s32 *)(ucode + 0x100) = v;
    *(s32 *)(ucode + 0x130) = v;
    *(s32 *)(ucode + 0x148) = v;
    *(s32 *)(ucode + 0x178) = v;
    *(s32 *)(ucode + 0x190) = v;
    me_dcache_writeback_range((void *)(ucode + 0x088), 4);
    me_dcache_writeback_range((void *)(ucode + 0x0a0), 4);
    me_dcache_writeback_range((void *)(ucode + 0x0b8), 4);
    me_dcache_writeback_range((void *)(ucode + 0x0d0), 4);
    me_dcache_writeback_range((void *)(ucode + 0x0e8), 4);
    me_dcache_writeback_range((void *)(ucode + 0x100), 4);
    me_dcache_writeback_range((void *)(ucode + 0x130), 4);
    me_dcache_writeback_range((void *)(ucode + 0x148), 4);
    me_dcache_writeback_range((void *)(ucode + 0x178), 4);
    me_dcache_writeback_range((void *)(ucode + 0x190), 4);
}

/* @target 0x88357b80 0x70 mpeg4_vme_patch_idct_common */
void mpeg4_vme_patch_idct_common(s32 count, u32 *ptrs)
{
    mpeg4_vme_patch_idct_stage0(count, ptrs[0]);
    mpeg4_vme_patch_idct_stage1(count, ptrs[1]);
    mpeg4_vme_patch_idct_stage2(count, ptrs[2]);
    mpeg4_vme_patch_idct_stage3(count, ptrs[3]);
    mpeg4_vme_patch_idct_stage4(count, ptrs[4]);
    mpeg4_vme_patch_idct_stage5(count, ptrs[5]);
}

/* @target 0x88357bf0 0x60 mpeg4_vme_patch_inter16_pre */
void mpeg4_vme_patch_inter16_pre(s32 count, u32 ucode)
{
    *(s32 *)(ucode + 0x0a8) = count * 0x80 + 0x80bf80;
    *(s32 *)(ucode + 0x108) = count * 0x80 + 0x4bffc;
    me_dcache_writeback_range((void *)(ucode + 0x0a8), 4);
    me_dcache_writeback_range((void *)(ucode + 0x108), 4);
}

/* @target 0x88357c50 0x70 mpeg4_vme_patch_8x8_pre */
void mpeg4_vme_patch_8x8_pre(s32 count, u32 ucode)
{
    *(u32 *)(ucode + 0x0a8) = ((u32)(count + 1) >> 1) * 0x40 + 0x40bfc0;
    *(s32 *)(ucode + 0x108) = count * 0x20 + 0x4bffc;
    me_dcache_writeback_range((void *)(ucode + 0x0a8), 4);
    me_dcache_writeback_range((void *)(ucode + 0x108), 4);
}

/* @target 0x88357cc0 0xa8 mpeg4_vme_patch_intra_post */
void mpeg4_vme_patch_intra_post(s32 count, u32 ucode)
{
    s32 v0 = count * 0x10 + 0x10bff0;
    s32 v1 = count * 0x20 + 0x20bfe0;
    *(s32 *)(ucode + 0x120) = v0;
    *(s32 *)(ucode + 0x138) = v0;
    *(s32 *)(ucode + 0x150) = v1;
    *(s32 *)(ucode + 0x168) = v0;
    *(s32 *)(ucode + 0x180) = v0;
    *(s32 *)(ucode + 0x198) = v1;
    me_dcache_writeback_range((void *)(ucode + 0x120), 4);
    me_dcache_writeback_range((void *)(ucode + 0x138), 4);
    me_dcache_writeback_range((void *)(ucode + 0x150), 4);
    me_dcache_writeback_range((void *)(ucode + 0x168), 4);
    me_dcache_writeback_range((void *)(ucode + 0x180), 4);
    me_dcache_writeback_range((void *)(ucode + 0x198), 4);
}

/* @target 0x88357d68 0xa4 mpeg4_vme_patch_inter16_post0 */
void mpeg4_vme_patch_inter16_post0(s32 count, u32 ucode)
{
    s32 v = count * 0x40 + 0x40bfc0;
    *(s32 *)(ucode + 0x090) = count + 0x1bfff;
    *(s32 *)(ucode + 0x0a8) = v;
    *(s32 *)(ucode + 0x0c0) = v;
    *(s32 *)(ucode + 0x0d8) = count + 0x1bfff;
    *(s32 *)(ucode + 0x0f0) = v;
    *(s32 *)(ucode + 0x108) = v;
    me_dcache_writeback_range((void *)(ucode + 0x090), 4);
    me_dcache_writeback_range((void *)(ucode + 0x0a8), 4);
    me_dcache_writeback_range((void *)(ucode + 0x0c0), 4);
    me_dcache_writeback_range((void *)(ucode + 0x0d8), 4);
    me_dcache_writeback_range((void *)(ucode + 0x0f0), 4);
    me_dcache_writeback_range((void *)(ucode + 0x108), 4);
}

/* @target 0x88357e0c 0xc4 mpeg4_vme_patch_inter8_post0 */
void mpeg4_vme_patch_inter8_post0(s32 count, u32 ucode)
{
    s32 v0 = count + 0x1bfff;
    s32 v1 = count * 0x10 + 0x10bff0;
    *(s32 *)(ucode + 0x090) = v0;
    *(s32 *)(ucode + 0x0a8) = v1;
    *(s32 *)(ucode + 0x0d8) = v0;
    *(s32 *)(ucode + 0x108) = v1;
    *(s32 *)(ucode + 0x120) = v0;
    *(s32 *)(ucode + 0x138) = v1;
    *(s32 *)(ucode + 0x168) = v0;
    *(s32 *)(ucode + 0x198) = v1;
    me_dcache_writeback_range((void *)(ucode + 0x090), 4);
    me_dcache_writeback_range((void *)(ucode + 0x0a8), 4);
    me_dcache_writeback_range((void *)(ucode + 0x0d8), 4);
    me_dcache_writeback_range((void *)(ucode + 0x108), 4);
    me_dcache_writeback_range((void *)(ucode + 0x120), 4);
    me_dcache_writeback_range((void *)(ucode + 0x138), 4);
    me_dcache_writeback_range((void *)(ucode + 0x168), 4);
    me_dcache_writeback_range((void *)(ucode + 0x198), 4);
}

/* @target 0x88357ed0 0xf0 mpeg4_vme_patch_inter16_post1 */
void mpeg4_vme_patch_inter16_post1(s32 count, u32 ucode)
{
    s32 v = count * 0x40 + 0xffff;
    u32 off;
    for (off = 0x88; off <= 0x190; off += 0x18) {
        *(s32 *)(ucode + off) = v;
        me_dcache_writeback_range((void *)(ucode + off), 4);
    }
}

/* @target 0x88357fc0 0xf0 mpeg4_vme_patch_inter8_post1 */
void mpeg4_vme_patch_inter8_post1(s32 count, u32 ucode)
{
    s32 v = count * 0x10 + 0xffff;
    u32 off;
    for (off = 0x88; off <= 0x190; off += 0x18) {
        *(s32 *)(ucode + off) = v;
        me_dcache_writeback_range((void *)(ucode + off), 4);
    }
}

/* @target 0x883580b0 0x4c mpeg4_vme_patch_intra_ucode */
void mpeg4_vme_patch_intra_ucode(s32 count, u32 *ptrs)
{
    mpeg4_vme_patch_8x8_pre(count, ptrs[0]);
    mpeg4_vme_patch_idct_common(count, ptrs + 1);
    mpeg4_vme_patch_intra_post(count, ptrs[7]);
}

/* @target 0x883580fc 0x58 mpeg4_vme_patch_inter16_ucode */
void mpeg4_vme_patch_inter16_ucode(s32 count, u32 *ptrs)
{
    mpeg4_vme_patch_inter16_pre(count, ptrs[0]);
    mpeg4_vme_patch_idct_common(count << 2, ptrs + 1);
    mpeg4_vme_patch_inter16_post0(count, ptrs[7]);
    mpeg4_vme_patch_inter16_post1(count, ptrs[8]);
}

/* @target 0x88358154 0x58 mpeg4_vme_patch_inter8_ucode */
void mpeg4_vme_patch_inter8_ucode(s32 count, u32 *ptrs)
{
    mpeg4_vme_patch_8x8_pre(count, ptrs[0]);
    mpeg4_vme_patch_idct_common(count, ptrs + 1);
    mpeg4_vme_patch_inter8_post0(count, ptrs[7]);
    mpeg4_vme_patch_inter8_post1(count, ptrs[8]);
}

/* @target 0x883581ac 0x1c0 mpeg4_vme_load_constants */
void mpeg4_vme_load_constants(void)
{
    vme_dma_load_a(g_mpeg4_vme_const_c42dc, 0x8bfc, 4);    jpeg_csc_helper_209b4();
    vme_dma_load_a(g_mpeg4_vme_const_c42ec, 0x9bfc, 4);    jpeg_csc_helper_209b4();
    vme_dma_load_a(g_mpeg4_vme_const_c429c, 0x83f8, 8);    jpeg_csc_helper_209b4();
    vme_dma_load_a(g_mpeg4_vme_const_c42bc, 0x8bf4, 8);    jpeg_csc_helper_209b4();
    vme_dma_load_a(g_mpeg4_vme_const_c438c, 0x83ca, 0x10); jpeg_csc_helper_209b4();
    vme_dma_load_a(g_mpeg4_vme_const_c43cc, 0x93ca, 0x20); jpeg_csc_helper_209b4();
    vme_dma_load_a(g_mpeg4_vme_const_c444c, 0x9bca, 0x20); jpeg_csc_helper_209b4();
    vme_dma_load_a(g_mpeg4_vme_const_c42fc, 0x93f4, 4);    jpeg_csc_helper_209b4();
    vme_dma_load_a(g_mpeg4_vme_const_c430c, 0x9bf0, 4);    jpeg_csc_helper_209b4();
    vme_dma_load_a(g_mpeg4_vme_const_c431c, 0x83f4, 4);    jpeg_csc_helper_209b4();
    vme_dma_load_a(g_mpeg4_vme_const_c432c, 0x93f0, 4);    jpeg_csc_helper_209b4();
    vme_dma_load_a(g_mpeg4_vme_const_c433c, 0x8bf2, 2);    jpeg_csc_helper_209b4();
    vme_dma_load_a(g_mpeg4_vme_const_c4344, 0x9bee, 2);    jpeg_csc_helper_209b4();
    vme_dma_load_a(g_mpeg4_vme_const_c434c, 0x83ec, 8);    jpeg_csc_helper_209b4();
    vme_dma_load_a(g_mpeg4_vme_const_c436c, 0x8bea, 8);    jpeg_csc_helper_209b4();
}

/* @target 0x8835836c 0xc4 mpeg4_vme_clear_inter16_coeff */
void mpeg4_vme_clear_inter16_coeff(u32 count, const u32 *in_desc, u32 *clear_desc)
{
    u32 i;
    u32 *dst = clear_desc;

    vme_cmd_21(0, 2);
    for (i = 0; i < count; i++) {
        dst[0] = *in_desc;
        dst[1] = 0x7f;
        dst[2] = 0;
        in_desc += 6;
        dst += 3;
    }
    me_dcache_writeback_range(clear_desc, count * 0xc);
    jpeg_csc_helper_209b4();
    VME_CTRL_REG |= 0x8000U;
    vme_dma_stride_b((u32)clear_desc, count, 0, 1, 0, 2);
}

/* @target 0x88358430 0xa0 mpeg4_vme_clear_coeff_out */
void mpeg4_vme_clear_coeff_out(u32 count, u32 *desc)
{
    u32 i;
    u32 *p = desc + 2;

    vme_cmd_21(0, 2);
    for (i = 0; i < count; i++) {
        *p = 0;
        p += 3;
    }
    me_dcache_writeback_range(desc, count * 0xc);
    jpeg_csc_helper_209b4();
    VME_CTRL_REG |= 0x8000U;
    vme_dma_stride_b((u32)desc, count, 0, 1, 0, 2);
}

/* @target 0x883584d0 0x138 mpeg4_vme_build_inter8_pred_in */
void mpeg4_vme_build_inter8_pred_in(s32 count0, s32 count1, s32 stride0, s32 stride1,
                                    u32 *desc, const u32 *list0, const u32 *list1)
{
    s32 i;
    u32 vme_off = 0x8000;
    u32 *dst = desc;

    for (i = 0; i < count0; i++) {
        u32 addr = *list0;
        dst[0] = (addr & 0x0fffffffU) | 0x40000000U;
        dst[1] = 0x00030001U;
        dst[2] = vme_off;
        dst[3] = ((addr + (u32)(stride0 * 4)) & 0x0fffffffU) | 0x40000000U;
        dst[4] = 0x00030001U;
        dst[5] = vme_off + 4;
        list0 += 2;
        vme_off += 8;
        dst += 6;
    }
    for (i = 0; i < count1; i++) {
        u32 addr = *list1;
        dst[0] = (addr & 0x0fffffffU) | 0x40000000U;
        dst[1] = 0x00030001U;
        dst[2] = vme_off;
        dst[3] = ((addr + (u32)(stride1 * 4)) & 0x0fffffffU) | 0x40000000U;
        dst[4] = 0x00030001U;
        dst[5] = vme_off + 4;
        list1 += 2;
        vme_off += 8;
        dst += 6;
    }
    me_dcache_writeback_range(desc, (u32)(count0 + count1) * 0x18);
}

/* @target 0x88358608 0xe8 mpeg4_vme_build_inter16_pred_in */
void mpeg4_vme_build_inter16_pred_in(s32 count, s32 stride, u32 *desc, const u32 *list)
{
    s32 i;
    u32 vme_off = 0x8000;
    u32 *dst = desc;

    for (i = 0; i < count; i++) {
        u32 addr = *list;
        dst[0]  = (addr & 0x0fffffffU) | 0x40000000U;
        dst[1]  = 0x00030003U;
        dst[2]  = vme_off;
        dst[3]  = ((addr + (u32)(stride * 4)) & 0x0fffffffU) | 0x40000000U;
        dst[4]  = 0x00030003U;
        dst[5]  = vme_off + 8;
        dst[6]  = ((addr + (u32)(stride * 8)) & 0x0fffffffU) | 0x40000000U;
        dst[7]  = 0x00030003U;
        dst[8]  = vme_off + 0x10;
        dst[9]  = ((addr + (u32)(stride * 12)) & 0x0fffffffU) | 0x40000000U;
        dst[10] = 0x00030003U;
        dst[11] = vme_off + 0x18;
        list += 2;
        vme_off += 0x20;
        dst += 12;
    }
    me_dcache_writeback_range(desc, (u32)count * 0x30);
}

/* @target 0x883586f0 0x98 mpeg4_vme_build_inter8_out_desc */
void mpeg4_vme_build_inter8_out_desc(u32 count0, u32 count1, u32 desc)
{
    u32 i, off = 0;
    u32 p = desc;

    for (i = 0; i < count0 + count1; i++) {
        *(u32 *)(p + 0x08) = off;
        *(u32 *)(p + 0x14) = off + 4;
        off += 8;
        p += 0x18;
    }
    me_dcache_writeback_invalidate_all();
}

/* @target 0x88358788 0x50 mpeg4_vme_build_inter16_out_desc */
void mpeg4_vme_build_inter16_out_desc(s32 count, u32 desc)
{
    s32 i;
    u32 off = 0;
    u32 p = desc;

    for (i = 0; i < count; i++) {
        *(u32 *)(p + 0x08) = off;
        *(u32 *)(p + 0x14) = off + 8;
        *(u32 *)(p + 0x20) = off + 0x10;
        *(u32 *)(p + 0x2c) = off + 0x18;
        off += 0x20;
        p += 0x30;
    }
    me_dcache_writeback_invalidate_all();
}

/* @target 0x883587d8 0x4c mpeg4_vme_kick_inter8_pred_in */
void mpeg4_vme_kick_inter8_pred_in(s32 count, u32 stride, u32 desc)
{
    VME_CTRL_REG |= 0x8000U;
    vme_dma_stride_a(desc, (u32)(count << 1), stride, 1, 0x400, 2);
}
