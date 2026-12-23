#include "me_types.h"

static inline u32 f2u(float f) { union { float f; u32 u; } v; v.f = f; return v.u; }
static inline float u2f(u32 u) { union { float f; u32 u; } v; v.u = u; return v.f; }
static inline float fabsf_me(float x) { return u2f(f2u(x) & 0x7fffffffU); }

#define FCONST(addr) (*(const float *)(addr))

extern float me_sqrtf(float x);
extern s32 me_rem_pio2f(float x, float *y);
float me_kernel_cosf(float x, float y);
float me_kernel_sinf(float x, float y, s32 iy);
float me_logf(float x);

/* @target 0x8831db08 0x328 me_acosf */
float me_acosf(float x) {
    u32 ix = f2u(x) & 0x7fffffffU;
    s32 hx = (s32)f2u(x);
    if (ix == 0x3f800000U) {
        if (hx > 0) return 0.0f;
        return FCONST(0x0035ab68) + FCONST(0x0035ab70) + FCONST(0x0035ab70);
    }
    if (ix > 0x3f800000U) {
        if ((f2u(x) & 0x7f800000U) == 0x7f800000U && (f2u(x) & 0x7fffffU) != 0)
            return u2f(f2u(x) | 0x400000U);
        return 0.0f;
    }
    if (ix < 0x3f000000U) {
        if (ix <= 0x23000000U) return FCONST(0x0035ab6c) + FCONST(0x0035ab70);
        float z = x * x;
        float p = z * (FCONST(0x0035ab74) + z * (FCONST(0x0035ab78) + z * (FCONST(0x0035ab7c) +
                  z * (FCONST(0x0035ab80) + z * (FCONST(0x0035ab84) + z * FCONST(0x0035ab88))))));
        float q = FCONST(0x00340024) + z * (FCONST(0x0035ab8c) + z * (FCONST(0x0035ab90) +
                  z * (FCONST(0x0035ab94) + z * FCONST(0x0035ab98))));
        float r = p / q;
        return FCONST(0x0035ab6c) - (x - (FCONST(0x0035ab70) - x * r));
    }
    if (hx < 0) {
        float z = (FCONST(0x00340024) + x) * FCONST(0x0034001c);
        float p = z * (FCONST(0x0035ab74) + z * (FCONST(0x0035ab78) + z * (FCONST(0x0035ab7c) +
                  z * (FCONST(0x0035ab80) + z * (FCONST(0x0035ab84) + z * FCONST(0x0035ab88))))));
        float q = FCONST(0x00340024) + z * (FCONST(0x0035ab8c) + z * (FCONST(0x0035ab90) +
                  z * (FCONST(0x0035ab94) + z * FCONST(0x0035ab98))));
        float s = me_sqrtf(z);
        float w = (p / q) * s - FCONST(0x0035ab70);
        return FCONST(0x0035ab68) - 2.0f * (s + w);
    } else {
        float z = (FCONST(0x00340024) - x) * FCONST(0x0034001c);
        float s = me_sqrtf(z);
        float df = u2f(f2u(s) & 0xfffff000U);
        float c = (z - df * df) / (s + df);
        float p = z * (FCONST(0x0035ab74) + z * (FCONST(0x0035ab78) + z * (FCONST(0x0035ab7c) +
                  z * (FCONST(0x0035ab80) + z * (FCONST(0x0035ab84) + z * FCONST(0x0035ab88))))));
        float q = FCONST(0x00340024) + z * (FCONST(0x0035ab8c) + z * (FCONST(0x0035ab90) +
                  z * (FCONST(0x0035ab94) + z * FCONST(0x0035ab98))));
        float w = (p / q) * s + c;
        return 2.0f * (df + w);
    }
}

/* @target 0x8831de30 0xc8 me_cosf */
float me_cosf(float x) {
    u32 ix = f2u(x) & 0x7fffffffU;
    if (ix <= 0x3f490fd8U) return me_kernel_cosf(x, 0.0f);
    if (ix >= 0x7f800000U) return x - x;
    float y[2];
    s32 n = me_rem_pio2f(x, y);
    switch (n & 3) {
    case 0: return me_kernel_cosf(y[0], y[1]);
    case 1: return -me_kernel_sinf(y[0], y[1], 1);
    case 2: return -me_kernel_cosf(y[0], y[1]);
    default: return me_kernel_sinf(y[0], y[1], 1);
    }
}

/* @target 0x8831df0c 0x120 me_kernel_cosf */
float me_kernel_cosf(float x, float y) {
    u32 ix = f2u(x) & 0x7fffffffU;
    if (ix < 0x32000000U && (s32)x == 0) return FCONST(0x00340024);
    float z = x * x;
    float r = z * (FCONST(0x0035ab9c) + z * (FCONST(0x0035aba0) + z * (FCONST(0x0035aba4) +
              z * (FCONST(0x0035aba8) + z * (FCONST(0x0035abac) + z * FCONST(0x0035abb0))))));
    if (ix < 0x3e99999aU) {
        return FCONST(0x00340024) - (FCONST(0x0034001c) * z - (z * r - x * y));
    }
    float qx = (ix > 0x3f480000U) ? FCONST(0x0035abb4) : u2f(ix - 0x01000000U);
    float hz = FCONST(0x0034001c) * z;
    float a = FCONST(0x00340024) - qx;
    return a - ((hz - qx) - (z * r - x * y));
}

/* @target 0x8831e02c 0xc8 me_kernel_sinf */
float me_kernel_sinf(float x, float y, s32 iy) {
    u32 ix = f2u(x) & 0x7fffffffU;
    if (ix < 0x32000000U && (s32)x == 0) return x;
    float z = x * x;
    float v = z * x;
    float r = FCONST(0x0035abbc) + z * (FCONST(0x0035abc0) + z * (FCONST(0x0035abc4) +
              z * (FCONST(0x0035abc8) + z * FCONST(0x0035abcc))));
    if (iy == 0) return x + v * (FCONST(0x0035abb8) + z * r);
    return x - ((z * (FCONST(0x0034001c) * y - v * r) - y) - v * FCONST(0x0035abb8));
}

/* @target 0x8831e0f4 0xec me_log10f */
float me_log10f(float x) {
    s32 hx = (s32)f2u(x);
    s32 k = 0;
    if (hx < 0x00800000) {
        if ((hx & 0x7fffffff) == 0 || hx < 0) return FCONST(0x0035abe0);
        k = -25;
        x *= FCONST(0x0035abd0);
        hx = (s32)f2u(x);
    }
    if (hx >= 0x7f800000) return x + x;
    k += (hx >> 23) - 127;
    s32 i = (k >> 31);
    u32 nx = ((u32)hx & 0x007fffffU) | (u32)((127 + i) << 23);
    k -= i;
    float y = (float)k;
    float z = y * FCONST(0x0035abd8) + FCONST(0x0035abdc) * me_logf(u2f(nx));
    return z + y * FCONST(0x0035abd4);
}

/* @target 0x8831e1e0 0x26c me_logf */
float me_logf(float x) {
    s32 hx = (s32)f2u(x);
    s32 k = 0;
    if (hx < 0x00800000) {
        if ((hx & 0x7fffffff) == 0 || hx < 0) return FCONST(0x0035abe0);
        k = -25;
        x *= FCONST(0x0035abd0);
        hx = (s32)f2u(x);
    }
    if (hx >= 0x7f800000) return x + x;
    k += (hx >> 23) - 127;
    u32 frac = (u32)hx & 0x007fffffU;
    u32 i = (frac + 0x004afb20U) & 0x00800000U;
    float f = u2f(frac | (i ^ 0x3f800000U)) - FCONST(0x00340024);
    k += (s32)(i >> 23);
    if (((frac + 15U) & 0x007fffffU) < 16U) {
        if (f == 0.0f) {
            if (k == 0) return 0.0f;
            float dk = (float)k;
            return dk * FCONST(0x0035abe4) + dk * FCONST(0x0035abe8);
        }
        float r = f * f * (FCONST(0x0034001c) - FCONST(0x0035a9b0) * f);
        if (k == 0) return f - r;
        float dk = (float)k;
        return dk * FCONST(0x0035abe4) - ((r - dk * FCONST(0x0035abe8)) - f);
    }
    float s = f / (FCONST(0x00340020) + f);
    float dk = (float)k;
    float z = s * s;
    float w = z * z;
    float t1 = w * (FCONST(0x00340050) + w * (FCONST(0x0035abf0) + w * FCONST(0x0035abf8)));
    float t2 = z * (FCONST(0x0035a9ac) + w * (FCONST(0x0035abec) + w * (FCONST(0x0035abf4) + w * FCONST(0x0035abfc))));
    float R = t2 + t1;
    if ((s32)((frac - 0x30a3d0U) | (0x35c288U - frac)) > 0) {
        float hfsq = FCONST(0x0034001c) * f * f;
        if (k == 0) return f - (hfsq - s * (hfsq + R));
        return dk * FCONST(0x0035abe4) - ((hfsq - (s * (hfsq + R) + dk * FCONST(0x0035abe8))) - f);
    }
    if (k == 0) return f - s * (f - R);
    return dk * FCONST(0x0035abe4) - ((s * (f - R) - dk * FCONST(0x0035abe8)) - f);
}

/* @target 0x8831e44c 0x10c me_memset_fast */
void *me_memset_fast(void *dst, u8 val, u32 n) {
    u8 *p = (u8 *)dst;
    u32 pre = (-(u32)p) & 3U;
    u32 w = (u32)val | ((u32)val << 8);
    w |= (w << 16);
    while (pre != 0 && n != 0) { *p++ = val; pre--; n--; }
    u32 *wp = (u32 *)p;
    u32 words = n >> 2;
    while (words >= 8) {
        wp[0] = w; wp[1] = w; wp[2] = w; wp[3] = w;
        wp[4] = w; wp[5] = w; wp[6] = w; wp[7] = w;
        wp += 8; words -= 8;
    }
    if (words >= 4) { wp[0] = w; wp[1] = w; wp[2] = w; wp[3] = w; wp += 4; words -= 4; }
    if (words >= 2) { wp[0] = w; wp[1] = w; wp += 2; words -= 2; }
    if (words != 0) { *wp++ = w; }
    p = (u8 *)wp;
    n &= 3U;
    while (n--) *p++ = val;
    return p;
}

/* @target 0x8831ec74 0x68 me_qsort_swap */
void me_qsort_swap(void *a, void *b, u32 size, s32 swaptype) {
    if (swaptype <= 1) {
        u32 *pa = (u32 *)a, *pb = (u32 *)b;
        s32 i = (s32)(size >> 2);
        do { u32 t = *pa; *pa++ = *pb; *pb++ = t; } while (--i > 0);
    } else {
        u8 *pa = (u8 *)a, *pb = (u8 *)b;
        s32 i = (s32)size;
        do { u8 t = *pa; *pa++ = *pb; *pb++ = t; } while (--i > 0);
    }
}

/* @target 0x8831ecdc 0xbc me_qsort_med3 */
void *me_qsort_med3(void *a, void *b, void *c, s32 (*cmp)(const void *, const void *)) {
    return cmp(a, b) < 0 ? (cmp(b, c) < 0 ? b : (cmp(a, c) < 0 ? c : a))
                         : (cmp(b, c) > 0 ? b : (cmp(a, c) < 0 ? a : c));
}

/* @target 0x8831ed98 0x41c me_qsort */
void me_qsort(void *base, s32 n, u32 es, s32 (*cmp)(const void *, const void *)) {
    u8 *a = (u8 *)base;
    for (;;) {
        s32 swaptype = (((u32)a & 3U) || (es & 3U)) ? 2 : (es == 4 ? 0 : 1);
        s32 swap_cnt = 0;
        if (n < 7) {
            u8 *pm;
            for (pm = a + es; pm < a + (u32)n * es; pm += es) {
                u8 *pl;
                for (pl = pm; pl > a && cmp(pl - es, pl) > 0; pl -= es) {
                    me_qsort_swap(pl, pl - es, es, swaptype);
                }
            }
            return;
        }
        u8 *pm = a + (u32)(n / 2) * es;
        if (n > 7) {
            u8 *pl = a;
            u8 *pn = a + (u32)(n - 1) * es;
            if (n > 40) {
                u32 d = (u32)(n / 8) * es;
                pl = (u8 *)me_qsort_med3(pl, pl + d, pl + 2 * d, cmp);
                pm = (u8 *)me_qsort_med3(pm - d, pm, pm + d, cmp);
                pn = (u8 *)me_qsort_med3(pn - 2 * d, pn - d, pn, cmp);
            }
            pm = (u8 *)me_qsort_med3(pl, pm, pn, cmp);
        }
        me_qsort_swap(a, pm, es, swaptype);
        u8 *pa = a + es, *pb = a + es;
        u8 *pc = a + (u32)(n - 1) * es, *pd = pc;
        for (;;) {
            s32 r;
            while (pb <= pc && (r = cmp(pb, a)) <= 0) {
                if (r == 0) { swap_cnt = 1; me_qsort_swap(pa, pb, es, swaptype); pa += es; }
                pb += es;
            }
            while (pb <= pc && (r = cmp(pc, a)) >= 0) {
                if (r == 0) { swap_cnt = 1; me_qsort_swap(pc, pd, es, swaptype); pd -= es; }
                pc -= es;
            }
            if (pb > pc) break;
            me_qsort_swap(pb, pc, es, swaptype);
            swap_cnt = 1;
            pb += es;
            pc -= es;
        }
        if (swap_cnt == 0) {
            u8 *pm2;
            for (pm2 = a + es; pm2 < a + (u32)n * es; pm2 += es) {
                u8 *pl;
                for (pl = pm2; pl > a && cmp(pl - es, pl) > 0; pl -= es) {
                    me_qsort_swap(pl, pl - es, es, swaptype);
                }
            }
            return;
        }
        u8 *pn = a + (u32)n * es;
        s32 r = (s32)(pa - a);
        s32 s = (s32)(pb - pa);
        if (s < r) r = s;
        if (r > 0) me_qsort_swap(a, pb - r, (u32)r, swaptype);
        r = (s32)(pd - pc);
        s = (s32)(pn - pd - es);
        if (s < r) r = s;
        if (r > 0) me_qsort_swap(pb, pn - r, (u32)r, swaptype);
        if ((u32)(pb - pa) > es) me_qsort(a, (s32)((u32)(pb - pa) / es), es, cmp);
        if ((u32)(pd - pc) <= es) return;
        a = pn - (u32)(pd - pc);
        n = (s32)((u32)(pd - pc) / es);
    }
}
