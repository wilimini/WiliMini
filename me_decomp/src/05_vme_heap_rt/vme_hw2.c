#include "me_types.h"

extern int me_bus_clk_enable(void);
extern int me_bus_clk_disable(void);
extern int me_vme_bus_enable(void);
extern int me_vme_bus_disable(void);
extern u32 me_intr_disable(void);
extern void me_intr_restore(u32 state);

extern u8 g_vme_init_ucode[]; /* gp - 28292 */

#define VME_REG(off) MMIO32(0x440ff000u + (off))

static inline u32 vme_phys_addr(u32 addr)
{
    return (addr & 0x1fffffffu) | 0x40000000u;
}

void vme_wait_interrupt(u32 mask);

// @target 0x88320ce8 0x178 vme_hw_init
void vme_hw_init(void)
{
    me_bus_clk_enable();
    me_vme_bus_enable();

    VME_REG(0x00) = 0x9b;
    VME_REG(0x04) = 0x1031bu;
    VME_REG(0x10) = vme_phys_addr((u32)g_vme_init_ucode);
    VME_REG(0x08) = 0x1d;
    vme_wait_interrupt(0x200);
    vme_wait_interrupt(0x800);

    static const u32 clear_addrs[8] = {
        0x0000, 0x0800, 0x1000, 0x1800,
        0x8000, 0x8800, 0x9000, 0x9800,
    };
    int i;
    for (i = 0; i < 8; i++) {
        VME_REG(0x14) = 0x7ff;
        VME_REG(0x18) = clear_addrs[i];
        VME_REG(0x08) = 0x21;
        vme_wait_interrupt(0x200);
    }

    me_vme_bus_disable();
    me_bus_clk_disable();
}

// @target 0x88320e60 0x34 vme_dma_words_a
void vme_dma_words_a(u32 addr, u32 vme_dst, s32 bytes)
{
    VME_REG(0x10) = vme_phys_addr(addr);
    VME_REG(0x14) = (u32)((bytes >> 2) - 1);
    VME_REG(0x18) = vme_dst;
    VME_REG(0x08) = 0x45;
}

// @target 0x88320e94 0x34 vme_dma_words_b
void vme_dma_words_b(u32 addr, u32 vme_dst, s32 bytes)
{
    VME_REG(0x10) = vme_phys_addr(addr);
    VME_REG(0x14) = (u32)((bytes >> 2) - 1);
    VME_REG(0x18) = vme_dst;
    VME_REG(0x08) = 0x4d;
}

// @target 0x88320ec8 0x5c vme_dma_words_2d
void vme_dma_words_2d(u32 addr, u32 vme_dst, s32 width, u32 height,
                      u32 stride, u32 p5, u32 p6, u32 count2)
{
    VME_REG(0x10) = vme_phys_addr(addr);
    VME_REG(0x14) = ((height - 1) << 16) | (((u32)(width >> 1) - 1) & 0xffffu);
    VME_REG(0x18) = vme_dst;
    VME_REG(0x20) = stride << 1;
    VME_REG(0x24) = count2 - 1;
    VME_REG(0x28) = (p6 << 16) | (p5 & 0xffffu);
    VME_REG(0x08) = 0x54;
}

// @target 0x88320f24 0x40 vme_dma_stride_a
void vme_dma_stride_a(u32 addr, u32 count, u32 p2, u32 p3, u32 p4, u32 p5)
{
    VME_REG(0x10) = vme_phys_addr(addr);
    VME_REG(0x20) = p2;
    VME_REG(0x24) = p5 - 1;
    VME_REG(0x28) = (p4 << 16) | (p3 & 0xffffu);
    VME_REG(0x08) = ((count - 1) << 8) | 0x75u;
}

// @target 0x88320f64 0x28 vme_kick_mode_64
void vme_kick_mode_64(u32 addr, u32 count)
{
    VME_REG(0x10) = vme_phys_addr(addr);
    VME_REG(0x08) = ((count - 1) << 8) | 0x64u;
}

// @target 0x88320f8c 0x44 vme_dma_stride_b
void vme_dma_stride_b(u32 addr, u32 count, u32 stride, u32 p3, u32 p4, u32 p5)
{
    VME_REG(0x10) = vme_phys_addr(addr);
    VME_REG(0x20) = stride << 2;
    VME_REG(0x24) = p5 - 1;
    VME_REG(0x28) = (p4 << 16) | (p3 & 0xffffu);
    VME_REG(0x08) = ((count - 1) << 8) | 0x78u;
}

// @target 0x88320fd0 0x54 vme_dma_stride_c
void vme_dma_stride_c(u32 addr, u32 vme_dst, u32 width, u32 height,
                      u32 stride, u32 p5, u32 p6, u32 count2)
{
    VME_REG(0x10) = vme_phys_addr(addr);
    VME_REG(0x14) = ((height - 1) << 16) | ((width - 1) & 0xffffu);
    VME_REG(0x18) = vme_dst;
    VME_REG(0x20) = stride;
    VME_REG(0x24) = count2 - 1;
    VME_REG(0x28) = (p6 << 16) | (p5 & 0xffffu);
    VME_REG(0x08) = 0x5bu;
}

// @target 0x88321024 0x40 vme_dma_stride_d
void vme_dma_stride_d(u32 addr, u32 count, u32 p2, u32 p3, u32 p4, u32 p5)
{
    VME_REG(0x10) = vme_phys_addr(addr);
    VME_REG(0x20) = p2;
    VME_REG(0x24) = p5 - 1;
    VME_REG(0x28) = (p4 << 16) | (p3 & 0xffffu);
    VME_REG(0x08) = ((count - 1) << 8) | 0x7du;
}

// @target 0x88321064 0x28 vme_kick_mode_a
void vme_kick_mode_a(u32 addr, u32 count)
{
    VME_REG(0x10) = vme_phys_addr(addr);
    VME_REG(0x08) = ((count - 1) << 8) | 0x1fu;
}

// @target 0x8832108c 0x28 vme_kick_mode_b
void vme_kick_mode_b(u32 addr, u32 count)
{
    VME_REG(0x10) = vme_phys_addr(addr);
    VME_REG(0x08) = ((count - 1) << 8) | 0x1du;
}

// @target 0x883210b4 0x64 vme_dma_stride_e
void vme_dma_stride_e(u32 addr, u32 vme_dst, s32 width, u32 height,
                      u32 stride, u32 p5, u32 p6, u32 count2)
{
    VME_REG(0x10) = vme_phys_addr(addr);
    VME_REG(0x14) = ((height - 1) << 16) | (((u32)(width / 4) - 1) & 0xffffu);
    VME_REG(0x18) = vme_dst;
    VME_REG(0x20) = stride;
    VME_REG(0x24) = count2 - 1;
    VME_REG(0x28) = (p6 << 16) | (p5 & 0xffffu);
    VME_REG(0x08) = 0x5d;
}

// @target 0x88321118 0x10 vme_status_bit9
u32 vme_status_bit9(void)
{
    return VME_REG(0x00) & 0x200u;
}

// @target 0x88321128 0x10 vme_status_bit11
u32 vme_status_bit11(void)
{
    return VME_REG(0x00) & 0x800u;
}

// @target 0x88321138 0x30 vme_dma_load_d
void vme_dma_load_d(u32 addr, u32 vme_dst, u32 count)
{
    VME_REG(0x10) = vme_phys_addr(addr);
    VME_REG(0x14) = count - 1;
    VME_REG(0x18) = vme_dst;
    VME_REG(0x08) = 0x42;
}

// @target 0x88321168 0xb4 vme_wait_interrupt
void vme_wait_interrupt(u32 mask)
{
    u32 saved_clk = MMIO32(0xbc200000);
    s32 bus_clk = (s32)MMIO32(0xbc200004);
    u32 wait_clk = ((bus_clk >> 17) != 0) ? 0x10002u : (u32)((bus_clk << 1) - 0x10000);

    MMIO32(0xbc200000) = wait_clk;
    u32 intr = me_intr_disable();
    u32 saved_irq = MMIO32(0xbc300008);
    MMIO32(0xbc300008) = saved_irq | 0x20u;
    __asm__ volatile(
        ".word 0xbfea0040\n\t"
        ".word 0x70000000"
        ::: "memory");
    MMIO32(0xbc300008) = saved_irq;
    __asm__ volatile("sync" ::: "memory");
    me_intr_restore(intr);

    while ((VME_REG(0x00) & mask) != 0) {
    }
    MMIO32(0xbc200000) = saved_clk;
    VME_REG(0x00) = ((s32)mask >> 8) | 0x80u;
}
