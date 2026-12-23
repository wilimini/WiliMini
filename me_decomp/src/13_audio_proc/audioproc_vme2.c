#include "me_types.h"

extern void me_vme_bus_enable(void);
extern void me_vme_bus_disable(void);
extern void vme_load_microcode(const void *ucode);
extern void jpeg_csc_helper_209b4(void);
extern void jpeg_csc_helper_209d0(void);
extern void vme_cmd_18_sync(void);
extern void vme_dma_load_a(const void *src, u32 vme_addr, u32 size);
extern void vme_dma_2d_a(const void *src, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5, u32 a6, u32 a7);
extern void *me_memset_fast(void *dst, u8 val, u32 n);

void audioproc_vme_decim4_run(s32 n, s32 taps, s32 vme_off, s32 phase);
void audioproc_vme_decim2_run(s32 n, s32 taps, s32 vme_off, s32 phase);
void audioproc_vme_set_s2m_len(s32 n);
void audioproc_vme_set_decim4_cfg(s32 n, s32 p);
void audioproc_vme_set_decim2_cfg(s32 n, s32 p, s32 coef_off);
void audioproc_vme_set_decim_bank0(s32 n, s32 dst, s32 taps);
void audioproc_vme_set_decim_bank1(s32 n, s32 dst, s32 taps);
void audioproc_vme_set_decim_bank2(s32 n, s32 dst, s32 taps);
void audioproc_vme_set_decim_bank3(s32 n, s32 dst, s32 taps);

/* @target 0x88377cc4 0xa0 audioproc_vme_cfg_corr_phase2 */
void audioproc_vme_cfg_corr_phase2(s32 src, s32 dst, s32 cnt) {
    u32 c = (u32)cnt + 0xffffU;
    u32 d = (u32)dst - 0x7bfa0000U;
    *(volatile u32 *)0x440f8000 = 0x03008000U;
    *(volatile u32 *)0x440f8004 = 0x03808000U;
    *(volatile u32 *)0x440f8008 = 0x02008000U;
    *(volatile u32 *)0x440f800c = 0x02808000U;
    *(volatile u32 *)0x440f809c = (u32)src - 0x7bffffffU; *(volatile u32 *)0x440f80a0 = c;
    *(volatile u32 *)0x440f80b4 = d;                      *(volatile u32 *)0x440f80b8 = c;
    *(volatile u32 *)0x440f80e4 = (u32)src - 0x7bffffffU; *(volatile u32 *)0x440f80e8 = c;
    *(volatile u32 *)0x440f80fc = d;                      *(volatile u32 *)0x440f8100 = c;
    *(volatile u32 *)0x440f812c = (u32)src - 0x7c000000U; *(volatile u32 *)0x440f8130 = c;
    *(volatile u32 *)0x440f8144 = d;                      *(volatile u32 *)0x440f8148 = c;
    *(volatile u32 *)0x440f8174 = (u32)src - 0x7c000000U; *(volatile u32 *)0x440f8178 = c;
    *(volatile u32 *)0x440f818c = d;                      *(volatile u32 *)0x440f8190 = c;
}

/* @target 0x88377d64 0xa0 audioproc_vme_cfg_corr_phase3 */
void audioproc_vme_cfg_corr_phase3(s32 src, s32 dst, s32 cnt) {
    u32 c = (u32)cnt + 0xffffU;
    u32 d = (u32)dst - 0x7bfa0000U;
    u32 s1 = (u32)src - 0x7bffffffU;
    *(volatile u32 *)0x440f8000 = 0x03808000U;
    *(volatile u32 *)0x440f8004 = 0x02008000U;
    *(volatile u32 *)0x440f8008 = 0x02808000U;
    *(volatile u32 *)0x440f800c = 0x03008000U;
    *(volatile u32 *)0x440f809c = s1;                     *(volatile u32 *)0x440f80a0 = c;
    *(volatile u32 *)0x440f80b4 = d;                      *(volatile u32 *)0x440f80b8 = c;
    *(volatile u32 *)0x440f80e4 = s1;                     *(volatile u32 *)0x440f80e8 = c;
    *(volatile u32 *)0x440f80fc = d;                      *(volatile u32 *)0x440f8100 = c;
    *(volatile u32 *)0x440f812c = s1;                     *(volatile u32 *)0x440f8130 = c;
    *(volatile u32 *)0x440f8144 = d;                      *(volatile u32 *)0x440f8148 = c;
    *(volatile u32 *)0x440f8174 = (u32)src - 0x7c000000U; *(volatile u32 *)0x440f8178 = c;
    *(volatile u32 *)0x440f818c = d;                      *(volatile u32 *)0x440f8190 = c;
}

/* @target 0x88377e04 0x128 audioproc_vme_load_tables */
void audioproc_vme_load_tables(void) {
    *(volatile u32 *)0x4402080c = 1; *(volatile u32 *)0x4402280c = 1;
    *(volatile u32 *)0x4402480c = 0; *(volatile u32 *)0x4402680c = 0;
    *(volatile u32 *)0x44020810 = 1; *(volatile u32 *)0x44022810 = 1;
    *(volatile u32 *)0x44024810 = 1; *(volatile u32 *)0x44026810 = 1;
    vme_dma_load_a((const void *)0x003c7de4, 0x8205, 0x205); jpeg_csc_helper_209b4();
    vme_dma_2d_a((const void *)0x003c6d54, 0x82ff, 0x3c0, 1, 0, 0x800, 1, 4); jpeg_csc_helper_209b4();
    vme_dma_2d_a((const void *)0x003c7ce4, 0x82ef, 0x20,  1, 0, 0x800, 1, 4); jpeg_csc_helper_209b4();
    vme_dma_2d_a((const void *)0x003c7d64, 0x82f7, 0x20,  1, 0, 0x800, 1, 4); jpeg_csc_helper_209b4();
    vme_dma_2d_a((const void *)0x003c7c54, 0x82e6, 0x24,  1, 0, 0x800, 1, 4); jpeg_csc_helper_209b4();
}

/* @target 0x88377f2c 0x68 audioproc_vme_zero_head */
void audioproc_vme_zero_head(void) {
    s32 i;
    for (i = 1; i <= 5; i++) {
        ((volatile u32 *)0x44020000)[i] = 0;
        ((volatile u32 *)0x44022000)[i] = 0;
        ((volatile u32 *)0x44024000)[i] = 0;
        ((volatile u32 *)0x44026000)[i] = 0;
    }
}

/* @target 0x88377f94 0x24 audioproc_decim_init */
void audioproc_decim_init(u32 *filt, s32 taps) {
    filt[0x23] = (u32)taps;
    me_memset_fast(filt, 0, (u32)(taps << 2));
}

/* @target 0x88377fb8 0x58 audioproc_vme_stereo_to_mono */
void audioproc_vme_stereo_to_mono(s32 n) {
    me_vme_bus_enable();
    vme_load_microcode((const void *)0x003c8654);
    jpeg_csc_helper_209b4();
    audioproc_vme_set_s2m_len(n >> 2);
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();
    me_vme_bus_disable();
}

/* @target 0x88378010 0x250 audioproc_decim_filter */
void audioproc_decim_filter(u32 *filt, s32 n, s32 decim, u32 out_pos) {
    s32 pad = (decim == 2) ? 2 : 0;
    s32 taps = (s32)filt[0x23];
    s32 n4 = taps / 4;
    s32 i;

    for (i = 0; i < n4; i++) {
        ((volatile u32 *)0x44000000)[pad + i] = filt[i * 4 + 0];
        ((volatile u32 *)0x44002000)[pad + i] = filt[i * 4 + 1];
        ((volatile u32 *)0x44004000)[pad + i] = filt[i * 4 + 2];
        ((volatile u32 *)0x44006000)[pad + i] = filt[i * 4 + 3];
    }
    ((volatile u32 *)0x44000000)[pad + n4] = filt[taps - 3];
    ((volatile u32 *)0x44002000)[pad + n4] = filt[taps - 2];

    s32 src_base = pad + n / 4;
    for (i = 0; i < taps - 1; i += 4) {
        s32 idx = src_base + (i >> 2);
        filt[i + 0] = ((volatile u32 *)0x44000000)[idx];
        filt[i + 1] = ((volatile u32 *)0x44002000)[idx];
    }
    for (i = 2; i < taps - 1; i += 4) {
        s32 idx = src_base + (i >> 2);
        filt[i + 0] = ((volatile u32 *)0x44004000)[idx];
        filt[i + 1] = ((volatile u32 *)0x44006000)[idx];
    }

    me_vme_bus_enable();
    if (decim == 2) audioproc_vme_decim2_run(n, (s32)filt[0x23], ((s32)out_pos >> 2) + 0x600, (s32)(out_pos & 3U));
    else            audioproc_vme_decim4_run(n, (s32)filt[0x23], ((s32)out_pos >> 2) + 0x600, (s32)(out_pos & 3U));
    me_vme_bus_disable();
}

static void run_bank(s32 b, s32 cnt, s32 dst, s32 taps) {
    if (b == 0) audioproc_vme_set_decim_bank0(cnt, dst, taps);
    else if (b == 1) audioproc_vme_set_decim_bank1(cnt, dst, taps);
    else if (b == 2) audioproc_vme_set_decim_bank2(cnt, dst, taps);
    else audioproc_vme_set_decim_bank3(cnt, dst, taps);
}

/* @target 0x88378260 0x3e4 audioproc_vme_decim4_run */
void audioproc_vme_decim4_run(s32 n, s32 taps, s32 vme_off, s32 phase) {
    s32 cnt = n >> 4;
    s32 t4 = taps >> 2;
    s32 i;
    for (i = 0; i < 4; i++) {
        vme_load_microcode((const void *)0x003c87f8);
        jpeg_csc_helper_209b4();
        audioproc_vme_set_decim4_cfg(n, i);
        s32 b = (phase + i) & 3;
        s32 off = vme_off + ((phase + i) >> 2);
        run_bank(b, cnt, off, t4);
        if (i > 0) jpeg_csc_helper_209d0();
        vme_cmd_18_sync();
    }
    jpeg_csc_helper_209d0();
}

/* @target 0x88378644 0x424 audioproc_vme_decim2_run */
void audioproc_vme_decim2_run(s32 n, s32 taps, s32 vme_off, s32 phase) {
    static const s32 seq[4][4][3] = {
        { {0, 0x2ef, 0}, {1, 0x2ef, 2}, {0, 0x2f7, 1}, {1, 0x2f7, 3} },
        { {0, 0x2f7, 2}, {0, 0x2ef, 1}, {1, 0x2f7, 4}, {1, 0x2ef, 3} },
        { {0, 0x2ef, 2}, {0, 0x2f7, 3}, {1, 0x2ef, 4}, {1, 0x2f7, 5} },
        { {0, 0x2f7, 4}, {0, 0x2ef, 3}, {1, 0x2f7, 6}, {1, 0x2ef, 5} },
    };
    s32 cnt = n >> 3;
    s32 t4 = (taps >> 2) + 1;
    s32 p = phase & 3;
    s32 i;
    for (i = 0; i < 4; i++) {
        vme_load_microcode((const void *)0x003c899c);
        jpeg_csc_helper_209b4();
        audioproc_vme_set_decim2_cfg(n, seq[p][i][0], seq[p][i][1]);
        s32 code = seq[p][i][2];
        run_bank(code & 3, cnt, vme_off + (code >> 2), t4);
        if (i > 0) jpeg_csc_helper_209d0();
        vme_cmd_18_sync();
    }
    jpeg_csc_helper_209d0();
}

/* @target 0x88378a68 0x2c audioproc_vme_set_s2m_len */
void audioproc_vme_set_s2m_len(s32 n) {
    u32 v = (u32)n + 0x17fffU;
    *(volatile u32 *)0x440f808c = v;
    *(volatile u32 *)0x440f80a4 = v;
    *(volatile u32 *)0x440f80bc = v;
    *(volatile u32 *)0x440f8134 = v;
    *(volatile u32 *)0x440f814c = v;
}

/* @target 0x88378a94 0x54 audioproc_vme_set_decim4_cfg */
void audioproc_vme_set_decim4_cfg(s32 n, s32 p) {
    *(volatile u32 *)0x440f808c = (u32)(n / 16) + 0x18000U;
    *(volatile u32 *)0x440f80a4 = (u32)(n / 4) + 0x48000U;
    *(volatile u32 *)0x440f809c = (u32)p - 0x7a000000U;
}

/* @target 0x88378ae8 0x64 audioproc_vme_set_decim2_cfg */
void audioproc_vme_set_decim2_cfg(s32 n, s32 p, s32 coef_off) {
    *(volatile u32 *)0x440f808c = (u32)(n / 8) + 0x18000U;
    *(volatile u32 *)0x440f8084 = (u32)coef_off - 0x7c000000U;
    *(volatile u32 *)0x440f80a4 = (u32)(n / 4) + 0x28000U;
    *(volatile u32 *)0x440f809c = (u32)p - 0x79fffffeU;
}

/* @target 0x88378b4c 0x54 audioproc_vme_set_decim_bank0 */
void audioproc_vme_set_decim_bank0(s32 n, s32 dst, s32 taps) {
    *(volatile u32 *)0x440f8060 = 0x00600180U;
    *(volatile u32 *)0x440f8064 = 0x00600100U;
    *(volatile u32 *)0x440f8068 = 0x00600100U;
    *(volatile u32 *)0x440f80b4 = (u32)dst - 0x7df90000U;
    *(volatile u32 *)0x440f80b8 = (u32)taps + 0x10000U;
    *(volatile u32 *)0x440f80bc = (u32)n + 0x18000U;
    *(volatile u32 *)0x440f80c0 = 0;
}

/* @target 0x88378ba0 0x5c audioproc_vme_set_decim_bank1 */
void audioproc_vme_set_decim_bank1(s32 n, s32 dst, s32 taps) {
    *(volatile u32 *)0x440f8060 = 0x00600130U;
    *(volatile u32 *)0x440f8064 = 0x00600100U;
    *(volatile u32 *)0x440f8068 = 0x00600400U;
    *(volatile u32 *)0x440f80fc = (u32)dst - 0x7df90000U;
    *(volatile u32 *)0x440f8100 = (u32)taps + 0x10000U;
    *(volatile u32 *)0x440f8104 = (u32)n + 0x18000U;
    *(volatile u32 *)0x440f8108 = 0;
}

/* @target 0x88378bfc 0x54 audioproc_vme_set_decim_bank2 */
void audioproc_vme_set_decim_bank2(s32 n, s32 dst, s32 taps) {
    *(volatile u32 *)0x440f8060 = 0x00600108U;
    *(volatile u32 *)0x440f8064 = 0x00600100U;
    *(volatile u32 *)0x440f8068 = 0x00600100U;
    *(volatile u32 *)0x440f8144 = (u32)dst - 0x7df90000U;
    *(volatile u32 *)0x440f8148 = (u32)taps + 0x10000U;
    *(volatile u32 *)0x440f814c = (u32)n + 0x18000U;
    *(volatile u32 *)0x440f8150 = 0;
}

/* @target 0x88378c50 0x5c audioproc_vme_set_decim_bank3 */
void audioproc_vme_set_decim_bank3(s32 n, s32 dst, s32 taps) {
    *(volatile u32 *)0x440f8060 = 0x00600103U;
    *(volatile u32 *)0x440f8064 = 0x00600100U;
    *(volatile u32 *)0x440f8068 = 0x00600400U;
    *(volatile u32 *)0x440f818c = (u32)dst - 0x7df90000U;
    *(volatile u32 *)0x440f8190 = (u32)taps + 0x10000U;
    *(volatile u32 *)0x440f8194 = (u32)n + 0x18000U;
    *(volatile u32 *)0x440f8198 = 0;
}
