#include "me_types.h"

extern void me_dcache_writeback_range(void *addr, u32 size);
extern void me_dcache_invalidate_range(void *addr, u32 size);
extern void vme_load_microcode(const void *ucode);
extern void vme_cmd_02(void);
extern void vme_cmd_18_sync(void);
extern void vme_dma_load_a(const void *src, u32 vme_addr, u32 len);
extern void vme_dma_load_b(void *dst, u32 vme_addr, u32 len);
extern void vme_dma_raw_a(u32 vme_dst, u32 vme_src, u32 len);
extern void jpeg_csc_helper_209b4(void);
extern void jpeg_csc_helper_209d0(void);
extern void jpeg_csc_fn_1e44c(u32 dst, s32 val, u32 len);
extern void me_tail_helper_8be28(u32 env, s32 val);

extern u32 aac_fn_07000(u32 lo, s32 hi, u32 shift);
extern u32 aac_fn_09c60(const u8 *start, u32 start_bit, const u8 *end, u32 end_bit);
extern s32 aac_fn_0f1fc(u32 sr, s32 *idx_out);
extern void aac_fn_14adc(u32 sbr_state);
extern void aac_vme_hw_152e0(u32 sbr_state, s32 *exp_arr);
extern s32 aac_fn_15530(const s32 *exp_arr);
extern void aac_helper_15554(void);
extern void aac_vme_hw_1557c(const s32 *exp_arr, s32 k);
extern s32 aac_vme_hw_15b74(s32 cov_exp);
extern void aac_fn_15c7c(s32 cov_exp, s32 k);
extern void aac_fn_15f0c(s32 cov_exp, s32 k);
extern void aac_vme_hw_160c4(u32 count, s32 *exp0, s32 *exp1);
extern void aac_vme_hw_1636c(u32 sbr_state, const s32 *lb_exp, const s32 *params);
extern s32 aac_fn_1aa78(u32 ctx, u32 sbr_elem, u32 sbr_state, s32 ch);
extern s32 aac_fn_1b00c(u32 ctx, u32 sbr_elem, u32 sbr_state);
extern s32 aac_fn_1b340(u32 ctx, u32 sbr_elem, u32 sbr_state0, u32 sbr_state1);
extern s32 aac_fn_1ba08(u32 ctx, u32 sbr_elem);
extern s32 aac_fn_1c3b0(u32 ctx, u32 sbr_elem);
extern s32 aac_fn_1c508(u32 ctx, u32 sbr_elem, u32 sbr_state);
extern s32 aac_fn_1cb0c(u32 ctx, u32 sbr_elem, u32 sbr_state);

extern const u32 g_aac_sr_table[];
extern const s32 g_sbr_huff_offset_tbl[10];
extern const u8 *const g_sbr_huff_tables[10];
extern const u32 g_sbr_vme_ucode_qmf_fft[];
extern const s32 g_sbr_recip_exp_tbl[];
extern const u32 g_sbr_recip_mant_tbl[];
extern const s32 g_sbr_log2_tbl[];

/* Forward declarations */
u32 aac_sbr_bs_get_bits(u32 bs, u32 nbits);
s32 aac_sbr_bs_bit_pos(u32 ctx);
s32 aac_sbr_calc_msb_hf(u32 val);
s32 aac_sbr_calc_msb_qmf(u32 val);
s32 aac_sbr_parse_header(u32 ctx, u32 sbr_elem);
void aac_sbr_check_header_change(u32 ctx, u32 sbr_elem);
s32 aac_sbr_parse_data(u32 ctx, u32 sbr_elem, u32 sbr_state);
s32 aac_sbr_parse_sce(u32 ctx, u32 sbr_elem, u32 sbr_state);
s32 aac_sbr_parse_cpe(u32 ctx, u32 sbr_elem, u32 sbr_state0, u8 *sbr_state1);
s32 aac_sbr_parse_grid(u32 ctx, u32 sbr_elem, u32 sbr_state);
s32 aac_sbr_parse_dtdf(u32 ctx, u32 sbr_state);
s32 aac_sbr_parse_invf(u32 ctx, u32 sbr_state);
s32 aac_sbr_parse_env_data(u32 ctx, u32 sbr_elem, u32 sbr_state, u32 ch);
s32 aac_sbr_parse_noise_data(u32 ctx, u32 sbr_elem, u32 sbr_state, s8 ch);
s32 aac_sbr_huff_decode(u32 ctx, s32 tbl_idx, s32 *val_out);
s32 aac_sbr_parse_sinusoids(u32 ctx, u32 sbr_elem, u32 sbr_state);

/* @target 0x88316898 0x124 aac_sbr_vme_copy_patch_band */
void aac_sbr_vme_copy_patch_band(u32 sbr_state, s32 shift, s32 dst_k, s32 src_k)
{
    s32 t0 = (s32)(*(u8 *)(sbr_state + 0x78)) + 2;
    s32 nt = ((s32)(*(u8 *)(sbr_state + 0x78 + *(u8 *)(sbr_state + 0x6c))) + 2) - t0;
    u32 src_base = (u32)(t0 * 32 + src_k);
    u32 dst_base = (u32)(t0 * 64 + dst_k);

    vme_cmd_02();
    *(volatile u32 *)0x440f8000 = 0x020a4000U;
    *(volatile u32 *)0x440f8008 = 0x030a4000U;
    *(volatile u32 *)0x440f8074 = 0x0000aa88U;
    *(volatile u32 *)0x440f8078 = 0x0000aa88U;
    *(volatile u32 *)0x440f809c = src_base + 0x84000000U;
    *(volatile u32 *)0x440f812c = src_base + 0x84001000U;
    *(volatile u32 *)0x440f80a0 = (u32)(nt * 32) + 0x001fffe0U;
    *(volatile u32 *)0x440f8130 = *(volatile u32 *)0x440f80a0;
    *(volatile u32 *)0x440f80b4 = dst_base + 0x840605feU;
    *(volatile u32 *)0x440f8144 = dst_base + 0x840615feU;
    *(volatile u32 *)0x440f80b8 = (u32)(nt * 64) + 0x003fffc0U;
    *(volatile u32 *)0x440f8148 = *(volatile u32 *)0x440f80b8;
    *(volatile u32 *)0x440f8024 = (u32)shift;
    *(volatile u32 *)0x440f8034 = (u32)shift;
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
}

/* @target 0x883169bc 0x228 aac_sbr_vme_norm_hf_gen */
s32 aac_sbr_vme_norm_hf_gen(u32 sbr_state, s32 cur_exp)
{
    s32 t0 = (s32)(*(u8 *)(sbr_state + 0x78)) + 2;
    s32 nt = ((s32)(*(u8 *)(sbr_state + 0x78 + *(u8 *)(sbr_state + 0x6c))) + 2) - t0;
    u32 base = (u32)(t0 * 64);
    s32 peak;

    vme_cmd_02();
    *(volatile u32 *)0x440f80a4 = (u32)(nt * 64) + 0x00407fc0U;
    *(volatile u32 *)0x440f80bc = 0x00017fffU + (u32)nt;
    *(volatile u32 *)0x440f809c = base + 0x860005feU;
    *(volatile u32 *)0x440f812c = base + 0x860015feU;
    *(volatile u32 *)0x440f8000 = 0x0210c000U;
    *(volatile u32 *)0x440f8008 = 0x0310c000U;
    *(volatile u32 *)0x440f8074 = 0x0000aa88U;
    *(volatile u32 *)0x440f8078 = 0x0000aa88U;
    *(volatile u32 *)0x440f80a0 = 0x0001003fU;
    *(volatile u32 *)0x440f8130 = 0x0001003fU;
    *(volatile u32 *)0x440f80b4 = 0x80060500U;
    *(volatile u32 *)0x440f80b8 = 0x0001003fU;
    *(volatile u32 *)0x440f8144 = 0x80061500U;
    *(volatile u32 *)0x440f8148 = 0x0001003fU;
    *(volatile u32 *)0x440f8134 = *(volatile u32 *)0x440f80a4;
    *(volatile u32 *)0x440f814c = *(volatile u32 *)0x440f80bc;
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();

    peak = (*(volatile s32 *)0x44005400 > *(volatile s32 *)0x44001400)
         ? *(volatile s32 *)0x44005400 : *(volatile s32 *)0x44001400;
    if (peak != 0) {
        s32 sh = 23 - aac_sbr_calc_msb_hf((u32)peak);
        if (sh != 0) {
            vme_cmd_02();
            cur_exp += sh;
            *(volatile u32 *)0x440f80a4 = (u32)(nt * 64) + 0x00407fc0U;
            *(volatile u32 *)0x440f809c = base + 0x860005feU;
            *(volatile u32 *)0x440f812c = base + 0x860015feU;
            *(volatile u32 *)0x440f80b4 = base + 0x860605feU;
            *(volatile u32 *)0x440f8144 = base + 0x860615feU;
            *(volatile u32 *)0x440f8000 = 0x020a4000U;
            *(volatile u32 *)0x440f8008 = 0x030a4000U;
            *(volatile u32 *)0x440f8074 = 0x0000aa88U;
            *(volatile u32 *)0x440f8078 = 0x0000aa88U;
            *(volatile u32 *)0x440f80a0 = 0x0001003fU;
            *(volatile u32 *)0x440f8130 = 0x0001003fU;
            *(volatile u32 *)0x440f80b8 = 0x0001003fU;
            *(volatile u32 *)0x440f8148 = 0x0001003fU;
            *(volatile u32 *)0x440f8024 = (u32)sh;
            *(volatile u32 *)0x440f8034 = (u32)sh;
            *(volatile u32 *)0x440f80bc = *(volatile u32 *)0x440f80a4;
            *(volatile u32 *)0x440f8134 = *(volatile u32 *)0x440f80a4;
            *(volatile u32 *)0x440f814c = *(volatile u32 *)0x440f80a4;
            vme_cmd_18_sync();
            jpeg_csc_helper_209d0();
        }
    }
    return cur_exp;
}

/* @target 0x88316be4 0x534 aac_sbr_hf_gen_patches */
s32 aac_sbr_hf_gen_patches(u32 ctx, u32 sbr_elem, u32 sbr_state)
{
    s32 lb_exp[32];
    s32 exp0 = 13, exp1 = 12;
    s32 base_exp, i, p, sb;
    u32 k0, npatch;
    u32 err = 0;

    if (*(u8 *)(sbr_state + 0x78) + 2U >= 9U) { err = 0x9cb; goto fail; }
    if (*(u8 *)(sbr_state + 0x78 + *(u8 *)(sbr_state + 0x6c)) + 2U >= 0x29U) { err = 0x9cc; goto fail; }
    if (*(u8 *)(sbr_elem + 0xd8) >= 0x21U) { err = 0x9cd; goto fail; }
    if (*(u8 *)(sbr_state + 0x6e) + 1U >= 0x41U) { err = 0x9ce; goto fail; }

    {
        s32 init_e = *(s32 *)(*(u32 *)(sbr_state + 0xa88) + 0x28c4);
        for (i = 0; i < 32; i++) lb_exp[i] = init_e;
    }
    aac_vme_hw_152e0(sbr_state, lb_exp);
    aac_fn_14adc(sbr_state);
    base_exp = aac_fn_15530(lb_exp);
    aac_helper_15554();

    k0 = *(u8 *)(sbr_elem + 0xd8);
    for (i = 1; i < (s32)k0; i++) {
        s32 cov_exp;
        s32 a0r, a0i, a1r, a1i;
        s32 m0, m1;

        aac_vme_hw_1557c(lb_exp, i);
        cov_exp = aac_vme_hw_15b74(lb_exp[i] * 2 - 31);
        aac_fn_15c7c(cov_exp, i);
        aac_fn_15f0c(cov_exp, i);

        a0r = *(volatile s32 *)(0x44001488U + (u32)i * 4U);
        a0i = *(volatile s32 *)(0x44005488U + (u32)i * 4U);
        m0 = (s32)aac_fn_07000((u32)((s64)a0r * a0r), (s32)(((s64)a0r * a0r) >> 32), (u32)(exp0 << 1))
           + (s32)aac_fn_07000((u32)((s64)a0i * a0i), (s32)(((s64)a0i * a0i) >> 32), (u32)(exp0 << 1));
        a1r = *(volatile s32 *)(0x44001588U + (u32)i * 4U);
        a1i = *(volatile s32 *)(0x44005588U + (u32)i * 4U);
        m1 = (s32)aac_fn_07000((u32)((s64)a1r * a1r), (s32)(((s64)a1r * a1r) >> 32), (u32)(exp1 << 1))
           + (s32)aac_fn_07000((u32)((s64)a1i * a1i), (s32)(((s64)a1i * a1i) >> 32), (u32)(exp1 << 1));
        if (m0 >= 16 || m1 >= 16) {
            *(volatile u32 *)(0x44001488U + (u32)i * 4U) = 0;
            *(volatile u32 *)(0x44005488U + (u32)i * 4U) = 0;
            *(volatile u32 *)(0x44001588U + (u32)i * 4U) = 0;
            *(volatile u32 *)(0x44005588U + (u32)i * 4U) = 0;
        }
    }
    aac_vme_hw_160c4(k0, &exp0, &exp1);

    npatch = *(u8 *)(sbr_elem + 0x15d);
    for (p = 0; p < (s32)npatch; p++) {
        u32 p_start = *(u8 *)(sbr_elem + 0x19e + p);
        u32 p_num = *(u8 *)(sbr_elem + 0x15e + p);
        if (p_start + p_num >= 0x21U) { err = 0x9cf; goto fail; }

        for (sb = 0; sb < (s32)p_num; sb++) {
            s32 dst_k = (s32)(*(u8 *)(sbr_elem + 0xd7)) + sb;
            s32 src_k = (s32)p_start + sb;
            s32 q, j;

            for (j = 0; j < p; j++) dst_k += *(u8 *)(sbr_elem + 0x15e + j);
            for (q = 0; q < (s32)(*(u8 *)(sbr_state + 0x6e)); q++) {
                if (dst_k >= (s32)(*(u8 *)(sbr_elem + 0xda + q)) &&
                    dst_k < (s32)(*(u8 *)(sbr_elem + 0xdb + q))) {
                    break;
                }
            }
            if (dst_k >= 64) { err = 0x9d0; goto fail; }
            if (*(s32 *)(ctx + 0x14d84 + (u32)q * 4U) < 1) {
                if ((s32)(*(u8 *)(sbr_state + 0x78 + *(u8 *)(sbr_state + 0x6c))) + (s32)(*(u8 *)(sbr_elem + 0x1de)) >= 0x29) {
                    err = 0x9d1;
                    goto fail;
                }
                aac_sbr_vme_copy_patch_band(sbr_state, base_exp - lb_exp[src_k], dst_k, src_k);
            } else {
                s32 params[9];
                params[0] = base_exp - lb_exp[src_k];
                params[1] = base_exp;
                params[2] = *(s32 *)(ctx + 0x14c80 + (u32)q * 4U);
                params[3] = *(s32 *)(ctx + 0x14d84 + (u32)q * 4U);
                params[4] = *(s32 *)(ctx + 0x14d80);
                params[5] = exp0;
                params[6] = exp1;
                params[7] = dst_k;
                params[8] = src_k;
                aac_vme_hw_1636c(sbr_state, lb_exp, params);
            }
        }
    }

    **(s32 **)(sbr_state + 0xa88) = aac_sbr_vme_norm_hf_gen(sbr_state, base_exp);
    return 0;

fail:
    *(u32 *)(ctx + 0x18984) = err;
    *(u32 *)(ctx + 0x2084) = 0x138;
    return -1;
}

/* @target 0x88317118 0x98 aac_sbr_calc_msb_hf */
s32 aac_sbr_calc_msb_hf(u32 val)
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

/* @target 0x883171b0 0x33c aac_sbr_parse_extension */
s32 aac_sbr_parse_extension(u32 ctx, s32 cnt, s8 crc_flag)
{
    u8 elem_idx = *(u8 *)(ctx + 0x5f74);
    s32 start_bits = aac_sbr_bs_bit_pos(ctx);
    u8 ch_slot = *(u8 *)(ctx + 0x5f73);
    u32 sbr_elem = ctx + 0x8bb4 + (u32)elem_idx * 0x1f0;
    u32 sbr_state = ctx + 0x8f94 + (u32)ch_slot * 0x5b40;
    s32 sr_idx = 0;
    s32 crc_ok = 1;
    s32 ret;
    u32 sbr_sr;

    *(u8 *)(ctx + 0x14614 + (u32)ch_slot) = elem_idx;
    if (*(u8 *)(sbr_elem + 0x1e4) == 1) {
        *(u8 *)(ctx + 0x14615 + (u32)ch_slot) = elem_idx;
    }
    *(u8 *)(ctx + 0x5f74) = (u8)(elem_idx + 1U);

    sbr_sr = g_aac_sr_table[*(s32 *)(ctx + 0x147b0) * 5] << 1;
    *(u32 *)(ctx + 0x5f64) = sbr_sr;
    ret = aac_fn_0f1fc(sbr_sr, &sr_idx);
    if (ret != 0) {
        *(u32 *)(ctx + 0x2084) = 0x166;
        return ret;
    }
    *(u32 *)(ctx + 0x14618) = 1;
    *(u8 *)(ctx + 0x5f68) = (u8)sr_idx;

    if (crc_flag != 0) {
        u32 bs = *(u32 *)(ctx + 0x5508);
        u32 expected = aac_sbr_bs_get_bits(bs, 10);
        u32 avail, rem, byte_back, bit_off, total_bits;
        const u8 *start_p, *end_p;

        if (cnt < 2) {
            *(u32 *)(ctx + 0x2084) = 0x184;
            return -1;
        }
        avail = *(u32 *)(bs + 0x18);
        rem = avail & 7U;
        byte_back = (avail >> 3) + (u32)(rem != 0);
        start_p = (const u8 *)(*(u32 *)(bs + 0x10) + (*(u32 *)(bs + 4) - byte_back));
        bit_off = (rem != 0) ? (8U - rem) : 0U;
        total_bits = (u32)(cnt * 8 - 14);
        end_p = (avail < total_bits) ? (start_p + ((total_bits - avail) >> 3)) : start_p;
        crc_ok = (expected == aac_fn_09c60(start_p, bit_off, end_p + byte_back, (total_bits - rem) & 7U));
    }

    if (*(u8 *)(sbr_elem + 0x1e1) != 3 && crc_ok) {
        u8 hdr_flag = (u8)aac_sbr_bs_get_bits(*(u32 *)(ctx + 0x5508), 1);
        *(u8 *)(sbr_elem + 4) = hdr_flag;
        if (hdr_flag != 0) {
            ret = aac_sbr_parse_header(ctx, sbr_elem);
            if (ret != 0) return ret;
            aac_sbr_check_header_change(ctx, sbr_elem);
        }
    }

    if (*(u8 *)(ctx + 0x5f63) == 1) {
        ret = aac_fn_1ba08(ctx, sbr_elem);
        if (ret != 0) return ret;
        ret = aac_fn_1c3b0(ctx, sbr_elem);
        if (ret != 0) return ret;
        ret = aac_fn_1c508(ctx, sbr_elem, sbr_state);
        if (ret != 0) return ret;
        *(u32 *)(sbr_state + 0xa8c) = 1;
    }

    if (*(s32 *)(sbr_state + 0xa8c) == 1) {
        ret = aac_sbr_parse_data(ctx, sbr_elem, sbr_state);
        if (ret != 0) return ret;
    }

    {
        s32 used = aac_sbr_bs_bit_pos(ctx) - start_bits;
        s32 pad = (cnt * 8 - used) - 4;
        while (pad >= 8) {
            aac_sbr_bs_get_bits(*(u32 *)(ctx + 0x5508), 8);
            pad -= 8;
        }
        if (pad > 0) {
            aac_sbr_bs_get_bits(*(u32 *)(ctx + 0x5508), (u32)pad & 0xffU);
        }
    }
    return cnt;
}

/* @target 0x883174ec 0x160 aac_sbr_parse_header */
s32 aac_sbr_parse_header(u32 ctx, u32 sbr_elem)
{
    u32 bs = *(u32 *)(ctx + 0x5508);
    u8 extra1, extra2;

    *(u8 *)(sbr_elem + 5) = (u8)aac_sbr_bs_get_bits(bs, 1);
    *(u8 *)(sbr_elem + 6) = (u8)aac_sbr_bs_get_bits(bs, 4);
    *(u8 *)(sbr_elem + 7) = (u8)aac_sbr_bs_get_bits(bs, 4);
    *(u8 *)(sbr_elem + 8) = (u8)aac_sbr_bs_get_bits(bs, 3);
    aac_sbr_bs_get_bits(bs, 2);
    extra1 = (u8)aac_sbr_bs_get_bits(bs, 1);
    extra2 = (u8)aac_sbr_bs_get_bits(bs, 1);

    if (extra1 == 0) {
        *(u8 *)(sbr_elem + 9) = 2;
        *(u8 *)(sbr_elem + 10) = 1;
        *(u8 *)(sbr_elem + 11) = 2;
    } else {
        *(u8 *)(sbr_elem + 9) = (u8)aac_sbr_bs_get_bits(bs, 2);
        *(u8 *)(sbr_elem + 10) = (u8)aac_sbr_bs_get_bits(bs, 1);
        *(u8 *)(sbr_elem + 11) = (u8)aac_sbr_bs_get_bits(bs, 2);
    }
    if (extra2 == 0) {
        *(u8 *)(sbr_elem + 12) = 2;
        *(u8 *)(sbr_elem + 13) = 2;
        *(u8 *)(sbr_elem + 14) = 1;
        *(u8 *)(sbr_elem + 15) = 1;
    } else {
        *(u8 *)(sbr_elem + 12) = (u8)aac_sbr_bs_get_bits(bs, 2);
        *(u8 *)(sbr_elem + 13) = (u8)aac_sbr_bs_get_bits(bs, 2);
        *(u8 *)(sbr_elem + 14) = (u8)aac_sbr_bs_get_bits(bs, 1);
        *(u8 *)(sbr_elem + 15) = (u8)aac_sbr_bs_get_bits(bs, 1);
    }
    return 0;
}

/* @target 0x8831764c 0x98 aac_sbr_parse_data */
s32 aac_sbr_parse_data(u32 ctx, u32 sbr_elem, u32 sbr_state)
{
    if (*(u8 *)(sbr_elem + 0x1e1) == 0) {
        if (*(u8 *)(sbr_elem + 0x1e4) == 0) {
            return aac_sbr_parse_sce(ctx, sbr_elem, sbr_state);
        }
        if (*(u8 *)(sbr_elem + 0x1e4) == 1) {
            return aac_sbr_parse_cpe(ctx, sbr_elem, sbr_state, (u8 *)(sbr_state + 0x5b40));
        }
    }
    *(u32 *)(ctx + 0x2084) = 0x17c;
    return -1;
}

/* @target 0x883176e4 0xc0 aac_sbr_check_header_change */
void aac_sbr_check_header_change(u32 ctx, u32 sbr_elem)
{
    u8 ch_slot = *(u8 *)(ctx + 0x5f73);
    if (*(s32 *)(ctx + 0x9a20 + (u32)ch_slot * 0x5b40) == 1 &&
        *(u8 *)(sbr_elem + 6) == *(u8 *)(sbr_elem + 0x1e5) &&
        *(u8 *)(sbr_elem + 7) == *(u8 *)(sbr_elem + 0x1e6) &&
        *(u8 *)(sbr_elem + 8) == *(u8 *)(sbr_elem + 0x1e7) &&
        *(u8 *)(sbr_elem + 9) == *(u8 *)(sbr_elem + 0x1e8) &&
        *(u8 *)(sbr_elem + 10) == *(u8 *)(sbr_elem + 0x1e9) &&
        *(u8 *)(sbr_elem + 11) == *(u8 *)(sbr_elem + 0x1ea)) {
        *(u8 *)(ctx + 0x5f63) = 0;
    } else {
        *(u8 *)(ctx + 0x5f63) = 1;
    }
    *(u8 *)(sbr_elem + 0x1e5) = *(u8 *)(sbr_elem + 6);
    *(u8 *)(sbr_elem + 0x1e6) = *(u8 *)(sbr_elem + 7);
    *(u8 *)(sbr_elem + 0x1e7) = *(u8 *)(sbr_elem + 8);
    *(u8 *)(sbr_elem + 0x1e8) = *(u8 *)(sbr_elem + 9);
    *(u8 *)(sbr_elem + 0x1e9) = *(u8 *)(sbr_elem + 10);
    *(u8 *)(sbr_elem + 0x1ea) = *(u8 *)(sbr_elem + 11);
}

/* @target 0x883177a4 0x21c aac_sbr_parse_sce */
s32 aac_sbr_parse_sce(u32 ctx, u32 sbr_elem, u32 sbr_state)
{
    u32 bs = *(u32 *)(ctx + 0x5508);
    s32 ret;

    if (aac_sbr_bs_get_bits(bs, 1) != 0) {
        aac_sbr_bs_get_bits(bs, 4);
    }
    *(u8 *)(sbr_state + 0x81) = *(u8 *)(sbr_elem + 5);

    ret = aac_sbr_parse_grid(ctx, sbr_elem, sbr_state); if (ret != 0) return ret;
    ret = aac_fn_1cb0c(ctx, sbr_elem, sbr_state); if (ret != 0) return ret;
    ret = aac_sbr_parse_dtdf(ctx, sbr_state); if (ret != 0) return ret;
    ret = aac_sbr_parse_invf(ctx, sbr_state); if (ret != 0) return ret;
    ret = aac_sbr_parse_env_data(ctx, sbr_elem, sbr_state, 0); if (ret != 0) return ret;
    ret = aac_sbr_parse_noise_data(ctx, sbr_elem, sbr_state, 0); if (ret != 0) return ret;

    *(u8 *)(sbr_state + 1) = (u8)aac_sbr_bs_get_bits(bs, 1);
    if (*(u8 *)(sbr_state + 1) == 0) {
        jpeg_csc_fn_1e44c(sbr_state + 0x28, 0, *(u8 *)(sbr_elem + 0x52));
    } else {
        ret = aac_sbr_parse_sinusoids(ctx, sbr_elem, sbr_state);
        if (ret != 0) return ret;
    }

    if (aac_sbr_bs_get_bits(bs, 1) != 0) {
        s32 cnt = (s32)aac_sbr_bs_get_bits(bs, 4);
        s32 bits;
        if (cnt == 15) cnt += (s32)aac_sbr_bs_get_bits(bs, 8);
        bits = cnt << 3;
        while (bits >= 8) {
            *(u8 *)(sbr_elem + 0x1e2) = (u8)aac_sbr_bs_get_bits(bs, 2);
            *(u8 *)(sbr_elem + 0x1e3) = (u8)aac_sbr_bs_get_bits(bs, 6);
            bits -= 8;
        }
        if (bits > 0) aac_sbr_bs_get_bits(bs, (u32)bits & 0xffU);
    }

    ret = aac_fn_1aa78(ctx, sbr_elem, sbr_state, 0);
    if (ret == 0) {
        ret = aac_fn_1b00c(ctx, sbr_elem, sbr_state);
    }
    return ret;
}

/* @target 0x883179c0 0x55c aac_sbr_parse_cpe */
s32 aac_sbr_parse_cpe(u32 ctx, u32 sbr_elem, u32 sbr_state0, u8 *sbr_state1)
{
    u32 bs = *(u32 *)(ctx + 0x5508);
    s32 ret, i;

    sbr_state1[0] = 1;
    *(u32 *)(sbr_state1 + 0xa8c) = *(u32 *)(sbr_state0 + 0xa8c);
    if (aac_sbr_bs_get_bits(bs, 1) != 0) {
        aac_sbr_bs_get_bits(bs, 4);
        aac_sbr_bs_get_bits(bs, 4);
    }
    *(u8 *)(sbr_elem + 0x10) = (u8)aac_sbr_bs_get_bits(bs, 1);
    *(u8 *)(sbr_state0 + 0x81) = *(u8 *)(sbr_elem + 5);
    sbr_state1[0x81] = *(u8 *)(sbr_elem + 5);

    if (*(u8 *)(sbr_elem + 0x10) == 1) {
        u32 n_q;
        ret = aac_sbr_parse_grid(ctx, sbr_elem, sbr_state0); if (ret != 0) return ret;
        ret = aac_fn_1cb0c(ctx, sbr_elem, sbr_state0); if (ret != 0) return ret;
        sbr_state1[2] = *(u8 *)(sbr_state0 + 2);
        sbr_state1[3] = *(u8 *)(sbr_state0 + 3);
        sbr_state1[0xc] = *(u8 *)(sbr_state0 + 0xc);
        sbr_state1[0x17] = *(u8 *)(sbr_state0 + 0x17);
        sbr_state1[0x6c] = *(u8 *)(sbr_state0 + 0x6c);
        sbr_state1[0x6d] = *(u8 *)(sbr_state0 + 0x6d);
        sbr_state1[0x6e] = *(u8 *)(sbr_state0 + 0x6e);
        sbr_state1[0x81] = *(u8 *)(sbr_state0 + 0x81);
        for (i = 0; i <= (s32)(*(u8 *)(sbr_state0 + 0x6c)); i++) {
            sbr_state1[4 + i] = *(u8 *)(sbr_state0 + 4 + i);
            sbr_state1[0x78 + i] = *(u8 *)(sbr_state0 + 0x78 + i);
        }
        for (i = 0; i <= (s32)(*(u8 *)(sbr_state0 + 0x6d)); i++) {
            sbr_state1[0x7e + i] = *(u8 *)(sbr_state0 + 0x7e + i);
        }
        ret = aac_sbr_parse_dtdf(ctx, sbr_state0); if (ret != 0) return ret;
        ret = aac_sbr_parse_dtdf(ctx, (u32)sbr_state1); if (ret != 0) return ret;
        ret = aac_sbr_parse_invf(ctx, sbr_state0); if (ret != 0) return ret;
        n_q = *(u8 *)(sbr_state0 + 0x6e);
        if (n_q >= 6U) {
            *(u32 *)(ctx + 0x18984) = 0xa29;
            *(u32 *)(ctx + 0x2084) = 0x138;
            return -1;
        }
        for (i = 0; i < (s32)n_q; i++) sbr_state1[0x23 + i] = *(u8 *)(sbr_state0 + 0x23 + i);
        ret = aac_sbr_parse_env_data(ctx, sbr_elem, sbr_state0, 0); if (ret != 0) return ret;
        ret = aac_sbr_parse_noise_data(ctx, sbr_elem, sbr_state0, 0); if (ret != 0) return ret;
        ret = aac_sbr_parse_env_data(ctx, sbr_elem, (u32)sbr_state1, 1); if (ret != 0) return ret;
    } else {
        ret = aac_sbr_parse_grid(ctx, sbr_elem, sbr_state0); if (ret != 0) return ret;
        ret = aac_sbr_parse_grid(ctx, sbr_elem, (u32)sbr_state1); if (ret != 0) return ret;
        ret = aac_fn_1cb0c(ctx, sbr_elem, sbr_state0); if (ret != 0) return ret;
        ret = aac_fn_1cb0c(ctx, sbr_elem, (u32)sbr_state1); if (ret != 0) return ret;
        sbr_state1[0x6e] = *(u8 *)(sbr_state0 + 0x6e);
        ret = aac_sbr_parse_dtdf(ctx, sbr_state0); if (ret != 0) return ret;
        ret = aac_sbr_parse_dtdf(ctx, (u32)sbr_state1); if (ret != 0) return ret;
        ret = aac_sbr_parse_invf(ctx, sbr_state0); if (ret != 0) return ret;
        ret = aac_sbr_parse_invf(ctx, (u32)sbr_state1); if (ret != 0) return ret;
        ret = aac_sbr_parse_env_data(ctx, sbr_elem, sbr_state0, 0); if (ret != 0) return ret;
        ret = aac_sbr_parse_env_data(ctx, sbr_elem, (u32)sbr_state1, 1); if (ret != 0) return ret;
        ret = aac_sbr_parse_noise_data(ctx, sbr_elem, sbr_state0, 0); if (ret != 0) return ret;
    }

    ret = aac_sbr_parse_noise_data(ctx, sbr_elem, (u32)sbr_state1, 1);
    if (ret != 0) return ret;

    *(u8 *)(sbr_state0 + 1) = (u8)aac_sbr_bs_get_bits(bs, 1);
    if (*(u8 *)(sbr_state0 + 1) == 0) {
        jpeg_csc_fn_1e44c(sbr_state0 + 0x28, 0, *(u8 *)(sbr_elem + 0x52));
    } else {
        ret = aac_sbr_parse_sinusoids(ctx, sbr_elem, sbr_state0);
        if (ret != 0) return ret;
    }
    sbr_state1[1] = (u8)aac_sbr_bs_get_bits(bs, 1);
    if (sbr_state1[1] == 0) {
        jpeg_csc_fn_1e44c((u32)(sbr_state1 + 0x28), 0, *(u8 *)(sbr_elem + 0x52));
    } else {
        ret = aac_sbr_parse_sinusoids(ctx, sbr_elem, (u32)sbr_state1);
        if (ret != 0) return ret;
    }

    if (aac_sbr_bs_get_bits(bs, 1) != 0) {
        s32 cnt = (s32)aac_sbr_bs_get_bits(bs, 4);
        s32 bits;
        if (cnt == 15) cnt += (s32)aac_sbr_bs_get_bits(bs, 8);
        bits = cnt << 3;
        while (bits >= 8) {
            *(u8 *)(sbr_elem + 0x1e2) = (u8)aac_sbr_bs_get_bits(bs, 2);
            *(u8 *)(sbr_elem + 0x1e3) = (u8)aac_sbr_bs_get_bits(bs, 6);
            bits -= 8;
        }
        if (bits > 0) aac_sbr_bs_get_bits(bs, (u32)bits & 0xffU);
    }

    ret = aac_fn_1aa78(ctx, sbr_elem, sbr_state0, 0); if (ret != 0) return ret;
    ret = aac_fn_1aa78(ctx, sbr_elem, (u32)sbr_state1, 1); if (ret != 0) return ret;
    if (*(u8 *)(sbr_elem + 0x10) == 1) {
        return aac_fn_1b340(ctx, sbr_elem, sbr_state0, (u32)sbr_state1);
    }
    ret = aac_fn_1b00c(ctx, sbr_elem, sbr_state0);
    if (ret == 0) ret = aac_fn_1b00c(ctx, sbr_elem, (u32)sbr_state1);
    return ret;
}

/* @target 0x88317f1c 0x464 aac_sbr_parse_grid */
s32 aac_sbr_parse_grid(u32 ctx, u32 sbr_elem, u32 sbr_state)
{
    static const u8 ptr_bits[6] = { 0, 1, 2, 2, 3, 3 };
    u32 bs = *(u32 *)(ctx + 0x5508);
    u8 cls = (u8)aac_sbr_bs_get_bits(bs, 2);
    u8 nenv = 0;
    s32 i;

    (void)sbr_elem;
    *(u8 *)(sbr_state + 2) = cls;
    if (cls == 0) {
        u32 tmp = 1U << aac_sbr_bs_get_bits(bs, 2);
        if (tmp > 4U) tmp = 4U;
        nenv = (u8)tmp;
        *(u8 *)(sbr_state + 3) = nenv;
        if (nenv == 1) *(u8 *)(sbr_state + 0x81) = 0;
        *(u8 *)(sbr_state + 4) = (u8)aac_sbr_bs_get_bits(bs, 1);
        for (i = 1; i < (s32)nenv; i++) {
            *(u8 *)(sbr_state + 4 + i) = *(u8 *)(sbr_state + 4);
        }
    } else if (cls == 1) {
        *(u8 *)(sbr_state + 0xe) = (u8)aac_sbr_bs_get_bits(bs, 2);
        *(u8 *)(sbr_state + 0x10) = (u8)aac_sbr_bs_get_bits(bs, 2);
        nenv = (u8)(*(u8 *)(sbr_state + 0x10) + 1U);
        if (nenv > 4) nenv = 4;
        *(u8 *)(sbr_state + 3) = nenv;
        for (i = 0; i < (s32)nenv - 1; i++) {
            *(u8 *)(sbr_state + 0x14 + i) = (u8)(aac_sbr_bs_get_bits(bs, 2) * 2U + 2U);
        }
        *(u8 *)(sbr_state + 0xc) = (u8)aac_sbr_bs_get_bits(bs, ptr_bits[nenv]);
        for (i = 0; i < (s32)nenv; i++) {
            *(u8 *)(sbr_state + 3 + (nenv - i)) = (u8)aac_sbr_bs_get_bits(bs, 1);
        }
    } else if (cls == 2) {
        *(u8 *)(sbr_state + 0xd) = (u8)aac_sbr_bs_get_bits(bs, 2);
        *(u8 *)(sbr_state + 0xf) = (u8)aac_sbr_bs_get_bits(bs, 2);
        nenv = (u8)(*(u8 *)(sbr_state + 0xf) + 1U);
        if (nenv > 4) nenv = 4;
        *(u8 *)(sbr_state + 3) = nenv;
        for (i = 0; i < (s32)nenv - 1; i++) {
            *(u8 *)(sbr_state + 0x11 + i) = (u8)(aac_sbr_bs_get_bits(bs, 2) * 2U + 2U);
        }
        *(u8 *)(sbr_state + 0xc) = (u8)aac_sbr_bs_get_bits(bs, ptr_bits[nenv]);
        for (i = 0; i < (s32)nenv; i++) {
            *(u8 *)(sbr_state + 4 + i) = (u8)aac_sbr_bs_get_bits(bs, 1);
        }
    } else if (cls == 3) {
        *(u8 *)(sbr_state + 0xd) = (u8)aac_sbr_bs_get_bits(bs, 2);
        *(u8 *)(sbr_state + 0xe) = (u8)aac_sbr_bs_get_bits(bs, 2);
        *(u8 *)(sbr_state + 0xf) = (u8)aac_sbr_bs_get_bits(bs, 2);
        *(u8 *)(sbr_state + 0x10) = (u8)aac_sbr_bs_get_bits(bs, 2);
        nenv = (u8)(*(u8 *)(sbr_state + 0xf) + *(u8 *)(sbr_state + 0x10) + 1U);
        if (nenv > 5) nenv = 5;
        *(u8 *)(sbr_state + 3) = nenv;
        for (i = 0; i < (s32)(*(u8 *)(sbr_state + 0xf)); i++) {
            *(u8 *)(sbr_state + 0x11 + i) = (u8)(aac_sbr_bs_get_bits(bs, 2) * 2U + 2U);
        }
        for (i = 0; i < (s32)(*(u8 *)(sbr_state + 0x10)); i++) {
            *(u8 *)(sbr_state + 0x14 + i) = (u8)(aac_sbr_bs_get_bits(bs, 2) * 2U + 2U);
        }
        *(u8 *)(sbr_state + 0xc) = (u8)aac_sbr_bs_get_bits(bs, ptr_bits[nenv]);
        for (i = 0; i < (s32)nenv; i++) {
            *(u8 *)(sbr_state + 4 + i) = (u8)aac_sbr_bs_get_bits(bs, 1);
        }
    } else {
        *(u32 *)(ctx + 0x2084) = 0x17e;
        return -1;
    }

    *(u8 *)(sbr_state + 0x17) = (nenv > 1) ? 2 : 1;
    *(u8 *)(sbr_state + 0x6c) = nenv;
    *(u8 *)(sbr_state + 0x6d) = *(u8 *)(sbr_state + 0x17);
    if (nenv == 0) {
        *(u32 *)(ctx + 0x2084) = 0x17e;
        return -1;
    }
    return 0;
}

/* @target 0x88318380 0xa4 aac_sbr_parse_dtdf */
s32 aac_sbr_parse_dtdf(u32 ctx, u32 sbr_state)
{
    u32 bs = *(u32 *)(ctx + 0x5508);
    s32 i;
    for (i = 0; i < (s32)(*(u8 *)(sbr_state + 3)); i++) {
        *(u8 *)(sbr_state + 0x18 + i) = (u8)aac_sbr_bs_get_bits(bs, 1);
    }
    for (i = 0; i < (s32)(*(u8 *)(sbr_state + 0x17)); i++) {
        *(u8 *)(sbr_state + 0x20 + i) = (u8)aac_sbr_bs_get_bits(bs, 1);
    }
    return 0;
}

/* @target 0x88318424 0xa4 aac_sbr_parse_invf */
s32 aac_sbr_parse_invf(u32 ctx, u32 sbr_state)
{
    u32 bs = *(u32 *)(ctx + 0x5508);
    u32 n_q = *(u8 *)(sbr_state + 0x6e);
    u32 i;

    if (n_q >= 6U) {
        *(u32 *)(ctx + 0x18984) = 0xa2a;
        *(u32 *)(ctx + 0x2084) = 0x138;
        return -1;
    }
    for (i = 0; i < n_q; i++) {
        *(u8 *)(sbr_state + 0x23 + i) = (u8)aac_sbr_bs_get_bits(bs, 2);
    }
    return 0;
}

/* @target 0x883184c8 0x264 aac_sbr_parse_env_data */
s32 aac_sbr_parse_env_data(u32 ctx, u32 sbr_elem, u32 sbr_state, u32 ch)
{
    s32 t_huff, f_huff;
    u32 nenv = *(u8 *)(sbr_state + 3);
    u32 e, b;
    s32 val, ret;

    ch &= 0xffU;
    if (*(u8 *)(sbr_elem + 0x10) != 0 && ch != 0) {
        t_huff = (*(u8 *)(sbr_state + 0x81) == 0) ? 2 : 6;
        f_huff = (*(u8 *)(sbr_state + 0x81) == 0) ? 3 : 7;
    } else {
        t_huff = (*(u8 *)(sbr_state + 0x81) == 0) ? 0 : 4;
        f_huff = (*(u8 *)(sbr_state + 0x81) == 0) ? 1 : 5;
    }

    if (nenv >= 6U) {
        *(u32 *)(ctx + 0x18984) = 0xa2b;
        *(u32 *)(ctx + 0x2084) = 0x138;
        return -1;
    }

    for (e = 0; e < nenv; e++) {
        u8 nb = *(u8 *)(sbr_elem + 0x54 + *(u8 *)(sbr_state + 4 + e));
        if (nb > 64) {
            *(u32 *)(ctx + 0x18984) = 0xa2c;
            *(u32 *)(ctx + 0x2084) = 0x138;
            return -1;
        }
        if (*(u8 *)(sbr_state + 0x18 + e) == 0) {
            u32 bits = (*(u8 *)(sbr_elem + 0x10) != 0 && ch != 0)
                     ? ((*(u8 *)(sbr_state + 0x81) == 0) ? 6U : 5U)
                     : ((*(u8 *)(sbr_state + 0x81) == 0) ? 7U : 6U);
            *(u32 *)(sbr_state + 0x84 + e * 0x100) = aac_sbr_bs_get_bits(*(u32 *)(ctx + 0x5508), bits);
            for (b = 1; b < (u32)nb; b++) {
                ret = aac_sbr_huff_decode(ctx, f_huff, &val);
                if (ret != 0) return ret;
                *(s32 *)(sbr_state + 0x84 + e * 0x100 + b * 4U) = val;
            }
        } else {
            for (b = 0; b < (u32)nb; b++) {
                ret = aac_sbr_huff_decode(ctx, t_huff, &val);
                if (ret != 0) return ret;
                *(s32 *)(sbr_state + 0x84 + e * 0x100 + b * 4U) = val;
            }
        }
    }
    return 0;
}

/* @target 0x8831872c 0x1c4 aac_sbr_parse_noise_data */
s32 aac_sbr_parse_noise_data(u32 ctx, u32 sbr_elem, u32 sbr_state, s8 ch)
{
    s32 t_huff = (*(u8 *)(sbr_elem + 0x10) != 0 && ch != 0) ? 9 : 8;
    s32 f_huff = (*(u8 *)(sbr_elem + 0x10) != 0 && ch != 0) ? 7 : 5;
    u32 n_q = *(u8 *)(sbr_state + 0x6e);
    u32 n_noise = *(u8 *)(sbr_state + 0x17);
    u32 q, b;
    s32 val, ret;

    if (n_q >= 65U) {
        *(u32 *)(ctx + 0x18984) = 0xa2d;
        *(u32 *)(ctx + 0x2084) = 0x138;
        return -1;
    }
    for (q = 0; q < n_noise; q++) {
        if (*(u8 *)(sbr_state + 0x20 + q) == 0) {
            *(u32 *)(sbr_state + 0x584 + q * 0x100) = aac_sbr_bs_get_bits(*(u32 *)(ctx + 0x5508), 5);
            for (b = 1; b < n_q; b++) {
                ret = aac_sbr_huff_decode(ctx, f_huff, &val);
                if (ret != 0) return ret;
                *(s32 *)(sbr_state + 0x584 + q * 0x100 + b * 4U) = val;
            }
        } else {
            for (b = 0; b < n_q; b++) {
                ret = aac_sbr_huff_decode(ctx, t_huff, &val);
                if (ret != 0) return ret;
                *(s32 *)(sbr_state + 0x584 + q * 0x100 + b * 4U) = val;
            }
        }
    }
    return 0;
}

/* @target 0x883188f0 0xf8 aac_sbr_huff_decode */
s32 aac_sbr_huff_decode(u32 ctx, s32 tbl_idx, s32 *val_out)
{
    s32 offset = g_sbr_huff_offset_tbl[tbl_idx];
    u32 count = (u32)(offset * 2 + 1);
    const u8 *tbl = g_sbr_huff_tables[tbl_idx];
    u32 cur_len = 0, code = 0, i;

    for (i = 0; i < count; i++, tbl += 8) {
        s32 dlen = (s32)tbl[1] - (s32)cur_len;
        if (dlen > 0) {
            u32 b = aac_sbr_bs_get_bits(*(u32 *)(ctx + 0x5508), (u32)dlen & 0xffU);
            cur_len = tbl[1];
            code = (code << ((u32)dlen & 0x1fU)) | b;
        }
        if (code == *(const u32 *)(tbl + 4)) {
            *val_out = (s32)tbl[0] - offset;
            return 0;
        }
    }
    *val_out = 0;
    *(u32 *)(ctx + 0x2084) = 0x185;
    return -1;
}

/* @target 0x883189e8 0xa4 aac_sbr_parse_sinusoids */
s32 aac_sbr_parse_sinusoids(u32 ctx, u32 sbr_elem, u32 sbr_state)
{
    u32 n_hi = *(u8 *)(sbr_elem + 0x52);
    u32 i;

    if (n_hi >= 65U) {
        *(u32 *)(ctx + 0x18984) = 0xa2e;
        *(u32 *)(ctx + 0x2084) = 0x138;
        return -1;
    }
    for (i = 0; i < n_hi; i++) {
        *(u8 *)(sbr_state + 0x28 + i) = (u8)aac_sbr_bs_get_bits(*(u32 *)(ctx + 0x5508), 1);
    }
    return 0;
}

/* @target 0x88318a8c 0xa4 aac_sbr_bs_get_bits */
u32 aac_sbr_bs_get_bits(u32 bs, u32 nbits)
{
    s32 avail, pos;
    const u8 *p;

    if (nbits == 0) return 0;
    avail = *(s32 *)(bs + 0x18);
    if (avail < 0x11) {
        pos = *(s32 *)(bs + 4);
        if (pos > 0x600) me_tail_helper_8be28(bs + 0x24, 1);
        p = (const u8 *)(*(u32 *)(bs + 0x10) + (u32)pos);
        *(s32 *)(bs + 4) = pos + 2;
        *(u32 *)(bs + 0x1c) = (*(u32 *)(bs + 0x1c) << 16) | ((u32)p[0] << 8) | (u32)p[1];
        avail += 16;
        *(s32 *)(bs + 0x18) = avail;
    }
    avail -= (s32)nbits;
    *(s32 *)(bs + 0x18) = avail;
    return (*(u32 *)(bs + 0x1c) >> (avail & 0x1f)) & ((1U << (nbits & 0x1f)) - 1U);
}

/* @target 0x88318b30 0xa4 aac_sbr_vme_qmf_synth_load */
void aac_sbr_vme_qmf_synth_load(u32 ctx, u32 sbr_state)
{
    me_dcache_writeback_range((void *)(sbr_state + 0x1c84), 0x1200);
    vme_dma_load_a((const void *)(sbr_state + 0x1c84), 0x9b80, 0x480);
    jpeg_csc_helper_209b4();
    me_dcache_invalidate_range((void *)(ctx + 0x18504), 0x200);
    vme_dma_load_b((void *)(ctx + 0x18504), 0x0840, 0x40);
    jpeg_csc_helper_209b4();
    vme_dma_load_b((void *)(ctx + 0x18604), 0x1840, 0x40);
    jpeg_csc_helper_209b4();
}

/* @target 0x88318bd4 0x1f0 aac_sbr_vme_qmf_synth_pre */
void aac_sbr_vme_qmf_synth_pre(u32 ctx, s32 slot)
{
    if (slot == 1) {
        me_dcache_writeback_range((void *)(ctx + 0x18504), 0x200);
        vme_dma_load_a((const void *)(ctx + 0x18504), 0x0840, 0x40);
        jpeg_csc_helper_209b4();
        vme_dma_load_a((const void *)(ctx + 0x18604), 0x1840, 0x40);
        jpeg_csc_helper_209b4();
    }
    vme_cmd_02();
    *(volatile u32 *)0x440f80e4 = (u32)(slot * 64) + 0x84000000U;
    *(volatile u32 *)0x440f8000 = 0x02a00057U;
    *(volatile u32 *)0x440f8004 = 0x13a00057U;
    *(volatile u32 *)0x440f8008 = 0x12a00057U;
    *(volatile u32 *)0x440f800c = 0x03a00057U;
    *(volatile u32 *)0x440f8010 = 0x84428041U;
    *(volatile u32 *)0x440f8018 = 0x94c20041U;
    *(volatile u32 *)0x440f806c = 0xa0000000U;
    *(volatile u32 *)0x440f8074 = 0x00001210U;
    *(volatile u32 *)0x440f8078 = 0x00003010U;
    *(volatile u32 *)0x440f8084 = 0x840004c0U;
    *(volatile u32 *)0x440f8088 = 0x0001003fU;
    *(volatile u32 *)0x440f80cc = 0x840000c0U;
    *(volatile u32 *)0x440f80d0 = 0x0001003fU;
    *(volatile u32 *)0x440f80e8 = 0x0001003fU;
    *(volatile u32 *)0x440f80b4 = 0x84090000U;
    *(volatile u32 *)0x440f80b8 = 0x0001003fU;
    *(volatile u32 *)0x440f80c8 = 0x20030007U;
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();

    vme_cmd_02();
    *(volatile u32 *)0x440f8000 = 0x0000c000U;
    *(volatile u32 *)0x440f8008 = 0x0000c000U;
    *(volatile u32 *)0x440f8024 = 0;
    *(volatile u32 *)0x440f8034 = 0;
    *(volatile u32 *)0x440f8074 = 0x00003010U;
    *(volatile u32 *)0x440f8078 = 0x00003010U;
    *(volatile u32 *)0x440f809c = 0x80000000U;
    *(volatile u32 *)0x440f80a0 = 0x0001003fU;
    *(volatile u32 *)0x440f80b4 = 0x84060000U;
    *(volatile u32 *)0x440f80b8 = 0x0001003fU;
    *(volatile u32 *)0x440f80c4 = 0x00020040U;
    *(volatile u32 *)0x440f80c8 = 0x20230007U;
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();
}

/* @target 0x88318dc4 0x18c aac_sbr_vme_qmf_synth_norm0 */
s32 aac_sbr_vme_qmf_synth_norm0(s32 cur_exp)
{
    u32 saved = *(volatile u32 *)0x44004400;
    s32 peak;

    vme_cmd_02();
    *(volatile u32 *)0x440f8000 = 0x0210c000U;
    *(volatile u32 *)0x440f8008 = 0x0310c000U;
    *(volatile u32 *)0x440f8024 = 0;
    *(volatile u32 *)0x440f8034 = 0;
    *(volatile u32 *)0x440f8074 = 0x00003010U;
    *(volatile u32 *)0x440f8078 = 0x00003010U;
    *(volatile u32 *)0x440f809c = 0x84000000U;
    *(volatile u32 *)0x440f80a0 = 0x0001007fU;
    *(volatile u32 *)0x440f80b4 = 0x80060100U;
    *(volatile u32 *)0x440f80b8 = 0x0001007fU;
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();

    peak = (*(volatile s32 *)0x44004400 < *(volatile s32 *)0x44000400)
         ? *(volatile s32 *)0x44000400 : *(volatile s32 *)0x44004400;
    if (peak != 0) {
        s32 sh = 23 - aac_sbr_calc_msb_qmf((u32)peak);
        if (sh != 0) {
            vme_cmd_02();
            cur_exp += sh;
            *(volatile u32 *)0x440f8000 = 0x020a4000U;
            *(volatile u32 *)0x440f8008 = 0x030a4000U;
            *(volatile u32 *)0x440f8074 = 0x00003010U;
            *(volatile u32 *)0x440f8078 = 0x00003010U;
            *(volatile u32 *)0x440f809c = 0x84000000U;
            *(volatile u32 *)0x440f80a0 = 0x0001007fU;
            *(volatile u32 *)0x440f80b4 = 0x84060000U;
            *(volatile u32 *)0x440f80b8 = 0x0001007fU;
            *(volatile u32 *)0x440f8024 = (u32)sh;
            *(volatile u32 *)0x440f8034 = (u32)sh;
            vme_cmd_18_sync();
            jpeg_csc_helper_209d0();
        }
    }
    *(volatile u32 *)0x44004400 = saved;
    return cur_exp;
}

/* @target 0x88318f50 0x9c aac_sbr_vme_qmf_synth_fft */
void aac_sbr_vme_qmf_synth_fft(void)
{
    vme_cmd_02();
    *(volatile u32 *)0x440f8004 = 0x02008000U;
    *(volatile u32 *)0x440f800c = 0x03008000U;
    *(volatile u32 *)0x440f8074 = 0x00003010U;
    *(volatile u32 *)0x440f8078 = 0x00001210U;
    *(volatile u32 *)0x440f809c = 0x84000000U;
    *(volatile u32 *)0x440f80a0 = 0x0001007fU;
    *(volatile u32 *)0x440f80fc = 0x84060000U;
    *(volatile u32 *)0x440f8100 = 0x0001007fU;
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
    vme_load_microcode(g_sbr_vme_ucode_qmf_fft);
    jpeg_csc_helper_209b4();
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
}

/* @target 0x88318fec 0x228 aac_sbr_vme_qmf_synth_norm1 */
s32 aac_sbr_vme_qmf_synth_norm1(s32 cur_exp)
{
    vme_cmd_02();
    *(volatile u32 *)0x440f8000 = 0xad940000U;
    *(volatile u32 *)0x440f8004 = 0x0210c000U;
    *(volatile u32 *)0x440f8008 = 0x0290c000U;
    *(volatile u32 *)0x440f800c = 0x0310c000U;
    *(volatile u32 *)0x440f8010 = 0x0390c000U;
    *(volatile u32 *)0x440f8014 = 0x8c940000U;
    *(volatile u32 *)0x440f8018 = 0x9d140000U;
    *(volatile u32 *)0x440f8074 = 0x00001010U;
    *(volatile u32 *)0x440f809c = 0x84000000U;
    *(volatile u32 *)0x440f80a0 = 0x0002007eU;
    *(volatile u32 *)0x440f80e4 = 0x84000001U;
    *(volatile u32 *)0x440f80e8 = 0x0002007eU;
    *(volatile u32 *)0x440f80b4 = 0x800c0100U;
    *(volatile u32 *)0x440f80b8 = 0x0002007eU;
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();

    if (*(volatile u32 *)0x44000400 == 0) {
        vme_cmd_02();
        cur_exp = 23;
        *(volatile u32 *)0x440f8000 = 0x02808000U;
        *(volatile u32 *)0x440f8008 = 0x03808000U;
        *(volatile u32 *)0x440f8074 = 0x00001210U;
        *(volatile u32 *)0x440f8078 = 0x00003010U;
        *(volatile u32 *)0x440f80e4 = 0x84000001U;
        *(volatile u32 *)0x440f80e8 = 0x0002007eU;
        *(volatile u32 *)0x440f80b4 = 0x84060001U;
        *(volatile u32 *)0x440f80b8 = 0x0002007eU;
        vme_cmd_18_sync();
    } else {
        s32 sh = 23 - aac_sbr_calc_msb_qmf(*(volatile u32 *)0x44000400);
        if (sh != 0) {
            cur_exp += sh;
            vme_cmd_02();
            *(volatile u32 *)0x440f8000 = 0x020a4000U;
            *(volatile u32 *)0x440f8008 = 0x030a4000U;
            *(volatile u32 *)0x440f8074 = 0x00003010U;
            *(volatile u32 *)0x440f8078 = 0x00003010U;
            *(volatile u32 *)0x440f809c = 0x84000000U;
            *(volatile u32 *)0x440f80a0 = 0x0002007eU;
            *(volatile u32 *)0x440f80b4 = 0x84060000U;
            *(volatile u32 *)0x440f80b8 = 0x0002007eU;
            *(volatile u32 *)0x440f8024 = (u32)sh;
            *(volatile u32 *)0x440f8034 = (u32)sh;
            vme_cmd_18_sync();

            vme_cmd_02();
            *(volatile u32 *)0x440f8000 = 0x028a4000U;
            *(volatile u32 *)0x440f8008 = 0x038a4000U;
            *(volatile u32 *)0x440f8074 = 0x00001210U;
            *(volatile u32 *)0x440f8078 = 0x00003010U;
            *(volatile u32 *)0x440f80e4 = 0x84000001U;
            *(volatile u32 *)0x440f80e8 = 0x0002007eU;
            *(volatile u32 *)0x440f80b4 = 0x84060001U;
            *(volatile u32 *)0x440f80b8 = 0x0002007eU;
            *(volatile u32 *)0x440f8024 = (u32)sh;
            *(volatile u32 *)0x440f8034 = (u32)sh;
            jpeg_csc_helper_209d0();
            vme_cmd_18_sync();
        }
    }
    return cur_exp;
}

/* @target 0x88319214 0xa0 aac_sbr_vme_qmf_synth_post */
void aac_sbr_vme_qmf_synth_post(void)
{
    vme_cmd_02();
    *(volatile u32 *)0x440f8000 = 0x8c828041U;
    *(volatile u32 *)0x440f8004 = 0x40200057U;
    *(volatile u32 *)0x440f8008 = 0x60a00057U;
    *(volatile u32 *)0x440f8074 = 0x00003010U;
    *(volatile u32 *)0x440f8084 = 0x84000500U;
    *(volatile u32 *)0x440f8088 = 0x0001007fU;
    *(volatile u32 *)0x440f80cc = 0x84000100U;
    *(volatile u32 *)0x440f80d0 = 0x0001007fU;
    *(volatile u32 *)0x440f809c = 0x84000000U;
    *(volatile u32 *)0x440f80a0 = 0x0001007fU;
    *(volatile u32 *)0x440f80b4 = 0x84090300U;
    *(volatile u32 *)0x440f80b8 = 0x0001007fU;
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
}

/* @target 0x883192b4 0x248 aac_sbr_vme_qmf_synth_align */
s32 aac_sbr_vme_qmf_synth_align(s32 ring_off, s32 new_exp, s32 old_exp)
{
    s32 e_new = new_exp, e_old = old_exp, e_min;
    u32 copy_len;

    vme_cmd_02();
    *(volatile u32 *)0x440f8000 = 0x0210c000U;
    *(volatile u32 *)0x440f809c = 0x84000300U;
    *(volatile u32 *)0x440f80a0 = 0x0001007fU;
    *(volatile u32 *)0x440f80b4 = 0x80060100U;
    *(volatile u32 *)0x440f80b8 = 0x0001007fU;
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();
    if (*(volatile u32 *)0x44000400 != 0) {
        e_new += 23 - aac_sbr_calc_msb_qmf(*(volatile u32 *)0x44000400);
    }

    vme_cmd_02();
    *(volatile u32 *)0x440f80cc = (u32)ring_off + 0x84000880U;
    *(volatile u32 *)0x440f8000 = 0x0090c000U;
    *(volatile u32 *)0x440f8070 = 0x00009999U;
    *(volatile u32 *)0x440f80d0 = 0x0001047fU;
    *(volatile u32 *)0x440f80b4 = 0x80060100U;
    *(volatile u32 *)0x440f80b8 = 0x0001047fU;
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();
    if (*(volatile u32 *)0x44000400 != 0) {
        e_old += 23 - aac_sbr_calc_msb_qmf(*(volatile u32 *)0x44000400);
    }

    e_min = (e_old < e_new) ? e_old : e_new;
    if (e_min != new_exp) {
        vme_cmd_02();
        *(volatile u32 *)0x440f8024 = (u32)(e_min - new_exp);
        *(volatile u32 *)0x440f8000 = 0x020a4000U;
        *(volatile u32 *)0x440f809c = 0x84000300U;
        *(volatile u32 *)0x440f80a0 = 0x0001007fU;
        *(volatile u32 *)0x440f80b4 = 0x84060300U;
        *(volatile u32 *)0x440f80b8 = 0x0001007fU;
        vme_cmd_18_sync();
        jpeg_csc_helper_209d0();
    }
    if (e_min == old_exp) {
        copy_len = 0x80;
    } else {
        vme_cmd_02();
        *(volatile u32 *)0x440f8000 = 0x008a4000U;
        *(volatile u32 *)0x440f80cc = (u32)ring_off + 0x84000880U;
        *(volatile u32 *)0x440f8024 = (u32)(e_min - old_exp);
        *(volatile u32 *)0x440f8070 = 0x00009999U;
        *(volatile u32 *)0x440f80d0 = 0x0001047fU;
        *(volatile u32 *)0x440f80b4 = 0x84060380U;
        *(volatile u32 *)0x440f80b8 = 0x0001047fU;
        vme_cmd_18_sync();
        jpeg_csc_helper_209d0();
        copy_len = 0x500;
    }
    vme_dma_raw_a(0x8800U + (u32)ring_off, 0x0300, copy_len);
    jpeg_csc_helper_209b4();
    return e_min;
}

/* @target 0x883194fc 0x44 aac_sbr_vme_qmf_synth_push */
void aac_sbr_vme_qmf_synth_push(s32 ring_off)
{
    jpeg_csc_helper_209d0();
    vme_dma_raw_a(0x8800U + (u32)ring_off, 0x0300, 0x80);
    jpeg_csc_helper_209b4();
}

/* @target 0x88319540 0x134 aac_sbr_vme_qmf_synth_window */
void aac_sbr_vme_qmf_synth_window(s32 ring_off)
{
    vme_cmd_02();
    *(volatile u32 *)0x440f80cc = (u32)ring_off + 0x86000800U;
    *(volatile u32 *)0x440f8000 = 0x00a00057U;
    *(volatile u32 *)0x440f8070 = 0x00009998U;
    *(volatile u32 *)0x440f8084 = 0x86000580U;
    *(volatile u32 *)0x440f8088 = 0x0001003fU;
    *(volatile u32 *)0x440f808c = 0x00808200U;
    *(volatile u32 *)0x440f80d0 = 0x0001003fU;
    *(volatile u32 *)0x440f80d4 = 0x01008400U;
    *(volatile u32 *)0x440f80b4 = 0x86060000U;
    *(volatile u32 *)0x440f80b8 = 0x0001003fU;
    *(volatile u32 *)0x440f80bc = 0x00808200U;
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();

    vme_cmd_02();
    *(volatile u32 *)0x440f80cc = (u32)ring_off + 0x860008c0U;
    *(volatile u32 *)0x440f8000 = 0x00a00057U;
    *(volatile u32 *)0x440f8070 = 0x00009998U;
    *(volatile u32 *)0x440f8084 = 0x860005c0U;
    *(volatile u32 *)0x440f8088 = 0x0001003fU;
    *(volatile u32 *)0x440f808c = 0x00808200U;
    *(volatile u32 *)0x440f80d0 = 0x0001003fU;
    *(volatile u32 *)0x440f80d4 = 0x01008400U;
    *(volatile u32 *)0x440f80b4 = 0x86060040U;
    *(volatile u32 *)0x440f80b8 = 0x0001003fU;
    *(volatile u32 *)0x440f80bc = 0x00808200U;
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
}

/* @target 0x88319674 0x18c aac_sbr_vme_qmf_synth_accum */
void aac_sbr_vme_qmf_synth_accum(u32 ctx, s32 out_off, s32 slot, s32 exp)
{
    vme_cmd_02();
    if (exp < 0) {
        *(volatile u32 *)0x440f8000 = 0x02250000U;
        *(volatile u32 *)0x440f8034 = (u32)(-exp);
        *(volatile u32 *)0x440f8008 = 0x040a4800U;
        *(volatile u32 *)0x440f8144 = (u32)out_off + 0x82090000U;
        *(volatile u32 *)0x440f8030 = 0;
    } else {
        *(volatile u32 *)0x440f8008 = (u32)exp + 0x02250840U;
        *(volatile u32 *)0x440f8144 = (u32)out_off + 0x82060000U;
    }
    *(volatile u32 *)0x440f814c = 0x0001803fU;
    *(volatile u32 *)0x440f8148 = 0x00010009U;
    *(volatile u32 *)0x440f80ac = 0x04020000U;
    *(volatile u32 *)0x440f80a4 = 0x0001803fU;
    *(volatile u32 *)0x440f80a0 = 0x00400240U;
    *(volatile u32 *)0x440f809c = 0x86000000U;
    jpeg_csc_helper_209d0();
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();

    if (slot < 2) {
        void *dst = (void *)(ctx + 0x18744 + (u32)slot * 0x100U);
        me_dcache_invalidate_range(dst, 0x100);
        vme_dma_load_b(dst, 0x1000U + (u32)slot * 0x40U, 0x40);
        jpeg_csc_helper_209b4();
    }
}

/* @target 0x88319800 0x94 aac_sbr_vme_qmf_synth_save */
void aac_sbr_vme_qmf_synth_save(u32 ctx, u32 sbr_state, s32 ring_off)
{
    me_dcache_invalidate_range((void *)(sbr_state + 0x1c84), 0x1400);
    vme_dma_load_b((void *)(sbr_state + 0x1c84), 0x8800U + (u32)ring_off, 0x480);
    jpeg_csc_helper_209b4();
    me_dcache_writeback_range((void *)(ctx + 0x18744), 0x200);
    vme_dma_load_a((const void *)(ctx + 0x18744), 0x1000, 0x80);
    jpeg_csc_helper_209b4();
}

/* @target 0x88319894 0x124 aac_sbr_qmf_synthesis */
void aac_sbr_qmf_synthesis(u32 ctx, u32 sbr_elem, u32 sbr_state)
{
    s32 in_exp = *(s32 *)(ctx + 0x17ac0);
    s32 ring_exp = *(s32 *)(sbr_state + 0x1c3c);
    s32 ring_off = 0x1380;
    s32 out_off = 0;
    s32 slot, cur_exp = ring_exp;

    (void)sbr_elem;
    aac_sbr_vme_qmf_synth_load(ctx, sbr_state);
    for (slot = 0; slot < 32; slot++) {
        aac_sbr_vme_qmf_synth_pre(ctx, slot);
        cur_exp = aac_sbr_vme_qmf_synth_norm0(in_exp - 1);
        aac_sbr_vme_qmf_synth_fft();
        cur_exp = aac_sbr_vme_qmf_synth_norm1(cur_exp - 7) + 1;
        ring_off -= 0x80;
        aac_sbr_vme_qmf_synth_post();
        if (ring_exp == cur_exp) {
            aac_sbr_vme_qmf_synth_push(ring_off);
        } else {
            cur_exp = aac_sbr_vme_qmf_synth_align(ring_off, cur_exp, ring_exp);
            ring_exp = cur_exp;
        }
        aac_sbr_vme_qmf_synth_window(ring_off);
        aac_sbr_vme_qmf_synth_accum(ctx, out_off, slot, cur_exp);
        out_off += 64;
    }
    aac_sbr_vme_qmf_synth_save(ctx, sbr_state, 0x380);
    *(s32 *)(sbr_state + 0x1c3c) = cur_exp;
}

/* @target 0x883199b8 0x98 aac_sbr_calc_msb_qmf */
s32 aac_sbr_calc_msb_qmf(u32 val)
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

/* @target 0x88319a50 0x1f4 aac_sbr_fixed_recip */
u32 aac_sbr_fixed_recip(s32 val, s32 in_exp, s32 *out_exp)
{
    s32 aval, bits = 0, idx, exp, sh;
    u32 est;
    s64 prod, err, refined;

    if (val == 0) {
        return 0x80000000U;
    }
    aval = (val < 0) ? -val : val;
    while (aval > 0) {
        aval >>= 1;
        bits++;
    }
    val <<= (23 - bits) & 0x1f;
    idx = (val >> 15) + 0x100;
    exp = (bits - in_exp) - 8 + g_sbr_recip_exp_tbl[idx];
    sh = (exp + in_exp + (23 - bits)) - 20;
    est = g_sbr_recip_mant_tbl[idx];
    *out_exp = exp;

    prod = (s64)(s32)est * (s64)val;
    if (sh < 0) {
        s32 rsh = 2 - sh;
        s64 two = (s64)2 << ((20 - rsh) & 0x3f);
        err = two - (prod >> (rsh & 0x3f));
        *out_exp = exp - sh;
        refined = (s64)(s32)est * err;
        return (u32)(refined >> 18);
    }
    err = (s64)0x200000 - (prod >> (sh & 0x3f));
    refined = (s64)(s32)est * err;
    return (u32)(refined >> 20);
}

/* @target 0x88319c44 0x138 aac_sbr_fixed_ln */
u32 aac_sbr_fixed_ln(s32 val, s32 in_exp, u32 frac_bits)
{
    s32 bits = 0, tmp = val, idx;
    u32 norm, frac, sh;
    s64 interp, log2_val, ln_val;

    if (val <= 0) {
        return 0x80000000U;
    }
    while (tmp > 0) {
        tmp >>= 1;
        bits++;
    }
    norm = (u32)val << ((23 - bits) & 0x1f);
    idx = (s32)((norm & 0x3fffffU) >> 14);
    frac = norm & 0x3fffU;
    sh = 37U - frac_bits;
    interp = (s64)(s32)frac * (s64)g_sbr_log2_tbl[idx + 1]
           + (s64)(s32)(0x4000U - frac) * (s64)g_sbr_log2_tbl[idx]
           + ((s64)1 << ((sh - 1U) & 0x3fU));
    log2_val = (interp >> (sh & 0x3fU)) - ((s64)(in_exp - bits) << (frac_bits & 0x1fU));
    ln_val = log2_val * 0x58b90cLL;
    return (u32)(ln_val >> 23);
}

/* @target 0x88319d7c 0x18 aac_sbr_bs_bit_pos */
s32 aac_sbr_bs_bit_pos(u32 ctx)
{
    u32 bs = *(u32 *)(ctx + 0x5508);
    return *(s32 *)(bs + 4) * 8 - *(s32 *)(bs + 0x18);
}

/* @target 0x88319d94 0x98 aac_sbr_vme_qmf_ana_load */
void aac_sbr_vme_qmf_ana_load(u32 sbr_state)
{
    me_dcache_writeback_range((void *)(sbr_state + 0x30c4), 0x480);
    vme_dma_load_a((const void *)(sbr_state + 0x30c4), 0x1ee0, 0x120);
    jpeg_csc_helper_209b4();
    vme_cmd_02();
    *(volatile u32 *)0x440f800c = 0x03008000U;
    *(volatile u32 *)0x440f812c = 0x84000000U;
    *(volatile u32 *)0x440f8130 = 0x000103ffU;
    *(volatile u32 *)0x440f818c = 0x840602e0U;
    *(volatile u32 *)0x440f8190 = 0x000103ffU;
    *(volatile u32 *)0x440f819c = 0x10020000U;
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();
}
