#include "me_types.h"

extern void me_dcache_writeback_range(void *addr, u32 size);
extern void me_dcache_invalidate_range(void *addr, u32 size);
extern void vme_load_microcode(const void *ucode);
extern void vme_cmd_02(void);
extern void vme_cmd_18_sync(void);
extern void vme_cmd_21(u32 addr, u32 len);
extern void vme_dma_load_a(const void *src, u32 vme_addr, u32 len);
extern void vme_dma_load_b(void *dst, u32 vme_addr, u32 len);
extern void jpeg_csc_helper_209b4(void);
extern void jpeg_csc_helper_209d0(void);
extern void jpeg_csc_fn_1ed98(void *base, s32 nmemb, s32 size, s32 (*cmp)(const void *, const void *));
extern s32 jpeg_csc_dispatch_1f79c(s32 a, s32 b, s32 c, s32 d, s32 e);

extern u32 aac_fn_07000(u32 lo, s32 hi, u32 shift);
extern s32 aac_fn_0f1fc(u32 sr, s32 *idx_out);
extern s32 aac_fn_19a50(s32 val, s32 exp, s32 *out_exp);
extern u32 aac_fn_19c44(s32 val, s32 in_exp, u32 frac_bits);
extern void aac_vme_hw_19d94(u32 sbr_state);

extern const u32 g_sbr_vme_ucode_qmf_ana_fft[];
extern const u8 g_sbr_start_min_tbl[];
extern const u8 g_sbr_stop_min_tbl[];
extern const s8 g_sbr_stop_off_tbl[];
extern const s8 g_sbr_start_off_tbl[];
extern const s32 g_sbr_bands_per_oct[4];
extern const s32 g_sbr_warp_tbl[2];
extern const u32 g_sbr_warp_sh_tbl[2];
extern const u32 g_sbr_lim_bands_tbl[3];

static s32 sbr_cmp_s32(const void *a, const void *b)
{
    s32 va = *(const s32 *)a;
    s32 vb = *(const s32 *)b;
    return (va < vb) ? -1 : ((va > vb) ? 1 : 0);
}

/* Forward declarations */
s32 aac_sbr_calc_msb_ana(u32 val);
s32 aac_sbr_calc_middle_border(u8 frame_class, u32 ptr, u32 nenv);

/* @target 0x88319e2c 0xb4 aac_sbr_vme_qmf_ana_win */
void aac_sbr_vme_qmf_ana_win(s32 ring_off)
{
    vme_cmd_02();
    *(volatile u32 *)0x440f8174 = (u32)ring_off + 0x860002e0U;
    *(volatile u32 *)0x440f8008 = 0x70240059U;
    *(volatile u32 *)0x440f8178 = 0x00400100U;
    *(volatile u32 *)0x440f817c = 0x0001803fU;
    *(volatile u32 *)0x440f8084 = 0x86000580U;
    *(volatile u32 *)0x440f8088 = 0x00800200U;
    *(volatile u32 *)0x440f808c = 0x0002807eU;
    *(volatile u32 *)0x440f8094 = 0x04020000U;
    *(volatile u32 *)0x440f8144 = 0x82060540U;
    *(volatile u32 *)0x440f8148 = 0x00010004U;
    *(volatile u32 *)0x440f814c = 0x0001803fU;
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();
}

/* @target 0x88319ee0 0xa8 aac_sbr_vme_qmf_ana_pre */
void aac_sbr_vme_qmf_ana_pre(s32 len)
{
    vme_cmd_02();
    *(volatile u32 *)0x440f8088 = (u32)len + 0xffffU;
    *(volatile u32 *)0x440f8000 = 0x60200057U;
    *(volatile u32 *)0x440f8008 = 0x60a00057U;
    *(volatile u32 *)0x440f8078 = 0x00003010U;
    *(volatile u32 *)0x440f8084 = 0x84000420U;
    *(volatile u32 *)0x440f80cc = 0x84000020U;
    *(volatile u32 *)0x440f812c = 0x84000540U;
    *(volatile u32 *)0x440f80b4 = 0x84060000U;
    *(volatile u32 *)0x440f80c8 = 0x20030006U;
    *(volatile u32 *)0x440f80b8 = *(volatile u32 *)0x440f8088;
    *(volatile u32 *)0x440f80d0 = *(volatile u32 *)0x440f8088;
    *(volatile u32 *)0x440f8130 = *(volatile u32 *)0x440f8088;
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();
}

/* @target 0x88319f88 0x12c aac_sbr_vme_qmf_ana_norm0 */
s32 aac_sbr_vme_qmf_ana_norm0(s32 cur_exp)
{
    vme_cmd_02();
    *(volatile u32 *)0x440f8000 = 0x8c940000U;
    *(volatile u32 *)0x440f8004 = 0x0210c000U;
    *(volatile u32 *)0x440f8008 = 0x0310c000U;
    *(volatile u32 *)0x440f8074 = 0x00003010U;
    *(volatile u32 *)0x440f809c = 0x84000000U;
    *(volatile u32 *)0x440f80a0 = 0x0001003fU;
    *(volatile u32 *)0x440f80b4 = 0x800900c0U;
    *(volatile u32 *)0x440f80b8 = 0x0001003fU;
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();
    if (*(volatile u32 *)0x44000300 != 0) {
        s32 sh = 23 - aac_sbr_calc_msb_ana(*(volatile u32 *)0x44000300);
        cur_exp += sh;
        vme_cmd_02();
        *(volatile u32 *)0x440f8000 = 0x020a4000U;
        *(volatile u32 *)0x440f8008 = 0x030a4000U;
        *(volatile u32 *)0x440f8074 = 0x00003010U;
        *(volatile u32 *)0x440f8078 = 0x00003010U;
        *(volatile u32 *)0x440f809c = 0x84000000U;
        *(volatile u32 *)0x440f80a0 = 0x0001003fU;
        *(volatile u32 *)0x440f80b4 = 0x84060000U;
        *(volatile u32 *)0x440f80b8 = 0x0001003fU;
        *(volatile u32 *)0x440f8024 = (u32)sh;
        *(volatile u32 *)0x440f8034 = (u32)sh;
        vme_cmd_18_sync();
        jpeg_csc_helper_209d0();
    }
    return cur_exp;
}

/* @target 0x8831a0b4 0xa4 aac_sbr_vme_qmf_ana_fft */
void aac_sbr_vme_qmf_ana_fft(void)
{
    vme_cmd_02();
    *(volatile u32 *)0x440f8004 = 0x02008000U;
    *(volatile u32 *)0x440f800c = 0x03008000U;
    *(volatile u32 *)0x440f8074 = 0x00003010U;
    *(volatile u32 *)0x440f8078 = 0x00001210U;
    *(volatile u32 *)0x440f809c = 0x84000000U;
    *(volatile u32 *)0x440f80a0 = 0x0001003fU;
    *(volatile u32 *)0x440f80fc = 0x84060000U;
    *(volatile u32 *)0x440f8100 = 0x0001003fU;
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
    vme_load_microcode(g_sbr_vme_ucode_qmf_ana_fft);
    jpeg_csc_helper_209b4();
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();
}

/* @target 0x8831a158 0x20c aac_sbr_vme_qmf_ana_norm1 */
s32 aac_sbr_vme_qmf_ana_norm1(s32 cur_exp)
{
    vme_cmd_02();
    *(volatile u32 *)0x440f8000 = 0x8cd40000U;
    *(volatile u32 *)0x440f8004 = 0xa5540000U;
    *(volatile u32 *)0x440f800c = 0xb5d40000U;
    *(volatile u32 *)0x440f8010 = 0x0210c000U;
    *(volatile u32 *)0x440f8014 = 0x0290c000U;
    *(volatile u32 *)0x440f8018 = 0x0310c000U;
    *(volatile u32 *)0x440f801c = 0x0390c000U;
    *(volatile u32 *)0x440f8074 = 0x00001010U;
    *(volatile u32 *)0x440f809c = 0x84000000U;
    *(volatile u32 *)0x440f80a0 = 0x0002003eU;
    *(volatile u32 *)0x440f80e4 = 0x84000001U;
    *(volatile u32 *)0x440f80e8 = 0x0002003eU;
    *(volatile u32 *)0x440f80b4 = 0x800c00c0U;
    *(volatile u32 *)0x440f80b8 = 0x0002003eU;
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();

    if (*(volatile u32 *)0x44000300 == 0) {
        vme_cmd_02();
        *(volatile u32 *)0x440f8000 = 0x02808000U;
        *(volatile u32 *)0x440f8008 = 0x03808000U;
        *(volatile u32 *)0x440f8074 = 0x00001210U;
        *(volatile u32 *)0x440f8078 = 0x00003010U;
        *(volatile u32 *)0x440f80e4 = 0x84000001U;
        *(volatile u32 *)0x440f80e8 = 0x0002003eU;
        *(volatile u32 *)0x440f80b4 = 0x84060001U;
        *(volatile u32 *)0x440f80b8 = 0x0002003eU;
    } else {
        s32 sh = 23 - aac_sbr_calc_msb_ana(*(volatile u32 *)0x44000300);
        cur_exp += sh;
        vme_cmd_02();
        *(volatile u32 *)0x440f8000 = 0x020a4000U;
        *(volatile u32 *)0x440f8008 = 0x030a4000U;
        *(volatile u32 *)0x440f8074 = 0x00003010U;
        *(volatile u32 *)0x440f8078 = 0x00003010U;
        *(volatile u32 *)0x440f809c = 0x84000000U;
        *(volatile u32 *)0x440f80a0 = 0x0002003eU;
        *(volatile u32 *)0x440f80b4 = 0x84060000U;
        *(volatile u32 *)0x440f80b8 = 0x0002003eU;
        *(volatile u32 *)0x440f8024 = (u32)sh;
        *(volatile u32 *)0x440f8034 = (u32)sh;
        vme_cmd_18_sync();

        vme_cmd_02();
        *(volatile u32 *)0x440f8000 = 0x028a4000U;
        *(volatile u32 *)0x440f8008 = 0x038a4000U;
        *(volatile u32 *)0x440f8074 = 0x00001210U;
        *(volatile u32 *)0x440f8078 = 0x00003010U;
        *(volatile u32 *)0x440f80e4 = 0x84000001U;
        *(volatile u32 *)0x440f80e8 = 0x0002003eU;
        *(volatile u32 *)0x440f80b4 = 0x84060001U;
        *(volatile u32 *)0x440f80b8 = 0x0002003eU;
        *(volatile u32 *)0x440f8024 = (u32)sh;
        *(volatile u32 *)0x440f8034 = (u32)sh;
        jpeg_csc_helper_209d0();
    }
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();
    return cur_exp;
}

/* @target 0x8831a364 0x100 aac_sbr_vme_qmf_ana_post */
void aac_sbr_vme_qmf_ana_post(s32 kx, s32 slot, s32 delay)
{
    vme_cmd_02();
    *(volatile u32 *)0x440f8088 = (u32)kx + 0xffffU;
    *(volatile u32 *)0x440f80b4 = (u32)((slot + delay) * 32) + 0x84090300U;
    *(volatile u32 *)0x440f8000 = 0x40200057U;
    *(volatile u32 *)0x440f8004 = 0x60a00057U;
    *(volatile u32 *)0x440f8008 = 0x40a00057U;
    *(volatile u32 *)0x440f800c = 0x60200057U;
    *(volatile u32 *)0x440f8010 = 0x84428041U;
    *(volatile u32 *)0x440f8014 = 0x94c20041U;
    *(volatile u32 *)0x440f806c = 0xf0000000U;
    *(volatile u32 *)0x440f8074 = 0x00003010U;
    *(volatile u32 *)0x440f8078 = 0x00003200U;
    *(volatile u32 *)0x440f8084 = 0x84000460U;
    *(volatile u32 *)0x440f80cc = 0x84000060U;
    *(volatile u32 *)0x440f809c = 0x84000000U;
    *(volatile u32 *)0x440f80a0 = *(volatile u32 *)0x440f8088;
    *(volatile u32 *)0x440f80b8 = *(volatile u32 *)0x440f8088;
    *(volatile u32 *)0x440f80d0 = *(volatile u32 *)0x440f8088;
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();
}

/* @target 0x8831a464 0x78 aac_sbr_vme_qmf_ana_zero_hi */
void aac_sbr_vme_qmf_ana_zero_hi(s32 kx, s32 slot, s32 delay)
{
    if (kx < 32) {
        u32 off = (u32)((slot + delay) * 32 + kx);
        vme_cmd_21(off + 0x0300U, (u32)(32 - kx));
        jpeg_csc_helper_209b4();
        vme_cmd_21(off + 0x0b00U, (u32)(32 - kx));
        jpeg_csc_helper_209b4();
    }
}

/* @target 0x8831a4dc 0x214 aac_sbr_vme_qmf_ana_align */
s32 aac_sbr_vme_qmf_ana_align(s32 *slot_exp)
{
    s32 min_e = 0x7fffff;
    s32 i;

    vme_cmd_02();
    *(volatile u32 *)0x440f8000 = 0x8c940000U;
    *(volatile u32 *)0x440f8004 = 0x0210c000U;
    *(volatile u32 *)0x440f8008 = 0x0290c000U;
    *(volatile u32 *)0x440f802c = 0;
    *(volatile u32 *)0x440f8034 = 0;
    *(volatile u32 *)0x440f8074 = 0x00003200U;
    *(volatile u32 *)0x440f809c = 0x86000300U;
    *(volatile u32 *)0x440f80a0 = 0x0001001fU;
    *(volatile u32 *)0x440f80a4 = 0x002084e0U;
    *(volatile u32 *)0x440f80ac = 0x04020000U;
    *(volatile u32 *)0x440f80b4 = 0x820900c0U;
    *(volatile u32 *)0x440f80b8 = 0x0001001fU;
    *(volatile u32 *)0x440f80bc = 0x00018027U;
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();

    for (i = 0; i < 40; i++) {
        u32 pk = *(volatile u32 *)(0x44000300U + (u32)i * 4U);
        s32 e;
        if (pk == 0) {
            slot_exp[i] = 23;
            e = 23;
        } else {
            e = (slot_exp[i] - aac_sbr_calc_msb_ana(pk)) + 23;
        }
        if (e < min_e) min_e = e;
    }
    for (i = 0; i < 40; i++) {
        *(volatile s32 *)(0x44006300U + (u32)i * 4U) = slot_exp[i];
    }

    vme_cmd_02();
    *(volatile u32 *)0x440f8000 = 0x9a0a0c00U;
    *(volatile u32 *)0x440f8004 = 0x9a8a0c00U;
    *(volatile u32 *)0x440f800c = 0x0382c000U;
    *(volatile u32 *)0x440f8074 = 0x00003200U;
    *(volatile u32 *)0x440f8078 = 0x00003200U;
    *(volatile u32 *)0x440f809c = 0x86030300U;
    *(volatile u32 *)0x440f80a0 = 0x0001001fU;
    *(volatile u32 *)0x440f80a4 = 0x002084e0U;
    *(volatile u32 *)0x440f8174 = 0x820000c0U;
    *(volatile u32 *)0x440f8178 = 0x0001001fU;
    *(volatile u32 *)0x440f817c = 0x00018027U;
    *(volatile u32 *)0x440f80b4 = 0x86090300U;
    *(volatile u32 *)0x440f80b8 = 0x0001001fU;
    *(volatile u32 *)0x440f80bc = 0x002084e0U;
    *(volatile u32 *)0x440f803c = (u32)min_e;
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();
    return min_e;
}

/* @target 0x8831a6f0 0x78 aac_sbr_vme_qmf_ana_load_prev */
void aac_sbr_vme_qmf_ana_load_prev(u32 sbr_state)
{
    me_dcache_writeback_range((void *)(sbr_state + 0x4240), 0x400);
    vme_dma_load_a((const void *)(sbr_state + 0x4240), 0x0300, 0x100);
    jpeg_csc_helper_209b4();
    me_dcache_writeback_range((void *)(sbr_state + 0x4680), 0x400);
    vme_dma_load_a((const void *)(sbr_state + 0x4680), 0x0b00, 0x100);
    jpeg_csc_helper_209b4();
}

/* @target 0x8831a768 0xa8 aac_sbr_vme_qmf_ana_save */
void aac_sbr_vme_qmf_ana_save(u32 sbr_state)
{
    u32 qmf_hdr = *(u32 *)(sbr_state + 0xa88);
    me_dcache_invalidate_range((void *)(qmf_hdr + 0x44), 0x1400);
    vme_dma_load_b((void *)(qmf_hdr + 0x44), 0x0300, 0x500);
    jpeg_csc_helper_209b4();
    me_dcache_invalidate_range((void *)(qmf_hdr + 0x1484), 0x1400);
    vme_dma_load_b((void *)(qmf_hdr + 0x1484), 0x0b00, 0x500);
    jpeg_csc_helper_209b4();
    me_dcache_invalidate_range((void *)(sbr_state + 0x30c4), 0x480);
    vme_dma_load_b((void *)(sbr_state + 0x30c4), 0x1ae0, 0x120);
    jpeg_csc_helper_209b4();
}

/* @target 0x8831a810 0x1d0 aac_sbr_qmf_analysis */
s32 aac_sbr_qmf_analysis(u32 ctx, u32 sbr_elem, u32 sbr_state)
{
    u8 kx = (*(s32 *)(sbr_state + 0xa8c) == 1) ? *(u8 *)(sbr_elem + 0xd7) : 0x20;
    s32 *slot_exp = (s32 *)(*(u32 *)(sbr_state + 0xa88) + 0x28c8);
    s32 prev_exp = *(s32 *)(sbr_state + 0x41f8);
    s32 i, ring_off, common_exp;

    for (i = 0; i < 40; i++) slot_exp[i] = 0x7fffff;
    if (kx >= 0x21) {
        *(u32 *)(ctx + 0x18984) = 0x7d1;
        *(u32 *)(ctx + 0x2084) = 0x138;
        return -1;
    }

    aac_vme_hw_19d94(sbr_state);
    ring_off = 0x400;
    for (i = 0; i < 32; i++) {
        u8 delay = *(u8 *)(sbr_elem + 0x1df);
        s32 e;
        ring_off -= 0x20;
        aac_sbr_vme_qmf_ana_win(ring_off);
        aac_sbr_vme_qmf_ana_pre(0x40);
        e = aac_sbr_vme_qmf_ana_norm0(5);
        aac_sbr_vme_qmf_ana_fft();
        e = aac_sbr_vme_qmf_ana_norm1(e - 6);
        aac_sbr_vme_qmf_ana_post(kx, i, delay);
        if (*(s32 *)(sbr_state + 0xa8c) == 1) {
            aac_sbr_vme_qmf_ana_zero_hi(kx, i, delay);
        }
        slot_exp[i + delay] = e - 2;
    }

    aac_sbr_vme_qmf_ana_load_prev(sbr_state);
    for (i = 0; i < 8; i++) slot_exp[i] = prev_exp;
    common_exp = aac_sbr_vme_qmf_ana_align(slot_exp);
    aac_sbr_vme_qmf_ana_save(sbr_state);
    *(s32 *)(*(u32 *)(sbr_state + 0xa88) + 0x28c4) = common_exp;
    *(u32 *)(sbr_state + 0x1c40) = 7;
    *(s32 *)(sbr_state + 0x41f8) = common_exp;
    return 0;
}

/* @target 0x8831a9e0 0x98 aac_sbr_calc_msb_ana */
s32 aac_sbr_calc_msb_ana(u32 val)
{
    s32 pos;
    if ((s32)val < (s32)(0U - val)) val = 0U - val;
    if (val & 0x400000U) return 0x17;
    if (val & 0x200000U) return 0x16;
    if (val & 0x100000U) return 0x15;
    if (val & 0x080000U) return 0x14;
    if (val & 0x040000U) return 0x13;
    if (val & 0x020000U) return 0x12;
    if (val & 0x010000U) return 0x11;
    pos = 0;
    while ((s32)val > 0) { val = (u32)((s32)val >> 1); pos++; }
    return pos;
}

/* @target 0x8831aa78 0x594 aac_sbr_delta_decode_env_noise */
s32 aac_sbr_delta_decode_env_noise(u32 ctx, u32 sbr_elem, u32 sbr_state, s8 ch)
{
    s32 step = (ch == 1 && *(u8 *)(sbr_elem + 0x10) == 1) ? 2 : 1;
    u32 nenv = *(u8 *)(sbr_state + 0x6c);
    u32 nnoise = *(u8 *)(sbr_state + 0x6d);
    u32 n_q = *(u8 *)(sbr_state + 0x6e);
    u32 e, b, k;
    u32 err = 0;

    for (e = 0; e < nenv; e++) {
        u32 res = *(u8 *)(sbr_state + 4 + e);
        u32 nb = *(u8 *)(sbr_elem + 0x54 + res);
        s32 *cur = (s32 *)(sbr_state + 0x84 + e * 0x100);

        if (*(u8 *)(sbr_state + 0x18 + e) == 0) {
            if (nb > 64U) { err = 0x899; goto fail; }
            cur[0] *= step;
            for (b = 1; b < nb; b++) {
                cur[b] = cur[b - 1] + step * cur[b];
            }
        } else {
            u32 prev_res = (e == 0) ? *(u8 *)(sbr_state + 0xcec + *(u8 *)(sbr_state + 0xad6))
                                    : *(u8 *)(sbr_state + 3 + e);
            const s32 *prev = (e == 0) ? (const s32 *)(sbr_state + 0xae4)
                                       : (const s32 *)(sbr_state + 0x84 + (e - 1U) * 0x100);
            if (res == prev_res) {
                if (nb > 64U) { err = 0x89a; goto fail; }
                for (b = 0; b < nb; b++) cur[b] = prev[b] + step * cur[b];
            } else if (res == 0 && prev_res == 1) {
                u32 n_hi = *(u8 *)(sbr_elem + 0x52);
                if (nb > 64U) { err = 0x89b; goto fail; }
                if (n_hi > 64U) { err = 0x89c; goto fail; }
                for (b = 0; b < nb; b++) {
                    u8 f_lo = *(u8 *)(sbr_elem + 0x56 + b);
                    for (k = 0; k < n_hi; k++) {
                        if (*(u8 *)(sbr_elem + 0x96 + k) == f_lo) {
                            cur[b] = prev[k] + step * cur[b];
                        }
                    }
                }
            } else if (res == 1 && prev_res == 0) {
                u32 n_lo = *(u8 *)(sbr_elem + 0x53);
                if (nb > 64U) { err = 0x89d; goto fail; }
                if (n_lo > 64U) { err = 0x89e; goto fail; }
                for (b = 0; b < nb; b++) {
                    u8 f_hi = *(u8 *)(sbr_elem + 0x96 + b);
                    for (k = 0; k < n_lo; k++) {
                        if (*(u8 *)(sbr_elem + 0x56 + k) <= f_hi && f_hi < *(u8 *)(sbr_elem + 0x57 + k)) {
                            cur[b] = prev[k] + step * cur[b];
                        }
                    }
                }
            }
        }
    }

    if (n_q > 64U) { err = 0x89f; goto fail; }
    for (e = 0; e < nnoise; e++) {
        s32 *cur = (s32 *)(sbr_state + 0x584 + e * 0x100);
        if (*(u8 *)(sbr_state + 0x20 + e) == 0) {
            cur[0] *= step;
            for (b = 1; b < n_q; b++) cur[b] = cur[b - 1] + step * cur[b];
        } else {
            const s32 *prev = (e == 0) ? (const s32 *)(sbr_state + 0xbe4)
                                       : (const s32 *)(sbr_state + 0x584 + (e - 1U) * 0x100);
            for (b = 0; b < n_q; b++) cur[b] = prev[b] + step * cur[b];
        }
    }

    for (b = 0; b < 64U; b++) {
        *(u32 *)(sbr_state + 0xae4 + b * 4U) = *(u32 *)(sbr_state + (nenv - 1U) * 0x100 + 0x84 + b * 4U);
        *(u32 *)(sbr_state + 0xbe4 + b * 4U) = *(u32 *)(sbr_state + (nnoise - 1U) * 0x100 + 0x584 + b * 4U);
    }
    return 0;

fail:
    *(u32 *)(ctx + 0x18984) = err;
    *(u32 *)(ctx + 0x2084) = 0x138;
    return -1;
}

/* @target 0x8831b00c 0x334 aac_sbr_dequant_env_noise */
s32 aac_sbr_dequant_env_noise(u32 ctx, u32 sbr_elem, u32 sbr_state)
{
    s32 q_exp[320];
    s32 min_q_exp = 23;
    s32 shift = (*(u8 *)(sbr_state + 0x81) == 0) ? 1 : 0;
    u32 nenv = *(u8 *)(sbr_state + 0x6c);
    u32 nnoise = *(u8 *)(sbr_state + 0x6d);
    u32 n_q = *(u8 *)(sbr_state + 0x6e);
    u32 e, b;

    if (nnoise >= 6U) { *(u32 *)(ctx + 0x18984) = 0x8a0; *(u32 *)(ctx + 0x2084) = 0x138; return -1; }
    if (n_q >= 65U) { *(u32 *)(ctx + 0x18984) = 0x8a1; *(u32 *)(ctx + 0x2084) = 0x138; return -1; }

    for (e = 0; e < nenv; e++) {
        u32 nb = *(u8 *)(sbr_elem + 0x54 + *(u8 *)(sbr_state + 4 + e));
        if (nb >= 65U) { *(u32 *)(ctx + 0x18984) = 0x8a2; *(u32 *)(ctx + 0x2084) = 0x138; return -1; }
        for (b = 0; b < nb; b++) {
            s32 v = *(s32 *)(sbr_state + 0x84 + e * 0x100 + b * 4U);
            s32 mant = 0x4000;
            s32 ex = 14;
            if (((v << 1) >> shift) & 1) {
                s64 p = (s64)mant * 0x5a827aLL;
                mant = (s32)aac_fn_07000((u32)p, (s32)(p >> 32), 24);
                ex -= 2;
            }
            *(s32 *)(sbr_state + 0xd38 + e * 0x100 + b * 4U) = mant;
            *(s32 *)(sbr_state + 0x1238 + e * 0x100 + b * 4U) = (ex - (v >> shift)) - 6;
        }
    }

    for (e = 0; e < nnoise; e++) {
        for (b = 0; b < n_q; b++) {
            s32 v = *(s32 *)(sbr_state + 0x584 + e * 0x100 + b * 4U);
            s32 ex = 15 - (6 - v);
            *(u32 *)(sbr_state + 0x1738 + e * 0x100 + b * 4U) = 0x8000;
            q_exp[e * 64U + b] = ex;
            if (ex < min_q_exp) min_q_exp = ex;
        }
    }
    for (e = 0; e < nnoise; e++) {
        for (b = 0; b < n_q; b++) {
            s32 d = q_exp[e * 64U + b] - min_q_exp;
            if (d > 0) {
                *(s32 *)(sbr_state + 0x1738 + e * 0x100 + b * 4U) >>= (d & 0x1f);
            }
        }
    }
    *(s32 *)(sbr_state + 0x1c38) = min_q_exp;
    return 0;
}

/* @target 0x8831b340 0x6b8 aac_sbr_dequant_coupled */
s32 aac_sbr_dequant_coupled(u32 ctx, u32 sbr_elem, u32 sbr_state0, u32 sbr_state1)
{
    s32 q_exp0[320];
    s32 shift = (*(u8 *)(sbr_state0 + 0x81) == 0) ? 1 : 0;
    s32 pan_off = (*(u8 *)(sbr_state0 + 0x81) == 0) ? 24 : 12;
    s32 min_q_exp = 23;
    u32 nenv = *(u8 *)(sbr_state0 + 0x6c);
    u32 nnoise = *(u8 *)(sbr_state0 + 0x6d);
    u32 n_q = *(u8 *)(sbr_state0 + 0x6e);
    u32 e, b;

    if (nnoise >= 6U) { *(u32 *)(ctx + 0x18984) = 0x8a3; *(u32 *)(ctx + 0x2084) = 0x138; return -1; }
    if (n_q >= 65U) { *(u32 *)(ctx + 0x18984) = 0x8a4; *(u32 *)(ctx + 0x2084) = 0x138; return -1; }

    for (e = 0; e < nenv; e++) {
        u32 nb = *(u8 *)(sbr_elem + 0x54 + *(u8 *)(sbr_state0 + 4 + e));
        if (nb >= 65U) { *(u32 *)(ctx + 0x18984) = 0x8a5; *(u32 *)(ctx + 0x2084) = 0x138; return -1; }
        for (b = 0; b < nb; b++) {
            s32 v0 = *(s32 *)(sbr_state0 + 0x84 + e * 0x100 + b * 4U);
            s32 v1 = *(s32 *)(sbr_state1 + 0x84 + e * 0x100 + b * 4U);
            s32 mant = 0x4000, ex = 14, base_ex;
            s32 d_pan = pan_off - v1;
            s32 odd1 = ((v1 << 1) >> shift) & 1;
            s32 m1, e1, m2, e2, inv1, inv2;
            s64 p;

            if (((v0 << 1) >> shift) & 1) {
                mant = (s32)aac_fn_07000(0xa09e8000U, 0x16, 24);
                ex = 12;
            }
            base_ex = (ex - ((v0 >> shift) + 1)) - 6;

            m1 = odd1 ? (s32)aac_fn_07000(0xa09e8000U, 0x16, 24) : 0x4000;
            e1 = (odd1 ? 12 : 14) - (d_pan >> shift);
            if (e1 < 26) { m1 = ((1 << (e1 & 0x1f)) + m1) >> 3; e1 -= 3; }
            else { m1 = ((1 << (e1 & 0x1f)) + m1) >> ((e1 - 21) & 0x1f); e1 = 21; }

            m2 = odd1 ? (s32)aac_fn_07000(0xa09e8000U, 0x16, 24) : 0x4000;
            e2 = (odd1 ? 12 : 14) + (d_pan >> shift);
            if (e2 < 26) { m2 = ((1 << (e2 & 0x1f)) + m2) >> 3; e2 -= 3; }
            else { m2 = ((1 << (e2 & 0x1f)) + m2) >> ((e2 - 21) & 0x1f); e2 = 21; }

            inv1 = aac_fn_19a50(m1, e1, &e1);
            p = (s64)mant * (s64)inv1;
            *(u32 *)(sbr_state0 + 0xd38 + e * 0x100 + b * 4U) = aac_fn_07000((u32)p, (s32)(p >> 32), 23);
            *(s32 *)(sbr_state0 + 0x1238 + e * 0x100 + b * 4U) = base_ex + e1 - 23;

            inv2 = aac_fn_19a50(m2, e2, &e2);
            p = (s64)mant * (s64)inv2;
            *(u32 *)(sbr_state1 + 0xd38 + e * 0x100 + b * 4U) = aac_fn_07000((u32)p, (s32)(p >> 32), 23);
            *(s32 *)(sbr_state1 + 0x1238 + e * 0x100 + b * 4U) = base_ex + e2 - 23;
        }
    }

    for (e = 0; e < nnoise; e++) {
        for (b = 0; b < n_q; b++) {
            s32 q0 = *(s32 *)(sbr_state0 + 0x584 + e * 0x100 + b * 4U);
            s32 q1 = *(s32 *)(sbr_state1 + 0x584 + e * 0x100 + b * 4U);
            s32 ex = 15 - (7 - q0);
            s32 d1 = q1 - 12;
            s32 s1 = d1 + 15, e1, m1;
            s32 s2 = 27 - q1, e2, m2;
            s32 inv1, inv2;

            if (s1 < 26) { m1 = ((1 << (s1 & 0x1f)) + 0x8000) >> 3; e1 = d1 + 12; }
            else { m1 = ((1 << (s1 & 0x1f)) + 0x8000) >> ((d1 - 6) & 0x1f); e1 = 21; }

            if (s2 < 26) { m2 = ((1 << (s2 & 0x1f)) + 0x8000) >> 3; e2 = 24 - q1; }
            else { m2 = ((1 << (s2 & 0x1f)) + 0x8000) >> ((e1 - 21) & 0x1f); e2 = s2 - (e1 - 21); }

            if (ex < min_q_exp) min_q_exp = ex;
            inv1 = aac_fn_19a50(m1, e1, &e1);
            *(u32 *)(sbr_state0 + 0x1738 + e * 0x100 + b * 4U) =
                aac_fn_07000((u32)(inv1 * 0x8000), (s32)(((s64)inv1 * 0x8000) >> 32), (u32)e1);
            inv2 = aac_fn_19a50(m2, e2, &e2);
            *(u32 *)(sbr_state1 + 0x1738 + e * 0x100 + b * 4U) =
                aac_fn_07000((u32)(inv2 * 0x8000), (s32)(((s64)inv2 * 0x8000) >> 32), (u32)e2);
            q_exp0[e * 64U + b] = ex;
        }
    }
    for (e = 0; e < nnoise; e++) {
        for (b = 0; b < n_q; b++) {
            s32 d = q_exp0[e * 64U + b] - min_q_exp;
            if (d > 0) {
                *(s32 *)(sbr_state0 + 0x1738 + e * 0x100 + b * 4U) >>= (d & 0x1f);
                *(s32 *)(sbr_state1 + 0x1738 + e * 0x100 + b * 4U) >>= (d & 0x1f);
            }
        }
    }
    *(s32 *)(sbr_state0 + 0x1c38) = min_q_exp;
    *(s32 *)(sbr_state1 + 0x1c38) = min_q_exp;
    return 0;
}

/* @target 0x8831ba08 0x9a8 aac_sbr_build_master_freq_table */
s32 aac_sbr_build_master_freq_table(u32 ctx, u32 sbr_elem)
{
    s32 dk[64];
    u32 vk0[64], vk1[64];
    s32 vdk1[64];
    u32 sr = *(u32 *)(ctx + 0x5f64);
    s32 sr_idx = 0;
    u32 k0, k2, stop_freq, freq_scale;
    s32 i;

    if (aac_fn_0f1fc(sr, &sr_idx) != 0) {
        *(u32 *)(ctx + 0x2084) = 0x166;
        return -1;
    }

    k0 = (u32)(g_sbr_start_min_tbl[sr_idx] + g_sbr_start_off_tbl[sr_idx * 16 + *(u8 *)(sbr_elem + 6)]);
    *(u8 *)(sbr_elem + 0xd8) = (u8)k0;

    stop_freq = *(u8 *)(sbr_elem + 7);
    if (stop_freq < 14U) {
        k2 = g_sbr_stop_min_tbl[sr_idx];
        if (stop_freq != 0) {
            k2 = (u32)((s32)k2 + g_sbr_stop_off_tbl[sr_idx * 13 + stop_freq - 1U]);
        }
        if (k2 > 64U) k2 = 64U;
    } else if (stop_freq == 14U) {
        k2 = (k0 * 2U > 64U) ? 64U : (k0 * 2U);
    } else if (stop_freq == 15U) {
        k2 = (k0 * 3U > 63U) ? 63U : (k0 * 3U);
    } else {
        *(u32 *)(ctx + 0x2084) = 0x16c;
        return -1;
    }
    *(u8 *)(sbr_elem + 0xd9) = (u8)k2;

    if ((s32)(k2 - k0) > 48 || (sr == 44100U && (s32)(k2 - k0) > 35) || (sr >= 48000U && (s32)(k2 - k0) > 32)) {
        *(u32 *)(ctx + 0x2084) = 0x16c;
        return -1;
    }

    freq_scale = *(u8 *)(sbr_elem + 9);
    if (freq_scale == 0) {
        s32 step = (*(u8 *)(sbr_elem + 10) == 0) ? 1 : 2;
        s32 n_bands = (*(u8 *)(sbr_elem + 10) == 0) ? (s32)(k2 - k0) : (((s32)(k2 - k0) >> 1) + 1);
        s32 diff, dir = 0, idx = 0;

        n_bands &= ~1;
        diff = (s32)k2 - ((s32)k0 + n_bands * step);
        for (i = 0; i < n_bands; i++) dk[i] = step;
        if (diff > 0) { dir = -1; idx = n_bands - 1; }
        else if (diff < 0) { dir = 1; idx = 0; }
        for (; diff != 0; diff += dir) {
            dk[idx] -= dir;
            idx += dir;
        }
        *(u8 *)(sbr_elem + 0x12) = (u8)k0;
        for (i = 0; i < n_bands; i++) {
            *(u8 *)(sbr_elem + 0x13 + i) = (u8)(*(u8 *)(sbr_elem + 0x12 + i) + dk[i]);
        }
        *(u8 *)(sbr_elem + 0x11) = (u8)n_bands;
        return 0;
    }

    {
        s32 bands = g_sbr_bands_per_oct[freq_scale];
        s32 warp = g_sbr_warp_tbl[*(u8 *)(sbr_elem + 10)];
        u32 warp_sh = g_sbr_warp_sh_tbl[*(u8 *)(sbr_elem + 10)];
        s32 two_regions = 1;
        u32 k1 = k0 << 1;
        s32 inv_k0, inv_k0_e = 0, ratio, n0, inv_n0, inv_n0_e = 0;
        s64 p;

        inv_k0 = aac_fn_19a50((s32)k0, 0, &inv_k0_e);
        p = (s64)(s32)(k2 << 15) * (s64)inv_k0;
        ratio = (s32)aac_fn_07000((u32)p, (s32)(p >> 32), (u32)inv_k0_e);
        if (ratio < 0x11f59) {
            two_regions = 0;
            k1 = k2;
        }

        p = (s64)(s32)(k1 << 15) * (s64)inv_k0;
        {
            u32 r1 = aac_fn_07000((u32)p, (s32)(p >> 32), (u32)inv_k0_e);
            s32 l1 = (s32)aac_fn_19c44((s32)r1, 15, 15);
            s64 t = (s64)l1 * 0x2e2a91LL;
            l1 = (s32)aac_fn_07000((u32)t, (s32)(t >> 32), 22);
            t = (s64)(bands << 10) * (s64)l1;
            l1 = (s32)aac_fn_07000((u32)t, (s32)(t >> 32), 10);
            n0 = ((l1 + 0x4000) >> 15) * 2;
            if ((u32)(n0 - 1) >= 63U) {
                *(u32 *)(ctx + 0x18984) = 0x8fd;
                *(u32 *)(ctx + 0x2084) = 0x138;
                return -1;
            }
            inv_n0 = aac_fn_19a50(n0, 0, &inv_n0_e);
            for (i = 0; i < n0; i++) {
                s64 q1 = (s64)((i + 1) << 15) * (s64)inv_n0;
                s64 q0 = (s64)(i << 15) * (s64)inv_n0;
                u32 e1 = aac_fn_07000((u32)q1, (s32)(q1 >> 32), (u32)inv_n0_e);
                u32 e0 = aac_fn_07000((u32)q0, (s32)(q0 >> 32), (u32)inv_n0_e);
                s32 v1 = jpeg_csc_dispatch_1f79c((s32)r1, (s32)e1, 15, 15, 15);
                s32 v0 = jpeg_csc_dispatch_1f79c((s32)r1, (s32)e0, 15, 15, 15);
                s64 m1 = (s64)(s32)(k0 << 15) * (s64)v1;
                s64 m0 = (s64)(s32)(k0 << 15) * (s64)v0;
                s32 r_hi = (s32)aac_fn_07000((u32)m1, (s32)(m1 >> 32), 15);
                s32 r_lo = (s32)aac_fn_07000((u32)m0, (s32)(m0 >> 32), 15);
                dk[i] = ((r_hi + 0x4000) >> 15) - ((r_lo + 0x4000) >> 15);
            }
        }
        jpeg_csc_fn_1ed98(dk, n0, 4, sbr_cmp_s32);
        vk0[0] = k0;
        for (i = 0; i < n0; i++) vk0[i + 1] = vk0[i] + (u32)dk[i];

        if (!two_regions) {
            *(u8 *)(sbr_elem + 0x11) = (u8)n0;
            for (i = 0; i <= n0; i++) *(u8 *)(sbr_elem + 0x12 + i) = (u8)vk0[i];
            return 0;
        }

        {
            s32 inv_k1, inv_k1_e = 0, inv_w, inv_w_e = 0, n1, inv_n1, inv_n1_e = 0;
            u32 r2, lw;
            s32 l2;
            s64 t;

            inv_k1 = aac_fn_19a50((s32)k1, 0, &inv_k1_e);
            p = (s64)(s32)(k2 << 15) * (s64)inv_k1;
            r2 = aac_fn_07000((u32)p, (s32)(p >> 32), (u32)inv_k1_e);
            l2 = (s32)aac_fn_19c44((s32)r2, 15, 15);
            t = (s64)warp * 0x58b90cLL;
            lw = aac_fn_07000((u32)t, (s32)(t >> 32), warp_sh);
            inv_w = aac_fn_19a50((s32)lw, 22, &inv_w_e);
            t = (s64)l2 * (s64)inv_w;
            l2 = (s32)aac_fn_07000((u32)t, (s32)(t >> 32), (u32)inv_w_e);
            t = (s64)(bands << 10) * (s64)l2;
            l2 = (s32)aac_fn_07000((u32)t, (s32)(t >> 32), 10);
            n1 = ((l2 + 0x4000) >> 15) * 2;
            if (n1 >= 64) {
                *(u32 *)(ctx + 0x18984) = 0x8fe;
                *(u32 *)(ctx + 0x2084) = 0x138;
                return -1;
            }
            inv_n1 = aac_fn_19a50(n1, 0, &inv_n1_e);
            for (i = 0; i < n1; i++) {
                s64 q1 = (s64)((i + 1) << 15) * (s64)inv_n1;
                s64 q0 = (s64)(i << 15) * (s64)inv_n1;
                u32 e1 = aac_fn_07000((u32)q1, (s32)(q1 >> 32), (u32)inv_n1_e);
                u32 e0 = aac_fn_07000((u32)q0, (s32)(q0 >> 32), (u32)inv_n1_e);
                s32 v1 = jpeg_csc_dispatch_1f79c((s32)r2, (s32)e1, 15, 15, 15);
                s32 v0 = jpeg_csc_dispatch_1f79c((s32)r2, (s32)e0, 15, 15, 15);
                s64 m1 = (s64)(s32)(k1 << 15) * (s64)v1;
                s64 m0 = (s64)(s32)(k1 << 15) * (s64)v0;
                s32 r_hi = (s32)aac_fn_07000((u32)m1, (s32)(m1 >> 32), 15);
                s32 r_lo = (s32)aac_fn_07000((u32)m0, (s32)(m0 >> 32), 15);
                vdk1[i] = ((r_hi + 0x4000) >> 15) - ((r_lo + 0x4000) >> 15);
            }
            if (vdk1[0] < dk[n0 - 1]) {
                s32 chg;
                jpeg_csc_fn_1ed98(vdk1, n1, 4, sbr_cmp_s32);
                chg = dk[n0 - 1] - vdk1[0];
                if (((vdk1[n1 - 1] - vdk1[0]) >> 1) < chg) {
                    chg = (vdk1[n1 - 1] - vdk1[0]) >> 1;
                }
                vdk1[0] += chg;
                vdk1[n1 - 1] -= chg;
            }
            jpeg_csc_fn_1ed98(vdk1, n1, 4, sbr_cmp_s32);
            vk1[0] = k1;
            for (i = 0; i < n1; i++) vk1[i + 1] = vk1[i] + (u32)vdk1[i];

            *(u8 *)(sbr_elem + 0x11) = (u8)(n0 + n1);
            for (i = 0; i <= n0; i++) *(u8 *)(sbr_elem + 0x12 + i) = (u8)vk0[i];
            if ((u32)(n0 + n1) >= 64U) {
                *(u32 *)(ctx + 0x18984) = 0x8ff;
                *(u32 *)(ctx + 0x2084) = 0x138;
                return -1;
            }
            for (i = n0 + 1; i <= n0 + n1; i++) {
                *(u8 *)(sbr_elem + 0x12 + i) = (u8)vk1[i - n0];
            }
        }
    }
    return 0;
}

/* @target 0x8831c3b0 0x158 aac_sbr_build_derived_freq_tables */
s32 aac_sbr_build_derived_freq_tables(u32 ctx, u32 sbr_elem)
{
    u32 xover = *(u8 *)(sbr_elem + 8);
    u32 n_hi = (*(u8 *)(sbr_elem + 0x11) - xover) & 0xffU;
    u32 n_lo = n_hi - (n_hi >> 1);
    u32 i;
    u32 err = 0;

    *(u8 *)(sbr_elem + 0x52) = (u8)n_hi;
    *(u8 *)(sbr_elem + 0x53) = (u8)n_lo;
    *(u8 *)(sbr_elem + 0x54) = (u8)n_lo;
    *(u8 *)(sbr_elem + 0x55) = (u8)n_hi;

    if (n_hi >= 64U) { err = 0x900; goto fail; }
    if (n_hi + xover >= 64U) { err = 0x901; goto fail; }

    for (i = 0; i <= n_hi; i++) {
        *(u8 *)(sbr_elem + 0x96 + i) = *(u8 *)(sbr_elem + 0x12 + xover + i);
    }
    *(u8 *)(sbr_elem + 0xd6) = (u8)(*(u8 *)(sbr_elem + 0x96 + n_hi) - *(u8 *)(sbr_elem + 0x96));
    *(u8 *)(sbr_elem + 0xd7) = *(u8 *)(sbr_elem + 0x96);
    *(u8 *)(sbr_elem + 0x56) = *(u8 *)(sbr_elem + 0x96);

    if (n_lo >= 32U) { err = 0x902; goto fail; }
    for (i = 0; i < n_lo; i++) {
        *(u8 *)(sbr_elem + 0x57 + i) = *(u8 *)(sbr_elem + 0x98 - (n_hi & 1U) + i * 2U);
    }
    if ((u8)(*(u8 *)(sbr_elem + 0xd6) - 1U) >= 64U) {
        *(u32 *)(ctx + 0x2084) = 0x138;
        return -1;
    }
    return 0;

fail:
    *(u32 *)(ctx + 0x18984) = err;
    *(u32 *)(ctx + 0x2084) = 0x138;
    return -1;
}

/* @target 0x8831c508 0x1dc aac_sbr_build_noise_freq_table */
s32 aac_sbr_build_noise_freq_table(u32 ctx, u32 sbr_elem, u32 sbr_state)
{
    s32 idx_arr[8];
    s32 inv_e = 0;
    s32 inv_kx, lval, n_q, i;
    u32 kx = *(u8 *)(sbr_elem + 0xd7);
    s64 p;

    *(u8 *)(sbr_elem + 0xda) = *(u8 *)(sbr_elem + 0x56);
    if (kx == 0) {
        *(u32 *)(ctx + 0x2084) = 0x165;
        return -1;
    }

    inv_kx = aac_fn_19a50((s32)kx, 0, &inv_e);
    p = (s64)(u32)(*(u8 *)(sbr_elem + 0xd9)) * (s64)inv_kx;
    lval = (s32)aac_fn_19c44((s32)aac_fn_07000((u32)p, (s32)(p >> 32), 7), inv_e - 7, 20);
    p = (s64)lval * 0x2e2a91LL;
    lval = (s32)aac_fn_07000((u32)p, (s32)(p >> 32), 23);
    p = (s64)(u32)(*(u8 *)(sbr_elem + 0xb)) * (s64)lval;
    lval = (s32)aac_fn_07000((u32)p, (s32)(p >> 32), 7);
    n_q = (lval + 0x400) >> 11;
    if (n_q < 1) n_q = 1;
    *(u8 *)(sbr_state + 0x6e) = (u8)n_q;
    if (n_q >= 6) {
        *(u32 *)(ctx + 0x18984) = 0x903;
        *(u32 *)(ctx + 0x2084) = 0x138;
        return -1;
    }

    idx_arr[0] = 0;
    for (i = 1; i <= n_q; i++) {
        idx_arr[i] = idx_arr[i - 1] + ((s32)(*(u8 *)(sbr_elem + 0x53)) - idx_arr[i - 1]) / (n_q - i + 1);
        if (idx_arr[i] >= 64) {
            *(u32 *)(ctx + 0x18984) = 0x904;
            *(u32 *)(ctx + 0x2084) = 0x138;
            return -1;
        }
        *(u8 *)(sbr_elem + 0xda + i) = *(u8 *)(sbr_elem + 0x56 + idx_arr[i]);
    }
    return 0;
}

/* @target 0x8831c6e4 0x428 aac_sbr_build_limiter_freq_table */
s32 aac_sbr_build_limiter_freq_table(u32 ctx, u32 sbr_elem)
{
    u32 patch_b[64];
    u32 lim_b[64];
    u32 lim_mode = *(u8 *)(sbr_elem + 0xc);
    u32 npatch, n_lo, n_lim, i, j, lim_oct;

    if (lim_mode == 0) {
        *(u8 *)(sbr_elem + 0x15a) = 1;
        *(u8 *)(sbr_elem + 0x11a) = *(u8 *)(sbr_elem + 0x56);
        *(u8 *)(sbr_elem + 0x11b) = *(u8 *)(sbr_elem + 0x56 + *(u8 *)(sbr_elem + 0x53));
        return 0;
    }

    npatch = *(u8 *)(sbr_elem + 0x15d);
    if (npatch >= 64U) { *(u32 *)(ctx + 0x18984) = 0x905; *(u32 *)(ctx + 0x2084) = 0x138; return -1; }

    lim_oct = g_sbr_lim_bands_tbl[lim_mode - 1U];
    patch_b[0] = *(u8 *)(sbr_elem + 0xd7);
    for (i = 0; i < npatch; i++) {
        patch_b[i + 1] = patch_b[i] + *(u8 *)(sbr_elem + 0x15e + i);
    }
    n_lo = *(u8 *)(sbr_elem + 0x53);
    if (patch_b[npatch] != *(u8 *)(sbr_elem + 0x56 + n_lo)) {
        patch_b[npatch] = *(u8 *)(sbr_elem + 0x56 + n_lo);
    }
    for (i = 0; i <= n_lo; i++) {
        lim_b[i] = *(u8 *)(sbr_elem + 0x56 + i);
    }
    if (npatch + n_lo >= 65U) { *(u32 *)(ctx + 0x18984) = 0x906; *(u32 *)(ctx + 0x2084) = 0x138; return -1; }
    for (i = 1; i < npatch; i++) {
        lim_b[n_lo + i] = patch_b[i];
    }
    jpeg_csc_fn_1ed98(lim_b, (s32)(n_lo + npatch), 4, sbr_cmp_s32);

    n_lim = n_lo + npatch - 1U;
    if (n_lim >= 64U) { *(u32 *)(ctx + 0x18984) = 0x907; *(u32 *)(ctx + 0x2084) = 0x138; return -1; }

    i = 1;
    while (i <= n_lim) {
        s32 inv_e = 0, inv_b, lval;
        s64 p;
        if (lim_b[i - 1] == 0) {
            *(u32 *)(ctx + 0x2084) = 0x165;
            return -1;
        }
        inv_b = aac_fn_19a50((s32)lim_b[i - 1], 0, &inv_e);
        p = (s64)(s32)(lim_b[i] << 13) * (s64)inv_b;
        lval = (s32)aac_fn_19c44((s32)aac_fn_07000((u32)p, (s32)(p >> 32), (u32)inv_e), 13, 13);
        p = (s64)lval * 0x2e2a91LL;
        lval = (s32)aac_fn_07000((u32)p, (s32)(p >> 32), 13);
        p = (s64)lval * (s64)(s32)lim_oct;
        lval = (s32)aac_fn_07000((u32)p, (s32)(p >> 32), 21);

        if (lval < 0xfae14) {
            s32 in_p_cur = 0, in_p_prev = 0;
            if (lim_b[i] != lim_b[i - 1]) {
                for (j = 0; j <= npatch; j++) {
                    if (lim_b[i] == patch_b[j]) in_p_cur = 1;
                    if (lim_b[i - 1] == patch_b[j]) in_p_prev = 1;
                }
            }
            if (!in_p_cur) {
                for (j = i; j < n_lim; j++) lim_b[j] = lim_b[j + 1];
                n_lim--;
            } else if (!in_p_prev) {
                for (j = i - 1U; j < n_lim; j++) lim_b[j] = lim_b[j + 1];
                n_lim--;
            } else {
                i++;
            }
        } else {
            i++;
        }
    }

    *(u8 *)(sbr_elem + 0x15a) = (u8)n_lim;
    for (i = 0; i <= n_lim; i++) {
        *(u8 *)(sbr_elem + 0x11a + i) = (u8)lim_b[i];
    }
    return 0;
}

/* @target 0x8831cb0c 0x388 aac_sbr_build_time_grid */
s32 aac_sbr_build_time_grid(u32 ctx, u32 sbr_elem, u32 sbr_state)
{
    u32 nenv = *(u8 *)(sbr_state + 0x6c);
    u8 cls = *(u8 *)(sbr_state + 2);
    s32 i, err = 0;

    for (i = 0; i <= (s32)nenv; i++) *(u8 *)(sbr_state + 0x78 + i) = 0;

    if (cls == 0) {
        u8 slots = *(u8 *)(sbr_elem + 0x15b);
        s32 acc = 0;
        *(u8 *)(sbr_state + 0x78) = 0;
        *(u8 *)(sbr_state + 0x78 + nenv) = *(u8 *)(sbr_elem + 0x15c);
        if (nenv == 0) { *(u32 *)(ctx + 0x2084) = 0x165; return -1; }
        for (i = 1; i < (s32)nenv; i++) {
            acc += (s32)(slots / nenv);
            *(u8 *)(sbr_state + 0x78 + i) = (u8)(acc << 1);
        }
    } else if (cls == 1) {
        s8 abs_r = *(s8 *)(sbr_state + 0xe);
        s8 bord = (s8)(abs_r + *(s8 *)(sbr_elem + 0x15b));
        *(u8 *)(sbr_state + 0x78) = 0;
        *(u8 *)(sbr_state + 0x78 + nenv) = (u8)(*(s8 *)(sbr_elem + 0x15c) + abs_r * 2);
        if ((s32)nenv - 1 > 3) { *(u32 *)(ctx + 0x18984) = 0x908; *(u32 *)(ctx + 0x2084) = 0x138; return -1; }
        for (i = 0; i < (s32)nenv - 1; i++) {
            bord = (s8)(bord - *(s8 *)(sbr_state + 0x14 + i));
            *(u8 *)(sbr_state + 0x78 + (nenv - 1U - (u32)i)) = (u8)(bord << 1);
        }
    } else if (cls == 2) {
        s8 bord = *(s8 *)(sbr_state + 0xd);
        u32 nrel = *(u8 *)(sbr_state + 0xf);
        *(u8 *)(sbr_state + 0x78) = (u8)(bord << 1);
        *(u8 *)(sbr_state + 0x78 + nenv) = *(u8 *)(sbr_elem + 0x15c);
        for (i = 0; i < (s32)nrel; i++) {
            bord = (s8)(bord + *(s8 *)(sbr_state + 0x11 + i));
            *(u8 *)(sbr_state + 0x79 + i) = (u8)(bord << 1);
        }
    } else if (cls == 3) {
        s8 bord_l = *(s8 *)(sbr_state + 0xd);
        s8 abs_r = *(s8 *)(sbr_state + 0xe);
        u32 nrel_l = *(u8 *)(sbr_state + 0xf);
        s8 bord_r = (s8)(abs_r + *(s8 *)(sbr_elem + 0x15b));
        *(u8 *)(sbr_state + 0x78) = (u8)(bord_l << 1);
        *(u8 *)(sbr_state + 0x78 + nenv) = (u8)(*(s8 *)(sbr_elem + 0x15c) + abs_r * 2);
        for (i = 0; i < (s32)nrel_l; i++) {
            bord_l = (s8)(bord_l + *(s8 *)(sbr_state + 0x11 + i));
            *(u8 *)(sbr_state + 0x79 + i) = (u8)(bord_l << 1);
        }
        if ((s32)(nenv - nrel_l) - 1 > 3) {
            *(u32 *)(ctx + 0x18984) = 0x909;
            *(u32 *)(ctx + 0x2084) = 0x138;
            return -1;
        }
        for (i = (s32)nenv - 1; i > (s32)nrel_l; i--) {
            bord_r = (s8)(bord_r - *(s8 *)(sbr_state + 0x14 + ((s32)nenv - 1 - i)));
            *(u8 *)(sbr_state + 0x78 + i) = (u8)(bord_r << 1);
        }
    } else {
        err = -1;
    }

    for (i = 0; i < (s32)nenv; i++) {
        if (*(u8 *)(sbr_state + 0x79 + i) <= *(u8 *)(sbr_state + 0x78 + i)) {
            err = -1;
            break;
        }
    }
    if (err != 0) {
        *(u32 *)(ctx + 0x2084) = 0x170;
        return -1;
    }

    *(u8 *)(sbr_state + 0x7e) = *(u8 *)(sbr_state + 0x78);
    if (nenv == 1U) {
        *(u8 *)(sbr_state + 0x7f) = *(u8 *)(sbr_state + 0x79);
        *(u8 *)(sbr_state + 0x80) = 0;
    } else if (nenv < 2U) {
        *(u32 *)(ctx + 0x2084) = 0x170;
        return -1;
    } else {
        s32 mid = aac_sbr_calc_middle_border(cls, *(u8 *)(sbr_state + 0xc), nenv);
        if (mid < 0) {
            *(u32 *)(ctx + 0x2084) = 0x171;
            return -1;
        }
        *(u8 *)(sbr_state + 0x7f) = *(u8 *)(sbr_state + 0x78 + mid);
        *(u8 *)(sbr_state + 0x80) = *(u8 *)(sbr_state + 0x78 + nenv);
    }
    return 0;
}

/* @target 0x8831ce94 0x80 aac_sbr_calc_middle_border */
s32 aac_sbr_calc_middle_border(u8 frame_class, u32 ptr, u32 nenv)
{
    ptr &= 0xffU;
    nenv &= 0xffU;
    if (frame_class == 0) {
        return (s32)(nenv >> 1);
    }
    if (frame_class == 2) {
        if (ptr > 1U) return (s32)(ptr - 1U);
        if (ptr == 0U) return 1;
        return (s32)(nenv - 1U);
    }
    if (frame_class == 1 || frame_class == 3) {
        return (ptr < 2U) ? (s32)(nenv - 1U) : (s32)(nenv - ptr + 1U);
    }
    return -1;
}
