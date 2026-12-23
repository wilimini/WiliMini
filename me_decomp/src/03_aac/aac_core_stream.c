#include "me_types.h"

/* Forward declarations for cross-module AAC/VME/runtime helpers */
extern void me_memset_fast(void *dst, s32 val, u32 len);
extern s32 me_memcmp(const void *a, const void *b, u32 len);
extern void me_dcache_writeback_range(void *addr, u32 size);
extern void me_dcache_invalidate_range(void *addr, u32 size);
extern void me_bus_clk_enable(void);
extern void me_bus_clk_disable(void);
extern void me_vme_bus_enable(void);
extern void me_vme_bus_disable(void);
extern void vme_load_microcode(const void *ucode);
extern void vme_cmd_02(void);
extern void vme_cmd_18_sync(void);
extern void jpeg_csc_helper_209b4(void);
extern void jpeg_csc_helper_209d0(void);
extern void vme_dma_2d_c(void *dst, u32 vme_addr, s32 w, s32 h, s32 stride, s32 a5, s32 a6, s32 a7);
extern void vme_dma_2d_d(void *dst, u32 vme_addr, s32 w, s32 h, s32 stride, s32 a5, s32 a6, s32 a7);
extern s32 me_tail_fn_8bdec(u32 env);
extern void me_tail_helper_8be28(u32 env, s32 val);

extern void aac_fn_070b4(u32 ctx, s32 *consumed, s32 *out_bytes, u32 err_code);
extern void aac_fn_0b978(u32 bs, ...);
extern void aac_fn_0c658(u32 ctx, u32 bs);
extern void aac_fn_0f2e4(u32 ctx);
extern s32 aac_flt_10498(u32 ctx);
extern void aac_fn_0dc2c(u32 ctx);
extern void aac_fn_0cec8(u32 info, u32 a1, u32 a2, u32 a3, s32 mask);
extern void aac_vme_hw_0ccbc(u32 info, u32 a1, u32 a2);
extern void aac_vme_hw_0d880(u32 ctx, u32 info, s32 ch, s32 ch_idx);
extern void aac_vme_hw_0c9f8(u32 ctx, u32 chmap, u32 info, s32 ch, s32 ch_idx);
extern void aac_vme_hw_0cfa4(u32 ctx, u32 chmap, u8 flag, u32 w1, u32 w2, u32 tns_ptr);
extern s32 aac_vme_hw_0e058(u32 ctx, s32 ch_idx, s32 ch);
extern s32 aac_fn_10084(u32 ctx, u32 sbr_elem, u32 sbr_state);
extern u32 aac_fn_0a378(u32 bs, u32 nbits);
extern u32 aac_fn_0a41c(u32 bs, u32 nbits);
extern s32 aac_fn_0a204(u32 ctx, u32 chmap, s32 ch_idx, u32 *ics_out);
extern u8 aac_fn_0a798(u32 bs, u32 info, u32 a2, u8 a3, u32 a4);
extern s32 aac_fn_0ac30(u32 ctx, u32 chmap, u32 *ics, s32 common_win, s32 ch_idx, s32 ch, u8 *tmp);

extern const u32 g_aac_sr_table[];
extern const u8 g_aac_adif_magic[4];
extern const u32 g_aac_vme_ucode_peak0[];
extern const u32 g_aac_vme_ucode_peak1[];
extern const u32 g_aac_vme_ucode_norm2[];
extern s32 (*const g_aac_ext_jump_table[])(u32 ctx, u32 bs, s32 cnt);

/* Forward declarations within this file */
u32 aac_bs_get_bits(u32 bs, u32 nbits);
u32 aac_bs_get_bits_hdr(u32 bs, u32 nbits);
s32 aac_calc_msb_pos(u32 val);
void aac_bs_get_pos(u32 ctx, u32 *byte_pos, u32 *bit_pos);
u32 aac_crc16_update(const u8 *start, u32 start_bit, const u8 *end, u32 end_bit, s32 mode, u32 crc);
u16 aac_crc16_finish(u32 ctx);
s32 aac_init_window_info(u32 ctx);
s32 aac_vme_measure_peak(u32 ctx, s32 ch);
s32 aac_parse_adif_header(u32 ctx);
s32 aac_parse_adts_header(u32 ctx);
s32 aac_parse_pce(u32 ctx, s32 *pce, u32 bs);
s32 aac_apply_pce_config(u32 ctx, u32 *chmap, u32 *pce);
s32 aac_assign_channel_slot(u32 ctx, s32 is_cpe, s32 tag, s8 pos_char, s32 common_win, s32 *chmap);
s32 aac_find_channel_slot(u32 chmap, s32 elem_id, s32 tag);
s32 aac_validate_channel_config(u32 ctx, s32 *chmap, s32 init_mode);
void aac_reset_channel_map(u32 ctx, u32 *chmap);
s32 aac_parse_sce_cpe(u32 ctx, s32 elem_id, u32 chmap);

/* @target 0x88306f78 0x5c me_cmd_aac_set_param */
s32 me_cmd_aac_set_param(s32 p1, s32 p2, s32 p3, u32 ctx)
{
    u32 err;

    if ((u32)(p2 - 2) < 4U) {
        if (p1 == 0 && p3 == 0) {
            *(u32 *)(ctx + 0x14628) = 1;
            *(s32 *)(ctx + 0x147c0) = p2;
            *(u32 *)(ctx + 0x14620) = 0;
            *(s32 *)(ctx + 0x14624) = p2;
            *(u32 *)(ctx + 0x147bc) = 0;
            return 0;
        }
        err = 0x186;
    } else {
        err = 0x183;
    }
    *(u32 *)(ctx + 0x2084) = err;
    return -1;
}

/* @target 0x88307000 0xb4 aac_shift_round64_to_u32 */
u32 aac_shift_round64_to_u32(u32 lo, s32 hi, u32 shift)
{
    u32 r_hi;
    u32 r_lo;
    s32 sum_hi;
    u32 res;

    if (lo != 0 || hi != 0) {
        r_lo = shift - 1U;
        if ((s32)(r_lo << 26) < 0) {
            r_hi = 1U << (r_lo & 0x1f);
            r_lo = 0;
        } else {
            r_hi = 0;
            if ((r_lo << 26) != 0) {
                r_hi = 1U >> ((0U - r_lo) & 0x1f);
            }
            r_lo = 1U << (r_lo & 0x1f);
        }
        sum_hi = hi + (s32)r_hi + (s32)((lo + r_lo) < r_lo);
        if ((s32)(shift << 26) < 0) {
            res = (u32)(sum_hi >> (shift & 0x1f));
        } else {
            res = (lo + r_lo) >> (shift & 0x1f);
            if ((shift << 26) != 0) {
                res |= (u32)(sum_hi << ((0U - shift) & 0x1f));
            }
        }
        if (shift != 0) {
            lo = res;
        }
    }
    return lo;
}

/* @target 0x8830710c 0x12c aac_parse_dse */
s32 aac_parse_dse(u32 ctx, u32 bs, u32 *tag_out, s32 *cnt_out, u32 buf)
{
    s32 align_flag;
    s32 cnt;
    s32 i;
    u32 s_byte, s_bit, e_byte, e_bit;

    aac_bs_get_pos(ctx, &s_byte, &s_bit);
    *tag_out = aac_bs_get_bits(bs, 4);
    align_flag = (s32)aac_bs_get_bits(bs, 1);
    cnt = (s32)aac_bs_get_bits(bs, 8);
    if (cnt == 0xff) {
        cnt += (s32)aac_bs_get_bits(bs, 8);
    }
    *cnt_out = cnt;
    if (align_flag != 0) {
        aac_fn_0b978(bs);
    }
    for (i = 0; i < cnt; i++) {
        *(u8 *)(buf + (u32)i) = (u8)aac_bs_get_bits(bs, 8);
    }
    aac_bs_get_pos(ctx, &e_byte, &e_bit);
    *(u32 *)(ctx + 0x14c68) = aac_crc16_update(
        (const u8 *)s_byte, s_bit, (const u8 *)e_byte, e_bit, 0, *(u32 *)(ctx + 0x14c68));
    return 0;
}

/* @target 0x88307238 0xe4 aac_parse_ext_payload */
s32 aac_parse_ext_payload(u32 ctx, u32 bs, s32 cnt)
{
    u32 ext_type;
    s32 i;

    ext_type = aac_bs_get_bits(bs, 4);
    if (*(s32 *)(ctx + 0x14628) == 0 && (u32)(ext_type - 0xdU) < 2U) {
        ext_type = 0;
    }
    if (ext_type < 0xfU) {
        return g_aac_ext_jump_table[ext_type](ctx, bs, cnt);
    }
    aac_bs_get_bits(bs, 4);
    for (i = 0; i < cnt - 1; i++) {
        aac_bs_get_bits(bs, 8);
    }
    return cnt;
}

/* @target 0x8830740c 0xb0 aac_parse_fil */
void aac_parse_fil(u32 ctx, u32 bs, u32 unused_buf)
{
    s32 cnt;
    s32 consumed;

    (void)unused_buf;
    cnt = (s32)aac_bs_get_bits(bs, 4);
    if (cnt == 0xf) {
        cnt = (s32)aac_bs_get_bits(bs, 8) + 0xe;
    }
    while (cnt > 0) {
        consumed = aac_parse_ext_payload(ctx, bs, cnt);
        if (consumed < 0) {
            if (*(s32 *)(ctx + 0x2084) == 0) {
                *(u32 *)(ctx + 0x2084) = 0x164;
            }
            return;
        }
        cnt -= consumed;
    }
}

/* @target 0x883074bc 0x208 me_cmd_aac_open */
s32 me_cmd_aac_open(s32 sample_rate, void *ctx_ptr)
{
    u32 ctx = (u32)ctx_ptr;
    u32 bs;
    s32 i;
    u32 tmp;

    me_memset_fast(ctx_ptr, 0, 0x18988);
    *(u32 *)(ctx + 0x2094) = 0;
    *(u32 *)(ctx + 0x5508) = ctx + 0x5460;
    *(u32 *)(ctx + 0x414c) = ctx + 0x210c;
    *(u32 *)(ctx + 0x2098) = ctx + 0x310c;

    for (i = 0; i < 2; i++) {
        *(u32 *)(ctx + 0x4350 + (u32)i * 4) = ctx + 0x4150 + (u32)i * 0x100;
        *(u32 *)(ctx + 0x4458 + (u32)i * 4) = ctx + 0x4358 + (u32)i * 0x80;
        *(u32 *)(ctx + 0x4470 + (u32)i * 4) = ctx + 0x4460 + (u32)i * 8;
        *(u32 *)(ctx + 0x44a8 + (u32)i * 4) = ctx + 0x4478 + (u32)i * 0x18;
        *(u32 *)(ctx + 0x523c + (u32)i * 4) = ctx + 0x45b8 + (u32)i * 0x642;
        *(u8 *)(ctx + 0x544b + (u32)i * 2) = 0;
        *(u32 *)(ctx + 0x45b0 + (u32)i * 4) = ctx + 0x44b0 + (u32)i * 0x80;
    }

    bs = *(u32 *)(ctx + 0x5508);
    *(u32 *)(bs + 4) = 0x600;
    *(u32 *)(ctx + 0x147ac) = 1;
    *(u32 *)(ctx + 0x545c) = 0x10;
    *(s32 *)(ctx + 0x1470c) = -1;
    *(u32 *)(ctx + 0x146f4) = 0x48;
    *(u32 *)(ctx + 0x5454) = 1;
    *(s32 *)(ctx + 0x146f0) = -1;
    *(u32 *)(ctx + 0x14708) = 1;
    *(u32 *)(ctx + 0x5458) = 2;

    for (i = 0; i < 16; i++) {
        if ((s32)g_aac_sr_table[i * 5] == sample_rate) {
            break;
        }
    }
    if (i == 16 || sample_rate < 1) {
        *(u32 *)(ctx + 0x2084) = 0x122;
        return -1;
    }

    *(s32 *)(ctx + 0x147b0) = i;
    *(s32 *)(ctx + 0x147b4) = sample_rate;
    *(s32 *)(bs + 0x14) = sample_rate;
    *(u32 *)(ctx + 0x14c68) = 0xffff;
    *(u32 *)(bs + 0x20) = 4;
    *(u32 *)(ctx + 0x2088) = 1;
    aac_fn_0c658(ctx, bs);
    tmp = *(u32 *)(ctx + 0x572c);
    *(u32 *)(ctx + 0x5bd8) = tmp;
    *(u32 *)(ctx + 0x5bd4) = *(u32 *)(ctx + 0x5734);
    *(u32 *)(ctx + 0x5bcc) = tmp;
    *(u32 *)(ctx + 0x5bd0) = tmp;
    me_memset_fast((void *)(*(u32 *)(ctx + 0x5508) + 0x24), 0, 0x80);
    *(u32 *)(ctx + 0x5f54) = 0x400;
    aac_fn_0f2e4(ctx);
    *(u32 *)(ctx + 0x147c4) = 2;
    *(u8 *)(ctx + 0x5f62) = 2;
    me_dcache_writeback_range((void *)(ctx + 0x40), 0x2000);
    return 0;
}

/* @target 0x883076c4 0x8c aac_reset_stream_state */
s32 aac_reset_stream_state(u32 ctx)
{
    u32 bs = *(u32 *)(ctx + 0x5508);

    if (bs == ctx + 0x5460) {
        me_memset_fast((void *)(ctx + 0x40), 0, 0x2000);
        me_dcache_writeback_range((void *)(ctx + 0x40), 0x2000);
        *(u32 *)(bs + 0x1c) = 0;
        *(u32 *)(bs + 4) = 0;
        *(u32 *)(bs + 0x18) = 0;
        *(u32 *)(ctx + 0x5460) = 0;
        *(u32 *)(ctx + 0x2084) = 0;
        return 0;
    }
    *(u32 *)(ctx + 0x2084) = 0x135;
    return -1;
}

/* @target 0x88307750 0x44 aac_init_window_info */
s32 aac_init_window_info(u32 ctx)
{
    u32 tmp;

    aac_fn_0c658(ctx, *(u32 *)(ctx + 0x5508));
    tmp = *(u32 *)(ctx + 0x572c);
    *(u32 *)(ctx + 0x5bd8) = tmp;
    *(u32 *)(ctx + 0x5bd4) = *(u32 *)(ctx + 0x5734);
    *(u32 *)(ctx + 0x5bcc) = tmp;
    *(u32 *)(ctx + 0x5bd0) = tmp;
    return 0;
}

/* @target 0x88307794 0xc4 aac_vme_calc_scale_shift */
u32 aac_vme_calc_scale_shift(u32 ctx, s32 ch)
{
    s32 msb;
    u32 shift;

    msb = aac_vme_measure_peak(ctx, ch);
    shift = 1;
    if (msb < 0x15) {
        if ((u32)(msb - 0x13) > 1U) {
            shift = (u32)(msb == 0x12);
            *(u32 *)(ctx + 0x20a8) = shift;
            return shift;
        }
        if (msb == 0x14) {
            shift = (*(s32 *)(ctx + 0x20a0) > 0x32) ? 3U : 2U;
        } else if (*(s32 *)(ctx + 0x20a0) > 10) {
            shift = 2;
        }
        if (*(s32 *)(ctx + 0x209c) >= 0x1f) {
            shift++;
        }
    } else {
        shift = (msb < 0x17) ? 2U : 3U;
        if (*(s32 *)(ctx + 0x209c) > 0x1e) {
            shift += 2;
        } else if (*(s32 *)(ctx + 0x209c) >= 6) {
            shift++;
        }
    }
    *(u32 *)(ctx + 0x20a8) = shift;
    return shift;
}

/* @target 0x88307858 0x120 aac_vme_measure_peak */
s32 aac_vme_measure_peak(u32 ctx, s32 ch)
{
    u32 saved;
    s32 msb;

    *(u32 *)(ctx + 0x209c) = 0;
    me_vme_bus_enable();
    if (ch == 0) {
        saved = *(volatile u32 *)0x44001ffc;
        vme_load_microcode(g_aac_vme_ucode_peak0);
        jpeg_csc_helper_209b4();
        vme_cmd_18_sync();
        jpeg_csc_helper_209d0();
        *(s32 *)(ctx + 0x209c) = *(volatile s32 *)0x44005ffc;
        *(s32 *)(ctx + 0x20a0) = *(volatile s32 *)0x44007ffc - *(volatile s32 *)0x44005ffc;
        msb = aac_calc_msb_pos(*(volatile u32 *)0x44001ffc);
        *(volatile u32 *)0x44001ffc = saved;
    } else {
        saved = *(volatile u32 *)0x44003ffc;
        vme_load_microcode(g_aac_vme_ucode_peak1);
        jpeg_csc_helper_209b4();
        vme_cmd_18_sync();
        jpeg_csc_helper_209d0();
        *(s32 *)(ctx + 0x209c) = *(volatile s32 *)0x44005ffc;
        *(s32 *)(ctx + 0x20a0) = *(volatile s32 *)0x44007ffc - *(volatile s32 *)0x44005ffc;
        msb = aac_calc_msb_pos(*(volatile u32 *)0x44003ffc);
        *(volatile u32 *)0x44003ffc = saved;
    }
    me_vme_bus_disable();
    return msb;
}

/* @target 0x88307978 0x1d0 aac_vme_normalize_spectrum */
void aac_vme_normalize_spectrum(u32 ctx, s32 num_ch)
{
    s32 shift;

    me_vme_bus_enable();
    if (num_ch == 2) {
        vme_cmd_02();
        *(volatile u32 *)0x440f8008 = 0x03104000;
        *(volatile u32 *)0x440f800c = 0x03904000;
        *(volatile u32 *)0x440f8074 = 0x00002210;
        *(volatile u32 *)0x440f8078 = 0x00002210;
        *(volatile u32 *)0x440f812c = 0x84000000;
        *(volatile u32 *)0x440f8130 = 0x000103ff;
        *(volatile u32 *)0x440f8144 = 0x800607ff;
        *(volatile u32 *)0x440f8148 = 0x000103ff;
        vme_cmd_18_sync();
        jpeg_csc_helper_209d0();
        shift = (*(volatile s32 *)0x44005ffc < *(volatile s32 *)0x44007ffc)
              ? *(volatile s32 *)0x44005ffc
              : *(volatile s32 *)0x44007ffc;
        *(s32 *)(ctx + 0x2094) = shift;
        if (shift != 0) {
            *(volatile s32 *)0x44021ffc = shift;
            vme_load_microcode(g_aac_vme_ucode_norm2);
            jpeg_csc_helper_209b4();
            vme_cmd_18_sync();
            jpeg_csc_helper_209d0();
        }
    } else {
        vme_cmd_02();
        *(volatile u32 *)0x440f8008 = 0x03104000;
        *(volatile u32 *)0x440f812c = 0x84000000;
        *(volatile u32 *)0x440f8130 = 0x000103ff;
        *(volatile u32 *)0x440f8144 = 0x800607ff;
        *(volatile u32 *)0x440f8148 = 0x000103ff;
        vme_cmd_18_sync();
        jpeg_csc_helper_209d0();
        shift = *(volatile s32 *)0x44005ffc;
        *(s32 *)(ctx + 0x2094) = shift;
        if (shift != 0) {
            *(volatile s32 *)0x44021ffc = shift;
            vme_cmd_02();
            *(volatile u32 *)0x440f8000 = 0x620a8000;
            *(volatile u32 *)0x440f800c = 0x00008000;
            *(volatile u32 *)0x440f8064 = 0x80000804;
            *(volatile u32 *)0x440f8084 = 0x800007ff;
            *(volatile u32 *)0x440f8088 = 0x000103ff;
            *(volatile u32 *)0x440f809c = 0x84030000;
            *(volatile u32 *)0x440f80a0 = 0x000103ff;
            *(volatile u32 *)0x440f80b4 = 0x84090000;
            *(volatile u32 *)0x440f80b8 = 0x000103ff;
            *(volatile u32 *)0x440f812c = 0x84030000;
            *(volatile u32 *)0x440f8130 = 0x000103ff;
            vme_cmd_18_sync();
            jpeg_csc_helper_209d0();
        }
    }
    me_vme_bus_disable();
}

/* @target 0x88307b48 0x28c aac_vme_dma_pcm_out */
void aac_vme_dma_pcm_out(u32 ctx, void *pcm_out)
{
    s32 out_fmt = *(s32 *)(ctx + 0x5458);
    s32 nsamples = *(s32 *)(ctx + 0x5f54);
    s32 ch_idx = *(s32 *)(ctx + 0x20b0);
    s32 interleave = *(s32 *)(ctx + 0x5454);
    u8 *dst = (u8 *)pcm_out;

    me_vme_bus_enable();
    if (out_fmt < 0 || out_fmt > 2) {
        *(u32 *)(ctx + 0x2084) = 0x137;
        me_vme_bus_disable();
        return;
    }
    if (out_fmt < 2) {
        me_dcache_invalidate_range(dst, (u32)(nsamples << 3));
        if (*(s32 *)(ctx + 0x20ac) == 1) {
            if (interleave == 1) {
                vme_dma_2d_c(dst, 0x1000, 1, nsamples, 2, 0, 0, 1);
                jpeg_csc_helper_209b4();
                vme_dma_2d_c(dst + 4, 0x1000, 1, nsamples, 2, 0, 0, 1);
            } else {
                vme_dma_2d_c(dst, 0x1000, 8, nsamples / 8, 16, 0, 0, 1);
                jpeg_csc_helper_209b4();
                vme_dma_2d_c(dst + 0x20, 0x1000, 8, nsamples / 8, 16, 0, 0, 1);
            }
        } else if (interleave == 1) {
            vme_dma_2d_c(dst + ch_idx * 4, 0x1000, 1, nsamples, 2, 0, 0, 1);
        } else {
            vme_dma_2d_c(dst + ch_idx * 0x20, 0x1000, nsamples / 8, 0x80, 16, 0, 0, 1);
        }
    } else {
        me_dcache_invalidate_range(dst, (u32)(nsamples << 2));
        if (*(s32 *)(ctx + 0x20ac) == 1) {
            if (interleave == 1) {
                vme_dma_2d_d(dst, 0x1000, 1, nsamples, 2, 0, 0, 1);
                jpeg_csc_helper_209b4();
                vme_dma_2d_d(dst + 2, 0x1000, 1, nsamples, 2, 0, 0, 1);
            } else {
                vme_dma_2d_d(dst, 0x1000, 8, nsamples / 8, 16, 0, 0, 1);
                jpeg_csc_helper_209b4();
                vme_dma_2d_d(dst + 0x10, 0x1000, 8, nsamples / 8, 16, 0, 0, 1);
            }
        } else if (interleave == 1) {
            vme_dma_2d_d(dst + ch_idx * 2, 0x1000, 1, nsamples, 2, 0, 0, 1);
        } else {
            vme_dma_2d_d(dst + ch_idx * 0x10, 0x1000, nsamples / 8, 0x80, 16, 0, 0, 1);
        }
    }
    jpeg_csc_helper_209b4();
    me_vme_bus_disable();
}

/* @target 0x88307dd4 0x68 aac_bs_byte_align_rewind */
void aac_bs_byte_align_rewind(u32 bs)
{
    s32 rem_bits;

    rem_bits = (s32)(*(u32 *)(bs + 0x18) & ~7U);
    *(s32 *)(bs + 0x18) = rem_bits;
    if (rem_bits == 8) {
        *(s32 *)(bs + 4) -= 1;
    } else if (rem_bits == 16) {
        *(s32 *)(bs + 4) -= 2;
    } else if (rem_bits == 24) {
        *(s32 *)(bs + 4) -= 3;
    }
    *(u32 *)(bs + 0x18) = 0;
    *(u32 *)(bs + 0x1c) = 0;
}

/* @target 0x88307e3c 0x1d4 aac_parse_frame_header */
s32 aac_parse_frame_header(u32 ctx, s32 *consumed, s32 *out_bytes)
{
    u32 bs = *(u32 *)(ctx + 0x5508);
    s32 ret = 0;
    s32 blk;

    aac_fn_0b978(bs);
    if (*(s32 *)(ctx + 0x1462c) == 1 && *(s32 *)(ctx + 0x2088) == 1) {
        if (aac_parse_adif_header(ctx) != 0) {
            aac_fn_070b4(ctx, consumed, out_bytes, 0);
            return -1;
        }
        aac_fn_0b978(bs);
    } else if (*(s32 *)(ctx + 0x14630) == 1) {
        blk = *(s32 *)(ctx + 0x146f0) + 1;
        if (blk > *(s32 *)(ctx + 0x146dc)) {
            blk = 0;
        }
        *(s32 *)(ctx + 0x146f0) = blk;
        if (blk <= 0) {
            ret = aac_parse_adts_header(ctx);
            if (ret != 0) {
                aac_fn_070b4(ctx, consumed, out_bytes, (u32)ret);
                return -1;
            }
            if (*(s32 *)(ctx + 0x146d4) > 0x600) {
                *(u32 *)(ctx + 0x2084) = 0x13d;
                return -1;
            }
            if (*(s32 *)(ctx + 0x146ec) == 1) {
                *(u32 *)(ctx + 0x146ec) = 0;
            }
            if (*(s32 *)(ctx + 0x146d0) != 0) {
                *(u32 *)(ctx + 0x146f4) = 0;
            }
            if (*(s32 *)(ctx + 0x146f4) < 0x48) {
                s32 bit_idx = *(s32 *)(ctx + 0x146f4);
                u8 *cp_buf = (u8 *)(ctx + 0x146f8 + (u32)(bit_idx >> 3));
                *cp_buf = (u8)((*cp_buf << 1) | (*(u8 *)(ctx + 0x146cc) & 1));
                bit_idx++;
                *(s32 *)(ctx + 0x146f4) = bit_idx;
                if (bit_idx == 0x48 && *(s32 *)(ctx + 0x146ec) != 1) {
                    *(u32 *)(ctx + 0x146ec) = 1;
                }
            }
            aac_fn_0b978(bs);
        }
    }

    if (*(s32 *)(ctx + 0x2088) == 1) {
        ret = aac_init_window_info(ctx);
        if (ret != 0) {
            aac_fn_070b4(ctx, consumed, out_bytes, (u32)ret);
            return -1;
        }
    }
    return 0;
}

/* @target 0x88308010 0x340 aac_parse_raw_data_block */
s32 aac_parse_raw_data_block(u32 ctx, s32 *consumed, s32 *out_bytes)
{
    u32 chmap = ctx + 0x14710;
    u32 bs = *(u32 *)(ctx + 0x5508);
    u32 dse_tag;
    s32 dse_cnt;
    s32 num_ch = 0;
    s32 elem_id;
    u32 err = 0;

    aac_reset_channel_map(ctx, (u32 *)chmap);
    if (me_tail_fn_8bdec(bs + 0x24) != 0) {
        err = 0x36;
        goto fail;
    }

    elem_id = (s32)aac_bs_get_bits(bs, 3);
    while (elem_id != 7) {
        *(s32 *)(ctx + 0x20c8) = elem_id;
        switch (elem_id) {
        case 0:
            num_ch++;
            /* fallthrough */
        case 1:
            if (aac_parse_sce_cpe(ctx, elem_id, chmap) < 0) {
                err = 0;
                goto fail;
            }
            break;
        case 2:
            err = 5;
            goto fail;
        case 3:
            err = 0x3a;
            goto fail;
        case 4:
            if (aac_parse_dse(ctx, bs, &dse_tag, &dse_cnt, ctx + 0x524a) < 0) {
                err = 10;
                goto fail;
            }
            break;
        case 5:
            aac_parse_pce(ctx, (s32 *)(ctx + 0x14820), bs);
            if (*(s32 *)(ctx + 0x2084) != 0) {
                err = 0;
                goto fail;
            }
            break;
        case 6:
            aac_parse_fil(ctx, bs, ctx + 0x524a);
            if (*(s32 *)(ctx + 0x2084) != 0) {
                err = 0;
                goto fail;
            }
            break;
        default:
            err = 0x24;
            goto fail;
        }
        if (elem_id == 1) {
            num_ch = 2;
        }
        elem_id = (s32)aac_bs_get_bits(bs, 3);
    }

    if (num_ch >= 3) {
        err = 0x39;
        goto fail;
    }
    *(s32 *)(ctx + 0x20ac) = num_ch;
    if (*(s32 *)(ctx + 0x14630) == 1 && *(s32 *)(ctx + 0x146b0) == 0 &&
        *(s32 *)(ctx + 0x146dc) <= *(s32 *)(ctx + 0x146f0)) {
        u16 crc = aac_crc16_finish(ctx);
        *(u8 *)(ctx + 0x14c6c) = (*(s32 *)(ctx + 0x146e0) == (s32)crc) ? 0 : 1;
    }
    if (aac_flt_10498(ctx) < 0) {
        err = 0x83;
        goto fail;
    }
    return 0;

fail:
    aac_fn_070b4(ctx, consumed, out_bytes, err);
    return -1;
}

/* @target 0x88308350 0x534 me_cmd_aac_decode */
s32 me_cmd_aac_decode(u32 in_buf, s32 *consumed, void *pcm_out, s32 *out_bytes, u32 ctx)
{
    s32 *bs = *(s32 **)(ctx + 0x5508);
    u32 chmap = ctx + 0x14710;
    s32 num_ch;
    s32 init_mode;
    s32 res;
    s32 ch;
    u32 err = 0;

    bs[1] = 0;
    bs[4] = (s32)in_buf;
    *(u8 *)(ctx + 0x5f74) = 0;
    if (*(s32 *)(ctx + 0x2084) != 0) {
        aac_reset_stream_state(ctx);
    }
    me_bus_clk_enable();

    if (aac_parse_frame_header(ctx, consumed, out_bytes) != 0) {
        goto fail;
    }
    if (aac_parse_raw_data_block(ctx, consumed, out_bytes) != 0) {
        goto fail;
    }

    num_ch = *(s32 *)(ctx + 0x20ac);
    init_mode = (bs[0] == 0 && *(s32 *)(ctx + 0x14708) != 0) ? 1 : 0;
    res = aac_validate_channel_config(ctx, (s32 *)chmap, init_mode);
    if (res < 0) {
        goto fail;
    }

    aac_vme_normalize_spectrum(ctx, num_ch);
    aac_fn_0dc2c(ctx);

    /* MS stereo / intensity stereo processing */
    for (ch = 0; ch < num_ch; ch++) {
        u32 slot = chmap + (u32)ch * 0x2c;
        if (*(s32 *)(slot + 0xb8) != 0 && *(s32 *)(slot + 0xc0) != 0 && *(s32 *)(slot + 0xc8) != 0) {
            s32 ch_idx = *(s32 *)(slot + 0xd0);
            s32 pair_idx = *(s32 *)(slot + 0xcc);
            u8 ms_mask = *(u8 *)(ctx + 0x5244 + (u32)ch_idx);
            if (ms_mask != 0) {
                u32 info = *(u32 *)(ctx + 0x5bcc + (u32)(*(u8 *)(ctx + 0x5246 + (u32)ch_idx)) * 4);
                aac_fn_0cec8(info, *(u32 *)(ctx + 0x4470 + (u32)ch_idx * 4),
                             *(u32 *)(ctx + 0x45b0 + (u32)ch_idx * 4),
                             *(u32 *)(ctx + 0x4458 + (u32)pair_idx * 4), ms_mask);
                aac_vme_hw_0ccbc(info, *(u32 *)(ctx + 0x4470 + (u32)ch_idx * 4),
                                 *(u32 *)(ctx + 0x45b0 + (u32)ch_idx * 4));
            }
        }
    }

    /* PNS / IS VME processing */
    for (ch = 0; ch < num_ch; ch++) {
        u32 slot = chmap + (u32)ch * 0x2c;
        if (*(s32 *)(slot + 0xb8) > 0) {
            s32 ch_idx = *(s32 *)(slot + 0xd0);
            u32 info = *(u32 *)(ctx + 0x5bcc + (u32)(*(u8 *)(ctx + 0x5246 + (u32)ch_idx)) * 4);
            if (*(u8 *)(ctx + 0x20c4) != 0) {
                aac_vme_hw_0d880(ctx, info, ch, ch_idx);
            }
            if (*(u8 *)(ctx + 0x20c5) != 0) {
                aac_vme_hw_0c9f8(ctx, chmap, info, ch, ch_idx);
            }
        }
    }

    /* TNS, IMDCT, SBR, and PCM DMA output */
    for (ch = 0; ch < num_ch; ch++) {
        u32 slot = chmap + (u32)ch * 0x2c;
        if (*(s32 *)(slot + 0xb8) > 0) {
            s32 ch_idx = *(s32 *)(slot + 0xd0);
            u32 *info;

            *(s32 *)(ctx + 0x20b0) = ch;
            info = *(u32 **)(ctx + 0x5bcc + (u32)(*(u8 *)(ctx + 0x5246 + (u32)ch_idx)) * 4);
            if (*(u8 *)(ctx + 0x20c6 + (u32)ch) != 0) {
                u8 *tns_hdr = *(u8 **)(ctx + 0x523c + (u32)ch * 4);
                s32 nwin = (s32)tns_hdr[0];
                s32 w;
                s32 spec_off = 0;
                for (w = 0; w < nwin; w++) {
                    *(s32 *)(ctx + 0x20b4) = spec_off;
                    aac_vme_hw_0cfa4(ctx, chmap, *(u8 *)(ctx + 0x5248 + (u32)ch_idx),
                                     info[0x1c + w], info[0], (u32)(tns_hdr + 2 + w * 200));
                    if (*(s32 *)(ctx + 0x5504) == 1) {
                        err = 0x38;
                        goto fail;
                    }
                    spec_off += (s32)info[4 + w];
                }
            }
            if (res != 0) {
                return -1;
            }
            *(u8 *)(ctx + 0x544e + (u32)ch * 2) = *(u8 *)(ctx + 0x544a + (u32)ch_idx * 2);
            *(u8 *)(ctx + 0x544b + (u32)ch * 2) = *(u8 *)(ctx + 0x544a + (u32)ch_idx * 2);
            res = aac_vme_hw_0e058(ctx, ch_idx, ch);
            if (res < 0) {
                goto fail;
            }
            *(u8 *)(ctx + 0x544f + (u32)ch * 2) = *(u8 *)(ctx + 0x544e + (u32)ch * 2);
            if (*(u8 *)(ctx + 0x5f74) != 0) {
                u8 sbr_idx = *(u8 *)(ctx + 0x14614 + (u32)ch);
                *(s32 *)(ctx + 0x1461c) = ch;
                res = aac_fn_10084(ctx, ctx + (u32)sbr_idx * 0x1f0 + 0x8bb4,
                                   ctx + 0x8f94 + (u32)ch * 0x5b40);
                if (res < 0) {
                    goto fail;
                }
            }
            aac_vme_dma_pcm_out(ctx, pcm_out);
        }
    }

    *(u8 *)(ctx + 0x5f63) = 0;
    if (*(s32 *)(ctx + 0x2090) == 0) {
        *out_bytes = 0;
    } else if (*(s32 *)(ctx + 0x5458) == 2) {
        *out_bytes = *(s32 *)(ctx + 0x5f54) << 2;
    } else {
        *out_bytes = *(s32 *)(ctx + 0x5f54) << 3;
    }
    bs[0] += 1;
    *(u32 *)(ctx + 0x2090) |= *(u32 *)(ctx + 0x208c);
    *(u32 *)(ctx + 0x208c) = *(u32 *)(ctx + 0x2088);
    *(u32 *)(ctx + 0x2088) = 0;
    aac_bs_byte_align_rewind((u32)bs);
    *consumed = bs[1];
    me_bus_clk_disable();
    return 0;

fail:
    aac_fn_070b4(ctx, consumed, out_bytes, err);
    me_bus_clk_disable();
    return -1;
}

/* @target 0x88308884 0xa4 aac_bs_get_bits */
u32 aac_bs_get_bits(u32 bs, u32 nbits)
{
    s32 avail;
    s32 pos;
    const u8 *p;

    if (nbits == 0) {
        return 0;
    }
    avail = *(s32 *)(bs + 0x18);
    if (avail < 0x11) {
        pos = *(s32 *)(bs + 4);
        if (pos > 0x600) {
            me_tail_helper_8be28(bs + 0x24, 1);
        }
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

/* @target 0x88308928 0x98 aac_calc_msb_pos */
s32 aac_calc_msb_pos(u32 val)
{
    s32 pos;

    if ((s32)val < (s32)(0U - val)) {
        val = 0U - val;
    }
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

/* @target 0x88308a04 0x240 aac_parse_adif_header */
s32 aac_parse_adif_header(u32 ctx)
{
    u8 *hdr = (u8 *)(ctx + 0x14634);
    u32 bs = *(u32 *)(ctx + 0x5508);
    u32 tmp_pce[276];
    s32 i, n_pce, ret = -1;
    u32 hi, lo;

    for (i = 0; i < 4; i++) {
        hdr[i] = (u8)aac_bs_get_bits_hdr(bs, 8);
    }
    hdr[4] = 0;
    if (me_memcmp(hdr, g_aac_adif_magic, 4) != 0) {
        return -1;
    }

    i = (s32)aac_bs_get_bits_hdr(bs, 1);
    *(s32 *)(ctx + 0x1463c) = i;
    if (i == 1) {
        for (i = 0; i < 9; i++) {
            hdr[0xc + i] = (u8)aac_bs_get_bits_hdr(bs, 8);
        }
        *(u8 *)(ctx + 0x14649) = 0;
    }
    *(u32 *)(ctx + 0x1464c) = aac_bs_get_bits_hdr(bs, 1);
    *(u32 *)(ctx + 0x14650) = aac_bs_get_bits_hdr(bs, 1);
    *(u32 *)(ctx + 0x14654) = aac_bs_get_bits_hdr(bs, 1);
    hi = aac_bs_get_bits_hdr(bs, 8);
    lo = aac_bs_get_bits_hdr(bs, 15);
    *(u32 *)(ctx + 0x14658) = (hi << 15) | lo;
    n_pce = (s32)aac_bs_get_bits_hdr(bs, 4) + 1;
    lo = 0;
    if (*(s32 *)(ctx + 0x14654) == 0) {
        hi = aac_bs_get_bits_hdr(bs, 8);
        lo = (hi << 12) | aac_bs_get_bits_hdr(bs, 12);
    }
    *(u32 *)(ctx + 0x146a0) = lo;

    for (i = 0; i < n_pce; i++) {
        s32 tag = aac_parse_pce(ctx, (s32 *)tmp_pce, bs);
        if (*(s32 *)(ctx + 0x2084) != 0) {
            return -1;
        }
        if (tag == *(s32 *)(ctx + 0x1470c)) {
            u32 *dst = (u32 *)(ctx + 0x14820);
            s32 k;
            for (k = 0; k < 274; k++) {
                dst[k] = tmp_pce[k];
            }
            ret = 0;
        }
    }
    if (ret == -1) {
        *(u32 *)(ctx + 0x2084) = 0x102;
    }
    return ret;
}

/* @target 0x88308c44 0x214 aac_parse_adts_header */
s32 aac_parse_adts_header(u32 ctx)
{
    u32 bs = *(u32 *)(ctx + 0x5508);
    u32 s_byte, s_bit, e_byte, e_bit;

    aac_bs_get_pos(ctx, &s_byte, &s_bit);
    *(u32 *)(ctx + 0x146a4) = aac_bs_get_bits_hdr(bs, 12);
    *(u32 *)(ctx + 0x146a8) = aac_bs_get_bits_hdr(bs, 1);
    *(u32 *)(ctx + 0x146ac) = aac_bs_get_bits_hdr(bs, 2);
    *(u32 *)(ctx + 0x146b0) = aac_bs_get_bits_hdr(bs, 1);
    *(u32 *)(ctx + 0x146b4) = aac_bs_get_bits_hdr(bs, 2);
    *(u32 *)(ctx + 0x146b8) = aac_bs_get_bits_hdr(bs, 4);
    *(u32 *)(ctx + 0x146bc) = aac_bs_get_bits_hdr(bs, 1);
    *(u32 *)(ctx + 0x146c0) = aac_bs_get_bits_hdr(bs, 3);
    *(u32 *)(ctx + 0x146c4) = aac_bs_get_bits_hdr(bs, 1);
    *(u32 *)(ctx + 0x146c8) = aac_bs_get_bits_hdr(bs, 1);
    *(u32 *)(ctx + 0x146cc) = aac_bs_get_bits_hdr(bs, 1);
    *(u32 *)(ctx + 0x146d0) = aac_bs_get_bits_hdr(bs, 1);
    *(u32 *)(ctx + 0x146d4) = aac_bs_get_bits_hdr(bs, 13);
    *(u32 *)(ctx + 0x146d8) = aac_bs_get_bits_hdr(bs, 11);
    *(u32 *)(ctx + 0x146dc) = aac_bs_get_bits_hdr(bs, 2);

    aac_bs_get_pos(ctx, &e_byte, &e_bit);
    *(u32 *)(ctx + 0x14c68) = aac_crc16_update(
        (const u8 *)s_byte, s_bit, (const u8 *)e_byte, e_bit, 0, *(u32 *)(ctx + 0x14c68));

    if (*(s32 *)(ctx + 0x146b0) == 0) {
        *(u32 *)(ctx + 0x146e0) = aac_bs_get_bits_hdr(bs, 16);
    }

    if (*(s32 *)(ctx + 0x146a4) != 0xfff) {
        return 0x3b;
    }
    if (*(s32 *)(ctx + 0x146ac) == 0 && *(s32 *)(ctx + 0x146b4) == 1 &&
        *(s32 *)(ctx + 0x146b8) < 13) {
        s32 sr_idx = *(s32 *)(ctx + 0x146b8);
        *(u32 *)(ctx + 0x147ac) = 1;
        *(s32 *)(ctx + 0x147b0) = sr_idx;
        *(u32 *)(ctx + 0x147b4) = g_aac_sr_table[sr_idx * 5];
        return 0;
    }
    return 1;
}

/* @target 0x88308e58 0xa8 aac_parse_pce_channel_list */
void aac_parse_pce_channel_list(u32 bs, s32 *list, s32 has_is_cpe)
{
    s32 cnt = list[0];
    s32 i;

    for (i = 0; i < cnt; i++) {
        list[i + 1] = has_is_cpe ? (s32)aac_bs_get_bits_hdr(bs, 1) : 0;
        list[i + 0x11] = (s32)aac_bs_get_bits_hdr(bs, 4);
    }
}

/* @target 0x88308f00 0x358 aac_parse_pce */
s32 aac_parse_pce(u32 ctx, s32 *pce, u32 bs)
{
    s32 tag;
    s32 comment_len;
    s32 i;
    u32 s_byte, s_bit, e_byte, e_bit;
    u32 err;

    aac_bs_get_pos(ctx, &s_byte, &s_bit);
    tag = (s32)aac_bs_get_bits_hdr(bs, 4);
    pce[0] = (s32)aac_bs_get_bits_hdr(bs, 2);
    pce[1] = (s32)aac_bs_get_bits_hdr(bs, 4);
    pce[2] = (s32)aac_bs_get_bits_hdr(bs, 4);
    pce[0x23] = (s32)aac_bs_get_bits_hdr(bs, 4);
    pce[0x44] = (s32)aac_bs_get_bits_hdr(bs, 4);
    pce[0x65] = (s32)aac_bs_get_bits_hdr(bs, 2);
    pce[0x86] = (s32)aac_bs_get_bits_hdr(bs, 3);
    pce[0xa7] = (s32)aac_bs_get_bits_hdr(bs, 4);

    if (pce[0] != 1) { err = 0x11f; goto fail; }
    if (pce[0x23] != 0) { err = 299; goto fail; }
    if (pce[0x44] != 0) { err = 300; goto fail; }
    if (pce[0x65] != 0) { err = 0x12d; goto fail; }
    if (pce[0xa7] != 0) { err = 0x105; goto fail; }

    pce[200] = (s32)aac_bs_get_bits_hdr(bs, 1);
    pce[0xc9] = (pce[200] == 1) ? (s32)aac_bs_get_bits_hdr(bs, 4) : 0;
    pce[0xcb] = (s32)aac_bs_get_bits_hdr(bs, 1);
    pce[0xcc] = (pce[0xcb] == 1) ? (s32)aac_bs_get_bits_hdr(bs, 4) : 0;
    pce[0xce] = (s32)aac_bs_get_bits_hdr(bs, 1);
    if (pce[0xce] == 1) {
        pce[0xcf] = (s32)aac_bs_get_bits_hdr(bs, 2);
        pce[0xd0] = (s32)aac_bs_get_bits_hdr(bs, 1);
    } else {
        pce[0xcf] = 0;
        pce[0xd0] = 0;
    }

    aac_parse_pce_channel_list(bs, pce + 2, 1);
    aac_parse_pce_channel_list(bs, pce + 0x23, 1);
    aac_parse_pce_channel_list(bs, pce + 0x44, 1);
    aac_parse_pce_channel_list(bs, pce + 0x65, 0);
    aac_parse_pce_channel_list(bs, pce + 0x86, 0);
    aac_parse_pce_channel_list(bs, pce + 0xa7, 1);
    aac_fn_0b978(bs);

    comment_len = (s32)aac_bs_get_bits_hdr(bs, 8);
    for (i = 0; i < comment_len; i++) {
        ((u8 *)(pce + 0xd1))[i] = (u8)aac_bs_get_bits_hdr(bs, 8);
    }
    ((u8 *)pce)[0x344 + comment_len] = 0;

    aac_bs_get_pos(ctx, &e_byte, &e_bit);
    *(u32 *)(ctx + 0x14c68) = aac_crc16_update(
        (const u8 *)s_byte, s_bit, (const u8 *)e_byte, e_bit, 0, *(u32 *)(ctx + 0x14c68));

    if (*(s32 *)(ctx + 0x1470c) < 0) {
        *(s32 *)(ctx + 0x1470c) = tag;
    }
    if (tag == *(s32 *)(ctx + 0x1470c)) {
        if (pce[0] != 1 || pce[1] > 12) {
            err = 0x142;
            goto fail;
        }
        if (aac_apply_pce_config(ctx, (u32 *)(ctx + 0x14710), (u32 *)pce) < 0) {
            return -1;
        }
        *(u32 *)(ctx + 0x14708) = 0;
    }
    return tag;

fail:
    *(u32 *)(ctx + 0x2084) = err;
    return -1;
}

/* @target 0x88309258 0x238 aac_apply_pce_config */
s32 aac_apply_pce_config(u32 ctx, u32 *chmap, u32 *pce)
{
    s32 i, n;
    u32 sr_idx;

    chmap[0] = 0;
    chmap[1] = 0;
    chmap[2] = 0;
    chmap[3] = 0;
    chmap[4] = 0;
    chmap[5] = 0;
    chmap[6] = 0;
    chmap[0x27] = pce[0];
    sr_idx = pce[1];
    if (chmap[0x28] != sr_idx) {
        chmap[0x28] = sr_idx;
    }
    chmap[0x29] = g_aac_sr_table[sr_idx * 5];

    n = (s32)pce[2];
    for (i = 0; i < n; i++) {
        if (pce[3 + i] != 0) break;
        chmap[1] += 1;
    }

    for (i = 0; i < (s32)pce[2]; i++) {
        if (aac_assign_channel_slot(ctx, pce[3 + i] != 0, (s32)pce[0x13 + i], 'f', 0, (s32 *)chmap) < 0)
            return -1;
    }
    for (i = 0; i < (s32)pce[0x23]; i++) {
        if (aac_assign_channel_slot(ctx, pce[0x24 + i] != 0, (s32)pce[0x34 + i], 's', 0, (s32 *)chmap) < 0)
            return -1;
    }
    for (i = 0; i < (s32)pce[0x44]; i++) {
        if (aac_assign_channel_slot(ctx, pce[0x45 + i] != 0, (s32)pce[0x55 + i], 'b', 0, (s32 *)chmap) < 0)
            return -1;
    }
    for (i = 0; i < (s32)pce[0x65]; i++) {
        if (aac_assign_channel_slot(ctx, (s32)pce[0x66 + i], (s32)pce[0x76 + i], 'l', 0, (s32 *)chmap) < 0)
            return -1;
    }

    aac_validate_channel_config(ctx, (s32 *)(ctx + 0x14710), 1);
    return 0;
}

/* @target 0x88309490 0x234 aac_assign_channel_slot */
s32 aac_assign_channel_slot(u32 ctx, s32 is_cpe, s32 tag, s8 pos_char, s32 common_win, s32 *chmap)
{
    s32 nch = (is_cpe == 1) ? 2 : 1;
    s32 slot = 0;
    s32 *p;
    u32 err;

    if (pos_char == 'f') {
        if (chmap[2] + nch > 2) { err = 0x12a; goto fail; }
        slot = chmap[2];
        chmap[2] += nch;
    } else if (pos_char == 's') {
        if (chmap[3] + nch > 0) { err = 299; goto fail; }
        slot = chmap[3] + 2;
        chmap[3] += nch;
    } else if (pos_char == 'b') {
        if (chmap[4] + nch > 0) { err = 300; goto fail; }
        slot = chmap[4] + 2;
        chmap[4] += nch;
    } else if (pos_char == 'l') {
        if (chmap[5] + nch > 0) { err = 0x12d; goto fail; }
        slot = chmap[5] + 2;
        chmap[5] += nch;
    } else if (pos_char == '\0') {
        slot = aac_find_channel_slot((u32)chmap, is_cpe, tag);
        p = chmap + slot * 0xb;
        if (nch != 1) {
            p[0x3f] = (common_win == 0) ? (slot + 1) : slot;
        }
        p[0x34] = slot;
        return slot;
    } else {
        err = 0x10e;
        goto fail;
    }

    chmap[0] += nch;
    p = chmap + slot * 0xb;
    if (is_cpe != 1) {
        p[0x2e] = 1;
        p[0x2f] = tag;
        p[0x30] = 0;
        p[0x31] = common_win;
        p[0x34] = slot;
        return slot;
    }

    p[0x2e] = 1;
    p[0x2f] = tag;
    p[0x30] = 1;
    p[0x31] = common_win;
    p[0x32] = 1;
    p[0x33] = slot + 1;
    p[0x39] = 1;
    p[0x3a] = tag;
    p[0x3b] = 1;
    p[0x3c] = common_win;
    p[0x3d] = 0;
    p[0x3e] = slot;
    p[0x3f] = (common_win == 0) ? (slot + 1) : slot;
    p[0x34] = slot;
    return slot;

fail:
    *(u32 *)(ctx + 0x2084) = err;
    return -1;
}

/* @target 0x883096c4 0x54 aac_select_channel_pos */
s32 aac_select_channel_pos(u32 ctx, s32 *chmap, s32 elem_id)
{
    if (chmap[0] >= 2) {
        return 0;
    }
    if (elem_id == 1) {
        *(u32 *)(ctx + 0x5c00) = 1;
    } else {
        if (**(s32 **)(ctx + 0x5508) == 0 && *(s32 *)(ctx + 0x5c00) == 0) {
            chmap[1] += 1;
        }
    }
    return 'f';
}

/* @target 0x88309718 0xe8 aac_map_element_channel */
s32 aac_map_element_channel(u32 ctx, s32 elem_id, s32 tag, s32 common_win, s32 *chmap)
{
    s32 pos_char = 0;

    if (*(s32 *)(ctx + 0x14708) != 0) {
        if (elem_id < 0) {
            return 0;
        }
        if (elem_id < 2) {
            pos_char = aac_select_channel_pos(ctx, chmap, elem_id);
            if (pos_char == 0) {
                *(u32 *)(ctx + 0x2084) = 0x10b;
                return -1;
            }
        } else if (elem_id == 3) {
            pos_char = 'l';
        } else {
            return 0;
        }
    }
    return aac_assign_channel_slot(ctx, elem_id, tag, (s8)pos_char, common_win, chmap);
}

/* @target 0x88309800 0x88 aac_reset_channel_map */
void aac_reset_channel_map(u32 ctx, u32 *chmap)
{
    s32 *bs = *(s32 **)(ctx + 0x5508);
    s32 i;

    for (i = 0; i < 2; i++) {
        chmap[0x36 + i * 0xb] = 0;
    }
    if (*(s32 *)(ctx + 0x14708) != 0) {
        chmap[0] = 0;
        chmap[2] = 0;
        chmap[3] = 0;
        chmap[4] = 0;
        chmap[5] = 0;
        chmap[6] = 0;
        if (bs[0] == 0) {
            chmap[1] = 0;
        }
        for (i = 0; i < 2; i++) {
            u32 *p = chmap + i * 0xb;
            p[0x2e] = 0;
            p[0x30] = 0;
            p[0x32] = 0;
            p[0x33] = 0;
            p[0x34] = 0;
            p[0x35] = 0;
            p[0x36] = 0;
        }
    }
}

/* @target 0x88309888 0x108 aac_validate_channel_config */
s32 aac_validate_channel_config(u32 ctx, s32 *chmap, s32 init_mode)
{
    u32 bs = *(u32 *)(ctx + 0x5508);
    s32 i;
    s32 mismatch = 0;

    if (init_mode == 0) {
        for (i = 0; i < 2; i++) {
            u32 off = (u32)i * 0x2c;
            s32 *slot = (s32 *)((u32)chmap + off);
            if (*(s32 *)(ctx + 0x5cbc + off) != slot[0x2e]) {
                mismatch = 1;
            }
            if (*(s32 *)(ctx + 0x5cbc + off) != 0) {
                if (*(s32 *)(ctx + 0x5cc4 + off) != slot[0x30]) mismatch = 1;
                if (*(s32 *)(ctx + 0x5ccc + off) != slot[0x32]) mismatch = 1;
                if (*(s32 *)(ctx + 0x5cd0 + off) != slot[0x33]) mismatch = 1;
            }
        }
        if (mismatch) {
            *(u32 *)(ctx + 0x2084) = 0x106;
            return -1;
        }
        return 0;
    }

    for (i = 0; i < 2; i++) {
        u32 off = (u32)i * 0x2c;
        s32 *slot = (s32 *)((u32)chmap + off);
        *(s32 *)(ctx + 0x5cbc + off) = slot[0x2e];
        *(s32 *)(ctx + 0x5cc4 + off) = slot[0x30];
        *(s32 *)(ctx + 0x5ccc + off) = slot[0x32];
        *(s32 *)(ctx + 0x5cd0 + off) = slot[0x33];
    }
    *(s32 *)(bs + 0xc) = chmap[0] - chmap[5];
    return 0;
}

/* @target 0x88309990 0x5c aac_find_channel_slot */
s32 aac_find_channel_slot(u32 chmap, s32 elem_id, s32 tag)
{
    s32 i;

    if (elem_id != 3) {
        for (i = 0; i < 2; i++) {
            u32 slot = chmap + (u32)i * 0x2c;
            if (*(s32 *)(slot + 0xb8) != 0 &&
                *(u32 *)(slot + 0xc0) == (u32)(elem_id == 1) &&
                *(s32 *)(slot + 0xbc) == tag) {
                return i;
            }
        }
    }
    return -1;
}

/* @target 0x883099ec 0xa4 aac_bs_get_bits_hdr */
u32 aac_bs_get_bits_hdr(u32 bs, u32 nbits)
{
    s32 avail;
    s32 pos;
    const u8 *p;

    if (nbits == 0) {
        return 0;
    }
    avail = *(s32 *)(bs + 0x18);
    if (avail < 0x11) {
        pos = *(s32 *)(bs + 4);
        if (pos > 0x600) {
            me_tail_helper_8be28(bs + 0x24, 1);
        }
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

/* @target 0x88309a90 0x48 aac_bs_get_pos */
void aac_bs_get_pos(u32 ctx, u32 *byte_pos, u32 *bit_pos)
{
    u32 bs = *(u32 *)(ctx + 0x5508);
    u32 avail = *(u32 *)(bs + 0x18);
    u32 bit_off = 8U - (avail & 7U);
    u32 byte_back = (avail >> 3) + 1U;

    if (bit_off == 8U) {
        bit_off = 0;
        byte_back = avail >> 3;
    }
    *bit_pos = bit_off;
    *byte_pos = *(u32 *)(bs + 0x10) + (*(u32 *)(bs + 4) - byte_back);
}

/* @target 0x88309ad8 0x170 aac_crc16_update */
u32 aac_crc16_update(const u8 *start, u32 start_bit, const u8 *end, u32 end_bit, s32 mode, u32 crc)
{
    u32 pad_bits = 0;
    const u8 *cur_end = end;
    u32 cur_end_bit = end_bit;
    const u8 *p;
    u32 b, total_bits, max_bits;

    if (mode != 0) {
        max_bits = (mode == 1) ? 192U : 128U;
        total_bits = (u32)((end - start) * 8) - start_bit + end_bit;
        cur_end = start + (max_bits >> 3);
        cur_end_bit = start_bit;
        if (total_bits < max_bits) {
            pad_bits = max_bits - total_bits;
            cur_end = end;
            cur_end_bit = end_bit;
        }
    }

    p = start + 1;
    while (start_bit < 8U) {
        u32 bit = (*start >> (7U - start_bit)) & 1U;
        u32 top = (crc >> 15) & 1U;
        crc <<= 1;
        if (top != bit) crc ^= 0x8005U;
        start_bit++;
    }
    while (p < cur_end) {
        u8 byte = *p++;
        for (b = 0; b < 8U; b++) {
            u32 bit = (byte >> (7U - b)) & 1U;
            u32 top = (crc >> 15) & 1U;
            crc <<= 1;
            if (top != bit) crc ^= 0x8005U;
        }
    }
    for (b = 0; b < cur_end_bit; b++) {
        u32 bit = (*p >> (7U - b)) & 1U;
        u32 top = (crc >> 15) & 1U;
        crc <<= 1;
        if (top != bit) crc ^= 0x8005U;
    }
    for (b = 0; b < pad_bits; b++) {
        u32 top = (crc >> 15) & 1U;
        crc <<= 1;
        if (top) crc ^= 0x8005U;
    }
    return crc;
}

/* @target 0x88309c48 0x18 aac_crc16_finish */
u16 aac_crc16_finish(u32 ctx)
{
    u16 crc = *(u16 *)(ctx + 0x14c68);
    *(u32 *)(ctx + 0x14c68) = 0xffff;
    return crc;
}

/* @target 0x88309c60 0xf0 aac_sbr_crc10_calc */
u32 aac_sbr_crc10_calc(const u8 *start, u32 start_bit, const u8 *end, u32 end_bit)
{
    const u8 *p = start + 1;
    u32 crc = 0;
    u32 b;

    while (start_bit < 8U) {
        u32 bit = (*start >> (7U - start_bit)) & 1U;
        u32 top = (crc >> 9) & 1U;
        crc <<= 1;
        if (top != bit) crc ^= 0x233U;
        start_bit++;
    }
    while (p < end) {
        u8 byte = *p++;
        for (b = 0; b < 8U; b++) {
            u32 bit = (byte >> (7U - b)) & 1U;
            u32 top = (crc >> 9) & 1U;
            crc <<= 1;
            if (top != bit) crc ^= 0x233U;
        }
    }
    for (b = 0; b < end_bit; b++) {
        u32 bit = (*p >> (7U - b)) & 1U;
        u32 top = (crc >> 9) & 1U;
        crc <<= 1;
        if (top != bit) crc ^= 0x233U;
    }
    return crc & 0x3ffU;
}

/* @target 0x88309d50 0x4b4 aac_parse_sce_cpe */
s32 aac_parse_sce_cpe(u32 ctx, s32 elem_id, u32 chmap)
{
    u8 *win_seq = (u8 *)(ctx + 0x5246);
    u32 bs = *(u32 *)(ctx + 0x5508);
    void *spec_buf = *(void **)(ctx + 0x414c);
    u8 tmp_buf[16];
    u32 ics_info[148];
    u32 s_byte, s_bit, c2_byte = 0, c2_bit = 0, e_byte, e_bit;
    u32 tag;
    s32 common_win;
    s32 slot, first_ch = 0, last_ch = 0;
    s32 ch;

    aac_bs_get_pos(ctx, &s_byte, &s_bit);
    tag = aac_fn_0a378(bs, 4);
    if (elem_id == 1) {
        common_win = (s32)aac_fn_0a378(bs, 1);
    } else if (elem_id == 0) {
        common_win = 0;
    } else {
        return -1;
    }

    slot = aac_map_element_channel(ctx, elem_id, (s32)tag, common_win, (s32 *)chmap);
    if (slot < 0) {
        return -1;
    }

    if (elem_id == 1) {
        u32 slot_ptr = chmap + (u32)slot * 0x2c;
        last_ch = *(s32 *)(slot_ptr + 0xcc);
        first_ch = slot;
        if (common_win == 0) {
            *(u8 *)(ctx + 0x5244 + (u32)(*(s32 *)(slot_ptr + 0xd0))) = 0;
            *(u8 *)(ctx + 0x5244 + (u32)(*(s32 *)(chmap + (u32)last_ch * 0x2c + 0xd0))) = 0;
        } else {
            s32 ch_idx = *(s32 *)(slot_ptr + 0xd0);
            if (slot == 2) {
                win_seq[ch_idx] = 0xff;
            }
            if (aac_fn_0a204(ctx, chmap, ch_idx, ics_info) < 0) {
                return -1;
            }
            win_seq[last_ch] = win_seq[ch_idx];
            *(u8 *)(ctx + 0x5244 + (u32)ch_idx) = aac_fn_0a798(
                bs,
                *(u32 *)(ctx + 0x5bcc + (u32)win_seq[ch_idx] * 4),
                *(u32 *)(ctx + 0x4470 + (u32)ch_idx * 4),
                *(u8 *)(ctx + 0x5248 + (u32)ch_idx),
                *(u32 *)(ctx + 0x45b0 + (u32)ch_idx * 4));
        }
    } else {
        s32 ch_idx = *(s32 *)(chmap + (u32)slot * 0x2c + 0xd0);
        const u32 *src_info = *(const u32 **)(ctx + 0x5bcc + (u32)win_seq[ch_idx] * 4);
        s32 k;
        *(u8 *)(ctx + 0x5244 + (u32)ch_idx) = 0;
        first_ch = slot;
        last_ch = slot;
        for (k = 0; k < 146; k++) {
            ics_info[k] = src_info[k];
        }
    }

    *(u8 *)(ctx + 0x20c4) = 0;
    *(u8 *)(ctx + 0x20c5) = 0;
    if (last_ch >= 2) {
        *(u32 *)(ctx + 0x18984) = 0xc9;
        *(u32 *)(ctx + 0x2084) = 0x138;
        return -1;
    }

    for (ch = first_ch; ch <= last_ch; ch++) {
        s32 ch_idx = *(s32 *)(chmap + (u32)ch * 0x2c + 0xd0);
        me_memset_fast(spec_buf, 0, 0x1000);
        me_memset_fast(*(void **)(ctx + 0x2098), 0, 0x1000);
        if (ch == last_ch && elem_id == 1) {
            aac_bs_get_pos(ctx, &c2_byte, &c2_bit);
        }
        if (slot > 1 && common_win == 0) {
            win_seq[ch_idx] = 0xff;
        }
        if (aac_fn_0ac30(ctx, chmap, ics_info, common_win, ch_idx, ch, tmp_buf) < 0) {
            return -1;
        }
    }

    aac_bs_get_pos(ctx, &e_byte, &e_bit);
    if (slot != 2) {
        u32 crc = aac_crc16_update((const u8 *)s_byte, s_bit, (const u8 *)e_byte, e_bit,
                                   1, *(u32 *)(ctx + 0x14c68));
        *(u32 *)(ctx + 0x14c68) = crc;
        if (elem_id == 1) {
            crc = aac_crc16_update((const u8 *)c2_byte, c2_bit, (const u8 *)e_byte, e_bit, 2, crc);
            *(u32 *)(ctx + 0x14c68) = crc;
        }
    }
    *(u8 *)(ctx + 0x5f73) = (u8)slot;

    if (aac_fn_0a41c(bs, 3) == 6U) {
        aac_fn_0a378(*(u32 *)(ctx + 0x5508), 3);
        *(u8 *)(ctx + 0x8d98 + (u32)(*(u8 *)(ctx + 0x5f74)) * 0x1f0) = (u8)elem_id;
        aac_parse_fil(ctx, bs, ctx + 0x524a);
        if (*(s32 *)(ctx + 0x2084) != 0) {
            return -1;
        }
    }
    return 0;
}
