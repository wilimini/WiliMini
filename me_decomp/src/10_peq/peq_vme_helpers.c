#include "me_types.h"

extern int me_dcache_invalidate_range(void *addr, u32 size);
extern void peq_vme_run_chunk(u32 count, void *out_buf, void *in_buf, u32 *st); /* @ 0x8834e1f8 */

extern u32 g_peq_hw_caps;             /* @ 0x003cf2c8 */
extern u32 g_peq_default_params[4];   /* @ 0x003bff48..0x003bff54 */
extern void *g_peq_rate_tbl_a[10];    /* @ 0x003bff58 */
extern u32   g_peq_rate_tbl_b[10];    /* @ 0x003bff80 */

#define VME_DSP(off) MMIO32(0x440f8000u + (off))

// @target 0x8834ca80 0x100 me_cmd_peq_init
s32 me_cmd_peq_init(void *work_raw, u32 in_bits, u32 out_bits)
{
    if (work_raw == NULL) {
        return -2;
    }
    u8 *work = (u8 *)(((u32)work_raw + 63u) & ~63u);
    *(u32 *)(work + 0x1e4) = 2;
    *(u32 *)(work + 0x1e0) = 2;
    *(u32 *)(work + 0x1d4) = 1;
    *(u32 *)(work + 0x1d0) = 0x5f514550u; /* "PEQ_" */
    *(u32 *)(work + 0x208) = 0x6b726f57u; /* "Work" */

    if (in_bits != 16u && in_bits != 32u) {
        return -4;
    }
    *(u32 *)(work + 0x1d8) = in_bits >> 3;

    if (out_bits != 16u && out_bits != 32u) {
        return -4;
    }
    *(u32 *)(work + 0x1dc) = out_bits >> 3;

    u32 caps = g_peq_hw_caps;
    if ((caps & 0xff00000fu) != 0 || (caps & 0xf0u) != 0x20u || (caps & 0xffff00u) != 0x400u) {
        return -5;
    }

    me_dcache_invalidate_range(work + 0x100, 0xb8);
    *(u32 *)(work + 0x1d4) = 2;
    return 0;
}

// @target 0x8834df70 0x1b0 me_cmd_peq_reset
s32 me_cmd_peq_reset(u32 *st, u32 nsamples, u32 sample_rate)
{
    if (st == NULL) {
        return -2;
    }
    st[0] = 1;
    st[3] = 2;
    st[2] = 2;
    if ((nsamples & 7u) != 0 || nsamples > 2048u || nsamples < 8u) {
        return -1;
    }
    if (nsamples < 1024u) {
        st[8] = nsamples;
        st[7] = nsamples;
    } else {
        st[7] = nsamples;
        st[8] = 1024u;
    }

    u32 idx;
    switch (sample_rate) {
    case 8000:  idx = 0; break;
    case 11025: idx = 1; break;
    case 12000: idx = 2; break;
    case 16000: idx = 3; break;
    case 22050: idx = 4; break;
    case 24000: idx = 5; break;
    case 32000: idx = 6; break;
    case 44100: idx = 7; break;
    case 48000: idx = 8; break;
    case 96000: idx = 9; break;
    default: return -4;
    }

    st[6] = idx;
    st[0] = 3;
    st[9] = 0x7fffffu;
    st[10] = 0x7f64efu;
    st[11] = 2;
    st[12] = (u32)g_peq_rate_tbl_a[idx];
    st[13] = g_peq_rate_tbl_b[idx];
    st[14] = g_peq_default_params[0];
    st[15] = g_peq_default_params[1];
    st[16] = g_peq_default_params[2];
    st[17] = g_peq_default_params[3];
    st[1] = 0;
    return 0;
}

// @target 0x8834e120 0xd0 peq_stage1_process
s32 peq_stage1_process(u32 *st, u8 *in_buf, u8 *out_buf)
{
    if (st == NULL) {
        return -2;
    }
    u32 state = st[0];
    if (state < 3u || state >= 5u) {
        return -5;
    }
    s32 rem = (s32)st[7];
    while (rem > 0) {
        u32 chunk = (rem < 1024) ? (u32)rem : st[8];
        peq_vme_run_chunk(chunk, out_buf, in_buf, st);
        rem -= (s32)st[8];
        out_buf += chunk * 4u;
        in_buf += chunk * 4u;
    }
    st[0] = 4;
    return 0;
}

// @target 0x8834ec6c 0x2c peq_vme_set_dma_addrs
void peq_vme_set_dma_addrs(u32 base)
{
    VME_DSP(0x00) = base + 0x40200c40u;
    VME_DSP(0x04) = base + 0x50200c40u;
}

// @target 0x8834ec98 0x40 peq_vme_set_loops_half8
void peq_vme_set_loops_half8(s32 n)
{
    u32 v = (u32)(n / 2) + 0xffffu;
    VME_DSP(0x0a0) = v; VME_DSP(0x0b8) = v;
    VME_DSP(0x0e8) = v; VME_DSP(0x100) = v;
    VME_DSP(0x130) = v; VME_DSP(0x148) = v;
    VME_DSP(0x178) = v; VME_DSP(0x190) = v;
}

// @target 0x8834ecd8 0x50 peq_vme_set_loops_half_alt
void peq_vme_set_loops_half_alt(s32 n)
{
    s32 h = n / 2;
    u32 v1 = (u32)h + 0xffffu;
    u32 v2 = (u32)(h * 2) + 0x1fffeu;
    VME_DSP(0x0b8) = v2; VME_DSP(0x0a0) = v1;
    VME_DSP(0x0e8) = v1; VME_DSP(0x100) = v2;
    VME_DSP(0x130) = v1; VME_DSP(0x148) = v2;
    VME_DSP(0x178) = v1; VME_DSP(0x190) = v2;
}

// @target 0x8834ed28 0x38 peq_vme_set_loops_2x4
void peq_vme_set_loops_2x4(s32 n)
{
    u32 v = (u32)((n / 2) * 2) + 0x1fffeu;
    VME_DSP(0x0b8) = v; VME_DSP(0x100) = v;
    VME_DSP(0x130) = v; VME_DSP(0x178) = v;
}

// @target 0x8834ed60 0x24 peq_vme_set_loops_1x4a
void peq_vme_set_loops_1x4a(s32 n)
{
    u32 v = (u32)n + 0xffffu;
    VME_DSP(0x0a0) = v; VME_DSP(0x0b8) = v;
    VME_DSP(0x0e8) = v; VME_DSP(0x100) = v;
}

// @target 0x8834ed84 0x20 peq_vme_set_loops_1x3
void peq_vme_set_loops_1x3(s32 n)
{
    u32 v = (u32)n + 0xffffu;
    VME_DSP(0x0a0) = v; VME_DSP(0x0e8) = v; VME_DSP(0x148) = v;
}

// @target 0x8834eda4 0x40 peq_vme_set_loops_div8_a
void peq_vme_set_loops_div8_a(s32 n)
{
    s32 q = n / 8;
    VME_DSP(0x0b8) = (u32)(q * 3) + 0x2fffdu;
    VME_DSP(0x130) = (u32)q + 0xffffu;
}

// @target 0x8834ede4 0x2c peq_vme_set_loops_div8_b
void peq_vme_set_loops_div8_b(s32 n)
{
    u32 v = (u32)(n / 8) + 0xffffu;
    VME_DSP(0x130) = v; VME_DSP(0x148) = v;
}

// @target 0x8834ee10 0x40 peq_vme_set_loops_div8_c
void peq_vme_set_loops_div8_c(s32 n)
{
    s32 q = n / 8;
    VME_DSP(0x0a0) = (u32)(q * 3) + 0x2fffdu;
    VME_DSP(0x148) = (u32)q + 0xffffu;
}

// @target 0x8834ee50 0x44 peq_vme_set_loops_div8_d
void peq_vme_set_loops_div8_d(s32 n)
{
    s32 q = n / 8;
    u32 v3 = (u32)(q * 3) + 0x2fffdu;
    VME_DSP(0x0a0) = v3; VME_DSP(0x0b8) = v3;
    VME_DSP(0x130) = (u32)q + 0xffffu;
}

// @target 0x8834ee94 0x40 peq_vme_set_loops_div8_e
void peq_vme_set_loops_div8_e(s32 n)
{
    s32 q = n / 8;
    VME_DSP(0x0b8) = (u32)(q * 3) + 0x2fffdu;
    VME_DSP(0x130) = (u32)q + 0xffffu;
}

// @target 0x8834eed4 0x4c peq_vme_set_loops_div8_f
void peq_vme_set_loops_div8_f(s32 n)
{
    s32 q = n / 8;
    u32 v1 = (u32)q + 0x17fffu;
    VME_DSP(0x08c) = v1;
    VME_DSP(0x0a4) = (u32)(q * 3) + 0x37ffdu;
    VME_DSP(0x134) = v1;
    VME_DSP(0x14c) = v1;
}

// @target 0x8834ef20 0x2c peq_vme_set_loops_div8_g
void peq_vme_set_loops_div8_g(s32 n)
{
    u32 v = (u32)(n / 8) + 0xffffu;
    VME_DSP(0x130) = v; VME_DSP(0x190) = v;
}

// @target 0x8834ef4c 0x2c peq_vme_set_loops_div8_h
void peq_vme_set_loops_div8_h(s32 n)
{
    u32 v = (u32)(n / 8) + 0xffffu;
    VME_DSP(0x178) = v; VME_DSP(0x190) = v;
}

// @target 0x8834ef78 0x30 peq_vme_set_loops_div8_i
void peq_vme_set_loops_div8_i(s32 n)
{
    u32 v = (u32)(n / 8) + 0xffffu;
    VME_DSP(0x130) = v; VME_DSP(0x178) = v; VME_DSP(0x190) = v;
}

// @target 0x8834efa8 0x2c peq_vme_set_loops_div8_j
void peq_vme_set_loops_div8_j(s32 n)
{
    u32 v = (u32)(n / 8) + 0xffffu;
    VME_DSP(0x178) = v; VME_DSP(0x190) = v;
}

// @target 0x8834efd4 0x30 peq_vme_set_loops_div8_k
void peq_vme_set_loops_div8_k(s32 n)
{
    u32 v = (u32)(n / 8) + 0xffffu;
    VME_DSP(0x130) = v; VME_DSP(0x148) = v; VME_DSP(0x178) = v;
}

// @target 0x8834f004 0x30 peq_vme_set_loops_div8_l
void peq_vme_set_loops_div8_l(s32 n)
{
    u32 v = (u32)(n / 8) + 0xffffu;
    VME_DSP(0x130) = v; VME_DSP(0x178) = v; VME_DSP(0x190) = v;
}

// @target 0x8834f034 0x4c peq_vme_set_loops_div8_m
void peq_vme_set_loops_div8_m(s32 n)
{
    s32 q = n / 8;
    u32 v8 = (u32)(q * 8) + 0x87ff8u;
    VME_DSP(0x0a4) = v8; VME_DSP(0x0bc) = v8;
    VME_DSP(0x0ec) = v8; VME_DSP(0x104) = v8;
    VME_DSP(0x17c) = (u32)q + 0x17fffu;
}

// @target 0x8834f080 0x24 peq_vme_set_loops_1x4b
void peq_vme_set_loops_1x4b(s32 n)
{
    u32 v = (u32)n + 0xffffu;
    VME_DSP(0x0a0) = v; VME_DSP(0x0b8) = v;
    VME_DSP(0x0e8) = v; VME_DSP(0x100) = v;
}

// @target 0x8834f0a4 0x24 peq_vme_set_loops_1x4c
void peq_vme_set_loops_1x4c(s32 n)
{
    u32 v = (u32)n + 0xffffu;
    VME_DSP(0x0a0) = v; VME_DSP(0x0b8) = v;
    VME_DSP(0x0e8) = v; VME_DSP(0x100) = v;
}
