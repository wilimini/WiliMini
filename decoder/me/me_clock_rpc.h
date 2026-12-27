/*
 * me_clock_rpc.h - Pure-ME Sony power/clock RPC handler & ME clock control
 *
 * Verified statically against PSP 6.61 me_wrapper.prx (0x1640 / 0x1a00 / 0x2164),
 * power_03g.prx (0x3898), me_t2img.img (0x88300570 / 0x88300920 / 0x88301b14 /
 * 0x88301b7c / 0x88301bc4), and meimg.img (0x8830053c).
 *
 * MUST stay 100% pure inline MMIO (no libc, no globals, no $gp, no SC calls) so
 * it can run safely on the Media Engine in both custom_core_runtime.c and
 * persistent workers like mefp_recon.c.
 */
#ifndef WILI_ME_CLOCK_RPC_H
#define WILI_ME_CLOCK_RPC_H

#include <stdint.h>

#define ME_REG(addr) (*(volatile uint32_t *)(uintptr_t)(addr))

/* Enable ME IPC interrupt bit 31 in ME interrupt mask without enabling CP0 IE,
 * so SC->ME 0xbc100044 writes latch cleanly in 0xbc300000 for safe polling.
 * Also publish the current ME bus divider (0xbc200004, set to 0x01ff01ff by
 * meLibOnPreProcess) to 0xbfc0070c so me_wrapper SysEvent 0x01000020 always
 * reads a valid (num, den) pair for cmd 0x187. */
static inline void me_hw_init_ipc_poll(void)
{
    ME_REG(0xbc300008u) = 0x80000000u;
    __asm__ volatile("sync" ::: "memory");
    ME_REG(0xbc300000u) = 0xffffffffu;
    ME_REG(0xbfc0070cu) = ME_REG(0xbc200004u);
    ME_REG(0xbfc00700u) = 0u;
    __asm__ volatile("sync" ::: "memory");
}

/* Set ME private CPU clock divider (0xbc200000 = (num<<16)|den; 1 <= num <= den <= 511).
 * Effective ME CPU clock = shared_PLL * (num / den). */
static inline int me_hw_set_cpu_clock(uint32_t num, uint32_t den)
{
    if (num == 0u || num >= 0x200u || den == 0u || num > den)
        return (int)0x800001feu;
    uint32_t div = ((num & 0x1ffu) << 16) | (den & 0x1ffu);
    ME_REG(0xbc200000u) = div;
    __asm__ volatile("sync" ::: "memory");
    return 0;
}

/* Set ME private bus/VME clock divider (0xbc200004 = (num<<16)|den) and update
 * DMAC/VME waitstate register 0x440ff004 (exact match to me_t2img 0x88300570). */
static inline int me_hw_set_bus_clock(uint32_t num, uint32_t den)
{
    if (num == 0u || num >= 0x200u || den == 0u || num > den)
        return (int)0x800001feu;
    uint32_t div = ((num & 0x1ffu) << 16) | (den & 0x1ffu);
    ME_REG(0xbc200004u) = div;
    __asm__ volatile("sync" ::: "memory");
    ME_REG(0xbfc0070cu) = ME_REG(0xbc200004u);

    uint32_t old50 = ME_REG(0xbc100050u);
    uint32_t old54 = ME_REG(0xbc100054u);
    ME_REG(0xbc100050u) = old50 | 0x20u;
    ME_REG(0xbc100054u) = old54 | 0x01u;
    __asm__ volatile("sync" ::: "memory");

    uint32_t pll = ME_REG(0xbfc00710u);
    ME_REG(0x440ff004u) = (pll * num > 166u * den) ? 0x1031bu : 0x0031bu;
    __asm__ volatile("sync" ::: "memory");

    ME_REG(0xbc100054u) = old54;
    ME_REG(0xbc100050u) = old50;
    __asm__ volatile("sync" ::: "memory");
    return 0;
}

/* Poll for a pending Sony me_wrapper.prx IPC RPC (e.g. scePowerSetClockFrequency
 * SysEvents 0x01000002 -> cmd 7 and 0x01000020 -> cmd 0x187).
 * Returns 1 if an RPC was serviced, 0 if none was pending. */
static inline int me_hw_poll_sony_rpc(void)
{
    if ((ME_REG(0xbc300000u) & 0x80000000u) == 0u)
        return 0;

    ME_REG(0xbc300000u) = 0x80000000u;
    __asm__ volatile("sync" ::: "memory");
    while (ME_REG(0xbc300000u) & 0x80000000u) {
        __asm__ volatile("nop");
    }

    uint32_t cmd = ME_REG(0xbfc00600u);
    uint32_t a0  = ME_REG(0xbfc00608u);
    uint32_t a1  = ME_REG(0xbfc0060cu);
    int ret = 0;

    if (cmd == 0x007u) {
        /* me_wrapper SysEvent 0x01000002 ("start" pre-PLL change):
         * save mode to 0xbfc00714 and update 0xbc10005c[1:0] (me_t2img 0x88300920). */
        ME_REG(0xbfc00714u) = a0;
        if (a0 < 4u) {
            uint32_t r = ME_REG(0xbc10005cu);
            ret = (int)(r & 3u);
            ME_REG(0xbc10005cu) = (r & ~3u) | a0;
            __asm__ volatile("sync" ::: "memory");
        } else {
            ret = (int)0x800001feu;
        }
    } else if (cmd == 0x187u) {
        /* me_wrapper SysEvent 0x01000020 ("end" post-PLL change):
         * apply ME bus clock divider + VME waitstate (me_t2img 0x88300570). */
        ret = me_hw_set_bus_clock(a0, a1);
    } else if (cmd == 0x186u) {
        /* sceMePower_driver_1862B784: ME CPU clock divider (me_t2img 0x88301b7c). */
        ret = me_hw_set_cpu_clock(a0, a1);
    } else if (cmd == 0x183u) {
        uint32_t r = ME_REG(0xbc100050u);
        ret = (int)((r & 8u) != 0u);
        ME_REG(0xbc100050u) = r | 8u;
        __asm__ volatile("sync" ::: "memory");
    } else if (cmd == 0x184u) {
        uint32_t r = ME_REG(0xbc100050u);
        ret = (int)((r & 8u) != 0u);
        ME_REG(0xbc100050u) = r & ~8u;
        __asm__ volatile("sync" ::: "memory");
    } else if (cmd == 0x008u || cmd == 0x185u) {
        ret = 0;
    } else {
        ret = -1;
    }

    ME_REG(0xbfc00628u) = (uint32_t)ret;
    __asm__ volatile("sync" ::: "memory");
    /* Trigger SC IRQ 31 (me_wrapper 0x1acc -> sets SceMediaEngineRpcWait event flag). */
    ME_REG(0xbc100044u) = 1u;
    __asm__ volatile("sync" ::: "memory");
    return 1;
}

#endif /* WILI_ME_CLOCK_RPC_H */
