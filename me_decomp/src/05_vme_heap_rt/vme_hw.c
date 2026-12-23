#include "me_types.h"

#define VME_REG(off) (((volatile u32 *)0x44100000u)[((s32)(off) - 0x1000) >> 2])

static inline u32 vme_phys_addr(u32 addr)
{
    return (addr & 0x1fffffffu) | 0x40000000u;
}

// @target 0x88320a08 0x0c vme_set_clock_cfg
void vme_set_clock_cfg(u32 cfg)
{
    VME_REG(0x04) = cfg;
}

// @target 0x88320a14 0x0c vme_set_ctrl_1c
void vme_set_ctrl_1c(u32 val)
{
    VME_REG(0x1c) = val;
}

// @target 0x88320a20 0x0c vme_clear_ctrl_1c
void vme_clear_ctrl_1c(void)
{
    VME_REG(0x1c) = 0;
}

// @target 0x88320a2c 0x30 vme_dma_load_a
void vme_dma_load_a(u32 addr, u32 vme_dst, u32 count)
{
    VME_REG(0x10) = vme_phys_addr(addr);
    VME_REG(0x14) = count - 1;
    VME_REG(0x18) = vme_dst;
    VME_REG(0x08) = 0x40;
}

// @target 0x88320a5c 0x30 vme_dma_load_b
void vme_dma_load_b(u32 addr, u32 vme_dst, u32 count)
{
    VME_REG(0x10) = vme_phys_addr(addr);
    VME_REG(0x14) = count - 1;
    VME_REG(0x18) = vme_dst;
    VME_REG(0x08) = 0x48;
}

// @target 0x88320a8c 0x58 vme_dma_2d_a
void vme_dma_2d_a(u32 addr, u32 vme_dst, u32 width, u32 height,
                  u32 stride, u32 p5, u32 p6, u32 count2)
{
    VME_REG(0x10) = vme_phys_addr(addr);
    VME_REG(0x14) = ((height - 1) << 16) | ((width - 1) & 0xffffu);
    VME_REG(0x18) = vme_dst;
    VME_REG(0x20) = stride << 2;
    VME_REG(0x24) = count2 - 1;
    VME_REG(0x28) = (p6 << 16) | (p5 & 0xffffu);
    VME_REG(0x08) = 0x50;
}

// @target 0x88320ae4 0x58 vme_dma_2d_b
void vme_dma_2d_b(u32 addr, u32 vme_dst, u32 width, u32 height,
                  u32 stride, u32 p5, u32 p6, u32 count2)
{
    VME_REG(0x10) = vme_phys_addr(addr);
    VME_REG(0x14) = ((height - 1) << 16) | ((width - 1) & 0xffffu);
    VME_REG(0x18) = vme_dst;
    VME_REG(0x20) = stride << 1;
    VME_REG(0x24) = count2 - 1;
    VME_REG(0x28) = (p6 << 16) | (p5 & 0xffffu);
    VME_REG(0x08) = 0x52;
}

// @target 0x88320b3c 0x58 vme_dma_2d_c
void vme_dma_2d_c(u32 addr, u32 vme_dst, u32 width, u32 height,
                  u32 stride, u32 p5, u32 p6, u32 count2)
{
    VME_REG(0x10) = vme_phys_addr(addr);
    VME_REG(0x14) = ((height - 1) << 16) | ((width - 1) & 0xffffu);
    VME_REG(0x18) = vme_dst;
    VME_REG(0x20) = stride << 2;
    VME_REG(0x24) = count2 - 1;
    VME_REG(0x28) = (p6 << 16) | (p5 & 0xffffu);
    VME_REG(0x08) = 0x58;
}

// @target 0x88320b94 0x58 vme_dma_2d_d
void vme_dma_2d_d(u32 addr, u32 vme_dst, u32 width, u32 height,
                  u32 stride, u32 p5, u32 p6, u32 count2)
{
    VME_REG(0x10) = vme_phys_addr(addr);
    VME_REG(0x14) = ((height - 1) << 16) | ((width - 1) & 0xffffu);
    VME_REG(0x18) = vme_dst;
    VME_REG(0x20) = stride << 1;
    VME_REG(0x24) = count2 - 1;
    VME_REG(0x28) = (p6 << 16) | (p5 & 0xffffu);
    VME_REG(0x08) = 0x5a;
}

// @target 0x88320bec 0x24 vme_dma_raw_a
void vme_dma_raw_a(u32 src, u32 dst, u32 count)
{
    VME_REG(0x10) = src;
    VME_REG(0x14) = count - 1;
    VME_REG(0x18) = dst;
    VME_REG(0x08) = 0x28;
}

// @target 0x88320c10 0x24 vme_dma_raw_b
void vme_dma_raw_b(u32 p0, u32 dst, u32 count)
{
    VME_REG(0x14) = count - 1;
    VME_REG(0x18) = dst;
    VME_REG(0x2c) = p0;
    VME_REG(0x08) = 0x20;
}

// @target 0x88320c34 0x20 vme_cmd_21
void vme_cmd_21(u32 dst, u32 count)
{
    VME_REG(0x14) = count - 1;
    VME_REG(0x18) = dst;
    VME_REG(0x08) = 0x21;
}

// @target 0x88320c54 0x30 vme_dma_load_c
void vme_dma_load_c(u32 addr, u32 vme_dst, u32 count)
{
    VME_REG(0x10) = vme_phys_addr(addr);
    VME_REG(0x14) = count - 1;
    VME_REG(0x18) = vme_dst;
    VME_REG(0x08) = 0x04;
}

// @target 0x88320c84 0x24 vme_load_microcode
void vme_load_microcode(u32 addr)
{
    VME_REG(0x10) = vme_phys_addr(addr);
    VME_REG(0x08) = 0x05;
}

// @target 0x88320ca8 0x10 vme_cmd_02
void vme_cmd_02(void)
{
    VME_REG(0x08) = 0x02;
}

// @target 0x88320cb8 0x10 vme_cmd_08
void vme_cmd_08(void)
{
    VME_REG(0x08) = 0x08;
}

// @target 0x88320cc8 0x10 vme_cmd_03_start
void vme_cmd_03_start(void)
{
    VME_REG(0x08) = 0x03;
}

// @target 0x88320cd8 0x10 vme_cmd_18_sync
void vme_cmd_18_sync(void)
{
    VME_REG(0x08) = 0x18;
}
