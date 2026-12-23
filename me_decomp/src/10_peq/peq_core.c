#include "me_types.h"

extern int me_vme_bus_enable(void);
extern int me_vme_bus_disable(void);
extern void vme_set_ctrl_1c(u32 val);
extern void vme_clear_ctrl_1c(void);
extern void vme_cmd_21(u32 dst, u32 count);
extern void vme_dma_2d_a(u32 addr, u32 vme_dst, u32 w, u32 h, u32 s, u32 p5, u32 p6, u32 c2);
extern void vme_dma_2d_c(u32 addr, u32 vme_dst, u32 w, u32 h, u32 s, u32 p5, u32 p6, u32 c2);
extern void vme_dma_load_a(u32 addr, u32 vme_dst, u32 count);
extern void vme_dma_load_b(u32 addr, u32 vme_dst, u32 count);
extern void vme_load_microcode(u32 addr);
extern void vme_cmd_18_sync(void);
extern void vme_cmd_03_start(void);
extern void vme_wait_dma(void); /* @ 0x883209b4 */
extern void vme_wait_dsp(void); /* @ 0x883209d0 */
extern void me_dcache_writeback_range(void *addr, u32 size);
extern int  me_dcache_invalidate_range(void *addr, u32 size);

extern const u8 *g_peq_band_tables[]; /* @ 0x003cf2cc */
extern void peq_vme_run_80(void *work); /* @ 0x8834d160 */

#define VME_DSP(off) MMIO32(0x440f8000u + (off))

typedef void (*PeqVmeRunner)(void *work);

void peq_vme_run_240(void *work);
void peq_vme_run_1ea(void *work);
void peq_vme_run_3d4(void *work);
void peq_vme_run_400(void *work);

// @target 0x8834cb80 0x2a8 me_cmd_peq_set_bands
s32 me_cmd_peq_set_bands(void *work_raw, u32 nsamples, u32 gain,
                         u32 p4, u32 p5, u32 band_mask)
{
    if (work_raw == NULL) {
        return -2;
    }
    u32 *w = (u32 *)(((u32)work_raw + 63u) & ~63u);
    if (w[0x74] != 0x5f514550u || w[0x82] != 0x6b726f57u) {
        return -2;
    }
    u32 st = w[0x75];
    u32 next_st;
    if (st < 4u) {
        if (st < 2u) return -3;
        next_st = 3;
    } else {
        if (st != 4u) return -3;
        next_st = 4;
    }
    w[0x75] = 2;

    PeqVmeRunner fn;
    u32 chunk;
    switch (nsamples) {
    case 0x80:
    case 0x100: chunk = 0x80;  fn = peq_vme_run_80;  break;
    case 0x1ea: chunk = 0x1ea; fn = peq_vme_run_1ea; break;
    case 0x240:
    case 0x480: chunk = 0x240; fn = peq_vme_run_240; break;
    case 0x3d4: chunk = 0x3d4; fn = peq_vme_run_3d4; break;
    case 0x400:
    case 0x800: chunk = 0x400; fn = peq_vme_run_400; break;
    default: return -1;
    }

    w[0x7c] = chunk;
    w[0x7d] = (u32)fn;
    w[0x7b] = nsamples;
    w[0x7a] = 0;

    const u8 *tbl0 = g_peq_band_tables[0];
    if (tbl0 == NULL || tbl0[0] != 0) {
        return -5;
    }

    w[0x7e] = p4;
    w[0x7f] = p5;
    w[0] = gain;

    u32 *dst = w;
    u32 band_off = 0;
    int i;
    for (i = 0; i < 7; i++) {
        u32 sel = band_mask & 0xfu;
        band_mask >>= 4;
        if (sel > 6u) {
            return -8;
        }
        const u8 *tbl = g_peq_band_tables[w[0x7a]];
        u32 off = sel * 0x14u + band_off;
        band_off += 0x8cu;
        dst[3] = 0;
        dst[4] = 0;
        dst[5] = *(const u32 *)(tbl + off + 4);
        dst[6] = *(const u32 *)(tbl + off + 8);
        dst[7] = *(const u32 *)(tbl + off + 12);
        dst[8] = 0;
        dst[9] = *(const u32 *)(tbl + off + 16);
        dst[10] = *(const u32 *)(tbl + off + 20);
        dst += 8;
    }
    if (band_mask != 0) {
        return -8;
    }

    u32 shift = (w[0x76] == 2u) ? 0x0fu : 0x17u;
    w[0x70] = shift + 0x2200c40u;
    w[0x71] = shift + 0x2a00c40u;
    w[0x72] = shift + 0x3200c40u;
    w[0x73] = shift + 0x3a00c40u;
    me_dcache_writeback_range(w, 0xec);
    w[0x75] = next_st;
    return 0;
}

// @target 0x8834ce28 0x338 peq_stage2_process
s32 peq_stage2_process(void *work_raw, u8 *in_buf, u8 *out_buf)
{
    if (work_raw == NULL) {
        return -2;
    }
    u8 *w = (u8 *)(((u32)work_raw + 63u) & ~63u);
    if (*(u32 *)(w + 0x1d0) != 0x5f514550u || *(u32 *)(w + 0x208) != 0x6b726f57u) {
        return -2;
    }
    u32 st = *(u32 *)(w + 0x1d4);
    u32 chunk = *(u32 *)(w + 0x1f0);
    if (st == 3u) {
        vme_set_ctrl_1c(2);
        vme_cmd_21(chunk >> 1, 0x17);
        *(u32 *)(w + 0x200) = *(u32 *)(w + 0x1f8);
        *(u32 *)(w + 0x204) = *(u32 *)(w + 0x1fc);
        *(u32 *)(w + 0x1d4) = 4;
        vme_wait_dma();
        vme_clear_ctrl_1c();
    } else if (st == 4u) {
        vme_dma_2d_a((u32)(w + 0x100), chunk >> 1, 0x2e, 1, 0, 1, 0x800, 0x17);
    } else {
        return -3;
    }

    vme_wait_dma();
    vme_dma_load_a((u32)w, 0x8000, 0x3b);
    u32 total = *(u32 *)(w + 0x1ec);
    u32 in_step = *(u32 *)(w + 0x1d8) * *(u32 *)(w + 0x1e0);
    u32 out_step = *(u32 *)(w + 0x1dc) * *(u32 *)(w + 0x1e4);
    me_dcache_invalidate_range(out_buf, total * out_step);

    PeqVmeRunner runner = (PeqVmeRunner)*(u32 *)(w + 0x1f4);
    s32 rem;
    for (rem = (s32)total; rem != 0; rem -= (s32)chunk) {
        *(u32 *)(w + 0x200) = *(u32 *)(w + 0x1f8);
        *(u32 *)(w + 0x204) = *(u32 *)(w + 0x1fc);
        vme_wait_dma();
        vme_dma_load_a((u32)in_buf, 0, (chunk * in_step) >> 2);
        vme_wait_dma();
        runner(w);
        vme_dma_load_b((u32)out_buf, 0, (chunk * out_step) >> 2);
        in_buf += chunk * in_step;
        out_buf += chunk * out_step;
    }
    vme_wait_dma();
    vme_dma_2d_c((u32)(w + 0x100), chunk >> 1, 0x2e, 1, 0, 1, 0x800, 0x17);
    vme_wait_dma();
    return 0;
}

static inline void peq_vme_run_common(u8 *w, u32 uc0, u32 uc1, u32 uc2,
                                      u32 uc3, u32 uc4, u32 loop_base)
{
    me_vme_bus_enable();
    vme_load_microcode(uc0);
    vme_wait_dma();
    VME_DSP(0x00) = *(u32 *)(w + 0x1c0);
    VME_DSP(0x04) = *(u32 *)(w + 0x1c4);
    VME_DSP(0x08) = *(u32 *)(w + 0x1c8);
    VME_DSP(0x0c) = *(u32 *)(w + 0x1cc);
    vme_cmd_18_sync();
    vme_load_microcode(uc1);
    vme_wait_dsp();
    vme_wait_dma();
    vme_cmd_18_sync();
    vme_load_microcode(uc2);
    vme_wait_dsp();
    vme_wait_dma();
    vme_cmd_18_sync();

    int band;
    for (band = 0; band < 6; band++) {
        u32 b_off = (u32)(0x0b + band * 8);
        u32 l_val = loop_base - (u32)(band * 3);
        vme_cmd_03_start();
        VME_DSP(0x84) = 0x84000000u | b_off;
        VME_DSP(0x9c) = 0x86000000u | l_val;
        VME_DSP(0xb4) = 0x82060000u | (l_val + 2u);
        VME_DSP(0xe4) = 0x86000000u | l_val;
        VME_DSP(0xfc) = 0x82060000u | (l_val + 2u);
        vme_wait_dsp();
        vme_cmd_18_sync();
    }

    vme_load_microcode(uc4);
    s32 sh = (*(u32 *)(w + 0x1dc) == 2u) ? (0x1f - *(s32 *)(w + 0x204))
                                         : (0x17 - *(s32 *)(w + 0x204));
    vme_wait_dma();
    VME_DSP(0x0c) = (u32)sh + 0x2a00c40u;
    VME_DSP(0x08) = (u32)sh + 0x2200c40u;
    vme_wait_dsp();
    MMIO32(0x44020004) = *(u32 *)(w + 0x200);
    vme_cmd_18_sync();
    vme_load_microcode(uc3);
    vme_wait_dsp();
    vme_wait_dma();
    vme_cmd_18_sync();
    vme_wait_dsp();
    me_vme_bus_disable();
}

// @target 0x8834d430 0x2d0 peq_vme_run_240
void peq_vme_run_240(void *work)
{
    peq_vme_run_common((u8 *)work, 0x003bdc40u, 0x003bde00u, 0x003bdfc0u,
                       0x003be180u, 0x003be340u, 0x12fu);
}

// @target 0x8834d700 0x2d0 peq_vme_run_1ea
void peq_vme_run_1ea(void *work)
{
    peq_vme_run_common((u8 *)work, 0x003be500u, 0x003be6c0u, 0x003be880u,
                       0x003bea40u, 0x003bec00u, 0x104u);
}

// @target 0x8834d9d0 0x2d0 peq_vme_run_3d4
void peq_vme_run_3d4(void *work)
{
    peq_vme_run_common((u8 *)work, 0x003bedc0u, 0x003bef80u, 0x003bf140u,
                       0x003bf300u, 0x003bf4c0u, 0x1f9u);
}

// @target 0x8834dca0 0x2d0 peq_vme_run_400
void peq_vme_run_400(void *work)
{
    peq_vme_run_common((u8 *)work, 0x003bf680u, 0x003bf840u, 0x003bfa00u,
                       0x003bfbc0u, 0x003bfd80u, 0x20fu);
}
