#include "me_types.h"

/* @target 0x883213ac 0x1f0 me_udivdi3 */
u64 me_udivdi3(u32 num_lo, u32 num_hi, u32 den_lo, u32 den_hi) {
    u32 tz = 32;
    if (den_lo != 0) {
        u32 v = ((den_lo >> 1) & 0x55555555U) | ((den_lo & 0x55555555U) << 1);
        v = ((v >> 2) & 0x33333333U) | ((v & 0x33333333U) << 2);
        v = ((v >> 4) & 0x0f0f0f0fU) | ((v & 0x0f0f0f0fU) << 4);
        v = ((v >> 8) & 0x00ff00ffU) | ((v & 0x00ff00ffU) << 8);
        v = (v >> 16) | (v << 16);
        tz = (u32)__builtin_clz(v);
    }

    if (tz >= 32) {
        den_lo = den_hi >> (tz & 31);
        den_hi = 0;
        num_lo = num_hi >> (tz & 31);
        num_hi = 0;
    } else if (tz != 0) {
        den_lo = (den_lo >> tz) | (den_hi << (32 - tz));
        den_hi >>= tz;
        num_lo = (num_lo >> tz) | (num_hi << (32 - tz));
        num_hi >>= tz;
    }

    if (num_hi == 0 && den_hi == 0) {
        return (u64)(num_lo / den_lo);
    }

    u32 shift = 0;
    u32 lim_lo, lim_hi;
    if ((s32)num_hi < 0) {
        lim_lo = 0;
        lim_hi = 0x80000000U;
    } else {
        lim_lo = num_lo;
        lim_hi = num_hi;
    }

    while (den_hi < lim_hi || (den_hi == lim_hi && den_lo < lim_lo)) {
        den_hi = (den_hi << 1) | (den_lo >> 31);
        den_lo <<= 1;
        shift++;
    }

    u32 bit_lo, bit_hi;
    if (shift >= 32) {
        bit_hi = 1U << (shift & 31);
        bit_lo = 0;
    } else {
        bit_lo = 1U << shift;
        bit_hi = 0;
    }

    u32 q_lo = 0, q_hi = 0;
    while (bit_lo != 0 || bit_hi != 0) {
        if (den_hi < num_hi || (den_hi == num_hi && den_lo <= num_lo)) {
            u32 borrow = (num_lo < den_lo) ? 1U : 0U;
            num_lo -= den_lo;
            num_hi = (num_hi - den_hi) - borrow;
            q_lo |= bit_lo;
            q_hi |= bit_hi;
        }
        bit_lo = (bit_lo >> 1) | (bit_hi << 31);
        bit_hi >>= 1;
        den_lo = (den_lo >> 1) | (den_hi << 31);
        den_hi >>= 1;
    }

    return ((u64)q_hi << 32) | (u64)q_lo;
}
