#include "me_types.h"

extern const u16 g_src_db_atten_tbl[]; /* @ 0x003ca27c */
extern void src_update_sub_a_ch(u16 *hdr, void *in_p, void *dst_p); /* @ 0x8837ac70 */

void src_zero_s16(u16 *dst, u16 val, u32 count);
void src_clear_sub_a_ch(u32 *st, u32 ch);
s32  src_clz16(s16 x);
s32  src_clz32(s32 x);
s32  src_log2_q15(u16 x);
s32  src_log2_signed(s16 x);
s32  src_log10_q15(u16 x);

// @target 0x88379a48 0x5c src_clear_sub_a
void src_clear_sub_a(u32 *st)
{
    u32 i;
    for (i = 0; i < st[0]; i++) {
        src_clear_sub_a_ch(st, i);
    }
}

// @target 0x88379cec 0x30 src_clear_sub_a_ch
void src_clear_sub_a_ch(u32 *st, u32 ch)
{
    u16 **arr = (u16 **)st[3];
    src_zero_s16(arr[ch], 0, 0x38);
}

// @target 0x88379d1c 0xb8 src_update_sub_a
void src_update_sub_a(u32 *st, u16 *hdr, u8 *in_params)
{
    u16 h1 = hdr[1];
    u16 flags = 0;
    if ((s16)h1 < 0) {
        flags = 0x8000u;
        *(u16 *)(st + 1) = hdr[0];
    }
    if ((h1 & 0x4000u) != 0) {
        flags |= 0x4000u;
    }
    *(u16 *)((u8 *)st + 6) = flags;
    u32 i;
    u8 *dst = (u8 *)st[2];
    for (i = 0; i < st[0]; i++) {
        src_update_sub_a_ch(hdr, in_params, dst);
        in_params += 0x10;
        dst += 0x24;
    }
}

// @target 0x88379dd4 0x68 src_db_to_linear_q15
u32 src_db_to_linear_q15(s16 db_centibels)
{
    s32 x = (s32)db_centibels;
    if (x >= 0) {
        return 0x8000u;
    }
    if (x <= -10001) {
        return 0;
    }
    u32 neg = (u32)(-x);
    u32 frac = neg & 0x3fu;
    u32 idx = neg >> 6;
    u32 v0 = g_src_db_atten_tbl[idx];
    u32 v1 = g_src_db_atten_tbl[idx + 1];
    return ((v0 * (0x8000u - frac * 0x200u) + v1 * (frac * 0x200u)) & 0x7fffffffu) >> 15;
}

// @target 0x88379e3c 0x4c src_vec_add_sat_s16
void src_vec_add_sat_s16(const s16 *src, s16 *dst, s32 count)
{
    do {
        s32 s = (s32)*dst + (s32)*src++;
        if (s < -32768) s = -32768;
        if (s > 32767)  s = 32767;
        *dst++ = (s16)s;
        count--;
    } while (count != 0);
}

// @target 0x88379e88 0xb4 src_vec_mac_sat_s16
void src_vec_mac_sat_s16(const s16 *src, s16 *dst, s16 gain, u32 count)
{
    s32 g = (s32)gain;
    if ((count & 1u) != 0) {
        do {
            s32 s = (s32)*dst + (((s32)*src++ * g) >> 15);
            if (s < -32768) s = -32768;
            if (s > 32767)  s = 32767;
            *dst++ = (s16)s;
            count--;
        } while (count != 0);
        return;
    }
    do {
        s32 s0 = (s32)dst[0] + (((s32)src[0] * g) >> 15);
        if (s0 < -32768) s0 = -32768;
        if (s0 > 32767)  s0 = 32767;
        dst[0] = (s16)s0;
        s32 s1 = (s32)dst[1] + (((s32)src[1] * g) >> 15);
        if (s1 < -32768) s1 = -32768;
        if (s1 > 32767)  s1 = 32767;
        dst[1] = (s16)s1;
        src += 2;
        dst += 2;
        count -= 2;
    } while (count != 0);
}

// @target 0x88379f3c 0x64 src_zero_s16
void src_zero_s16(u16 *dst, u16 val, u32 count)
{
    if ((s32)(count - 3u) >= 0) {
        if (((u32)dst & 2u) != 0) {
            *dst++ = val;
            count--;
        }
        u32 word = (u32)val * 0x00010001u;
        u32 pairs = count & ~1u;
        count &= 1u;
        u32 *w = (u32 *)dst;
        do {
            *w++ = word;
            pairs -= 2;
        } while (pairs != 0);
        if (count == 0) {
            return;
        }
        dst = (u16 *)w;
    }
    while (count != 0) {
        *dst++ = val;
        count--;
    }
}

// @target 0x8837a640 0x7c src_copy_s16
void src_copy_s16(const u16 *src, u16 *dst, u32 count)
{
    if ((s32)(count - 3u) >= 0 && ((((u32)src ^ (u32)dst) & 2u) == 0)) {
        if (((u32)src & 2u) != 0) {
            *dst++ = *src++;
            count--;
        }
        u32 pairs = count & ~1u;
        count &= 1u;
        const u32 *sw = (const u32 *)src;
        u32 *dw = (u32 *)dst;
        do {
            *dw++ = *sw++;
            pairs -= 2;
        } while (pairs != 0);
        if (count == 0) {
            return;
        }
        src = (const u16 *)sw;
        dst = (u16 *)dw;
    }
    while (count != 0) {
        *dst++ = *src++;
        count--;
    }
}

// @target 0x8837a7dc 0xa4 src_calc_ratio_db
s32 src_calc_ratio_db(u32 scale, u32 num, u32 den)
{
    if (num == 0) {
        return 0x7fff;
    }
    if (num >= den) {
        return 0;
    }
    u32 lz = (u32)src_clz32((s32)num);
    u32 q = (num << (lz & 31u)) / den;
    if ((s32)lz < 16) {
        q <<= (16u - lz) & 31u;
    } else {
        q >>= (lz - 16u) & 31u;
    }
    s32 lg = src_log10_q15((u16)(q & 0xffffu));
    return (s32)(s16)(((s32)(scale & 0xffffu) * lg) >> 8);
}

// @target 0x8837ae68 0x2c src_log10_q15
s32 src_log10_q15(u16 x)
{
    return (src_log2_signed((s16)x) * 0x4b42) >> 16;
}

// @target 0x8837ae94 0x38 src_log2_signed
s32 src_log2_signed(s16 x)
{
    if (x == 0) {
        return -0x8000;
    }
    return (s32)(s16)(src_log2_q15((u16)x) - 0x8000);
}

// @target 0x8837aecc 0x7c src_log2_q15
s32 src_log2_q15(u16 x)
{
    if (x == 0) {
        return -0x8000;
    }
    s32 lz = src_clz16((s16)x);
    u32 f = ((u32)x << ((u32)(lz + 1) & 31u)) & 0xffffu;
    s32 val = (15 - lz) * 0x10000 + (s32)(((f - ((f * f) >> 16)) * 0x58b9u) >> 16) + (s32)f;
    return (s32)(s16)(val >> 5);
}

// @target 0x8837af48 0x6c src_piecewise_interp
s32 src_piecewise_interp(const u16 *tbl, s16 x)
{
    s32 v = (s32)x;
    if (v < -v) {
        v = -v;
    }
    u32 u = (u32)(-v - 0x8000) & 0xffffu;
    u32 lo = tbl[0];
    if (u <= lo) {
        return 0;
    }
    u32 hi = tbl[1];
    if (u >= hi) {
        return (s32)(s16)tbl[2];
    }
    return (s32)(s16)(((s32)(s16)tbl[2] * (s32)(u - lo)) / (s32)(hi - lo));
}

// @target 0x8837b1d4 0x3c src_clz16
s32 src_clz16(s16 x)
{
    if (x == 0) {
        return 16;
    }
    s32 n = 0;
    while (x >= 0) {
        x = (s16)(x << 1);
        n++;
    }
    return n;
}

// @target 0x8837b24c 0x34 src_clz32_bit30
s32 src_clz32_bit30(u32 x)
{
    s32 n = 0;
    while ((x & 0x40000000u) != 0) {
        x <<= 1;
        n++;
    }
    return n;
}

// @target 0x8837b278 0x34 src_clz32
s32 src_clz32(s32 x)
{
    if (x == 0) {
        return 32;
    }
    if (x < 0) {
        return 0;
    }
    s32 n = 0;
    do {
        x <<= 1;
        n++;
    } while (x >= 0);
    return n;
}

// @target 0x8837b2ac 0x40 src_add_sat_s32
s32 src_add_sat_s32(s32 a, s32 b)
{
    s32 sum = a + b;
    if (a > 0 && b > 0 && sum < 0) {
        return 0x7fffffff;
    }
    if (a < 0 && b < 0 && sum > 0) {
        return (s32)0x80000000u;
    }
    return sum;
}

// @target 0x8837b630 0x80 src_sqrt_q15
u32 src_sqrt_q15(u16 x)
{
    if (x == 0) {
        return 0;
    }
    u32 lz = (u32)src_clz16((s16)x);
    u32 g = ((u32)x << ((lz >> 1) & 31u)) & 0xffffu;
    s32 i = 0;
    u32 next;
    do {
        i++;
        next = (g + (((u32)x << 15) / g)) >> 1;
        next &= 0xffffu;
        if (next == g) {
            break;
        }
        g = next;
    } while (i < 6);
    return next;
}

// @target 0x8837bad4 0x80 src_hrtf_angle_index
s32 src_hrtf_angle_index(s32 azim, s32 elev)
{
    if (elev == -90) {
        return 0;
    }
    if (elev == 90) {
        return 61;
    }
    s32 a = (s32)(s16)azim;
    if (a < 0) {
        a = -a;
    }
    s32 idx = ((elev + 90) / 30) * 12 - 12;
    if (azim != 0) {
        idx += (a / 30) * 2;
    }
    return idx;
}
