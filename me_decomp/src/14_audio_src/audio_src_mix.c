#include "me_types.h"

extern void *src_init_sub_b(void **p_mem, u32 *p_scratch, u32 nch);
extern u32   src_db_to_linear_q15(s16 db_centibels);
extern void  src_update_sub_a(u32 *st, u16 *hdr, u8 *in_params);
extern void  src_update_sub_b(u32 *st, u16 *hdr, u8 *in_params);
extern void  src_parse_ch_params(void *in_p, u8 *out_a, u8 *out_b); /* @ 0x88379fa0 */

void *src_init_sub_a(void **p_mem, u32 *p_scratch, u32 nch);

// @target 0x88378f00 0xec src_init_state
void *src_init_state(void **p_mem, u32 *p_scratch, u32 nch)
{
    u32 *st = (u32 *)*p_mem;
    *p_mem = (void *)(st + 9);
    st[0] = nch;
    *(u16 *)(st + 2) = 0;
    st[1] = (u32)src_init_sub_a(p_mem, p_scratch, nch);
    u16 *pa = (u16 *)*p_mem;
    *p_mem = (void *)(pa + nch * 8u);
    st[4] = (u32)pa;
    u32 i;
    for (i = 0; i < nch; i++) {
        pa[i * 8u] = 0;
    }
    *(u16 *)(st + 6) = 0;
    st[5] = (u32)src_init_sub_b(p_mem, p_scratch, nch);
    u16 *pb = (u16 *)*p_mem;
    *p_mem = (void *)(pb + nch * 4u);
    st[8] = (u32)pb;
    for (i = 0; i < nch; i++) {
        pb[i * 4u] = 0;
    }
    return st;
}

// @target 0x88379124 0x1c4 src_apply_params
void src_apply_params(u32 *st, const u16 *hdr, u8 *in_ch_params)
{
    u16 h0 = hdr[0];
    u16 h1 = hdr[1];
    u16 fa = 0, fb = 0;

    if ((s16)h1 < 0) {
        if ((h0 & 1u) != 0) {
            *(u16 *)(st + 2) |= 1u;
            *(u16 *)(st + 6) |= 1u;
        } else {
            *(u16 *)(st + 2) &= ~1u;
            *(u16 *)(st + 6) &= ~1u;
        }
        fa = 0x8000u;
        fb = 0x8000u;
    }
    if ((h1 & 0xc000u) != 0) {
        fa |= 0x4000u;
        fb |= 0x4000u;
    }
    if ((h1 & 1u) != 0) {
        fa |= 1u;
        *(u16 *)(st + 3) = (u16)src_db_to_linear_q15((s16)hdr[2]);
    }
    if ((h1 & 3u) != 0) {
        fb |= 1u;
        s32 sum = (s32)(s16)hdr[2] + (s32)(s16)hdr[3];
        if (sum < -32768) sum = -32768;
        if (sum > 32767)  sum = 32767;
        *(u16 *)(st + 7) = (u16)src_db_to_linear_q15((s16)sum);
    }

    *(u16 *)((u8 *)st + 10) = fa;
    *(u16 *)((u8 *)st + 26) = fb;

    u8 *pa = (u8 *)st[4];
    u8 *pb = (u8 *)st[8];
    u32 i;
    for (i = 0; i < st[0]; i++) {
        src_parse_ch_params(in_ch_params + i * 0x28u, pa + i * 0x10u, pb + i * 8u);
    }

    src_update_sub_a((u32 *)st[1], (u16 *)(st + 2), pa);
    src_update_sub_b((u32 *)st[5], (u16 *)(st + 6), pb);
}

// @target 0x883796d4 0x1b4 src_ramp_mac_s16
void src_ramp_mac_s16(const s16 *src, s16 *dst, u32 g_start, u32 g_end, u32 count)
{
    g_start &= 0xffffu;
    g_end &= 0xffffu;
    u32 step = 0;
    if (g_end > g_start) {
        step = ((g_end - g_start) / count) & 0xffffu;
        if (step == 0) step = 1;
    } else if (g_start > g_end) {
        step = ((g_start - g_end) / count) & 0xffffu;
        if (step == 0) step = 1;
    }

    u32 i;
    if (g_end > g_start) {
        for (i = 0; i < count; i++) {
            s32 s = (s32)dst[i] + (((s32)src[i] * (s32)g_start) >> 15);
            if (s < -32768) s = -32768;
            if (s > 32767)  s = 32767;
            dst[i] = (s16)s;
            if (g_start <= ((g_end - step) & 0xffffu)) {
                g_start = (g_start + step) & 0xffffu;
            }
        }
    } else if (g_start > g_end) {
        for (i = 0; i < count; i++) {
            s32 s = (s32)dst[i] + (((s32)src[i] * (s32)g_start) >> 15);
            if (s < -32768) s = -32768;
            if (s > 32767)  s = 32767;
            dst[i] = (s16)s;
            if (((g_end + step) & 0xffffu) <= g_start) {
                g_start = (g_start - step) & 0xffffu;
            }
        }
    } else {
        for (i = 0; i < count; i++) {
            s32 s = (s32)dst[i] + (((s32)src[i] * (s32)g_start) >> 15);
            if (s < -32768) s = -32768;
            if (s > 32767)  s = 32767;
            dst[i] = (s16)s;
        }
    }
}

// @target 0x88379888 0xc4 src_init_sub_a
void *src_init_sub_a(void **p_mem, u32 *p_scratch, u32 nch)
{
    u32 *st = (u32 *)*p_mem;
    u32 *ch = st + 4;
    *p_mem = (void *)(ch + nch * 9u);
    st[2] = (u32)ch;

    u32 sc = *p_scratch;
    u32 i;
    for (i = 0; i < nch; i++) {
        ch[1] = sc;
        ch[2] = sc + 0x32u;
        ch[3] = 0;
        ch[4] = 0;
        ch[5] = sc + 100u;
        ch[6] = sc + 0x96u;
        sc += 200u;
        ch += 9;
    }
    *p_scratch = sc;

    u32 *ptrs = (u32 *)sc;
    u32 *bufs = ptrs + nch;
    st[3] = (u32)ptrs;
    for (i = 0; i < nch; i++) {
        ptrs[i] = (u32)bufs;
        bufs += 0x1c;
    }
    *p_scratch = (u32)bufs;
    st[0] = nch;
    return st;
}

// @target 0x8837a6bc 0x9c src_crossfade_s16
void src_crossfade_s16(const s16 *in_b, const s16 *in_a, s16 *out, u32 count)
{
    u32 step = 0x8000u / count;
    u32 wa = (0x8000u - step) & 0xffffu;
    u32 wb = step;
    *out++ = *in_a++;
    const s16 *pb = in_b + 1;
    s32 rem = (s32)count - 2;
    do {
        s32 s = ((s32)wb * (s32)*pb++ + (s32)wa * (s32)*in_a++) >> 15;
        *out++ = (s16)s;
        wb += step;
        wa -= step;
        rem--;
    } while (rem != 0);
    *out = *pb;
}

// @target 0x8837a758 0x84 src_update_ch_param
void src_update_ch_param(const u16 *hdr, const u16 *in_p, u16 *dst_p)
{
    u16 h1 = in_p[1];
    if ((hdr[1] & 1u) != 0) {
        h1 |= 2u;
    }
    u16 flags = 0;
    if ((s16)h1 < 0) {
        flags = 0x8000u;
        dst_p[0] = in_p[0];
    }
    if ((h1 & 2u) != 0) {
        flags |= 1u;
        dst_p[3] = dst_p[2];
        s32 g = ((s32)((u32)hdr[2] * (u32)in_p[2])) >> 15;
        if (g < -32768) g = -32768;
        if (g > 32767)  g = 32767;
        dst_p[2] = (u16)(s16)g;
    }
    dst_p[1] = flags;
}
