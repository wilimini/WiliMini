/* ME half of the whole-frame H.264 pipeline: intra prediction, exact motion
 * compensation (6-tap qpel, packed chroma, emulated edges, weighted
 * prediction) and integer IDCT, run by a persistent worker on the Media
 * Engine. This file must stay free of VFPU code and libc calls: everything it
 * reaches runs on ME with its own caches. */
#include <stdint.h>
#include <stddef.h>
#include <me-core-mapper/me-core-mapper.h>

#include "me_bridge.h"
#include "me_clock_rpc.h"
#include "mefp_shared.h"
#include "me_avc_mc.h"
#include "me_qpel_exact.h"
#if PSP_VME_INTER_RECON
#include "me_vme_recon.h"
#endif

extern void __real_ff_h264qpel_init(H264QpelContext *, int);
extern void __real_ff_h264chroma_init(H264ChromaContext *, int);
extern void ff_h264_pred_init(H264PredContext *, int, int, int);
extern void ff_h264dsp_init(H264DSPContext *, int, int);

/* Pure-integer Allegrex DSP kernels (no VFPU, no libc calls) */

static inline uint8_t mefp_clip_u8(int a)
{
    return (uint8_t)meq_clip_u8(a);
}

static void mefp_put16(uint8_t *dst, const uint8_t *src, ptrdiff_t stride)
{
    if (((uintptr_t)dst | (uintptr_t)stride) & 3) {
        for (int r = 0; r < 16; ++r) {
            for (int c = 0; c < 16; ++c) dst[c] = src[c];
            dst += stride; src += stride;
        }
        return;
    }
    for (int r = 0; r < 16; ++r) {
        uint32_t a, b, c, d;
        __asm__ volatile(
            "ulw %0, 0(%4)\n\tulw %1, 4(%4)\n\t"
            "ulw %2, 8(%4)\n\tulw %3, 12(%4)\n\t"
            "sw %0, 0(%5)\n\tsw %1, 4(%5)\n\tsw %2, 8(%5)\n\tsw %3, 12(%5)"
            : "=&r"(a), "=&r"(b), "=&r"(c), "=&r"(d)
            : "r"(src), "r"(dst) : "memory");
        src += stride; dst += stride;
    }
}

static void mefp_avg16(uint8_t *dst, const uint8_t *src, ptrdiff_t stride)
{
    if (((uintptr_t)dst | (uintptr_t)stride) & 3) {
        for (int r = 0; r < 16; ++r) {
            for (int c = 0; c < 16; ++c) dst[c] = (uint8_t)((dst[c] + src[c] + 1) >> 1);
            dst += stride; src += stride;
        }
        return;
    }
#define MEFP_AVG_WORD(OFF) do { \
    uint32_t a, b; \
    __asm__ volatile("ulw %0, " #OFF "(%2)\n\tlw %1, " #OFF "(%3)" \
                     : "=&r"(a), "=&r"(b) : "r"(src), "r"(dst) : "memory"); \
    uint32_t res = (a | b) - (((a ^ b) & 0xfefefefeu) >> 1); \
    __asm__ volatile("sw %0, " #OFF "(%1)" :: "r"(res), "r"(dst) : "memory"); \
} while (0)
    for (int r = 0; r < 16; ++r) {
        MEFP_AVG_WORD(0); MEFP_AVG_WORD(4); MEFP_AVG_WORD(8); MEFP_AVG_WORD(12);
        src += stride; dst += stride;
    }
#undef MEFP_AVG_WORD
}

static void mefp_put8(uint8_t *dst, const uint8_t *src, ptrdiff_t stride)
{
    if (((uintptr_t)dst | (uintptr_t)stride) & 3) {
        for (int r = 0; r < 8; ++r) {
            for (int c = 0; c < 8; ++c) dst[c] = src[c];
            dst += stride; src += stride;
        }
        return;
    }
    for (int r = 0; r < 8; ++r) {
        uint32_t a, b;
        __asm__ volatile(
            "ulw %0, 0(%2)\n\tulw %1, 4(%2)\n\t"
            "sw %0, 0(%3)\n\tsw %1, 4(%3)"
            : "=&r"(a), "=&r"(b)
            : "r"(src), "r"(dst) : "memory");
        src += stride; dst += stride;
    }
}

static void mefp_avg8(uint8_t *dst, const uint8_t *src, ptrdiff_t stride)
{
    if (((uintptr_t)dst | (uintptr_t)stride) & 3) {
        for (int r = 0; r < 8; ++r) {
            for (int c = 0; c < 8; ++c) dst[c] = (uint8_t)((dst[c] + src[c] + 1) >> 1);
            dst += stride; src += stride;
        }
        return;
    }
    for (int r = 0; r < 8; ++r) {
        uint32_t a0, b0, a1, b1;
        __asm__ volatile(
            "ulw %0, 0(%4)\n\tlw %1, 0(%5)\n\t"
            "ulw %2, 4(%4)\n\tlw %3, 4(%5)"
            : "=&r"(a0), "=&r"(b0), "=&r"(a1), "=&r"(b1)
            : "r"(src), "r"(dst) : "memory");
        uint32_t r0 = (a0 | b0) - (((a0 ^ b0) & 0xfefefefeu) >> 1);
        uint32_t r1 = (a1 | b1) - (((a1 ^ b1) & 0xfefefefeu) >> 1);
        __asm__ volatile("sw %0, 0(%2)\n\tsw %1, 4(%2)" :: "r"(r0), "r"(r1), "r"(dst) : "memory");
        src += stride; dst += stride;
    }
}

static inline uint32_t mefp_ulw(const uint8_t *p)
{
    uint32_t v;
    __asm__ volatile("ulw %0, 0(%1)" : "=r"(v) : "r"(p) : "memory");
    return v;
}

static inline uint32_t mefp_chroma_mix4_bilin(
    uint32_t a, uint32_t b, uint32_t c, uint32_t d,
    unsigned wa, unsigned wb, unsigned wc, unsigned wd)
{
    const uint32_t mask = 0x00ff00ffu;
    uint32_t lo = ((a & mask) * wa + (b & mask) * wb + (c & mask) * wc + (d & mask) * wd + 0x00200020u) >> 6;
    uint32_t hi = (((a >> 8) & mask) * wa + ((b >> 8) & mask) * wb +
                   ((c >> 8) & mask) * wc + ((d >> 8) & mask) * wd + 0x00200020u) >> 6;
    return (lo & mask) | ((hi & mask) << 8);
}

static inline uint32_t mefp_chroma_mix4_1d(
    uint32_t a, uint32_t b, unsigned wa, unsigned wb)
{
    const uint32_t mask = 0x00ff00ffu;
    uint32_t lo = ((a & mask) * wa + (b & mask) * wb + 0x00040004u) >> 3;
    uint32_t hi = (((a >> 8) & mask) * wa + ((b >> 8) & mask) * wb + 0x00040004u) >> 3;
    return (lo & mask) | ((hi & mask) << 8);
}

/* Fast SWAR 2-tap bilinear luma MC for non-reference B-frames (zero temporal drift). */
static inline uint32_t mefp_luma_mix4_bilin(
    uint32_t a, uint32_t b, uint32_t c, uint32_t d,
    unsigned wa, unsigned wb, unsigned wc, unsigned wd)
{
    const uint32_t mask = 0x00ff00ffu;
    uint32_t lo = ((a & mask) * wa + (b & mask) * wb + (c & mask) * wc + (d & mask) * wd + 0x00080008u) >> 4;
    uint32_t hi = (((a >> 8) & mask) * wa + ((b >> 8) & mask) * wb +
                   ((c >> 8) & mask) * wc + ((d >> 8) & mask) * wd + 0x00080008u) >> 4;
    return (lo & mask) | ((hi & mask) << 8);
}

static inline uint32_t mefp_luma_mix4_1d(uint32_t a, uint32_t b, unsigned frac)
{
    if (frac == 2u) return meq_avg4(a, b);
    const uint32_t mask = 0x00ff00ffu;
    unsigned wa = 4u - frac, wb = frac;
    uint32_t lo = ((a & mask) * wa + (b & mask) * wb + 0x00020002u) >> 2;
    uint32_t hi = (((a >> 8) & mask) * wa + ((b >> 8) & mask) * wb + 0x00020002u) >> 2;
    return (lo & mask) | ((hi & mask) << 8);
}

static __attribute__((noinline, optimize("O2"))) void mefp_luma_bilin(
    uint8_t *d, const uint8_t *s, ptrdiff_t st,
    int w, int h, unsigned fx, unsigned fy, int is_avg)
{
    if (fx && fy) {
        unsigned wa = (4u - fx) * (4u - fy), wb = fx * (4u - fy),
                 wc = (4u - fx) * fy, wd = fx * fy;
        uint32_t top[4], topn[4];
        const int words = w >> 2;
        uint32_t t0 = mefp_ulw(s);
        for (int i = 0; i < words; ++i) {
            uint32_t tn = (i + 1 < words) ? mefp_ulw(s + (i + 1) * 4) : (uint32_t)s[w];
            top[i] = t0;
            topn[i] = (t0 >> 8) | (tn << 24);
            t0 = tn;
        }
        s += st;
        for (int row = 0; row < h; ++row) {
            uint32_t b0 = mefp_ulw(s);
            for (int i = 0; i < words; ++i) {
                uint32_t bn = (i + 1 < words) ? mefp_ulw(s + (i + 1) * 4) : (uint32_t)s[w];
                uint32_t b0n = (b0 >> 8) | (bn << 24);
                meq_store4(d + i * 4, mefp_luma_mix4_bilin(top[i], topn[i], b0, b0n, wa, wb, wc, wd), is_avg);
                top[i] = b0;
                topn[i] = b0n;
                b0 = bn;
            }
            d += st; s += st;
        }
    } else if (fx) {
        const int words = w >> 2;
        for (int row = 0; row < h; ++row) {
            uint32_t a0 = mefp_ulw(s);
            for (int i = 0; i < words; ++i) {
                uint32_t an = (i + 1 < words) ? mefp_ulw(s + (i + 1) * 4) : (uint32_t)s[w];
                uint32_t b0 = (a0 >> 8) | (an << 24);
                meq_store4(d + i * 4, mefp_luma_mix4_1d(a0, b0, fx), is_avg);
                a0 = an;
            }
            d += st; s += st;
        }
    } else {
        const int words = w >> 2;
        uint32_t top[4];
        for (int i = 0; i < words; ++i) top[i] = mefp_ulw(s + i * 4);
        s += st;
        for (int row = 0; row < h; ++row) {
            for (int i = 0; i < words; ++i) {
                uint32_t b0 = mefp_ulw(s + i * 4);
                meq_store4(d + i * 4, mefp_luma_mix4_1d(top[i], b0, fy), is_avg);
                top[i] = b0;
            }
            d += st; s += st;
        }
    }
}

static inline void mefp_chroma_store4(uint8_t *d, uint32_t value, unsigned avg)
{
    if (avg) {
        uint32_t old;
        __asm__ volatile("lw %0, 0(%1)" : "=r"(old) : "r"(d) : "memory");
        value = (old | value) - (((old ^ value) & 0xfefefefeu) >> 1);
    }
    __asm__ volatile("sw %0, 0(%1)" :: "r"(value), "r"(d) : "memory");
}

/* Exact 8-bit chroma MC with row-reuse (50% fewer loads), single-load shift
 * for s+1 (no overlapping ulw), and aligned lw/sw stores for dst. */
static __attribute__((noinline)) void mefp_chroma_exact(
    uint8_t *d, const uint8_t *s, ptrdiff_t st,
    int h, int x, int y, unsigned width, unsigned avg)
{
    if (!x && !y) {
        for (int row = 0; row < h; ++row) {
            for (unsigned col = 0; col < width; col += 4)
                mefp_chroma_store4(d + col, mefp_ulw(s + col), avg);
            d += st; s += st;
        }
        return;
    }
    if (x && y) {
        unsigned wa = (8 - x) * (8 - y), wb = x * (8 - y), wc = (8 - x) * y, wd = x * y;
        if (width == 8) {
            uint32_t t0 = mefp_ulw(s);
            uint32_t t1 = mefp_ulw(s + 4);
            uint32_t t0n = (t0 >> 8) | (t1 << 24);
            uint32_t t1n = (t1 >> 8) | ((uint32_t)s[8] << 24);
            s += st;
            for (int row = 0; row < h; ++row) {
                uint32_t b0 = mefp_ulw(s);
                uint32_t b1 = mefp_ulw(s + 4);
                uint32_t b0n = (b0 >> 8) | (b1 << 24);
                uint32_t b1n = (b1 >> 8) | ((uint32_t)s[8] << 24);
                mefp_chroma_store4(d,     mefp_chroma_mix4_bilin(t0, t0n, b0, b0n, wa, wb, wc, wd), avg);
                mefp_chroma_store4(d + 4, mefp_chroma_mix4_bilin(t1, t1n, b1, b1n, wa, wb, wc, wd), avg);
                t0 = b0; t1 = b1; t0n = b0n; t1n = b1n;
                d += st; s += st;
            }
        } else {
            uint32_t t0 = mefp_ulw(s);
            uint32_t t0n = (t0 >> 8) | ((uint32_t)s[4] << 24);
            s += st;
            for (int row = 0; row < h; ++row) {
                uint32_t b0 = mefp_ulw(s);
                uint32_t b0n = (b0 >> 8) | ((uint32_t)s[4] << 24);
                mefp_chroma_store4(d, mefp_chroma_mix4_bilin(t0, t0n, b0, b0n, wa, wb, wc, wd), avg);
                t0 = b0; t0n = b0n;
                d += st; s += st;
            }
        }
    } else if (x) {
        unsigned wx0 = 8 - (unsigned)x, wx1 = (unsigned)x;
        if (width == 8) {
            for (int row = 0; row < h; ++row) {
                uint32_t a0 = mefp_ulw(s);
                uint32_t a1 = mefp_ulw(s + 4);
                uint32_t b0 = (a0 >> 8) | (a1 << 24);
                uint32_t b1 = (a1 >> 8) | ((uint32_t)s[8] << 24);
                mefp_chroma_store4(d,     mefp_chroma_mix4_1d(a0, b0, wx0, wx1), avg);
                mefp_chroma_store4(d + 4, mefp_chroma_mix4_1d(a1, b1, wx0, wx1), avg);
                d += st; s += st;
            }
        } else {
            for (int row = 0; row < h; ++row) {
                uint32_t a0 = mefp_ulw(s);
                uint32_t b0 = (a0 >> 8) | ((uint32_t)s[4] << 24);
                mefp_chroma_store4(d, mefp_chroma_mix4_1d(a0, b0, wx0, wx1), avg);
                d += st; s += st;
            }
        }
    } else {
        unsigned wy0 = 8 - (unsigned)y, wy1 = (unsigned)y;
        if (width == 8) {
            uint32_t t0 = mefp_ulw(s);
            uint32_t t1 = mefp_ulw(s + 4);
            s += st;
            for (int row = 0; row < h; ++row) {
                uint32_t b0 = mefp_ulw(s);
                uint32_t b1 = mefp_ulw(s + 4);
                mefp_chroma_store4(d,     mefp_chroma_mix4_1d(t0, b0, wy0, wy1), avg);
                mefp_chroma_store4(d + 4, mefp_chroma_mix4_1d(t1, b1, wy0, wy1), avg);
                t0 = b0; t1 = b1;
                d += st; s += st;
            }
        } else {
            uint32_t t0 = mefp_ulw(s);
            s += st;
            for (int row = 0; row < h; ++row) {
                uint32_t b0 = mefp_ulw(s);
                mefp_chroma_store4(d, mefp_chroma_mix4_1d(t0, b0, wy0, wy1), avg);
                t0 = b0;
                d += st; s += st;
            }
        }
    }
}

static void mefp_chroma_put8(uint8_t *d, const uint8_t *s, ptrdiff_t st, int h, int x, int y)
{ mefp_chroma_exact(d, s, st, h, x, y, 8, 0); }
static void mefp_chroma_put4(uint8_t *d, const uint8_t *s, ptrdiff_t st, int h, int x, int y)
{ mefp_chroma_exact(d, s, st, h, x, y, 4, 0); }
static void mefp_chroma_avg8(uint8_t *d, const uint8_t *s, ptrdiff_t st, int h, int x, int y)
{ mefp_chroma_exact(d, s, st, h, x, y, 8, 1); }
static void mefp_chroma_avg4(uint8_t *d, const uint8_t *s, ptrdiff_t st, int h, int x, int y)
{ mefp_chroma_exact(d, s, st, h, x, y, 4, 1); }

static void mefp_emulated_edge_mc(uint8_t *buf, const uint8_t *src,
                                  ptrdiff_t buf_linesize, ptrdiff_t src_linesize,
                                  int block_w, int block_h,
                                  int src_x, int src_y, int w, int h)
{
    int x, y;
    if (!w || !h) return;

    if (src_y >= h) {
        src -= src_y * src_linesize;
        src += (h - 1) * src_linesize;
        src_y = h - 1;
    } else if (src_y <= -block_h) {
        src -= src_y * src_linesize;
        src += (1 - block_h) * src_linesize;
        src_y = 1 - block_h;
    }
    if (src_x >= w) {
        src -= (1 + src_x - w);
        src_x = w - 1;
    } else if (src_x <= -block_w) {
        src += (1 - block_w - src_x);
        src_x = 1 - block_w;
    }

    int start_y = src_y < 0 ? -src_y : 0;
    int start_x = src_x < 0 ? -src_x : 0;
    int end_y   = (h - src_y) < block_h ? (h - src_y) : block_h;
    int end_x   = (w - src_x) < block_w ? (w - src_x) : block_w;

    int copy_w = end_x - start_x;
    src += start_y * src_linesize + start_x;
    buf += start_x;

    for (y = 0; y < start_y; ++y) {
        for (x = 0; x < copy_w; ++x) buf[x] = src[x];
        buf += buf_linesize;
    }
    for (; y < end_y; ++y) {
        for (x = 0; x < copy_w; ++x) buf[x] = src[x];
        src += src_linesize;
        buf += buf_linesize;
    }
    src -= src_linesize;
    for (; y < block_h; ++y) {
        for (x = 0; x < copy_w; ++x) buf[x] = src[x];
        buf += buf_linesize;
    }

    buf -= block_h * buf_linesize + start_x;
    while (block_h--) {
        uint8_t left_val  = buf[start_x];
        uint8_t right_val = buf[end_x - 1];
        for (x = 0; x < start_x; ++x) buf[x] = left_val;
        for (x = end_x; x < block_w; ++x) buf[x] = right_val;
        buf += buf_linesize;
    }
}

/* Exact 8-bit H.264 4x4 IDCT add with 32-bit aligned lw/sw row updates. */
static void mefp_idct4_add(uint8_t *dst, int16_t *block, int stride)
{
    block[0] += 32;
    for (int i = 0; i < 4; ++i) {
        const unsigned z0 = block[i + 0] + (unsigned)block[i + 8];
        const unsigned z1 = block[i + 0] - (unsigned)block[i + 8];
        const unsigned z2 = (block[i + 4] >> 1) - (unsigned)block[i + 12];
        const unsigned z3 = block[i + 4] + (unsigned)(block[i + 12] >> 1);
        block[i + 0]  = (int16_t)(z0 + z3);
        block[i + 4]  = (int16_t)(z1 + z2);
        block[i + 8]  = (int16_t)(z1 - z2);
        block[i + 12] = (int16_t)(z0 - z3);
    }
    int r0[4], r1[4], r2[4], r3[4];
    for (int i = 0; i < 4; ++i) {
        const unsigned z0 = block[0 + 4 * i] + (unsigned)block[2 + 4 * i];
        const unsigned z1 = block[0 + 4 * i] - (unsigned)block[2 + 4 * i];
        const unsigned z2 = (block[1 + 4 * i] >> 1) - (unsigned)block[3 + 4 * i];
        const unsigned z3 = block[1 + 4 * i] + (unsigned)(block[3 + 4 * i] >> 1);
        r0[i] = (int)(z0 + z3) >> 6;
        r1[i] = (int)(z1 + z2) >> 6;
        r2[i] = (int)(z1 - z2) >> 6;
        r3[i] = (int)(z0 - z3) >> 6;
    }
#define MEFP_IDCT4_ROW(D, R) do { \
    uint32_t w; \
    __asm__ volatile("lw %0, 0(%1)" : "=r"(w) : "r"(D) : "memory"); \
    uint32_t out = (uint32_t)meq_clip_u8((int)(w & 0xffu) + (R)[0]) | \
                   ((uint32_t)meq_clip_u8((int)((w >> 8) & 0xffu) + (R)[1]) << 8) | \
                   ((uint32_t)meq_clip_u8((int)((w >> 16) & 0xffu) + (R)[2]) << 16) | \
                   ((uint32_t)meq_clip_u8((int)(w >> 24) + (R)[3]) << 24); \
    __asm__ volatile("sw %0, 0(%1)" :: "r"(out), "r"(D) : "memory"); \
} while (0)
    MEFP_IDCT4_ROW(dst,              r0);
    MEFP_IDCT4_ROW(dst + stride,     r1);
    MEFP_IDCT4_ROW(dst + 2 * stride, r2);
    MEFP_IDCT4_ROW(dst + 3 * stride, r3);
#undef MEFP_IDCT4_ROW
}

static void mefp_idct4_dc_add(uint8_t *dst, int16_t dc_raw, int stride)
{
    int dc = (dc_raw + 32) >> 6;
    if (!dc) return;
    for (int j = 0; j < 4; ++j) {
        uint32_t w;
        __asm__ volatile("lw %0, 0(%1)" : "=r"(w) : "r"(dst) : "memory");
        uint32_t out = (uint32_t)meq_clip_u8((int)(w & 0xffu) + dc) |
                       ((uint32_t)meq_clip_u8((int)((w >> 8) & 0xffu) + dc) << 8) |
                       ((uint32_t)meq_clip_u8((int)((w >> 16) & 0xffu) + dc) << 16) |
                       ((uint32_t)meq_clip_u8((int)(w >> 24) + dc) << 24);
        __asm__ volatile("sw %0, 0(%1)" :: "r"(out), "r"(dst) : "memory");
        dst += stride;
    }
}

/* Exact 8-bit H.264 8x8 IDCT add (matches FFmpeg h264idct_template.c, zero VFPU) */
static void mefp_idct8_add(uint8_t *dst, int16_t *block, int stride)
{
    block[0] += 32;
    for (int i = 0; i < 8; ++i) {
        const int16_t c0 = block[i + 0 * 8], c1 = block[i + 1 * 8];
        const int16_t c2 = block[i + 2 * 8], c3 = block[i + 3 * 8];
        const int16_t c4 = block[i + 4 * 8], c5 = block[i + 5 * 8];
        const int16_t c6 = block[i + 6 * 8], c7 = block[i + 7 * 8];
        if (!(c0 | c1 | c2 | c3 | c4 | c5 | c6 | c7))
            continue;

        const unsigned a0 = c0 + (unsigned)c4;
        const unsigned a2 = c0 - (unsigned)c4;
        const unsigned a4 = (c2 >> 1) - (unsigned)c6;
        const unsigned a6 = (c6 >> 1) + (unsigned)c2;
        const unsigned b0 = a0 + a6;
        const unsigned b2 = a2 + a4;
        const unsigned b4 = a2 - a4;
        const unsigned b6 = a0 - a6;

        const int a1 = -c3 + (unsigned)c5 - c7 - (c7 >> 1);
        const int a3 =  c1 + (unsigned)c7 - c3 - (c3 >> 1);
        const int a5 = -c1 + (unsigned)c7 + c5 + (c5 >> 1);
        const int a7 =  c3 + (unsigned)c5 + c1 + (c1 >> 1);

        const int b1 = (a7 >> 2) + (unsigned)a1;
        const int b3 = (unsigned)a3 + (a5 >> 2);
        const int b5 = (a3 >> 2) - (unsigned)a5;
        const int b7 = (unsigned)a7 - (a1 >> 2);

        block[i + 0 * 8] = (int16_t)(b0 + b7);
        block[i + 7 * 8] = (int16_t)(b0 - b7);
        block[i + 1 * 8] = (int16_t)(b2 + b5);
        block[i + 6 * 8] = (int16_t)(b2 - b5);
        block[i + 2 * 8] = (int16_t)(b4 + b3);
        block[i + 5 * 8] = (int16_t)(b4 - b3);
        block[i + 3 * 8] = (int16_t)(b6 + b1);
        block[i + 4 * 8] = (int16_t)(b6 - b1);
    }
    for (int i = 0; i < 8; ++i) {
        const unsigned a0 = block[0 + i * 8] + (unsigned)block[4 + i * 8];
        const unsigned a2 = block[0 + i * 8] - (unsigned)block[4 + i * 8];
        const unsigned a4 = (block[2 + i * 8] >> 1) - (unsigned)block[6 + i * 8];
        const unsigned a6 = (block[6 + i * 8] >> 1) + (unsigned)block[2 + i * 8];
        const unsigned b0 = a0 + a6;
        const unsigned b2 = a2 + a4;
        const unsigned b4 = a2 - a4;
        const unsigned b6 = a0 - a6;

        const int a1 = -(unsigned)block[3 + i * 8] + block[5 + i * 8] - block[7 + i * 8] - (block[7 + i * 8] >> 1);
        const int a3 =  (unsigned)block[1 + i * 8] + block[7 + i * 8] - block[3 + i * 8] - (block[3 + i * 8] >> 1);
        const int a5 = -(unsigned)block[1 + i * 8] + block[7 + i * 8] + block[5 + i * 8] + (block[5 + i * 8] >> 1);
        const int a7 =  (unsigned)block[3 + i * 8] + block[5 + i * 8] + block[1 + i * 8] + (block[1 + i * 8] >> 1);

        const unsigned b1 = (a7 >> 2) + (unsigned)a1;
        const unsigned b3 = (unsigned)a3 + (a5 >> 2);
        const unsigned b5 = (a3 >> 2) - (unsigned)a5;
        const unsigned b7 = (unsigned)a7 - (a1 >> 2);

        dst[i + 0 * stride] = mefp_clip_u8(dst[i + 0 * stride] + ((int)(b0 + b7) >> 6));
        dst[i + 1 * stride] = mefp_clip_u8(dst[i + 1 * stride] + ((int)(b2 + b5) >> 6));
        dst[i + 2 * stride] = mefp_clip_u8(dst[i + 2 * stride] + ((int)(b4 + b3) >> 6));
        dst[i + 3 * stride] = mefp_clip_u8(dst[i + 3 * stride] + ((int)(b6 + b1) >> 6));
        dst[i + 4 * stride] = mefp_clip_u8(dst[i + 4 * stride] + ((int)(b6 - b1) >> 6));
        dst[i + 5 * stride] = mefp_clip_u8(dst[i + 5 * stride] + ((int)(b4 - b3) >> 6));
        dst[i + 6 * stride] = mefp_clip_u8(dst[i + 6 * stride] + ((int)(b2 - b5) >> 6));
        dst[i + 7 * stride] = mefp_clip_u8(dst[i + 7 * stride] + ((int)(b0 - b7) >> 6));
    }
}

static void mefp_idct8_dc_add(uint8_t *dst, int16_t dc_raw, int stride)
{
    int dc = (dc_raw + 32) >> 6;
    if (!dc) return;
    for (int j = 0; j < 8; ++j) {
        for (int i = 0; i < 8; i += 4) {
            uint32_t w;
            __asm__ volatile("lw %0, 0(%1)" : "=r"(w) : "r"(dst + i) : "memory");
            uint32_t out = (uint32_t)meq_clip_u8((int)(w & 0xffu) + dc) |
                           ((uint32_t)meq_clip_u8((int)((w >> 8) & 0xffu) + dc) << 8) |
                           ((uint32_t)meq_clip_u8((int)((w >> 16) & 0xffu) + dc) << 16) |
                           ((uint32_t)meq_clip_u8((int)(w >> 24) + dc) << 24);
            __asm__ volatile("sw %0, 0(%1)" :: "r"(out), "r"(dst + i) : "memory");
        }
        dst += stride;
    }
}

/* Allegrex hardware min/max weighted & biweighted prediction (zero branches). */
static __attribute__((noinline)) void mefp_weight_w(
    uint8_t *block, ptrdiff_t stride, int height,
    int log2_denom, int weight, int offset, int width)
{
    int off = (offset << log2_denom) + (log2_denom ? (1 << (log2_denom - 1)) : 0);
    for (int y = 0; y < height; ++y, block += stride) {
        for (int x = 0; x < width; x += 4) {
            uint32_t w;
            __asm__ volatile("lw %0, 0(%1)" : "=r"(w) : "r"(block + x) : "memory");
            uint32_t out = (uint32_t)meq_clip_u8(((int)(w & 0xffu) * weight + off) >> log2_denom) |
                           ((uint32_t)meq_clip_u8(((int)((w >> 8) & 0xffu) * weight + off) >> log2_denom) << 8) |
                           ((uint32_t)meq_clip_u8(((int)((w >> 16) & 0xffu) * weight + off) >> log2_denom) << 16) |
                           ((uint32_t)meq_clip_u8(((int)(w >> 24) * weight + off) >> log2_denom) << 24);
            __asm__ volatile("sw %0, 0(%1)" :: "r"(out), "r"(block + x) : "memory");
        }
    }
}

static __attribute__((noinline)) void mefp_biweight_w(
    uint8_t *dst, uint8_t *src, ptrdiff_t stride, int height,
    int log2_denom, int weightd, int weights, int offset, int width)
{
    int off = ((offset + 1) | 1) << log2_denom;
    int sh = log2_denom + 1;
    /* Bit-exact 2-lane 16-bit SWAR fast path for non-negative unit-sum weights
     * with zero offset (covers all standard H.264 implicit weighted bipred:
     * log2_denom=5, w0+w1=64, off=32 -> max lane 255*64+32=16352, zero clip). */
    if (offset == 0 && weightd >= 0 && weights >= 0 && sh <= 7 &&
        (weightd + weights) == (1 << sh)) {
        const uint32_t mask = 0x00ff00ffu;
        const uint32_t wd_u = (uint32_t)weightd;
        const uint32_t ws_u = (uint32_t)weights;
        const uint32_t bias = ((uint32_t)off << 16) | (uint32_t)off;
        for (int y = 0; y < height; ++y, dst += stride, src += stride) {
            for (int x = 0; x < width; x += 4) {
                uint32_t wd, ws;
                __asm__ volatile("lw %0, 0(%2)\n\tlw %1, 0(%3)" : "=&r"(wd), "=&r"(ws) : "r"(dst + x), "r"(src + x) : "memory");
                uint32_t lo = ((wd & mask) * wd_u + (ws & mask) * ws_u + bias) >> sh;
                uint32_t hi = (((wd >> 8) & mask) * wd_u + ((ws >> 8) & mask) * ws_u + bias) >> sh;
                uint32_t out = (lo & mask) | ((hi & mask) << 8);
                __asm__ volatile("sw %0, 0(%1)" :: "r"(out), "r"(dst + x) : "memory");
            }
        }
        return;
    }
    for (int y = 0; y < height; ++y, dst += stride, src += stride) {
        for (int x = 0; x < width; x += 4) {
            uint32_t wd, ws;
            __asm__ volatile("lw %0, 0(%2)\n\tlw %1, 0(%3)" : "=&r"(wd), "=&r"(ws) : "r"(dst + x), "r"(src + x) : "memory");
            uint32_t out = (uint32_t)meq_clip_u8(((int)(ws & 0xffu) * weights + (int)(wd & 0xffu) * weightd + off) >> sh) |
                           ((uint32_t)meq_clip_u8(((int)((ws >> 8) & 0xffu) * weights + (int)((wd >> 8) & 0xffu) * weightd + off) >> sh) << 8) |
                           ((uint32_t)meq_clip_u8(((int)((ws >> 16) & 0xffu) * weights + (int)((wd >> 16) & 0xffu) * weightd + off) >> sh) << 16) |
                           ((uint32_t)meq_clip_u8(((int)(ws >> 24) * weights + (int)(wd >> 24) * weightd + off) >> sh) << 24);
            __asm__ volatile("sw %0, 0(%1)" :: "r"(out), "r"(dst + x) : "memory");
        }
    }
}

static void mefp_weight16(uint8_t *b, ptrdiff_t s, int h, int l, int w, int o) { mefp_weight_w(b, s, h, l, w, o, 16); }
static void mefp_weight8(uint8_t *b, ptrdiff_t s, int h, int l, int w, int o)  { mefp_weight_w(b, s, h, l, w, o, 8); }
static void mefp_weight4(uint8_t *b, ptrdiff_t s, int h, int l, int w, int o)  { mefp_weight_w(b, s, h, l, w, o, 4); }
static void mefp_biweight16(uint8_t *d, uint8_t *s, ptrdiff_t st, int h, int l, int wd, int ws, int o) { mefp_biweight_w(d, s, st, h, l, wd, ws, o, 16); }
static void mefp_biweight8(uint8_t *d, uint8_t *s, ptrdiff_t st, int h, int l, int wd, int ws, int o)  { mefp_biweight_w(d, s, st, h, l, wd, ws, o, 8); }
static void mefp_biweight4(uint8_t *d, uint8_t *s, ptrdiff_t st, int h, int l, int wd, int ws, int o)  { mefp_biweight_w(d, s, st, h, l, wd, ws, o, 4); }


/* Motion compensation and whole-frame reconstruction */

static void me_mc_dir_part(const MefpDsp *dsp, const MefpFrameSlot *s,
                           const MefpSliceInfo *sl, int list, int refn,
                           int mvx, int mvy,
                           int square, int height, int delta,
                           uint8_t *dest_y, uint8_t *dest_cb, uint8_t *dest_cr,
                           int x_off_full, int y_off_full,
                           int qidx, int cidx, int is_avg,
                           uint8_t *emu_buf)
{
    const int linesize   = s->linesize;
    const int uvlinesize = s->uvlinesize;
    const int pic_width  = s->mb_width * 16;
    const int pic_height = s->mb_height * 16;

    const int mx      = mvx + x_off_full * 8;
    const int my      = mvy + y_off_full * 8;
    const int luma_xy = (mx & 3) + ((my & 3) << 2);
    const int full_mx = mx >> 2;
    const int full_my = my >> 2;

    const uint8_t *ref_y  = (const uint8_t *)((uintptr_t)sl->ref_data[list][refn][0] | 0x80000000u);
    const uint8_t *ref_cb = (const uint8_t *)((uintptr_t)sl->ref_data[list][refn][1] | 0x80000000u);
    const uint8_t *ref_cr = (const uint8_t *)((uintptr_t)sl->ref_data[list][refn][2] | 0x80000000u);

    const uint8_t *src_y = ref_y + full_mx + full_my * linesize;
    int bw = 16 >> qidx;
    if (!square && (delta == 8 || delta == 4)) bw <<= 1;
    const int use_bilin = 0;
    const int pad_l = use_bilin ? 0 : ((mx & 3) ? 2 : 0);
    const int pad_r = use_bilin ? ((mx & 3) ? 1 : 0) : ((mx & 3) ? 3 : 0);
    const int pad_t = use_bilin ? 0 : ((my & 3) ? 2 : 0);
    const int pad_b = use_bilin ? ((my & 3) ? 1 : 0) : ((my & 3) ? 3 : 0);

    if (full_mx - pad_l < 0 ||
        full_my - pad_t < 0 ||
        full_mx + bw + pad_r > pic_width ||
        full_my + height + pad_b > pic_height) {
        int ew = bw + pad_l + pad_r;
        int eh = height + pad_t + pad_b;
        mefp_emulated_edge_mc(emu_buf, src_y - pad_l - pad_t * linesize,
                              linesize, linesize,
                              ew, eh, full_mx - pad_l, full_my - pad_t,
                              pic_width, pic_height);
        src_y = emu_buf + pad_l + pad_t * linesize;
    }

    if (dest_y) {
        if (use_bilin) {
            mefp_luma_bilin(dest_y, src_y, linesize, bw, height, (unsigned)(mx & 3), (unsigned)(my & 3), is_avg);
        } else {
            qpel_mc_func qfn = is_avg
                ? dsp->qpel.avg_h264_qpel_pixels_tab[qidx][luma_xy]
                : dsp->qpel.put_h264_qpel_pixels_tab[qidx][luma_xy];
            qfn = (qpel_mc_func)((uintptr_t)qfn | 0x80000000u);
            qfn(dest_y, src_y, linesize);
            if (!square)
                qfn(dest_y + delta, src_y + delta, linesize);
        }
    }

    const int cmx = mx >> 3;
    const int cmy = my >> 3;
    const int cfx = mx & 7;
    const int cfy = my & 7;
    const uint8_t *src_cb = ref_cb + cmx + cmy * uvlinesize;
    const uint8_t *src_cr = ref_cr + cmx + cmy * uvlinesize;

    h264_chroma_mc_func cfn = is_avg
        ? dsp->chroma.avg_h264_chroma_pixels_tab[cidx]
        : dsp->chroma.put_h264_chroma_pixels_tab[cidx];
    cfn = (h264_chroma_mc_func)((uintptr_t)cfn | 0x80000000u);

    const int cw = bw >> 1;
    const int ch = height >> 1;
    const int cx_extra = cfx ? 1 : 0;
    const int cy_extra = cfy ? 1 : 0;
    const int emu_c =
        cmx < 0 || cmy < 0 ||
        cmx + cw + cx_extra > (pic_width >> 1) ||
        cmy + ch + cy_extra > (pic_height >> 1);
    if (emu_c) {
        mefp_emulated_edge_mc(emu_buf, src_cb, uvlinesize, uvlinesize,
                              cw + cx_extra, ch + cy_extra, cmx, cmy,
                              pic_width >> 1, pic_height >> 1);
        src_cb = emu_buf;
    }
    cfn(dest_cb, src_cb, uvlinesize, ch, cfx, cfy);

    if (emu_c) {
        mefp_emulated_edge_mc(emu_buf, src_cr, uvlinesize, uvlinesize,
                              cw + cx_extra, ch + cy_extra, cmx, cmy,
                              pic_width >> 1, pic_height >> 1);
        src_cr = emu_buf;
    }
    cfn(dest_cr, src_cr, uvlinesize, ch, cfx, cfy);
}

static void me_exec_mc_part(const MefpDsp *dsp, const MefpFrameSlot *s,
                            const MefpSliceInfo *sl, const MefpMbCmd *mb,
                            const MefpMcPart *pt,
                            uint8_t *mb_y_dst, uint8_t *mb_cb_dst, uint8_t *mb_cr_dst,
                            uint8_t *emu_buf, uint8_t *bipred_buf)
{
    static const uint8_t shape_square[7] = { 1, 0, 0, 1, 0, 0, 1 };
    static const uint8_t shape_height[7] = { 16, 8, 16, 8, 4, 8, 4 };
    static const uint8_t shape_qidx[7]   = { 0, 1, 1, 1, 2, 2, 2 };
    static const uint8_t shape_cidx[7]   = { 0, 0, 1, 1, 1, 2, 2 };
    static const uint8_t shape_widx[7]   = { 0, 0, 1, 1, 1, 2, 2 };

    const int sh     = pt->shape;
    const int square = shape_square[sh];
    const int height = shape_height[sh];
    const int qidx   = shape_qidx[sh];
    const int cidx   = shape_cidx[sh];
    const int widx   = shape_widx[sh];

    const int linesize   = s->linesize;
    const int uvlinesize = s->uvlinesize;
    int delta = 0;
    if (sh == MEFP_PART_16x8)      delta = 8;
    else if (sh == MEFP_PART_8x16) delta = 8 * linesize;
    else if (sh == MEFP_PART_8x4)  delta = 4;
    else if (sh == MEFP_PART_4x8)  delta = 4 * linesize;

    uint8_t *dest_y  = mb_y_dst ? (mb_y_dst  + 2 * pt->x_off + 2 * pt->y_off * linesize) : NULL;
    uint8_t *dest_cb = mb_cb_dst + pt->x_off     + pt->y_off     * uvlinesize;
    uint8_t *dest_cr = mb_cr_dst + pt->x_off     + pt->y_off     * uvlinesize;
    const int x_full = pt->x_off + 8 * mb->mb_x;
    const int y_full = pt->y_off + 8 * mb->mb_y;
    const int list0  = pt->dir_mask & 1;
    const int list1  = (pt->dir_mask >> 1) & 1;

    const int weighted =
        (sl->use_weight == 1) ||
        (sl->use_weight == 2 && list0 && list1 &&
         sl->implicit_weight[pt->ref0][pt->ref1][mb->mb_y & 1] != 32);

    if (!weighted) {
        int avg = 0;
        if (list0) {
            me_mc_dir_part(dsp, s, sl, 0, pt->ref0, pt->mv[0][0], pt->mv[0][1],
                           square, height, delta, dest_y, dest_cb, dest_cr,
                           x_full, y_full, qidx, cidx, 0, emu_buf);
            avg = 1;
        }
        if (list1) {
            me_mc_dir_part(dsp, s, sl, 1, pt->ref1, pt->mv[1][0], pt->mv[1][1],
                           square, height, delta, dest_y, dest_cb, dest_cr,
                           x_full, y_full, qidx, cidx, avg, emu_buf);
        }
        return;
    }

    const int ch = height >> 1;
    if (list0 && list1) {
        uint8_t *tmp_cb = bipred_buf;
        uint8_t *tmp_cr = bipred_buf + 16;
        uint8_t *tmp_y  = bipred_buf + 16 * uvlinesize;

        me_mc_dir_part(dsp, s, sl, 0, pt->ref0, pt->mv[0][0], pt->mv[0][1],
                       square, height, delta, dest_y, dest_cb, dest_cr,
                       x_full, y_full, qidx, cidx, 0, emu_buf);
        me_mc_dir_part(dsp, s, sl, 1, pt->ref1, pt->mv[1][0], pt->mv[1][1],
                       square, height, delta, dest_y ? tmp_y : NULL, tmp_cb, tmp_cr,
                       x_full, y_full, qidx, cidx, 0, emu_buf);

        h264_biweight_func lw_avg = (h264_biweight_func)((uintptr_t)dsp->h264dsp.biweight_h264_pixels_tab[widx] | 0x80000000u);
        h264_biweight_func cw_avg = (h264_biweight_func)((uintptr_t)dsp->h264dsp.biweight_h264_pixels_tab[widx + 1] | 0x80000000u);

        if (sl->use_weight == 2) {
            int w0 = sl->implicit_weight[pt->ref0][pt->ref1][mb->mb_y & 1];
            int w1 = 64 - w0;
            if (dest_y) lw_avg(dest_y, tmp_y, linesize, height, 5, w0, w1, 0);
            cw_avg(dest_cb, tmp_cb, uvlinesize, ch, 5, w0, w1, 0);
            cw_avg(dest_cr, tmp_cr, uvlinesize, ch, 5, w0, w1, 0);
        } else {
            int r0 = pt->ref0, r1 = pt->ref1;
            if (dest_y) lw_avg(dest_y, tmp_y, linesize, height,
                   sl->luma_log2_denom,
                   sl->luma_weight[r0][0][0], sl->luma_weight[r1][1][0],
                   sl->luma_weight[r0][0][1] + sl->luma_weight[r1][1][1]);
            cw_avg(dest_cb, tmp_cb, uvlinesize, ch,
                   sl->chroma_log2_denom,
                   sl->chroma_weight[r0][0][0][0], sl->chroma_weight[r1][1][0][0],
                   sl->chroma_weight[r0][0][0][1] + sl->chroma_weight[r1][1][0][1]);
            cw_avg(dest_cr, tmp_cr, uvlinesize, ch,
                   sl->chroma_log2_denom,
                   sl->chroma_weight[r0][0][1][0], sl->chroma_weight[r1][1][1][0],
                   sl->chroma_weight[r0][0][1][1] + sl->chroma_weight[r1][1][1][1]);
        }
    } else {
        int list = list1 ? 1 : 0;
        int refn = list1 ? pt->ref1 : pt->ref0;
        me_mc_dir_part(dsp, s, sl, list, refn, pt->mv[list][0], pt->mv[list][1],
                       square, height, delta, dest_y, dest_cb, dest_cr,
                       x_full, y_full, qidx, cidx, 0, emu_buf);

        if (dest_y) {
            h264_weight_func lw_op = (h264_weight_func)((uintptr_t)dsp->h264dsp.weight_h264_pixels_tab[widx] | 0x80000000u);
            lw_op(dest_y, linesize, height,
                  sl->luma_log2_denom, sl->luma_weight[refn][list][0], sl->luma_weight[refn][list][1]);
        }
        if (sl->use_weight_chroma) {
            h264_weight_func cw_op = (h264_weight_func)((uintptr_t)dsp->h264dsp.weight_h264_pixels_tab[widx + 1] | 0x80000000u);
            cw_op(dest_cb, uvlinesize, ch,
                  sl->chroma_log2_denom, sl->chroma_weight[refn][list][0][0], sl->chroma_weight[refn][list][0][1]);
            cw_op(dest_cr, uvlinesize, ch,
                  sl->chroma_log2_denom, sl->chroma_weight[refn][list][1][0], sl->chroma_weight[refn][list][1][1]);
        }
    }
}

static void me_apply_chroma_residual(uint8_t *dest_cb, uint8_t *dest_cr,
                                     const int *bo, int uvlinesize,
                                     uint16_t mask, int16_t **cp_inout)
{
    if (!mask) return;
    int16_t *cp = *cp_inout;
    for (int k = 0; k < 4; ++k) {
        unsigned code = (mask >> (2 * k)) & 3u;
        if (code == 1u) {
            mefp_idct4_dc_add(dest_cb + bo[16 + k], cp[0], uvlinesize);
            cp += 2;
        } else if (code == 2u) {
            mefp_idct4_add(dest_cb + bo[16 + k], cp, uvlinesize);
            cp += 16;
        }
    }
    for (int k = 0; k < 4; ++k) {
        unsigned code = (mask >> (8 + 2 * k)) & 3u;
        if (code == 1u) {
            mefp_idct4_dc_add(dest_cr + bo[32 + k], cp[0], uvlinesize);
            cp += 2;
        } else if (code == 2u) {
            mefp_idct4_add(dest_cr + bo[32 + k], cp, uvlinesize);
            cp += 16;
        }
    }
    *cp_inout = cp;
}

static const int kTmpBlockOffset[36] = {
    /* Luma 4x4 (stride 16) in H.264 scan8 order */
      0,   4,  64,  68,   8,  12,  72,  76,
    128, 132, 192, 196, 136, 140, 200, 204,
    /* Cb 4x4 (stride 8) */
      0,   4,  32,  36,   0,   0,   0,   0,
      0,   0,   0,   0,   0,   0,   0,   0,
    /* Cr 4x4 (stride 8) */
      0,   4,  32,  36,
};

static inline void me_stream_store_16x16(uint8_t *dst_uc, int linesize, const uint8_t *src)
{
    const uint32_t *s32 = (const uint32_t *)src;
    for (int r = 0; r < 16; ++r, dst_uc += linesize, s32 += 4) {
        uint32_t *d32 = (uint32_t *)dst_uc;
        d32[0] = s32[0];
        d32[1] = s32[1];
        d32[2] = s32[2];
        d32[3] = s32[3];
    }
}

static inline void me_stream_store_8x8(uint8_t *dst_uc, int uvlinesize, const uint8_t *src)
{
    const uint32_t *s32 = (const uint32_t *)src;
    for (int r = 0; r < 8; ++r, dst_uc += uvlinesize, s32 += 2) {
        uint32_t *d32 = (uint32_t *)dst_uc;
        d32[0] = s32[0];
        d32[1] = s32[1];
    }
}

static void me_reconstruct_frame(const MefpDsp *dsp, MefpFrameSlot *s, volatile MefpRing *q, MeAvcMcState *avc_mc)
{
    uint8_t *cur_y  = (uint8_t *)((uintptr_t)s->cur_data[0] | 0x80000000u);
    uint8_t *cur_cb = (uint8_t *)((uintptr_t)s->cur_data[1] | 0x80000000u);
    uint8_t *cur_cr = (uint8_t *)((uintptr_t)s->cur_data[2] | 0x80000000u);
    const int linesize   = s->linesize;
    const int uvlinesize = s->uvlinesize;
    const int *bo = s->block_offset;

    uint8_t *emu_buf    = (avc_mc && avc_mc->active && avc_mc->has_4mb)
        ? (uint8_t *)MEFP_EDRAM4_EMU_BUF : q->emu_buf;
    uint8_t *bipred_buf = (avc_mc && avc_mc->active && avc_mc->has_4mb)
        ? (uint8_t *)MEFP_EDRAM4_BIPRED_BUF : q->bipred_buf;
    const MefpMcPart *mc_parts = (const MefpMcPart *)((uintptr_t)s->mc_parts | 0x80000000u);
    int16_t *coeff_base        = (int16_t *)((uintptr_t)s->coeff_pool | 0x80000000u);

    const int hw_mc_ran = (avc_mc && avc_mc->active)
        ? me_avc_mc_frame(avc_mc, s, q->sc_fallback_seq)
        : 0;
    const int write_through =
        (avc_mc && avc_mc->active && avc_mc->last_out_slot >= 0 &&
         !s->is_nonref && s->mb_count == (unsigned)(s->mb_width * s->mb_height));

    /* Pass 1 (VME2): Reconstruct all HW-MC Inter MBs in batches directly from
     * AVC eDRAM -> VME -> DDR (and reference eDRAM write-through). Inter MBs
     * never depend on same-frame Intra MBs, so running them first guarantees
     * every Pass 2 Intra MB observes final reconstructed neighbors. */
    unsigned vme_inter_cnt = 0;
#if PSP_VME_INTER_RECON
    uint32_t vme_done_bits[(MEFP_MAX_MBS + 31) / 32];
    int vme_ran = 0;
    if (hw_mc_ran && me_vme_recon_is_active()) {
        if (me_vme_recon_inter_frame(avc_mc, s, write_through,
                                     vme_done_bits, &vme_inter_cnt) > 0u) {
            vme_ran = 1;
        }
    }
#endif

    /* Compute per-row uncached-streaming bitmask from me_avc_mc_frame's
     * row_cached_mask (zero extra pass over s->mbs). A row is safe to stream
     * via uncached 0xA0000000 32-bit `sw` iff no MB in the row uses cached
     * cur_y/cb/cr access, no Intra/cached MB in row mb_y+1 reads its bottom
     * edge or shares a 64B cache line, and either planes are 64B-aligned or
     * row mb_y-1 is also uncached. */
    const int mb_h = s->mb_height;
    const int can_uncached =
        hw_mc_ran && avc_mc->has_chroma &&
        mb_h > 0 && mb_h <= 64 &&
        linesize >= 64 && uvlinesize >= 64 &&
        (((uintptr_t)cur_y | (uintptr_t)cur_cb | (uintptr_t)cur_cr |
          (uintptr_t)linesize | (uintptr_t)uvlinesize) & 3u) == 0u;
    const int aligned64 = can_uncached &&
        (((uintptr_t)cur_y | (uintptr_t)cur_cb | (uintptr_t)cur_cr) & 63u) == 0u &&
        (uvlinesize & 7) == 0;
    uint64_t uc_row_mask = 0;
    if (can_uncached) {
        const uint64_t cm = avc_mc->row_cached_mask;
        uint64_t blocked = cm | (cm >> 1);
        if (!aligned64)
            blocked |= (cm << 1);
        uc_row_mask = ~blocked;
    }

    uint8_t tmp_y[256] __attribute__((aligned(64)));
    uint8_t tmp_cb[64] __attribute__((aligned(64)));
    uint8_t tmp_cr[64] __attribute__((aligned(64)));

    unsigned intra_cnt = 0, inter_cnt = 0;

    for (unsigned idx = 0; idx < s->mb_count; ++idx) {
#if PSP_VME_INTER_RECON
        if (vme_ran && ((vme_done_bits[idx >> 5] >> (idx & 31u)) & 1u)) {
            ++inter_cnt;
            continue;
        }
#endif
        const MefpMbCmd *mb = &s->mbs[idx];
        uint8_t *dest_y  = cur_y  + (mb->mb_y * 16) * linesize   + mb->mb_x * 16;
        uint8_t *dest_cb = cur_cb + (mb->mb_y * 8)  * uvlinesize + mb->mb_x * 8;
        uint8_t *dest_cr = cur_cr + (mb->mb_y * 8)  * uvlinesize + mb->mb_x * 8;
        int16_t *cp = coeff_base + mb->coeff_start;
        int mb_hw_y = 0, mb_hw_c = 0;

        if (mb->kind == MEFP_MB_INTER) {
            ++inter_cnt;
            const int mb_y = mb->mb_y;
            if ((uc_row_mask >> mb_y) & 1u) {
                uint8_t *dest_y_uc  = (uint8_t *)((uintptr_t)dest_y  | 0xA0000000u);
                uint8_t *dest_cb_uc = (uint8_t *)((uintptr_t)dest_cb | 0xA0000000u);
                uint8_t *dest_cr_uc = (uint8_t *)((uintptr_t)dest_cr | 0xA0000000u);
                const int has_luma_res   = (mb->luma_res_mask != 0u);
                const int has_chroma_res = (mb->chroma_res_mask != 0u);

                me_avc_mc_readback_mb(avc_mc, mb->mb_x, mb_y,
                                      has_luma_res ? tmp_y : dest_y_uc,
                                      has_chroma_res ? tmp_cb : dest_cb_uc,
                                      has_chroma_res ? tmp_cr : dest_cr_uc,
                                      has_luma_res ? 16 : linesize,
                                      has_chroma_res ? 8 : uvlinesize);
                if (has_luma_res) {
                    if (mb->flags & MEFP_FLAG_DCT8) {
                        for (int k = 0; k < 4; ++k) {
                            unsigned code = (mb->luma_res_mask >> (2 * k)) & 3u;
                            if (code == 1u) {
                                mefp_idct8_dc_add(tmp_y + kTmpBlockOffset[k * 4], cp[0], 16);
                                cp += 2;
                            } else if (code == 2u) {
                                mefp_idct8_add(tmp_y + kTmpBlockOffset[k * 4], cp, 16);
                                cp += 64;
                            }
                        }
                    } else {
                        for (int i = 0; i < 16; ++i) {
                            unsigned code = (mb->luma_res_mask >> (2 * i)) & 3u;
                            if (code == 1u) {
                                mefp_idct4_dc_add(tmp_y + kTmpBlockOffset[i], cp[0], 16);
                                cp += 2;
                            } else if (code == 2u) {
                                mefp_idct4_add(tmp_y + kTmpBlockOffset[i], cp, 16);
                                cp += 16;
                            }
                        }
                    }
                    me_stream_store_16x16(dest_y_uc, linesize, tmp_y);
                }
                if (has_chroma_res) {
                    me_apply_chroma_residual(tmp_cb, tmp_cr, kTmpBlockOffset, 8,
                                             mb->chroma_res_mask, &cp);
                    me_stream_store_8x8(dest_cb_uc, uvlinesize, tmp_cb);
                    me_stream_store_8x8(dest_cr_uc, uvlinesize, tmp_cr);
                }
                if (write_through && (has_luma_res || has_chroma_res)) {
                    me_avc_mc_store_mb(avc_mc, mb->mb_x, mb_y,
                                       tmp_y, tmp_cb, tmp_cr,
                                       16, 8, has_luma_res, has_chroma_res);
                }
                continue;
            }

            mb_hw_y = hw_mc_ran && me_avc_mc_mb_done(avc_mc, idx);
            mb_hw_c = mb_hw_y && avc_mc->has_chroma;
            if (mb_hw_y) {
                me_avc_mc_readback_mb(avc_mc, mb->mb_x, mb->mb_y,
                                      dest_y, dest_cb, dest_cr, linesize, uvlinesize);
            }
            if (!mb_hw_c) {
                const MefpSliceInfo *sl = &s->slices[(mb->flags >> 1) & 7u];
                for (unsigned p = 0; p < mb->mc_count; ++p) {
                    me_exec_mc_part(dsp, s, sl, mb, &mc_parts[mb->mc_start + p],
                                    mb_hw_y ? NULL : dest_y, dest_cb, dest_cr, emu_buf, bipred_buf);
                }
            }
            if (mb->luma_res_mask) {
                if (mb->flags & MEFP_FLAG_DCT8) {
                    for (int k = 0; k < 4; ++k) {
                        unsigned code = (mb->luma_res_mask >> (2 * k)) & 3u;
                        if (code == 1u) {
                            mefp_idct8_dc_add(dest_y + bo[k * 4], cp[0], linesize);
                            cp += 2;
                        } else if (code == 2u) {
                            mefp_idct8_add(dest_y + bo[k * 4], cp, linesize);
                            cp += 64;
                        }
                    }
                } else {
                    for (int i = 0; i < 16; ++i) {
                        unsigned code = (mb->luma_res_mask >> (2 * i)) & 3u;
                        if (code == 1u) {
                            mefp_idct4_dc_add(dest_y + bo[i], cp[0], linesize);
                            cp += 2;
                        } else if (code == 2u) {
                            mefp_idct4_add(dest_y + bo[i], cp, linesize);
                            cp += 16;
                        }
                    }
                }
            }
            me_apply_chroma_residual(dest_cb, dest_cr, bo, uvlinesize, mb->chroma_res_mask, &cp);
        } else if (mb->kind == MEFP_MB_INTRA16) {
            ++intra_cnt;
            void (*p8)(uint8_t *, ptrdiff_t) = (void (*)(uint8_t *, ptrdiff_t))((uintptr_t)dsp->hpc.pred8x8[mb->chroma_pred_mode] | 0x80000000u);
            void (*p16)(uint8_t *, ptrdiff_t) = (void (*)(uint8_t *, ptrdiff_t))((uintptr_t)dsp->hpc.pred16x16[mb->intra16_pred_mode] | 0x80000000u);
            p8(dest_cb, uvlinesize);
            p8(dest_cr, uvlinesize);
            p16(dest_y, linesize);
            if (mb->luma_res_mask) {
                for (int i = 0; i < 16; ++i) {
                    unsigned code = (mb->luma_res_mask >> (2 * i)) & 3u;
                    if (code == 1u) {
                        mefp_idct4_dc_add(dest_y + bo[i], cp[0], linesize);
                        cp += 2;
                    } else if (code == 2u) {
                        mefp_idct4_add(dest_y + bo[i], cp, linesize);
                        cp += 16;
                    }
                }
            }
            me_apply_chroma_residual(dest_cb, dest_cr, bo, uvlinesize, mb->chroma_res_mask, &cp);
        } else if (mb->kind == MEFP_MB_INTRA8) {
            ++intra_cnt;
            void (*p8)(uint8_t *, ptrdiff_t) = (void (*)(uint8_t *, ptrdiff_t))((uintptr_t)dsp->hpc.pred8x8[mb->chroma_pred_mode] | 0x80000000u);
            p8(dest_cb, uvlinesize);
            p8(dest_cr, uvlinesize);
            const uint8_t *modes = s->intra4_modes + mb->intra4_start;
            for (int k = 0; k < 4; ++k) {
                int i = k * 4;
                uint8_t *ptr = dest_y + bo[i];
                int dir = modes[k];
                void (*p8l)(uint8_t *, int, int, ptrdiff_t) =
                    (void (*)(uint8_t *, int, int, ptrdiff_t))((uintptr_t)dsp->hpc.pred8x8l[dir] | 0x80000000u);
                p8l(ptr, (mb->tl_avail << i) & 0x8000, (mb->tr_avail << i) & 0x4000, linesize);
                unsigned code = (mb->luma_res_mask >> (2 * k)) & 3u;
                if (code == 1u) {
                    mefp_idct8_dc_add(ptr, cp[0], linesize);
                    cp += 2;
                } else if (code == 2u) {
                    mefp_idct8_add(ptr, cp, linesize);
                    cp += 64;
                }
            }
            me_apply_chroma_residual(dest_cb, dest_cr, bo, uvlinesize, mb->chroma_res_mask, &cp);
        } else if (mb->kind == MEFP_MB_INTRA4) {
            ++intra_cnt;
            void (*p8)(uint8_t *, ptrdiff_t) = (void (*)(uint8_t *, ptrdiff_t))((uintptr_t)dsp->hpc.pred8x8[mb->chroma_pred_mode] | 0x80000000u);
            p8(dest_cb, uvlinesize);
            p8(dest_cr, uvlinesize);
            const uint8_t *modes = s->intra4_modes + mb->intra4_start;
            for (int i = 0; i < 16; ++i) {
                uint8_t *ptr = dest_y + bo[i];
                int dir = modes[i];
                uint8_t *topright = NULL;
                uint32_t tr_buf;
                if (dir == DIAG_DOWN_LEFT_PRED || dir == VERT_LEFT_PRED) {
                    if (!((mb->tr_avail << i) & 0x8000)) {
                        tr_buf = ptr[3 - linesize] * 0x01010101u;
                        topright = (uint8_t *)&tr_buf;
                    } else {
                        topright = ptr + 4 - linesize;
                    }
                }
                void (*p4)(uint8_t *, const uint8_t *, ptrdiff_t) =
                    (void (*)(uint8_t *, const uint8_t *, ptrdiff_t))((uintptr_t)dsp->hpc.pred4x4[dir] | 0x80000000u);
                p4(ptr, topright, linesize);
                unsigned code = (mb->luma_res_mask >> (2 * i)) & 3u;
                if (code == 1u) {
                    mefp_idct4_dc_add(ptr, cp[0], linesize);
                    cp += 2;
                } else if (code == 2u) {
                    mefp_idct4_add(ptr, cp, linesize);
                    cp += 16;
                }
            }
            me_apply_chroma_residual(dest_cb, dest_cr, bo, uvlinesize, mb->chroma_res_mask, &cp);
        } else if (mb->kind == MEFP_MB_PCM) {
            ++intra_cnt;
            const uint8_t *pcm = (const uint8_t *)cp;
            for (int r = 0; r < 16; ++r)
                for (int c = 0; c < 16; ++c)
                    dest_y[r * linesize + c] = pcm[r * 16 + c];
            const uint8_t *pcb = pcm + 256;
            const uint8_t *pcr = pcm + 320;
            for (int r = 0; r < 8; ++r)
                for (int c = 0; c < 8; ++c) {
                    dest_cb[r * uvlinesize + c] = pcb[r * 8 + c];
                    dest_cr[r * uvlinesize + c] = pcr[r * 8 + c];
                }
        }

        if (write_through) {
            const int store_y = (mb->kind != MEFP_MB_INTER) || !mb_hw_y || (mb->luma_res_mask != 0u);
            const int store_c = avc_mc->has_chroma &&
                ((mb->kind != MEFP_MB_INTER) || !mb_hw_c || (mb->chroma_res_mask != 0u));
            if (store_y || store_c) {
                me_avc_mc_store_mb(avc_mc, mb->mb_x, mb->mb_y,
                                   dest_y, dest_cb, dest_cr,
                                   linesize, uvlinesize, store_y, store_c);
            }
        }
    }

    if (write_through)
        me_avc_mc_commit_ref(avc_mc, s->cur_data[0]);

    q->me_intra_mbs += intra_cnt;
    q->me_inter_mbs += inter_cnt;
    q->me_vme_inter_mbs += vme_inter_cnt;
}


/* Runs on SC before the worker starts: FFmpeg's C intra/weight functions plus
 * the integer qpel/chroma kernels above, so ME never executes VFPU code. */
void mefp_dsp_init(MefpDsp *dsp)
{
    __real_ff_h264qpel_init(&dsp->qpel, 8);
    dsp->qpel.put_h264_qpel_pixels_tab[0][0] = mefp_put16;
    dsp->qpel.avg_h264_qpel_pixels_tab[0][0] = mefp_avg16;
    dsp->qpel.put_h264_qpel_pixels_tab[1][0] = mefp_put8;
    dsp->qpel.avg_h264_qpel_pixels_tab[1][0] = mefp_avg8;
    meq_install_qpel(&dsp->qpel);
    __real_ff_h264chroma_init(&dsp->chroma, 8);
    dsp->chroma.put_h264_chroma_pixels_tab[0] = mefp_chroma_put8;
    dsp->chroma.put_h264_chroma_pixels_tab[1] = mefp_chroma_put4;
    dsp->chroma.avg_h264_chroma_pixels_tab[0] = mefp_chroma_avg8;
    dsp->chroma.avg_h264_chroma_pixels_tab[1] = mefp_chroma_avg4;
    ff_h264_pred_init(&dsp->hpc, AV_CODEC_ID_H264, 8, 1);
    ff_h264dsp_init(&dsp->h264dsp, 8, 1);
    dsp->h264dsp.weight_h264_pixels_tab[0]   = mefp_weight16;
    dsp->h264dsp.weight_h264_pixels_tab[1]   = mefp_weight8;
    dsp->h264dsp.weight_h264_pixels_tab[2]   = mefp_weight4;
    dsp->h264dsp.biweight_h264_pixels_tab[0] = mefp_biweight16;
    dsp->h264dsp.biweight_h264_pixels_tab[1] = mefp_biweight8;
    dsp->h264dsp.biweight_h264_pixels_tab[2] = mefp_biweight4;
}

static MeAvcMcState g_avc_mc __attribute__((aligned(64)));

/* Persistent ME worker. One MeJob starts it; it then consumes the command
 * ring until SC sets `stop` and every requested command has completed. */
int __attribute__((noinline)) mefp_me_worker(int index, void *param)
{
    (void)index;
    MeJob *j = (MeJob *)((uintptr_t)param | 0xA0000000u);
    /* Operation 0 is Custom Core's meLabInit probe job: return immediately. */
    if (j->operation == 0) {
        j->value = 0x4d450001u;
        j->done = 1;
        __asm__ volatile("sync" ::: "memory");
        return 0;
    }

    volatile MefpRing *q = (volatile MefpRing *)((uintptr_t)j->output | 0xA0000000u);
    const MefpDsp *dsp = (const MefpDsp *)((uintptr_t)&mefp_dsp | 0x80000000u);
    MeAvcMcState *avc_mc = (MeAvcMcState *)((uintptr_t)&g_avc_mc | 0x80000000u);
    const int use_hw_mc = (q->emu_buf == (uint8_t *)MEFP_EDRAM_EMU_BUF) && q->avc_hw_enable;

    meCoreDcacheWritebackInvalidateAll();
    if (use_hw_mc) {
        me_avc_mc_init(avc_mc, (int)q->avc_legacy_dpb);
#if PSP_VME_INTER_RECON
        (void)me_vme_recon_init();
#endif
    }

    unsigned done = 0;
    q->ready = 1;
    __asm__ volatile("sync" ::: "memory");

    while (!q->stop || done != q->requested) {
        if (q->poll_clock_rpc) me_hw_poll_sony_rpc();
        if (done == q->requested) {
            __asm__ volatile(
                "nop; nop; nop; nop; nop; nop; nop; nop;"
                "nop; nop; nop; nop; nop; nop; nop; nop;"
                "nop; nop; nop; nop; nop; nop; nop; nop;"
                "nop; nop; nop; nop; nop; nop; nop; nop;");
            continue;
        }
        /* Read cmd uncached; D-cache was already written back & invalidated at
         * startup and after the previous MEFP_OP_RECON, so no stale lines exist. */
        volatile MefpCmd *ucmd = &q->cmds[done & (MEFP_RING_DEPTH - 1)];
        unsigned op = ucmd->op;
        MefpFrameSlot *slot_ptr = ucmd->slot;
        if (op == MEFP_OP_RECON) {
            q->me_max_frame_ticks = 1001u;
            MefpFrameSlot *slot = (MefpFrameSlot *)((uintptr_t)slot_ptr | 0x80000000u);
            me_reconstruct_frame(dsp, slot, q, use_hw_mc ? avc_mc : NULL);
            /* Publish the reconstructed planes before `completed` advances:
             * the GE presenter and SC may read them right after. */
            meCoreDcacheWritebackInvalidateAll();
            q->me_max_frame_ticks = 1002u;
        }
        __asm__ volatile("sync" ::: "memory");
        q->completed = ++done;
    }

    if (use_hw_mc) {
#if PSP_VME_INTER_RECON
        me_vme_recon_shutdown();
#endif
        me_avc_mc_shutdown(avc_mc);
    }
    meCoreDcacheWritebackInvalidateAll();
    q->exited = 1;
    j->value = 0x4d450001u;
    j->done = 1;
    __asm__ volatile("sync" ::: "memory");
    return 0;
}
