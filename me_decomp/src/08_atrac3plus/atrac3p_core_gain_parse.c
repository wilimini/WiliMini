/*
 * ATRAC3plus ME command handlers (calc_bitrate, init_2, open, set_param),
 * frame decoder, multi-channel downmixer on VME, code-table & gain-control
 * bitstream parsers.
 * Covers 0x88338ddc .. 0x8833cad0 (30 functions).
 */
#include "me_types.h"

extern void me_bus_clk_enable(void);
extern void me_bus_clk_disable(void);
extern void me_vme_bus_enable(void);
extern void me_vme_bus_disable(void);
extern void vme_load_microcode(const void *ucode);
extern void jpeg_csc_helper_209b4(void);
extern void jpeg_csc_helper_209d0(void);
extern void vme_cmd_18_sync(void);
extern void vme_cmd_03_start(void);
extern void vme_cmd_08(void);
extern void vme_dma_2d_c(void *addr, s32 vme_off, s32 w, s32 h, s32 stride_a, s32 stride_b, s32 mode, s32 flags);
extern void me_dcache_writeback_range(void *addr, s32 size);
extern void me_dcache_invalidate_range(void *addr, s32 size);

extern s32  atrac3_fn_38734(s32 lo, s32 hi, s32 shift);
extern s32  atrac3_fn_388b8(s32 val, s32 shift);

/* Existing helpers in atrac3p_api.c */
extern s32  atrac3p_helper_38d10(s32 sample_rate);
extern s32  atrac3p_helper_38d28(s32 ch_config);
extern s32  atrac3p_helper_38d34(s32 frame_bytes);
extern s32  atrac3p_helper_38d40(s32 ch_config, s32 out_ch);
extern s32  atrac3p_fn_38d6c(s32 *ctx);
extern void atrac3p_fn_38dbc(s32 val, s32 *ctx);
extern void me_cmd_atrac3plus_reset(s32 val, s32 *ctx);
extern void atrac3p_helper_39d74(u32 *ctx);
extern void atrac3p_fn_39d80(s32 unit_idx, u32 *ctx);
extern void atrac3p_fn_39fe0(void *pcm, s32 vme_off, s32 sample_bytes, s32 num_ch, s32 ch_idx, s32 stride, s32 nsamples);
extern void atrac3p_fn_3a04c(void *pcm, s32 vme_off, s32 sample_bytes, s32 out_ch_idx, s32 stride, s32 nsamples);
extern s32  atrac3p_helper_3ad54(const u8 *buf, u32 *bit_pos, u32 *out_pos);

/* Functions in sibling 08_atrac3plus files */
extern void atrac3p_get_bits(s32 nbits, const u8 *buf, u32 *bit_pos, u32 *out);
extern s32  atrac3p_vlc_read_sym(const u32 *vlc_tbl, const u8 *buf, u32 *bit_pos);
extern void atrac3p_vme_reset_and_load_tables(void);
extern void atrac3p_vme_load_tables(void);
extern void atrac3p_init_channel_unit(u32 *cu_pair, s32 num_ch, u32 work_addr);
extern s32  atrac3p_decode_and_synth_unit(void *pcm_out, s32 out_ch, s32 sample_bytes,
                                          s32 block_samples, u32 **cu_pair);
extern void atrac3p_build_qu_mask(u8 *ch_ctx, s32 *mask_out);
extern s32  atrac3p_parse_cu_header(u8 **chs, const u8 *buf, u32 *bit_pos);
extern s32  atrac3p_decode_wordlens(u8 **chs, const u8 *buf, u32 *bit_pos, s32 num_ch);
extern s32  atrac3p_decode_scalefactors(u8 **chs, const u8 *buf, u32 *bit_pos, s32 num_ch);
extern s32  atrac3p_decode_spectrum(u8 **chs, void *bitbuf, u32 *bit_pos, s32 num_ch);
extern s32  atrac3p_parse_window_shapes(u8 **chs, const u8 *buf, u32 *bit_pos, s32 num_ch);
extern s32  atrac3p_parse_gha_unit(u8 **chs, const u8 *buf, u32 *bit_pos, s32 num_ch);
extern s32  atrac3p_parse_noise_info(u8 **chs, const u8 *buf, u32 *bit_pos);

#define VME_REG32(addr) (*(volatile u32 *)(addr))

/* Forward declarations */
s32  atrac3p_downmix_vme(void *pcm_buf, s32 nsamples, s32 *ctx);
s32  atrac3p_parse_channel_unit(u8 **chs, void *buf, u32 *bit_pos, u32 *end_pos);
s32  atrac3p_parse_code_tables(u8 **chs, const u8 *buf, u32 *bit_pos, s32 num_ch);
s32  atrac3p_parse_code_table_dispatch(u8 *ch_ctx, const u8 *buf, u32 *bit_pos);
s32  atrac3p_parse_ct_limit(u8 *ch_ctx, const u8 *buf, u32 *bit_pos, s32 *out_limit);
s32  atrac3p_skip_extension(const u8 *buf, u32 *bit_pos, u32 *out_id);
s32  atrac3p_parse_gain_control(u8 **chs, const u8 *buf, u32 *bit_pos, s32 num_ch);
s32  atrac3p_parse_gain_counts(u8 *ch_ctx, const u8 *buf, u32 *bit_pos);
s32  atrac3p_parse_gain_levels(u8 *ch_ctx, const u8 *buf, u32 *bit_pos);
s32  atrac3p_parse_gain_locs(u8 *ch_ctx, const u8 *buf, u32 *bit_pos);

/* @target 0x88338ddc 0x114 atrac3p_set_stream_config */
s32 atrac3p_set_stream_config(s32 sample_rate, s32 ch_config, s32 frame_bytes, u8 *ctx)
{
    const u8 *ch_counts   = (const u8 *)0x8839da4c;
    const u8 *unit_counts = (const u8 *)0x8839da7c;
    u32 err;

    if (atrac3p_helper_38d10(sample_rate) == 0) {
        err = 0x201;
    } else if (atrac3p_helper_38d28(ch_config) == 0) {
        err = 0x202;
    } else if (atrac3p_helper_38d34(frame_bytes) == 0) {
        err = 0x203;
    } else {
        u32 nunits, i;
        *(s32 *)(ctx + 0x64) = sample_rate;
        *(s32 *)(ctx + 0x68) = ch_config;
        *(u32 *)(ctx + 0x6c) = ch_counts[ch_config];
        nunits = unit_counts[ch_config];
        *(u32 *)(ctx + 0x70) = nunits;
        *(s32 *)(ctx + 0x74) = frame_bytes;
        for (i = 0; i < nunits; i++)
            *(u32 *)(ctx + 0x50 + i * 4) = 1;
        return 0;
    }
    *(u32 *)(ctx + 0x78) = err;
    return (s32)0x80004005U;
}

/* @target 0x88338ef0 0x78 atrac3p_update_stream_config */
s32 atrac3p_update_stream_config(s32 sample_rate, s32 ch_config, s32 frame_bytes, u8 *ctx)
{
    s32 ret = 0;
    if (*(s32 *)(ctx + 0x64) != sample_rate) {
        *(u32 *)(ctx + 0x78) = 0x212;
        ret = (s32)0x80004005U;
        sample_rate = *(s32 *)(ctx + 0x64);
        ch_config   = *(s32 *)(ctx + 0x68);
    } else if (*(s32 *)(ctx + 0x68) != ch_config) {
        *(u32 *)(ctx + 0x78) = 0x213;
        ret = (s32)0x80004005U;
        sample_rate = *(s32 *)(ctx + 0x64);
        ch_config   = *(s32 *)(ctx + 0x68);
    }
    if (atrac3p_set_stream_config(sample_rate, ch_config, frame_bytes, ctx) < 0)
        ret = (s32)0x80004005U;
    return ret;
}

/* @target 0x88338f78 0xd8 me_cmd_atrac3plus_calc_bitrate */
s32 me_cmd_atrac3plus_calc_bitrate(s32 *out_kbps, u8 *ctx)
{
    s32 fbytes = *(s32 *)(ctx + 0x74);
    s32 srate  = *(s32 *)(ctx + 0x64);
    u32 err;

    if (atrac3p_helper_38d34(fbytes) == 0) {
        err = 0x203;
    } else if (atrac3p_helper_38d10(srate) == 0) {
        err = 0x201;
    } else {
        if ((srate == 48000 && fbytes == 0xb0) || (srate == 44100 && fbytes == 0xc0))
            *out_kbps = 32;
        else
            *out_kbps = (fbytes * srate) / 0x3e800;
        return 0;
    }
    *out_kbps = 0;
    *(u32 *)(ctx + 0x78) = err;
    return (s32)0x80004005U;
}

/* @target 0x883391e8 0xd4 me_cmd_atrac3plus_init_2 */
s32 me_cmd_atrac3plus_init_2(u32 ch_config, s32 *out_size, u32 *out_err)
{
    const u8 *ch_counts = (const u8 *)0x8839da4c;
    s32 ret = 0;
    u8 nch;

    *out_err = 0;
    *out_size = 0;
    if (ch_config > 7U) {
        *out_err = 0x213;
        ret = (s32)0x80004005U;
    }
    nch = ch_counts[ch_config & 7U];
    *out_size = 0xc0;
    switch (ch_config) {
    case 6:
    case 7:
        *out_size += 0xa00;
        /* fallthrough */
    case 5:
        *out_size += 0xa00;
        /* fallthrough */
    case 4:
        *out_size += 0xa00;
        /* fallthrough */
    case 3:
        *out_size += 0xa00;
        /* fallthrough */
    case 1:
    case 2:
        *out_size += 0xa00 + (s32)nch * 0x3880;
        break;
    default:
        *out_size = 0;
        *out_err = 0x20f;
        ret = (s32)0x80004005U;
        break;
    }
    return ret;
}

/* @target 0x883392bc 0x178 atrac3p_init_unit_slot */
s32 atrac3p_init_unit_slot(u32 unit_idx, u8 *ctx)
{
    const u8 *unit_ch_tbl = (const u8 *)0x8839da54;
    s32 ch_cfg = *(s32 *)(ctx + 0x68);
    u32 ch_off = 0;
    u32 i;

    if (atrac3p_fn_38d6c((s32 *)ctx) == 0) {
        *(u32 *)(ctx + 0x78) = 0x205;
        return (s32)0x80004005U;
    }
    if (unit_idx > 4U)
        return (s32)0x80004005U;

    for (i = 0; i < unit_idx; i++)
        ch_off += unit_ch_tbl[ch_cfg * 5 + i];

    atrac3p_init_channel_unit((u32 *)(ctx + unit_idx * 0x10),
                              (s32)unit_ch_tbl[ch_cfg * 5 + unit_idx],
                              (u32)ctx + 0xc0U + unit_idx * 0xa00U + ch_off * 0x3880U);
    *(u32 *)(ctx + 0x50 + unit_idx * 4) = 1;
    return 0;
}

/* @target 0x88339434 0x584 me_cmd_atrac3plus_open */
s32 me_cmd_atrac3plus_open(s32 sample_rate, s32 ch_config, s32 frame_bytes, s32 out_ch, s32 *ctx)
{
    u32 work_size = 0;
    u32 err = 0;
    s32 ret = (s32)0x80004005U;
    s32 i;

    me_bus_clk_enable();
    atrac3p_vme_reset_and_load_tables();
    if (me_cmd_atrac3plus_init_2((u32)ch_config, (s32 *)&work_size, &err) < 0) {
        ctx[0x1e] = (s32)err;
        me_bus_clk_disable();
        return (s32)0x80004005U;
    }

    me_dcache_writeback_range(ctx, (s32)work_size);
    vme_dma_2d_c(ctx, 0x9c00, (s32)work_size / 4, 1, 0, 0, 0, 0xffff);
    jpeg_csc_helper_209b4();
    me_dcache_invalidate_range(ctx, (s32)work_size);

    if (atrac3p_set_stream_config(sample_rate, ch_config, frame_bytes, (u8 *)ctx) < 0 &&
        ctx[0x1e] > 0xff) {
        me_bus_clk_disable();
        return (s32)0x80004005U;
    }

    me_cmd_atrac3plus_reset(1, ctx);
    atrac3p_fn_38dbc(1, ctx);
    ctx[0x1f] = 1;
    if (atrac3p_helper_38d40(ch_config, out_ch) == 0) {
        ctx[0x1e] = 0x8000;
        me_bus_clk_disable();
        return (s32)0x80004005U;
    }
    ctx[0x20] = out_ch;

    switch (ch_config) {
    case 1:
        ret = atrac3p_init_unit_slot(0, (u8 *)ctx);
        *(s32 *)(*(s32 *)ctx[0] + 0x204) = 0;
        break;
    case 2:
        ctx[3] = 0;
        ret = atrac3p_init_unit_slot(0, (u8 *)ctx);
        *(s32 *)(((s32 *)ctx[0])[0] + 0x204) = 0;
        *(s32 *)(((s32 *)ctx[0])[1] + 0x204) = 1;
        break;
    case 3:
        for (i = 0; i < 2; i++) ctx[3 + i * 4] = 0;
        if (atrac3p_init_unit_slot(0, (u8 *)ctx) == 0 &&
            atrac3p_init_unit_slot(1, (u8 *)ctx) == 0) {
            *(s32 *)(((s32 *)ctx[0])[0] + 0x204) = 0;
            *(s32 *)(((s32 *)ctx[0])[1] + 0x204) = 1;
            *(s32 *)(((s32 *)ctx[4])[0] + 0x204) = 2;
            ret = 0;
        }
        break;
    case 4:
        for (i = 0; i < 3; i++) ctx[3 + i * 4] = 0;
        if (atrac3p_init_unit_slot(0, (u8 *)ctx) == 0 &&
            atrac3p_init_unit_slot(1, (u8 *)ctx) == 0 &&
            atrac3p_init_unit_slot(2, (u8 *)ctx) == 0) {
            *(s32 *)(((s32 *)ctx[0])[0] + 0x204) = 0;
            *(s32 *)(((s32 *)ctx[0])[1] + 0x204) = 1;
            *(s32 *)(((s32 *)ctx[4])[0] + 0x204) = 2;
            *(s32 *)(((s32 *)ctx[8])[0] + 0x204) = 3;
            ret = 0;
        }
        break;
    case 5:
        for (i = 0; i < 3; i++) ctx[3 + i * 4] = 0;
        ctx[0xf] = 1;
        if (atrac3p_init_unit_slot(0, (u8 *)ctx) == 0 &&
            atrac3p_init_unit_slot(1, (u8 *)ctx) == 0 &&
            atrac3p_init_unit_slot(2, (u8 *)ctx) == 0 &&
            atrac3p_init_unit_slot(3, (u8 *)ctx) == 0) {
            *(s32 *)(((s32 *)ctx[0])[0]   + 0x204) = 0;
            *(s32 *)(((s32 *)ctx[0])[1]   + 0x204) = 1;
            *(s32 *)(((s32 *)ctx[4])[0]   + 0x204) = 2;
            *(s32 *)(((s32 *)ctx[8])[0]   + 0x204) = 4;
            *(s32 *)(((s32 *)ctx[8])[1]   + 0x204) = 5;
            *(s32 *)(((s32 *)ctx[0xc])[0] + 0x204) = 3;
            ret = 0;
        }
        break;
    case 6:
        for (i = 0; i < 4; i++) ctx[3 + i * 4] = 0;
        ctx[0x13] = 1;
        if (atrac3p_init_unit_slot(0, (u8 *)ctx) == 0 &&
            atrac3p_init_unit_slot(1, (u8 *)ctx) == 0 &&
            atrac3p_init_unit_slot(2, (u8 *)ctx) == 0 &&
            atrac3p_init_unit_slot(3, (u8 *)ctx) == 0 &&
            atrac3p_init_unit_slot(4, (u8 *)ctx) == 0) {
            *(s32 *)(((s32 *)ctx[0])[0]    + 0x204) = 0;
            *(s32 *)(((s32 *)ctx[0])[1]    + 0x204) = 1;
            *(s32 *)(((s32 *)ctx[4])[0]    + 0x204) = 2;
            *(s32 *)(((s32 *)ctx[8])[0]    + 0x204) = 4;
            *(s32 *)(((s32 *)ctx[8])[1]    + 0x204) = 5;
            *(s32 *)(((s32 *)ctx[0xc])[0]  + 0x204) = 6;
            *(s32 *)(((s32 *)ctx[0x10])[0] + 0x204) = 3;
            ret = 0;
        }
        break;
    case 7:
        for (i = 0; i < 4; i++) ctx[3 + i * 4] = 0;
        ctx[0x13] = 1;
        if (atrac3p_init_unit_slot(0, (u8 *)ctx) == 0 &&
            atrac3p_init_unit_slot(1, (u8 *)ctx) == 0 &&
            atrac3p_init_unit_slot(2, (u8 *)ctx) == 0 &&
            atrac3p_init_unit_slot(3, (u8 *)ctx) == 0 &&
            atrac3p_init_unit_slot(4, (u8 *)ctx) == 0) {
            *(s32 *)(((s32 *)ctx[0])[0]    + 0x204) = 0;
            *(s32 *)(((s32 *)ctx[0])[1]    + 0x204) = 1;
            *(s32 *)(((s32 *)ctx[4])[0]    + 0x204) = 2;
            *(s32 *)(((s32 *)ctx[8])[0]    + 0x204) = 4;
            *(s32 *)(((s32 *)ctx[8])[1]    + 0x204) = 5;
            *(s32 *)(((s32 *)ctx[0xc])[0]  + 0x204) = 6;
            *(s32 *)(((s32 *)ctx[0xc])[1]  + 0x204) = 7;
            *(s32 *)(((s32 *)ctx[0x10])[0] + 0x204) = 3;
            ret = 0;
        }
        break;
    default:
        atrac3p_init_unit_slot(0, (u8 *)ctx);
        ctx[0x1e] = 0x20f;
        break;
    }

    me_bus_clk_disable();
    return ret;
}

/* @target 0x883399b8 0x33c atrac3p_decode_frame */
s32 atrac3p_decode_frame(void *in_buf, void *out_pcm, u32 *out_consumed,
                         u32 *out_samples, s32 downmix, u32 *ctx)
{
    u32 bit_pos = 0, first_bit = 0, ext_id = 0, end_pos = 0;
    s32 i, unit_idx = 0;
    u32 err = 0x208;

    me_bus_clk_enable();
    atrac3p_helper_39d74(ctx);
    for (i = 0; i < (s32)ctx[0x1c]; i++)
        atrac3p_fn_39d80(i, ctx);

    *out_consumed = 0;
    *out_samples  = 0;
    if ((s32)ctx[0x1a] < 3)
        downmix = 0;

    atrac3p_get_bits(1, (const u8 *)in_buf, &bit_pos, &first_bit);
    if (first_bit != 0) {
        err = 0x208;
        goto fail;
    }

    if (ctx[0x21] != 0)
        atrac3p_vme_load_tables();

    do {
        s32 elem_type = atrac3p_helper_3ad54((const u8 *)in_buf, &bit_pos, &end_pos);
        if (elem_type == 3) {
            if (unit_idx != (s32)ctx[0x1c]) {
                err = 0x20d;
                goto fail;
            }
            *out_consumed = ctx[0x1d];
            if (downmix != 0)
                atrac3p_downmix_vme(out_pcm, 0x800, (s32 *)ctx);
            if (ctx[0x1f] == 0) {
                *out_samples = 0x800;
            } else {
                *out_samples = 0;
                ctx[0x1f]--;
            }
            for (i = 0; i < (s32)ctx[0x1c]; i++) {
                u8 **chs = (u8 **)ctx[i * 4];
                if (*(u32 *)(*(u8 **)(chs[0] + 0x224) + 8) - 1U < 0xffU) {
                    me_bus_clk_disable();
                    return 1;
                }
            }
            me_bus_clk_disable();
            return 0;
        }
        if ((s32)bit_pos > 0x8000) {
            err = 0x209;
            goto fail;
        }
        if (elem_type == 2) {
            if (atrac3p_skip_extension((const u8 *)in_buf, &bit_pos, &ext_id) == 0) {
                ctx[0x1e] = 0x215;
                return (s32)0x80004005U;
            }
        } else {
            u8 **chs;
            u8 *cu;
            u32 blk_len;

            if (unit_idx >= (s32)ctx[0x1c]) {
                err = 0x20c;
                goto fail;
            }
            chs = (u8 **)ctx[unit_idx * 4];
            cu  = *(u8 **)(chs[0] + 0x208);
            *(s32 *)(cu + 0xa4) = unit_idx;

            if (elem_type == 0) {
                if (*(s32 *)(cu + 0xa8) == 2) { err = 0x20a; goto fail; }
                *(s32 *)(cu + 0xa8) = 1;
                *(s32 *)(cu + 0xa0) = 0;
            } else if (elem_type == 1) {
                if (*(s32 *)(cu + 0xa8) == 1) { err = 0x20a; goto fail; }
                *(s32 *)(cu + 0xa0) = 1;
                *(s32 *)(cu + 0xa8) = 2;
            } else {
                err = 0x20a;
                goto fail;
            }

            if (atrac3p_parse_channel_unit(chs, in_buf, &bit_pos, &end_pos) == 0) {
                err = 0x20b;
                goto fail;
            }
            if ((s32)bit_pos > (s32)ctx[0x1d] * 8 - 2) {
                err = 0x214;
                goto fail;
            }
            if (unit_idx > (s32)ctx[0x1c]) {
                err = 0x20d;
                goto fail;
            }
            blk_len = (downmix == 0) ? ctx[0x22] : 0x400U;
            atrac3p_decode_and_synth_unit(out_pcm, (s32)ctx[0x20], 2, (s32)blk_len,
                                          (u32 **)(ctx + unit_idx * 4));
            unit_idx++;
        }
    } while ((s32)bit_pos <= (s32)ctx[0x1d] * 8 - 2);
    err = 0x214;

fail:
    ctx[0x1e] = err;
    me_bus_clk_disable();
    return (s32)0x80004005U;
}

/* @target 0x88339ddc 0x14c me_cmd_atrac3plus_set_param */
s32 me_cmd_atrac3plus_set_param(const u8 *param, u8 *ctx)
{
    const u8 *unit_counts = (const u8 *)0x8839da7c;
    s32 ch_cfg = *(s32 *)(ctx + 0x68);
    u8 nunits = unit_counts[ch_cfg];

    if (ch_cfg > 2) {
        if (nunits < 2 || nunits > 5) {
            *(u32 *)(ctx + 0x78) = 0x20f;
            return (s32)0x80004005U;
        }
        *(u32 *)(ctx + 0x8c) = (u32)(param[0] >> 5);
        *(u32 *)(ctx + 0x90) = (u32)((param[0] & 0x1fU) >> 2);
        if (nunits >= 3)
            *(u32 *)(ctx + 0x94) = (u32)(((param[0] & 3U) << 1) | (param[1] >> 7));
        if (nunits >= 4)
            *(u32 *)(ctx + 0x98) = (u32)((param[1] & 0x7fU) >> 4);
        if (nunits == 5)
            *(u32 *)(ctx + 0x9c) = (u32)((param[1] & 0x0fU) >> 1);
    }
    return 0;
}

/* @target 0x88339f7c 0x64 atrac3p_vme_downmix_cfg */
void atrac3p_vme_downmix_cfg(s32 src_off, s32 dst_off, s32 stride, s32 len_q, s32 nch)
{
    u32 cnt = (u32)(0x00017fff + len_q);
    u32 n_m1 = (u32)(nch + 0xffff);
    VME_REG32(0x440f808c) = cnt;
    VME_REG32(0x440f8088) = n_m1;
    VME_REG32(0x440f80a0) = (u32)(stride * 0x10000 + stride * (nch - 1));
    VME_REG32(0x440f80a4) = cnt;
    VME_REG32(0x440f80ac) = (u32)(src_off + 0x04020000);
    VME_REG32(0x440f80b8) = n_m1;
    VME_REG32(0x440f80bc) = cnt;
    VME_REG32(0x440f80c4) = (u32)(dst_off + 0x20000);
}

/* @target 0x8833a0d8 0xc04 atrac3p_downmix_vme */
s32 atrac3p_downmix_vme(void *pcm_buf, s32 nsamples, s32 *ctx)
{
    const u8  *unit_counts = (const u8  *)0x8839da7c;
    const u16 *mix_weights = (const u16 *)0x883a0b18;
    u32 w[5];
    u32 sum = 0;
    u32 nunits = unit_counts[ctx[0x1a]];
    u32 i;
    s32 half, qlen, pass, in_off, out_off;

    me_bus_clk_enable();
    for (i = 0; i < nunits; i++) {
        w[i] = mix_weights[ctx[0x23 + i]];
        sum += w[i];
    }

    me_dcache_writeback_range(pcm_buf, ctx[0x20] << 12);
    if (sum == 0) {
        vme_dma_2d_c(pcm_buf, 0x9c00, (nsamples / 2) << 1, 1, 0, 0, 0, 0xffff);
        jpeg_csc_helper_209b4();
        me_dcache_invalidate_range(pcm_buf, (nsamples / 2) << 3);
        me_dcache_invalidate_range(pcm_buf, 0x2000);
        me_bus_clk_disable();
        return 0;
    }

    for (i = 0; i < nunits; i++) {
        s64 prod = (s64)(s32)w[i] * (s64)(s32)(0x80000000U / sum);
        s32 s = atrac3_fn_38734((s32)prod, (s32)((u64)prod >> 32), 8);
        w[i] = (u32)atrac3_fn_388b8(s, 0x18);
    }

    me_vme_bus_enable();
    vme_load_microcode((const void *)0x8839d8a8);
    jpeg_csc_helper_209b4();
    vme_cmd_08();
    vme_cmd_03_start();

    switch (ctx[0x1a]) {
    case 3:
        atrac3p_fn_39fe0(pcm_buf, 0x000, 2, 3, *(s32 *)(((s32 *)ctx[0])[0] + 0x204), 0x400, nsamples);
        atrac3p_fn_39fe0(pcm_buf, 0x200, 2, 3, *(s32 *)(((s32 *)ctx[0])[1] + 0x204), 0x400, nsamples);
        atrac3p_fn_39fe0(pcm_buf, 0x400, 2, 3, *(s32 *)(((s32 *)ctx[4])[0] + 0x204), 0x400, nsamples);
        VME_REG32(0x44020000) = w[0];
        VME_REG32(0x44020004) = w[1];
        qlen = nsamples / 4;
        atrac3p_vme_downmix_cfg(0x000, 0x000, 0x400, qlen, 2);
        vme_cmd_18_sync();
        atrac3p_vme_downmix_cfg(0x200, 0x200, 0x200, qlen, 2);
        jpeg_csc_helper_209d0();
        vme_cmd_18_sync();
        jpeg_csc_helper_209d0();
        atrac3p_fn_3a04c(pcm_buf, 0x000, 2, 0, ctx[0x22], nsamples);
        atrac3p_fn_3a04c(pcm_buf, 0x200, 2, 1, ctx[0x22], nsamples);
        break;
    case 4:
        atrac3p_fn_39fe0(pcm_buf, 0x200, 2, 4, *(s32 *)(((s32 *)ctx[0])[0] + 0x204), 0x400, nsamples);
        atrac3p_fn_39fe0(pcm_buf, 0x400, 2, 4, *(s32 *)(((s32 *)ctx[4])[0] + 0x204), 0x400, nsamples);
        atrac3p_fn_39fe0(pcm_buf, 0x600, 2, 4, *(s32 *)(((s32 *)ctx[8])[0] + 0x204), 0x400, nsamples);
        VME_REG32(0x44020000) = w[0];
        VME_REG32(0x44020004) = w[1];
        VME_REG32(0x44020008) = w[2];
        qlen = nsamples / 4;
        atrac3p_vme_downmix_cfg(0x200, 0x000, 0x200, qlen, 3);
        vme_cmd_18_sync();
        atrac3p_vme_downmix_cfg(0x200, 0x200, 0x200, qlen, 3);
        jpeg_csc_helper_209d0();
        atrac3p_fn_39fe0(pcm_buf, 0x200, 2, 4, *(s32 *)(((s32 *)ctx[0])[1] + 0x204), 0x400, nsamples);
        vme_cmd_18_sync();
        jpeg_csc_helper_209d0();
        atrac3p_fn_3a04c(pcm_buf, 0x000, 2, 0, ctx[0x22], nsamples);
        atrac3p_fn_3a04c(pcm_buf, 0x200, 2, 1, ctx[0x22], nsamples);
        break;
    case 5:
        half = nsamples / 2;
        qlen = nsamples / 8;
        in_off = 0; out_off = 0;
        for (pass = 0; pass < 2; pass++) {
            u8 *src = (u8 *)pcm_buf + in_off * 2;
            u32 byte_out = (ctx[0x22] == 0x800) ? ((u32)out_off & ~1U) : (u32)(out_off * 2);
            atrac3p_fn_39fe0(src, 0x000, 2, 6, *(s32 *)(((s32 *)ctx[0])[0]   + 0x204), 0x400, half);
            atrac3p_fn_39fe0(src, 0x400, 2, 6, *(s32 *)(((s32 *)ctx[0])[1]   + 0x204), 0x400, half);
            atrac3p_fn_39fe0(src, 0x200, 2, 6, *(s32 *)(((s32 *)ctx[4])[0]   + 0x204), 0x400, half);
            atrac3p_fn_39fe0(src, 0x300, 2, 6, *(s32 *)(((s32 *)ctx[0xc])[0] + 0x204), 0x400, half);
            atrac3p_fn_39fe0(src, 0x100, 2, 6, *(s32 *)(((s32 *)ctx[8])[0]   + 0x204), 0x400, half);
            atrac3p_fn_39fe0(src, 0x500, 2, 6, *(s32 *)(((s32 *)ctx[8])[1]   + 0x204), 0x400, half);
            VME_REG32(0x44020000) = w[0];
            VME_REG32(0x44020004) = w[2];
            VME_REG32(0x44020008) = w[1];
            VME_REG32(0x4402000c) = w[3];
            atrac3p_vme_downmix_cfg(0x000, 0x000, 0x100, qlen, 4);
            vme_cmd_18_sync();
            atrac3p_vme_downmix_cfg(0x200, 0x400, 0x100, qlen, 4);
            jpeg_csc_helper_209d0();
            VME_REG32(0x44020000) = w[1];
            VME_REG32(0x44020004) = w[3];
            VME_REG32(0x44020008) = w[0];
            VME_REG32(0x4402000c) = w[2];
            vme_cmd_18_sync();
            jpeg_csc_helper_209d0();
            atrac3p_fn_3a04c((u8 *)pcm_buf + byte_out, 0x000, 2, 0, ctx[0x22], half);
            atrac3p_fn_3a04c((u8 *)pcm_buf + byte_out, 0x400, 2, 1, ctx[0x22], half);
            in_off  += nsamples * 3;
            out_off += nsamples;
        }
        break;
    case 6:
        half = nsamples / 2;
        qlen = nsamples / 8;
        in_off = 0; out_off = 0;
        for (pass = 0; pass < 2; pass++) {
            u8 *src = (u8 *)pcm_buf + ((u32)in_off & ~1U);
            u32 byte_out = (ctx[0x22] == 0x800) ? ((u32)out_off & ~1U) : (u32)(out_off * 2);
            atrac3p_fn_39fe0(src, 0x000, 2, 7, *(s32 *)(((s32 *)ctx[0])[0]    + 0x204), 0x400, half);
            atrac3p_fn_39fe0(src, 0x500, 2, 7, *(s32 *)(((s32 *)ctx[0])[1]    + 0x204), 0x400, half);
            atrac3p_fn_39fe0(src, 0x200, 2, 7, *(s32 *)(((s32 *)ctx[4])[0]    + 0x204), 0x400, half);
            atrac3p_fn_39fe0(src, 0x400, 2, 7, *(s32 *)(((s32 *)ctx[0x10])[0] + 0x204), 0x400, half);
            atrac3p_fn_39fe0(src, 0x100, 2, 7, *(s32 *)(((s32 *)ctx[8])[0]    + 0x204), 0x400, half);
            atrac3p_fn_39fe0(src, 0x600, 2, 7, *(s32 *)(((s32 *)ctx[8])[1]    + 0x204), 0x400, half);
            atrac3p_fn_39fe0(src, 0x300, 2, 7, *(s32 *)(((s32 *)ctx[0xc])[0]  + 0x204), 0x400, half);
            VME_REG32(0x44020000) = w[0];
            VME_REG32(0x44020004) = w[2];
            VME_REG32(0x44020008) = w[1];
            VME_REG32(0x4402000c) = w[3];
            VME_REG32(0x44020010) = w[4];
            atrac3p_vme_downmix_cfg(0x000, 0x000, 0x100, qlen, 5);
            vme_cmd_18_sync();
            atrac3p_vme_downmix_cfg(0x200, 0x500, 0x100, qlen, 5);
            jpeg_csc_helper_209d0();
            VME_REG32(0x44020000) = w[1];
            VME_REG32(0x44020004) = w[3];
            VME_REG32(0x44020008) = w[4];
            VME_REG32(0x4402000c) = w[0];
            VME_REG32(0x44020010) = w[2];
            vme_cmd_18_sync();
            jpeg_csc_helper_209d0();
            atrac3p_fn_3a04c((u8 *)pcm_buf + byte_out, 0x000, 2, 0, ctx[0x22], half);
            atrac3p_fn_3a04c((u8 *)pcm_buf + byte_out, 0x500, 2, 1, ctx[0x22], half);
            in_off  += nsamples * 7;
            out_off += nsamples;
        }
        break;
    case 7:
        half = nsamples / 2;
        qlen = nsamples / 8;
        out_off = 0;
        for (pass = 0; pass < 2; pass++) {
            u8 *src = (u8 *)pcm_buf + out_off * 8;
            u32 byte_out = (ctx[0x22] == 0x800) ? ((u32)out_off & ~1U) : (u32)(out_off * 2);
            atrac3p_fn_39fe0(src, 0x000, 2, 8, *(s32 *)(((s32 *)ctx[0])[0]    + 0x204), 0x400, half);
            atrac3p_fn_39fe0(src, 0x500, 2, 8, *(s32 *)(((s32 *)ctx[0])[1]    + 0x204), 0x400, half);
            atrac3p_fn_39fe0(src, 0x300, 2, 8, *(s32 *)(((s32 *)ctx[4])[0]    + 0x204), 0x400, half);
            atrac3p_fn_39fe0(src, 0x400, 2, 8, *(s32 *)(((s32 *)ctx[0x10])[0] + 0x204), 0x400, half);
            atrac3p_fn_39fe0(src, 0x100, 2, 8, *(s32 *)(((s32 *)ctx[8])[0]    + 0x204), 0x400, half);
            atrac3p_fn_39fe0(src, 0x600, 2, 8, *(s32 *)(((s32 *)ctx[8])[1]    + 0x204), 0x400, half);
            atrac3p_fn_39fe0(src, 0x200, 2, 8, *(s32 *)(((s32 *)ctx[0xc])[0]  + 0x204), 0x400, half);
            atrac3p_fn_39fe0(src, 0x700, 2, 8, *(s32 *)(((s32 *)ctx[0xc])[1]  + 0x204), 0x400, half);
            VME_REG32(0x44020000) = w[0];
            VME_REG32(0x44020004) = w[2];
            VME_REG32(0x44020008) = w[3];
            VME_REG32(0x4402000c) = w[1];
            VME_REG32(0x44020010) = w[4];
            atrac3p_vme_downmix_cfg(0x000, 0x000, 0x100, qlen, 5);
            vme_cmd_18_sync();
            atrac3p_vme_downmix_cfg(0x300, 0x500, 0x100, qlen, 5);
            jpeg_csc_helper_209d0();
            VME_REG32(0x44020000) = w[1];
            VME_REG32(0x44020004) = w[4];
            VME_REG32(0x44020008) = w[0];
            VME_REG32(0x4402000c) = w[2];
            VME_REG32(0x44020010) = w[3];
            vme_cmd_18_sync();
            jpeg_csc_helper_209d0();
            atrac3p_fn_3a04c((u8 *)pcm_buf + byte_out, 0x000, 2, 0, ctx[0x22], half);
            atrac3p_fn_3a04c((u8 *)pcm_buf + byte_out, 0x500, 2, 1, ctx[0x22], half);
            out_off += nsamples;
        }
        break;
    default:
        me_vme_bus_disable();
        me_bus_clk_disable();
        return (s32)0x80004005U;
    }

    me_vme_bus_disable();
    me_dcache_invalidate_range(pcm_buf, 0x2000);
    me_bus_clk_disable();
    return 0;
}

/* @target 0x8833acdc 0x78 atrac3p_parse_header_2bytes */
s32 atrac3p_parse_header_2bytes(u32 *out_srate, u32 *out_ch_cfg, s32 *out_frame_bytes, const u8 *hdr)
{
    u8 b0 = hdr[0];
    u8 b1 = hdr[1];
    u32 sr_idx = b0 >> 5;

    *out_ch_cfg = (b0 & 0x1fU) >> 2;
    if (sr_idx == 0)      *out_srate = 32000;
    else if (sr_idx == 1) *out_srate = 44100;
    else if (sr_idx == 2) *out_srate = 48000;
    else                  return 0;

    *out_frame_bytes = (s32)((((u32)(b0 & 3U) << 8) | b1) + 1U) * 8;
    return 1;
}

/* @target 0x8833ada0 0x148 atrac3p_parse_channel_unit */
s32 atrac3p_parse_channel_unit(u8 **chs, void *buf, u32 *bit_pos, u32 *end_pos)
{
    s32 num_ch = *(s32 *)(*(u8 **)(chs[0] + 0x208) + 0xa8);
    s32 ok = 0;

    if (atrac3p_parse_cu_header(chs, (const u8 *)buf, bit_pos) != 0 &&
        atrac3p_decode_wordlens(chs, (const u8 *)buf, bit_pos, num_ch) != 0 &&
        atrac3p_decode_scalefactors(chs, (const u8 *)buf, bit_pos, num_ch) != 0 &&
        atrac3p_parse_code_tables(chs, (const u8 *)buf, bit_pos, num_ch) != 0 &&
        atrac3p_decode_spectrum(chs, buf, bit_pos, num_ch) != 0 &&
        atrac3p_parse_window_shapes(chs, (const u8 *)buf, bit_pos, num_ch) != 0 &&
        atrac3p_parse_gain_control(chs, (const u8 *)buf, bit_pos, num_ch) != 0 &&
        atrac3p_parse_gha_unit(chs, (const u8 *)buf, bit_pos, num_ch) != 0) {
        ok = atrac3p_parse_noise_info(chs, (const u8 *)buf, bit_pos);
    }
    *end_pos = *bit_pos;
    return ok;
}

/* @target 0x8833aee8 0x1d8 atrac3p_parse_code_tables */
s32 atrac3p_parse_code_tables(u8 **chs, const u8 *buf, u32 *bit_pos, s32 num_ch)
{
    u8 *cu = *(u8 **)(chs[0] + 0x208);
    s32 ch, i, max_tbl;

    for (ch = 0; ch < num_ch; ch++) {
        me_dcache_writeback_range(chs[ch] + 0x80, 0x80);
        vme_dma_2d_c(chs[ch] + 0x80, 0x9c00, 0x20, 1, 0, 0, 0, 0xffff);
        jpeg_csc_helper_209b4();
        me_dcache_invalidate_range(chs[ch] + 0x80, 0x80);
    }

    if (*(s32 *)(cu + 0xac) <= 0)
        return 1;

    atrac3p_get_bits(1, buf, bit_pos, (u32 *)(cu + 0x90));
    for (ch = 0; ch < num_ch; ch++) {
        atrac3p_get_bits(1, buf, bit_pos, (u32 *)(chs[ch] + 0x22c));
        atrac3p_get_bits(2, buf, bit_pos, (u32 *)(chs[ch] + 0x230));
        if (atrac3p_parse_code_table_dispatch(chs[ch], buf, bit_pos) == 0)
            return 0;
    }

    max_tbl = (*(s32 *)(cu + 0x90) != 0) ? 8 : 4;
    for (ch = 0; ch < num_ch; ch++) {
        s32 *ct = (s32 *)(chs[ch] + 0x80);
        for (i = 0; i < 32; i++) {
            if (ct[i] < 0 || ct[i] >= max_tbl) {
                *(u32 *)(*(u8 **)(chs[0] + 0x224) + 8) = 0x104;
                return 0;
            }
        }
    }
    return 1;
}

/* @target 0x8833b0c0 0xbc atrac3p_parse_code_table_dispatch */
s32 atrac3p_parse_code_table_dispatch(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    typedef s32 (*ct_fn_t)(u8 *, const u8 *, u32 *);
    const ct_fn_t *tbl = (const ct_fn_t *)0x8837345c;
    u32 idx = ((*(u32 *)(ch_ctx + 0x200) & 1U) << 2) | (*(u32 *)(ch_ctx + 0x230) & 3U);
    atrac3p_build_qu_mask(ch_ctx, (s32 *)ch_ctx);
    return tbl[idx](ch_ctx, buf, bit_pos);
}

/* @target 0x8833b17c 0x124 atrac3p_ct_mode0_raw */
s32 atrac3p_ct_mode0_raw(s32 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    const u8 *nbits_tbl = (const u8 *)0x883735b8;
    s32 limit = 0, i, num_qus;
    u8 nbits;

    if (atrac3p_parse_ct_limit((u8 *)ch_ctx, buf, bit_pos, &limit) == 0)
        return 0;

    num_qus = *(s32 *)((u8 *)ch_ctx[0x82] + 0xac);
    nbits = nbits_tbl[*(s32 *)((u8 *)ch_ctx[0x82] + 0x90)];
    for (i = 0; i < limit; i++) {
        if (ch_ctx[i] == 1)
            atrac3p_get_bits((s32)nbits, buf, bit_pos, (u32 *)&ch_ctx[0x20 + i]);
        else if (ch_ctx[i] == 2)
            atrac3p_get_bits(1, buf, bit_pos, (u32 *)&ch_ctx[0x20 + i]);
        else
            ch_ctx[0x20 + i] = 0;
    }
    for (i = limit; i < num_qus; i++)
        ch_ctx[0x20 + i] = 0;
    return 1;
}

/* @target 0x8833b5b4 0x154 atrac3p_ct_mode3_ch1 */
s32 atrac3p_ct_mode3_ch1(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    s32 limit = 0, i, num_qus;
    const u32 *vlc;
    u8 *cu;

    if (atrac3p_parse_ct_limit(ch_ctx, buf, bit_pos, &limit) == 0)
        return 0;

    cu = *(u8 **)(ch_ctx + 0x208);
    num_qus = *(s32 *)(cu + 0xac);
    vlc = (*(s32 *)(cu + 0x90) != 0) ? (const u32 *)0x883735a4 : (const u32 *)0x88373568;

    for (i = 0; i < limit; i++) {
        s32 mask = *(s32 *)(ch_ctx + i * 4);
        if (mask == 1) {
            s32 d = atrac3p_vlc_read_sym(vlc, buf, bit_pos);
            u8 *ref = *(u8 **)(ch_ctx + 0x21c);
            *(s32 *)(ch_ctx + 0x80 + i * 4) =
                (*(s32 *)(ref + 0x80 + i * 4) + d) & (s32)((const u8 *)vlc)[0x12];
        } else if (mask == 2) {
            atrac3p_get_bits(1, buf, bit_pos, (u32 *)(ch_ctx + 0x80 + i * 4));
        } else {
            *(s32 *)(ch_ctx + 0x80 + i * 4) = 0;
        }
    }
    for (i = limit; i < num_qus; i++)
        *(s32 *)(ch_ctx + 0x80 + i * 4) = 0;
    return 1;
}

/* @target 0x8833b708 0xb4 atrac3p_parse_ct_limit */
s32 atrac3p_parse_ct_limit(u8 *ch_ctx, const u8 *buf, u32 *bit_pos, s32 *out_limit)
{
    s32 num_qus = *(s32 *)(*(u8 **)(ch_ctx + 0x208) + 0xac);
    atrac3p_get_bits(1, buf, bit_pos, (u32 *)(ch_ctx + 0x234));
    if (*(s32 *)(ch_ctx + 0x234) == 0) {
        *out_limit = num_qus;
    } else {
        s32 lim;
        atrac3p_get_bits(5, buf, bit_pos, (u32 *)(ch_ctx + 0x238));
        lim = *(s32 *)(ch_ctx + 0x238);
        if (lim < 0 || lim > num_qus) {
            *(u32 *)(*(u8 **)(ch_ctx + 0x224) + 8) = 0x114;
            return 0;
        }
        *out_limit = lim;
    }
    return 1;
}

/* @target 0x8833b7bc 0xa0 atrac3p_skip_extension */
s32 atrac3p_skip_extension(const u8 *buf, u32 *bit_pos, u32 *out_id)
{
    u32 len = 0, dummy = 0;
    s32 i;
    atrac3p_get_bits(5, buf, bit_pos, out_id);
    atrac3p_get_bits(11, buf, bit_pos, &len);
    if ((s32)len >= 0x7ff)
        return 0;
    for (i = 0; i < (s32)len; i++)
        atrac3p_get_bits(8, buf, bit_pos, &dummy);
    return 1;
}

/* @target 0x8833b85c 0x23c atrac3p_parse_gain_control */
s32 atrac3p_parse_gain_control(u8 **chs, const u8 *buf, u32 *bit_pos, s32 num_ch)
{
    s32 ch;
    for (ch = 0; ch < num_ch; ch++) {
        u8 *ch_ctx = chs[ch];
        u8 *cur_gain = *(u8 **)(ch_ctx + 0x20c);

        me_dcache_writeback_range(cur_gain, 0x400);
        vme_dma_2d_c(cur_gain, 0x9c00, 0x100, 1, 0, 0, 0, 0xffff);
        jpeg_csc_helper_209b4();
        me_dcache_invalidate_range(cur_gain, 0x400);

        atrac3p_get_bits(1, buf, bit_pos, (u32 *)(ch_ctx + 0x23c));
        if (*(s32 *)(ch_ctx + 0x23c) == 0) {
            *(s32 *)(ch_ctx + 0x244) = 0;
        } else {
            s32 n_coded, n_total, b, i;
            atrac3p_get_bits(4, buf, bit_pos, (u32 *)(ch_ctx + 0x248));
            *(s32 *)(ch_ctx + 0x248) += 1;
            atrac3p_get_bits(1, buf, bit_pos, (u32 *)(ch_ctx + 0x240));
            if (*(s32 *)(ch_ctx + 0x240) == 0) {
                *(s32 *)(ch_ctx + 0x244) = *(s32 *)(ch_ctx + 0x248);
            } else {
                atrac3p_get_bits(4, buf, bit_pos, (u32 *)(ch_ctx + 0x244));
                *(s32 *)(ch_ctx + 0x244) += 1;
            }
            if (atrac3p_parse_gain_counts(ch_ctx, buf, bit_pos) == 0 ||
                atrac3p_parse_gain_levels(ch_ctx, buf, bit_pos) == 0 ||
                atrac3p_parse_gain_locs(ch_ctx, buf, bit_pos) == 0) {
                return 0;
            }
            if (*(s32 *)(ch_ctx + 0x240) != 0) {
                n_coded = *(s32 *)(ch_ctx + 0x248);
                n_total = *(s32 *)(ch_ctx + 0x244);
                if (n_coded < n_total) {
                    s32 *src = (s32 *)(cur_gain + (n_coded - 1) * 0x40);
                    for (b = n_coded; b < n_total; b++) {
                        s32 *dst = (s32 *)(cur_gain + b * 0x40);
                        dst[0] = src[0];
                        for (i = 0; i < src[0]; i++) {
                            dst[1 + i] = src[1 + i];
                            dst[8 + i] = src[8 + i];
                        }
                    }
                }
            }
        }
    }
    return 1;
}

/* @target 0x8833ba98 0x100 atrac3p_parse_gain_counts */
s32 atrac3p_parse_gain_counts(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    typedef void (*fn_t)(u8 *, const u8 *, u32 *);
    const fn_t *tbl = (const fn_t *)0x8837347c;
    s32 *gain = *(s32 **)(ch_ctx + 0x20c);
    s32 b;

    atrac3p_get_bits(2, buf, bit_pos, (u32 *)(ch_ctx + 0x24c));
    tbl[((*(u32 *)(ch_ctx + 0x200) & 1U) << 2) | (*(u32 *)(ch_ctx + 0x24c) & 3U)](ch_ctx, buf, bit_pos);

    for (b = 0; b < 16; b++) {
        if (gain[b * 16] > 7) {
            *(u32 *)(*(u8 **)(ch_ctx + 0x224) + 8) = 0x115;
            return 0;
        }
    }
    return 1;
}

/* @target 0x8833bb98 0x170 atrac3p_parse_gain_levels */
s32 atrac3p_parse_gain_levels(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    typedef void (*fn_t)(u8 *, const u8 *, u32 *);
    const fn_t *tbl = (const fn_t *)0x8837349c;
    u8 *gain = *(u8 **)(ch_ctx + 0x20c);
    s32 b, i;

    atrac3p_get_bits(2, buf, bit_pos, (u32 *)(ch_ctx + 0x258));
    tbl[((*(u32 *)(ch_ctx + 0x200) & 1U) << 2) | (*(u32 *)(ch_ctx + 0x258) & 3U)](ch_ctx, buf, bit_pos);

    for (b = 0; b < 16; b++) {
        s32 *bd = (s32 *)(gain + b * 0x40);
        s32 cnt = bd[0];
        for (i = 0; i < 7; i++) {
            if ((u32)bd[8 + i] > 0xfU) {
                *(u32 *)(*(u8 **)(ch_ctx + 0x224) + 8) = 0x116;
                return 0;
            }
        }
        for (i = 1; i < cnt; i++) {
            if (bd[7 + i] == bd[8 + i]) {
                *(u32 *)(*(u8 **)(ch_ctx + 0x224) + 8) = 0x118;
                return 0;
            }
        }
    }
    return 1;
}

/* @target 0x8833bd08 0x174 atrac3p_parse_gain_locs */
s32 atrac3p_parse_gain_locs(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    typedef void (*fn_t)(u8 *, const u8 *, u32 *);
    const fn_t *tbl = (const fn_t *)0x883734bc;
    u8 *gain = *(u8 **)(ch_ctx + 0x20c);
    s32 b, i;

    atrac3p_get_bits(2, buf, bit_pos, (u32 *)(ch_ctx + 0x2a4));
    tbl[((*(u32 *)(ch_ctx + 0x200) & 1U) << 2) | (*(u32 *)(ch_ctx + 0x2a4) & 3U)](ch_ctx, buf, bit_pos);

    for (b = 0; b < 16; b++) {
        s32 *bd = (s32 *)(gain + b * 0x40);
        s32 cnt = bd[0];
        for (i = 0; i < 7; i++) {
            if ((u32)bd[1 + i] > 0x1fU) {
                *(u32 *)(*(u8 **)(ch_ctx + 0x224) + 8) = 0x117;
                return 0;
            }
        }
        for (i = 1; i < cnt; i++) {
            if (bd[1 + i] <= bd[i]) {
                *(u32 *)(*(u8 **)(ch_ctx + 0x224) + 8) = 0x119;
                return 0;
            }
        }
    }
    return 1;
}

/* @target 0x8833befc 0x8c atrac3p_gain_cnt_vlc */
void atrac3p_gain_cnt_vlc(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    s32 *gain = *(s32 **)(ch_ctx + 0x20c);
    s32 n = *(s32 *)(ch_ctx + 0x248);
    s32 i;
    for (i = 0; i < n; i++)
        gain[i * 16] = atrac3p_vlc_read_sym((const u32 *)0x88373610, buf, bit_pos);
}

/* @target 0x8833bf88 0xb0 atrac3p_gain_cnt_diff */
void atrac3p_gain_cnt_diff(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    u32 *gain = *(u32 **)(ch_ctx + 0x20c);
    s32 n = *(s32 *)(ch_ctx + 0x248);
    s32 i;

    gain[0] = (u32)atrac3p_vlc_read_sym((const u32 *)0x88373610, buf, bit_pos);
    for (i = 1; i < n; i++) {
        s32 d = atrac3p_vlc_read_sym((const u32 *)0x88373624, buf, bit_pos);
        gain[i * 16] = (gain[(i - 1) * 16] + (u32)d) & 7U;
    }
}

/* @target 0x8833c038 0xe4 atrac3p_gain_cnt_offset */
void atrac3p_gain_cnt_offset(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    s32 *gain = *(s32 **)(ch_ctx + 0x20c);
    s32 n = *(s32 *)(ch_ctx + 0x248);
    s32 bits, base, i;

    atrac3p_get_bits(2, buf, bit_pos, (u32 *)(ch_ctx + 0x250));
    atrac3p_get_bits(3, buf, bit_pos, (u32 *)(ch_ctx + 0x254));
    bits = *(s32 *)(ch_ctx + 0x250);
    base = *(s32 *)(ch_ctx + 0x254);

    if (bits < 1) {
        for (i = 0; i < n; i++)
            gain[i * 16] = base;
    } else {
        for (i = 0; i < n; i++) {
            u32 v = 0;
            atrac3p_get_bits(bits, buf, bit_pos, &v);
            gain[i * 16] = (s32)v + base;
        }
    }
}

/* @target 0x8833c218 0xd8 atrac3p_gain_lvl_raw */
void atrac3p_gain_lvl_raw(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    s32 *gain = *(s32 **)(ch_ctx + 0x20c);
    s32 nb = *(s32 *)(ch_ctx + 0x248);
    s32 b, i;

    for (b = 0; b < nb; b++) {
        s32 *bd = gain + b * 16;
        for (i = 0; i < bd[0]; i++)
            atrac3p_get_bits(4, buf, bit_pos, (u32 *)&bd[8 + i]);
    }
}

/* @target 0x8833c2f0 0x108 atrac3p_gain_lvl_vlc */
void atrac3p_gain_lvl_vlc(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    s32 *gain = *(s32 **)(ch_ctx + 0x20c);
    s32 nb = *(s32 *)(ch_ctx + 0x248);
    s32 b, i;

    for (b = 0; b < nb; b++) {
        s32 *bd = gain + b * 16;
        if (bd[0] > 0) {
            bd[8] = atrac3p_vlc_read_sym((const u32 *)0x88373638, buf, bit_pos);
            for (i = 1; i < bd[0]; i++) {
                s32 d = atrac3p_vlc_read_sym((const u32 *)0x8837364c, buf, bit_pos);
                bd[8 + i] = (bd[7 + i] + d) & 0xf;
            }
        }
    }
}

/* @target 0x8833c3f8 0x15c atrac3p_gain_lvl_band_diff */
void atrac3p_gain_lvl_band_diff(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    s32 *gain = *(s32 **)(ch_ctx + 0x20c);
    s32 nb = *(s32 *)(ch_ctx + 0x248);
    s32 b, i;

    if (gain[0] > 0) {
        gain[8] = atrac3p_vlc_read_sym((const u32 *)0x88373638, buf, bit_pos);
        for (i = 1; i < gain[0]; i++) {
            s32 d = atrac3p_vlc_read_sym((const u32 *)0x8837364c, buf, bit_pos);
            gain[8 + i] = (gain[7 + i] + d) & 0xf;
        }
    }

    for (b = 1; b < nb; b++) {
        s32 *prev = gain + (b - 1) * 16;
        s32 *cur  = gain + b * 16;
        for (i = 0; i < cur[0]; i++) {
            s32 d = atrac3p_vlc_read_sym((const u32 *)0x88373660, buf, bit_pos);
            s32 base = (i < prev[0]) ? prev[8 + i] : 7;
            cur[8 + i] = (base + d) & 0xf;
        }
    }
}

/* @target 0x8833c554 0x188 atrac3p_gain_lvl_offset */
void atrac3p_gain_lvl_offset(u8 *ch_ctx, const u8 *buf, u32 *bit_pos)
{
    s32 *gain = *(s32 **)(ch_ctx + 0x20c);
    s32 nb = *(s32 *)(ch_ctx + 0x248);
    s32 bits, base, b, i;

    atrac3p_get_bits(2, buf, bit_pos, (u32 *)(ch_ctx + 0x25c));
    atrac3p_get_bits(4, buf, bit_pos, (u32 *)(ch_ctx + 0x260));
    bits = *(s32 *)(ch_ctx + 0x25c);
    base = *(s32 *)(ch_ctx + 0x260);

    for (b = 0; b < nb; b++) {
        s32 *bd = gain + b * 16;
        if (bits < 1) {
            for (i = 0; i < bd[0]; i++)
                bd[8 + i] = base;
        } else {
            for (i = 0; i < bd[0]; i++) {
                u32 v = 0;
                atrac3p_get_bits(bits, buf, bit_pos, &v);
                bd[8 + i] = (s32)v + base;
            }
        }
    }
}

/* @target 0x8833cad0 0xcc atrac3p_gain_loc_raw_band */
void atrac3p_gain_loc_raw_band(s32 *band, const u8 *buf, u32 *bit_pos, s32 idx)
{
    u32 v = 0;
    if (idx != 0) {
        s32 prev = band[idx];
        if (prev > 0x0e) {
            if (prev > 0x1c) {
                if (prev == 0x1d) {
                    atrac3p_get_bits(1, buf, bit_pos, &v);
                    band[idx + 1] = (s32)v + 0x1e;
                } else if (prev == 0x1e) {
                    band[idx + 1] = 0x1f;
                }
                return;
            }
            if (prev > 0x1a)      atrac3p_get_bits(2, buf, bit_pos, &v);
            else if (prev > 0x16) atrac3p_get_bits(3, buf, bit_pos, &v);
            else                  atrac3p_get_bits(4, buf, bit_pos, &v);
            band[idx + 1] = (s32)v + prev + 1;
            return;
        }
    }
    atrac3p_get_bits(5, buf, bit_pos, (u32 *)&band[idx + 1]);
}
