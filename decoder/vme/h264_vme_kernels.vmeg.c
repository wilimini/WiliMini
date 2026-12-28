/* H.264 Inter reconstruction VME2 compute kernels written in vmeg
 * (transpiled with third_party/vme2-next-level/vmegc.py --compat fat).
 *
 * All kernels are clean-room open implementations using only documented
 * portable VME2 ALU / AGU / XPCR primitives (zero Sony firmware microcode).
 *
 * Scratchpad quarter layout (each BASE_0..3 bank = 2048 words = 4 x 512):
 *   Q0 = 0x000..0x1ff   Q1 = 0x200..0x3ff
 *   Q2 = 0x400..0x5ff   Q3 = 0x600..0x7ff
 */

#ifdef H264_VME_HOST_TEST
#include <stdint.h>
#include <string.h>
#include "vme-lib.h"
#include "vme-fu-opcodes.h"
static u32 *g_h264_vme_host_ctx_ptr;
#undef VME_BASE
#define VME_BASE(index) (g_h264_vme_host_ctx_ptr[(index)])
static inline void h264_vme_ctx_zero(void *p, u32 val, u32 n)
{
    g_h264_vme_host_ctx_ptr = (u32 *)p;
    memset(p, (int)val, n);
}
static inline void h264_vme_ctx_wb(void *p, u32 n) { (void)p; (void)n; }
#undef meCoreMemset
#undef meCoreDcacheWritebackRange
#define meCoreMemset h264_vme_ctx_zero
#define meCoreDcacheWritebackRange h264_vme_ctx_wb
#else
#include <stdint.h>
#include <me-core-mapper/me-core-mapper.h>
#include <me-core-mapper/vme-lib.h>
#include <me-core-mapper/vme-fu-opcodes.h>
static inline void h264_vme_ctx_zero(void *p, u32 val, u32 n)
{
    u32 *w = (u32 *)p;
    (void)val;
    for (u32 i = 0; i < (n >> 2); ++i)
        w[i] = 0;
}
static inline void h264_vme_ctx_wb(void *p, u32 n)
{
    uintptr_t a = (uintptr_t)p & ~(uintptr_t)63u;
    uintptr_t end = (uintptr_t)p + n;
    __asm__ volatile("sync" ::: "memory");
    for (; a < end; a += 64u)
        __asm__ volatile("cache 0x1a, 0(%0)" :: "r"(a) : "memory");
    __asm__ volatile("sync" ::: "memory");
}
#undef meCoreMemset
#undef meCoreDcacheWritebackRange
#define meCoreMemset h264_vme_ctx_zero
#define meCoreDcacheWritebackRange h264_vme_ctx_wb
#endif

#include "me_vme_kernels.h"

/* =========================================================================
 * 1. AVC eDRAM Chroma De-interleave & Re-interleave
 * ========================================================================= */

/* Unpack interleaved AVC eDRAM chroma (TOP_2 = ce, TOP_3 = co, each halfword
 * = (Cr << 8) | Cb) into planar packed 2x u8 halfwords via XPCR write-pack:
 *   BASE_0 = Cb_even, BASE_1 = Cr_even, BASE_2 = Cb_odd, BASE_3 = Cr_odd. */
.kernel h264_chroma_unpack_pack memory {
  .params { int cnt; }
  Agu t = { count: cnt };
  Agu w1 = { count: cnt, cyc: auto };
  Agu w2 = { count: cnt, cyc: auto };
  Staging hi2, hi3;

  .pe0 { .top = t; .write = w1; .spad = top2 & 0xff; }
  .pe1 { .top = t; .write = w2; hi2 = shrcst(top2, 8); .spad = hi2 & 0xff; }
  .pe2 { .top = t; .write = w1; .spad = top3 & 0xff; }
  .pe3 { .top = t; .write = w2; hi3 = shrcst(top3, 8); .spad = hi3 & 0xff; }
  .regs { .icn { .xpcr = 0x0000000f; } }
}

/* Re-interleave planar packed 2x u8 chroma into AVC eDRAM format (Cr<<8)|Cb:
 *   TOP_0 = Cb_even, TOP_1 = Cr_even, TOP_2 = Cb_odd, TOP_3 = Cr_odd.
 * Pass lo writes even-x halfwords at step=2 offset 0 (BASE_0 = ce, BASE_2 = co).
 * Pass hi writes odd-x halfwords at step=2 offset 1 (two passes: even rows, odd rows).
 * Real PSP-3000 VME2 silicon rule (mode 4): AGU terminates on pos == count, so
 * step=1 uses cnt_t = N - 1 while step=2 MUST use cnt_w = (N - 1) * 2. */
.kernel h264_chroma_repack_lo memory {
  .params { int cnt_t; int cnt_w; }
  Agu t = { count: cnt_t };
  Agu w = { count: cnt_w, offset: 0, step: 2, cyc: auto };
  Staging cb0e, cr0e, cb0o, cr0o;

  .pe0 { .top = t; cb0e = top0 & 0xff; }
  .pe1 { .top = t; cr0e = top1 << 8; }
  .pe2 { .top = t; cb0o = top2 & 0xff; }
  .pe3 { .top = t; cr0o = top3 << 8; }

  .pe0 { .write = w; .spad = cb0e | cr0e; }
  .pe2 { .write = w; .spad = cb0o | cr0o; }
}

.kernel h264_chroma_repack_hi_e memory {
  .params { int cnt_t; int cnt_w; }
  Agu t = { count: cnt_t };
  Agu w = { count: cnt_w, offset: 1, step: 2, cyc: auto };
  Staging s0, cb1, p1, cr1;

  .pe0 { .top = t; s0 = shrcst(top0, 8); cb1 = s0 & 0xff; }
  .pe1 { .top = t; p1 = pass(top1); cr1 = p1 & 0xff00; }
  .pe2 { .write = w; .spad[0] = cb1 | cr1; }
}

.kernel h264_chroma_repack_hi_o memory {
  .params { int cnt_t; int cnt_w; }
  Agu t = { count: cnt_t };
  Agu w = { count: cnt_w, offset: 1, step: 2, cyc: auto };
  Staging s2, cb1, p3, cr1;

  .pe0 { .top = t; s2 = shrcst(top2, 8); cb1 = s2 & 0xff; }
  .pe1 { .top = t; p3 = pass(top3); cr1 = p3 & 0xff00; }
  .pe2 { .top = t; .write = w; .spad[2] = cb1 | cr1; }
  .pe3 { .top = t; }
}

/* =========================================================================
 * 2. Exact H.264 4x4 Integer IDCT (Pass 1 -> 4-phase Transpose -> Pass 2)
 * ========================================================================= */

/* Pass 1: 1D 4-point vertical H.264 IDCT
 *   TOP_0..3[0..cnt4] = coeff rows 0..3 -> BASE_0..3[0x000..cnt4]. */
.kernel h264_idct4_p1 memory {
  .params { int cnt4; }
  Agu t = { count: cnt4 };
  Agu w = { count: cnt4, offset: 0, cyc: auto };
  Staging z0, z1, z2, z3;

  .pe0 { .top = t; z0 = top0 + top2; }
  .pe1 { .top = t; z1 = top0 - top2; }
  .pe2 { .top = t; z2 = (top1 >> 1) - top3; }
  .pe3 { .top = t; z3 = top1 + (top3 >> 1); }

  .pe0 { .write = w; .spad = z0 + z3; }
  .pe1 { .write = w; .spad = z1 + z2; }
  .pe2 { .write = w; .spad = z1 - z2; }
  .pe3 { .write = w; .spad = z0 - z3; }
}

/* 4-phase Latin-square 4x4 transpose: BASE_0..3[0x000] -> BASE_0..3[0x400].
 * Caller must pass an EVEN cnt_t (odd block count) for step=4 AGUs. */
.kernel h264_idct4_t0 memory {
  .params { int cnt_t; }
  .pe0 { .base = { count: cnt_t, offset: 0, step: 4 }; .write = { count: cnt_t, offset: 0x400, step: 4, cyc: auto }; .spad = pass(base0); }
  .pe1 { .base = { count: cnt_t, offset: 1, step: 4 }; .write = { count: cnt_t, offset: 0x401, step: 4, cyc: auto }; .spad = pass(base1); }
  .pe2 { .base = { count: cnt_t, offset: 2, step: 4 }; .write = { count: cnt_t, offset: 0x402, step: 4, cyc: auto }; .spad = pass(base2); }
  .pe3 { .base = { count: cnt_t, offset: 3, step: 4 }; .write = { count: cnt_t, offset: 0x403, step: 4, cyc: auto }; .spad = pass(base3); }
}

.kernel h264_idct4_t1 memory {
  .params { int cnt_t; }
  .pe0 { .base = { count: cnt_t, offset: 1, step: 4 }; .write = { count: cnt_t, offset: 0x403, step: 4, cyc: auto }; .spad = pass(base3); }
  .pe1 { .base = { count: cnt_t, offset: 2, step: 4 }; .write = { count: cnt_t, offset: 0x400, step: 4, cyc: auto }; .spad = pass(base0); }
  .pe2 { .base = { count: cnt_t, offset: 3, step: 4 }; .write = { count: cnt_t, offset: 0x401, step: 4, cyc: auto }; .spad = pass(base1); }
  .pe3 { .base = { count: cnt_t, offset: 0, step: 4 }; .write = { count: cnt_t, offset: 0x402, step: 4, cyc: auto }; .spad = pass(base2); }
}

.kernel h264_idct4_t2 memory {
  .params { int cnt_t; }
  .pe0 { .base = { count: cnt_t, offset: 2, step: 4 }; .write = { count: cnt_t, offset: 0x402, step: 4, cyc: auto }; .spad = pass(base2); }
  .pe1 { .base = { count: cnt_t, offset: 3, step: 4 }; .write = { count: cnt_t, offset: 0x403, step: 4, cyc: auto }; .spad = pass(base3); }
  .pe2 { .base = { count: cnt_t, offset: 0, step: 4 }; .write = { count: cnt_t, offset: 0x400, step: 4, cyc: auto }; .spad = pass(base0); }
  .pe3 { .base = { count: cnt_t, offset: 1, step: 4 }; .write = { count: cnt_t, offset: 0x401, step: 4, cyc: auto }; .spad = pass(base1); }
}

.kernel h264_idct4_t3 memory {
  .params { int cnt_t; }
  .pe0 { .base = { count: cnt_t, offset: 3, step: 4 }; .write = { count: cnt_t, offset: 0x401, step: 4, cyc: auto }; .spad = pass(base1); }
  .pe1 { .base = { count: cnt_t, offset: 0, step: 4 }; .write = { count: cnt_t, offset: 0x402, step: 4, cyc: auto }; .spad = pass(base2); }
  .pe2 { .base = { count: cnt_t, offset: 1, step: 4 }; .write = { count: cnt_t, offset: 0x403, step: 4, cyc: auto }; .spad = pass(base3); }
  .pe3 { .base = { count: cnt_t, offset: 2, step: 4 }; .write = { count: cnt_t, offset: 0x400, step: 4, cyc: auto }; .spad = pass(base0); }
}

/* Pass 2: 1D 4-point horizontal H.264 IDCT + 32 rounding bias
 *   BASE_0..3[0x400..0x400+cnt4] -> BASE_0..3[0x000..cnt4].
 *   Output layout matches mefp_idct4_add before >> 6 (fused into add_clip
 *   via OP_ADD_SHF for 100% PSP-1000/3000 --compat fat portability). */
.kernel h264_idct4_p2 memory {
  .params { int cnt4; }
  Agu b = { count: cnt4, offset: 0x400 };
  Agu w = { count: cnt4, offset: 0, cyc: auto };
  Staging z0, z1, z2, z3;

  .pe0 { .base = b; z0 = base0 + base2; }
  .pe1 { .base = b; z1 = base0 - base2; }
  .pe2 { .base = b; z2 = (base1 >> 1) - base3; }
  .pe3 { .base = b; z3 = base1 + (base3 >> 1); }

  .pe0 { .write = w; .spad = z0 + z3 + 32; }
  .pe1 { .write = w; .spad = z1 + z2 + 32; }
  .pe2 { .write = w; .spad = z1 - z2 + 32; }
  .pe3 { .write = w; .spad = z0 - z3 + 32; }
}

/* =========================================================================
 * 3. Shared Unpack + Residual Add + [0..255] Clip + XPCR Write-Pack
 *    Works for BOTH 4x4 (up to 120 blocks) and 8x8 (up to 60 blocks, 2 halves).
 * ========================================================================= */

/* Extract low byte (even-x pixel, 0..255) from TOP_k[top_off] into rotated
 * bank BASE_{(k+1)&3}[dst_off] so add_clip passes have zero bank conflicts. */
.kernel h264_u8_unpack_lo memory {
  .params { int cnt2; int top_off; int dst_off; }
  Agu t = { count: cnt2, offset: top_off };
  .pe0 { .top = t; .write = { count: cnt2, offset: dst_off, cyc: auto }; .spad[1] = top0 & 0xff; }
  .pe1 { .top = t; .write = { count: cnt2, offset: dst_off, cyc: auto }; .spad[2] = top1 & 0xff; }
  .pe2 { .top = t; .write = { count: cnt2, offset: dst_off, cyc: auto }; .spad[3] = top2 & 0xff; }
  .pe3 { .top = t; .write = { count: cnt2, offset: dst_off, cyc: auto }; .spad[0] = top3 & 0xff; }
}

/* Extract high byte (odd-x pixel, 0..255) from TOP_k[top_off] into rotated
 * bank BASE_{(k+1)&3}[dst_off]. */
.kernel h264_u8_unpack_hi memory {
  .params { int cnt2; int top_off; int dst_off; }
  Agu t = { count: cnt2, offset: top_off };
  Staging h0, h1, h2, h3;
  .pe0 { .top = t; .write = { count: cnt2, offset: dst_off, cyc: auto }; h0 = shrcst(top0, 8); .spad[1] = h0 & 0xff; }
  .pe1 { .top = t; .write = { count: cnt2, offset: dst_off, cyc: auto }; h1 = shrcst(top1, 8); .spad[2] = h1 & 0xff; }
  .pe2 { .top = t; .write = { count: cnt2, offset: dst_off, cyc: auto }; h2 = shrcst(top2, 8); .spad[3] = h2 & 0xff; }
  .pe3 { .top = t; .write = { count: cnt2, offset: dst_off, cyc: auto }; h3 = shrcst(top3, 8); .spad[0] = h3 & 0xff; }
}

/* Fused Shift-Right-6 + Add + Clip [0, 255] for banks 0 & 2
 * (pred in banks 1 & 3 at pred_off, res*64+32 in banks 0 & 2 at res_off).
 * Uses OP_ADD_SHF (0x040) + OP_CLP (0x07c): 2 FUs, 100% --compat fat portable.
 * Real PSP-3000 silicon: step=1 uses cnt1 = N - 1, step=2 uses cnt2 = (N - 1) * 2. */
.kernel h264_add_clip_02 memory {
  .params { int cnt1; int cnt2; int res_off; int pred_off; int dst_off; }
  Agu br = { count: cnt2, offset: res_off, step: 2 };
  Agu bp = { count: cnt1, offset: pred_off, step: 1 };
  Agu w  = { count: cnt2, offset: dst_off, step: 2, cyc: auto };
  Staging s0, s2;

  .pe0 { .base = br; .write = w; s0 = base1 + (base0 >> 6); .spad = clamp(s0, 0, 255); }
  .pe1 { .base = bp; }
  .pe2 { .base = br; .write = w; s2 = base3 + (base2 >> 6); .spad = clamp(s2, 0, 255); }
  .pe3 { .base = bp; }
}

/* Fused Shift-Right-6 + Add + Clip [0, 255] for banks 1 & 3
 * (pred in banks 2 & 0 at pred_off, res*64+32 in banks 1 & 3 at res_off). */
.kernel h264_add_clip_13 memory {
  .params { int cnt1; int cnt2; int res_off; int pred_off; int dst_off; }
  Agu bp = { count: cnt1, offset: pred_off, step: 1 };
  Agu br = { count: cnt2, offset: res_off, step: 2 };
  Agu w  = { count: cnt2, offset: dst_off, step: 2, cyc: auto };
  Staging s1, s3;

  .pe0 { .base = bp; }
  .pe1 { .base = br; .write = w; s1 = base2 + (base1 >> 6); .spad = clamp(s1, 0, 255); }
  .pe2 { .base = bp; }
  .pe3 { .base = br; .write = w; s3 = base0 + (base3 >> 6); .spad = clamp(s3, 0, 255); }
}

/* Pack 2x unsigned bytes per word via XPCR write-pack:
 *   BASE_k[src_off..src_off+cnt] -> BASE_k[dst_off..dst_off+(cnt+1)/2-1]. */
.kernel h264_pack_u8 memory {
  .params { int cnt; int src_off; int dst_off; }
  Agu b = { count: cnt, offset: src_off };
  Agu w = { count: cnt, offset: dst_off, cyc: auto };

  .pe0 { .base = b; .write = w; .spad = pass(base0); }
  .pe1 { .base = b; .write = w; .spad = pass(base1); }
  .pe2 { .base = b; .write = w; .spad = pass(base2); }
  .pe3 { .base = b; .write = w; .spad = pass(base3); }
  .regs { .icn { .xpcr = 0x0000000f; } }
}

/* =========================================================================
 * 4. Exact H.264 8x8 Integer IDCT (High Profile, up to 60 blocks = 3840 px)
 * ========================================================================= */

/* Pass 1 Even: TOP_0..3[0x000] (c0,c2,c4,c6) -> BASE_0..3[0x000] (b0,b2,b4,b6). */
.kernel h264_idct8_p1_even memory {
  .params { int cnt8; }
  Agu t = { count: cnt8, offset: 0 };
  Agu w = { count: cnt8, offset: 0, cyc: auto };
  Staging a0, a2, a4, a6;

  .pe0 { .top = t; a0 = top0 + top2; }
  .pe1 { .top = t; a2 = top0 - top2; }
  .pe2 { .top = t; a4 = (top1 >> 1) - top3; }
  .pe3 { .top = t; a6 = top1 + (top3 >> 1); }

  .pe0 { .write = w; .spad = a0 + a6; }
  .pe1 { .write = w; .spad = a2 + a4; }
  .pe2 { .write = w; .spad = a2 - a4; }
  .pe3 { .write = w; .spad = a0 - a6; }
}

/* Pass 1 Odd A: TOP_0..3[0x400] (c1,c3,c5,c7) -> BASE_0..3[0x600] = (h7,h3,h5,h1)
 * where h_k = c_k + (c_k >> 1). */
.kernel h264_idct8_p1_odd_a memory {
  .params { int cnt8; }
  Agu t = { count: cnt8, offset: 0x400 };
  Agu w = { count: cnt8, offset: 0x600, cyc: auto };

  .pe0 { .top = t; .write = w; .spad = top3 + (top3 >> 1); }
  .pe1 { .top = t; .write = w; .spad = top1 + (top1 >> 1); }
  .pe2 { .top = t; .write = w; .spad = top2 + (top2 >> 1); }
  .pe3 { .top = t; .write = w; .spad = top0 + (top0 >> 1); }
}

/* Pass 1 Odd B: TOP_0..3[0x400] (c1,c3,c5,c7) + BASE_0..3[0x600] (h7,h3,h5,h1, cyc: 3)
 *   -> BASE_0..3[0x200] = (a1, a3, a5, a7). */
.kernel h264_idct8_p1_odd_b memory {
  .params { int cnt8; }
  Agu t = { count: cnt8, offset: 0x400 };
  Agu b = { count: cnt8, offset: 0x600, cyc: 3 };
  Agu w = { count: cnt8, offset: 0x200, cyc: auto };
  Staging d1, d3, d5, d7;

  .pe0 { .top = t; .base = b; d1 = top2 - top1; }
  .pe1 { .top = t; .base = b; d3 = top0 + top3; }
  .pe2 { .top = t; .base = b; d5 = top3 - top0; }
  .pe3 { .top = t; .base = b; d7 = top1 + top2; }

  .pe0 { .write = w; .spad = d1 - base0; }
  .pe1 { .write = w; .spad = d3 - base1; }
  .pe2 { .write = w; .spad = d5 + base2; }
  .pe3 { .write = w; .spad = d7 + base3; }
}

/* Pass 1 Odd C: BASE_0..3[0x200] (a1,a3,a5,a7) -> BASE_0..3[0x400] (b1,b3,b5,b7). */
.kernel h264_idct8_p1_odd_c memory {
  .params { int cnt8; }
  Agu b = { count: cnt8, offset: 0x200 };
  Agu w = { count: cnt8, offset: 0x400, cyc: auto };

  .pe0 { .base = b; .write = w; .spad = base0 + (base3 >> 2); }
  .pe1 { .base = b; .write = w; .spad = base1 + (base2 >> 2); }
  .pe2 { .base = b; .write = w; .spad = (base1 >> 2) - base2; }
  .pe3 { .base = b; .write = w; .spad = base3 - (base0 >> 2); }
}

/* Pass 1 Final 0: B0[0x000]=b0, B1[0x000]=b2, B2[0x400]=b5, B3[0x400]=b7
 *   -> BASE_0..3[0x200] = (y0, y7, y1, y6). */
.kernel h264_idct8_p1_f0 memory {
  .params { int cnt8; }
  Agu b_lo = { count: cnt8, offset: 0 };
  Agu b_hi = { count: cnt8, offset: 0x400 };
  Agu w    = { count: cnt8, offset: 0x200, cyc: auto };

  .pe0 { .base = b_lo; .write = w; .spad = base0 + base3; }
  .pe1 { .base = b_lo; .write = w; .spad = base0 - base3; }
  .pe2 { .base = b_hi; .write = w; .spad = base1 + base2; }
  .pe3 { .base = b_hi; .write = w; .spad = base1 - base2; }
}

/* Pass 1 Final 1: B0[0x400]=b1, B1[0x400]=b3, B2[0x000]=b4, B3[0x000]=b6
 *   -> BASE_0..3[0x600] = (y2, y5, y3, y4). */
.kernel h264_idct8_p1_f1 memory {
  .params { int cnt8; }
  Agu b_hi = { count: cnt8, offset: 0x400 };
  Agu b_lo = { count: cnt8, offset: 0 };
  Agu w    = { count: cnt8, offset: 0x600, cyc: auto };

  .pe0 { .base = b_hi; .write = w; .spad = base2 + base1; }
  .pe1 { .base = b_hi; .write = w; .spad = base2 - base1; }
  .pe2 { .base = b_lo; .write = w; .spad = base3 + base0; }
  .pe3 { .base = b_lo; .write = w; .spad = base3 - base0; }
}

/* 8x8 Transpose primitives: 4 cyclic bank permutations, step=8.
 * Caller passes EVEN cnt_t8 (odd block count) so step=8 never stalls. */
.kernel h264_trans8_rot0 memory {
  .params { int cnt_t8; int r0; int r1; int r2; int r3; int w0; int w1; int w2; int w3; }
  .pe0 { .base = { count: cnt_t8, offset: r0, step: 8 }; .write = { count: cnt_t8, offset: w0, step: 8, cyc: auto }; .spad = pass(base0); }
  .pe1 { .base = { count: cnt_t8, offset: r1, step: 8 }; .write = { count: cnt_t8, offset: w1, step: 8, cyc: auto }; .spad = pass(base1); }
  .pe2 { .base = { count: cnt_t8, offset: r2, step: 8 }; .write = { count: cnt_t8, offset: w2, step: 8, cyc: auto }; .spad = pass(base2); }
  .pe3 { .base = { count: cnt_t8, offset: r3, step: 8 }; .write = { count: cnt_t8, offset: w3, step: 8, cyc: auto }; .spad = pass(base3); }
}

.kernel h264_trans8_rot1 memory {
  .params { int cnt_t8; int r0; int r1; int r2; int r3; int w0; int w1; int w2; int w3; }
  .pe0 { .base = { count: cnt_t8, offset: r0, step: 8 }; .write = { count: cnt_t8, offset: w0, step: 8, cyc: auto }; .spad = pass(base3); }
  .pe1 { .base = { count: cnt_t8, offset: r1, step: 8 }; .write = { count: cnt_t8, offset: w1, step: 8, cyc: auto }; .spad = pass(base0); }
  .pe2 { .base = { count: cnt_t8, offset: r2, step: 8 }; .write = { count: cnt_t8, offset: w2, step: 8, cyc: auto }; .spad = pass(base1); }
  .pe3 { .base = { count: cnt_t8, offset: r3, step: 8 }; .write = { count: cnt_t8, offset: w3, step: 8, cyc: auto }; .spad = pass(base2); }
}

.kernel h264_trans8_rot2 memory {
  .params { int cnt_t8; int r0; int r1; int r2; int r3; int w0; int w1; int w2; int w3; }
  .pe0 { .base = { count: cnt_t8, offset: r0, step: 8 }; .write = { count: cnt_t8, offset: w0, step: 8, cyc: auto }; .spad = pass(base2); }
  .pe1 { .base = { count: cnt_t8, offset: r1, step: 8 }; .write = { count: cnt_t8, offset: w1, step: 8, cyc: auto }; .spad = pass(base3); }
  .pe2 { .base = { count: cnt_t8, offset: r2, step: 8 }; .write = { count: cnt_t8, offset: w2, step: 8, cyc: auto }; .spad = pass(base0); }
  .pe3 { .base = { count: cnt_t8, offset: r3, step: 8 }; .write = { count: cnt_t8, offset: w3, step: 8, cyc: auto }; .spad = pass(base1); }
}

.kernel h264_trans8_rot3 memory {
  .params { int cnt_t8; int r0; int r1; int r2; int r3; int w0; int w1; int w2; int w3; }
  .pe0 { .base = { count: cnt_t8, offset: r0, step: 8 }; .write = { count: cnt_t8, offset: w0, step: 8, cyc: auto }; .spad = pass(base1); }
  .pe1 { .base = { count: cnt_t8, offset: r1, step: 8 }; .write = { count: cnt_t8, offset: w1, step: 8, cyc: auto }; .spad = pass(base2); }
  .pe2 { .base = { count: cnt_t8, offset: r2, step: 8 }; .write = { count: cnt_t8, offset: w2, step: 8, cyc: auto }; .spad = pass(base3); }
  .pe3 { .base = { count: cnt_t8, offset: r3, step: 8 }; .write = { count: cnt_t8, offset: w3, step: 8, cyc: auto }; .spad = pass(base0); }
}

/* Pass 2 Even: BASE_0..3[0x000] (c0,c2,c4,c6) -> BASE_0..3[0x200] (b0,b2,b4,b6). */
.kernel h264_idct8_p2_even memory {
  .params { int cnt8; }
  Agu b = { count: cnt8, offset: 0 };
  Agu w = { count: cnt8, offset: 0x200, cyc: auto };
  Staging a0, a2, a4, a6;

  .pe0 { .base = b; a0 = base0 + base2; }
  .pe1 { .base = b; a2 = base0 - base2; }
  .pe2 { .base = b; a4 = (base1 >> 1) - base3; }
  .pe3 { .base = b; a6 = base1 + (base3 >> 1); }

  .pe0 { .write = w; .spad = a0 + a6; }
  .pe1 { .write = w; .spad = a2 + a4; }
  .pe2 { .write = w; .spad = a2 - a4; }
  .pe3 { .write = w; .spad = a0 - a6; }
}

/* Pass 2 Odd H: BASE_0..3[0x400] (c1,c3,c5,c7) -> BASE_0..3[0x600] = (h7, h5, h3, h1). */
.kernel h264_idct8_p2_odd_h memory {
  .params { int cnt8; }
  Agu b = { count: cnt8, offset: 0x400 };
  Agu w = { count: cnt8, offset: 0x600, cyc: auto };

  .pe0 { .base = b; .write = w; .spad = base3 + (base3 >> 1); }
  .pe1 { .base = b; .write = w; .spad = base2 + (base2 >> 1); }
  .pe2 { .base = b; .write = w; .spad = base1 + (base1 >> 1); }
  .pe3 { .base = b; .write = w; .spad = base0 + (base0 >> 1); }
}

/* Pass 2 Odd D: BASE_0..3[0x400] (c1,c3,c5,c7) -> BASE_0..3[0x000] = (d5, d1, d7, d3)
 * pre-permuted so odd_b0 and odd_b1 read all 4 distinct BASE banks with zero conflict. */
.kernel h264_idct8_p2_odd_d memory {
  .params { int cnt8; }
  Agu b = { count: cnt8, offset: 0x400 };
  Agu w = { count: cnt8, offset: 0, cyc: auto };

  .pe0 { .base = b; .write = w; .spad = base3 - base0; }
  .pe1 { .base = b; .write = w; .spad = base2 - base1; }
  .pe2 { .base = b; .write = w; .spad = base1 + base2; }
  .pe3 { .base = b; .write = w; .spad = base0 + base3; }
}

/* Pass 2 Odd B0: a1 = d1(B1[0x000]) - h7(B0[0x600]) -> B0[0x400];
 *                a3 = d3(B3[0x000]) - h3(B2[0x600]) -> B1[0x400]. */
.kernel h264_idct8_p2_odd_b0 memory {
  .params { int cnt8; }
  Agu b_h = { count: cnt8, offset: 0x600 };
  Agu b_d = { count: cnt8, offset: 0 };

  .pe0 { .base = b_h; .write = { count: cnt8, offset: 0x400, cyc: auto }; .spad[0] = base1 - base0; }
  .pe1 { .base = b_d; }
  .pe2 { .base = b_h; .write = { count: cnt8, offset: 0x400, cyc: auto }; .spad[1] = base3 - base2; }
  .pe3 { .base = b_d; }
}

/* Pass 2 Odd B1: a5 = d5(B0[0x000]) + h5(B1[0x600]) -> B2[0x400];
 *                a7 = d7(B2[0x000]) + h1(B3[0x600]) -> B3[0x400]. */
.kernel h264_idct8_p2_odd_b1 memory {
  .params { int cnt8; }
  Agu b_d = { count: cnt8, offset: 0 };
  Agu b_h = { count: cnt8, offset: 0x600 };

  .pe0 { .base = b_d; }
  .pe1 { .base = b_h; .write = { count: cnt8, offset: 0x400, cyc: auto }; .spad[2] = base0 + base1; }
  .pe2 { .base = b_d; }
  .pe3 { .base = b_h; .write = { count: cnt8, offset: 0x400, cyc: auto }; .spad[3] = base2 + base3; }
}

/* Pass 2 Odd C: BASE_0..3[0x400] (a1,a3,a5,a7) -> BASE_0..3[0x600] (b1,b3,b5,b7). */
.kernel h264_idct8_p2_odd_c memory {
  .params { int cnt8; }
  Agu b = { count: cnt8, offset: 0x400 };
  Agu w = { count: cnt8, offset: 0x600, cyc: auto };

  .pe0 { .base = b; .write = w; .spad = base0 + (base3 >> 2); }
  .pe1 { .base = b; .write = w; .spad = base1 + (base2 >> 2); }
  .pe2 { .base = b; .write = w; .spad = (base1 >> 2) - base2; }
  .pe3 { .base = b; .write = w; .spad = base3 - (base0 >> 2); }
}

/* Pass 2 Final 0 + 32 rounding bias (>> 6 fused in add_clip):
 *   B0[0x200]=b0, B1[0x200]=b2, B2[0x600]=b5, B3[0x600]=b7
 *   -> BASE_0..3[0x000] = Rows (0, 1, 6, 7). */
.kernel h264_idct8_p2_f0_r6 memory {
  .params { int cnt8; }
  Agu b_e = { count: cnt8, offset: 0x200 };
  Agu b_o = { count: cnt8, offset: 0x600 };
  Agu w   = { count: cnt8, offset: 0, cyc: auto };

  .pe0 { .base = b_e; .write = w; .spad = base0 + base3 + 32; }
  .pe1 { .base = b_e; .write = w; .spad = base1 + base2 + 32; }
  .pe2 { .base = b_o; .write = w; .spad = base1 - base2 + 32; }
  .pe3 { .base = b_o; .write = w; .spad = base0 - base3 + 32; }
}

/* Pass 2 Final 1 + 32 rounding bias (>> 6 fused in add_clip):
 *   B0[0x600]=b1, B1[0x600]=b3, B2[0x200]=b4, B3[0x200]=b6
 *   -> BASE_0..3[0x400] = Rows (2, 3, 4, 5). */
.kernel h264_idct8_p2_f1_r6 memory {
  .params { int cnt8; }
  Agu b_o = { count: cnt8, offset: 0x600 };
  Agu b_e = { count: cnt8, offset: 0x200 };
  Agu w   = { count: cnt8, offset: 0x400, cyc: auto };

  .pe0 { .base = b_o; .write = w; .spad = base2 + base1 + 32; }
  .pe1 { .base = b_o; .write = w; .spad = base3 + base0 + 32; }
  .pe2 { .base = b_e; .write = w; .spad = base3 - base0 + 32; }
  .pe3 { .base = b_e; .write = w; .spad = base2 - base1 + 32; }
}

/* =========================================================================
 * 5. Public C Context-Builder Entry Points
 * ========================================================================= */

void h264_vme_build_chroma_unpack(uint32_t *ctx, int cnt)
{
  @kernel h264_chroma_unpack_pack build {
    .memory = ctx;
    .params = { cnt: cnt };
  }
}

void h264_vme_build_chroma_repack(uint32_t *ctx_lo, uint32_t *ctx_hi_e, uint32_t *ctx_hi_o, int n_pairs)
{
  const int cnt_t = n_pairs - 1;
  const int cnt_w = (n_pairs - 1) * 2;
  @kernel h264_chroma_repack_lo build {
    .memory = ctx_lo;
    .params = { cnt_t: cnt_t, cnt_w: cnt_w };
  }
  @kernel h264_chroma_repack_hi_e build {
    .memory = ctx_hi_e;
    .params = { cnt_t: cnt_t, cnt_w: cnt_w };
  }
  @kernel h264_chroma_repack_hi_o build {
    .memory = ctx_hi_o;
    .params = { cnt_t: cnt_t, cnt_w: cnt_w };
  }
}

void h264_vme_build_idct4_chain(uint32_t ctxs[6][VME_CONTEXT_WORD_COUNT], int n_blocks)
{
  const int cnt4  = n_blocks * 4 - 1;
  const int cnt_t = (n_blocks - 1) * 4;

  @kernel h264_idct4_p1 build {
    .memory = ctxs[0];
    .params = { cnt4: cnt4 };
  }
  @kernel h264_idct4_t0 build {
    .memory = ctxs[1];
    .params = { cnt_t: cnt_t };
  }
  @kernel h264_idct4_t1 build {
    .memory = ctxs[2];
    .params = { cnt_t: cnt_t };
  }
  @kernel h264_idct4_t2 build {
    .memory = ctxs[3];
    .params = { cnt_t: cnt_t };
  }
  @kernel h264_idct4_t3 build {
    .memory = ctxs[4];
    .params = { cnt_t: cnt_t };
  }
  @kernel h264_idct4_p2 build {
    .memory = ctxs[5];
    .params = { cnt4: cnt4 };
  }
}

void h264_vme_build_add_clip_chain(uint32_t ctxs[7][VME_CONTEXT_WORD_COUNT],
                                   int n_pixels_per_row, int top_off,
                                   int res_base, int tmp_pred, int tmp_out, int pack_dst)
{
  const int n_pairs  = n_pixels_per_row >> 1;
  const int cnt_px   = n_pixels_per_row - 1;
  const int cnt1     = n_pairs - 1;
  const int cnt2     = (n_pairs - 1) * 2;

  @kernel h264_u8_unpack_lo build {
    .memory = ctxs[0];
    .params = { cnt2: cnt1, top_off: top_off, dst_off: tmp_pred };
  }
  @kernel h264_add_clip_02 build {
    .memory = ctxs[1];
    .params = { cnt1: cnt1, cnt2: cnt2, res_off: res_base, pred_off: tmp_pred, dst_off: tmp_out };
  }
  @kernel h264_add_clip_13 build {
    .memory = ctxs[2];
    .params = { cnt1: cnt1, cnt2: cnt2, res_off: res_base, pred_off: tmp_pred, dst_off: tmp_out };
  }
  @kernel h264_u8_unpack_hi build {
    .memory = ctxs[3];
    .params = { cnt2: cnt1, top_off: top_off, dst_off: tmp_pred };
  }
  @kernel h264_add_clip_02 build {
    .memory = ctxs[4];
    .params = { cnt1: cnt1, cnt2: cnt2, res_off: res_base + 1, pred_off: tmp_pred, dst_off: tmp_out + 1 };
  }
  @kernel h264_add_clip_13 build {
    .memory = ctxs[5];
    .params = { cnt1: cnt1, cnt2: cnt2, res_off: res_base + 1, pred_off: tmp_pred, dst_off: tmp_out + 1 };
  }
  /* Real PSP-3000 silicon: XPCR write-pack shifts the full write address
   * (offset + i) >> 1, so dst_off must be pack_dst * 2. */
  @kernel h264_pack_u8 build {
    .memory = ctxs[6];
    .params = { cnt: cnt_px, src_off: tmp_out, dst_off: pack_dst * 2 };
  }
}

void h264_vme_build_idct8_chain(uint32_t ctxs[H264_VME_IDCT8_CHAIN_LEN][VME_CONTEXT_WORD_COUNT], int n_blocks)
{
  const int cnt8   = n_blocks * 8 - 1;
  const int cnt_t8 = (n_blocks - 1) * 8;

  /* Stage 0..5: 1D vertical 8-point H.264 IDCT */
  @kernel h264_idct8_p1_even build {
    .memory = ctxs[0];
    .params = { cnt8: cnt8 };
  }
  @kernel h264_idct8_p1_odd_a build {
    .memory = ctxs[1];
    .params = { cnt8: cnt8 };
  }
  @kernel h264_idct8_p1_odd_b build {
    .memory = ctxs[2];
    .params = { cnt8: cnt8 };
  }
  @kernel h264_idct8_p1_odd_c build {
    .memory = ctxs[3];
    .params = { cnt8: cnt8 };
  }
  @kernel h264_idct8_p1_f0 build {
    .memory = ctxs[4];
    .params = { cnt8: cnt8 };
  }
  @kernel h264_idct8_p1_f1 build {
    .memory = ctxs[5];
    .params = { cnt8: cnt8 };
  }

  /* Stage 6..21: 16-phase 8x8 transpose:
   *   Source Q1 (0x200): B0=r0, B1=r7, B2=r1, B3=r6
   *   Source Q3 (0x600): B0=r2, B1=r5, B2=r3, B3=r4
   *   Dest Q0 (0x000): B0=c0, B1=c2, B2=c4, B3=c6 (indexed by row r=0..7)
   *   Dest Q2 (0x400): B0=c1, B1=c3, B2=c5, B3=c7 (indexed by row r=0..7) */

  /* Group A: Q1 (r0,r7,r1,r6) -> Q0 (c0,c2,c4,c6) */
  @kernel h264_trans8_rot0 build {
    .memory = ctxs[6];
    .params = { cnt_t8: cnt_t8, r0: 0x200, r1: 0x202, r2: 0x204, r3: 0x206, w0: 0, w1: 7, w2: 1, w3: 6 };
  }
  @kernel h264_trans8_rot1 build {
    .memory = ctxs[7];
    .params = { cnt_t8: cnt_t8, r0: 0x202, r1: 0x204, r2: 0x206, r3: 0x200, w0: 6, w1: 0, w2: 7, w3: 1 };
  }
  @kernel h264_trans8_rot2 build {
    .memory = ctxs[8];
    .params = { cnt_t8: cnt_t8, r0: 0x204, r1: 0x206, r2: 0x200, r3: 0x202, w0: 1, w1: 6, w2: 0, w3: 7 };
  }
  @kernel h264_trans8_rot3 build {
    .memory = ctxs[9];
    .params = { cnt_t8: cnt_t8, r0: 0x206, r1: 0x200, r2: 0x202, r3: 0x204, w0: 7, w1: 1, w2: 6, w3: 0 };
  }

  /* Group B: Q1 (r0,r7,r1,r6) -> Q2 (c1,c3,c5,c7) */
  @kernel h264_trans8_rot0 build {
    .memory = ctxs[10];
    .params = { cnt_t8: cnt_t8, r0: 0x201, r1: 0x203, r2: 0x205, r3: 0x207, w0: 0x400, w1: 0x407, w2: 0x401, w3: 0x406 };
  }
  @kernel h264_trans8_rot1 build {
    .memory = ctxs[11];
    .params = { cnt_t8: cnt_t8, r0: 0x203, r1: 0x205, r2: 0x207, r3: 0x201, w0: 0x406, w1: 0x400, w2: 0x407, w3: 0x401 };
  }
  @kernel h264_trans8_rot2 build {
    .memory = ctxs[12];
    .params = { cnt_t8: cnt_t8, r0: 0x205, r1: 0x207, r2: 0x201, r3: 0x203, w0: 0x401, w1: 0x406, w2: 0x400, w3: 0x407 };
  }
  @kernel h264_trans8_rot3 build {
    .memory = ctxs[13];
    .params = { cnt_t8: cnt_t8, r0: 0x207, r1: 0x201, r2: 0x203, r3: 0x205, w0: 0x407, w1: 0x401, w2: 0x406, w3: 0x400 };
  }

  /* Group C: Q3 (r2,r5,r3,r4) -> Q0 (c0,c2,c4,c6) */
  @kernel h264_trans8_rot0 build {
    .memory = ctxs[14];
    .params = { cnt_t8: cnt_t8, r0: 0x600, r1: 0x602, r2: 0x604, r3: 0x606, w0: 2, w1: 5, w2: 3, w3: 4 };
  }
  @kernel h264_trans8_rot1 build {
    .memory = ctxs[15];
    .params = { cnt_t8: cnt_t8, r0: 0x602, r1: 0x604, r2: 0x606, r3: 0x600, w0: 4, w1: 2, w2: 5, w3: 3 };
  }
  @kernel h264_trans8_rot2 build {
    .memory = ctxs[16];
    .params = { cnt_t8: cnt_t8, r0: 0x604, r1: 0x606, r2: 0x600, r3: 0x602, w0: 3, w1: 4, w2: 2, w3: 5 };
  }
  @kernel h264_trans8_rot3 build {
    .memory = ctxs[17];
    .params = { cnt_t8: cnt_t8, r0: 0x606, r1: 0x600, r2: 0x602, r3: 0x604, w0: 5, w1: 3, w2: 4, w3: 2 };
  }

  /* Group D: Q3 (r2,r5,r3,r4) -> Q2 (c1,c3,c5,c7) */
  @kernel h264_trans8_rot0 build {
    .memory = ctxs[18];
    .params = { cnt_t8: cnt_t8, r0: 0x601, r1: 0x603, r2: 0x605, r3: 0x607, w0: 0x402, w1: 0x405, w2: 0x403, w3: 0x404 };
  }
  @kernel h264_trans8_rot1 build {
    .memory = ctxs[19];
    .params = { cnt_t8: cnt_t8, r0: 0x603, r1: 0x605, r2: 0x607, r3: 0x601, w0: 0x404, w1: 0x402, w2: 0x405, w3: 0x403 };
  }
  @kernel h264_trans8_rot2 build {
    .memory = ctxs[20];
    .params = { cnt_t8: cnt_t8, r0: 0x605, r1: 0x607, r2: 0x601, r3: 0x603, w0: 0x403, w1: 0x404, w2: 0x402, w3: 0x405 };
  }
  @kernel h264_trans8_rot3 build {
    .memory = ctxs[21];
    .params = { cnt_t8: cnt_t8, r0: 0x607, r1: 0x601, r2: 0x603, r3: 0x605, w0: 0x405, w1: 0x403, w2: 0x404, w3: 0x402 };
  }

  /* Stage 22..29: 1D horizontal 8-point H.264 IDCT + 32 rounding bias */
  @kernel h264_idct8_p2_even build {
    .memory = ctxs[22];
    .params = { cnt8: cnt8 };
  }
  @kernel h264_idct8_p2_odd_h build {
    .memory = ctxs[23];
    .params = { cnt8: cnt8 };
  }
  @kernel h264_idct8_p2_odd_d build {
    .memory = ctxs[24];
    .params = { cnt8: cnt8 };
  }
  @kernel h264_idct8_p2_odd_b0 build {
    .memory = ctxs[25];
    .params = { cnt8: cnt8 };
  }
  @kernel h264_idct8_p2_odd_b1 build {
    .memory = ctxs[26];
    .params = { cnt8: cnt8 };
  }
  @kernel h264_idct8_p2_odd_c build {
    .memory = ctxs[27];
    .params = { cnt8: cnt8 };
  }
  @kernel h264_idct8_p2_f0_r6 build {
    .memory = ctxs[28];
    .params = { cnt8: cnt8 };
  }
  @kernel h264_idct8_p2_f1_r6 build {
    .memory = ctxs[29];
    .params = { cnt8: cnt8 };
  }
}
