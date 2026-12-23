#include "me_types.h"

extern void me_memset_fast(void *dst, s32 val, u32 len);
extern u32  mpeg4_arena_alloc(u32 owner, u32 size, u32 arena);
extern void mpeg4_arena_free(u32 owner, u32 ptr, u32 arena);

extern void mpeg4_bs_skip_bits(u32 bs, u32 n);
extern void mpeg4_acdc_apply_ac_pred(u32 acdc, s16 *left_pred, s16 *top_pred);
extern void mpeg4_acdc_reset_block_pred(u32 acdc, s32 mb_x);
extern u32  mpeg4_acdc_dequant_dense(u32 acdc, s16 *block);
extern u32  mpeg4_acdc_dequant_sparse(u32 acdc, s16 *block, u32 mask);
extern void mpeg4_acdc_decode_dc_coeff(u32 acdc, u32 bs, s32 blk);
extern void mpeg4_acdc_decode_vlc_block(u32 acdc, u32 bs, s32 intra, s32 start_idx, u32 scan_tbl);
extern void mpeg4_mc_reset_frame(u32 mc);
extern void mpeg4_mc_reset_row(u32 mc);

extern const u32 g_mpeg4_rvlc_tbl_hi[128];
extern const u32 g_mpeg4_rvlc_tbl_lo[256];
extern const u32 g_mpeg4_rvlc_prefix_tbl[256];
extern const u32 g_mpeg4_rvlc_intra_tbl[128];
extern const u32 g_mpeg4_rvlc_inter_tbl[128];
extern const s32 g_mpeg4_vlc_max_level_intra[64];
extern const u32 g_mpeg4_block_mask_tbl[64];
extern const u32 g_mpeg4_scan_zigzag[64];
extern const u32 g_mpeg4_scan_horiz[64];
extern const u32 g_mpeg4_scan_vert[64];
extern const u32 g_mpeg4_dc_luma_hi_tbl[32];
extern const u32 g_mpeg4_dc_chroma_hi_tbl[64];
extern const u32 g_mpeg4_dc_lo_tbl[64];
extern const u32 g_mpeg4_vlc_hi_tbl[512];
extern const u32 g_mpeg4_vlc_lo_tbl[512];
extern const u32 g_mpeg4_idct_scale_tbl[64];
extern const u32 g_mpeg4_mv_vlc_hi_tbl[128];
extern const u32 g_mpeg4_mv_vlc_lo_tbl[96];

/* Forward declarations */
void mpeg4_acdc_free_rows(u32 *acdc);
void mpeg4_framebuf_free(u32 *fb);
void mpeg4_mc_free_rows(u32 *mc);
void mpeg4_idct_put_dc_only(s16 *block, u32 *dst, s32 stride);
void mpeg4_idct_put_8x8(s16 *block, u32 *dst, s32 stride, u32 mask);
void mpeg4_idct_add_8x8(s16 *block, u32 *dst, s32 stride, u32 mask);

static u32 clip_u8(s32 v)
{
    if ((u32)v <= 255U) { return (u32)v; }
    return (v < 0) ? 0U : 255U;
}

static s32 mul_hi16(s32 a, u32 c)
{
    return ((s32)c >> 16) * a + (((s32)((c & 0xffffU) * (u32)a)) >> 16);
}

static s32 mul_q16(s32 a, s32 k)
{
    return (a >> 16) * k + (((s32)(((u32)a & 0xffffU) * (u32)k)) >> 16);
}

/* @target 0x8835aef4 0x2d0 mpeg4_acdc_decode_rvlc_block */
void mpeg4_acdc_decode_rvlc_block(u32 acdc, u32 bs, s32 intra, s32 start_idx, u32 scan_tbl)
{
    s32 n = 0;
    s32 idx = start_idx - 1;
    u32 *levels = (u32 *)(acdc + 0x1684);
    u32 *pos = (u32 *)(acdc + 0x1784);
    const u32 *scan = (const u32 *)scan_tbl;

    for (;;) {
        u32 w = *(u32 *)(bs + 4);
        u32 run, level, last, nbits;
        s32 sign;

        if ((w >> 28) == 0) {
            if ((~w & 0x08080080U) != 0) {
                *(u32 *)(acdc + 0x1908) |= 0x10;
                return;
            }
            run = (w >> 20) & 0x3fU;
            last = (w >> 26) & 1U;
            level = (w >> 8) & 0x7ffU;
            sign = (s32)(w << 29) >> 31;
            nbits = 30;
        } else if ((s32)w < 0) {
            u32 entry = (w < 0x82000000U)
                ? g_mpeg4_rvlc_tbl_lo[(w >> 17) & 0xffU]
                : g_mpeg4_rvlc_tbl_hi[(w >> 24) & 0x7fU];
            if (entry == 0) {
                *(u32 *)(acdc + 0x1908) |= 0x20;
                return;
            }
            nbits = entry & 0x3fU;
            if (intra == 0) { entry <<= 12; }
            run = (entry >> 24) & 0x3fU;
            level = (entry >> 19) & 0x1fU;
            last = (entry >> 30) & 1U;
            sign = (s32)(w << ((nbits - 1U) & 31)) >> 31;
        } else {
            u32 p0 = g_mpeg4_rvlc_prefix_tbl[(w >> 24) & 0x7fU];
            u32 p1 = g_mpeg4_rvlc_prefix_tbl[(w >> 17) & 0x7fU] >> ((p0 & 3U) << 3);
            s32 c0 = (s32)((p0 >> 16) & 0xffU) + (s32)((p1 >> 16) & 0xffU);
            s32 c1 = (s32)((p0 >> 8) & 0xffU) + (s32)((p1 >> 8) & 0xffU);
            const u32 *tbl = (intra == 0) ? g_mpeg4_rvlc_inter_tbl : g_mpeg4_rvlc_intra_tbl;
            u32 entry = tbl[c0 * 12 + c1];
            u32 v;
            nbits = (u32)(c0 + c1 + 5);
            sign = (s32)(w << ((u32)(c0 + c1 + 4) & 31)) >> 31;
            if (entry == 0) {
                *(u32 *)(acdc + 0x1908) |= 0x20;
                return;
            }
            v = entry >> (((1U - ((w >> ((33U - nbits) & 31)) & 1U)) * 12U + 7U) & 31);
            run = (v >> 5) & 0x3fU;
            last = (v >> 11) & 1U;
            level = v & 0x1fU;
        }
        idx += (s32)run + 1;
        if (idx > 63) {
            *(u32 *)(acdc + 0x1908) |= 0x40;
            return;
        }
        levels[n] = level * 2U - (u32)sign;
        pos[n] = scan[idx];
        n++;
        mpeg4_bs_skip_bits(bs, nbits);
        if (last != 0) {
            *(s32 *)(acdc + 0x18f0) = n;
            return;
        }
    }
}

/* @target 0x8835b1c4 0x1e0 mpeg4_acdc_decode_vlc_dc_block */
u32 mpeg4_acdc_decode_vlc_dc_block(u32 acdc, u32 bs)
{
    u32 w = *(u32 *)(bs + 4);
    s32 esc = 0;
    u32 entry, last, level, sign;

    *(u32 *)(acdc + 0x18f4) = 0;
    *(u32 *)(acdc + 0x18f0) = 0;
    if ((w >> 25) == 3) {
        u32 mode = (w >> 23) & 3U;
        if (mode == 2) { return 0; }
        if (mode < 2) {
            w <<= 8;
            esc = 8;
        } else {
            if ((~w & 0x8004U) != 0) {
                *(u32 *)(acdc + 0x1908) |= 0x10;
                return 1;
            }
            if (((w >> 16) & 0x3fU) != 0) { return 0; }
            mpeg4_bs_skip_bits(bs, 30);
            *(s32 *)(acdc + 0x18f4) = (s32)(w << 17) >> 20;
            return (w >> 22) & 1U;
        }
    }
    entry = (w < 0x08800000U)
        ? *(u32 *)(acdc + 0xe84 + (w >> 20) * 4)
        : *(u32 *)(acdc + 0x684 + (w >> 23) * 4);
    if (entry == 0) {
        *(u32 *)(acdc + 0x1908) |= 0x20;
        return 1;
    }
    if (((entry >> 24) & 0x3fU) != 0) { return 0; }
    last = (entry >> 30) & 1U;
    level = (entry >> 19) & 0x1fU;
    if (esc != 0) {
        level += (u32)g_mpeg4_vlc_max_level_intra[last * 32];
    }
    sign = (u32)((s32)(w << (entry & 31)) >> 31);
    *(u32 *)(acdc + 0x18f4) = (level ^ sign) - sign;
    mpeg4_bs_skip_bits(bs, (entry & 0x3fU) + (u32)esc + 1U);
    return last;
}

/* @target 0x8835b3a4 0x244 mpeg4_acdc_decode_rvlc_dc_block */
u32 mpeg4_acdc_decode_rvlc_dc_block(u32 acdc, u32 bs)
{
    u32 w = *(u32 *)(bs + 4);
    u32 level, last, nbits, sign;

    *(u32 *)(acdc + 0x18f4) = 0;
    *(u32 *)(acdc + 0x18f0) = 0;
    if ((w >> 28) == 0) {
        if ((~w & 0x08080080U) != 0) {
            *(u32 *)(acdc + 0x1908) |= 0x10;
            return 1;
        }
        if (((w >> 20) & 0x3fU) != 0) { return 0; }
        last = (w >> 26) & 1U;
        sign = (u32)((s32)(w << 29) >> 31);
        level = (w >> 8) & 0x7ffU;
        nbits = 30;
    } else if ((s32)w < 0) {
        u32 entry = (w < 0x82000000U)
            ? g_mpeg4_rvlc_tbl_lo[(w >> 17) & 0xffU]
            : g_mpeg4_rvlc_tbl_hi[(w >> 24) & 0x7fU];
        if (entry == 0) {
            *(u32 *)(acdc + 0x1908) |= 0x20;
            return 1;
        }
        nbits = entry & 0x3fU;
        if (((entry >> 24) & 0x3fU) != 0) { return 0; }
        level = (entry >> 19) & 0x1fU;
        last = (entry >> 30) & 1U;
        sign = (u32)((s32)(w << ((nbits - 1U) & 31)) >> 31);
    } else {
        u32 p0 = g_mpeg4_rvlc_prefix_tbl[(w >> 24) & 0x7fU];
        u32 p1 = g_mpeg4_rvlc_prefix_tbl[(w >> 17) & 0x7fU] >> ((p0 & 3U) << 3);
        s32 c0 = (s32)((p0 >> 16) & 0xffU) + (s32)((p1 >> 16) & 0xffU);
        s32 c1 = (s32)((p0 >> 8) & 0xffU) + (s32)((p1 >> 8) & 0xffU);
        u32 entry = g_mpeg4_rvlc_intra_tbl[c0 * 12 + c1];
        u32 v;
        nbits = (u32)(c0 + c1 + 5);
        sign = (u32)((s32)(w << ((u32)(c0 + c1 + 4) & 31)) >> 31);
        if (entry == 0) {
            *(u32 *)(acdc + 0x1908) |= 0x20;
            return 1;
        }
        v = entry >> (((1U - ((w >> ((33U - nbits) & 31)) & 1U)) * 12U + 7U) & 31);
        if (((v >> 5) & 0x3fU) != 0) { return 0; }
        last = (v >> 11) & 1U;
        level = v & 0x1fU;
    }
    *(u32 *)(acdc + 0x18f4) = (level ^ sign) - sign;
    mpeg4_bs_skip_bits(bs, nbits);
    return last;
}

/* @target 0x8835b7cc 0x1e4 mpeg4_acdc_init */
void mpeg4_acdc_init(u32 *acdc, u32 arena)
{
    s32 i;

    acdc[0] = arena;
    acdc[0x63f] = 1;
    acdc[0x642] = 0;
    acdc[0x628] = 0; acdc[0x629] = 0; acdc[0x62a] = 0; acdc[0x62b] = 0;
    acdc[0x623] = 0; acdc[0x624] = 0;
    acdc[0x63c] = 0; acdc[0x63d] = 0; acdc[0x63e] = 0;
    acdc[0x640] = 0; acdc[0x641] = 0;
    acdc[0x621] = 0; acdc[0x622] = 0;
    *(u16 *)(acdc + 0x627) = 0;
    *(u16 *)((u8 *)acdc + 0x189e) = 0;

    for (i = 0; i < 0x40; i++)  { acdc[1 + i]     = g_mpeg4_block_mask_tbl[i]; }
    for (i = 0; i < 0x40; i++)  { acdc[0x41 + i]  = g_mpeg4_scan_zigzag[i]; }
    for (i = 0; i < 0x40; i++)  { acdc[0x81 + i]  = g_mpeg4_scan_horiz[i]; }
    for (i = 0; i < 0x40; i++)  { acdc[0xc1 + i]  = g_mpeg4_scan_vert[i]; }
    for (i = 0; i < 0x20; i++)  { acdc[0x101 + i] = g_mpeg4_dc_luma_hi_tbl[i]; }
    for (i = 0; i < 0x40; i++)  { acdc[0x121 + i] = g_mpeg4_dc_chroma_hi_tbl[i]; }
    for (i = 0; i < 0x40; i++)  { acdc[0x161 + i] = g_mpeg4_dc_lo_tbl[i]; }
    for (i = 0; i < 0x200; i++) { acdc[0x1a1 + i] = g_mpeg4_vlc_hi_tbl[i]; }
    for (i = 0; i < 0x200; i++) { acdc[0x3a1 + i] = g_mpeg4_vlc_lo_tbl[i]; }
}

/* @target 0x8835b9b0 0x1c mpeg4_acdc_destroy_alt */
void mpeg4_acdc_destroy_alt(u32 *acdc)
{
    mpeg4_acdc_free_rows(acdc);
}

/* @target 0x8835b9cc 0x1c mpeg4_acdc_destroy */
void mpeg4_acdc_destroy(u32 *acdc)
{
    mpeg4_acdc_free_rows(acdc);
}

/* @target 0x8835b9e8 0x50 mpeg4_acdc_free_rows */
void mpeg4_acdc_free_rows(u32 *acdc)
{
    if (acdc[0x628] != 0) {
        mpeg4_arena_free((u32)acdc, acdc[0x628], acdc[0]);
        acdc[0x628] = 0;
    }
    acdc[0x624] = 0;
    acdc[0x629] = 0;
    acdc[0x62a] = 0;
    acdc[0x62b] = 0;
    acdc[0x623] = 0;
}

/* @target 0x8835ba38 0xdc mpeg4_acdc_alloc_rows */
u32 mpeg4_acdc_alloc_rows(u32 *acdc, s32 mb_w)
{
    if ((s32)acdc[0x624] < mb_w) {
        u32 p, aligned;
        acdc[0x623] = (u32)mb_w;
        acdc[0x624] = (u32)mb_w;
        if (acdc[0x628] != 0) {
            mpeg4_arena_free((u32)acdc, acdc[0x628], acdc[0]);
            acdc[0x628] = 0;
        }
        p = mpeg4_arena_alloc((u32)acdc, (u32)(mb_w * 0x40 + 0x40), acdc[0]);
        acdc[0x628] = p;
        if (p == 0) {
            acdc[0x642] |= 0x81000000U;
            return acdc[0x642];
        }
        aligned = (p + 0x1fU) & 0xffffffe0U;
        acdc[0x629] = aligned;
        acdc[0x62a] = aligned + (u32)(mb_w * 0x20);
        acdc[0x62b] = aligned + (u32)(mb_w * 0x30);
    } else if ((s32)acdc[0x623] != mb_w) {
        acdc[0x623] = (u32)mb_w;
    }
    return 0;
}

/* @target 0x8835bb14 0x8 mpeg4_acdc_set_rvlc */
void mpeg4_acdc_set_rvlc(u32 acdc, u32 rvlc)
{
    *(u32 *)(acdc + 0x1904) = rvlc;
}

/* @target 0x8835bb1c 0x48 mpeg4_acdc_get_luma_dc_scaler */
s32 mpeg4_acdc_get_luma_dc_scaler(u32 acdc, s32 qp)
{
    if (qp >= 25) { return qp * 2 - 16; }
    if (qp >= 9)  { return qp + 8; }
    if (qp >= 5)  { return qp << 1; }
    if (qp >= 1)  { return 8; }
    *(u32 *)(acdc + 0x1908) |= 0x4000;
    return 1;
}

/* @target 0x8835bb64 0x3c mpeg4_acdc_get_chroma_dc_scaler */
s32 mpeg4_acdc_get_chroma_dc_scaler(u32 acdc, s32 qp)
{
    if (qp >= 25) { return qp - 6; }
    if (qp >= 5)  { return (qp + 13) >> 1; }
    if (qp >= 1)  { return 8; }
    *(u32 *)(acdc + 0x1908) |= 0x4000;
    return 1;
}

/* @target 0x8835bba0 0x9c mpeg4_acdc_predict_dc */
void mpeg4_acdc_predict_dc(u32 acdc, s32 dc_scaler, s32 diag_dc, s16 *left_dc, s16 *top_dc)
{
    s32 l = (s32)*left_dc;
    s32 t = (s32)*top_dc;
    s32 dl = l - diag_dc;
    s32 dt = t - diag_dc;
    s32 pred;

    if (dl < 0) { dl = -dl; }
    if (dt < 0) { dt = -dt; }
    if (dl < dt) {
        *(u32 *)(acdc + 0x18f8) = 2;
        pred = t;
    } else {
        *(u32 *)(acdc + 0x18f8) = 1;
        pred = l;
    }
    pred = ((pred * 2 + dc_scaler) / (dc_scaler << 1) + *(s32 *)(acdc + 0x18f4)) * dc_scaler;
    if (pred < -0x800) { pred = -0x800; }
    if (pred >  0x7ff) { pred =  0x7ff; }
    *left_dc = (s16)pred;
    *top_dc = (s16)pred;
    *(s32 *)(acdc + 0x18f4) = pred;
}

/* @target 0x8835bc3c 0x10 mpeg4_acdc_apply_ac_pred_flag */
void mpeg4_acdc_apply_ac_pred_flag(u32 acdc, s32 ac_pred)
{
    if (ac_pred == 0) {
        *(u32 *)(acdc + 0x18f8) = 0;
    }
}

/* @target 0x8835bc4c 0xda0 mpeg4_acdc_decode_intra_mb */
u32 mpeg4_acdc_decode_intra_mb(u32 acdc, u32 bs, s16 *coeff, u32 *mask_out,
                               s32 qp, s32 use_dc_vlc, u32 cbp, s32 ac_pred, s32 mb_x)
{
    s32 b;
    s32 dc_sc_l = mpeg4_acdc_get_luma_dc_scaler(acdc, qp);
    s32 dc_sc_c = mpeg4_acdc_get_chroma_dc_scaler(acdc, qp);
    static const u32 cbp_bit[6]  = { 0x800, 0x400, 0x200, 0x100, 0x80, 0x40 };
    static const u32 left_off[6] = { 0x18b0, 0x18b0, 0x18c0, 0x18c0, 0x18d0, 0x18e0 };
    static const u32 diag_off[6] = { 0x1894, 0x1896, 0x1898, 0x189a, 0x189c, 0x189e };

    *(s32 *)(acdc + 0x18fc) = qp;
    for (b = 0; b < 6; b++) {
        s16 *left = (s16 *)(acdc + left_off[b]);
        s16 *top;
        s32 diag = *(s16 *)(acdc + diag_off[b]);
        s32 sc = (b < 4) ? dc_sc_l : dc_sc_c;
        s32 n;

        if (b == 0) {
            top = (s16 *)(*(u32 *)(acdc + 0x18a4) + mb_x * 0x20);
            *(u16 *)(acdc + 0x1896) = (u16)top[0];
            *(u16 *)(acdc + 0x1898) = (u16)left[0];
        } else if (b == 1) {
            top = (s16 *)(*(u32 *)(acdc + 0x18a4) + mb_x * 0x20 + 0x10);
            *(u16 *)(acdc + 0x1894) = (u16)top[0];
        } else if (b == 2) {
            top = (s16 *)(*(u32 *)(acdc + 0x18a4) + mb_x * 0x20);
            *(u16 *)(acdc + 0x189a) = (u16)top[0];
        } else if (b == 3) {
            top = (s16 *)(*(u32 *)(acdc + 0x18a4) + mb_x * 0x20 + 0x10);
        } else if (b == 4) {
            top = (s16 *)(*(u32 *)(acdc + 0x18a8) + mb_x * 0x10);
            *(u16 *)(acdc + 0x189c) = (u16)top[0];
        } else {
            top = (s16 *)(*(u32 *)(acdc + 0x18ac) + mb_x * 0x10);
            *(u16 *)(acdc + 0x189e) = (u16)top[0];
        }

        if (use_dc_vlc == 0) {
            if ((cbp & cbp_bit[b]) == 0) {
                *(u32 *)(acdc + 0x18f0) = 0;
                *(u32 *)(acdc + 0x18f4) = 0;
                mpeg4_acdc_predict_dc(acdc, sc, diag, left, top);
                mpeg4_acdc_apply_ac_pred_flag(acdc, ac_pred);
            } else {
                u32 last = mpeg4_acdc_decode_vlc_dc_block(acdc, bs);
                s32 has_dc = (*(s32 *)(acdc + 0x18f4) != 0);
                mpeg4_acdc_predict_dc(acdc, sc, diag, left, top);
                mpeg4_acdc_apply_ac_pred_flag(acdc, ac_pred);
                if (last == 0) {
                    mpeg4_acdc_decode_vlc_block(acdc, bs, 1, has_dc,
                        acdc + *(u32 *)(acdc + 0x18f8) * 0x100 + 0x104);
                }
            }
        } else {
            *(u32 *)(acdc + 0x18f0) = 0;
            mpeg4_acdc_decode_dc_coeff(acdc, bs, b);
            mpeg4_acdc_predict_dc(acdc, sc, diag, left, top);
            mpeg4_acdc_apply_ac_pred_flag(acdc, ac_pred);
            if ((cbp & cbp_bit[b]) != 0) {
                mpeg4_acdc_decode_vlc_block(acdc, bs, 1, 1,
                    acdc + *(u32 *)(acdc + 0x18f8) * 0x100 + 0x104);
            }
        }
        mpeg4_acdc_apply_ac_pred(acdc, left, top);
        n = *(s32 *)(acdc + 0x18f0);
        coeff[b * 64] = (s16)*(s32 *)(acdc + 0x18f4);
        if (n == 0) {
            mask_out[b] = *(u32 *)(acdc + 4);
        } else if (n < 9) {
            mask_out[b] = mpeg4_acdc_dequant_sparse(acdc, coeff + b * 64, *(u32 *)(acdc + 4));
        } else {
            mask_out[b] = mpeg4_acdc_dequant_dense(acdc, coeff + b * 64);
        }
    }
    return *(u32 *)(acdc + 0x1908);
}

/* @target 0x8835c9ec 0x2c0 mpeg4_acdc_decode_inter_mb */
u32 mpeg4_acdc_decode_inter_mb(u32 acdc, u32 bs, s16 *coeff, u32 *mask_out, s32 qp, u32 cbp, s32 mb_x)
{
    s32 b;
    static const u32 cbp_bit[6] = { 0x800, 0x400, 0x200, 0x100, 0x80, 0x40 };

    *(s32 *)(acdc + 0x18fc) = qp;
    for (b = 0; b < 6; b++) {
        if ((cbp & cbp_bit[b]) != 0) {
            s32 n;
            mpeg4_acdc_decode_vlc_block(acdc, bs, 0, 0, acdc + 0x104);
            n = *(s32 *)(acdc + 0x18f0);
            if (n == 0) {
                mask_out[b] = 0;
            } else if (n < 9) {
                mask_out[b] = mpeg4_acdc_dequant_sparse(acdc, coeff + b * 64, 0);
            } else {
                mask_out[b] = mpeg4_acdc_dequant_dense(acdc, coeff + b * 64);
            }
        }
    }
    mpeg4_acdc_reset_block_pred(acdc, mb_x);
    return *(u32 *)(acdc + 0x1908);
}

/* @target 0x8835ccac 0x244 mpeg4_copy_mb_from_ref */
void mpeg4_copy_mb_from_ref(u32 dst_fb, u32 src_fb, s32 x, s32 y)
{
    s32 sy = *(s32 *)(dst_fb + 0x34) >> 2;
    u32 *d = (u32 *)(*(u32 *)(dst_fb + 8) + (u32)(y * *(s32 *)(dst_fb + 0x34) + x));
    u32 *s = (u32 *)(*(u32 *)(src_fb + 8) + (u32)(y * *(s32 *)(src_fb + 0x34) + x));
    s32 i, sc;

    for (i = 0; i < 16; i++) {
        d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = s[3];
        d += sy; s += sy;
    }
    x >>= 1; y >>= 1;
    sc = *(s32 *)(dst_fb + 0x3c) >> 2;
    d = (u32 *)(*(u32 *)(dst_fb + 0xc) + (u32)(y * *(s32 *)(dst_fb + 0x3c) + x));
    s = (u32 *)(*(u32 *)(src_fb + 0xc) + (u32)(y * *(s32 *)(src_fb + 0x3c) + x));
    for (i = 0; i < 8; i++) {
        d[0] = s[0]; d[1] = s[1];
        d += sc; s += sc;
    }
    d = (u32 *)(*(u32 *)(dst_fb + 0x10) + (u32)(y * *(s32 *)(dst_fb + 0x3c) + x));
    s = (u32 *)(*(u32 *)(src_fb + 0x10) + (u32)(y * *(s32 *)(src_fb + 0x3c) + x));
    for (i = 0; i < 8; i++) {
        d[0] = s[0]; d[1] = s[1];
        d += sc; s += sc;
    }
}

/* @target 0x8835cef0 0xbc mpeg4_idct_put_dc_only */
void mpeg4_idct_put_dc_only(s16 *block, u32 *dst, s32 stride)
{
    s32 dc = (s32)block[0] * 0x8000 + 0x20000;
    u32 px = clip_u8(dc >> 18);
    u32 w = px | (px << 8) | (px << 16) | (px << 24);
    s32 st = stride >> 2;
    s32 i;

    block[0] = 0;
    for (i = 0; i < 8; i++) {
        dst[0] = w; dst[1] = w;
        dst += st;
    }
}

static void idct_1d_row_core(const s32 *in, s32 *out)
{
    s32 t0, t1, t2, t3, t4, t5, t6, t7;
    s32 x0, x1, x2, x3, x4, x5, x6, x7;
    s32 tmp0, tmp1, tmp2, tmp3;

    t0 = in[1] - in[7] * 4;
    t1 = in[1] + in[7] * 4;
    t2 = in[5] * 2 + in[3];
    t3 = (in[5] * 2 - in[3]) - t0;
    tmp0 = t0 + mul_q16(t0, 0x6a0a);
    t4 = tmp0 - t3;
    t5 = tmp0 + t3;
    tmp1 = in[2] - in[6] * 2;
    tmp2 = mul_q16(tmp1, 0x5a82);
    t6 = tmp2 * 2;
    t7 = in[2] + in[6] * 2 + t6;

    x0 = in[0] + in[4];
    x1 = in[0] - in[4];
    tmp3 = mul_q16(t4, 0x61f8);
    x2 = t1 + t2 + tmp3;
    x3 = mul_q16(t1 - t2, 0x5a82) * 2;
    x4 = mul_q16(t5, 0x7642);
    x5 = x4 * 2;
    x6 = tmp3 + x3;
    x7 = x3 + x5;

    out[0] = (x0 + t7) + x2;
    out[1] = (x1 + t6) + x6;
    out[2] = (x1 - t6) + x7;
    out[3] = (x0 - t7) + x5;
    out[4] = (x0 - t7) - x5;
    out[5] = (x1 - t6) - x7;
    out[6] = (x1 + t6) - x6;
    out[7] = (x0 + t7) - x2;
}

static void idct_8x8_2d(s16 *block, s32 out[64])
{
    s32 tmp[64];
    s32 r, c;

    for (c = 0; c < 8; c++) {
        s32 col_in[8], col_out[8];
        for (r = 0; r < 8; r++) {
            col_in[r] = mul_hi16(-(s32)block[r * 8 + c], g_mpeg4_idct_scale_tbl[r * 8 + c]);
            block[r * 8 + c] = 0;
        }
        if (c == 0) { col_in[0] += 0x20000; }
        idct_1d_row_core(col_in, col_out);
        for (r = 0; r < 8; r++) {
            tmp[r * 8 + c] = col_out[r];
        }
    }
    for (r = 0; r < 8; r++) {
        idct_1d_row_core(&tmp[r * 8], &out[r * 8]);
    }
}

/* @target 0x8835cfac 0x20c4 mpeg4_idct_put_8x8 */
void mpeg4_idct_put_8x8(s16 *block, u32 *dst, s32 stride, u32 mask)
{
    s32 out[64];
    s32 st = stride >> 2;
    s32 r;

    if (mask == 1) {
        mpeg4_idct_put_dc_only(block, dst, stride);
        return;
    }
    idct_8x8_2d(block, out);
    for (r = 0; r < 8; r++) {
        u32 p0 = clip_u8(out[r * 8 + 0] >> 18);
        u32 p1 = clip_u8(out[r * 8 + 1] >> 18);
        u32 p2 = clip_u8(out[r * 8 + 2] >> 18);
        u32 p3 = clip_u8(out[r * 8 + 3] >> 18);
        u32 p4 = clip_u8(out[r * 8 + 4] >> 18);
        u32 p5 = clip_u8(out[r * 8 + 5] >> 18);
        u32 p6 = clip_u8(out[r * 8 + 6] >> 18);
        u32 p7 = clip_u8(out[r * 8 + 7] >> 18);
        dst[0] = p0 | (p1 << 8) | (p2 << 16) | (p3 << 24);
        dst[1] = p4 | (p5 << 8) | (p6 << 16) | (p7 << 24);
        dst += st;
    }
}

/* @target 0x8835f070 0x2474 mpeg4_idct_add_8x8 */
void mpeg4_idct_add_8x8(s16 *block, u32 *dst, s32 stride, u32 mask)
{
    s32 out[64];
    s32 st = stride >> 2;
    s32 r;

    if (mask == 1) {
        s32 dc = ((s32)block[0] * 0x8000 + 0x20000) >> 18;
        block[0] = 0;
        for (r = 0; r < 8; r++) {
            u32 w0 = dst[0], w1 = dst[1];
            u32 p0 = clip_u8(dc + (s32)(w0 & 0xffU));
            u32 p1 = clip_u8(dc + (s32)((w0 >> 8) & 0xffU));
            u32 p2 = clip_u8(dc + (s32)((w0 >> 16) & 0xffU));
            u32 p3 = clip_u8(dc + (s32)(w0 >> 24));
            u32 p4 = clip_u8(dc + (s32)(w1 & 0xffU));
            u32 p5 = clip_u8(dc + (s32)((w1 >> 8) & 0xffU));
            u32 p6 = clip_u8(dc + (s32)((w1 >> 16) & 0xffU));
            u32 p7 = clip_u8(dc + (s32)(w1 >> 24));
            dst[0] = p0 | (p1 << 8) | (p2 << 16) | (p3 << 24);
            dst[1] = p4 | (p5 << 8) | (p6 << 16) | (p7 << 24);
            dst += st;
        }
        return;
    }
    idct_8x8_2d(block, out);
    for (r = 0; r < 8; r++) {
        u32 w0 = dst[0], w1 = dst[1];
        u32 p0 = clip_u8((out[r * 8 + 0] >> 18) + (s32)(w0 & 0xffU));
        u32 p1 = clip_u8((out[r * 8 + 1] >> 18) + (s32)((w0 >> 8) & 0xffU));
        u32 p2 = clip_u8((out[r * 8 + 2] >> 18) + (s32)((w0 >> 16) & 0xffU));
        u32 p3 = clip_u8((out[r * 8 + 3] >> 18) + (s32)(w0 >> 24));
        u32 p4 = clip_u8((out[r * 8 + 4] >> 18) + (s32)(w1 & 0xffU));
        u32 p5 = clip_u8((out[r * 8 + 5] >> 18) + (s32)((w1 >> 8) & 0xffU));
        u32 p6 = clip_u8((out[r * 8 + 6] >> 18) + (s32)((w1 >> 16) & 0xffU));
        u32 p7 = clip_u8((out[r * 8 + 7] >> 18) + (s32)(w1 >> 24));
        dst[0] = p0 | (p1 << 8) | (p2 << 16) | (p3 << 24);
        dst[1] = p4 | (p5 << 8) | (p6 << 16) | (p7 << 24);
        dst += st;
    }
}

/* @target 0x883614e4 0x484 mpeg4_pad_frame_edges */
void mpeg4_pad_frame_edges(u32 fb)
{
    u8 *py = *(u8 **)(fb + 8);
    u8 *pu = *(u8 **)(fb + 0xc);
    u8 *pv = *(u8 **)(fb + 0x10);
    s32 w_y = *(s32 *)(fb + 0x14), h_y = *(s32 *)(fb + 0x18), st_y = *(s32 *)(fb + 0x34);
    s32 w_c = *(s32 *)(fb + 0x1c), h_c = *(s32 *)(fb + 0x20), st_c = *(s32 *)(fb + 0x3c);
    s32 r, c, k;
    u32 *top_src, *bot_src;

    for (r = 0; r < h_y; r++) {
        u8 *row = py + r * st_y;
        u32 lv = (u32)row[0] * 0x01010101U;
        u32 rv = (u32)row[w_y - 1] * 0x01010101U;
        for (k = 1; k <= 4; k++) { ((u32 *)row)[-k] = lv; }
        for (k = 0; k < 4; k++)  { ((u32 *)(row + w_y))[k] = rv; }
    }
    for (r = 0; r < h_c; r++) {
        u8 *ru = pu + r * st_c, *rvp = pv + r * st_c;
        u32 lu = (u32)ru[0] * 0x01010101U, rru = (u32)ru[w_c - 1] * 0x01010101U;
        u32 lv = (u32)rvp[0] * 0x01010101U, rrv = (u32)rvp[w_c - 1] * 0x01010101U;
        ((u32 *)ru)[-1] = lu; ((u32 *)ru)[-2] = lu;
        ((u32 *)(ru + w_c))[0] = rru; ((u32 *)(ru + w_c))[1] = rru;
        ((u32 *)rvp)[-1] = lv; ((u32 *)rvp)[-2] = lv;
        ((u32 *)(rvp + w_c))[0] = rrv; ((u32 *)(rvp + w_c))[1] = rrv;
    }

    top_src = (u32 *)(py - 16);
    bot_src = (u32 *)(py + st_y * (h_y - 1) - 16);
    for (c = 0; c < (st_y >> 2); c++) {
        for (k = 1; k <= 16; k++) {
            top_src[c - k * (st_y >> 2)] = top_src[c];
            bot_src[c + k * (st_y >> 2)] = bot_src[c];
        }
    }
    top_src = (u32 *)(pu - 8);
    bot_src = (u32 *)(pu + st_c * (h_c - 1) - 8);
    for (c = 0; c < (st_c >> 2); c++) {
        for (k = 1; k <= 8; k++) {
            top_src[c - k * (st_c >> 2)] = top_src[c];
            bot_src[c + k * (st_c >> 2)] = bot_src[c];
        }
    }
    top_src = (u32 *)(pv - 8);
    bot_src = (u32 *)(pv + st_c * (h_c - 1) - 8);
    for (c = 0; c < (st_c >> 2); c++) {
        for (k = 1; k <= 8; k++) {
            top_src[c - k * (st_c >> 2)] = top_src[c];
            bot_src[c + k * (st_c >> 2)] = bot_src[c];
        }
    }
}

/* @target 0x88361968 0x70 mpeg4_framebuf_init */
void mpeg4_framebuf_init(u32 *fb, u32 arena)
{
    s32 i;
    for (i = 0; i < 0x1a; i++) {
        fb[i] = 0;
    }
    fb[0] = arena;
    fb[0x11] = 1;
}

/* @target 0x88361a48 0x1c mpeg4_framebuf_destroy */
void mpeg4_framebuf_destroy(u32 *fb)
{
    mpeg4_framebuf_free(fb);
}

/* @target 0x88361a64 0x1c mpeg4_framebuf_destroy_alt */
void mpeg4_framebuf_destroy_alt(u32 *fb)
{
    mpeg4_framebuf_free(fb);
}

/* @target 0x88361a80 0x84 mpeg4_framebuf_free */
void mpeg4_framebuf_free(u32 *fb)
{
    s32 i;
    if (fb[1] != 0) {
        mpeg4_arena_free((u32)fb, fb[1], fb[0]);
        fb[1] = 0;
    }
    for (i = 2; i <= 0x10; i++) { fb[i] = 0; }
    fb[0x12] = 0;
    fb[0x13] = 0;
    fb[0x14] = 0;
}

/* @target 0x88361b04 0x220 mpeg4_framebuf_alloc */
u32 mpeg4_framebuf_alloc(u32 *fb, u32 w, u32 h, u32 pad)
{
    u32 stride_y = w + pad * 2;
    u32 height_y = h + pad * 2;
    u32 chroma_sz, p;
    void *py_buf, *pu_buf, *pv_buf;

    if ((stride_y & 0x7fU) == 0x70U) {
        stride_y += 16;
    }
    if (w == fb[5] && h == fb[6] && stride_y == fb[0xd] && height_y == fb[0xe]) {
        return 0;
    }
    mpeg4_framebuf_free(fb);
    chroma_sz = (stride_y >> 1) * (height_y >> 1);
    fb[5] = w;          fb[6] = h;
    fb[7] = w >> 1;     fb[8] = h >> 1;
    fb[9] = pad;        fb[10] = pad;
    fb[0xb] = pad >> 1; fb[0xc] = pad >> 1;
    fb[0xd] = stride_y; fb[0xe] = height_y;
    fb[0xf] = stride_y >> 1;
    fb[0x10] = height_y >> 1;
    p = mpeg4_arena_alloc((u32)fb, stride_y * height_y + chroma_sz * 2 + 0xc0, fb[0]);
    fb[1] = p;
    if (p == 0) {
        fb[0x19] |= 0x81000000U;
        return fb[0x19];
    }
    if (fb[0x19] != 0) {
        mpeg4_framebuf_free(fb);
        return fb[0x19];
    }
    py_buf = (void *)((p + 0x3fU) & 0xffffffc0U);
    pu_buf = (void *)((((u32)py_buf + stride_y * height_y + 0x3fU) & 0xffffffc0U) + 8U);
    pv_buf = (void *)((((u32)pu_buf + chroma_sz + 0x3fU) & 0xffffffc0U) + 8U);
    fb[2] = (u32)py_buf + pad + pad * fb[0xd];
    fb[3] = (u32)pu_buf + ((pad * fb[0xf] + pad) >> 1);
    fb[4] = (u32)pv_buf + ((pad * fb[0xf] + pad) >> 1);
    me_memset_fast(py_buf, 0,    fb[0xd] * fb[0xe]);
    me_memset_fast(pu_buf, 0x80, fb[0xf] * fb[0x10]);
    me_memset_fast(pv_buf, 0x80, fb[0xf] * fb[0x10]);
    return 0;
}

/* @target 0x88361d24 0x124 mpeg4_idct_put_mb */
void mpeg4_idct_put_mb(u32 fb, u32 coeff, s32 x, s32 y, const u32 *masks)
{
    s32 sy = *(s32 *)(fb + 0x34);
    s32 sc = *(s32 *)(fb + 0x3c);
    u32 py = *(u32 *)(fb + 8) + (u32)(y * sy + x);

    mpeg4_idct_put_8x8((s16 *)coeff,           (u32 *)py,                  sy, masks[0]);
    mpeg4_idct_put_8x8((s16 *)(coeff + 0x80),  (u32 *)(py + 8),            sy, masks[1]);
    mpeg4_idct_put_8x8((s16 *)(coeff + 0x100), (u32 *)(py + sy * 8),       sy, masks[2]);
    mpeg4_idct_put_8x8((s16 *)(coeff + 0x180), (u32 *)(py + sy * 8 + 8),   sy, masks[3]);
    mpeg4_idct_put_8x8((s16 *)(coeff + 0x200),
        (u32 *)(*(u32 *)(fb + 0xc) + (u32)((y >> 1) * sc + (x >> 1))), sc, masks[4]);
    mpeg4_idct_put_8x8((s16 *)(coeff + 0x280),
        (u32 *)(*(u32 *)(fb + 0x10) + (u32)((y >> 1) * sc + (x >> 1))), sc, masks[5]);
}

/* @target 0x88361e48 0x28 mpeg4_idct_put_luma_block */
void mpeg4_idct_put_luma_block(u32 fb, s16 *coeff, u32 *dst, u32 mask)
{
    mpeg4_idct_put_8x8(coeff, dst, *(s32 *)(fb + 0x34), mask);
}

/* @target 0x88361e70 0x28 mpeg4_idct_put_chroma_block */
void mpeg4_idct_put_chroma_block(u32 fb, s16 *coeff, u32 *dst, u32 mask)
{
    mpeg4_idct_put_8x8(coeff, dst, *(s32 *)(fb + 0x3c), mask);
}

/* @target 0x88361e98 0xbc mpeg4_idct_add_luma_mb */
void mpeg4_idct_add_luma_mb(u32 fb, u32 coeff, s32 x, s32 y, const u32 *masks)
{
    s32 sy = *(s32 *)(fb + 0x34);
    u32 py = *(u32 *)(fb + 8) + (u32)(y * sy + x);

    mpeg4_idct_add_8x8((s16 *)coeff,           (u32 *)py,                sy, masks[0]);
    mpeg4_idct_add_8x8((s16 *)(coeff + 0x80),  (u32 *)(py + 8),          sy, masks[1]);
    mpeg4_idct_add_8x8((s16 *)(coeff + 0x100), (u32 *)(py + sy * 8),     sy, masks[2]);
    mpeg4_idct_add_8x8((s16 *)(coeff + 0x180), (u32 *)(py + sy * 8 + 8), sy, masks[3]);
}

/* @target 0x88361f54 0x2c mpeg4_idct_add_block */
void mpeg4_idct_add_block(u32 fb, s16 *coeff, u32 mask, u32 *dst, s32 stride)
{
    (void)fb;
    mpeg4_idct_add_8x8(coeff, dst, stride, mask);
}

/* @target 0x88362024 0xa4 mpeg4_mc_init */
void mpeg4_mc_init(u32 *mc, u32 arena)
{
    s32 i;

    mc[0] = arena; mc[3] = arena; mc[0xfc] = arena; mc[0x10f] = arena;
    mc[1] = 0; mc[2] = 0; mc[0x16] = 0;
    mc[0xf7] = 0; mc[0xf8] = 0; mc[0xf9] = 0; mc[0xfa] = 0; mc[0xfb] = 0;
    mc[0x122] = 0; mc[0x123] = 0; mc[0x124] = 0; mc[0x125] = 0;
    for (i = 0; i < 0x80; i++) { mc[0x17 + i] = g_mpeg4_mv_vlc_hi_tbl[i]; }
    for (i = 0; i < 0x60; i++) { mc[0x97 + i] = g_mpeg4_mv_vlc_lo_tbl[i]; }
}

/* @target 0x883620c8 0x3c mpeg4_mc_destroy_alt */
void mpeg4_mc_destroy_alt(u32 *mc)
{
    mpeg4_mc_free_rows(mc);
}

/* @target 0x88362104 0x3c mpeg4_mc_destroy */
void mpeg4_mc_destroy(u32 *mc)
{
    mpeg4_mc_free_rows(mc);
}

/* @target 0x88362140 0x44 mpeg4_mc_free_rows */
void mpeg4_mc_free_rows(u32 *mc)
{
    if (mc[0xfb] != 0) {
        mpeg4_arena_free((u32)mc, mc[0xfb], mc[0]);
        mc[0xfb] = 0;
    }
    mc[0xfa] = 0;
    mc[0xf9] = 0;
}

/* @target 0x88362184 0xf0 mpeg4_mc_alloc_rows */
u32 mpeg4_mc_alloc_rows(u32 *mc, s32 mb_w, s32 mb_h)
{
    if ((s32)mc[0xfa] < mb_w || (s32)mc[2] < mb_h) {
        u32 p;
        if (mc[0xfb] != 0) {
            mpeg4_arena_free((u32)mc, mc[0xfb], mc[0]);
            mc[0xfb] = 0;
        }
        p = mpeg4_arena_alloc((u32)mc, (u32)(mb_w * 0x98 + 0x4c), mc[0]);
        mc[0xfb] = p;
        if (p == 0) {
            mc[0x125] |= 0x81000000U;
            return mc[0x125];
        }
        if (mc[0x125] != 0) {
            return mc[0x125];
        }
        mc[0xfa] = (u32)mb_w;
        mc[2] = (u32)mb_h;
    }
    mc[0xf9] = (u32)mb_w;
    mc[1] = (u32)mb_h;
    mpeg4_mc_reset_frame((u32)mc);
    mpeg4_mc_reset_row((u32)mc);
    return mc[0x125];
}

/* @target 0x88362274 0x10 mpeg4_mc_set_framebufs */
void mpeg4_mc_set_framebufs(u32 mc, u32 cur, u32 ref0, u32 ref1)
{
    *(u32 *)(mc + 0x488) = cur;
    *(u32 *)(mc + 0x48c) = ref0;
    *(u32 *)(mc + 0x490) = ref1;
}
