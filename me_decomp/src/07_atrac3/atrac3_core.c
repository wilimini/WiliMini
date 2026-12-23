#include "me_types.h"

extern int  me_bus_clk_enable(void);
extern int  me_vme_bus_enable(void);
extern int  me_vme_bus_disable(void);
extern void vme_dma_load_c(u32 addr, u32 vme_dst, u32 count);
extern void vme_dma_2d_c(u32 addr, u32 vme_dst, u32 w, u32 h, u32 s, u32 p5, u32 p6, u32 c2);
extern void vme_dma_2d_d(u32 addr, u32 vme_dst, u32 w, u32 h, u32 s, u32 p5, u32 p6, u32 c2);
extern void vme_cmd_18_sync(void);
extern void vme_cmd_08(void);
extern void vme_wait_dma(void);
extern void vme_wait_dsp(void);
extern void me_dcache_writeback_range(void *addr, u32 size);
extern int  me_dcache_invalidate_range(void *addr, u32 size);
extern void atrac3_fn_35a1c(void);
extern void atrac3_fn_38048(u32 a0, u32 a1, u32 a2, u32 a3, s32 p4, u32 p5);

extern const u32 g_atrac3_vme_tbl[];    /* @ 0x0036ac90 */
extern const u8  g_atrac3_ucode_a[];    /* @ 0x00371abc */
extern const u8  g_atrac3_ucode_b[];    /* @ 0x0036dc64 */

#define VME_DSP(off) MMIO32(0x440f8000u + (off))

void atrac3_vme_flush_ctx(u8 *ctx);
void atrac3_vme_load_tables(void);
void atrac3_vme_load_tbl_part2(void);
void atrac3_vme_set_gain_shifts(s32 shift);
void atrac3_vme_set_band_ptr(u32 off);

// @target 0x88334468 0x0c me_cmd_atrac3_close
u32 me_cmd_atrac3_close(void)
{
    return 0x00030600u;
}

// @target 0x88334474 0x38 me_cmd_atrac3_reset
u32 me_cmd_atrac3_reset(s32 mode, u32 *out_size, u32 *out_err)
{
    if (mode == 2) {
        *out_size = 0x00003de0u;
        *out_err = 0;
        return 0;
    }
    *out_size = 0;
    *out_err = 0x186u;
    return 0x80004005u;
}

// @target 0x8833478c 0x10 me_cmd_atrac3_get_ctx_size
u32 me_cmd_atrac3_get_ctx_size(u32 *out_val, u8 *ctx)
{
    *out_val = *(u32 *)(ctx + 0x3dd8);
    return 0;
}

// @target 0x88334b64 0x38 atrac3_map_coding_mode
void atrac3_map_coding_mode(s32 mode, u32 *out_a, u32 *out_b)
{
    if (mode == 0) {
        *out_a = 0;
        *out_b = 2;
    } else if (mode == 1) {
        *out_a = 2;
        *out_b = 2;
    } else {
        *out_a = 1;
        *out_b = 1;
    }
}

// @target 0x88335160 0x78 atrac3_vme_dma_pcm_out
void atrac3_vme_dma_pcm_out(u32 base, s32 ch, s32 nch, s32 coding_mode, s32 block_len)
{
    s32 stride_ch = (coding_mode == 0x11) ? 2 : nch;
    vme_dma_2d_d(base + (u32)(ch * block_len * 2), 0, (u32)block_len,
                 (u32)(0x400 / block_len), (u32)(stride_ch * block_len), 0x800, 1, 4);
    vme_wait_dma();
}

// @target 0x8833594c 0x24 atrac3_vme_sync_all
void atrac3_vme_sync_all(u8 *ctx)
{
    atrac3_vme_flush_ctx(ctx);
    atrac3_vme_load_tables();
}

// @target 0x88335970 0x1c atrac3_vme_flush_wrap
void atrac3_vme_flush_wrap(u8 *ctx)
{
    atrac3_vme_flush_ctx(ctx);
}

// @target 0x8833598c 0x6c atrac3_vme_flush_ctx
void atrac3_vme_flush_ctx(u8 *ctx)
{
    u8 *addr = ctx + 0xb80;
    MMIO32(0x44020000) = 0;
    me_dcache_writeback_range(addr, 0x2000);
    vme_dma_2d_c((u32)addr, 0x8000, 0x800, 1, 0, 0, 0, 0xffff);
    vme_wait_dma();
    me_dcache_invalidate_range(addr, 0x2000);
}

// @target 0x883359f8 0x24 atrac3_vme_load_tables
void atrac3_vme_load_tables(void)
{
    atrac3_fn_35a1c();
    atrac3_vme_load_tbl_part2();
}

// @target 0x88335bbc 0x50 atrac3_vme_load_tbl_part2
void atrac3_vme_load_tbl_part2(void)
{
    int i;
    for (i = 0; i < 48; i += 2) {
        MMIO32(0x44020d00u + (u32)(i * 4)) = g_atrac3_vme_tbl[i];
        MMIO32(0x44022d04u + (u32)(i * 4)) = g_atrac3_vme_tbl[i + 1];
    }
}

// @target 0x88336aec 0x7c atrac3_vme_run_imdct
void atrac3_vme_run_imdct(u8 *ctx)
{
    me_vme_bus_enable();
    vme_dma_load_c((u32)g_atrac3_ucode_a, 0, 0x69);
    vme_wait_dma();
    s32 shift = *(s32 *)(ctx + 0x3ddc);
    if (shift != 0) {
        atrac3_vme_set_gain_shifts(shift);
    }
    vme_cmd_18_sync();
    vme_wait_dsp();
    vme_cmd_08();
    me_vme_bus_disable();
}

// @target 0x88336b68 0x4c atrac3_vme_set_gain_shifts
void atrac3_vme_set_gain_shifts(s32 shift)
{
    VME_DSP(0x00) = (u32)shift + 0x02200c40u;
    VME_DSP(0x04) = (u32)shift + 0x02a00c40u;
    VME_DSP(0x08) = (u32)shift + 0x03200c40u;
    VME_DSP(0x0c) = (u32)shift + 0x03a00c40u;
}

// @target 0x88336bb4 0x38 atrac3_vec_scale_s32
void atrac3_vec_scale_s32(s32 *buf, s32 count, s32 scale)
{
    s32 *p = buf + count;
    while (count > 0) {
        p--;
        *p = scale * (*p);
        count--;
    }
}

// @target 0x883374e8 0x10 atrac3_vme_set_cc_flag
void atrac3_vme_set_cc_flag(void)
{
    VME_DSP(0xcc) = 0x80000000u;
}

// @target 0x88337e1c 0x24 atrac3_vme_set_band_ptr
void atrac3_vme_set_band_ptr(u32 off)
{
    u32 v = off + 0x84000000u;
    VME_DSP(0x09c) = v;
    VME_DSP(0x0e4) = v;
    VME_DSP(0x12c) = v;
    VME_DSP(0x174) = v;
}

// @target 0x88337e40 0x64 atrac3_vme_setup_qmf_a
void atrac3_vme_setup_qmf_a(u32 off, s32 shift)
{
    u32 s = (u32)(-shift);
    VME_DSP(0x000) = s + 0x03a00c56u;
    VME_DSP(0x004) = s + 0x12a00c56u;
    VME_DSP(0x008) = s + 0x23a00c56u;
    VME_DSP(0x00c) = s + 0x02a00c56u;
    VME_DSP(0x0e4) = off + 0x84000000u;
    VME_DSP(0x174) = off + 0x84000000u;
}

// @target 0x88337ea4 0x64 atrac3_vme_setup_qmf_b
void atrac3_vme_setup_qmf_b(u32 off, s32 shift)
{
    u32 s = (u32)(-shift);
    VME_DSP(0x000) = s + 0x13200c56u;
    VME_DSP(0x004) = s + 0x02200c56u;
    VME_DSP(0x008) = s + 0x33208c56u;
    VME_DSP(0x00c) = s + 0x12200c56u;
    VME_DSP(0x09c) = off + 0x84000000u;
    VME_DSP(0x12c) = off + 0x84000000u;
}

// @target 0x88337f08 0x64 atrac3_vme_setup_qmf_c
void atrac3_vme_setup_qmf_c(u32 off, s32 shift)
{
    u32 s = (u32)(-shift);
    VME_DSP(0x000) = s + 0x02200c56u;
    VME_DSP(0x004) = s + 0x13200c56u;
    VME_DSP(0x008) = s + 0x22200c56u;
    VME_DSP(0x00c) = s + 0x03200c56u;
    VME_DSP(0x09c) = off + 0x84000000u;
    VME_DSP(0x12c) = off + 0x84000000u;
}

// @target 0x88337f6c 0x64 atrac3_vme_setup_qmf_d
void atrac3_vme_setup_qmf_d(u32 off, s32 shift)
{
    u32 s = (u32)(-shift);
    VME_DSP(0x000) = s + 0x12a00c56u;
    VME_DSP(0x004) = s + 0x03a00c56u;
    VME_DSP(0x008) = s + 0x32a08c56u;
    VME_DSP(0x00c) = s + 0x13a00c56u;
    VME_DSP(0x0e4) = off + 0x84000000u;
    VME_DSP(0x174) = off + 0x84000000u;
}

// @target 0x88337fd0 0x78 atrac3_vme_dispatch_qmf
void atrac3_vme_dispatch_qmf(s32 ch, u32 p1)
{
    if (ch == 0) {
        atrac3_fn_38048(0x44000800u, 0x44002800u, 0x44006800u, 0x44004800u, 0, p1);
    } else {
        atrac3_fn_38048(0x44002400u, 0x44000400u, 0x44004400u, 0x44006400u, ch, p1);
    }
}

// @target 0x883388b8 0x34 atrac3_clamp_signed_bits
s32 atrac3_clamp_signed_bits(s32 val, u32 bits)
{
    if (bits == 0) {
        return val;
    }
    s32 lim = 1 << ((bits - 1u) & 31u);
    if (val > lim - 1) return lim - 1;
    if (val < -lim)    return -lim;
    return val;
}

// @target 0x88338cf4 0x1c atrac3_bit_length
s32 atrac3_bit_length(s32 val)
{
    s32 n = 0;
    while (val > 0) {
        val >>= 1;
        n++;
    }
    return n;
}
