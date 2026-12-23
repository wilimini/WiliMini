#include "me_types.h"

#define VME_DSP(off) MMIO32(0x440f8000u + (off))

// @target 0x883752e0 0x20 audioproc_vme_set_loops_a
void audioproc_vme_set_loops_a(u32 n)
{
    u32 v = n + 0x10000u;
    VME_DSP(0x088) = v;
    VME_DSP(0x0a0) = v;
    VME_DSP(0x0b8) = v;
}

// @target 0x88375300 0x24 audioproc_vme_set_loops_b
void audioproc_vme_set_loops_b(u32 n)
{
    u32 v = n + 0x18000u;
    VME_DSP(0x08c) = v;
    VME_DSP(0x0a4) = v;
    VME_DSP(0x0bc) = v;
}

// @target 0x88375324 0x7c audioproc_vme_set_quad_loops
void audioproc_vme_set_quad_loops(s32 n)
{
    s32 q = n / 4;
    u32 lp = (u32)q + 0xffffu;
    VME_DSP(0x0a0) = lp;
    VME_DSP(0x0b8) = lp;
    VME_DSP(0x0e4) = (u32)q + 0x8400000au;
    VME_DSP(0x0e8) = lp;
    VME_DSP(0x12c) = (u32)(n / 2) + 0x8400000au;
    VME_DSP(0x130) = lp;
    VME_DSP(0x174) = (u32)((n * 3) / 4) + 0x8400000au;
    VME_DSP(0x178) = lp;
}

// @target 0x883753a0 0x78 audioproc_vme_init_regs
void audioproc_vme_init_regs(void)
{
    VME_DSP(0x000) = 0x03008000u;
    VME_DSP(0x004) = 0x03808000u;
    VME_DSP(0x074) = 0x00002210u;
    VME_DSP(0x078) = 0x00003200u;
    VME_DSP(0x09c) = 0;
    VME_DSP(0x0a4) = 0x00008000u;
    VME_DSP(0x0a8) = 0x0000c000u;
    VME_DSP(0x0b4) = 0x84060546u;
    VME_DSP(0x0b8) = 0x00010032u;
    VME_DSP(0x12c) = 0x84000514u;
    VME_DSP(0x130) = 0x00010032u;
    VME_DSP(0x134) = 0;
    VME_DSP(0x138) = 0;
}

// @target 0x88375418 0x80 audioproc_vme_setup_xcorr
void audioproc_vme_setup_xcorr(s32 n, u32 p1, u32 p2, u32 p3)
{
    u32 q = (u32)(n / 4) + 0x10000u;
    u32 n4 = (u32)n + 0x40000u;
    VME_DSP(0x0a0) = q;
    VME_DSP(0x088) = n4;
    VME_DSP(0x084) = p3 + 0x84000205u;
    VME_DSP(0x09c) = p2 + 0x84000514u;
    VME_DSP(0x0b4) = p1 + 0x84070200u;
    VME_DSP(0x0b8) = n4;
    VME_DSP(0x0e8) = q;
    VME_DSP(0x12c) = p1 + 0x84000401u;
    VME_DSP(0x130) = n4;
}

// @target 0x88375498 0x40 audioproc_vme_setup_ch_l
void audioproc_vme_setup_ch_l(u32 off)
{
    VME_DSP(0x008) = 0x02200c5au;
    VME_DSP(0x00c) = 0x02a00c00u;
    VME_DSP(0x09c) = off + 0x84000514u;
    VME_DSP(0x0e4) = 0x80000400u;
}

// @target 0x883754d8 0x40 audioproc_vme_setup_ch_r
void audioproc_vme_setup_ch_r(u32 off)
{
    VME_DSP(0x008) = 0x02a00c5au;
    VME_DSP(0x00c) = 0x02200c00u;
    VME_DSP(0x09c) = 0x80000400u;
    VME_DSP(0x0e4) = off + 0x84000514u;
}

// @target 0x88375a60 0x64 audioproc_vme_setup_ola_a
void audioproc_vme_setup_ola_a(u32 n, u32 shift)
{
    u32 lp = n + 0xfffeu;
    VME_DSP(0x0a0) = lp;
    VME_DSP(0x000) = shift + 0x42240c40u;
    VME_DSP(0x004) = shift + 0x52a40c40u;
    VME_DSP(0x008) = shift + 0x42240c40u;
    VME_DSP(0x00c) = shift + 0x52a40c40u;
    VME_DSP(0x09c) = 0x8400000au;
    VME_DSP(0x0b8) = lp;
    VME_DSP(0x0e4) = n + 0x84000009u;
    VME_DSP(0x0e8) = lp;
}

// @target 0x88375ac4 0x50 audioproc_vme_setup_ola_b
void audioproc_vme_setup_ola_b(u32 a, u32 b, u32 shift)
{
    u32 lp = (b - a) + 0x10000u;
    VME_DSP(0x0a0) = lp;
    VME_DSP(0x00c) = shift + 0x63240c40u;
    VME_DSP(0x09c) = 0x80000400u;
    VME_DSP(0x12c) = a + 0x84000009u;
    VME_DSP(0x130) = lp;
    VME_DSP(0x148) = lp;
}

// @target 0x88375b14 0xb8 audioproc_vme_setup_ola_c
void audioproc_vme_setup_ola_c(u32 a, u32 b, u32 shift)
{
    u32 lp = (b - a) + 0x10000u;
    VME_DSP(0x088) = lp;
    VME_DSP(0x000) = shift + 0x42200c40u;
    VME_DSP(0x004) = shift + 0x23200c40u;
    VME_DSP(0x008) = shift + 0x02a00c40u;
    VME_DSP(0x00c) = shift + 0x73a00c40u;
    VME_DSP(0x084) = a + 0x84000004u;
    VME_DSP(0x114) = a + 0x84000002u;
    VME_DSP(0x118) = lp;
    VME_DSP(0x09c) = a * 2u + 0x84000009u;
    VME_DSP(0x0a0) = (b - a) * 2u + 0x20000u;
    VME_DSP(0x0b8) = lp;
    VME_DSP(0x0e8) = lp;
}

// @target 0x88375bcc 0x60 audioproc_vme_setup_ola_d
void audioproc_vme_setup_ola_d(u32 a, u32 b, u32 shift)
{
    u32 lp = (b - a) + 0x10000u;
    VME_DSP(0x088) = lp;
    VME_DSP(0x008) = shift + 0x63240c40u;
    VME_DSP(0x0a0) = lp;
    VME_DSP(0x0e8) = lp;
    VME_DSP(0x12c) = a * 2u + 0x84000008u;
    VME_DSP(0x130) = (b - a) * 2u + 0x20000u;
    VME_DSP(0x178) = lp;
    VME_DSP(0x190) = lp;
}

// @target 0x88375c2c 0x4c audioproc_vme_set_shifts
void audioproc_vme_set_shifts(u32 shift)
{
    VME_DSP(0x000) = shift + 0x02240c40u;
    VME_DSP(0x004) = shift + 0x12a40c40u;
    VME_DSP(0x008) = shift + 0x23240c40u;
    VME_DSP(0x00c) = shift + 0x33a40c40u;
}

// @target 0x88375c78 0x8c audioproc_vme_setup_fir
void audioproc_vme_setup_fir(u32 a, u32 b)
{
    u32 lp = a + 0x10003u;
    VME_DSP(0x088) = lp;
    VME_DSP(0x084) = 0x84000001u;
    VME_DSP(0x09c) = a + 0x84000006u;
    VME_DSP(0x0a0) = lp;
    VME_DSP(0x0b4) = b + 0x80060514u;
    VME_DSP(0x0b8) = lp;
    VME_DSP(0x0e4) = a + 0x84000008u;
    VME_DSP(0x0e8) = lp;
    VME_DSP(0x12c) = a + 0x8400000au;
    VME_DSP(0x130) = lp;
    VME_DSP(0x174) = a + 0x8400000cu;
    VME_DSP(0x178) = lp;
}
