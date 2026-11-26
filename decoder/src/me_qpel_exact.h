/* Bit-exact 8-bit H.264 6-tap Luma Qpel MC kernels tuned for PSP Allegrex ME.
 *
 * Design:
 * - 100% ISO/IEC 14496-10 & FFmpeg bit-identical across all 15 sub-pel phases,
 *   block sizes 16/8/4, and put/avg variants.
 * - Zero VFPU instructions (safe on ME).
 * - Compact I-cache footprint (~6 KiB total vs 128 KiB unrolled) so all hot
 *   ME kernels stay resident in ME's 16 KiB I-cache.
 * - Zero register spilling in 2D HV passes (row-by-row V over eDRAM tmp[]).
 * - Aligned 32-bit lw/sw stores for dst (H.264 16/8/4 luma destinations are
 *   always 4-byte aligned), sliding ulw for horizontal 6-tap, hardware min/max.
 */
#ifndef PSP_ME_QPEL_EXACT_H
#define PSP_ME_QPEL_EXACT_H

#include <stdint.h>
#include <stddef.h>

static inline int meq_clip_u8(int x)
{
#ifdef __PSP__
    int r;
    __asm__("max %0, %1, $zero\n\tmin %0, %0, %2" : "=&r"(r) : "r"(x), "r"(255));
    return r;
#else
    return x < 0 ? 0 : (x > 255 ? 255 : x);
#endif
}

static inline uint32_t meq_ulw(const uint8_t *p)
{
#ifdef __PSP__
    uint32_t v;
    __asm__ volatile("ulw %0, 0(%1)" : "=r"(v) : "r"(p) : "memory");
    return v;
#else
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
#endif
}

static inline uint32_t meq_avg4(uint32_t a, uint32_t b)
{
    return (a | b) - (((a ^ b) & 0xfefefefeu) >> 1);
}

/* dst is always 4-byte aligned for H.264 16/8/4 luma partitions and bipred_buf. */
static inline void meq_store4(uint8_t *dst, uint32_t val, int is_avg)
{
#ifdef __PSP__
    if (is_avg) {
        uint32_t old;
        __asm__ volatile("lw %0, 0(%1)" : "=r"(old) : "r"(dst) : "memory");
        val = meq_avg4(old, val);
    }
    __asm__ volatile("sw %0, 0(%1)" :: "r"(val), "r"(dst) : "memory");
#else
    if (is_avg) {
        uint32_t old = meq_ulw(dst);
        val = meq_avg4(old, val);
    }
    dst[0] = (uint8_t)(val);
    dst[1] = (uint8_t)(val >> 8);
    dst[2] = (uint8_t)(val >> 16);
    dst[3] = (uint8_t)(val >> 24);
#endif
}

static inline uint32_t meq_pack4_biased(uint32_t lo, uint32_t hi)
{
    int p0 = (int)((lo & 0xffffu) >> 5) - 128;
    int p1 = (int)((hi & 0xffffu) >> 5) - 128;
    int p2 = (int)(lo >> 21) - 128;
    int p3 = (int)(hi >> 21) - 128;
    return (uint32_t)meq_clip_u8(p0) |
           ((uint32_t)meq_clip_u8(p1) << 8) |
           ((uint32_t)meq_clip_u8(p2) << 16) |
           ((uint32_t)meq_clip_u8(p3) << 24);
}

static inline uint32_t meq_v6_4px(uint32_t r0l, uint32_t r0h,
                                  uint32_t r1l, uint32_t r1h,
                                  uint32_t r2l, uint32_t r2h,
                                  uint32_t r3l, uint32_t r3h,
                                  uint32_t r4l, uint32_t r4h,
                                  uint32_t r5l, uint32_t r5h)
{
    uint32_t lo = (r2l + r3l) * 20u + (r0l + r5l) + 0x10101010u - (r1l + r4l) * 5u;
    uint32_t hi = (r2h + r3h) * 20u + (r0h + r5h) + 0x10101010u - (r1h + r4h) * 5u;
    return meq_pack4_biased(lo, hi);
}

static inline uint32_t meq_h6_from_words(uint32_t w0, uint32_t w1, int s6)
{
    int s_2 = (int)(w0 & 0xffu);
    int s_1 = (int)((w0 >> 8) & 0xffu);
    int s0  = (int)((w0 >> 16) & 0xffu);
    int s1  = (int)(w0 >> 24);
    int s2  = (int)(w1 & 0xffu);
    int s3  = (int)((w1 >> 8) & 0xffu);
    int s4  = (int)((w1 >> 16) & 0xffu);
    int s5  = (int)(w1 >> 24);

    int p0 = ((s0 + s1) * 20 - (s_1 + s2) * 5 + (s_2 + s3) + 16) >> 5;
    int p1 = ((s1 + s2) * 20 - (s0  + s3) * 5 + (s_1 + s4) + 16) >> 5;
    int p2 = ((s2 + s3) * 20 - (s1  + s4) * 5 + (s0  + s5) + 16) >> 5;
    int p3 = ((s3 + s4) * 20 - (s2  + s5) * 5 + (s1  + s6) + 16) >> 5;
    return (uint32_t)meq_clip_u8(p0) |
           ((uint32_t)meq_clip_u8(p1) << 8) |
           ((uint32_t)meq_clip_u8(p2) << 16) |
           ((uint32_t)meq_clip_u8(p3) << 24);
}

static inline void meq_h6_raw4_from_words(int16_t *dst, uint32_t w0, uint32_t w1, int s6)
{
    int s_2 = (int)(w0 & 0xffu);
    int s_1 = (int)((w0 >> 8) & 0xffu);
    int s0  = (int)((w0 >> 16) & 0xffu);
    int s1  = (int)(w0 >> 24);
    int s2  = (int)(w1 & 0xffu);
    int s3  = (int)((w1 >> 8) & 0xffu);
    int s4  = (int)((w1 >> 16) & 0xffu);
    int s5  = (int)(w1 >> 24);

    dst[0] = (int16_t)((s0 + s1) * 20 - (s_1 + s2) * 5 + (s_2 + s3));
    dst[1] = (int16_t)((s1 + s2) * 20 - (s0  + s3) * 5 + (s_1 + s4));
    dst[2] = (int16_t)((s2 + s3) * 20 - (s1  + s4) * 5 + (s0  + s5));
    dst[3] = (int16_t)((s3 + s4) * 20 - (s2  + s5) * 5 + (s1  + s6));
}

/* ---------------- Phase 1, 2, 3: Horizontal (mc10, mc20, mc30) ---------------- */
static __attribute__((noinline)) void meq_mc_h(
    uint8_t *dst, const uint8_t *src, ptrdiff_t stride,
    int size, int qmode, int is_avg)
{
    /* qmode: 0 = mc20 (half), 1 = mc10 (avg with src+0), 2 = mc30 (avg with src+1) */
    for (int y = 0; y < size; ++y) {
        uint32_t w0 = meq_ulw(src - 2);
        for (int x = 0; x < size; x += 4) {
            uint32_t w1 = meq_ulw(src + x + 2);
            int s6 = (int)src[x + 6];
            uint32_t h = meq_h6_from_words(w0, w1, s6);
            if (qmode == 1) {
                uint32_t orig = (w0 >> 16) | (w1 << 16);
                h = meq_avg4(h, orig);
            } else if (qmode == 2) {
                uint32_t orig = (w0 >> 24) | (w1 << 8);
                h = meq_avg4(h, orig);
            }
            meq_store4(dst + x, h, is_avg);
            w0 = w1;
        }
        dst += stride;
        src += stride;
    }
}

/* ---------------- Phase 4, 8, 12: Vertical (mc01, mc02, mc03) ---------------- */
static __attribute__((noinline)) void meq_mc_v(
    uint8_t *dst, const uint8_t *src, ptrdiff_t stride,
    int size, int qmode, int is_avg)
{
    const uint32_t mask = 0x00ff00ffu;
    for (int x = 0; x < size; x += 4) {
        const uint8_t *s = src + x - 2 * stride;
        uint8_t *d = dst + x;
        uint32_t p0 = meq_ulw(s); s += stride;
        uint32_t p1 = meq_ulw(s); s += stride;
        uint32_t p2 = meq_ulw(s); s += stride;
        uint32_t p3 = meq_ulw(s); s += stride;
        uint32_t p4 = meq_ulw(s); s += stride;

        uint32_t r0l = p0 & mask, r0h = (p0 >> 8) & mask;
        uint32_t r1l = p1 & mask, r1h = (p1 >> 8) & mask;
        uint32_t r2l = p2 & mask, r2h = (p2 >> 8) & mask;
        uint32_t r3l = p3 & mask, r3h = (p3 >> 8) & mask;
        uint32_t r4l = p4 & mask, r4h = (p4 >> 8) & mask;

        for (int y = 0; y < size; ++y) {
            uint32_t p5 = meq_ulw(s); s += stride;
            uint32_t r5l = p5 & mask, r5h = (p5 >> 8) & mask;
            uint32_t v = meq_v6_4px(r0l, r0h, r1l, r1h, r2l, r2h, r3l, r3h, r4l, r4h, r5l, r5h);
            if (qmode == 1)      v = meq_avg4(v, p2);
            else if (qmode == 2) v = meq_avg4(v, p3);
            meq_store4(d, v, is_avg);
            d += stride;

            p2 = p3; p3 = p4; p4 = p5;
            r0l = r1l; r0h = r1h;
            r1l = r2l; r1h = r2h;
            r2l = r3l; r2h = r3h;
            r3l = r4l; r3h = r4h;
            r4l = r5l; r4h = r5h;
        }
    }
}

/* ---------------- Phase 5, 7, 13, 15: Diagonal H+V (mc11, mc31, mc13, mc33) ---------------- */
static __attribute__((noinline)) void meq_mc_diag(
    uint8_t *dst, const uint8_t *src, ptrdiff_t stride,
    int size, int dx_v, int dy_h, int is_avg)
{
    uint32_t halfH[16 * 4];
    const int words = size >> 2;
    const uint8_t *sh = src + (dy_h ? stride : 0);
    for (int y = 0; y < size; ++y) {
        uint32_t w0 = meq_ulw(sh - 2);
        for (int w = 0; w < words; ++w) {
            int x = w << 2;
            uint32_t w1 = meq_ulw(sh + x + 2);
            halfH[y * words + w] = meq_h6_from_words(w0, w1, (int)sh[x + 6]);
            w0 = w1;
        }
        sh += stride;
    }

    const uint32_t mask = 0x00ff00ffu;
    const uint8_t *sv_base = src + dx_v;
    for (int w = 0; w < words; ++w) {
        int x = w << 2;
        const uint8_t *s = sv_base + x - 2 * stride;
        uint8_t *d = dst + x;
        uint32_t p0 = meq_ulw(s); s += stride;
        uint32_t p1 = meq_ulw(s); s += stride;
        uint32_t p2 = meq_ulw(s); s += stride;
        uint32_t p3 = meq_ulw(s); s += stride;
        uint32_t p4 = meq_ulw(s); s += stride;

        uint32_t r0l = p0 & mask, r0h = (p0 >> 8) & mask;
        uint32_t r1l = p1 & mask, r1h = (p1 >> 8) & mask;
        uint32_t r2l = p2 & mask, r2h = (p2 >> 8) & mask;
        uint32_t r3l = p3 & mask, r3h = (p3 >> 8) & mask;
        uint32_t r4l = p4 & mask, r4h = (p4 >> 8) & mask;

        for (int y = 0; y < size; ++y) {
            uint32_t p5 = meq_ulw(s); s += stride;
            uint32_t r5l = p5 & mask, r5h = (p5 >> 8) & mask;
            uint32_t v = meq_v6_4px(r0l, r0h, r1l, r1h, r2l, r2h, r3l, r3h, r4l, r4h, r5l, r5h);
            uint32_t out = meq_avg4(halfH[y * words + w], v);
            meq_store4(d, out, is_avg);
            d += stride;

            r0l = r1l; r0h = r1h;
            r1l = r2l; r1h = r2h;
            r2l = r3l; r2h = r3h;
            r3l = r4l; r3h = r4h;
            r4l = r5l; r4h = r5h;
        }
    }
}

/* Helper: row-by-row 1D vertical 6-tap over raw H tmp[] (zero register spills!). */
static inline int meq_hv_1px(const int16_t *r0, const int16_t *r1,
                             const int16_t *r2, const int16_t *r3,
                             const int16_t *r4, const int16_t *r5, int c)
{
    return meq_clip_u8((((int)r2[c] + r3[c]) * 20 - ((int)r1[c] + r4[c]) * 5 +
                        ((int)r0[c] + r5[c]) + 512) >> 10);
}

/* ---------------- Phase 6, 10, 14: 2D HV & HV+H (mc21, mc22, mc23) ---------------- */
static __attribute__((noinline)) void meq_mc_hv_and_h(
    uint8_t *dst, const uint8_t *src, ptrdiff_t stride,
    int size, int hmode, int is_avg)
{
    /* hmode: 0 = mc22 (HV only), 1 = mc21 (avg HV with H at y), 2 = mc23 (avg HV with H at y+1) */
    int16_t tmp[21 * 16];
    const uint8_t *sr = src - 2 * stride;
    for (int y = 0; y < size + 5; ++y) {
        int16_t *tr = tmp + y * size;
        uint32_t w0 = meq_ulw(sr - 2);
        for (int x = 0; x < size; x += 4) {
            uint32_t w1 = meq_ulw(sr + x + 2);
            meq_h6_raw4_from_words(tr + x, w0, w1, (int)sr[x + 6]);
            w0 = w1;
        }
        sr += stride;
    }

    const int16_t *r0 = tmp;
    const int16_t *r1 = r0 + size;
    const int16_t *r2 = r1 + size;
    const int16_t *r3 = r2 + size;
    const int16_t *r4 = r3 + size;
    const int16_t *r5 = r4 + size;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; x += 4) {
            uint32_t hv = (uint32_t)meq_hv_1px(r0, r1, r2, r3, r4, r5, x + 0) |
                          ((uint32_t)meq_hv_1px(r0, r1, r2, r3, r4, r5, x + 1) << 8) |
                          ((uint32_t)meq_hv_1px(r0, r1, r2, r3, r4, r5, x + 2) << 16) |
                          ((uint32_t)meq_hv_1px(r0, r1, r2, r3, r4, r5, x + 3) << 24);
            if (hmode) {
                const int16_t *rh = (hmode == 1) ? r2 : r3;
                uint32_t hh = (uint32_t)meq_clip_u8((rh[x + 0] + 16) >> 5) |
                              ((uint32_t)meq_clip_u8((rh[x + 1] + 16) >> 5) << 8) |
                              ((uint32_t)meq_clip_u8((rh[x + 2] + 16) >> 5) << 16) |
                              ((uint32_t)meq_clip_u8((rh[x + 3] + 16) >> 5) << 24);
                hv = meq_avg4(hh, hv);
            }
            meq_store4(dst + x, hv, is_avg);
        }
        dst += stride;
        r0 = r1; r1 = r2; r2 = r3; r3 = r4; r4 = r5; r5 += size;
    }
}

/* ---------------- Phase 9, 11: 2D HV + V (mc12, mc32) ---------------- */
/* Zero register spilling: row-by-row HV into hv_buf[16*4] (256B eDRAM stack),
 * then clean 12-reg sliding-window V pass averaged directly to dst. */
static __attribute__((noinline)) void meq_mc_hv_and_v(
    uint8_t *dst, const uint8_t *src, ptrdiff_t stride,
    int size, int dx_v, int is_avg)
{
    int16_t tmp[21 * 16];
    uint32_t hv_buf[16 * 4];
    const int words = size >> 2;

    const uint8_t *sr = src - 2 * stride;
    for (int y = 0; y < size + 5; ++y) {
        int16_t *tr = tmp + y * size;
        uint32_t w0 = meq_ulw(sr - 2);
        for (int x = 0; x < size; x += 4) {
            uint32_t w1 = meq_ulw(sr + x + 2);
            meq_h6_raw4_from_words(tr + x, w0, w1, (int)sr[x + 6]);
            w0 = w1;
        }
        sr += stride;
    }

    const int16_t *r0 = tmp;
    const int16_t *r1 = r0 + size;
    const int16_t *r2 = r1 + size;
    const int16_t *r3 = r2 + size;
    const int16_t *r4 = r3 + size;
    const int16_t *r5 = r4 + size;
    for (int y = 0; y < size; ++y) {
        for (int w = 0; w < words; ++w) {
            int x = w << 2;
            hv_buf[y * words + w] =
                (uint32_t)meq_hv_1px(r0, r1, r2, r3, r4, r5, x + 0) |
                ((uint32_t)meq_hv_1px(r0, r1, r2, r3, r4, r5, x + 1) << 8) |
                ((uint32_t)meq_hv_1px(r0, r1, r2, r3, r4, r5, x + 2) << 16) |
                ((uint32_t)meq_hv_1px(r0, r1, r2, r3, r4, r5, x + 3) << 24);
        }
        r0 = r1; r1 = r2; r2 = r3; r3 = r4; r4 = r5; r5 += size;
    }

    const uint32_t mask = 0x00ff00ffu;
    const uint8_t *sv_base = src + dx_v;
    for (int w = 0; w < words; ++w) {
        int x = w << 2;
        const uint8_t *s = sv_base + x - 2 * stride;
        uint8_t *d = dst + x;
        uint32_t p0 = meq_ulw(s); s += stride;
        uint32_t p1 = meq_ulw(s); s += stride;
        uint32_t p2 = meq_ulw(s); s += stride;
        uint32_t p3 = meq_ulw(s); s += stride;
        uint32_t p4 = meq_ulw(s); s += stride;

        uint32_t r0l = p0 & mask, r0h = (p0 >> 8) & mask;
        uint32_t r1l = p1 & mask, r1h = (p1 >> 8) & mask;
        uint32_t r2l = p2 & mask, r2h = (p2 >> 8) & mask;
        uint32_t r3l = p3 & mask, r3h = (p3 >> 8) & mask;
        uint32_t r4l = p4 & mask, r4h = (p4 >> 8) & mask;

        for (int y = 0; y < size; ++y) {
            uint32_t p5 = meq_ulw(s); s += stride;
            uint32_t r5l = p5 & mask, r5h = (p5 >> 8) & mask;
            uint32_t v = meq_v6_4px(r0l, r0h, r1l, r1h, r2l, r2h, r3l, r3h, r4l, r4h, r5l, r5h);
            meq_store4(d, meq_avg4(v, hv_buf[y * words + w]), is_avg);
            d += stride;

            r0l = r1l; r0h = r1h;
            r1l = r2l; r1h = r2h;
            r2l = r3l; r2h = r3h;
            r3l = r4l; r3h = r4h;
            r4l = r5l; r4h = r5h;
        }
    }
}

/* Thin tail-call wrappers for FFmpeg H264QpelContext table */
#define MEQ_DEFINE_SIZE(S) \
static void meq_put_##S##_10(uint8_t *d, const uint8_t *s, ptrdiff_t st) { meq_mc_h(d, s, st, S, 1, 0); } \
static void meq_put_##S##_20(uint8_t *d, const uint8_t *s, ptrdiff_t st) { meq_mc_h(d, s, st, S, 0, 0); } \
static void meq_put_##S##_30(uint8_t *d, const uint8_t *s, ptrdiff_t st) { meq_mc_h(d, s, st, S, 2, 0); } \
static void meq_put_##S##_01(uint8_t *d, const uint8_t *s, ptrdiff_t st) { meq_mc_v(d, s, st, S, 1, 0); } \
static void meq_put_##S##_11(uint8_t *d, const uint8_t *s, ptrdiff_t st) { meq_mc_diag(d, s, st, S, 0, 0, 0); } \
static void meq_put_##S##_21(uint8_t *d, const uint8_t *s, ptrdiff_t st) { meq_mc_hv_and_h(d, s, st, S, 1, 0); } \
static void meq_put_##S##_31(uint8_t *d, const uint8_t *s, ptrdiff_t st) { meq_mc_diag(d, s, st, S, 1, 0, 0); } \
static void meq_put_##S##_02(uint8_t *d, const uint8_t *s, ptrdiff_t st) { meq_mc_v(d, s, st, S, 0, 0); } \
static void meq_put_##S##_12(uint8_t *d, const uint8_t *s, ptrdiff_t st) { meq_mc_hv_and_v(d, s, st, S, 0, 0); } \
static void meq_put_##S##_22(uint8_t *d, const uint8_t *s, ptrdiff_t st) { meq_mc_hv_and_h(d, s, st, S, 0, 0); } \
static void meq_put_##S##_32(uint8_t *d, const uint8_t *s, ptrdiff_t st) { meq_mc_hv_and_v(d, s, st, S, 1, 0); } \
static void meq_put_##S##_03(uint8_t *d, const uint8_t *s, ptrdiff_t st) { meq_mc_v(d, s, st, S, 2, 0); } \
static void meq_put_##S##_13(uint8_t *d, const uint8_t *s, ptrdiff_t st) { meq_mc_diag(d, s, st, S, 0, 1, 0); } \
static void meq_put_##S##_23(uint8_t *d, const uint8_t *s, ptrdiff_t st) { meq_mc_hv_and_h(d, s, st, S, 2, 0); } \
static void meq_put_##S##_33(uint8_t *d, const uint8_t *s, ptrdiff_t st) { meq_mc_diag(d, s, st, S, 1, 1, 0); } \
static void meq_avg_##S##_10(uint8_t *d, const uint8_t *s, ptrdiff_t st) { meq_mc_h(d, s, st, S, 1, 1); } \
static void meq_avg_##S##_20(uint8_t *d, const uint8_t *s, ptrdiff_t st) { meq_mc_h(d, s, st, S, 0, 1); } \
static void meq_avg_##S##_30(uint8_t *d, const uint8_t *s, ptrdiff_t st) { meq_mc_h(d, s, st, S, 2, 1); } \
static void meq_avg_##S##_01(uint8_t *d, const uint8_t *s, ptrdiff_t st) { meq_mc_v(d, s, st, S, 1, 1); } \
static void meq_avg_##S##_11(uint8_t *d, const uint8_t *s, ptrdiff_t st) { meq_mc_diag(d, s, st, S, 0, 0, 1); } \
static void meq_avg_##S##_21(uint8_t *d, const uint8_t *s, ptrdiff_t st) { meq_mc_hv_and_h(d, s, st, S, 1, 1); } \
static void meq_avg_##S##_31(uint8_t *d, const uint8_t *s, ptrdiff_t st) { meq_mc_diag(d, s, st, S, 1, 0, 1); } \
static void meq_avg_##S##_02(uint8_t *d, const uint8_t *s, ptrdiff_t st) { meq_mc_v(d, s, st, S, 0, 1); } \
static void meq_avg_##S##_12(uint8_t *d, const uint8_t *s, ptrdiff_t st) { meq_mc_hv_and_v(d, s, st, S, 0, 1); } \
static void meq_avg_##S##_22(uint8_t *d, const uint8_t *s, ptrdiff_t st) { meq_mc_hv_and_h(d, s, st, S, 0, 1); } \
static void meq_avg_##S##_32(uint8_t *d, const uint8_t *s, ptrdiff_t st) { meq_mc_hv_and_v(d, s, st, S, 1, 1); } \
static void meq_avg_##S##_03(uint8_t *d, const uint8_t *s, ptrdiff_t st) { meq_mc_v(d, s, st, S, 2, 1); } \
static void meq_avg_##S##_13(uint8_t *d, const uint8_t *s, ptrdiff_t st) { meq_mc_diag(d, s, st, S, 0, 1, 1); } \
static void meq_avg_##S##_23(uint8_t *d, const uint8_t *s, ptrdiff_t st) { meq_mc_hv_and_h(d, s, st, S, 2, 1); } \
static void meq_avg_##S##_33(uint8_t *d, const uint8_t *s, ptrdiff_t st) { meq_mc_diag(d, s, st, S, 1, 1, 1); }

MEQ_DEFINE_SIZE(16)
MEQ_DEFINE_SIZE(8)
MEQ_DEFINE_SIZE(4)
#undef MEQ_DEFINE_SIZE

#ifdef AVCODEC_H264QPEL_H
static void meq_install_qpel(H264QpelContext *c)
{
#define MEQ_BIND(IDX, S) do { \
    c->put_h264_qpel_pixels_tab[IDX][1]  = meq_put_##S##_10; \
    c->put_h264_qpel_pixels_tab[IDX][2]  = meq_put_##S##_20; \
    c->put_h264_qpel_pixels_tab[IDX][3]  = meq_put_##S##_30; \
    c->put_h264_qpel_pixels_tab[IDX][4]  = meq_put_##S##_01; \
    c->put_h264_qpel_pixels_tab[IDX][5]  = meq_put_##S##_11; \
    c->put_h264_qpel_pixels_tab[IDX][6]  = meq_put_##S##_21; \
    c->put_h264_qpel_pixels_tab[IDX][7]  = meq_put_##S##_31; \
    c->put_h264_qpel_pixels_tab[IDX][8]  = meq_put_##S##_02; \
    c->put_h264_qpel_pixels_tab[IDX][9]  = meq_put_##S##_12; \
    c->put_h264_qpel_pixels_tab[IDX][10] = meq_put_##S##_22; \
    c->put_h264_qpel_pixels_tab[IDX][11] = meq_put_##S##_32; \
    c->put_h264_qpel_pixels_tab[IDX][12] = meq_put_##S##_03; \
    c->put_h264_qpel_pixels_tab[IDX][13] = meq_put_##S##_13; \
    c->put_h264_qpel_pixels_tab[IDX][14] = meq_put_##S##_23; \
    c->put_h264_qpel_pixels_tab[IDX][15] = meq_put_##S##_33; \
    c->avg_h264_qpel_pixels_tab[IDX][1]  = meq_avg_##S##_10; \
    c->avg_h264_qpel_pixels_tab[IDX][2]  = meq_avg_##S##_20; \
    c->avg_h264_qpel_pixels_tab[IDX][3]  = meq_avg_##S##_30; \
    c->avg_h264_qpel_pixels_tab[IDX][4]  = meq_avg_##S##_01; \
    c->avg_h264_qpel_pixels_tab[IDX][5]  = meq_avg_##S##_11; \
    c->avg_h264_qpel_pixels_tab[IDX][6]  = meq_avg_##S##_21; \
    c->avg_h264_qpel_pixels_tab[IDX][7]  = meq_avg_##S##_31; \
    c->avg_h264_qpel_pixels_tab[IDX][8]  = meq_avg_##S##_02; \
    c->avg_h264_qpel_pixels_tab[IDX][9]  = meq_avg_##S##_12; \
    c->avg_h264_qpel_pixels_tab[IDX][10] = meq_avg_##S##_22; \
    c->avg_h264_qpel_pixels_tab[IDX][11] = meq_avg_##S##_32; \
    c->avg_h264_qpel_pixels_tab[IDX][12] = meq_avg_##S##_03; \
    c->avg_h264_qpel_pixels_tab[IDX][13] = meq_avg_##S##_13; \
    c->avg_h264_qpel_pixels_tab[IDX][14] = meq_avg_##S##_23; \
    c->avg_h264_qpel_pixels_tab[IDX][15] = meq_avg_##S##_33; \
} while (0)
    MEQ_BIND(0, 16);
    MEQ_BIND(1, 8);
    MEQ_BIND(2, 4);
#undef MEQ_BIND
}
#endif /* AVCODEC_H264QPEL_H */

#endif /* PSP_ME_QPEL_EXACT_H */
