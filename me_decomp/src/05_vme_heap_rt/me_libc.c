#include "me_types.h"

void *me_memcpy(void *dst, const void *src, usize n);
void *me_memset(void *dst, u32 word_val, usize n);

// @target 0x8832121c 0x5c me_memcpy_unaligned
void *me_memcpy_unaligned(void *dst, const void *src, s32 n)
{
    if ((((u32)dst | (u32)src | (u32)n) & 3u) == 0) {
        return me_memcpy(dst, src, (usize)n);
    }
    u8 *d = (u8 *)dst;
    const u8 *s = (const u8 *)src;
    while (n > 0) {
        *d++ = *s++;
        n--;
    }
    return dst;
}

// @target 0x88321278 0x54 me_memset_fast
void *me_memset_fast(void *dst, u32 c, usize n)
{
    if ((((u32)dst | (u32)n) & 3u) == 0) {
        c = (c & 0xffu) | ((c & 0xffu) << 8);
        c = (c & 0xffffu) | (c << 16);
        return me_memset(dst, c, n);
    }
    u8 *d = (u8 *)dst;
    while (n != 0) {
        *d++ = (u8)c;
        n--;
    }
    return dst;
}

// @target 0x883212cc 0x6c me_memcpy
void *me_memcpy(void *dst, const void *src, usize n)
{
    u8 *d = (u8 *)dst;
    const u8 *s = (const u8 *)src;
    n &= ~3u;
    if (n == 0) {
        return dst;
    }
    u8 *end = d + n;
    u32 rem = n & 0xcu;
    if (rem != 0) {
        u8 *rem_end = d + rem;
        do {
            *(u32 *)d = *(const u32 *)s;
            d += 4;
            s += 4;
        } while (d != rem_end);
        if (d == end) {
            return dst;
        }
    }
    do {
        u32 w0 = ((const u32 *)s)[0];
        u32 w1 = ((const u32 *)s)[1];
        u32 w2 = ((const u32 *)s)[2];
        u32 w3 = ((const u32 *)s)[3];
        ((u32 *)d)[0] = w0;
        ((u32 *)d)[1] = w1;
        ((u32 *)d)[2] = w2;
        ((u32 *)d)[3] = w3;
        s += 16;
        d += 16;
    } while (d != end);
    return dst;
}

// @target 0x88321338 0x3c me_memset
void *me_memset(void *dst, u32 word_val, usize n)
{
    u8 *d = (u8 *)dst;
    n &= ~3u;
    if (n == 0) {
        return dst;
    }
    u8 *end = d + n;
    if ((n & 4u) != 0) {
        *(u32 *)d = word_val;
        d += 4;
        if (d == end) {
            return dst;
        }
    }
    do {
        ((u32 *)d)[0] = word_val;
        ((u32 *)d)[1] = word_val;
        d += 8;
    } while (d != end);
    return dst;
}

// @target 0x88321374 0x38 me_strncmp_buggy
int me_strncmp_buggy(const char *s1, const char *s2, u32 n)
{
    if (n == 0) {
        return 0;
    }
    int c1 = *s1;
    int c2 = *s2;
    do {
        n--;
        if (c1 != c2) {
            return c1 - c2;
        }
        if (c1 == 0) {
            return 0;
        }
    } while (n != 0);
    return 0;
}
