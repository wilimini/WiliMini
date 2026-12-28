/* Pure-ME MMIO runtime for PSP VME2: clock/reset control, scratchpad wipe,
 * Sony-compatible scatter-gather DMAC descriptor lists (0x64 / 0x75 / 0x7d),
 * and hardware context-chaining (vme_kick_mode_a, 0x1f).
 *
 * Runs entirely on the Media Engine under Custom Core with interrupts
 * disabled (pure polling, zero Sony firmware ROM calls, zero CP0 HALT). */
#ifndef PSP_ME_VME_HW_H
#define PSP_ME_VME_HW_H

#include <stdint.h>
#include <stddef.h>

#define ME_VME_DMAC_BASE      0x440ff000u
#define ME_VME_DATAPATH_BASE  0x440f8000u
#define ME_VME_REG(off)       (*(volatile uint32_t *)(uintptr_t)(ME_VME_DMAC_BASE + (off)))
#define ME_VME_SYSREG(addr)   (*(volatile uint32_t *)(uintptr_t)(addr))

#define ME_VME_CLK_50_DMAC    0x00000020u /* 0xbc100050 bit 5: DMACPrimMux */
#define ME_VME_CLK_54_VME     0x00000001u /* 0xbc100054 bit 0: VMECtrl */

#define ME_VME_STAT_DMA_BUSY   0x00000200u /* bit 9:  DMAC transfer active */
#define ME_VME_STAT_VME_BUSY   0x00000800u /* bit 11: VME compute active */
#define ME_VME_STAT_LIST_BUSY  0x00001000u /* bit 12: DMAC/ctx list engine active */
#define ME_VME_CFG_BASE_FAST   0x0001031bu /* Sony me_t2img 0x88300570: ME/bus > 166 MHz */
#define ME_VME_CFG_BASE_SLOW   0x0000031bu /* Sony me_t2img 0x88300570: ME/bus <= 166 MHz */
#define ME_VME_CFG_LIST_MODE   0x00008000u /* bit 15: descriptor / ctx list mode */

/* Single-kick hardware caps verified on PSP-3000 (333 MHz, Custom Core):
 *   - 0x440ff008[15:8] is an exact 8-bit (count - 1) field: N=256 hits 256/256
 *     on 0x64/0x75/0x7d, while N=257 wraps to 1/257. Hard limit = 256.
 *   - 0x1f pointer-table context chaining verified bit-exact (0/3840) at
 *     cap = 9, 14, and 30 contexts in a single kick. */
#define ME_VME_MAX_DMA_DESC_PER_KICK  256u
#define ME_VME_MAX_CTX_PER_KICK       30u
#define ME_VME_POLL_TIMEOUT           4000000u

/* 3-word VME DMAC scatter-gather descriptor (0x64 / 0x75 / 0x78 / 0x7d). */
typedef struct {
    uint32_t ext_phys;      /* (addr & 0x1fffffff) | 0x40000000 (eDRAM or DDR) */
    uint32_t count_or_dims; /* 0x64: u32_cnt-1; 0x75/0x7d: ((h-1)<<16)|(w_u32-1) */
    uint32_t spad_off;      /* scratchpad word offset (0x0000..0x1fff / 0x8000..0x9fff) */
} MeVmeDmaDesc;

typedef struct {
    int      active;
    int      faulted;
    uint32_t saved_50;
    uint32_t saved_54;
    uint32_t dma_kicks;
    uint32_t ctx_kicks;
} MeVmeHwState;

#ifdef H264_VME_HOST_TEST
/* Host-side simulation bridge (drives vmee.machine.Emulator in tests/test_vme_recon.py). */
extern uint32_t host_vme_phys_ptr(const void *ptr);
extern int host_vme_dma_s16_in(const MeVmeDmaDesc *descs, uint32_t count);
extern int host_vme_dma_u8_2d_in(const MeVmeDmaDesc *descs, uint32_t count,
                                 uint32_t stride_bytes, uint32_t grp_inner,
                                 uint32_t grp_outer, uint32_t grp_u32_size);
extern int host_vme_dma_u8_2d_out(const MeVmeDmaDesc *descs, uint32_t count,
                                  uint32_t stride_bytes, uint32_t grp_inner,
                                  uint32_t grp_outer, uint32_t grp_u32_size);
extern int host_vme_kick_chain(const uint32_t *ctx_phys_list, uint32_t count);

static inline uint32_t me_vme_phys_ptr(const void *ptr) { return host_vme_phys_ptr(ptr); }
static inline uint32_t me_vme_phys_edram(uint32_t off)  { return (off & 0x003fffffu) | 0x40000000u; }
static inline void me_vme_sync(void) {}
static inline int me_vme_hw_init(MeVmeHwState *hw) { hw->active = 1; hw->faulted = 0; return 0; }
static inline void me_vme_hw_shutdown(MeVmeHwState *hw) { hw->active = 0; }
static inline int me_vme_dma_list_s16_in(MeVmeHwState *hw, const MeVmeDmaDesc *descs, uint32_t count)
{
    ++hw->dma_kicks;
    return host_vme_dma_s16_in(descs, count);
}
static inline int me_vme_dma_list_u8_2d_in(MeVmeHwState *hw, const MeVmeDmaDesc *descs, uint32_t count,
                                           uint32_t stride_bytes, uint32_t grp_inner,
                                           uint32_t grp_outer, uint32_t grp_u32_size)
{
    ++hw->dma_kicks;
    return host_vme_dma_u8_2d_in(descs, count, stride_bytes, grp_inner, grp_outer, grp_u32_size);
}
static inline int me_vme_dma_list_u8_2d_out(MeVmeHwState *hw, const MeVmeDmaDesc *descs, uint32_t count,
                                            uint32_t stride_bytes, uint32_t grp_inner,
                                            uint32_t grp_outer, uint32_t grp_u32_size)
{
    ++hw->dma_kicks;
    return host_vme_dma_u8_2d_out(descs, count, stride_bytes, grp_inner, grp_outer, grp_u32_size);
}
static inline int me_vme_kick_chain(MeVmeHwState *hw, const uint32_t *ctx_phys_list, uint32_t count)
{
    ++hw->ctx_kicks;
    return host_vme_kick_chain(ctx_phys_list, count);
}
#else

static inline uint32_t me_vme_phys_addr(uintptr_t addr)
{
    return ((uint32_t)addr & 0x1fffffffu) | 0x40000000u;
}

static inline uint32_t me_vme_phys_ptr(const void *ptr)
{
    return me_vme_phys_addr((uintptr_t)ptr);
}

static inline uint32_t me_vme_phys_edram(uint32_t edram_byte_off)
{
    return (edram_byte_off & 0x003fffffu) | 0x40000000u;
}

static inline void me_vme_sync(void)
{
    __asm__ volatile("sync" ::: "memory");
}

/* PSP Allegrex D-cache opcodes (differ from standard MIPS32):
 *   0x19 = Hit Invalidate (discards dirty lines!)
 *   0x1a = Hit Writeback
 *   0x1b = Hit Writeback Invalidate */
static inline void me_vme_dcache_wb_range(const void *ptr, size_t len)
{
    uintptr_t a = (uintptr_t)ptr & ~(uintptr_t)63u;
    uintptr_t end = (uintptr_t)ptr + len;
    me_vme_sync();
    for (; a < end; a += 64u)
        __asm__ volatile("cache 0x1a, 0(%0)" :: "r"(a) : "memory");
    me_vme_sync();
}

static inline void me_vme_dcache_inv_range(const void *ptr, size_t len)
{
    uintptr_t a = (uintptr_t)ptr & ~(uintptr_t)63u;
    uintptr_t end = (uintptr_t)ptr + len;
    me_vme_sync();
    for (; a < end; a += 64u)
        __asm__ volatile("cache 0x19, 0(%0)" :: "r"(a) : "memory");
    me_vme_sync();
}

static inline int me_vme_wait_mask(MeVmeHwState *hw, uint32_t busy_mask, uint32_t ack_mask)
{
    me_vme_sync();
    uint32_t spins = ME_VME_POLL_TIMEOUT;
    while ((ME_VME_REG(0x00u) & busy_mask) != 0u) {
        if (--spins == 0u) {
            hw->faulted = 1;
            return -1;
        }
    }
    ME_VME_REG(0x00u) = (ack_mask >> 8) | 0x80u;
    me_vme_sync();
    return 0;
}

static inline int me_vme_wait_dma(MeVmeHwState *hw)
{
    int ret = me_vme_wait_mask(hw, ME_VME_STAT_DMA_BUSY | ME_VME_STAT_LIST_BUSY,
                               ME_VME_STAT_DMA_BUSY);
    ME_VME_REG(0x04u) &= ~ME_VME_CFG_LIST_MODE;
    me_vme_sync();
    return ret;
}

static inline int me_vme_wait_compute(MeVmeHwState *hw)
{
    int ret = me_vme_wait_mask(hw, ME_VME_STAT_VME_BUSY | ME_VME_STAT_LIST_BUSY,
                               ME_VME_STAT_VME_BUSY | ME_VME_STAT_DMA_BUSY);
    ME_VME_REG(0x04u) &= ~ME_VME_CFG_LIST_MODE;
    me_vme_sync();
    return ret;
}

static inline void me_vme_clear_spad(MeVmeHwState *hw, uint32_t dst_woff, uint32_t count)
{
    ME_VME_REG(0x04u) &= ~ME_VME_CFG_LIST_MODE;
    ME_VME_REG(0x14u) = count - 1u;
    ME_VME_REG(0x18u) = dst_woff;
    ME_VME_REG(0x08u) = 0x21u;
    (void)me_vme_wait_dma(hw);
}

static inline uint32_t me_vme_calc_cfg_base(void)
{
    /* 0x0001031b (Sony fast-bus waitstate setting for > 166 MHz) is safe at all
     * frequencies; do NOT read 0xbfc00710 under Custom Core because that SRAM
     * word is only populated by Sony's me_t2img boot code (reads stale 24 on CC). */
    return ME_VME_CFG_BASE_FAST;
}

static inline void me_vme_restore_clocks(const MeVmeHwState *hw)
{
    /* Restore ONLY VME clock bits so AVC clocks are untouched regardless of order. */
    uint32_t cur54 = ME_VME_SYSREG(0xbc100054u);
    ME_VME_SYSREG(0xbc100054u) = (cur54 & ~ME_VME_CLK_54_VME) | (hw->saved_54 & ME_VME_CLK_54_VME);
    uint32_t cur50 = ME_VME_SYSREG(0xbc100050u);
    ME_VME_SYSREG(0xbc100050u) = (cur50 & ~ME_VME_CLK_50_DMAC) | (hw->saved_50 & ME_VME_CLK_50_DMAC);
    me_vme_sync();
}

static inline int me_vme_hw_init(MeVmeHwState *hw)
{
    hw->active = 0;
    hw->faulted = 0;
    hw->dma_kicks = 0;
    hw->ctx_kicks = 0;

    hw->saved_50 = ME_VME_SYSREG(0xbc100050u);
    hw->saved_54 = ME_VME_SYSREG(0xbc100054u);
    ME_VME_SYSREG(0xbc100050u) = hw->saved_50 | ME_VME_CLK_50_DMAC;
    ME_VME_SYSREG(0xbc100054u) = hw->saved_54 | ME_VME_CLK_54_VME;
    me_vme_sync();
    for (volatile unsigned d = 0; d < 200u; ++d)
        __asm__ volatile("nop");

    ME_VME_REG(0x00u) = 0x9bu;
    ME_VME_REG(0x04u) = me_vme_calc_cfg_base();
    me_vme_sync();

    /* Clean-room VME datapath wipe & priming (matches Custom Core vmeLibWipe). */
    volatile uint32_t *dp = (volatile uint32_t *)(uintptr_t)ME_VME_DATAPATH_BASE;
    ME_VME_REG(0x08u) = 0x03u;
    me_vme_sync();
    for (unsigned i = 0; i < 106u; ++i)
        dp[i] = 0u;
    ME_VME_REG(0x08u) = 0x18u;
    if (me_vme_wait_compute(hw) < 0) {
        me_vme_restore_clocks(hw);
        return -1;
    }

    ME_VME_REG(0x08u) = 0x03u;
    me_vme_sync();
    dp[28] = 0x3210u; /* AGU_TOP */
    dp[29] = 0x3210u; /* AGU_BASE */
    dp[30] = 0x3210u; /* AGU_WRITE */
    dp[27] = 0xf0000000u;
    dp[33] = 0x84000000u;
    dp[34] = 0x000107ffu;
    for (unsigned i = 0; i < 8u; ++i)
        dp[i] = 0x00004000u;
    ME_VME_REG(0x08u) = 0x18u;
    if (me_vme_wait_compute(hw) < 0) {
        me_vme_restore_clocks(hw);
        return -1;
    }

    ME_VME_REG(0x08u) = 0x03u;
    me_vme_sync();
    for (unsigned i = 0; i < 106u; ++i)
        dp[i] = 0u;
    ME_VME_REG(0x08u) = 0x18u;
    if (me_vme_wait_compute(hw) < 0) {
        me_vme_restore_clocks(hw);
        return -1;
    }

    static const uint32_t banks[8] = {
        0x0000u, 0x0800u, 0x1000u, 0x1800u,
        0x8000u, 0x8800u, 0x9000u, 0x9800u
    };
    for (unsigned i = 0; i < 8u; ++i) {
        me_vme_clear_spad(hw, banks[i], 0x800u);
        if (hw->faulted) {
            me_vme_restore_clocks(hw);
            return -1;
        }
    }

    ME_VME_REG(0x1cu) = 0u;
    ME_VME_REG(0x20u) = 0u;
    ME_VME_REG(0x24u) = 0u;
    ME_VME_REG(0x28u) = 0u;
    ME_VME_REG(0x2cu) = 0u;
    ME_VME_REG(0x30u) = 0u;
    ME_VME_REG(0x34u) = 0u;
    ME_VME_REG(0x38u) = 0u;
    ME_VME_REG(0x3cu) = 0u;
    me_vme_sync();

    hw->active = 1;
    return 0;
}

static inline void me_vme_hw_shutdown(MeVmeHwState *hw)
{
    if (!hw->active)
        return;
    if (!hw->faulted) {
        (void)me_vme_wait_mask(hw,
            ME_VME_STAT_DMA_BUSY | ME_VME_STAT_VME_BUSY | ME_VME_STAT_LIST_BUSY,
            ME_VME_STAT_DMA_BUSY | ME_VME_STAT_VME_BUSY);
        ME_VME_REG(0x04u) &= ~ME_VME_CFG_LIST_MODE;
    }
    me_vme_restore_clocks(hw);
    hw->active = 0;
}

/* 1D scatter-gather DMA IN (0x64, vme_kick_mode_64):
 * Each descriptor reads (count_or_dims + 1) 32-bit words as 2x signed 16-bit
 * halves into 2*(count_or_dims + 1) scratchpad words starting at spad_off. */
static inline int me_vme_dma_list_s16_in(MeVmeHwState *hw, const MeVmeDmaDesc *descs, uint32_t count)
{
    if (!count || hw->faulted)
        return hw->faulted ? -1 : 0;
    me_vme_dcache_wb_range(descs, (size_t)count * sizeof(MeVmeDmaDesc));
    uint32_t pos = 0;
    while (pos < count) {
        uint32_t chunk = count - pos;
        if (chunk > ME_VME_MAX_DMA_DESC_PER_KICK)
            chunk = ME_VME_MAX_DMA_DESC_PER_KICK;
        ME_VME_REG(0x04u) |= ME_VME_CFG_LIST_MODE;
        ME_VME_REG(0x10u) = me_vme_phys_ptr(&descs[pos]);
        ME_VME_REG(0x08u) = ((chunk - 1u) << 8) | 0x64u;
        ++hw->dma_kicks;
        if (me_vme_wait_dma(hw) < 0)
            return -1;
        pos += chunk;
    }
    return 0;
}

/* 2D strided scatter-gather DMA IN (0x75, vme_dma_stride_a):
 * Transfers packed 4x u8 words -> 2x (2x u8) scratchpad words per 32-bit word. */
static inline int me_vme_dma_list_u8_2d_in(MeVmeHwState *hw, const MeVmeDmaDesc *descs, uint32_t count,
                                           uint32_t stride_bytes, uint32_t grp_inner,
                                           uint32_t grp_outer, uint32_t grp_u32_size)
{
    if (!count || hw->faulted)
        return hw->faulted ? -1 : 0;
    me_vme_dcache_wb_range(descs, (size_t)count * sizeof(MeVmeDmaDesc));
    uint32_t pos = 0;
    while (pos < count) {
        uint32_t chunk = count - pos;
        if (chunk > ME_VME_MAX_DMA_DESC_PER_KICK)
            chunk = ME_VME_MAX_DMA_DESC_PER_KICK;
        ME_VME_REG(0x04u) |= ME_VME_CFG_LIST_MODE;
        ME_VME_REG(0x10u) = me_vme_phys_ptr(&descs[pos]);
        ME_VME_REG(0x20u) = stride_bytes;
        ME_VME_REG(0x24u) = grp_u32_size - 1u;
        ME_VME_REG(0x28u) = ((grp_outer & 0xffffu) << 16) | (grp_inner & 0xffffu);
        ME_VME_REG(0x08u) = ((chunk - 1u) << 8) | 0x75u;
        ++hw->dma_kicks;
        if (me_vme_wait_dma(hw) < 0)
            return -1;
        pos += chunk;
    }
    return 0;
}

/* 2D strided scatter-gather DMA OUT (0x7d, vme_dma_stride_d):
 * Transfers 2x (2x u8) scratchpad words -> packed 4x u8 32-bit memory word. */
static inline int me_vme_dma_list_u8_2d_out(MeVmeHwState *hw, const MeVmeDmaDesc *descs, uint32_t count,
                                            uint32_t stride_bytes, uint32_t grp_inner,
                                            uint32_t grp_outer, uint32_t grp_u32_size)
{
    if (!count || hw->faulted)
        return hw->faulted ? -1 : 0;
    me_vme_dcache_wb_range(descs, (size_t)count * sizeof(MeVmeDmaDesc));
    uint32_t pos = 0;
    while (pos < count) {
        uint32_t chunk = count - pos;
        if (chunk > ME_VME_MAX_DMA_DESC_PER_KICK)
            chunk = ME_VME_MAX_DMA_DESC_PER_KICK;
        ME_VME_REG(0x04u) |= ME_VME_CFG_LIST_MODE;
        ME_VME_REG(0x10u) = me_vme_phys_ptr(&descs[pos]);
        ME_VME_REG(0x20u) = stride_bytes;
        ME_VME_REG(0x24u) = grp_u32_size - 1u;
        ME_VME_REG(0x28u) = ((grp_outer & 0xffffu) << 16) | (grp_inner & 0xffffu);
        ME_VME_REG(0x08u) = ((chunk - 1u) << 8) | 0x7du;
        ++hw->dma_kicks;
        if (me_vme_wait_dma(hw) < 0)
            return -1;
        pos += chunk;
    }
    return 0;
}

/* Chained VME context execution (0x1f, vme_kick_mode_a):
 * Executes `count` VME contexts referenced by physical addresses in `ctx_phys_list`
 * back-to-back in hardware without ME MIPS intervention. */
static inline int me_vme_kick_chain(MeVmeHwState *hw, const uint32_t *ctx_phys_list, uint32_t count)
{
    if (!count || hw->faulted)
        return hw->faulted ? -1 : 0;
    me_vme_dcache_wb_range(ctx_phys_list, (size_t)count * sizeof(uint32_t));
    uint32_t pos = 0;
    while (pos < count) {
        uint32_t chunk = count - pos;
        if (chunk > ME_VME_MAX_CTX_PER_KICK)
            chunk = ME_VME_MAX_CTX_PER_KICK;
        ME_VME_REG(0x04u) |= ME_VME_CFG_LIST_MODE;
        ME_VME_REG(0x10u) = me_vme_phys_ptr(&ctx_phys_list[pos]);
        ME_VME_REG(0x08u) = ((chunk - 1u) << 8) | 0x1fu;
        ++hw->ctx_kicks;
        if (me_vme_wait_compute(hw) < 0)
            return -1;
        pos += chunk;
    }
    return 0;
}

#endif /* H264_VME_HOST_TEST */

#endif /* PSP_ME_VME_HW_H */
