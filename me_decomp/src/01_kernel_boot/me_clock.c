#include "me_types.h"

extern u32 me_intr_disable(void);
extern void me_intr_restore(u32 state);

int me_clk_reg50_set_bits(u32 mask);
int me_clk_reg50_clear_bits(u32 mask);
int me_clk_reg54_update(u32 mask, u32 val);

// @target 0x883018c4 0x1c me_cmd_183_nowb
int me_cmd_183_nowb(void)
{
    return me_clk_reg50_set_bits(8);
}

// @target 0x883018e0 0x1c me_cmd_184_nowb
int me_cmd_184_nowb(void)
{
    return me_clk_reg50_clear_bits(~8u);
}

// @target 0x883018fc 0x1c me_bus_clk_enable
int me_bus_clk_enable(void)
{
    return me_clk_reg50_set_bits(0x20);
}

// @target 0x88301918 0x1c me_bus_clk_disable
int me_bus_clk_disable(void)
{
    return me_clk_reg50_clear_bits(~0x20u);
}

// @target 0x88301934 0x1c me_clk_enable_bit6
int me_clk_enable_bit6(void)
{
    return me_clk_reg50_set_bits(0x40);
}

// @target 0x88301950 0x1c me_clk_disable_bit6
int me_clk_disable_bit6(void)
{
    return me_clk_reg50_clear_bits(~0x40u);
}

// @target 0x8830196c 0x1c me_avc_clk_enable
int me_avc_clk_enable(void)
{
    return me_clk_reg50_set_bits(0x80);
}

// @target 0x88301988 0x1c me_avc_clk_disable
int me_avc_clk_disable(void)
{
    return me_clk_reg50_clear_bits(~0x80u);
}

// @target 0x883019a4 0x50 me_clk_reg50_set_bits
int me_clk_reg50_set_bits(u32 mask)
{
    u32 intr = me_intr_disable();
    u32 old = MMIO32(0xbc100050);
    MMIO32(0xbc100050) = old | mask;
    me_intr_restore(intr);
    return (old & mask) != 0;
}

// @target 0x883019f4 0x44 me_clk_reg50_clear_bits
int me_clk_reg50_clear_bits(u32 mask)
{
    u32 intr = me_intr_disable();
    u32 val = MMIO32(0xbc100050) & mask;
    MMIO32(0xbc100050) = val;
    me_intr_restore(intr);
    return val != 0;
}

// @target 0x88301a38 0x20 me_avc_bus_enable
int me_avc_bus_enable(void)
{
    return me_clk_reg54_update(2, ~0u);
}

// @target 0x88301a58 0x20 me_avc_bus_disable
int me_avc_bus_disable(void)
{
    return me_clk_reg54_update(2, 0);
}

// @target 0x88301a78 0x20 me_vme_bus_enable
int me_vme_bus_enable(void)
{
    return me_clk_reg54_update(1, ~0u);
}

// @target 0x88301a98 0x20 me_vme_bus_disable
int me_vme_bus_disable(void)
{
    return me_clk_reg54_update(1, 0);
}

// @target 0x88301ab8 0x5c me_clk_reg54_update
int me_clk_reg54_update(u32 mask, u32 val)
{
    u32 intr = me_intr_disable();
    u32 old = MMIO32(0xbc100054);
    u32 prev = old & mask;
    MMIO32(0xbc100054) = (old + (val & mask)) - prev;
    me_intr_restore(intr);
    return prev != 0;
}

// @target 0x88301b14 0x68 me_apply_clock_profile
int me_apply_clock_profile(u32 profile)
{
    if (profile >= 4) {
        return (int)0x800001fe;
    }
    u32 intr = me_intr_disable();
    u32 reg = MMIO32(0xbc10005c);
    u32 prev = reg & 3;
    MMIO32(0xbc10005c) = (reg - prev) | profile;
    me_intr_restore(intr);
    return (int)prev;
}

// @target 0x88301b7c 0x48 me_cmd_186_nowb
int me_cmd_186_nowb(int num, int den)
{
    if (num >= 512 || den < num) {
        return (int)0x800001fe;
    }
    if (den == 0) {
        return (int)0x800001fe;
    }
    MMIO32(0xbc200000) = ((u32)(num & 0x1ff) << 16) | (u32)(den & 0x1ff);
    __asm__ volatile("sync" ::: "memory");
    return 0;
}

// @target 0x88301bc4 0x48 me_set_bus_freq
int me_set_bus_freq(int num, int den)
{
    if (num >= 512 || den < num) {
        return (int)0x800001fe;
    }
    if (den == 0) {
        return (int)0x800001fe;
    }
    MMIO32(0xbc200004) = ((u32)(num & 0x1ff) << 16) | (u32)(den & 0x1ff);
    __asm__ volatile("sync" ::: "memory");
    return 0;
}
