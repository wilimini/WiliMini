#include "me_types.h"

extern void me_bus_clk_enable(void);
extern void me_bus_clk_disable(void);
extern void me_vme_bus_enable(void);
extern void me_vme_bus_disable(void);
extern void me_dcache_writeback_range(void *addr, u32 size);
extern void me_dcache_invalidate_range(void *addr, u32 size);
extern void jpeg_csc_helper_209b4(void);
extern void jpeg_csc_helper_209d0(void);
extern void vme_dma_load_a(const void *src, u32 vme_addr, u32 size);
extern void vme_dma_load_c(u32 src, u32 vme_addr, u32 count);
extern void vme_dma_stride_c(u32 dst, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5, u32 a6, u32 a7);
extern void vme_dma_2d_c(void *dst, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5, u32 a6, u32 a7);
extern void vme_cmd_18_sync(void);
extern void vme_cmd_08(void);

extern void atrac3_helper_3594c(u8 *ctx);
extern void atrac3_helper_359f8(void);
extern void atrac3_fn_34b64(u32 idx, s32 *a, s32 *b);
extern void atrac3_fn_35160(s16 *out, s32 ch, s32 nch, s32 mode, s32 stride);
extern void atrac3_fn_36aec(u8 *ctx);
extern void atrac3_fn_37fd0(s32 ch, u8 *ctx);
extern s32 atrac3_fn_38734(s32 lo, s32 hi, s32 shift);
extern s32 atrac3_fn_35c0c(u32 *su, const u8 *in, u32 dst_vme, s32 *bits_out, u8 *ctx);
extern void atrac3_fn_36fa0(u32 prev_gain, u32 *cur_gain, s32 bands, s32 ch, u8 *ctx);

void atrac3_init_context(u32 mode, u32 sr, s32 frame_sz, u32 *cfg, u32 *ctx);
void atrac3_init_vlc_tables(u32 *cfg, u8 *ctx);
void atrac3_init_vlc_ptrs(u8 *ctx);
void atrac3_clear_qmf_delay(s32 nch, u8 *ctx);
s32 atrac3_decode_frame(const u8 *in, s16 *out, u8 *ctx);
s32 atrac3_joint_stereo_decode(u32 *su);
s32 atrac3_channel_weighting(u32 prev_idx, s32 cur_idx, u32 buf_a, u32 buf_b, s32 band);
void atrac3_add_tonal_components(u32 *su, u8 *ctx);
s32 atrac3_decode_channel_unit(const u8 *in, u32 *su, u32 dst_vme, u8 *ctx);

static inline volatile s32 *atrac3_edram_coeff(u32 idx) {
    static const u32 bank_base[4] = { 0x44000c00U, 0x44002c00U, 0x44004c00U, 0x44006c00U };
    return (volatile s32 *)(bank_base[idx & 3U] + ((idx >> 2) << 2));
}

/* @target 0x883344f0 0x1b8 me_cmd_atrac3_open */
u32 me_cmd_atrac3_open(s32 coding_mode, u32 sample_rate, s32 frame_size, u8 *ctx) {
    me_bus_clk_enable();
    *(u32 *)(ctx + 0x3b80) = 1;
    *(u32 *)(ctx + 0x3dd8) = 0;

    u32 mode;
    u32 err;
    if (coding_mode == 0) {
        mode = 2;
    } else if (coding_mode == 1 && frame_size > 0x5f) {
        mode = 0x12;
    } else if (coding_mode == 1) {
        mode = 0x11;
    } else if (coding_mode == 2) {
        mode = 1;
    } else {
        err = 0x186;
        goto fail;
    }

    if (sample_rate != 44100U) {
        err = 0x187;
        goto fail;
    }

    if (frame_size != 0x100 && frame_size != 0xd4 && frame_size != 0xc0 && frame_size != 0x98 &&
        frame_size != 0x88 && frame_size != 0x60 && frame_size != 0x44 && frame_size != 0x30) {
        err = 0x188;
        goto fail;
    }
    if (mode == 0x11 && frame_size != 0x30 && frame_size != 0x44) {
        err = 0x188;
        goto fail;
    }
    if (mode == 1 && frame_size != 0xc0 && frame_size != 0x98) {
        err = 0x188;
        goto fail;
    }

    atrac3_helper_3594c(ctx);
    atrac3_init_context(mode, 44100U, frame_size, (u32 *)(ctx + 0x3b84), (u32 *)ctx);
    *(s32 *)(ctx + 0x3dd0) = frame_size;
    *(u32 *)(ctx + 0x3dc8) = mode;
    *(u32 *)(ctx + 0x3dcc) = 44100U;
    me_bus_clk_disable();
    return 0;

fail:
    *(u32 *)(ctx + 0x3dd8) = err;
    me_bus_clk_disable();
    return 0x80004005U;
}

/* @target 0x883346a8 0xe4 atrac3_decode_frame_entry */
u32 atrac3_decode_frame_entry(const u8 *in, s16 *out, s32 *consumed, s32 *samples_out, u8 *ctx) {
    me_bus_clk_enable();
    atrac3_helper_359f8();
    *(u32 *)(ctx + 0x3bb4) = 0;

    s32 ret = atrac3_decode_frame(in, out, ctx);
    *(u32 *)(ctx + 0x3dd8) = *(u32 *)(ctx + 0x3bb4);

    if (*(s32 *)(ctx + 0x3b8c) == 0x11) {
        *consumed = *(s32 *)(ctx + 0x3dd0) << 1;
        *samples_out = 0x800;
    } else {
        *consumed = *(s32 *)(ctx + 0x3dd0) * *(s32 *)(ctx + 0x3b88);
        *samples_out = *(s32 *)(ctx + 0x3b88) << 10;
    }

    if (ret < 0) {
        *consumed = 0;
        *samples_out = 0;
        me_bus_clk_disable();
        return 0x80004005U;
    }
    me_bus_clk_disable();
    return 0;
}

/* @target 0x8833479c 0x3c8 atrac3_decode_frame */
s32 atrac3_decode_frame(const u8 *in, s16 *out, u8 *ctx) {
    s32 nch = *(s32 *)(ctx + 0x3b88);
    *(u32 *)(ctx + 0x3b98) = 0;
    u32 *su = *(u32 **)(ctx + 0x3ba4);
    s32 ch;

    for (ch = 0; ch < nch; ch++) {
        u32 *cur_g = (u32 *)su[ch];
        su[0xd0] = (u32)ch;
        u32 *prev_g = (u32 *)cur_g[0];
        su[ch] = (u32)prev_g;
        prev_g[0] = (u32)cur_g;

        u32 *g = (u32 *)su[ch];
        u8 *old = (u8 *)g[0];
        s32 i;
        for (i = 0; i < 4; i++) g[0x45 + i] = *(u32 *)(old + 0x104 + i * 4);
        g[0x4f] = *(u32 *)(old + 0x134);
        g[0x51] = *(u32 *)(old + 0x138);

        su[0xce] = (nch == 2 && ch == 1 && *(s32 *)(ctx + 0x3b8c) == 0x12) ? 1U : 0U;

        if (atrac3_decode_channel_unit(in, su, 0x44000c00U, ctx) < 0) {
            return (s32)0x80004005;
        }
        atrac3_fn_36aec(ctx);
        atrac3_add_tonal_components(su, ctx);

        u32 num_sub = su[0xc9];
        if (num_sub - 1U > 31U) {
            *(u32 *)(su[0x82] + 0x30) = 0x1c0;
            return (s32)0x80004005;
        }
        s32 bands = ((const s32 *)0x00369c44)[num_sub - 1U] + 1;
        if (bands <= (s32)su[ch + 199]) bands = (s32)su[ch + 199];
        if (bands < 4) {
            u32 base = (u32)(bands * 0x40);
            u32 k;
            for (k = 0; k < 7; k++) {
                if (*atrac3_edram_coeff(base + k) != 0) {
                    bands++;
                    break;
                }
            }
        }
        atrac3_fn_36fa0(g[0] + 4, g + 1, bands, ch, ctx);
        nch = *(s32 *)(ctx + 0x3b88);
    }

    if (nch == 2 && *(s32 *)(ctx + 0x3b8c) == 0x12) {
        if (atrac3_joint_stereo_decode(su) < 0) return (s32)0x80004005;
        nch = *(s32 *)(ctx + 0x3b88);
    }

    for (ch = 0; ch < nch; ch++) {
        *(u32 *)(su[ch] + 0x138) = su[ch + 199];
    }

    me_dcache_writeback_range(out, 0x1000);
    for (ch = 0; ch < nch; ch++) {
        atrac3_fn_37fd0(ch, ctx);
        atrac3_fn_35160(out, ch, nch, *(s32 *)(ctx + 0x3b8c), *(s32 *)(ctx + 0x3b80));
    }
    me_dcache_invalidate_range(out, 0x1000);

    if (*(s32 *)(ctx + 0x3b8c) == 0x11) {
        s32 stride = *(s32 *)(ctx + 0x3b80);
        s16 *end = out + 0x800;
        if (stride == 1) {
            while (out < end) { out[1] = out[0]; out += 2; }
        } else {
            while (out < end) {
                s32 k;
                for (k = 0; k < stride; k++) out[stride + k] = out[k];
                out += stride * 2;
            }
        }
    }
    return 0;
}

/* @target 0x88334b9c 0x3fc atrac3_joint_stereo_decode */
s32 atrac3_joint_stereo_decode(u32 *su) {
    static const u32 buf_a[4] = { 0x44000800U, 0x44002800U, 0x44004800U, 0x44006800U };
    static const u32 buf_b[4] = { 0x44002400U, 0x44000400U, 0x44006400U, 0x44004400U };
    s32 prev_l[4], prev_r[4], cur_l[4], cur_r[4];
    u32 ptr_a[4], ptr_b[4];
    s32 i;

    for (i = 0; i < 4; i++) {
        ptr_a[i] = ((const u32 *)0x00369c24)[i];
        ptr_b[i] = ((const u32 *)0x00369c34)[i];
    }

    u32 *ch1 = (u32 *)su[1];
    u8 *g = (u8 *)ch1[0];
    for (i = 0; i < 4; i++) {
        atrac3_channel_weighting(*(u32 *)(g + 0x114 + i * 4), *(s32 *)(g + 0x104 + i * 4),
                                 buf_a[i], buf_b[i], i);
        g = (u8 *)((u32 *)su[1])[0];
    }

    u32 qmf_lo = *(u32 *)(g + 0x138);
    s32 qmf_prev = *(s32 *)(g + 0x144);
    if (qmf_lo >= 5U) {
        *(u32 *)(su[0x82] + 0x30) = 0x1c4;
        return (s32)0x80004005;
    }

    s32 cl = ((const s32 *)0x0036b134)[*(s32 *)(g + 0x134)];
    s32 cr = ((const s32 *)0x0036b174)[*(s32 *)(g + 0x134)];
    for (i = 0; i < 4; i++) {
        cur_l[i] = (i < (s32)qmf_lo) ? 0x80000 : cl;
        cur_r[i] = (i < (s32)qmf_lo) ? 0x80000 : cr;
    }

    s32 pl = ((const s32 *)0x0036b134)[*(s32 *)(g + 0x13c)];
    s32 pr = ((const s32 *)0x0036b174)[*(s32 *)(g + 0x13c)];
    for (i = 0; i < 4; i++) {
        prev_l[i] = (i < qmf_prev) ? 0x80000 : pl;
        prev_r[i] = (i < qmf_prev) ? 0x80000 : pr;
    }

    for (i = 0; i < 4; i++) {
        s32 *pa = (s32 *)ptr_a[i];
        s32 *pb = (s32 *)ptr_b[i];
        s32 k;
        for (k = 0; k < 8; k++) {
            s64 la = (s64)pa[k] * (s64)(prev_l[i] * 8 - k * (prev_l[i] - cur_l[i]));
            pa[k] = atrac3_fn_38734((s32)la, (s32)(la >> 32), 22);
            s64 lb = (s64)pb[k] * (s64)(prev_r[i] * 8 - k * (prev_r[i] - cur_r[i]));
            pb[k] = atrac3_fn_38734((s32)lb, (s32)(lb >> 32), 22);
        }
    }

    me_vme_bus_enable();
    for (i = (s32)qmf_lo; i < 4; i++) {
        if (i < 2) {
            *(volatile s32 *)0x44004000 = cur_l[i] << 3;
            *(volatile s32 *)0x44006000 = cur_r[i] << 3;
        } else {
            *(volatile s32 *)0x44000000 = cur_l[i] << 3;
            *(volatile s32 *)0x44002000 = cur_r[i] << 3;
        }
        vme_dma_load_c(0x0037142cU + (u32)i * 0x1a4U, 0, 0x69);
        jpeg_csc_helper_209b4();
        vme_cmd_18_sync();
        jpeg_csc_helper_209d0();
        vme_cmd_08();
    }
    me_vme_bus_disable();
    return 0;
}

/* @target 0x88334f98 0x1c8 atrac3_channel_weighting */
s32 atrac3_channel_weighting(u32 prev_idx, s32 cur_idx, u32 buf_a, u32 buf_b, s32 band) {
    s32 p0, p1, c0, c1;
    atrac3_fn_34b64(prev_idx, &p0, &p1);
    atrac3_fn_34b64((u32)cur_idx, &c0, &c1);

    s32 *pa = (s32 *)buf_a;
    s32 *pb = (s32 *)buf_b;
    s32 k;
    for (k = 7; k >= 0; k--) {
        s32 w0 = (8 - k) * p0 + k * c0;
        s32 w1 = (8 - k) * p1 + k * c1;
        s32 a = pa[k];
        s32 b = pb[k];
        s32 sum = (s32)(((s64)w0 * (s64)a) >> 3) + (s32)(((s64)w1 * (s64)b) >> 3);
        pa[k] = sum;
        pb[k] = a * 2 - sum;
    }

    me_vme_bus_enable();
    u32 ucode;
    if (cur_idx == 0) {
        *(volatile u32 *)0x44020000 = 2;
        ucode = 0x0037070cU + (u32)band * 0x1a4U;
    } else if (cur_idx == 1) {
        *(volatile u32 *)0x44020000 = 2;
        ucode = 0x00370d9cU + (u32)band * 0x1a4U;
    } else {
        ucode = 0x0037007cU + (u32)band * 0x1a4U;
    }
    vme_dma_load_c(ucode, 0, 0x69);
    jpeg_csc_helper_209b4();
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();
    vme_cmd_08();
    me_vme_bus_disable();
    return 0;
}

static void vme_zero_range(void *dst, u32 size, s32 is_2d) {
    *(volatile u32 *)0x44020000 = 0;
    me_dcache_writeback_range(dst, size);
    if (is_2d) vme_dma_2d_c(dst, 0x8000, size >> 2, 1, 0, 0, 0, 0xffff);
    else vme_dma_stride_c((u32)dst, 0x8000, size, 1, 0, 0, 0, 0xffff);
    jpeg_csc_helper_209b4();
    me_dcache_invalidate_range(dst, size);
}

/* @target 0x883351d8 0x350 atrac3_init_context */
void atrac3_init_context(u32 mode, u32 sr, s32 frame_sz, u32 *cfg, u32 *ctx) {
    if (mode == 0x11) frame_sz <<= 1;
    u32 nch = mode & 0x0fU;
    cfg[0] = sr;
    cfg[1] = nch;
    cfg[2] = mode;
    cfg[3] = 0;
    cfg[4] = (u32)frame_sz * nch;
    cfg[5] = 0;
    cfg[6] = 0x00369dd0U;
    cfg[7] = 0x00369cc8U;
    cfg[8] = (u32)ctx;
    cfg[9] = 0x0036ad50U;
    cfg[12] = 0;

    atrac3_clear_qmf_delay((s32)nch, (u8 *)ctx);
    atrac3_init_vlc_tables(cfg, (u8 *)ctx);
    cfg[8] = (u32)ctx;

    vme_zero_range(ctx, 0x380, 0);
    ctx[0x82] = (u32)cfg;
    vme_zero_range(ctx + 0x260, 0x200, 0);
    vme_zero_range(ctx + 0xae0, 0x800, 1);
    ctx[0xf77] = 0;

    u32 ch;
    for (ch = 0; ch < nch; ch++) {
        u32 *g0 = ctx + 0xe0 + ch * 0xc0;
        u32 *g1 = ctx + 0x140 + ch * 0xc0;
        ctx[ch] = (u32)g0;
        ctx[0xc3 + ch] = (u32)frame_sz;
        vme_zero_range(g0, 0x180, 0);
        g0[0] = (u32)g1;
        vme_zero_range(g1, 0x180, 0);
        g0[0x4d] = 0x0f;
        g0[0x4f] = 0x0f;
        g0[0x51] = 4;
        s32 i;
        for (i = 0; i < 4; i++) {
            g0[0x41 + i] = 3;
            g0[0x45 + i] = 3;
        }
    }
    for (ch = 0; ch < nch; ch++) {
        u32 *src = (u32 *)((u32 *)cfg[8])[ch];
        u32 *dst = (u32 *)src[0];
        s32 i;
        for (i = 0; i < 0x60; i++) dst[i] = src[i];
    }
}

/* @target 0x88335528 0x160 atrac3_init_vlc_tables */
void atrac3_init_vlc_tables(u32 *cfg, u8 *ctx) {
    u32 **p0 = (u32 **)(ctx + 0x3bb8);
    u32 **p1 = (u32 **)(ctx + 0x3bc0);
    p0[0] = (u32 *)(ctx + 0x3bc8);
    p0[1] = (u32 *)(ctx + 0x3c48);
    p1[0] = (u32 *)(ctx + 0x3cc8);
    p1[1] = (u32 *)(ctx + 0x3d48);
    cfg[10] = (u32)p0;
    cfg[11] = (u32)p1;
    atrac3_init_vlc_ptrs(ctx);

    s32 i, j;
    for (i = 0; i < 2; i++) {
        u32 *d = p0[i];
        for (j = 0; j < 8; j++, d += 4) {
            d[0] = ((const u32 *)0x00371c60)[i * 8 + j];
            d[1] = ((const u32 *)0x00371ce0)[i * 8 + j];
            d[2] = ((const u32 *)0x00371d20)[i * 8 + j];
        }
    }
    for (i = 0; i < 2; i++) {
        u32 *d = p1[i];
        for (j = 0; j < 8; j++, d += 4) {
            d[0] = ((const u32 *)0x00371ca0)[i * 8 + j];
            d[1] = ((const u32 *)0x00371ce0)[i * 8 + j];
            d[2] = ((const u32 *)0x00371d20)[i * 8 + j];
        }
    }
}

/* @target 0x88335688 0x104 atrac3_init_vlc_ptrs */
void atrac3_init_vlc_ptrs(u8 *ctx) {
    static const u32 tbls[14] = {
        0x00371d60U, 0x00371fa0U, 0x00371fe0U, 0x00372060U,
        0x00372160U, 0x00372360U, 0x00372760U, 0x00371ee0U,
        0x00372f60U, 0x00372fa0U, 0x00372fe0U, 0x00373060U,
        0x003730e0U, 0x003731e0U
    };
    static const u32 offs[14] = {
        0x3be4, 0x3bf4, 0x3c04, 0x3c14, 0x3c24, 0x3c34, 0x3c44,
        0x3c64, 0x3c74, 0x3c84, 0x3c94, 0x3ca4, 0x3cb4, 0x3cc4
    };
    s32 i;
    for (i = 0; i < 14; i++) {
        *(u32 *)(ctx + offs[i]) = tbls[i];
        *(u32 *)(ctx + offs[i] + 0x100) = tbls[i];
    }
}

/* @target 0x8833578c 0x1c0 atrac3_clear_qmf_delay */
void atrac3_clear_qmf_delay(s32 nch, u8 *ctx) {
    s32 ch, i;
    for (ch = 0; ch < nch; ch++) {
        for (i = 0; i < 4; i++) vme_zero_range(ctx + 0x3380 + ch * 0x200 + i * 0x80, 0x5c, 1);
    }
    for (ch = 0; ch < nch; ch++) {
        for (i = 0; i < 2; i++) vme_zero_range(ctx + 0x3780 + ch * 0x100 + i * 0x80, 0x5c, 1);
    }
    for (i = 0; i < 4; i++) vme_zero_range(ctx + 0x3980 + i * 0x80, 0x5c, 1);
}

/* @target 0x88335a1c 0x1a0 atrac3_vme_load_tables */
void atrac3_vme_load_tables(void) {
    vme_dma_load_a((const void *)0x0036aa90, 0x8100, 0x40); jpeg_csc_helper_209b4();
    vme_dma_load_a((const void *)0x0036ab90, 0x8900, 0x40); jpeg_csc_helper_209b4();
    vme_dma_load_a((const void *)0x0036ab90, 0x9100, 0x40); jpeg_csc_helper_209b4();
    vme_dma_load_a((const void *)0x0036aa90, 0x9900, 0x40); jpeg_csc_helper_209b4();
    vme_dma_load_a((const void *)0x00369e90, 0x8140, 0x80); jpeg_csc_helper_209b4();
    vme_dma_load_a((const void *)0x0036a090, 0x8940, 0x80); jpeg_csc_helper_209b4();
    vme_dma_load_a((const void *)0x0036a090, 0x9140, 0x80); jpeg_csc_helper_209b4();
    vme_dma_load_a((const void *)0x00369e90, 0x9940, 0x80); jpeg_csc_helper_209b4();
    vme_dma_load_a((const void *)0x0036a290, 0x81c0, 0x80); jpeg_csc_helper_209b4();
    vme_dma_load_a((const void *)0x0036a490, 0x89c0, 0x80); jpeg_csc_helper_209b4();
    vme_dma_load_a((const void *)0x0036a690, 0x91c0, 0x80); jpeg_csc_helper_209b4();
    vme_dma_load_a((const void *)0x0036a890, 0x99c0, 0x80); jpeg_csc_helper_209b4();
    vme_dma_load_a((const void *)0x0036b9c4, 0x8240, 0x100); jpeg_csc_helper_209b4();
    vme_dma_load_a((const void *)0x0036bdc4, 0x8a40, 0x100); jpeg_csc_helper_209b4();
}

/* @target 0x88336984 0x168 atrac3_vlc_decode_coeffs */
u32 atrac3_vlc_decode_coeffs(const s32 *vlc, s32 *out, s32 count, const u8 *bs, u32 *bitpos, u8 *su) {
    if (vlc[0] != 1) {
        *(u32 *)(*(u32 *)(su + 0x208) + 0x30) = 0x1c2;
        return 0x80004005U;
    }
    s32 bits = vlc[2];
    const s32 *tbl = (const s32 *)vlc[3];
    u32 pos = *bitpos;
    s32 *end = out + count;

    if (vlc[1] == 1) {
        while (out < end) {
            const u8 *p = bs + ((s32)pos >> 3);
            u32 code = ((((u32)p[0] << 8) | p[1]) << (pos & 7U) & 0xffffU) >> (16U - (u32)bits);
            const s32 *e = tbl + code * 2;
            *out++ = e[0];
            if (e[0] == 0x40) {
                *(u32 *)(*(u32 *)(su + 0x208) + 0x30) = 0x189;
                return 0x80004005U;
            }
            pos += (u32)e[1];
        }
        *bitpos = pos;
        return 0;
    }
    if (vlc[1] == 2) {
        while (out < end) {
            const u8 *p = bs + ((s32)pos >> 3);
            u32 code = ((((u32)p[0] << 8) | p[1]) << (pos & 7U) & 0xffffU) >> (16U - (u32)bits);
            const s32 *e = tbl + code * 3;
            out[0] = e[0];
            if (e[0] == 0x40) { *(u32 *)(*(u32 *)(su + 0x208) + 0x30) = 0x189; return 0x80004005U; }
            out[1] = e[1];
            out += 2;
            if (e[1] == 0x40) { *(u32 *)(*(u32 *)(su + 0x208) + 0x30) = 0x189; return 0x80004005U; }
            pos += (u32)e[2];
        }
        *bitpos = pos;
        return 0;
    }
    *(u32 *)(*(u32 *)(su + 0x208) + 0x30) = 0x1c2;
    return 0x80004005U;
}

/* @target 0x88336bec 0x1c0 atrac3_add_tonal_components */
void atrac3_add_tonal_components(u32 *su, u8 *ctx) {
    s32 n_comp = (s32)su[0xcd];
    s32 c;
    for (c = 0; c < n_comp; c++) {
        u32 pos = su[2 + c * 2];
        s32 n_coef = (s32)su[3 + c * 2] + 1;
        s32 *src = (s32 *)(ctx + 0x2b80 + c * 0x20);
        s32 k;
        for (k = 0; k < n_coef; k++) {
            if (pos < 0x400U) {
                volatile s32 *dst = atrac3_edram_coeff(pos);
                s32 v = *dst + *src++;
                if (v < -0x800000) v = -0x800000;
                if (v > 0x7fffff) v = 0x7fffff;
                *dst = v;
                pos++;
            }
        }
    }
}

/* @target 0x88336dac 0x1f4 atrac3_decode_channel_unit */
s32 atrac3_decode_channel_unit(const u8 *in, u32 *su, u32 dst_vme, u8 *ctx) {
    u32 *cfg = (u32 *)su[0x82];
    u32 size = cfg[4];
    s32 skip = 0;
    const u8 *src;

    if (su[0xce] == 1 && cfg[3] == 0) {
        /* Joint-stereo channel 2 is stored byte-reversed from the end of the frame */
        u8 *rev = ctx + 0x980;
        u32 i;
        for (i = 0; i < size; i++) rev[size - 1 - i] = in[i];
        src = rev;
        while (*src == 0xf8) { src++; skip++; }
        me_dcache_writeback_range((void *)src, size);
    } else {
        me_dcache_writeback_range((void *)in, size);
        src = in + cfg[5];
    }

    s32 bits_used = 0;
    if (atrac3_fn_35c0c(su, src, dst_vme, &bits_used, ctx) < 0) {
        return (s32)0x80004005;
    }

    s32 max_bytes;
    s32 total_bits;
    if (cfg[2] == 0x12 && cfg[3] == 0) {
        max_bytes = (s32)cfg[4];
        total_bits = skip + bits_used + (s32)cfg[5] * 8;
    } else {
        max_bytes = (s32)su[0xc3 + su[0xd0]];
        total_bits = bits_used;
    }

    if (total_bits > max_bytes * 8 + 16) {
        cfg[12] = 0x18b;
        return (s32)0x80004005;
    }

    s32 bytes_used = (bits_used + 7) >> 3;
    su[0xcf] = (u32)bytes_used;
    if (cfg[3] == 1 || cfg[2] == 0x12) {
        cfg[5] += (u32)bytes_used;
    } else {
        cfg[5] += su[0xc3 + su[0xd0]];
    }
    return 0;
}
