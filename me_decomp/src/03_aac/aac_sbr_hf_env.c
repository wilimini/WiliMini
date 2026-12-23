#include "me_types.h"

extern void me_dcache_writeback_range(void *addr, u32 size);
extern void me_dcache_invalidate_range(void *addr, u32 size);
extern void vme_cmd_02(void);
extern void vme_cmd_03_start(void);
extern void vme_cmd_08(void);
extern void vme_cmd_18_sync(void);
extern void vme_cmd_21(u32 addr, u32 len);
extern void vme_dma_load_a(const void *src, u32 vme_addr, u32 len);
extern void vme_dma_load_b(void *dst, u32 vme_addr, u32 len);
extern void vme_dma_raw_a(u32 vme_dst, u32 vme_src, u32 len);
extern void jpeg_csc_helper_209b4(void);
extern void jpeg_csc_helper_209d0(void);
extern void jpeg_csc_fn_1e44c(u32 dst, s32 val, u32 len);
extern float jpeg_csc_flt_1f64c(float x);

extern u32 aac_fn_07000(u32 lo, s32 hi, u32 shift);
extern s32 aac_fn_0f1fc(u32 sr, s32 *idx_out);
extern void aac_fn_0f4b4(void);
extern void aac_helper_0f51c(void);
extern s32 aac_fn_16be4(u32 ctx, u32 sbr_elem, u32 sbr_state);
extern s32 aac_fn_17118(u32 val);
extern s32 aac_fn_19a50(s32 val, s32 exp, s32 *out_exp);
extern s32 aac_fn_1c6e4(u32 ctx, u32 sbr_elem);

extern const float g_sbr_lim_gains[4];
extern const u32 g_sbr_vme_smooth_tbl[5];
extern const u32 g_sbr_vme_smooth_c0;
extern const u32 g_sbr_phase_tbl[8];
extern const s32 g_sbr_chirp_tbl[16];
extern const u16 g_sbr_goal_sb_tbl[13];

/* Forward declarations */
s32 aac_sbr_calc_msb_env(u32 val);
s32 aac_sbr_map_env_noise(u32 ctx, u32 sbr_elem, u32 sbr_state);
s32 aac_sbr_map_harmonics(u32 ctx, u32 sbr_elem, u32 sbr_state);
s32 aac_sbr_est_curr_env(u32 ctx, u32 sbr_elem, u32 sbr_state);
s32 aac_sbr_calc_noise_sin(u32 ctx, u32 sbr_elem, u32 sbr_state);
s32 aac_sbr_calc_gains_flt(u32 ctx, u32 sbr_elem, u32 sbr_state);
s32 aac_sbr_apply_env_adjust(u32 ctx, u32 sbr_elem, u32 sbr_state);
s32 aac_sbr_calc_chirp_factors(u32 ctx, u32 sbr_state);
s32 aac_sbr_build_patch_map(u32 ctx, u32 sbr_elem);

/* @target 0x88310688 0xd4 aac_sbr_hf_adjust */
s32 aac_sbr_hf_adjust(u32 ctx, u32 sbr_elem, u32 sbr_state)
{
    s32 ret;

    ret = aac_sbr_map_env_noise(ctx, sbr_elem, sbr_state);
    if (ret != 0) return ret;
    ret = aac_sbr_map_harmonics(ctx, sbr_elem, sbr_state);
    if (ret != 0) return ret;
    ret = aac_sbr_est_curr_env(ctx, sbr_elem, sbr_state);
    if (ret != 0) return ret;
    ret = aac_sbr_calc_noise_sin(ctx, sbr_elem, sbr_state);
    if (ret != 0) return ret;
    ret = aac_sbr_calc_gains_flt(ctx, sbr_elem, sbr_state);
    if (ret != 0) return ret;
    return aac_sbr_apply_env_adjust(ctx, sbr_elem, sbr_state);
}

/* @target 0x8831075c 0x538 aac_sbr_map_env_noise */
s32 aac_sbr_map_env_noise(u32 ctx, u32 sbr_elem, u32 sbr_state)
{
    s32 env_exp[320];
    s32 *env_scale = (s32 *)(ctx + 0x15298);
    u32 noise_exp = *(u32 *)(sbr_state + 0x1c38);
    u32 m_bands = *(u8 *)(sbr_elem + 0xd6);
    u32 n_env = *(u8 *)(sbr_state + 0x6c);
    u32 n_q = *(u8 *)(sbr_state + 0x6e);
    u32 e, b, k, q;
    u32 err = 0;

    if (m_bands > 64U) { err = 0x961; goto fail; }

    for (e = 0; e < n_env; e++) {
        env_scale[e] = 23;
        for (b = 0; b < m_bands; b++) {
            *(u32 *)(ctx + 0x14d98 + (e * 64U + b) * 4U) = 0;
            env_exp[e * 64U + b] = *(s32 *)(sbr_state + 0x1238 + (e * 64U + b) * 4U);
        }
    }

    for (e = 0; e < n_env; e++) {
        u32 res = *(u8 *)(sbr_state + 4 + e);
        u32 nb = *(u8 *)(sbr_elem + 0x54 + res);
        const u8 *f_tbl = (const u8 *)(sbr_elem + 0x56 + res * 0x40);
        if (nb >= 64U) { err = 0x962; goto fail; }
        for (b = 0; b < nb; b++) {
            u32 kx = *(u8 *)(sbr_elem + 0xd7);
            if ((s32)(f_tbl[b + 1] - kx) > 64) { err = 0x963; goto fail; }
            for (k = f_tbl[b]; k < f_tbl[b + 1]; k++) {
                u32 idx = e * 64U + (k - kx);
                *(u32 *)(ctx + 0x14d98 + idx * 4U) = *(u32 *)(sbr_state + 0xd38 + (e * 64U + b) * 4U);
                env_exp[idx] = *(s32 *)(sbr_state + 0x1238 + (e * 64U + b) * 4U);
            }
        }
    }

    if (n_q + 1U > 64U) { err = 0x964; goto fail; }

    for (e = 0; e < n_env; e++) {
        for (b = 0; b < n_q; b++) {
            u32 kx = *(u8 *)(sbr_elem + 0xd7);
            u32 lo = *(u8 *)(sbr_elem + 0xda + b);
            u32 hi = *(u8 *)(sbr_elem + 0xdb + b);
            if ((s32)(hi - kx) > 64) { err = 0x965; goto fail; }
            for (k = lo; k < hi; k++) {
                u32 dst_off = ctx + 0x157ac + (e * 64U + (k - kx)) * 4U;
                u32 n_noise = *(u8 *)(sbr_state + 0x6d);
                *(u32 *)dst_off = 0;
                for (q = 0; q < n_noise; q++) {
                    if (*(u8 *)(sbr_state + 0x7e + q) <= *(u8 *)(sbr_state + 0x78 + e) &&
                        *(u8 *)(sbr_state + 0x79 + e) <= *(u8 *)(sbr_state + 0x7f + q)) {
                        *(u32 *)dst_off = *(u32 *)(sbr_state + 0x1738 + (q * 64U + b) * 4U);
                    }
                }
            }
        }
    }

    for (e = 0; e < n_env; e++) {
        s32 min_e = env_exp[e * 64U];
        u32 mask = 0;
        for (b = 0; b < m_bands; b++) {
            if (env_exp[e * 64U + b] < min_e) min_e = env_exp[e * 64U + b];
        }
        for (b = 0; b < m_bands; b++) {
            s32 v = *(s32 *)(ctx + 0x14d98 + (e * 64U + b) * 4U);
            s32 sh = env_exp[e * 64U + b] - min_e;
            u32 av;
            if (sh > 23) sh = 23;
            av = (u32)((v < 0 ? -v : v) >> (sh & 0x1f));
            mask |= av;
        }
        if (mask != 0) {
            min_e = (min_e - aac_sbr_calc_msb_env(mask)) + 23;
            for (b = 0; b < m_bands; b++) {
                s32 *vp = (s32 *)(ctx + 0x14d98 + (e * 64U + b) * 4U);
                s32 sh = env_exp[e * 64U + b] - min_e;
                if (sh < 0) {
                    s32 lsh = (-sh > 23) ? 23 : -sh;
                    *vp <<= (lsh & 0x1f);
                } else if (sh > 0) {
                    if (sh > 23) sh = 23;
                    *vp >>= (sh & 0x1f);
                }
            }
        }
        env_scale[e] = min_e;
    }

    *(u32 *)(ctx + 0x15cac) = noise_exp;
    return 0;

fail:
    *(u32 *)(ctx + 0x18984) = err;
    *(u32 *)(ctx + 0x2084) = 0x138;
    return -1;
}

/* @target 0x88310c94 0x3bc aac_sbr_map_harmonics */
s32 aac_sbr_map_harmonics(u32 ctx, u32 sbr_elem, u32 sbr_state)
{
    u8 frame_class = *(u8 *)(sbr_state + 2);
    s8 l_a = -1;
    u32 n_hi, n_env, e, b, k;
    u32 err = 0;

    jpeg_csc_fn_1e44c(ctx + 0x5f75, 0, 0x140);
    jpeg_csc_fn_1e44c(ctx + 0x60b5, 0, 0x140);

    if (frame_class == 0) {
        l_a = -1;
    } else if (frame_class == 1 || frame_class == 3) {
        s8 ptr = *(s8 *)(sbr_state + 0xc);
        l_a = (ptr == 0) ? -1 : (s8)(*(s8 *)(sbr_state + 0x6c) - ptr + 1);
    } else if (frame_class == 2) {
        u8 ptr = *(u8 *)(sbr_state + 0xc);
        l_a = (ptr < 2) ? -1 : (s8)(ptr - 1);
    }
    *(s8 *)(sbr_state + 0xa84) = l_a;

    n_hi = *(u8 *)(sbr_elem + 0x52);
    if (n_hi + 1U > 64U) { err = 0x966; goto fail; }

    n_env = *(u8 *)(sbr_state + 0x6c);
    for (e = 0; e < n_env; e++) {
        for (b = 0; b < n_hi; b++) {
            u8 harm = (*(u8 *)(sbr_state + 1) == 1) ? *(u8 *)(sbr_state + 0x28 + b) : 0;
            u32 kx = *(u8 *)(sbr_elem + 0xd7);
            u32 lo = *(u8 *)(sbr_elem + 0x96 + b);
            u32 hi = *(u8 *)(sbr_elem + 0x97 + b);
            if ((s32)(hi - kx) > 64) { err = 0x967; goto fail; }
            for (k = lo; k < hi; k++) {
                u8 act = ((s32)e < (s32)l_a) ? (*(u8 *)(sbr_state + 0xa95 + b) == 1 ? 1 : 0) : 1;
                *(u8 *)(ctx + 0x5f75 + e * 64U + (k - kx)) = (k == ((lo + hi) >> 1)) ? (u8)(act * harm) : 0;
            }
        }
    }

    for (e = 0; e < n_env; e++) {
        u8 res = *(u8 *)(sbr_state + 4 + e);
        u32 nb;
        if (res >= 2U) { err = 0x968; goto fail; }
        nb = *(u8 *)(sbr_elem + 0x54 + res);
        if (nb >= 64U) { err = 0x969; goto fail; }
        for (b = 0; b < nb; b++) {
            u32 kx = *(u8 *)(sbr_elem + 0xd7);
            u32 lo = *(u8 *)(sbr_elem + 0x56 + res * 0x40 + b);
            u32 hi = *(u8 *)(sbr_elem + 0x57 + res * 0x40 + b);
            u8 has_sin = 0;
            if ((s32)(hi - kx) > 64) { err = 0x96a; goto fail; }
            for (k = lo; k < hi; k++) {
                if (*(u8 *)(ctx + 0x5f75 + e * 64U + (k - kx)) == 1) {
                    has_sin = 1;
                    break;
                }
            }
            for (k = lo; k < hi; k++) {
                *(u8 *)(ctx + 0x60b5 + e * 64U + (k - kx)) = has_sin;
            }
        }
    }
    return 0;

fail:
    *(u32 *)(ctx + 0x18984) = err;
    *(u32 *)(ctx + 0x2084) = 0x138;
    return -1;
}

/* @target 0x88311050 0x264 aac_sbr_vme_norm_hf_qmf */
s32 aac_sbr_vme_norm_hf_qmf(u32 ctx, u32 sbr_elem, u32 sbr_state)
{
    u32 kx = *(u8 *)(sbr_elem + 0xd7);
    u32 m_bands = *(u8 *)(sbr_elem + 0xd6);
    s32 t0 = (s32)(*(u8 *)(sbr_state + 0x78)) + 2;
    s32 nt = ((s32)(*(u8 *)(sbr_state + 0x78 + *(u8 *)(sbr_state + 0x6c))) + 2) - t0;
    s32 exp = **(s32 **)(sbr_state + 0xa88);
    u32 base = (u32)(t0 * 64) + kx;
    s32 peak, sh;

    (void)ctx;
    vme_cmd_02();
    *(volatile u32 *)0x440f80a0 = m_bands + 0xffffU;
    *(volatile u32 *)0x440f80a4 = (u32)(nt * 64) + 0x00407fc0U;
    *(volatile u32 *)0x440f80bc = 0x00017fffU + (u32)nt;
    *(volatile u32 *)0x440f809c = base + 0x860005feU;
    *(volatile u32 *)0x440f812c = base + 0x860015feU;
    *(volatile u32 *)0x440f8000 = 0x0210c000U;
    *(volatile u32 *)0x440f8008 = 0x0310c000U;
    *(volatile u32 *)0x440f8074 = 0x0000aa88U;
    *(volatile u32 *)0x440f8078 = 0x0000aa88U;
    *(volatile u32 *)0x440f80b4 = 0x80060500U;
    *(volatile u32 *)0x440f8144 = 0x80061500U;
    *(volatile u32 *)0x440f80b8 = *(volatile u32 *)0x440f80a0;
    *(volatile u32 *)0x440f8130 = *(volatile u32 *)0x440f80a0;
    *(volatile u32 *)0x440f8134 = *(volatile u32 *)0x440f80a4;
    *(volatile u32 *)0x440f8148 = *(volatile u32 *)0x440f80a0;
    *(volatile u32 *)0x440f814c = *(volatile u32 *)0x440f80bc;
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();

    peak = (*(volatile s32 *)0x44005400 > *(volatile s32 *)0x44001400)
         ? *(volatile s32 *)0x44005400 : *(volatile s32 *)0x44001400;
    sh = 23 - aac_sbr_calc_msb_env((u32)peak);
    if (sh > 23) sh = 23;
    if (peak == 0) {
        exp = 23;
    } else {
        vme_cmd_02();
        *(volatile u32 *)0x440f80a0 = m_bands + 0xffffU;
        *(volatile u32 *)0x440f80a4 = (u32)(nt * 64) + 0x00407fc0U;
        *(volatile u32 *)0x440f809c = base + 0x860005feU;
        *(volatile u32 *)0x440f812c = base + 0x860015feU;
        *(volatile u32 *)0x440f80b4 = base + 0x860605feU;
        *(volatile u32 *)0x440f8144 = base + 0x860615feU;
        *(volatile u32 *)0x440f8000 = 0x020a4000U;
        *(volatile u32 *)0x440f8008 = 0x030a4000U;
        *(volatile u32 *)0x440f8074 = 0x0000aa88U;
        *(volatile u32 *)0x440f8078 = 0x0000aa88U;
        *(volatile u32 *)0x440f8024 = (u32)sh;
        *(volatile u32 *)0x440f8034 = (u32)sh;
        *(volatile u32 *)0x440f80b8 = *(volatile u32 *)0x440f80a0;
        *(volatile u32 *)0x440f80bc = *(volatile u32 *)0x440f80a4;
        *(volatile u32 *)0x440f8130 = *(volatile u32 *)0x440f80a0;
        *(volatile u32 *)0x440f8134 = *(volatile u32 *)0x440f80a4;
        *(volatile u32 *)0x440f8148 = *(volatile u32 *)0x440f80a0;
        *(volatile u32 *)0x440f814c = *(volatile u32 *)0x440f80a4;
        vme_cmd_18_sync();
        jpeg_csc_helper_209d0();
        exp += sh;
    }
    **(s32 **)(sbr_state + 0xa88) = exp;
    return exp;
}

/* @target 0x883112b4 0x3a8 aac_sbr_vme_est_env_interp */
s32 aac_sbr_vme_est_env_interp(u32 ctx, u32 sbr_elem, u32 sbr_state, s32 qmf_exp)
{
    u32 kx = *(u8 *)(sbr_elem + 0xd7);
    u32 n_env = *(u8 *)(sbr_state + 0x6c);
    u32 m_bands = *(u8 *)(sbr_elem + 0xd6);
    u32 e, b;

    vme_cmd_02();
    *(volatile u32 *)0x440f8000 = 0x4224001fU;
    *(volatile u32 *)0x440f8004 = 0x42240008U;
    *(volatile u32 *)0x440f8008 = 0x6324001fU;
    *(volatile u32 *)0x440f800c = 0x63240008U;
    *(volatile u32 *)0x440f8074 = 0x0000aa88U;
    *(volatile u32 *)0x440f8078 = 0x00001010U;
    *(volatile u32 *)0x440f80b4 = 0x80060000U;
    *(volatile u32 *)0x440f80fc = 0x800607ffU;
    jpeg_csc_helper_209b4();
    vme_cmd_08();
    vme_cmd_03_start();

    for (e = 0; e < n_env; e++) {
        s32 inv_exp = 0;
        s32 dt = (s32)(*(u8 *)(sbr_state + 0x79 + e)) - (s32)(*(u8 *)(sbr_state + 0x78 + e));
        s32 inv_dt = aac_fn_19a50(dt, 0, &inv_exp);
        s32 t0 = (s32)(*(u8 *)(sbr_state + 0x78 + e)) + 2;
        u32 t1 = (u32)(*(u8 *)(sbr_state + 0x79 + e)) + 1U;
        u32 span = t1 - (u32)t0;

        if (inv_dt == 0) {
            *(u32 *)(ctx + 0x2084) = 0x165;
            return -1;
        }
        *(volatile u32 *)0x440f80a0 = span * 64U + 0x00400000U;
        *(volatile u32 *)0x440f80b8 = span + 0x10000U;
        *(volatile u32 *)0x440f8100 = span + 0x10000U;
        *(volatile u32 *)0x440f8130 = span * 64U + 0x00400000U;
        jpeg_csc_helper_209b4();
        vme_cmd_08();
        vme_cmd_03_start();

        for (b = 0; b < m_bands; b++) {
            u32 addr = (u32)(t0 * 64) + kx + b;
            s32 re_hi, im_hi, re_lo, im_lo, msb, msb2, sum, nrg;
            s64 prod;

            if (t1 >= 0x28U) {
                *(u32 *)(ctx + 0x2084) = 0x138;
                *(u32 *)(ctx + 0x18984) = 0x96b;
                return -1;
            }
            *(volatile u32 *)0x440f809c = addr + 0x840005feU;
            *(volatile u32 *)0x440f812c = addr + 0x840015feU;
            vme_cmd_18_sync();
            jpeg_csc_helper_209d0();
            re_hi = *(volatile s32 *)0x44000000;
            im_hi = *(volatile s32 *)0x44004000;
            re_lo = (s32)(*(volatile u32 *)0x44003ffc & 0x7fffffU);
            im_lo = (s32)(*(volatile u32 *)0x44007ffc & 0x7fffffU);
            msb = aac_sbr_calc_msb_env((u32)re_hi);
            msb2 = aac_sbr_calc_msb_env((u32)im_hi);
            if (msb2 > msb) msb = msb2;
            {
                u32 vr = (u32)(re_hi << ((23 - msb) & 0x1f)) | (u32)(re_lo >> (msb & 0x1f));
                u32 vi = (u32)(im_hi << ((23 - msb) & 0x1f)) | (u32)(im_lo >> (msb & 0x1f));
                u32 s = vr + vi;
                sum = (s32)aac_fn_07000(s, ((s32)vr >> 31) + ((s32)vi >> 31) + (s32)(s < vi), 1);
            }
            prod = (s64)sum * (s64)inv_dt;
            nrg = (s32)aac_fn_07000((u32)prod, (s32)(prod >> 32), 23);
            *(s32 *)(ctx + 0x15cb0 + (e * 64U + b) * 4U) = nrg;
            *(s32 *)(ctx + 0x161b0 + (e * 64U + b) * 4U) = (qmf_exp * 2 - msb) + inv_exp - 32;
        }
    }
    return 0;
}

/* @target 0x8831165c 0x46c aac_sbr_vme_est_env_band */
s32 aac_sbr_vme_est_env_band(u32 ctx, u32 sbr_elem, u32 sbr_state, s32 qmf_exp)
{
    u32 n_env = *(u8 *)(sbr_state + 0x6c);
    u32 e, b, k;

    vme_cmd_02();
    *(volatile u32 *)0x440f8000 = 0x4224001fU;
    *(volatile u32 *)0x440f8004 = 0x42240008U;
    *(volatile u32 *)0x440f8008 = 0x6324001fU;
    *(volatile u32 *)0x440f800c = 0x63240008U;
    *(volatile u32 *)0x440f8074 = 0x0000aa88U;
    *(volatile u32 *)0x440f8078 = 0x00001010U;
    *(volatile u32 *)0x440f80b4 = 0x80060000U;
    *(volatile u32 *)0x440f80fc = 0x800607ffU;
    jpeg_csc_helper_209b4();
    vme_cmd_08();
    vme_cmd_03_start();

    for (e = 0; e < n_env; e++) {
        u32 res = *(u8 *)(sbr_state + 4 + e);
        u32 nb = *(u8 *)(sbr_elem + 0x54 + res);
        s32 t0 = (s32)(*(u8 *)(sbr_state + 0x78 + e)) + 2;
        u32 t1 = (u32)(*(u8 *)(sbr_state + 0x79 + e)) + 1U;
        u32 span = t1 - (u32)t0;

        if (nb >= 64U) { *(u32 *)(ctx + 0x2084) = 0x138; *(u32 *)(ctx + 0x18984) = 0x96c; return -1; }
        if (t1 >= 0x28U) { *(u32 *)(ctx + 0x2084) = 0x138; *(u32 *)(ctx + 0x18984) = 0x96d; return -1; }

        *(volatile u32 *)0x440f80a0 = span * 64U + 0x00400000U;
        *(volatile u32 *)0x440f80b8 = span + 0x10000U;
        *(volatile u32 *)0x440f8100 = span + 0x10000U;
        *(volatile u32 *)0x440f8130 = span * 64U + 0x00400000U;
        jpeg_csc_helper_209b4();
        vme_cmd_08();
        vme_cmd_03_start();

        for (b = 0; b < nb; b++) {
            u32 lo = *(u8 *)(sbr_elem + 0x56 + res * 0x40 + b);
            u32 hi = (*(u8 *)(sbr_elem + 0x57 + res * 0x40 + b) - 1U) & 0xffU;
            s32 df = (s32)(hi - lo);
            s32 dt = (s32)(*(u8 *)(sbr_state + 0x79 + e)) - (s32)(*(u8 *)(sbr_state + 0x78 + e));
            s32 inv_exp = 0;
            s32 inv_n = aac_fn_19a50(dt * (df + 1), 0, &inv_exp);
            u32 addr;
            s32 re_hi, im_hi, re_lo, im_lo, msb, msb2, sum, nrg;
            s64 prod;

            if (inv_n == 0) { *(u32 *)(ctx + 0x2084) = 0x165; return -1; }
            if (hi >= 64U) { *(u32 *)(ctx + 0x2084) = 0x138; *(u32 *)(ctx + 0x18984) = 0x96e; return -1; }

            addr = (u32)(t0 * 64) + lo;
            *(volatile u32 *)0x440f809c = addr + 0x860005feU;
            *(volatile u32 *)0x440f812c = addr + 0x860015feU;
            *(volatile u32 *)0x440f80a4 = (u32)df + 0x18000U;
            *(volatile u32 *)0x440f80bc = (u32)df + 0x18000U;
            *(volatile u32 *)0x440f8104 = (u32)df + 0x18000U;
            *(volatile u32 *)0x440f8134 = (u32)df + 0x18000U;
            vme_cmd_18_sync();
            jpeg_csc_helper_209d0();
            re_hi = *(volatile s32 *)0x44000000;
            im_hi = *(volatile s32 *)0x44004000;
            re_lo = (s32)(*(volatile u32 *)0x44003ffc & 0x7fffffU);
            im_lo = (s32)(*(volatile u32 *)0x44007ffc & 0x7fffffU);
            msb = aac_sbr_calc_msb_env((u32)re_hi);
            msb2 = aac_sbr_calc_msb_env((u32)im_hi);
            if (msb2 > msb) msb = msb2;
            {
                u32 vr = (u32)(re_hi << ((23 - msb) & 0x1f)) | (u32)(re_lo >> (msb & 0x1f));
                u32 vi = (u32)(im_hi << ((23 - msb) & 0x1f)) | (u32)(im_lo >> (msb & 0x1f));
                u32 s = vr + vi;
                sum = (s32)aac_fn_07000(s, ((s32)vr >> 31) + ((s32)vi >> 31) + (s32)(s < vi), 1);
            }
            prod = (s64)sum * (s64)inv_n;
            nrg = (s32)aac_fn_07000((u32)prod, (s32)(prod >> 32), 23);
            for (k = lo; k <= hi; k++) {
                u32 kx = *(u8 *)(sbr_elem + 0xd7);
                u32 idx = e * 64U + (k - kx);
                *(s32 *)(ctx + 0x15cb0 + idx * 4U) = nrg;
                *(s32 *)(ctx + 0x161b0 + idx * 4U) = (qmf_exp * 2 - msb) + inv_exp - 32;
            }
        }
    }
    return 0;
}

/* @target 0x88311ac8 0x134 aac_sbr_est_curr_env */
s32 aac_sbr_est_curr_env(u32 ctx, u32 sbr_elem, u32 sbr_state)
{
    s32 e, b, qmf_exp, ret;
    u32 err = 0;

    if (*(u8 *)(sbr_state + 0x78 + *(u8 *)(sbr_state + 0x6c)) + 2U >= 0x29U) {
        err = 0x96f;
        goto fail;
    }
    if ((u32)(*(u8 *)(sbr_elem + 0xd7)) + (u32)(*(u8 *)(sbr_elem + 0xd6)) >= 0x41U) {
        err = 0x970;
        goto fail;
    }
    for (e = 0; e < 5; e++) {
        for (b = 0; b < 64; b++) {
            *(u32 *)(ctx + 0x161b0 + (u32)(e * 64 + b) * 4U) = 23;
        }
    }
    qmf_exp = aac_sbr_vme_norm_hf_qmf(ctx, sbr_elem, sbr_state);
    if (*(u8 *)(sbr_elem + 0xe) == 1) {
        ret = aac_sbr_vme_est_env_interp(ctx, sbr_elem, sbr_state, qmf_exp);
    } else {
        ret = aac_sbr_vme_est_env_band(ctx, sbr_elem, sbr_state, qmf_exp);
    }
    return (ret == 0) ? 0 : -1;

fail:
    *(u32 *)(ctx + 0x18984) = err;
    *(u32 *)(ctx + 0x2084) = 0x138;
    return -1;
}

/* @target 0x88311bfc 0xe8 aac_sbr_clamp_noise_exp */
s32 aac_sbr_clamp_noise_exp(u32 ctx, u32 sbr_elem, u32 sbr_state, s32 noise_exp)
{
    u32 n_env, m_bands, e, b;

    if (noise_exp <= 22) {
        return noise_exp;
    }
    n_env = *(u8 *)(sbr_state + 0x6c);
    m_bands = *(u8 *)(sbr_elem + 0xd6);
    if (noise_exp - 22 < 24) {
        u32 sh = (u32)(noise_exp - 22) & 0x1fU;
        for (e = 0; e < n_env; e++) {
            for (b = 0; b < m_bands; b++) {
                *(s32 *)(ctx + 0x157ac + (e * 64U + b) * 4U) >>= sh;
            }
        }
    } else {
        for (e = 0; e < n_env; e++) {
            for (b = 0; b < m_bands; b++) {
                *(u32 *)(ctx + 0x157ac + (e * 64U + b) * 4U) = 0;
            }
        }
    }
    return 22;
}

/* @target 0x88311ce4 0x1f8 aac_sbr_norm_noise_levels */
s32 aac_sbr_norm_noise_levels(u32 ctx, u32 sbr_elem, u32 sbr_state)
{
    const s32 *exp_tbl = (const s32 *)(ctx + 0x17ac4);
    u32 n_env = *(u8 *)(sbr_state + 0x6c);
    u32 m_bands = *(u8 *)(sbr_elem + 0xd6);
    s32 min_e = exp_tbl[0];
    u32 mask = 0;
    u32 e, b;

    for (e = 0; e < n_env; e++) {
        for (b = 0; b < m_bands; b++) {
            if (exp_tbl[e * 64U + b] < min_e) min_e = exp_tbl[e * 64U + b];
        }
    }
    for (e = 0; e < n_env; e++) {
        for (b = 0; b < m_bands; b++) {
            s32 v = *(s32 *)(ctx + 0x175bc + (e * 64U + b) * 4U);
            s32 sh = exp_tbl[e * 64U + b] - min_e;
            if (sh > 23) sh = 23;
            mask |= (u32)((v < 0 ? -v : v) >> (sh & 0x1f));
        }
    }
    if (mask != 0) {
        min_e += 23 - aac_sbr_calc_msb_env(mask);
        for (e = 0; e < n_env; e++) {
            for (b = 0; b < m_bands; b++) {
                s32 *vp = (s32 *)(ctx + 0x175bc + (e * 64U + b) * 4U);
                s32 sh = exp_tbl[e * 64U + b] - min_e;
                if (sh < 0) {
                    *vp = (sh <= -24) ? 0 : (*vp << ((-sh) & 0x1f));
                } else {
                    if (sh > 23) sh = 23;
                    *vp >>= (sh & 0x1f);
                }
            }
        }
    }
    return min_e;
}

/* @target 0x88311edc 0x1f8 aac_sbr_norm_sin_levels */
s32 aac_sbr_norm_sin_levels(u32 ctx, u32 sbr_elem, u32 sbr_state)
{
    const s32 *exp_tbl = (const s32 *)(ctx + 0x17fc4);
    u32 n_env = *(u8 *)(sbr_state + 0x6c);
    u32 m_bands = *(u8 *)(sbr_elem + 0xd6);
    s32 min_e = exp_tbl[0];
    u32 mask = 0;
    u32 e, b;

    for (e = 0; e < n_env; e++) {
        for (b = 0; b < m_bands; b++) {
            if (exp_tbl[e * 64U + b] < min_e) min_e = exp_tbl[e * 64U + b];
        }
    }
    for (e = 0; e < n_env; e++) {
        for (b = 0; b < m_bands; b++) {
            s32 v = *(s32 *)(ctx + 0x170b8 + (e * 64U + b) * 4U);
            s32 sh = exp_tbl[e * 64U + b] - min_e;
            if (sh > 23) sh = 23;
            mask |= (u32)((v < 0 ? -v : v) >> (sh & 0x1f));
        }
    }
    if (mask != 0) {
        min_e += 23 - aac_sbr_calc_msb_env(mask);
        for (e = 0; e < n_env; e++) {
            for (b = 0; b < m_bands; b++) {
                s32 *vp = (s32 *)(ctx + 0x170b8 + (e * 64U + b) * 4U);
                s32 sh = exp_tbl[e * 64U + b] - min_e;
                if (sh < 0) {
                    *vp = (sh <= -24) ? 0 : (*vp << ((-sh) & 0x1f));
                } else {
                    if (sh > 23) sh = 23;
                    *vp >>= (sh & 0x1f);
                }
            }
        }
    }
    return min_e;
}

/* @target 0x883120d4 0x360 aac_sbr_calc_noise_sin */
s32 aac_sbr_calc_noise_sin(u32 ctx, u32 sbr_elem, u32 sbr_state)
{
    u32 m_bands = *(u8 *)(sbr_elem + 0xd6);
    u32 n_env = *(u8 *)(sbr_state + 0x6c);
    s32 noise_exp, one_q;
    u32 e, b;

    if (m_bands >= 65U) {
        *(u32 *)(ctx + 0x18984) = 0x971;
        *(u32 *)(ctx + 0x2084) = 0x138;
        return -1;
    }
    noise_exp = aac_sbr_clamp_noise_exp(ctx, sbr_elem, sbr_state, *(s32 *)(ctx + 0x15cac));
    *(s32 *)(ctx + 0x15cac) = noise_exp;
    one_q = 1 << (noise_exp & 0x1f);

    for (e = 0; e < n_env; e++) {
        s32 e_exp = *(s32 *)(ctx + 0x15298 + e * 4U);
        for (b = 0; b < m_bands; b++) {
            u32 off = (e * 64U + b) * 4U;
            s32 q_val = *(s32 *)(ctx + 0x157ac + off);
            s32 e_val = *(s32 *)(ctx + 0x14d98 + off);
            s32 denom = one_q + q_val;
            s32 inv_exp = 0;
            s32 inv_d, tmp;
            s64 p;
            u8 sin_flag;

            denom = (s32)aac_fn_07000((u32)denom, denom >> 31, 1);
            if (denom == 0) {
                *(u32 *)(ctx + 0x2084) = 0x165;
                return -1;
            }
            inv_d = aac_fn_19a50(denom, noise_exp - 1, &inv_exp);
            p = (s64)e_val * (s64)q_val;
            tmp = (s32)aac_fn_07000((u32)p, (s32)(p >> 32), 23);
            p = (s64)tmp * (s64)inv_d;
            *(u32 *)(ctx + 0x175bc + off) = aac_fn_07000((u32)p, (s32)(p >> 32), 23);
            *(s32 *)(ctx + 0x17ac4 + off) = e_exp + noise_exp + inv_exp - 46;

            sin_flag = *(u8 *)(ctx + 0x5f75 + e * 64U + b);
            if (sin_flag == 0) {
                *(u32 *)(ctx + 0x170b8 + off) = 0;
                *(u32 *)(ctx + 0x17fc4 + off) = 0;
            } else {
                p = (s64)e_val * (s64)sin_flag;
                tmp = (s32)aac_fn_07000((u32)p, (s32)(p >> 32), 7);
                p = (s64)tmp * (s64)inv_d;
                *(u32 *)(ctx + 0x170b8 + off) = aac_fn_07000((u32)p, (s32)(p >> 32), 23);
                *(s32 *)(ctx + 0x17fc4 + off) = e_exp + inv_exp - 30;
            }
        }
    }

    *(s32 *)(ctx + 0x17abc) = aac_sbr_norm_noise_levels(ctx, sbr_elem, sbr_state);
    *(s32 *)(ctx + 0x175b8) = aac_sbr_norm_sin_levels(ctx, sbr_elem, sbr_state);
    return 0;
}

/* @target 0x88312434 0xec aac_sbr_flt_to_exp */
s32 aac_sbr_flt_to_exp(float val)
{
    s32 msb;
    s32 exp = 0;
    s32 iter = 0;

    if (val == 0.0f) {
        return 23;
    }
    if (val == 8388607.0f) {
        return 0;
    }
    if (val > 8388607.0f) {
        while (iter < 128) {
            val *= 0.5f;
            iter++;
            exp--;
            if (val < 8388607.0f) break;
        }
        return exp;
    }
    msb = aac_sbr_calc_msb_env((u32)(s32)val);
    if (msb < 1) {
        while (iter < 128) {
            val += val;
            iter++;
            if (val > 8388607.0f) break;
            exp++;
        }
        return exp;
    }
    return 23 - msb;
}

/* @target 0x88312520 0x100 aac_sbr_flt_to_fixed */
s32 aac_sbr_flt_to_fixed(float val, s32 shift)
{
    float scale;
    s32 i;

    if (shift < 0) {
        s32 s = -shift;
        if (s < 31) {
            scale = 1.0f / (float)(1 << s);
        } else {
            scale = 1.0f / 1073741824.0f;
            for (i = 30; i < s; i++) scale *= 0.5f;
        }
    } else if (shift < 31) {
        scale = (float)(1 << shift);
    } else {
        scale = 1073741824.0f;
        for (i = 30; i < shift; i++) scale += scale;
    }
    val = val * scale + 0.5f;
    if (val == 8388608.0f) {
        return 8388607;
    }
    return (s32)val;
}

/* @target 0x88312620 0xbc aac_sbr_fixed_to_flt */
float aac_sbr_fixed_to_flt(s32 val, s32 shift)
{
    float f = (float)val;
    s32 i;

    if (shift < 0) {
        s32 s = -shift;
        if (s < 31) {
            f *= (float)(1 << s);
        } else {
            f *= 1073741824.0f;
            for (i = 30; i < s; i++) f += f;
        }
    } else if (shift < 31) {
        f /= (float)(1 << shift);
    } else {
        f /= 1073741824.0f;
        for (i = 30; i < shift; i++) f *= 0.5f;
    }
    return f;
}

/* @target 0x883126dc 0xd20 aac_sbr_calc_gains_flt */
s32 aac_sbr_calc_gains_flt(u32 ctx, u32 sbr_elem, u32 sbr_state)
{
    float e_orig[320];
    float q_orig[320];
    float e_curr[320];
    float s_m[320];
    float q_m[320];
    float q_m_lim[320];
    float g_temp[320];
    float g_lim[320];
    float sum_e_orig[320];
    float g_max[320];
    float g_max_band[320];
    float boost[320];
    u32 m_bands = *(u8 *)(sbr_elem + 0xd6);
    u32 n_lim = *(u8 *)(sbr_elem + 0x15a);
    u32 n_env = *(u8 *)(sbr_state + 0x6c);
    s32 l_a = *(s8 *)(sbr_state + 0xa84);
    s32 prev_l_a = *(s8 *)(sbr_state + 0xce4);
    u32 kx = *(u8 *)(sbr_elem + 0xd7);
    u32 e, b, k;
    s32 g_exp, q_exp, s_exp;
    float max_v;

    if (m_bands >= 65U) { *(u32 *)(ctx + 0x18984) = 0x972; *(u32 *)(ctx + 0x2084) = 0x138; return -1; }
    if (n_lim + 1U >= 65U) { *(u32 *)(ctx + 0x18984) = 0x973; *(u32 *)(ctx + 0x2084) = 0x138; return -1; }

    for (e = 0; e < n_env; e++) {
        for (b = 0; b < m_bands; b++) {
            u32 idx = e * 64U + b;
            e_orig[idx] = aac_sbr_fixed_to_flt(*(s32 *)(ctx + 0x14d98 + idx * 4U), *(s32 *)(ctx + 0x15298 + e * 4U));
            q_orig[idx] = aac_sbr_fixed_to_flt(*(s32 *)(ctx + 0x157ac + idx * 4U), *(s32 *)(ctx + 0x15cac));
            e_curr[idx] = aac_sbr_fixed_to_flt(*(s32 *)(ctx + 0x15cb0 + idx * 4U), *(s32 *)(ctx + 0x161b0 + idx * 4U));
            q_m[idx] = aac_sbr_fixed_to_flt(*(s32 *)(ctx + 0x175bc + idx * 4U), *(s32 *)(ctx + 0x17abc));
            s_m[idx] = aac_sbr_fixed_to_flt(*(s32 *)(ctx + 0x170b8 + idx * 4U), *(s32 *)(ctx + 0x175b8));
        }
    }

    for (e = 0; e < n_env; e++) {
        float delta = ((s32)e != l_a && (s32)e != prev_l_a) ? 1.0f : 0.0f;
        for (b = 0; b < m_bands; b++) {
            u32 idx = e * 64U + b;
            if (*(u8 *)(ctx + 0x60b5 + idx) == 0) {
                float d = delta * q_orig[idx] + 1.0f;
                if (e_curr[idx] * d + 1.0f == 0.0f) { *(u32 *)(ctx + 0x2084) = 0x165; return -1; }
                g_temp[idx] = e_orig[idx] / ((e_curr[idx] + 1.0f) * d);
            } else {
                float d1 = e_curr[idx] + 1.0f;
                float d2 = q_orig[idx] + 1.0f;
                if (d1 == 0.0f || d2 == 0.0f) { *(u32 *)(ctx + 0x2084) = 0x165; return -1; }
                g_temp[idx] = (e_orig[idx] / d1) * (q_orig[idx] / d2);
            }
        }
    }

    for (e = 0; e < n_env; e++) {
        for (b = 0; b < n_lim; b++) {
            s32 lo = (s32)(*(u8 *)(sbr_elem + 0x11a + b)) - (s32)kx;
            s32 hi = (s32)(*(u8 *)(sbr_elem + 0x11b + b)) - (s32)kx - 1;
            float se = 1e-12f, sc = 1e-12f;
            if (hi >= 64) { *(u32 *)(ctx + 0x18984) = 0x974; *(u32 *)(ctx + 0x2084) = 0x138; return -1; }
            for (k = (u32)lo; (s32)k <= hi; k++) {
                se += e_orig[e * 64U + k];
                sc += e_curr[e * 64U + k];
            }
            sum_e_orig[e * 64U + b] = se;
            g_max[e * 64U + b] = (sc == 0.0f) ? 1e10f : (se / sc) * g_sbr_lim_gains[*(u8 *)(sbr_elem + 0xd)];
        }
    }

    for (e = 0; e < n_env; e++) {
        for (b = 0; b < n_lim; b++) {
            u32 lo = *(u8 *)(sbr_elem + 0x11a + b);
            u32 hi = *(u8 *)(sbr_elem + 0x11b + b);
            float gm = (g_max[e * 64U + b] < 1e10f) ? g_max[e * 64U + b] : 1e10f;
            for (k = 0; k < m_bands; k++) {
                if (k + kx >= lo && k + kx < hi) {
                    g_max_band[e * 64U + k] = gm;
                    if (g_temp[e * 64U + k] < gm) {
                        q_m_lim[e * 64U + k] = q_m[e * 64U + k];
                        g_lim[e * 64U + k] = g_temp[e * 64U + k];
                    } else {
                        if (g_temp[e * 64U + k] == 0.0f) { *(u32 *)(ctx + 0x2084) = 0x165; return -1; }
                        q_m_lim[e * 64U + k] = q_m[e * 64U + k] * (gm / g_temp[e * 64U + k]);
                        g_lim[e * 64U + k] = gm;
                    }
                }
            }
        }
    }

    for (e = 0; e < n_env; e++) {
        for (b = 0; b < n_lim; b++) {
            s32 lo = (s32)(*(u8 *)(sbr_elem + 0x11a + b)) - (s32)kx;
            s32 hi = (s32)(*(u8 *)(sbr_elem + 0x11b + b)) - (s32)kx - 1;
            float acc = 1e-12f;
            float g_boost;
            if (lo < 0 || hi >= 64) { *(u32 *)(ctx + 0x18984) = 0x975; *(u32 *)(ctx + 0x2084) = 0x138; return -1; }
            for (k = (u32)lo; (s32)k <= hi; k++) {
                u32 idx = e * 64U + k;
                float term = e_curr[idx] * g_lim[idx] + s_m[idx];
                if (s_m[idx] == 0.0f && (s32)e != l_a && (s32)e != prev_l_a) {
                    term += q_m_lim[idx];
                }
                acc += term;
            }
            if (acc == 0.0f) { *(u32 *)(ctx + 0x2084) = 0x165; return -1; }
            g_boost = sum_e_orig[e * 64U + b] / acc;
            if (g_boost > 2.5118864f) g_boost = 2.5118864f;
            for (k = (u32)lo; (s32)k <= hi && k < m_bands; k++) {
                boost[e * 64U + k] = g_boost;
            }
        }
    }

    for (e = 0; e < n_env; e++) {
        for (b = 0; b < m_bands; b++) {
            u32 idx = e * 64U + b;
            float gb = boost[idx];
            g_lim[idx] = jpeg_csc_flt_1f64c(g_lim[idx] * gb);
            q_m_lim[idx] = jpeg_csc_flt_1f64c(q_m_lim[idx] * gb);
            s_m[idx] = jpeg_csc_flt_1f64c(s_m[idx] * gb);
        }
    }

    /* Convert Q_m_lim, G_lim, S_m to fixed-point and store into VME SRAM */
    max_v = (q_m_lim[0] < 0.0f) ? -q_m_lim[0] : q_m_lim[0];
    for (e = 0; e < n_env; e++) {
        for (b = 0; b < m_bands; b++) {
            float v = q_m_lim[e * 64U + b];
            if (v < 0.0f) v = -v;
            if (v > max_v) max_v = v;
        }
    }
    q_exp = aac_sbr_flt_to_exp(max_v);
    for (e = 0; e < n_env; e++) {
        for (b = 0; b < m_bands; b++) {
            *(volatile s32 *)(0x44004500U + (e * 64U + b) * 4U) = aac_sbr_flt_to_fixed(q_m_lim[e * 64U + b], q_exp);
        }
    }

    max_v = (g_lim[0] < 0.0f) ? -g_lim[0] : g_lim[0];
    for (e = 0; e < n_env; e++) {
        for (b = 0; b < m_bands; b++) {
            float v = g_lim[e * 64U + b];
            if (v < 0.0f) v = -v;
            if (v > max_v) max_v = v;
        }
    }
    g_exp = aac_sbr_flt_to_exp(max_v);
    for (e = 0; e < n_env; e++) {
        for (b = 0; b < m_bands; b++) {
            *(volatile s32 *)(0x44000500U + (e * 64U + b) * 4U) = aac_sbr_flt_to_fixed(g_lim[e * 64U + b], g_exp);
        }
    }

    max_v = (s_m[0] < 0.0f) ? -s_m[0] : s_m[0];
    for (e = 0; e < n_env; e++) {
        for (b = 0; b < m_bands; b++) {
            float v = s_m[e * 64U + b];
            if (v < 0.0f) v = -v;
            if (v > max_v) max_v = v;
        }
    }
    s_exp = aac_sbr_flt_to_exp(max_v);
    for (e = 0; e < n_env; e++) {
        for (b = 0; b < m_bands; b++) {
            *(volatile s32 *)(0x44004f00U + (e * 64U + b) * 4U) = aac_sbr_flt_to_fixed(s_m[e * 64U + b], s_exp);
        }
    }

    *(s32 *)(ctx + 0x16bb0) = g_exp;
    *(s32 *)(ctx + 0x170b4) = q_exp;
    *(s32 *)(ctx + 0x175b8) = s_exp;
    return 0;
}

/* @target 0x883133fc 0x24 aac_sbr_reset_smooth_ptrs */
void aac_sbr_reset_smooth_ptrs(u32 sbr_state)
{
    s32 i;
    for (i = 0; i < 4; i++) {
        *(u32 *)(sbr_state + 0x41c8 + (u32)i * 4U) = 0x140;
        *(u32 *)(sbr_state + 0x41dc + (u32)i * 4U) = 0x140;
    }
}

/* @target 0x88313420 0x328 aac_sbr_vme_load_smooth_hist */
void aac_sbr_vme_load_smooth_hist(u32 ctx, u32 sbr_elem, u32 sbr_state,
                                  s32 *g_exp, s32 *q_exp, s32 *g_prev_exp, s32 *q_prev_exp)
{
    u32 m_bands = *(u8 *)(sbr_elem + 0xd6);
    u32 n_env = *(u8 *)(sbr_state + 0x6c);
    s32 i, b;

    (void)ctx;
    for (i = 0; i < 4; i++) {
        for (b = 0; b < (s32)m_bands; b++) {
            u32 off = (u32)(i * 64 + b) * 4U;
            *(volatile u32 *)(0x44000a00U + off) = *(u32 *)(sbr_state + 0x3748 + off);
            *(volatile u32 *)(0x44004a00U + off) = *(u32 *)(sbr_state + 0x3c88 + off);
        }
    }

    if (*g_prev_exp != *g_exp) {
        vme_cmd_02();
        *(volatile u32 *)0x440f80a0 = m_bands + 0xffffU;
        *(volatile u32 *)0x440f8000 = 0x020ac000U;
        if (*g_exp < *g_prev_exp) {
            *(volatile u32 *)0x440f8024 = (u32)(*g_prev_exp - *g_exp);
            *(volatile u32 *)0x440f809c = 0x86000280U;
            *(volatile u32 *)0x440f80a4 = 0x004080c0U;
            *(volatile u32 *)0x440f80b4 = 0x86060280U;
            *(volatile u32 *)0x440f80bc = 0x004080c0U;
            *g_prev_exp = *g_exp;
        } else {
            *(volatile u32 *)0x440f8024 = (u32)(*g_exp - *g_prev_exp);
            *(volatile u32 *)0x440f809c = 0x86000140U;
            *(volatile u32 *)0x440f80a4 = n_env * 64U + 0x00407fc0U;
            *(volatile u32 *)0x440f80b4 = 0x86060140U;
            *(volatile u32 *)0x440f80bc = n_env * 64U + 0x00407fc0U;
            *g_exp = *g_prev_exp;
        }
        *(volatile u32 *)0x440f80b8 = *(volatile u32 *)0x440f80a0;
        vme_cmd_18_sync();
        jpeg_csc_helper_209d0();
    }

    if (*q_prev_exp != *q_exp) {
        vme_cmd_02();
        *(volatile u32 *)0x440f8130 = m_bands + 0xffffU;
        *(volatile u32 *)0x440f8008 = 0x030ac000U;
        if (*q_exp < *q_prev_exp) {
            *(volatile u32 *)0x440f8034 = (u32)(*q_prev_exp - *q_exp);
            *(volatile u32 *)0x440f812c = 0x86000280U;
            *(volatile u32 *)0x440f8134 = 0x004080c0U;
            *(volatile u32 *)0x440f8144 = 0x86060280U;
            *(volatile u32 *)0x440f814c = 0x004080c0U;
            *q_prev_exp = *q_exp;
        } else {
            *(volatile u32 *)0x440f8034 = (u32)(*q_exp - *q_prev_exp);
            *(volatile u32 *)0x440f812c = 0x86000140U;
            *(volatile u32 *)0x440f8134 = n_env * 64U + 0x00407fc0U;
            *(volatile u32 *)0x440f8144 = 0x86060140U;
            *(volatile u32 *)0x440f814c = n_env * 64U + 0x00407fc0U;
            *q_exp = *q_prev_exp;
        }
        *(volatile u32 *)0x440f8148 = *(volatile u32 *)0x440f8130;
        vme_cmd_18_sync();
        jpeg_csc_helper_209d0();
    }

    for (i = 0; i < 4; i++) {
        *(u32 *)(sbr_state + 0x41c8 + (u32)i * 4U) = 0x280U + (u32)i * 0x40U;
        *(u32 *)(sbr_state + 0x41dc + (u32)i * 4U) = 0x280U + (u32)i * 0x40U;
    }
}

/* @target 0x88313748 0xad0 aac_sbr_vme_assemble_hf */
void aac_sbr_vme_assemble_hf(u32 ctx, u32 sbr_elem, u32 sbr_state, u32 *sin_idx_out, u32 *noise_idx_out, const s32 *params)
{
    u32 kx = *(u8 *)(sbr_elem + 0xd7);
    u32 m_bands = *(u8 *)(sbr_elem + 0xd6);
    u32 n_env = *(u8 *)(sbr_state + 0x6c);
    u32 t_base = *(u8 *)(sbr_state + 0x78);
    s32 l_a = *(s8 *)(sbr_state + 0xa84);
    s32 prev_l_a = *(s8 *)(sbr_state + 0xce4);
    s32 smooth_len = params[3];
    s32 smooth_sh = params[4];
    s32 sh_gain = (params[2] + (params[5] - smooth_sh)) - params[1];
    s32 sh_noise = ((params[6] - smooth_sh) - params[0]) + 23;
    s32 sh_sin = (params[7] - params[0]) + 23;
    s32 sin_idx = params[8];
    s32 noise_idx = params[9];
    u32 e, i;

    (void)ctx;
    vme_dma_raw_a(0x9940, 0x0140, n_env << 6);
    jpeg_csc_helper_209b4();
    vme_dma_raw_a(0x9140, 0x1140, n_env << 6);
    jpeg_csc_helper_209b4();
    vme_dma_raw_a(0x93c0, 0x13c0, n_env << 6);
    jpeg_csc_helper_209b4();
    vme_dma_raw_a(0x9a80, 0x0280, 0x100);
    jpeg_csc_helper_209b4();
    vme_dma_raw_a(0x9280, 0x1280, 0x100);
    jpeg_csc_helper_209b4();
    aac_fn_0f4b4();

    *(volatile u32 *)0x44022810 = g_sbr_vme_smooth_c0;
    for (i = 0; i < 5U; i++) {
        *(volatile u32 *)(0x44022824U - i * 4U) = g_sbr_vme_smooth_tbl[i];
    }
    for (i = 0; i < 4U; i++) {
        *(volatile u32 *)(0x44001400U + (i + t_base) * 4U) = *(u32 *)(sbr_state + 0x41c8 + i * 4U);
        *(volatile u32 *)(0x44005400U + (i + t_base) * 4U) = *(u32 *)(sbr_state + 0x41dc + i * 4U);
    }
    for (e = 0; e < n_env; e++) {
        u32 t0 = *(u8 *)(sbr_state + 0x78 + e);
        u32 t1 = *(u8 *)(sbr_state + 0x79 + e);
        u32 ptr = 0x140U + e * 0x40U;
        for (i = t0; i < t1; i++) {
            *(volatile u32 *)(0x44001410U + i * 4U) = ptr;
            *(volatile u32 *)(0x44005410U + i * 4U) = ptr;
        }
    }

    for (e = 0; e < n_env; e++) {
        u32 t0 = *(u8 *)(sbr_state + 0x78 + e);
        u32 t1 = *(u8 *)(sbr_state + 0x79 + e);
        s32 no_smooth = ((s32)e == l_a || (s32)e == prev_l_a);
        s32 slen = no_smooth ? 0 : smooth_len;
        s32 coef_off = (slen == 4) ? 0x205 : 0x200;
        s32 sm_bias = (slen == 4) ? 0x18 : 0x16;
        u32 seg_start[3], seg_end[3];
        s32 nseg, s;

        if (t1 - t0 <= 16U) {
            nseg = 1; seg_start[0] = t0; seg_end[0] = t1;
        } else if (t1 - t0 <= 32U) {
            nseg = 2; seg_start[0] = t0; seg_end[0] = t0 + 16U; seg_start[1] = t0 + 16U; seg_end[1] = t1;
        } else {
            nseg = 3; seg_start[0] = t0; seg_end[0] = t0 + 16U; seg_start[1] = t0 + 16U; seg_end[1] = t0 + 32U; seg_start[2] = t0 + 32U; seg_end[2] = t1;
        }

        for (s = 0; s < nseg; s++) {
            u32 st = seg_start[s];
            u32 dt = seg_end[s] - st;
            u32 stride = dt * 64U + 0x00407fc0U;

            vme_cmd_02();
            *(volatile u32 *)0x440f8000 = (u32)(sm_bias + smooth_sh) + 0x30a40c40U;
            *(volatile u32 *)0x440f8008 = (u32)(sm_bias + smooth_sh) + 0x20a40c40U;
            *(volatile u32 *)0x440f80a8 = 0x0001bfffU + dt;
            *(volatile u32 *)0x440f8074 = 0x00003010U;
            *(volatile u32 *)0x440f8078 = 0x00003010U;
            *(volatile u32 *)0x440f809c = st + 0x85000500U;
            *(volatile u32 *)0x440f80cc = (u32)coef_off + 0x84020000U;
            *(volatile u32 *)0x440f80c0 = dt * 64U + 0x0040bfc0U;
            *(volatile u32 *)0x440f80e0 = 0x00230000U;
            *(volatile u32 *)0x440f8114 = 0x82020000U;
            *(volatile u32 *)0x440f8128 = 0x01a30000U;
            *(volatile u32 *)0x440f815c = 0x82020000U;
            *(volatile u32 *)0x440f8170 = 0x01230000U;
            *(volatile u32 *)0x440f80b0 = 0x00230000U;
            *(volatile u32 *)0x440f80b4 = 0x83080000U;
            *(volatile u32 *)0x440f80c4 = 0x10020004U - (u32)slen;
            *(volatile u32 *)0x440f80c8 = 0x00230000U;
            *(volatile u32 *)0x440f80a0 = (u32)slen + 0x10000U;
            *(volatile u32 *)0x440f80a4 = 0x00017fffU + m_bands;
            *(volatile u32 *)0x440f80ac = 0x14020004U - (u32)slen;
            *(volatile u32 *)0x440f80b8 = *(volatile u32 *)0x440f80a0;
            *(volatile u32 *)0x440f80bc = *(volatile u32 *)0x440f80a4;
            *(volatile u32 *)0x440f80d0 = *(volatile u32 *)0x440f80a0;
            *(volatile u32 *)0x440f80d4 = *(volatile u32 *)0x440f80a4;
            *(volatile u32 *)0x440f80d8 = *(volatile u32 *)0x440f80a8;
            *(volatile u32 *)0x440f80dc = *(volatile u32 *)0x440f80ac;
            *(volatile u32 *)0x440f8118 = *(volatile u32 *)0x440f80a0;
            *(volatile u32 *)0x440f811c = *(volatile u32 *)0x440f80a4;
            *(volatile u32 *)0x440f8120 = *(volatile u32 *)0x440f80a8;
            *(volatile u32 *)0x440f8124 = *(volatile u32 *)0x440f80ac;
            *(volatile u32 *)0x440f8160 = *(volatile u32 *)0x440f80a0;
            *(volatile u32 *)0x440f8164 = *(volatile u32 *)0x440f80a4;
            *(volatile u32 *)0x440f8168 = *(volatile u32 *)0x440f80a8;
            *(volatile u32 *)0x440f816c = *(volatile u32 *)0x440f80ac;
            vme_cmd_18_sync();
            jpeg_csc_helper_209d0();

            vme_dma_raw_a(0x8c00, 0x0000, dt * 64U);
            jpeg_csc_helper_209b4();
            vme_dma_raw_a(0x9c00, 0x1000, dt * 64U);
            jpeg_csc_helper_209b4();

            vme_cmd_02();
            *(volatile u32 *)0x440f809c = st * 64U + kx + 0x8600067eU;
            *(volatile u32 *)0x440f812c = st * 64U + kx + 0x8600167eU;
            *(volatile u32 *)0x440f8000 = (u32)sh_gain + 0x12200040U;
            *(volatile u32 *)0x440f8008 = (u32)sh_gain + 0x13200040U;
            *(volatile u32 *)0x440f8074 = 0x0000aa88U;
            *(volatile u32 *)0x440f8078 = 0x00003010U;
            *(volatile u32 *)0x440f80cc = 0x86000400U;
            *(volatile u32 *)0x440f80b4 = 0x86060000U;
            *(volatile u32 *)0x440f80a0 = m_bands + 0xffffU;
            *(volatile u32 *)0x440f80a4 = stride;
            *(volatile u32 *)0x440f80b8 = m_bands + 0xffffU;
            *(volatile u32 *)0x440f80bc = stride;
            *(volatile u32 *)0x440f80d0 = m_bands + 0xffffU;
            *(volatile u32 *)0x440f80d4 = stride;
            *(volatile u32 *)0x440f8130 = m_bands + 0xffffU;
            *(volatile u32 *)0x440f8134 = stride;
            vme_cmd_18_sync();
            jpeg_csc_helper_209d0();

            if (!no_smooth) {
                vme_cmd_02();
                *(volatile u32 *)0x440f808c = m_bands * 0x10000U + (dt - 1U) * m_bands + 0x8000U;
                *(volatile u32 *)0x440f8094 = 0x00020001U + (u32)noise_idx + (st - t_base) * m_bands;
                *(volatile u32 *)0x440f811c = 0x00017fffU + dt;
                *(volatile u32 *)0x440f8000 = 0x44420c00U;
                *(volatile u32 *)0x440f8004 = (u32)sh_noise + 0x35200040U;
                *(volatile u32 *)0x440f8008 = 0x64c20c00U;
                *(volatile u32 *)0x440f800c = (u32)sh_noise + 0x35600040U;
                *(volatile u32 *)0x440f8010 = 0x20068000U;
                *(volatile u32 *)0x440f8014 = 0x20868000U;
                *(volatile u32 *)0x440f8040 = 0x00ffffffU;
                *(volatile u32 *)0x440f8044 = 0;
                *(volatile u32 *)0x440f8048 = 0x00ffffffU;
                *(volatile u32 *)0x440f804c = 0;
                *(volatile u32 *)0x440f8070 = 0x00003200U;
                *(volatile u32 *)0x440f8074 = 0x00003010U;
                *(volatile u32 *)0x440f8078 = 0x00003010U;
                *(volatile u32 *)0x440f8084 = 0x860001ffU;
                *(volatile u32 *)0x440f8098 = 0x00530000U;
                *(volatile u32 *)0x440f8114 = 0x840003c0U + e * 0x40U;
                *(volatile u32 *)0x440f815c = 0x86030400U;
                *(volatile u32 *)0x440f809c = 0x86060000U;
                *(volatile u32 *)0x440f80b4 = 0x860c0000U;
                *(volatile u32 *)0x440f8088 = m_bands + 0xffffU;
                *(volatile u32 *)0x440f80a0 = m_bands + 0xffffU;
                *(volatile u32 *)0x440f80a4 = stride;
                *(volatile u32 *)0x440f80b8 = m_bands + 0xffffU;
                *(volatile u32 *)0x440f80bc = stride;
                *(volatile u32 *)0x440f8118 = m_bands + 0xffffU;
                *(volatile u32 *)0x440f8160 = m_bands + 0xffffU;
                *(volatile u32 *)0x440f8164 = stride;
                vme_cmd_18_sync();
                jpeg_csc_helper_209d0();
            }

            for (i = 0; i < 4U; i++) {
                *(volatile u32 *)(0x44023000U + i * 4U) = g_sbr_phase_tbl[i];
                *(volatile u32 *)(0x44027000U + i * 4U) = g_sbr_phase_tbl[i + 4U];
            }
            vme_cmd_02();
            *(volatile u32 *)0x440f8000 = (u32)sh_sin + 0x11200040U;
            *(volatile u32 *)0x440f8004 = (u32)sh_sin + 0x31200040U;
            *(volatile u32 *)0x440f8008 = 0x88200056U;
            *(volatile u32 *)0x440f800c = 0x04008000U;
            *(volatile u32 *)0x440f8010 = 0x9a020c40U;
            *(volatile u32 *)0x440f8018 = 0x93020c40U;
            *(volatile u32 *)0x440f806c = 0xa0000000U;
            *(volatile u32 *)0x440f8070 = 0x00001210U;
            *(volatile u32 *)0x440f8074 = 0x00003010U;
            *(volatile u32 *)0x440f8078 = 0x0000aa88U;
            *(volatile u32 *)0x440f8084 = kx + 0x84030200U;
            *(volatile u32 *)0x440f808c = 0x00017fffU + dt;
            *(volatile u32 *)0x440f80cc = 0x82000403U;
            *(volatile u32 *)0x440f80dc = (u32)((sin_idx + (s32)st) - (s32)t_base) + 0x04020400U;
            *(volatile u32 *)0x440f80e0 = 0x00530000U;
            *(volatile u32 *)0x440f8114 = 0x840003c0U + e * 0x40U;
            *(volatile u32 *)0x440f809c = 0x86060000U;
            *(volatile u32 *)0x440f80b4 = st * 64U + kx + 0x860c067eU;
            *(volatile u32 *)0x440f8144 = st * 64U + kx + 0x860c167eU;
            *(volatile u32 *)0x440f80a4 = stride;
            *(volatile u32 *)0x440f8088 = m_bands + 0xffffU;
            *(volatile u32 *)0x440f80a0 = m_bands + 0xffffU;
            *(volatile u32 *)0x440f80b8 = m_bands + 0xffffU;
            *(volatile u32 *)0x440f80bc = stride;
            *(volatile u32 *)0x440f80d0 = m_bands + 0xffffU;
            *(volatile u32 *)0x440f80d4 = 0x00017fffU + dt;
            *(volatile u32 *)0x440f8118 = m_bands + 0xffffU;
            *(volatile u32 *)0x440f811c = 0x00017fffU + dt;
            *(volatile u32 *)0x440f8148 = m_bands + 0xffffU;
            *(volatile u32 *)0x440f814c = stride;
            vme_cmd_18_sync();
            jpeg_csc_helper_209d0();
        }
    }

    {
        u32 t_end = *(u8 *)(sbr_state + 0x78 + n_env);
        for (i = 0; i < 4U; i++) {
            *(u32 *)(sbr_state + 0x41c8 + i * 4U) = *(volatile u32 *)(0x44001400U + (t_end + i) * 4U);
            *(u32 *)(sbr_state + 0x41dc + i * 4U) = *(volatile u32 *)(0x44005400U + (t_end + i) * 4U);
        }
        aac_helper_0f51c();
        *sin_idx_out = ((u32)sin_idx + (t_end - t_base) - 1U) & 3U;
        *noise_idx_out = ((u32)noise_idx + (t_end - t_base) * m_bands) & 0x1ffU;
    }
}

/* @target 0x88314218 0x300 aac_sbr_vme_save_smooth_hist */
void aac_sbr_vme_save_smooth_hist(u32 ctx, u32 sbr_elem, u32 sbr_state, s32 *g_exp, s32 *q_exp)
{
    u32 m_bands = *(u8 *)(sbr_elem + 0xd6);
    s32 i, peak_g = 0, peak_q = 0, sh_g, sh_q;

    (void)ctx;
    for (i = 0; i < 4; i++) {
        u32 g_ptr = *(u32 *)(sbr_state + 0x41c8 + (u32)i * 4U);
        u32 q_ptr = *(u32 *)(sbr_state + 0x41dc + (u32)i * 4U);
        vme_dma_raw_a((u32)(i * 64), 0x9800U + g_ptr, m_bands);
        jpeg_csc_helper_209b4();
        vme_dma_raw_a((u32)(i * 64) + 0x1000U, 0x9000U + q_ptr, m_bands);
        jpeg_csc_helper_209b4();
    }

    *(volatile u32 *)0x44001400 = 0;
    *(volatile u32 *)0x44005400 = 0;
    for (i = 0; i < 4; i++) {
        u32 g_ptr = *(u32 *)(sbr_state + 0x41c8 + (u32)i * 4U);
        u32 q_ptr = *(u32 *)(sbr_state + 0x41dc + (u32)i * 4U);
        vme_cmd_02();
        *(volatile u32 *)0x440f815c = g_ptr + 0x84000000U;
        *(volatile u32 *)0x440f8114 = q_ptr + 0x84000000U;
        *(volatile u32 *)0x440f8000 = 0x0190c000U;
        *(volatile u32 *)0x440f8008 = 0x0110c000U;
        *(volatile u32 *)0x440f8078 = 0x00003010U;
        *(volatile u32 *)0x440f80b4 = 0x80060500U;
        *(volatile u32 *)0x440f80b8 = m_bands + 0xffffU;
        *(volatile u32 *)0x440f8118 = m_bands + 0xffffU;
        *(volatile u32 *)0x440f8160 = m_bands + 0xffffU;
        vme_cmd_18_sync();
        jpeg_csc_helper_209d0();
        peak_g = *(volatile s32 *)0x44001400;
        peak_q = *(volatile s32 *)0x44005400;
    }

    sh_g = 23 - aac_sbr_calc_msb_env((u32)peak_g);
    sh_q = 23 - aac_sbr_calc_msb_env((u32)peak_q);
    if (sh_g < 0) sh_g = 0; if (sh_g > 23) sh_g = 23;
    if (sh_q < 0) sh_q = 0; if (sh_q > 23) sh_q = 23;

    for (i = 0; i < 4; i++) {
        u32 g_ptr = *(u32 *)(sbr_state + 0x41c8 + (u32)i * 4U);
        u32 q_ptr = *(u32 *)(sbr_state + 0x41dc + (u32)i * 4U);
        vme_cmd_02();
        *(volatile u32 *)0x440f815c = g_ptr + 0x84000000U;
        *(volatile u32 *)0x440f8114 = q_ptr + 0x84000000U;
        *(volatile u32 *)0x440f8000 = 0x018a4000U;
        *(volatile u32 *)0x440f8008 = 0x010a4000U;
        *(volatile u32 *)0x440f8078 = 0x00003010U;
        *(volatile u32 *)0x440f8024 = (u32)sh_g;
        *(volatile u32 *)0x440f8034 = (u32)sh_q;
        *(volatile u32 *)0x440f80b4 = 0x84060000U + (u32)(i * 64);
        *(volatile u32 *)0x440f80b8 = m_bands + 0xffffU;
        *(volatile u32 *)0x440f8118 = m_bands + 0xffffU;
        *(volatile u32 *)0x440f8160 = m_bands + 0xffffU;
        vme_cmd_18_sync();
        jpeg_csc_helper_209d0();
    }

    *g_exp = (peak_g == 0) ? 23 : (*g_exp + sh_g);
    *q_exp = (peak_q == 0) ? 23 : (*q_exp + sh_q);
    me_dcache_invalidate_range((void *)(sbr_state + 0x3748), 0x500);
    vme_dma_load_b((void *)(sbr_state + 0x3748), 0x0000, 0x140);
    jpeg_csc_helper_209b4();
    me_dcache_invalidate_range((void *)(sbr_state + 0x3c88), 0x500);
    vme_dma_load_b((void *)(sbr_state + 0x3c88), 0x1000, 0x140);
    jpeg_csc_helper_209b4();
}

/* @target 0x88314518 0x274 aac_sbr_vme_norm_assembled */
s32 aac_sbr_vme_norm_assembled(u32 sbr_elem, u32 sbr_state, s32 cur_exp)
{
    u32 kx = *(u8 *)(sbr_elem + 0xd7);
    u32 m_bands = *(u8 *)(sbr_elem + 0xd6);
    s32 t0 = (s32)(*(u8 *)(sbr_state + 0x78)) + 2;
    s32 nt = ((s32)(*(u8 *)(sbr_state + 0x78 + *(u8 *)(sbr_state + 0x6c))) + 2) - t0;
    u32 base = (u32)(t0 * 64) + kx;
    s32 peak, sh;

    vme_cmd_02();
    *(volatile u32 *)0x440f8000 = 0x0210c000U;
    *(volatile u32 *)0x440f8008 = 0x0310c000U;
    *(volatile u32 *)0x440f809c = base + 0x860005feU;
    *(volatile u32 *)0x440f812c = base + 0x860015feU;
    *(volatile u32 *)0x440f8074 = 0x0000aa88U;
    *(volatile u32 *)0x440f8078 = 0x00003010U;
    *(volatile u32 *)0x440f80a4 = (u32)(nt * 64) + 0x00407fc0U;
    *(volatile u32 *)0x440f80a0 = m_bands + 0xffffU;
    *(volatile u32 *)0x440f80bc = 0x00017fffU + (u32)nt;
    *(volatile u32 *)0x440f8130 = m_bands + 0xffffU;
    *(volatile u32 *)0x440f80b4 = 0x80060500U;
    *(volatile u32 *)0x440f80b8 = m_bands + 0xffffU;
    *(volatile u32 *)0x440f8134 = *(volatile u32 *)0x440f80a4;
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();

    peak = (*(volatile s32 *)0x44005400 > *(volatile s32 *)0x44001400)
         ? *(volatile s32 *)0x44005400 : *(volatile s32 *)0x44001400;
    sh = 23 - aac_sbr_calc_msb_env((u32)peak);
    if (sh > 23) sh = 23;
    if (sh > 0) {
        if (peak == 0) {
            cur_exp = 23;
        } else {
            vme_cmd_02();
            *(volatile u32 *)0x440f8000 = 0x020a4000U;
            *(volatile u32 *)0x440f8008 = 0x030a4000U;
            *(volatile u32 *)0x440f809c = base + 0x860005feU;
            *(volatile u32 *)0x440f812c = base + 0x860015feU;
            *(volatile u32 *)0x440f80b4 = base + 0x860605feU;
            *(volatile u32 *)0x440f8144 = base + 0x860615feU;
            *(volatile u32 *)0x440f8074 = 0x0000aa88U;
            *(volatile u32 *)0x440f8078 = 0x0000aa88U;
            *(volatile u32 *)0x440f80a4 = (u32)(nt * 64) + 0x00407fc0U;
            *(volatile u32 *)0x440f80a0 = m_bands + 0xffffU;
            *(volatile u32 *)0x440f8130 = m_bands + 0xffffU;
            *(volatile u32 *)0x440f80b8 = m_bands + 0xffffU;
            *(volatile u32 *)0x440f8148 = m_bands + 0xffffU;
            *(volatile u32 *)0x440f8024 = (u32)sh;
            *(volatile u32 *)0x440f8034 = (u32)sh;
            *(volatile u32 *)0x440f80bc = *(volatile u32 *)0x440f80a4;
            *(volatile u32 *)0x440f8134 = *(volatile u32 *)0x440f80a4;
            *(volatile u32 *)0x440f814c = *(volatile u32 *)0x440f80a4;
            vme_cmd_18_sync();
            jpeg_csc_helper_209d0();
            cur_exp += sh;
        }
    }
    return cur_exp;
}

/* @target 0x8831478c 0x2b8 aac_sbr_apply_env_adjust */
s32 aac_sbr_apply_env_adjust(u32 ctx, u32 sbr_elem, u32 sbr_state)
{
    s32 g_exp = *(s32 *)(ctx + 0x16bb0);
    s32 q_exp = *(s32 *)(ctx + 0x170b4);
    s32 g_prev = *(s32 *)(sbr_state + 0x41f0);
    s32 q_prev = *(s32 *)(sbr_state + 0x41f4);
    s32 qmf_exp = **(s32 **)(sbr_state + 0xa88);
    s32 s_exp = *(s32 *)(ctx + 0x175b8);
    u32 n_env = *(u8 *)(sbr_state + 0x6c);
    s32 params[10];
    u32 sin_idx, noise_idx;
    s32 smooth_len, use_smooth = 0, out_exp, e;

    if ((u32)(*(u8 *)(sbr_elem + 0xd6)) + (u32)(*(u8 *)(sbr_elem + 0xd7)) >= 65U) {
        *(u32 *)(ctx + 0x18984) = 0x976;
        *(u32 *)(ctx + 0x2084) = 0x138;
        return -1;
    }
    for (e = 0; e < (s32)n_env; e++) {
        if (*(u8 *)(sbr_state + 0x79 + e) + 2U >= 0x29U) {
            *(u32 *)(ctx + 0x18984) = 0x977;
            *(u32 *)(ctx + 0x2084) = 0x138;
            return -1;
        }
    }

    smooth_len = (*(u8 *)(sbr_elem + 0xf) == 0) ? 4 : 0;
    if (*(u8 *)(ctx + 0x5f63) == 1) {
        noise_idx = 0;
        aac_sbr_reset_smooth_ptrs(sbr_state);
        g_prev = g_exp;
        q_prev = q_exp;
    } else {
        noise_idx = *(u32 *)(sbr_state + 0xce8);
        aac_sbr_vme_load_smooth_hist(ctx, sbr_elem, sbr_state, &g_exp, &q_exp, &g_prev, &q_prev);
    }

    for (e = 0; e < (s32)n_env; e++) {
        if (e != *(s8 *)(sbr_state + 0xa84) && e != *(s8 *)(sbr_state + 0xce4)) {
            use_smooth = smooth_len;
        }
    }
    params[4] = (use_smooth == 4) ? 1 : 0;
    sin_idx = *(u8 *)(sbr_state + 0xcec);
    out_exp = qmf_exp + (g_prev - params[4]) - 23;
    if (g_prev - params[4] < out_exp) out_exp = g_prev - params[4];
    if (q_prev - params[4] < out_exp) out_exp = q_prev - params[4];
    if (s_exp < out_exp) out_exp = s_exp;

    params[0] = out_exp;
    params[1] = out_exp;
    params[2] = qmf_exp;
    params[3] = smooth_len;
    params[5] = g_prev;
    params[6] = q_prev;
    params[7] = s_exp;
    params[8] = (s32)sin_idx;
    params[9] = (s32)noise_idx;

    aac_sbr_vme_assemble_hf(ctx, sbr_elem, sbr_state, &sin_idx, &noise_idx, params);
    aac_sbr_vme_save_smooth_hist(ctx, sbr_elem, sbr_state, &g_prev, &q_prev);
    *(u8 *)(sbr_state + 0xcec) = (u8)((sin_idx + 1U) & 3U);
    *(u32 *)(sbr_state + 0xce8) = noise_idx;
    **(s32 **)(sbr_state + 0xa88) = aac_sbr_vme_norm_assembled(sbr_elem, sbr_state, out_exp);
    *(s32 *)(ctx + 0x16bb0) = g_exp;
    *(s32 *)(ctx + 0x170b4) = q_exp;
    *(s32 *)(sbr_state + 0x41f0) = g_prev;
    *(s32 *)(sbr_state + 0x41f4) = q_prev;
    return 0;
}

/* @target 0x88314a44 0x98 aac_sbr_calc_msb_env */
s32 aac_sbr_calc_msb_env(u32 val)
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
    while ((s32)val > 0) {
        val = (u32)((s32)val >> 1);
        pos++;
    }
    return pos;
}

/* @target 0x88314adc 0xdc aac_sbr_vme_load_hf_delay */
void aac_sbr_vme_load_hf_delay(u32 sbr_state)
{
    u32 t_end = *(u8 *)(sbr_state + 0x78 + *(u8 *)(sbr_state + 0x6c));
    s32 t0 = (s32)(*(u8 *)(sbr_state + 0x78)) + 2;
    u32 head_w = (u32)(t0 * 64);
    u32 clr_w = ((t_end + 2U) - (u32)t0) * 64U;

    me_dcache_writeback_range((void *)(sbr_state + 0x4ac0), 0x800);
    vme_dma_load_a((const void *)(sbr_state + 0x4ac0), 0x05fe, head_w);
    jpeg_csc_helper_209b4();
    me_dcache_writeback_range((void *)(sbr_state + 0x5300), 0x800);
    vme_dma_load_a((const void *)(sbr_state + 0x5300), 0x15fe, head_w);
    jpeg_csc_helper_209b4();
    vme_cmd_21(0x05feU + head_w, clr_w);
    jpeg_csc_helper_209b4();
    vme_cmd_21(0x15feU + head_w, clr_w);
    jpeg_csc_helper_209b4();
}

/* @target 0x88314bb8 0xc8 aac_sbr_hf_generation */
s32 aac_sbr_hf_generation(u32 ctx, u32 sbr_elem, u8 *sbr_state)
{
    s32 ret;

    ret = aac_sbr_calc_chirp_factors(ctx, (u32)sbr_state);
    if (ret != 0) return ret;
    if (sbr_state[0] == 0 && *(u8 *)(ctx + 0x5f63) == 1) {
        ret = aac_sbr_build_patch_map(ctx, sbr_elem);
        if (ret != 0) return ret;
    }
    ret = aac_fn_16be4(ctx, sbr_elem, (u32)sbr_state);
    if (ret != 0) return ret;
    if (*(u8 *)(ctx + 0x5f63) == 1) {
        return aac_fn_1c6e4(ctx, sbr_elem);
    }
    return 0;
}

/* @target 0x88314c80 0x2e0 aac_sbr_calc_chirp_factors */
s32 aac_sbr_calc_chirp_factors(u32 ctx, u32 sbr_state)
{
    s32 *bw_cur = (s32 *)(ctx + 0x14c80);
    s32 *bw_prev = (s32 *)(sbr_state + 0x3604);
    u32 n_q = *(u8 *)(sbr_state + 0x6e);
    s32 sh = 23 - *(s32 *)(sbr_state + 0x3704);
    u32 i;

    if (sh < 0) {
        for (i = 0; i < n_q; i++) bw_prev[i] >>= ((-sh) & 0x1f);
    } else if (sh > 0) {
        for (i = 0; i < n_q; i++) bw_prev[i] <<= (sh & 0x1f);
    }

    if (n_q >= 6U) {
        *(u32 *)(ctx + 0x18984) = 0x9c6;
        *(u32 *)(ctx + 0x2084) = 0x138;
        return -1;
    }

    for (i = 0; i < n_q; i++) {
        s32 prev_mode = *(u8 *)(sbr_state + 0xa90 + i);
        s32 cur_mode = *(u8 *)(sbr_state + 0x23 + i);
        s32 target = g_sbr_chirp_tbl[prev_mode * 4 + cur_mode];
        s32 c1, c2, bw;
        s64 p1, p2;
        u32 sum;

        if (target < bw_prev[i]) {
            p1 = (s64)target * 0x600000LL;
            c2 = 0x200000;
        } else {
            p1 = (s64)target * 0x740000LL;
            c2 = 0x0c0000;
        }
        c1 = (s32)aac_fn_07000((u32)p1, (s32)(p1 >> 32), 23);
        p2 = (s64)bw_prev[i] * (s64)c2;
        c2 = (s32)aac_fn_07000((u32)p2, (s32)(p2 >> 32), 23);
        sum = (u32)c1 + (u32)c2;
        bw = (s32)aac_fn_07000(sum, (c1 >> 31) + (c2 >> 31) + (s32)(sum < (u32)c2), 1);
        if (bw < 0x10000) bw = 0;
        if (bw > 0x3fc000) bw = 0x3fc000;
        bw_cur[i] = bw;
        p1 = (s64)bw * (s64)bw;
        *(u32 *)(ctx + 0x14d84 + i * 4U) = aac_fn_07000((u32)p1, (s32)(p1 >> 32), 22);
    }

    *(u32 *)(sbr_state + 0x3704) = 22;
    *(u32 *)(ctx + 0x14d80) = 22;
    return 0;
}

/* @target 0x88314f60 0x380 aac_sbr_build_patch_map */
s32 aac_sbr_build_patch_map(u32 ctx, u32 sbr_elem)
{
    s32 sr_idx = 0;
    u32 kx = *(u8 *)(sbr_elem + 0xd7);
    u32 m_bands = *(u8 *)(sbr_elem + 0xd6);
    u32 k0 = *(u8 *)(sbr_elem + 0xd8);
    u32 goal_sb, sb_idx, n_master;
    u32 usb = kx, prev_sb = k0, last_sb = 0;
    s32 npatch = 0, stuck = 0;
    u32 err = 0;

    if (aac_fn_0f1fc(*(u32 *)(ctx + 0x5f64), &sr_idx) != 0) {
        *(u32 *)(ctx + 0x2084) = 0x166;
        return -1;
    }
    goal_sb = g_sbr_goal_sb_tbl[sr_idx];
    n_master = *(u8 *)(sbr_elem + 0x11);
    if (goal_sb < kx + m_bands) {
        sb_idx = 0;
        while (sb_idx < 64U && *(u8 *)(sbr_elem + 0x12 + sb_idx) < goal_sb) {
            sb_idx++;
        }
        if (sb_idx >= 64U) { err = 0x9c7; goto fail; }
    } else {
        sb_idx = n_master;
    }

    if (n_master == 0) {
        *(u8 *)(sbr_elem + 0x15d) = 0;
        *(u8 *)(sbr_elem + 0x15e) = 0;
        *(u8 *)(sbr_elem + 0x19e) = 0;
        return 0;
    }

    do {
        s32 j = (s32)sb_idx;
        u32 sb, odd, num_sb;
        if (sb_idx >= 64U) { err = 0x9c8; goto fail; }
        do {
            if (j < 0) { err = 0x9c9; goto fail; }
            sb = *(u8 *)(sbr_elem + 0x12 + j);
            odd = (sb + k0 - 2U) & 1U;
            j--;
        } while ((s32)sb > (s32)(k0 + prev_sb - odd - 1U));

        if (npatch >= 64) { err = 0x9ca; goto fail; }
        num_sb = ((s32)(sb - usb) < 0) ? 0U : (sb - usb);
        *(u8 *)(sbr_elem + 0x19e + npatch) = (u8)(k0 - odd - num_sb);
        *(u8 *)(sbr_elem + 0x15e + npatch) = (u8)num_sb;
        if ((num_sb & 0xffU) != 0) {
            npatch++;
            prev_sb = sb;
            usb = sb;
        } else {
            prev_sb = kx;
        }
        stuck++;
        if ((s32)(*(u8 *)(sbr_elem + 0x12 + sb_idx) - sb) < 3) {
            sb_idx = n_master;
        }
        if (sb != last_sb) {
            stuck = 0;
            last_sb = sb;
        }
    } while (last_sb != kx + m_bands && stuck < 16);

    if (npatch >= 2 && *(u8 *)(sbr_elem + 0x15d + npatch) < 3U) {
        npatch--;
    }
    if (npatch > 5) npatch = 5;
    *(u8 *)(sbr_elem + 0x15d) = (u8)npatch;
    return 0;

fail:
    *(u32 *)(ctx + 0x18984) = err;
    *(u32 *)(ctx + 0x2084) = 0x138;
    return -1;
}

/* @target 0x883152e0 0x250 aac_sbr_vme_norm_lowband */
void aac_sbr_vme_norm_lowband(u32 unused, s32 *exp_arr)
{
    s32 k;

    (void)unused;
    vme_cmd_02();
    *(volatile u32 *)0x440f8000 = 0x02008000U;
    *(volatile u32 *)0x440f8008 = 0x02808000U;
    *(volatile u32 *)0x440f8074 = 0x00003200U;
    *(volatile u32 *)0x440f8078 = 0x00003010U;
    *(volatile u32 *)0x440f809c = 0x86000300U;
    *(volatile u32 *)0x440f80a0 = 0x0001001fU;
    *(volatile u32 *)0x440f80a4 = 0x002084e0U;
    *(volatile u32 *)0x440f80b4 = 0x86060000U;
    *(volatile u32 *)0x440f80b8 = 0x0001001fU;
    *(volatile u32 *)0x440f80bc = 0x002084e0U;
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();

    for (k = 0; k < 32; k++) {
        vme_cmd_02();
        *(volatile u32 *)0x440f8000 = 0x0210c000U;
        *(volatile u32 *)0x440f8004 = 0x0310c000U;
        *(volatile u32 *)0x440f8008 = 0x84540000U;
        *(volatile u32 *)0x440f8074 = 0x00003010U;
        *(volatile u32 *)0x440f80a0 = 0x002004e0U;
        *(volatile u32 *)0x440f8144 = 0x80090500U;
        *(volatile u32 *)0x440f8148 = 0x00010027U;
        *(volatile u32 *)0x440f809c = (u32)k + 0x84000000U;
        jpeg_csc_helper_209d0();
        vme_cmd_18_sync();
        jpeg_csc_helper_209d0();
        if (*(volatile u32 *)0x44005400 != 0) {
            s32 sh = 23 - aac_fn_17118(*(volatile u32 *)0x44005400);
            if (sh != 0) {
                exp_arr[k] += sh;
                vme_cmd_02();
                *(volatile u32 *)0x440f80b4 = (u32)k + 0x84060000U;
                *(volatile u32 *)0x440f8000 = 0x020a4000U;
                *(volatile u32 *)0x440f8008 = 0x030a4000U;
                *(volatile u32 *)0x440f8074 = 0x00003010U;
                *(volatile u32 *)0x440f8078 = 0x00003010U;
                *(volatile u32 *)0x440f80a0 = 0x002004e0U;
                *(volatile u32 *)0x440f80b8 = 0x002004e0U;
                *(volatile u32 *)0x440f8024 = (u32)sh;
                *(volatile u32 *)0x440f8034 = (u32)sh;
                *(volatile u32 *)0x440f809c = (u32)k + 0x84000000U;
                vme_cmd_18_sync();
            }
        }
    }
    jpeg_csc_helper_209d0();
    vme_dma_raw_a(0x9000, 0x0000, 0x500);
    jpeg_csc_helper_209b4();
    vme_dma_raw_a(0x9800, 0x1000, 0x500);
    jpeg_csc_helper_209b4();
}

/* @target 0x88315530 0x24 aac_sbr_min_lowband_exp */
s32 aac_sbr_min_lowband_exp(const s32 *exp_arr)
{
    s32 min_e = exp_arr[0];
    s32 i;
    for (i = 1; i < 32; i++) {
        if (exp_arr[i] < min_e) min_e = exp_arr[i];
    }
    return min_e - 2;
}

/* @target 0x88315554 0x28 aac_sbr_vme_clear_cov */
void aac_sbr_vme_clear_cov(void)
{
    vme_cmd_21(0x510, 0x12);
    jpeg_csc_helper_209b4();
}

/* @target 0x8831557c 0x5f8 aac_sbr_vme_calc_cov */
void aac_sbr_vme_calc_cov(u32 unused, s32 k)
{
    s32 re0 = *(volatile s32 *)(0x44000000U + (u32)k * 4U);
    s32 im0 = *(volatile s32 *)(0x44004000U + (u32)k * 4U);
    s32 re1 = *(volatile s32 *)(0x44000000U + (u32)(k + 32) * 4U);
    s32 im1 = *(volatile s32 *)(0x44004000U + (u32)(k + 32) * 4U);
    s32 re_e0 = *(volatile s32 *)(0x44000000U + (u32)(k + 0x4c0) * 4U);
    s32 im_e0 = *(volatile s32 *)(0x44004000U + (u32)(k + 0x4c0) * 4U);
    s32 re_e1 = *(volatile s32 *)(0x44000000U + (u32)(k + 0x4e0) * 4U);
    s32 im_e1 = *(volatile s32 *)(0x44004000U + (u32)(k + 0x4e0) * 4U);
    s32 c_r0, c_r1, c_i0, c_i1, c_p0, c_p1, e_r0, e_r1, e_i0, e_i1, e_p0, e_p1;
    s32 t_re, t_im, t_p, d;

    (void)unused;
    c_r0 = (s32)aac_fn_07000((u32)((s64)re1 * re0), (s32)(((s64)re1 * re0) >> 32), 30);
    c_r1 = (s32)aac_fn_07000((u32)((s64)im1 * im0), (s32)(((s64)im1 * im0) >> 32), 30);
    c_i0 = (s32)aac_fn_07000((u32)((s64)im1 * re0), (s32)(((s64)im1 * re0) >> 32), 30);
    c_i1 = (s32)aac_fn_07000((u32)((s64)re1 * im0), (s32)(((s64)re1 * im0) >> 32), 30);
    c_p0 = (s32)aac_fn_07000((u32)((s64)re0 * re0), (s32)(((s64)re0 * re0) >> 32), 30);
    c_p1 = (s32)aac_fn_07000((u32)((s64)im0 * im0), (s32)(((s64)im0 * im0) >> 32), 30);
    e_r0 = (s32)aac_fn_07000((u32)((s64)re_e1 * re_e0), (s32)(((s64)re_e1 * re_e0) >> 32), 30);
    e_r1 = (s32)aac_fn_07000((u32)((s64)im_e1 * im_e0), (s32)(((s64)im_e1 * im_e0) >> 32), 30);
    e_i0 = (s32)aac_fn_07000((u32)((s64)im_e1 * re_e0), (s32)(((s64)im_e1 * re_e0) >> 32), 30);
    e_i1 = (s32)aac_fn_07000((u32)((s64)re_e1 * im_e0), (s32)(((s64)re_e1 * im_e0) >> 32), 30);
    e_p0 = (s32)aac_fn_07000((u32)((s64)re_e0 * re_e0), (s32)(((s64)re_e0 * re_e0) >> 32), 30);
    e_p1 = (s32)aac_fn_07000((u32)((s64)im_e0 * im_e0), (s32)(((s64)im_e0 * im_e0) >> 32), 30);

    vme_cmd_02();
    *(volatile u32 *)0x440f8010 = 0x84420000U;
    *(volatile u32 *)0x440f806c = 0xa0400000U;
    *(volatile u32 *)0x440f8070 = 0x00002210U;
    *(volatile u32 *)0x440f8074 = 0x00003010U;
    *(volatile u32 *)0x440f8078 = 0x00003010U;
    *(volatile u32 *)0x440f8118 = 0x002004a0U;
    *(volatile u32 *)0x440f80a0 = 0x002004a0U;
    *(volatile u32 *)0x440f80b4 = 0x80090511U;
    *(volatile u32 *)0x440f8000 = 0x4124005eU;
    *(volatile u32 *)0x440f8004 = 0x61a4005eU;
    *(volatile u32 *)0x440f8008 = 0x41a4005eU;
    *(volatile u32 *)0x440f800c = 0x6124005eU;
    *(volatile u32 *)0x440f8018 = 0x9c828000U;
    *(volatile u32 *)0x440f809c = (u32)k + 0x84000040U;
    *(volatile u32 *)0x440f80b8 = 0x00010025U;
    *(volatile u32 *)0x440f8114 = (u32)k + 0x84000020U;
    vme_cmd_18_sync();

    vme_cmd_02();
    *(volatile u32 *)0x440f8114 = (u32)k + 0x84000000U;
    *(volatile u32 *)0x440f8010 = 0x84420000U;
    *(volatile u32 *)0x440f806c = 0xa0400000U;
    *(volatile u32 *)0x440f8070 = 0x00002210U;
    *(volatile u32 *)0x440f8074 = 0x00003010U;
    *(volatile u32 *)0x440f8078 = 0x00003010U;
    *(volatile u32 *)0x440f8118 = 0x002004a0U;
    *(volatile u32 *)0x440f80a0 = 0x002004a0U;
    *(volatile u32 *)0x440f80b4 = 0x80090512U;
    *(volatile u32 *)0x440f8000 = 0x4124005eU;
    *(volatile u32 *)0x440f8004 = 0x61a4005eU;
    *(volatile u32 *)0x440f8008 = 0x41a4005eU;
    *(volatile u32 *)0x440f800c = 0x6124005eU;
    *(volatile u32 *)0x440f8018 = 0x9c828000U;
    *(volatile u32 *)0x440f809c = (u32)k + 0x84000040U;
    *(volatile u32 *)0x440f80b8 = 0x00010025U;
    jpeg_csc_helper_209d0();
    t_re = *(volatile s32 *)0x44001444;
    t_im = *(volatile s32 *)0x44005444;
    *(volatile s32 *)0x44001444 = (s32)aac_fn_07000((u32)t_re, t_re >> 31, 1);
    *(volatile s32 *)0x44001468 = (s32)aac_fn_07000((u32)t_im, t_im >> 31, 1);
    vme_cmd_18_sync();

    vme_cmd_02();
    *(volatile u32 *)0x440f8010 = 0x84420000U;
    *(volatile u32 *)0x440f806c = 0x80400000U;
    *(volatile u32 *)0x440f8070 = 0x00002210U;
    *(volatile u32 *)0x440f8074 = 0x00003010U;
    *(volatile u32 *)0x440f8118 = 0x002004a0U;
    *(volatile u32 *)0x440f80a0 = 0x002004a0U;
    *(volatile u32 *)0x440f80b4 = 0x80090514U;
    *(volatile u32 *)0x440f8000 = 0x4124005eU;
    *(volatile u32 *)0x440f8004 = 0x61a4005eU;
    *(volatile u32 *)0x440f809c = (u32)k + 0x84000020U;
    *(volatile u32 *)0x440f80b8 = 0x00010025U;
    *(volatile u32 *)0x440f8114 = (u32)k + 0x84000020U;
    jpeg_csc_helper_209d0();
    d = *(volatile s32 *)0x44001448;
    *(volatile s32 *)0x44001448 = (s32)aac_fn_07000((u32)d, d >> 31, 1);
    d = *(volatile s32 *)0x44005448;
    *(volatile s32 *)0x4400146c = (s32)aac_fn_07000((u32)d, d >> 31, 1);
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();

    t_p = *(volatile s32 *)0x44001450;
    *(volatile s32 *)0x44001450 = (s32)aac_fn_07000((u32)t_p, t_p >> 31, 1);
    d = (t_re + c_r0 + c_r1) - (e_r0 + e_r1);
    *(volatile s32 *)0x44001454 = (s32)aac_fn_07000((u32)d, d >> 31, 1);
    d = (t_im + (c_i0 - c_i1)) - (e_i0 - e_i1);
    *(volatile s32 *)0x44001478 = (s32)aac_fn_07000((u32)d, d >> 31, 1);
    d = (t_p + c_p0 + c_p1) - (e_p0 + e_p1);
    *(volatile s32 *)0x44001460 = (s32)aac_fn_07000((u32)d, d >> 31, 1);
}

/* @target 0x88315b74 0x108 aac_sbr_vme_norm_cov */
s32 aac_sbr_vme_norm_cov(s32 cov_exp)
{
    vme_cmd_02();
    *(volatile u32 *)0x440f8000 = 0x0210c000U;
    *(volatile u32 *)0x440f809c = 0x84000510U;
    *(volatile u32 *)0x440f80a0 = 0x00010011U;
    *(volatile u32 *)0x440f80b4 = 0x80060500U;
    *(volatile u32 *)0x440f80b8 = 0x00010011U;
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();
    if (*(volatile u32 *)0x44001400 != 0) {
        s32 sh = 23 - aac_fn_17118(*(volatile u32 *)0x44001400);
        if (sh != 0) {
            vme_cmd_02();
            cov_exp += sh;
            *(volatile u32 *)0x440f8000 = 0x020a4000U;
            *(volatile u32 *)0x440f809c = 0x84000510U;
            *(volatile u32 *)0x440f80a0 = 0x00010011U;
            *(volatile u32 *)0x440f80b4 = 0x84060510U;
            *(volatile u32 *)0x440f80b8 = 0x00010011U;
            *(volatile u32 *)0x440f8024 = (u32)sh;
            vme_cmd_18_sync();
            jpeg_csc_helper_209d0();
        }
    }
    return cov_exp;
}

/* @target 0x88315c7c 0x290 aac_sbr_calc_lpc_alpha1 */
void aac_sbr_calc_lpc_alpha1(s32 cov_exp, s32 k)
{
    s64 p;
    u32 d0, d1;
    s32 s0, s1, det;

    p = (s64)(*(volatile s32 *)0x44001460) * (s64)(*(volatile s32 *)0x44001450);
    d0 = aac_fn_07000((u32)p, (s32)(p >> 32), 24);
    p = (s64)(*(volatile s32 *)0x44001454) * (s64)(*(volatile s32 *)0x44001454);
    s0 = (s32)aac_fn_07000((u32)p, (s32)(p >> 32), 24);
    p = (s64)(*(volatile s32 *)0x44001478) * (s64)(*(volatile s32 *)0x44001478);
    s1 = (s32)aac_fn_07000((u32)p, (s32)(p >> 32), 24);
    p = (s64)(s0 + s1) * 0x7ffff8LL;
    d1 = aac_fn_07000((u32)p, (s32)(p >> 32), 23);
    det = (s32)aac_fn_07000(d0 - d1, (((s32)d0 >> 31) - ((s32)d1 >> 31)) - (s32)(d0 < d1), 1);

    if (det < 1) {
        *(volatile u32 *)(0x44001588U + (u32)k * 4U) = 0;
        *(volatile u32 *)(0x44005588U + (u32)k * 4U) = 0;
    } else {
        s32 inv_exp = 0;
        s32 inv_det = aac_fn_19a50(det, cov_exp * 2 - 25, &inv_exp);
        s32 sh = inv_exp - (12 - (cov_exp * 2 - 24));
        s32 a, b, c, num;

        p = (s64)(*(volatile s32 *)0x44001444) * (s64)(*(volatile s32 *)0x44001454);
        a = (s32)aac_fn_07000((u32)p, (s32)(p >> 32), 24);
        p = (s64)(*(volatile s32 *)0x44001468) * (s64)(*(volatile s32 *)0x44001478);
        b = (s32)aac_fn_07000((u32)p, (s32)(p >> 32), 24);
        p = (s64)(*(volatile s32 *)0x44001448) * (s64)(*(volatile s32 *)0x44001450);
        c = (s32)aac_fn_07000((u32)p, (s32)(p >> 32), 24);
        num = (a - b) - c;
        p = (s64)inv_det * (s64)num;
        *(volatile u32 *)(0x44001588U + (u32)k * 4U) = aac_fn_07000((u32)p, (s32)(p >> 32), (u32)sh);

        p = (s64)(*(volatile s32 *)0x44001444) * (s64)(*(volatile s32 *)0x44001478);
        a = (s32)aac_fn_07000((u32)p, (s32)(p >> 32), 24);
        p = (s64)(*(volatile s32 *)0x44001468) * (s64)(*(volatile s32 *)0x44001454);
        b = (s32)aac_fn_07000((u32)p, (s32)(p >> 32), 24);
        p = (s64)(*(volatile s32 *)0x4400146c) * (s64)(*(volatile s32 *)0x44001450);
        c = (s32)aac_fn_07000((u32)p, (s32)(p >> 32), 24);
        num = (a + b) - c;
        p = (s64)inv_det * (s64)num;
        *(volatile u32 *)(0x44005588U + (u32)k * 4U) = aac_fn_07000((u32)p, (s32)(p >> 32), (u32)sh);
    }
}

/* @target 0x88315f0c 0x1b8 aac_sbr_calc_lpc_alpha0 */
void aac_sbr_calc_lpc_alpha0(s32 cov_exp, s32 k)
{
    u32 off = (u32)k * 4U;

    if (*(volatile s32 *)0x44001450 == 0) {
        *(volatile u32 *)(0x44001488U + off) = 0;
        *(volatile u32 *)(0x44005488U + off) = 0;
    } else {
        s32 inv_exp = 0;
        s32 inv_d = aac_fn_19a50(*(volatile s32 *)0x44001450, cov_exp, &inv_exp);
        s32 sh = inv_exp - (13 - (cov_exp - 12));
        s64 p;
        s32 a, b, num;

        p = (s64)(*(volatile s32 *)(0x44001588U + off)) * (s64)(*(volatile s32 *)0x44001454);
        a = (s32)aac_fn_07000((u32)p, (s32)(p >> 32), 24);
        p = (s64)(*(volatile s32 *)(0x44005588U + off)) * (s64)(*(volatile s32 *)0x44001478);
        b = (s32)aac_fn_07000((u32)p, (s32)(p >> 32), 24);
        num = (*(volatile s32 *)0x44001444 >> 12) + a + b;
        p = (s64)inv_d * (s64)num;
        *(volatile s32 *)(0x44001488U + off) = -(s32)aac_fn_07000((u32)p, (s32)(p >> 32), (u32)sh);

        p = (s64)(*(volatile s32 *)(0x44001588U + off)) * (s64)(*(volatile s32 *)0x44001478);
        a = (s32)aac_fn_07000((u32)p, (s32)(p >> 32), 24);
        p = (s64)(*(volatile s32 *)(0x44005588U + off)) * (s64)(*(volatile s32 *)0x44001454);
        b = (s32)aac_fn_07000((u32)p, (s32)(p >> 32), 24);
        num = (*(volatile s32 *)0x44001468 >> 12) - a + b;
        p = (s64)inv_d * (s64)num;
        *(volatile s32 *)(0x44005488U + off) = -(s32)aac_fn_07000((u32)p, (s32)(p >> 32), (u32)sh);
    }
}

/* @target 0x883160c4 0x2a8 aac_sbr_vme_norm_lpc */
void aac_sbr_vme_norm_lpc(s32 count, s32 *exp0, s32 *exp1)
{
    s32 p0, p1, sh;

    vme_cmd_02();
    *(volatile u32 *)0x440f80a0 = (u32)count + 0xfffeU;
    *(volatile u32 *)0x440f8000 = 0x0210c000U;
    *(volatile u32 *)0x440f8008 = 0x0310c000U;
    *(volatile u32 *)0x440f8074 = 0x00003010U;
    *(volatile u32 *)0x440f8078 = 0x00003010U;
    *(volatile u32 *)0x440f809c = 0x84000523U;
    *(volatile u32 *)0x440f80b4 = 0x80060500U;
    *(volatile u32 *)0x440f80b8 = *(volatile u32 *)0x440f80a0;
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();
    p0 = (*(volatile s32 *)0x44005400 > *(volatile s32 *)0x44001400)
       ? *(volatile s32 *)0x44005400 : *(volatile s32 *)0x44001400;

    vme_cmd_02();
    *(volatile u32 *)0x440f80a0 = (u32)count + 0xfffeU;
    *(volatile u32 *)0x440f8000 = 0x0210c000U;
    *(volatile u32 *)0x440f8008 = 0x0310c000U;
    *(volatile u32 *)0x440f8074 = 0x00003010U;
    *(volatile u32 *)0x440f8078 = 0x00003010U;
    *(volatile u32 *)0x440f809c = 0x84000563U;
    *(volatile u32 *)0x440f80b4 = 0x80060500U;
    *(volatile u32 *)0x440f80b8 = *(volatile u32 *)0x440f80a0;
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();
    p1 = (*(volatile s32 *)0x44005400 > *(volatile s32 *)0x44001400)
       ? *(volatile s32 *)0x44005400 : *(volatile s32 *)0x44001400;

    if (p0 == 0) {
        *exp0 = 23;
    } else {
        sh = 23 - aac_fn_17118((u32)p0);
        if (sh != 0) {
            vme_cmd_02();
            *exp0 += sh;
            *(volatile u32 *)0x440f80a0 = (u32)count + 0xfffeU;
            *(volatile u32 *)0x440f8000 = 0x020a4000U;
            *(volatile u32 *)0x440f8008 = 0x030a4000U;
            *(volatile u32 *)0x440f8074 = 0x00003010U;
            *(volatile u32 *)0x440f8078 = 0x00003010U;
            *(volatile u32 *)0x440f809c = 0x84000523U;
            *(volatile u32 *)0x440f80b4 = 0x84060523U;
            *(volatile u32 *)0x440f8024 = (u32)sh;
            *(volatile u32 *)0x440f8034 = (u32)sh;
            *(volatile u32 *)0x440f80b8 = *(volatile u32 *)0x440f80a0;
            vme_cmd_18_sync();
            jpeg_csc_helper_209d0();
        }
    }

    if (p1 == 0) {
        *exp1 = 23;
    } else {
        sh = 23 - aac_fn_17118((u32)p1);
        if (sh != 0) {
            vme_cmd_02();
            *exp1 += sh;
            *(volatile u32 *)0x440f80a0 = (u32)count + 0xfffeU;
            *(volatile u32 *)0x440f8000 = 0x020a4000U;
            *(volatile u32 *)0x440f8008 = 0x030a4000U;
            *(volatile u32 *)0x440f8074 = 0x00003010U;
            *(volatile u32 *)0x440f8078 = 0x00003010U;
            *(volatile u32 *)0x440f809c = 0x84000563U;
            *(volatile u32 *)0x440f80b4 = 0x84060563U;
            *(volatile u32 *)0x440f8024 = (u32)sh;
            *(volatile u32 *)0x440f8034 = (u32)sh;
            *(volatile u32 *)0x440f80b8 = *(volatile u32 *)0x440f80a0;
            vme_cmd_18_sync();
            jpeg_csc_helper_209d0();
        }
    }
}

/* @target 0x8831636c 0x52c aac_sbr_vme_apply_lpc_band */
void aac_sbr_vme_apply_lpc_band(u32 sbr_state, const s32 *lb_exp, const s32 *params)
{
    s32 src_k = params[8];
    s32 bw = params[2];
    s32 bw2 = params[3];
    s32 dst_k = params[7];
    s32 t0 = (s32)(*(u8 *)(sbr_state + 0x78)) + 2;
    s32 nt = ((s32)(*(u8 *)(sbr_state + 0x78 + *(u8 *)(sbr_state + 0x6c))) + 2) - t0;
    u32 a0_re, a0_im, a1_re, a1_im;
    u32 src_base, dst_base, src_cnt, dst_cnt;
    s32 sh0, sh1;
    s64 p;

    p = (s64)bw * (s64)(*(volatile s32 *)(0x44001488U + (u32)src_k * 4U));
    a0_re = aac_fn_07000((u32)p, (s32)(p >> 32), 23);
    p = (s64)bw * (s64)(*(volatile s32 *)(0x44005488U + (u32)src_k * 4U));
    a0_im = aac_fn_07000((u32)p, (s32)(p >> 32), 23);
    p = (s64)bw2 * (s64)(*(volatile s32 *)(0x44001588U + (u32)src_k * 4U));
    a1_re = aac_fn_07000((u32)p, (s32)(p >> 32), 23);
    p = (s64)bw2 * (s64)(*(volatile s32 *)(0x44005588U + (u32)src_k * 4U));
    a1_im = aac_fn_07000((u32)p, (s32)(p >> 32), 23);

    src_base = (u32)(t0 * 32 + src_k);
    dst_base = (u32)(t0 * 64 + dst_k);
    src_cnt = (u32)(nt * 32) + 0x001fffe0U;
    dst_cnt = (u32)(nt * 64) + 0x003fffc0U;

    vme_cmd_02();
    *(volatile u32 *)0x440f8000 = 0x020a4000U;
    *(volatile u32 *)0x440f8008 = 0x030a4000U;
    *(volatile u32 *)0x440f8074 = 0x0000aa88U;
    *(volatile u32 *)0x440f8078 = 0x0000aa88U;
    *(volatile u32 *)0x440f809c = src_base + 0x84000000U;
    *(volatile u32 *)0x440f812c = src_base + 0x84001000U;
    *(volatile u32 *)0x440f8024 = (u32)params[0];
    *(volatile u32 *)0x440f8034 = (u32)params[0];
    *(volatile u32 *)0x440f80a0 = src_cnt;
    *(volatile u32 *)0x440f80b4 = dst_base + 0x840605feU;
    *(volatile u32 *)0x440f80b8 = dst_cnt;
    *(volatile u32 *)0x440f8130 = src_cnt;
    *(volatile u32 *)0x440f8144 = dst_base + 0x840615feU;
    *(volatile u32 *)0x440f8148 = dst_cnt;
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();

    sh0 = (params[4] + params[5] - 23 + lb_exp[src_k]) - params[1];
    sh1 = (params[4] + params[6] - 23 + lb_exp[src_k]) - params[1];

    vme_cmd_02();
    *(volatile u32 *)0x440f8000 = (u32)sh0 + 0x01204040U;
    *(volatile u32 *)0x440f8004 = (u32)sh0 + 0x01a04040U;
    *(volatile u32 *)0x440f8008 = (u32)sh0 + 0x01a04040U;
    *(volatile u32 *)0x440f800c = (u32)sh0 + 0x01204040U;
    *(volatile u32 *)0x440f8010 = 0xaa020000U;
    *(volatile u32 *)0x440f8014 = 0x84428000U;
    *(volatile u32 *)0x440f8018 = 0xbb020000U;
    *(volatile u32 *)0x440f801c = 0x94c20000U;
    *(volatile u32 *)0x440f806c = 0xa0400000U;
    *(volatile u32 *)0x440f8070 = 0x00002210U;
    *(volatile u32 *)0x440f8074 = 0x0000aa88U;
    *(volatile u32 *)0x440f8078 = 0x0000aa88U;
    *(volatile u32 *)0x440f8024 = a0_re;
    *(volatile u32 *)0x440f802c = a0_im;
    *(volatile u32 *)0x440f8034 = a0_re;
    *(volatile u32 *)0x440f803c = a0_im;
    *(volatile u32 *)0x440f809c = dst_base + 0x840605feU;
    *(volatile u32 *)0x440f80a0 = dst_cnt;
    *(volatile u32 *)0x440f80b4 = dst_base + 0x840c05feU;
    *(volatile u32 *)0x440f80b8 = dst_cnt;
    *(volatile u32 *)0x440f8114 = src_base + 0x83ffffe0U;
    *(volatile u32 *)0x440f8118 = src_cnt;
    *(volatile u32 *)0x440f812c = dst_base + 0x840615feU;
    *(volatile u32 *)0x440f8130 = dst_cnt;
    *(volatile u32 *)0x440f8144 = dst_base + 0x840c15feU;
    *(volatile u32 *)0x440f8148 = dst_cnt;
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();

    vme_cmd_02();
    *(volatile u32 *)0x440f8000 = (u32)sh1 + 0x01204040U;
    *(volatile u32 *)0x440f8004 = (u32)sh1 + 0x01a04040U;
    *(volatile u32 *)0x440f8008 = (u32)sh1 + 0x01a04040U;
    *(volatile u32 *)0x440f800c = (u32)sh1 + 0x01204040U;
    *(volatile u32 *)0x440f8010 = 0xaa020000U;
    *(volatile u32 *)0x440f8014 = 0x84428000U;
    *(volatile u32 *)0x440f8018 = 0xbb020000U;
    *(volatile u32 *)0x440f801c = 0x94c20000U;
    *(volatile u32 *)0x440f806c = 0xa0400000U;
    *(volatile u32 *)0x440f8070 = 0x00002210U;
    *(volatile u32 *)0x440f8074 = 0x0000aa88U;
    *(volatile u32 *)0x440f8078 = 0x0000aa88U;
    *(volatile u32 *)0x440f8024 = a1_re;
    *(volatile u32 *)0x440f802c = a1_im;
    *(volatile u32 *)0x440f8034 = a1_re;
    *(volatile u32 *)0x440f803c = a1_im;
    *(volatile u32 *)0x440f809c = dst_base + 0x840605feU;
    *(volatile u32 *)0x440f80a0 = dst_cnt;
    *(volatile u32 *)0x440f80b4 = dst_base + 0x840c05feU;
    *(volatile u32 *)0x440f80b8 = dst_cnt;
    *(volatile u32 *)0x440f8114 = src_base + 0x83ffffc0U;
    *(volatile u32 *)0x440f8118 = src_cnt;
    *(volatile u32 *)0x440f812c = dst_base + 0x840615feU;
    *(volatile u32 *)0x440f8130 = dst_cnt;
    *(volatile u32 *)0x440f8144 = dst_base + 0x840c15feU;
    *(volatile u32 *)0x440f8148 = dst_cnt;
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
}
