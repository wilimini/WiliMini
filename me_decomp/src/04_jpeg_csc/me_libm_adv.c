#include "me_types.h"

static inline u32 f2u(float f) { union { float f; u32 u; } v; v.f = f; return v.u; }
static inline float u2f(u32 u) { union { float f; u32 u; } v; v.u = u; return v.f; }
static inline float fabsf_me(float x) { return u2f(f2u(x) & 0x7fffffffU); }

#define FCONST(addr) (*(const float *)(addr))

extern float jpeg_csc_helper_1def8(float x);
extern float jpeg_csc_helper_20074(float x, float y);

float me_sqrtf(float x);
float me_scalbnf(float x, s32 n);
float me_floorf(float x);
s32 me_kernel_rem_pio2f(const float *x, float *y, s32 e0, s32 nx, s32 prec, const s32 *ipio2);

/* @target 0x8831e558 0x71c me_powf */
float me_powf(float x, float y) {
    float ax = fabsf_me(x), ay = fabsf_me(y);
    u32 ix = f2u(ax), iy = f2u(ay);
    s32 hx = (s32)f2u(x), hy = (s32)f2u(y);

    if (iy == 0) return FCONST(0x00340024);
    if (ix > 0x7f800000U || iy > 0x7f800000U) return x + y;

    s32 yisint = 0;
    if (hx < 0) {
        if (iy >= 0x4b800000U) yisint = 2;
        else if (iy >= 0x3f800000U) {
            u32 k = 0x96U - (iy >> 23);
            u32 j = iy >> (k & 31U);
            if ((j << (k & 31U)) == iy) yisint = 2 - (s32)(j & 1U);
        }
    }

    if (iy == 0x7f800000U) {
        if (ix == 0x3f800000U) return y - y;
        if (ix > 0x3f800000U) return (hy >= 0) ? y : 0.0f;
        return (hy < 0) ? -y : 0.0f;
    }
    if (iy == 0x3f800000U) return (hy < 0) ? (FCONST(0x00340024) / x) : x;
    if (y == 2.0f) return x * x;
    if (y == 0.5f && hx >= 0) return me_sqrtf(x);

    if (ix == 0x7f800000U || ix == 0 || ix == 0x3f800000U) {
        float z = ax;
        if (hy < 0) z = FCONST(0x00340024) / z;
        if (hx < 0) {
            if (ix == 0x3f800000U && yisint == 0) return (z - z) / (z - z);
            if (yisint == 1) z = -z;
        }
        return z;
    }
    if (hx < 0 && yisint == 0) {
        if ((f2u(x) & 0x7f800000U) == 0x7f800000U) return FCONST(0x0035ac24);
        return u2f(0x7fc00000U);
    }

    float t1, t2;
    if (iy > 0x4d000000U) {
        if (ix < 0x3f7ffff8U) return (hy < 0) ? FCONST(0x0035ac24) : 0.0f;
        if (ix > 0x3f800007U) return (hy > 0) ? FCONST(0x0035ac24) : 0.0f;
        float t = x - FCONST(0x00340024);
        float w = t * t * (FCONST(0x0034001c) - t * (FCONST(0x0035a9b0) - t * FCONST(0x00340028)));
        float u = FCONST(0x0035ac28) * t;
        float v = t * FCONST(0x0035ac2c) - w * FCONST(0x0035ac30);
        t1 = u2f(f2u(u + v) & 0xfffff000U);
        t2 = v - (t1 - u);
    } else {
        s32 n = 0;
        if (ix < 0x00800000U) {
            ax *= FCONST(0x0035ac00);
            n -= 24;
            ix = f2u(ax);
        }
        n += (s32)(ix >> 23) - 127;
        u32 j = ix & 0x007fffffU;
        u32 nix = j | 0x3f800000U;
        s32 k = 0;
        float bp = FCONST(0x00340024), dp_h = 0.0f, dp_l = 0.0f;
        if (j > 0x1cc470U) {
            if (j < 0x5db3d7U) {
                k = 1;
                bp = FCONST(0x0035a8fc);
                dp_h = FCONST(0x0035ac34);
                dp_l = FCONST(0x0035ac38);
            } else {
                n++;
                nix -= 0x00800000U;
            }
        }
        float fnx = u2f(nix);
        float u = (fnx - bp) / (fnx + bp);
        float s2 = u * u;
        float s_h = u2f(f2u(u) & 0xfffff000U);
        float t_h = u2f(((nix >> 1) | 0x20000000U) + (u32)(k * 0x200000) + 0x40000U);
        float t_l = fnx - (t_h - bp);
        float s_l = (((fnx - bp) - s_h * t_h) - s_h * t_l) / (fnx + bp);
        float r = s2 * s2 * (FCONST(0x00340058) + s2 * (FCONST(0x0035ac04) + s2 * (FCONST(0x0035a9b0) +
                  s2 * (FCONST(0x0035ac08) + s2 * (FCONST(0x0035ac0c) + s2 * FCONST(0x0035ac10)))))) +
                  s_l * (s_h + u);
        float s2h = s_h * s_h;
        float th = u2f(f2u(FCONST(0x0035a980) + s2h + r) & 0xfffff000U);
        float tl = r - ((th - FCONST(0x0035a980)) - s2h);
        float u_h = s_h * th;
        float u_l = s_l * th + tl * u;
        float p_h = u2f(f2u(u_h + u_l) & 0xfffff000U);
        float p_l = u_l - (p_h - u_h);
        float z_h = FCONST(0x0035ac3c) * p_h;
        float z_l = FCONST(0x0035ac40) * p_h + p_l * FCONST(0x0035ac44) + dp_l;
        float fn = (float)n;
        t1 = u2f(f2u(((fn + dp_h) + z_h) + z_l) & 0xfffff000U);
        t2 = z_l - (((t1 - fn) - dp_h) - z_h);
    }

    float s = (hx < 0 && yisint == 1) ? FCONST(0x0035aa80) : FCONST(0x00340024);
    float y1 = u2f(f2u(y) & 0xfffff000U);
    float p_l = (y - y1) * t1 + y * t2;
    float p_h = y1 * t1;
    float z = p_l + p_h;
    s32 j = (s32)f2u(z);
    s32 i = j & 0x7fffffff;
    if (j > 0x43000000) return s * FCONST(0x0035ac48) * FCONST(0x0035ac48);
    if (j == 0x43000000 && p_l + FCONST(0x0035ac4c) > 128.0f - p_h)
        return s * FCONST(0x0035ac48) * FCONST(0x0035ac48);
    if (i > 0x43160000 || (z == -150.0f && p_l <= -150.0f - p_h))
        return s * FCONST(0x0035ac50) * FCONST(0x0035ac50);

    s32 n = 0;
    if (i > 0x3f000000) {
        u32 jj = (u32)j + (0x00800000U >> (((u32)i >> 23) - 126U));
        u32 k = ((jj & 0x7fffffffU) >> 23) - 127U;
        float t = u2f(jj & ~(0x007fffffU >> (k & 31U)));
        n = (s32)((jj & 0x007fffffU) | 0x00800000U) >> ((23U - k) & 31U);
        if (j < 0) n = -n;
        p_h -= t;
    }
    float t = u2f(f2u(p_l + p_h) & 0xfffff000U);
    float u = t * FCONST(0x0035ac54);
    float v = (p_l - (t - p_h)) * FCONST(0x0035ac58) + t * FCONST(0x0035ac5c);
    z = u + v;
    float w = v - (z - u);
    t = z * z;
    float t1p = z - t * (FCONST(0x0035ab74) + t * (FCONST(0x0035ac14) + t * (FCONST(0x0035ac18) +
                t * (FCONST(0x0035ac1c) + t * FCONST(0x0035ac20)))));
    float r = (z * t1p) / (t1p - FCONST(0x00340020)) - (w + z * w);
    z = FCONST(0x00340024) - (r - z);
    s32 jz = (s32)f2u(z) + (n << 23);
    if ((jz >> 23) <= 0) z = me_scalbnf(z, n);
    else z = u2f((u32)jz);
    return s * z;
}

/* @target 0x8831f1b4 0x388 me_rem_pio2f */
s32 me_rem_pio2f(float x, float *y) {
    u32 hx = f2u(x);
    u32 ix = hx & 0x7fffffffU;
    if (ix <= 0x3f490fd8U) {
        y[0] = x; y[1] = 0.0f;
        return 0;
    }
    if (ix < 0x4016cbe4U) {
        float pio2_1 = FCONST(0x0035ac6c), pio2_1t = FCONST(0x0035ac70);
        float pio2_2 = FCONST(0x0035ac74), pio2_2t = FCONST(0x0035ac78);
        if ((s32)hx > 0) {
            float z = x - pio2_1;
            if ((hx & 0x7ffffff0U) != 0x3fc90fd0U) {
                y[0] = z - pio2_1t;
                y[1] = (z - y[0]) - pio2_1t;
            } else {
                z -= pio2_2;
                y[0] = z - pio2_2t;
                y[1] = (z - y[0]) - pio2_2t;
            }
            return 1;
        } else {
            float z = x + pio2_1;
            if ((hx & 0x7ffffff0U) != 0x3fc90fd0U) {
                y[0] = z + pio2_1t;
                y[1] = (z - y[0]) + pio2_1t;
            } else {
                z += pio2_2;
                y[0] = z + pio2_2t;
                y[1] = (z - y[0]) + pio2_2t;
            }
            return -1;
        }
    }
    if (ix <= 0x43490f80U) {
        float t = jpeg_csc_helper_1def8(x);
        s32 n = (s32)(t * FCONST(0x0035ac68) + FCONST(0x0034001c));
        float fn = (float)n;
        float r = t - fn * FCONST(0x0035ac6c);
        float w = fn * FCONST(0x0035ac70);
        y[0] = r - w;
        if (n >= 32 || (hx & 0x7fffff00U) == ((const u32 *)0x003ce6b8)[n]) {
            s32 i = (s32)(ix >> 23) - (s32)((f2u(y[0]) & 0x7fffffffU) >> 23);
            if (i >= 9) {
                float p = r;
                r = p - fn * FCONST(0x0035ac74);
                w = fn * FCONST(0x0035ac78) - ((p - r) - fn * FCONST(0x0035ac74));
                y[0] = r - w;
                i = (s32)(ix >> 23) - (s32)((f2u(y[0]) & 0x7f800000U) >> 23);
                if (i > 25) {
                    p = r;
                    r = p - fn * FCONST(0x0035ac7c);
                    w = fn * FCONST(0x0035ac80) - ((p - r) - fn * FCONST(0x0035ac7c));
                    y[0] = r - w;
                }
            }
        }
        y[1] = (r - y[0]) - w;
        if ((s32)hx < 0) { y[0] = -y[0]; y[1] = -y[1]; return -n; }
        return n;
    }
    if (ix >= 0x7f800000U) {
        y[0] = y[1] = x - x;
        return 0;
    }
    s32 e0 = (s32)(ix >> 23) - 134;
    float z = u2f(ix - (u32)(e0 << 23));
    float tx[3];
    s32 i;
    for (i = 0; i < 2; i++) {
        tx[i] = (float)(s32)z;
        z = (z - tx[i]) * FCONST(0x0035ac64);
    }
    tx[2] = z;
    s32 nx = 3;
    while (tx[nx - 1] == 0.0f) nx--;
    s32 n = me_kernel_rem_pio2f(tx, y, e0, nx, 2, (const s32 *)0x003ce3a4);
    if ((s32)hx < 0) { y[0] = -y[0]; y[1] = -y[1]; return -n; }
    return n;
}

/* @target 0x8831f53c 0x110 me_scalbnf */
float me_scalbnf(float x, s32 n) {
    u32 ix = f2u(x);
    s32 k = (s32)((ix & 0x7f800000U) >> 23);
    if (k == 0) {
        if ((ix & 0x7fffffffU) == 0) return x;
        x *= FCONST(0x0035abd0);
        ix = f2u(x);
        k = (s32)((ix & 0x7f800000U) >> 23) - 25;
        if (n < -50000) return x * FCONST(0x0035ac50);
    }
    if (k == 0xff) return x + x;
    k += n;
    if (k > 0xfe || (k < -24 && n > 50000)) {
        return jpeg_csc_helper_20074(FCONST(0x0035ac48), x) * FCONST(0x0035ac48);
    }
    if (k > 0) return u2f((ix & 0x807fffffU) | ((u32)k << 23));
    if (k < -24) {
        return jpeg_csc_helper_20074(FCONST(0x0035ac50), x) * FCONST(0x0035ac50);
    }
    k += 25;
    return u2f((ix & 0x807fffffU) | ((u32)k << 23)) * FCONST(0x0035ac84);
}

/* @target 0x8831f64c 0x150 me_sqrtf */
float me_sqrtf(float x) {
    s32 ix = (s32)f2u(x);
    if ((ix & 0x7f800000) == 0x7f800000) {
        if (ix < 0 && (ix & 0x7fffff) == 0) return u2f(0x7fc00000U);
        return x * x + x;
    }
    if (ix <= 0) {
        if ((ix & 0x7fffffff) == 0) return x;
        if (ix < 0) return u2f(0x7fc00000U);
    }
    s32 m = ix >> 23;
    if (m == 0) {
        s32 i = 0;
        while ((ix & 0x00800000) == 0) { ix <<= 1; i++; }
        m -= i - 1;
    }
    m -= 127;
    ix = (ix & 0x007fffff) | 0x00800000;
    if (m & 1) ix <<= 1;
    m >>= 1;
    ix <<= 1;
    s32 q = 0, s = 0, r = 0x01000000;
    while (r != 0) {
        s32 t = s + r;
        if (t <= ix) {
            s = t + r;
            ix -= t;
            q += r;
        }
        ix <<= 1;
        r >>= 1;
    }
    if (ix != 0) q += (q & 1);
    return u2f((u32)((q >> 1) + 0x3f000000 + (m << 23)));
}

static inline float scale_pow2_neg(u32 q) {
    if (q == 0) return 1.0f;
    if (q <= 31) return u2f((127U - q) << 23);
    return 1.0f;
}

static inline float scale_pow2_pos(u32 q) {
    if (q <= 31) return u2f((127U + q) << 23);
    return 0.0f;
}

/* @target 0x8831f79c 0x53c me_fixed_pow_q */
s32 me_fixed_pow_q(s32 base, s32 exp, u32 q_base, u32 q_exp, u32 q_out) {
    float fb = (float)base * scale_pow2_neg(q_base);
    float fe = (float)exp * scale_pow2_neg(q_exp);
    float r = me_powf(fb, fe);
    if (q_out > 31) return 0;
    r *= scale_pow2_pos(q_out);
    return (s32)me_floorf(r + FCONST(0x0034001c));
}

/* @target 0x8831fcd8 0x39c me_fixed_sqrt_q */
s32 me_fixed_sqrt_q(s32 val, u32 q_in, u32 q_out) {
    float fv = (float)val * scale_pow2_neg(q_in);
    float r = me_sqrtf(fv);
    if (q_out > 31) return 0;
    r *= scale_pow2_pos(q_out);
    return (s32)me_floorf(r + FCONST(0x0034001c));
}

/* @target 0x88320094 0xd4 me_floorf */
float me_floorf(float x) {
    s32 i0 = (s32)f2u(x);
    s32 j0 = ((i0 >> 23) & 0xff) - 127;
    if (j0 < 23) {
        if (j0 < 0) {
            if (FCONST(0x0035ac48) + x > 0.0f) {
                if (i0 >= 0) return 0.0f;
                if ((i0 & 0x7fffffff) != 0) return -1.0f;
            }
        } else {
            u32 i = 0x007fffffU >> (j0 & 31);
            if (((u32)i0 & i) == 0) return x;
            if (FCONST(0x0035ac48) + x > 0.0f) {
                if (i0 < 0) i0 += (s32)(0x00800000U >> (j0 & 31));
                i0 &= (s32)(~i);
                return u2f((u32)i0);
            }
        }
    } else if (j0 == 0x80) {
        return x + x;
    }
    return x;
}

/* @target 0x88320168 0x84c me_kernel_rem_pio2f */
s32 me_kernel_rem_pio2f(const float *x, float *y, s32 e0, s32 nx, s32 prec, const s32 *ipio2) {
    s32 *iq = (s32 *)0x003d3468;
    float *f = (float *)0x003d34b8;
    float *fq = (float *)0x003d3508;
    float *q = (float *)0x003d3558;
    const float *PIo2 = (const float *)0x003ce748;
    const float two8 = FCONST(0x0035ac64);
    const float twon8 = FCONST(0x0035ac9c);

    s32 jk = ((const s32 *)0x003ce73c)[prec];
    s32 jx = nx - 1;
    s32 jv = (e0 - 3) >> 3;
    if (jv < 0) jv = 0;
    s32 q0 = e0 - 8 * (jv + 1);
    s32 j = jv - jx;
    s32 m = jx + jk;
    s32 i;
    for (i = 0; i <= m; i++, j++) f[i] = (j < 0) ? 0.0f : (float)ipio2[j];
    for (i = 0; i <= jk; i++) {
        float fw = 0.0f;
        for (j = 0; j <= jx; j++) fw += x[j] * f[jx + i - j];
        q[i] = fw;
    }

    s32 jz = jk;
    s32 n, ih;
    float z;
    for (;;) {
        z = q[jz];
        for (i = 0, j = jz; j > 0; i++, j--) {
            float fw = (float)(s32)(twon8 * z);
            iq[i] = (s32)(z - two8 * fw);
            z = q[j - 1] + fw;
        }
        z = me_scalbnf(z, q0);
        z -= FCONST(0x00340004) * me_floorf(z * FCONST(0x00340018));
        n = (s32)z;
        z -= (float)n;
        ih = 0;
        if (q0 > 0) {
            i = iq[jz - 1] >> (8 - q0);
            n += i;
            iq[jz - 1] -= i << (8 - q0);
            ih = iq[jz - 1] >> (7 - q0);
        } else if (q0 == 0) {
            ih = iq[jz - 1] >> 8;
        } else if (z >= FCONST(0x0034001c)) {
            ih = 2;
        }
        if (ih > 0) {
            n++;
            s32 carry = 0;
            for (i = 0; i < jz; i++) {
                s32 j1 = iq[i];
                if (carry == 0) {
                    if (j1 != 0) { carry = 1; iq[i] = 0x100 - j1; }
                } else {
                    iq[i] = 0xff - j1;
                }
            }
            if (q0 == 1) iq[jz - 1] &= 0x7f;
            else if (q0 == 2) iq[jz - 1] &= 0x3f;
            if (ih == 2) {
                z = FCONST(0x00340024) - z;
                if (carry != 0) z -= me_scalbnf(FCONST(0x00340024), q0);
            }
        }
        if (z == 0.0f) {
            s32 nz = 0;
            for (i = jz - 1; i >= jk; i--) nz |= iq[i];
            if (nz != 0) break;
            s32 k;
            for (k = 1; iq[jk - k] == 0; k++) {}
            for (i = jz + 1; i <= jz + k; i++) {
                f[jx + i] = (float)ipio2[jv + i];
                float fw = 0.0f;
                for (j = 0; j <= jx; j++) fw += x[j] * f[jx + i - j];
                q[i] = fw;
            }
            jz += k;
            continue;
        }
        break;
    }

    if (z == 0.0f) {
        jz--; q0 -= 8;
        while (iq[jz] == 0) { jz--; q0 -= 8; }
    } else {
        z = me_scalbnf(z, -q0);
        if (z >= two8) {
            float fw = (float)(s32)(twon8 * z);
            iq[jz] = (s32)(z - two8 * fw);
            jz++; q0 += 8;
            iq[jz] = (s32)fw;
        } else {
            iq[jz] = (s32)z;
        }
    }

    float fw = me_scalbnf(FCONST(0x00340024), q0);
    for (i = jz; i >= 0; i--) {
        q[i] = fw * (float)iq[i];
        fw *= twon8;
    }
    for (i = jz; i >= 0; i--) {
        fw = 0.0f;
        for (j = 0; j <= jk && j <= jz - i; j++) fw += PIo2[j] * q[i + j];
        fq[jz - i] = fw;
    }

    if (prec == 0) {
        fw = 0.0f;
        for (i = jz; i >= 0; i--) fw += fq[i];
        y[0] = (ih == 0) ? fw : -fw;
    } else if (prec == 1 || prec == 2) {
        fw = 0.0f;
        for (i = jz; i >= 0; i--) fw += fq[i];
        y[0] = (ih == 0) ? fw : -fw;
        fw = fq[0] - fw;
        for (i = 1; i <= jz; i++) fw += fq[i];
        y[1] = (ih == 0) ? fw : -fw;
    } else if (prec == 3) {
        for (i = jz; i > 0; i--) {
            float t = fq[i - 1] + fq[i];
            fq[i] += fq[i - 1] - t;
            fq[i - 1] = t;
        }
        for (i = jz; i > 1; i--) {
            float t = fq[i - 1] + fq[i];
            fq[i] += fq[i - 1] - t;
            fq[i - 1] = t;
        }
        fw = 0.0f;
        for (i = jz; i > 1; i--) fw += fq[i];
        if (ih == 0) { y[0] = fq[0]; y[1] = fq[1]; y[2] = fw; }
        else { y[0] = -fq[0]; y[1] = -fq[1]; y[2] = -fw; }
    }
    return n & 7;
}
