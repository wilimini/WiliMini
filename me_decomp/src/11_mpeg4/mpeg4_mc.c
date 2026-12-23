#include "me_types.h"

extern void mpeg4_bs_skip_bits(u32 bs, u32 n);

typedef struct {
    u32 pad;
    s32 x;
    s32 y;
    s32 valid;
} Mpeg4Mv;

/* Forward declarations */
s32  mpeg4_mc_decode_mv_comp(u32 mc, u32 bs, u32 fcode, s32 pred);
void mpeg4_mc_luma_8x8(u32 cur_fb, u32 ref_fb, s32 x, s32 y, s32 mvx, s32 mvy);
void mpeg4_mc_luma_16x16(u32 cur_fb, u32 ref_fb, s32 x, s32 y, s32 mvx, s32 mvy);
void mpeg4_mc_chroma_8x8(u32 cur_fb, u32 ref_fb, s32 x, s32 y, s32 mvx, s32 mvy);
Mpeg4Mv *mpeg4_mv_copy(Mpeg4Mv *dst, const Mpeg4Mv *src);
Mpeg4Mv *mpeg4_mv_accum(Mpeg4Mv *dst, const Mpeg4Mv *src);
s32  mpeg4_median3(s32 a, s32 b, s32 c);
Mpeg4Mv *mpeg4_mv_median3(Mpeg4Mv *dst, const Mpeg4Mv *a, const Mpeg4Mv *b, const Mpeg4Mv *c);
Mpeg4Mv *mpeg4_mv_predict(Mpeg4Mv *dst, const Mpeg4Mv *a, const Mpeg4Mv *b, const Mpeg4Mv *c);
Mpeg4Mv *mpeg4_mv_scale_chroma_1mv(Mpeg4Mv *mv);
Mpeg4Mv *mpeg4_mv_scale_chroma_4mv(Mpeg4Mv *mv);
void mpeg4_mc_8x8_y_rnd0(u32 *dst, u32 dst_st, u32 src, u32 src_st, s32 h);
void mpeg4_mc_8x8_x_rnd0(u32 *dst, u32 dst_st, u32 src, u32 src_st, s32 h);
void mpeg4_mc_8x8_copy(u32 *dst, u32 dst_st, u32 src, u32 src_st, u32 h);
void mpeg4_mc_8x8_y_rnd1(u32 *dst, u32 dst_st, u32 src, u32 src_st, s32 h);
void mpeg4_mc_8x8_x_rnd1(u32 *dst, u32 dst_st, u32 src, u32 src_st, s32 h);
void mpeg4_mc_8x8_xy(u32 *dst, u32 dst_st, u32 src, u32 src_st, s32 h, u32 rnd);
void mpeg4_mc_16x16_y_rnd0(u32 *dst, u32 dst_st, u32 src, u32 src_st, s32 h);
void mpeg4_mc_16x16_x_rnd0(u32 *dst, u32 dst_st, u32 src, u32 src_st, s32 h);
void mpeg4_mc_16x16_copy(u32 *dst, u32 dst_st, u32 src, u32 src_st, u32 h);
void mpeg4_mc_16x16_y_rnd1(u32 *dst, u32 dst_st, u32 src, u32 src_st, s32 h);
void mpeg4_mc_16x16_x_rnd1(u32 *dst, u32 dst_st, u32 src, u32 src_st, s32 h);
void mpeg4_mc_16x16_xy(u32 *dst, u32 dst_st, u32 src, u32 src_st, s32 h, u32 rnd);

/* @target 0x88362284 0x48 mpeg4_mc_reset_frame */
void mpeg4_mc_reset_frame(u32 mc)
{
    s32 n = *(s32 *)(mc + 0x3e4) * 2 + 1;
    s32 i;
    u32 p = *(u32 *)(mc + 0x3ec);

    for (i = 0; i < n; i++) {
        *(u32 *)(p + 4) = 0;
        *(u32 *)(p + 8) = 0;
        *(u32 *)(p + 0xc) = 0;
        p += 0x4c;
    }
}

/* @target 0x883622cc 0x24 mpeg4_mc_reset_row */
void mpeg4_mc_reset_row(u32 mc)
{
    *(u32 *)(mc + 0x3f4) = 0; *(u32 *)(mc + 0x3f8) = 0; *(u32 *)(mc + 0x3fc) = 0;
    *(u32 *)(mc + 0x440) = 0; *(u32 *)(mc + 0x444) = 0; *(u32 *)(mc + 0x448) = 0;
}

/* @target 0x883622f0 0x2f8 mpeg4_mc_decode_4mv */
u32 mpeg4_mc_decode_4mv(u32 mc, u32 bs, s32 mb_x, s32 mb_y)
{
    Mpeg4Mv mv, tmp, sum;
    u32 top = *(u32 *)(mc + 0x3ec) + (u32)(mb_x * 0x98);
    Mpeg4Mv *left0 = (Mpeg4Mv *)(mc + 0x3f0);
    Mpeg4Mv *left1 = (Mpeg4Mv *)(mc + 0x43c);
    u32 fcode = *(u32 *)(mc + 0x3dc);
    u32 cur = *(u32 *)(mc + 0x488);
    u32 ref = *(u32 *)(mc + 0x48c);

    mv.pad = 0; tmp.pad = 0;
    sum.pad = 0; sum.x = 0; sum.y = 0; sum.valid = 1;

    mpeg4_mv_predict(&mv, left0, (const Mpeg4Mv *)top, (const Mpeg4Mv *)(top + 0x98));
    mv.x = mpeg4_mc_decode_mv_comp(mc, bs, fcode, mv.x);
    mv.y = mpeg4_mc_decode_mv_comp(mc, bs, fcode, mv.y);
    mpeg4_mv_copy(&tmp, &mv);
    mpeg4_mv_accum(&sum, &mv);
    mpeg4_mc_luma_8x8(cur, ref, mb_x * 16, mb_y * 16, mv.x, mv.y);

    mpeg4_mv_predict(&mv, &tmp, (const Mpeg4Mv *)(top + 0x4c), (const Mpeg4Mv *)(top + 0x98));
    mv.x = mpeg4_mc_decode_mv_comp(mc, bs, fcode, mv.x);
    mv.y = mpeg4_mc_decode_mv_comp(mc, bs, fcode, mv.y);
    mpeg4_mv_copy(left0, &mv);
    mpeg4_mv_accum(&sum, &mv);
    mpeg4_mc_luma_8x8(cur, ref, mb_x * 16 + 8, mb_y * 16, mv.x, mv.y);

    mpeg4_mv_predict(&mv, left1, &tmp, left0);
    mv.x = mpeg4_mc_decode_mv_comp(mc, bs, fcode, mv.x);
    mv.y = mpeg4_mc_decode_mv_comp(mc, bs, fcode, mv.y);
    mpeg4_mv_copy((Mpeg4Mv *)top, &mv);
    mpeg4_mv_accum(&sum, &mv);
    mpeg4_mc_luma_8x8(cur, ref, mb_x * 16, mb_y * 16 + 8, mv.x, mv.y);

    mpeg4_mv_predict(&mv, (const Mpeg4Mv *)top, &tmp, left0);
    mv.x = mpeg4_mc_decode_mv_comp(mc, bs, fcode, mv.x);
    mv.y = mpeg4_mc_decode_mv_comp(mc, bs, fcode, mv.y);
    mpeg4_mv_copy((Mpeg4Mv *)(top + 0x4c), &mv);
    mpeg4_mv_copy(left1, &mv);
    mpeg4_mv_accum(&sum, &mv);
    mpeg4_mc_luma_8x8(cur, ref, mb_x * 16 + 8, mb_y * 16 + 8, mv.x, mv.y);

    mpeg4_mv_scale_chroma_4mv(&sum);
    mpeg4_mc_chroma_8x8(cur, ref, mb_x * 8, mb_y * 8, sum.x, sum.y);
    return *(u32 *)(mc + 0x494);
}

/* @target 0x883625e8 0x140 mpeg4_mc_decode_1mv */
u32 mpeg4_mc_decode_1mv(u32 mc, u32 bs, s32 mb_x, s32 mb_y)
{
    Mpeg4Mv mv;
    u32 top = *(u32 *)(mc + 0x3ec) + (u32)(mb_x * 0x98);
    u32 fcode = *(u32 *)(mc + 0x3dc);
    u32 cur = *(u32 *)(mc + 0x488);
    u32 ref = *(u32 *)(mc + 0x48c);

    mv.pad = 0;
    mpeg4_mv_predict(&mv, (const Mpeg4Mv *)(mc + 0x3f0), (const Mpeg4Mv *)top, (const Mpeg4Mv *)(top + 0x98));
    mv.x = mpeg4_mc_decode_mv_comp(mc, bs, fcode, mv.x);
    mv.y = mpeg4_mc_decode_mv_comp(mc, bs, fcode, mv.y);
    mpeg4_mv_copy((Mpeg4Mv *)top, &mv);
    mpeg4_mv_copy((Mpeg4Mv *)(top + 0x4c), &mv);
    mpeg4_mv_copy((Mpeg4Mv *)(mc + 0x3f0), &mv);
    mpeg4_mv_copy((Mpeg4Mv *)(mc + 0x43c), &mv);
    mpeg4_mc_luma_16x16(cur, ref, mb_x << 4, mb_y << 4, mv.x, mv.y);
    mpeg4_mv_scale_chroma_1mv(&mv);
    mpeg4_mc_chroma_8x8(cur, ref, mb_x << 3, mb_y << 3, mv.x, mv.y);
    return *(u32 *)(mc + 0x494);
}

/* @target 0x88362728 0x60 mpeg4_mc_set_zero_mv */
u32 mpeg4_mc_set_zero_mv(u32 mc, s32 mb_x)
{
    u32 top = *(u32 *)(mc + 0x3ec) + (u32)(mb_x * 0x98);
    *(u32 *)(top + 0x04) = 0; *(u32 *)(top + 0x08) = 0; *(u32 *)(top + 0x0c) = 1;
    *(u32 *)(top + 0x50) = 0; *(u32 *)(top + 0x54) = 0; *(u32 *)(top + 0x58) = 1;
    *(u32 *)(mc + 0x3f4) = 0; *(u32 *)(mc + 0x3f8) = 0; *(u32 *)(mc + 0x3fc) = 1;
    *(u32 *)(mc + 0x440) = 0; *(u32 *)(mc + 0x444) = 0; *(u32 *)(mc + 0x448) = 1;
    return *(u32 *)(mc + 0x494);
}

/* @target 0x88362788 0xf4 mpeg4_mc_parse_dp_1mv */
u32 mpeg4_mc_parse_dp_1mv(u32 mc, u32 bs, s32 mb_x, s32 mb_y, s32 *mv_out)
{
    Mpeg4Mv mv;
    u32 top = *(u32 *)(mc + 0x3ec) + (u32)(mb_x * 0x98);
    u32 fcode = *(u32 *)(mc + 0x3dc);
    (void)mb_y;

    mv.pad = 0;
    mpeg4_mv_predict(&mv, (const Mpeg4Mv *)(mc + 0x3f0), (const Mpeg4Mv *)top, (const Mpeg4Mv *)(top + 0x98));
    mv.x = mpeg4_mc_decode_mv_comp(mc, bs, fcode, mv.x);
    mv.y = mpeg4_mc_decode_mv_comp(mc, bs, fcode, mv.y);
    mv_out[0] = mv.x;
    mv_out[1] = mv.y;
    mpeg4_mv_copy((Mpeg4Mv *)top, &mv);
    mpeg4_mv_copy((Mpeg4Mv *)(top + 0x4c), &mv);
    mpeg4_mv_copy((Mpeg4Mv *)(mc + 0x3f0), &mv);
    mpeg4_mv_copy((Mpeg4Mv *)(mc + 0x43c), &mv);
    return *(u32 *)(mc + 0x494);
}

/* @target 0x8836287c 0x98 mpeg4_mc_apply_dp_1mv */
u32 mpeg4_mc_apply_dp_1mv(u32 mc, s32 mb_x, s32 mb_y, const s32 *mv_in)
{
    Mpeg4Mv mv;
    u32 cur = *(u32 *)(mc + 0x488);
    u32 ref = *(u32 *)(mc + 0x48c);

    mv.pad = 0;
    mv.x = mv_in[0];
    mv.y = mv_in[1];
    mpeg4_mc_luma_16x16(cur, ref, mb_x << 4, mb_y << 4, mv.x, mv.y);
    mpeg4_mv_scale_chroma_1mv(&mv);
    mpeg4_mc_chroma_8x8(cur, ref, mb_x << 3, mb_y << 3, mv.x, mv.y);
    return *(u32 *)(mc + 0x494);
}

/* @target 0x88362914 0x278 mpeg4_mc_parse_dp_4mv */
u32 mpeg4_mc_parse_dp_4mv(u32 mc, u32 bs, s32 mb_x, s32 mb_y, s32 *mv_out)
{
    Mpeg4Mv mv, tmp, sum;
    u32 top = *(u32 *)(mc + 0x3ec) + (u32)(mb_x * 0x98);
    Mpeg4Mv *left0 = (Mpeg4Mv *)(mc + 0x3f0);
    Mpeg4Mv *left1 = (Mpeg4Mv *)(mc + 0x43c);
    u32 fcode = *(u32 *)(mc + 0x3dc);
    (void)mb_y;

    mv.pad = 0; tmp.pad = 0;
    sum.pad = 0; sum.x = 0; sum.y = 0; sum.valid = 1;

    mpeg4_mv_predict(&mv, left0, (const Mpeg4Mv *)top, (const Mpeg4Mv *)(top + 0x98));
    mv.x = mpeg4_mc_decode_mv_comp(mc, bs, fcode, mv.x);
    mv.y = mpeg4_mc_decode_mv_comp(mc, bs, fcode, mv.y);
    mpeg4_mv_copy(&tmp, &mv);
    mpeg4_mv_accum(&sum, &mv);
    mv_out[0] = mv.x; mv_out[1] = mv.y;

    mpeg4_mv_predict(&mv, &tmp, (const Mpeg4Mv *)(top + 0x4c), (const Mpeg4Mv *)(top + 0x98));
    mv.x = mpeg4_mc_decode_mv_comp(mc, bs, fcode, mv.x);
    mv.y = mpeg4_mc_decode_mv_comp(mc, bs, fcode, mv.y);
    mpeg4_mv_copy(left0, &mv);
    mpeg4_mv_accum(&sum, &mv);
    mv_out[2] = mv.x; mv_out[3] = mv.y;

    mpeg4_mv_predict(&mv, left1, &tmp, left0);
    mv.x = mpeg4_mc_decode_mv_comp(mc, bs, fcode, mv.x);
    mv.y = mpeg4_mc_decode_mv_comp(mc, bs, fcode, mv.y);
    mpeg4_mv_copy((Mpeg4Mv *)top, &mv);
    mpeg4_mv_accum(&sum, &mv);
    mv_out[4] = mv.x; mv_out[5] = mv.y;

    mpeg4_mv_predict(&mv, (const Mpeg4Mv *)top, &tmp, left0);
    mv.x = mpeg4_mc_decode_mv_comp(mc, bs, fcode, mv.x);
    mv.y = mpeg4_mc_decode_mv_comp(mc, bs, fcode, mv.y);
    mpeg4_mv_copy((Mpeg4Mv *)(top + 0x4c), &mv);
    mpeg4_mv_copy(left1, &mv);
    mpeg4_mv_accum(&sum, &mv);
    mv_out[6] = mv.x; mv_out[7] = mv.y;

    return *(u32 *)(mc + 0x494);
}

/* @target 0x88362b8c 0x1a8 mpeg4_mc_apply_dp_4mv */
u32 mpeg4_mc_apply_dp_4mv(u32 mc, s32 mb_x, s32 mb_y, const s32 *mv_in)
{
    Mpeg4Mv sum;
    u32 cur = *(u32 *)(mc + 0x488);
    u32 ref = *(u32 *)(mc + 0x48c);
    s32 lx = mb_x * 16, ly = mb_y * 16;

    sum.pad = 0; sum.valid = 1;
    mpeg4_mc_luma_8x8(cur, ref, lx,     ly,     mv_in[0], mv_in[1]);
    mpeg4_mc_luma_8x8(cur, ref, lx + 8, ly,     mv_in[2], mv_in[3]);
    mpeg4_mc_luma_8x8(cur, ref, lx,     ly + 8, mv_in[4], mv_in[5]);
    mpeg4_mc_luma_8x8(cur, ref, lx + 8, ly + 8, mv_in[6], mv_in[7]);
    sum.x = mv_in[0] + mv_in[2] + mv_in[4] + mv_in[6];
    sum.y = mv_in[1] + mv_in[3] + mv_in[5] + mv_in[7];
    mpeg4_mv_scale_chroma_4mv(&sum);
    mpeg4_mc_chroma_8x8(cur, ref, mb_x << 3, mb_y << 3, sum.x, sum.y);
    return *(u32 *)(mc + 0x494);
}

/* @target 0x88362d34 0x1b0 mpeg4_mc_decode_mv_comp */
s32 mpeg4_mc_decode_mv_comp(u32 mc, u32 bs, u32 fcode, s32 pred)
{
    u32 w = *(u32 *)(bs + 4);
    u32 entry, nbits, mag, sign;
    s32 range;

    if ((s32)w < 0) {
        mpeg4_bs_skip_bits(bs, 1);
        return pred;
    }
    entry = (w < 0x06000000U)
        ? *(u32 *)(mc + 0x25c + (w >> 20) * 4)
        : *(u32 *)(mc + 0x05c + (w >> 25) * 4);
    nbits = entry & 0x3fU;
    if (nbits == 0) {
        *(u32 *)(mc + 0x494) |= 0x100;
    } else {
        mpeg4_bs_skip_bits(bs, nbits);
    }
    mag = entry >> 16;
    sign = (u32)(-(s32)((w >> ((32U - nbits) & 31)) & 1U));
    if (fcode != 0) {
        u32 res = *(u32 *)(bs + 4) >> ((32U - fcode) & 31);
        mpeg4_bs_skip_bits(bs, fcode);
        mag = ((mag - 1U) << (fcode & 31)) + res + 1U;
    }
    range = 0x20 << (fcode & 31);
    return (s32)((((s32)((mag + sign) ^ sign) + pred + range) & (range * 2 - 1)) - range);
}

/* @target 0x88362ee4 0x1d4 mpeg4_mc_luma_8x8 */
void mpeg4_mc_luma_8x8(u32 cur_fb, u32 ref_fb, s32 x, s32 y, s32 mvx, s32 mvy)
{
    s32 px = x * 2 + mvx, py = y * 2 + mvy;
    s32 w = *(s32 *)(cur_fb + 0x14), h = *(s32 *)(cur_fb + 0x18);
    s32 cur_st = *(s32 *)(cur_fb + 0x34), ref_st = *(s32 *)(ref_fb + 0x34);
    u32 dst, src;

    if (px < *(s32 *)(cur_fb + 0x24) * -2) { mvx = (-x - *(s32 *)(cur_fb + 0x24)) * 2; px = x * 2 + mvx; }
    if (py < *(s32 *)(cur_fb + 0x28) * -2) { mvy = (-y - *(s32 *)(cur_fb + 0x28)) * 2; py = y * 2 + mvy; }
    if (px > w * 2) { mvx = (w - x) * 2; }
    if (py > h * 2) { mvy = (h - y) * 2; }

    src = *(u32 *)(ref_fb + 8) + (u32)((y + (mvy >> 1)) * ref_st + x + (mvx >> 1));
    dst = *(u32 *)(cur_fb + 8) + (u32)(y * cur_st + x);

    if ((mvx & 1) == 0 && (mvy & 1) == 0) {
        mpeg4_mc_8x8_copy((u32 *)dst, (u32)cur_st, src, (u32)ref_st, 8);
    } else if (*(s32 *)(cur_fb + 0x44) == 0) {
        if ((mvx & 1) == 0)      { mpeg4_mc_8x8_y_rnd0((u32 *)dst, (u32)cur_st, src, (u32)ref_st, 8); }
        else if ((mvy & 1) == 0) { mpeg4_mc_8x8_x_rnd0((u32 *)dst, (u32)cur_st, src, (u32)ref_st, 8); }
        else                     { mpeg4_mc_8x8_xy((u32 *)dst, (u32)cur_st, src, (u32)ref_st, 8, 0x01010101U); }
    } else {
        if ((mvx & 1) == 0)      { mpeg4_mc_8x8_y_rnd1((u32 *)dst, (u32)cur_st, src, (u32)ref_st, 8); }
        else if ((mvy & 1) == 0) { mpeg4_mc_8x8_x_rnd1((u32 *)dst, (u32)cur_st, src, (u32)ref_st, 8); }
        else                     { mpeg4_mc_8x8_xy((u32 *)dst, (u32)cur_st, src, (u32)ref_st, 8, 0x02020202U); }
    }
}

/* @target 0x883630b8 0x1d4 mpeg4_mc_luma_16x16 */
void mpeg4_mc_luma_16x16(u32 cur_fb, u32 ref_fb, s32 x, s32 y, s32 mvx, s32 mvy)
{
    s32 px = x * 2 + mvx, py = y * 2 + mvy;
    s32 w = *(s32 *)(cur_fb + 0x14), h = *(s32 *)(cur_fb + 0x18);
    s32 cur_st = *(s32 *)(cur_fb + 0x34), ref_st = *(s32 *)(ref_fb + 0x34);
    u32 dst, src;

    if (px < *(s32 *)(cur_fb + 0x24) * -2) { mvx = (-x - *(s32 *)(cur_fb + 0x24)) * 2; px = x * 2 + mvx; }
    if (py < *(s32 *)(cur_fb + 0x28) * -2) { mvy = (-y - *(s32 *)(cur_fb + 0x28)) * 2; py = y * 2 + mvy; }
    if (px > w * 2) { mvx = (w - x) * 2; }
    if (py > h * 2) { mvy = (h - y) * 2; }

    src = *(u32 *)(ref_fb + 8) + (u32)((y + (mvy >> 1)) * ref_st + x + (mvx >> 1));
    dst = *(u32 *)(cur_fb + 8) + (u32)(y * cur_st + x);

    if ((mvx & 1) == 0 && (mvy & 1) == 0) {
        mpeg4_mc_16x16_copy((u32 *)dst, (u32)cur_st, src, (u32)ref_st, 16);
    } else if (*(s32 *)(cur_fb + 0x44) == 0) {
        if ((mvx & 1) == 0)      { mpeg4_mc_16x16_y_rnd0((u32 *)dst, (u32)cur_st, src, (u32)ref_st, 16); }
        else if ((mvy & 1) == 0) { mpeg4_mc_16x16_x_rnd0((u32 *)dst, (u32)cur_st, src, (u32)ref_st, 16); }
        else                     { mpeg4_mc_16x16_xy((u32 *)dst, (u32)cur_st, src, (u32)ref_st, 16, 0x01010101U); }
    } else {
        if ((mvx & 1) == 0)      { mpeg4_mc_16x16_y_rnd1((u32 *)dst, (u32)cur_st, src, (u32)ref_st, 16); }
        else if ((mvy & 1) == 0) { mpeg4_mc_16x16_x_rnd1((u32 *)dst, (u32)cur_st, src, (u32)ref_st, 16); }
        else                     { mpeg4_mc_16x16_xy((u32 *)dst, (u32)cur_st, src, (u32)ref_st, 16, 0x02020202U); }
    }
}

/* @target 0x8836328c 0x2c8 mpeg4_mc_chroma_8x8 */
void mpeg4_mc_chroma_8x8(u32 cur_fb, u32 ref_fb, s32 x, s32 y, s32 mvx, s32 mvy)
{
    s32 px = x * 2 + mvx, py = y * 2 + mvy;
    s32 w = *(s32 *)(cur_fb + 0x1c), h = *(s32 *)(cur_fb + 0x20);
    s32 cur_st = *(s32 *)(cur_fb + 0x3c), ref_st = *(s32 *)(ref_fb + 0x3c);
    s32 roff, coff;
    u32 du, dv, su, sv;

    if (px < *(s32 *)(cur_fb + 0x2c) * -2) { mvx = (-x - *(s32 *)(cur_fb + 0x2c)) * 2; px = x * 2 + mvx; }
    if (py < *(s32 *)(cur_fb + 0x30) * -2) { mvy = (-y - *(s32 *)(cur_fb + 0x30)) * 2; py = y * 2 + mvy; }
    if (px > w * 2) { mvx = (w - x) * 2; }
    if (py > h * 2) { mvy = (h - y) * 2; }

    roff = (y + (mvy >> 1)) * ref_st + x + (mvx >> 1);
    coff = y * cur_st + x;
    su = *(u32 *)(ref_fb + 0x0c) + (u32)roff;
    sv = *(u32 *)(ref_fb + 0x10) + (u32)roff;
    du = *(u32 *)(cur_fb + 0x0c) + (u32)coff;
    dv = *(u32 *)(cur_fb + 0x10) + (u32)coff;

    if ((mvx & 1) == 0 && (mvy & 1) == 0) {
        mpeg4_mc_8x8_copy((u32 *)du, (u32)cur_st, su, (u32)ref_st, 8);
        mpeg4_mc_8x8_copy((u32 *)dv, (u32)cur_st, sv, (u32)ref_st, 8);
    } else if (*(s32 *)(cur_fb + 0x44) == 0) {
        if ((mvx & 1) == 0) {
            mpeg4_mc_8x8_y_rnd0((u32 *)du, (u32)cur_st, su, (u32)ref_st, 8);
            mpeg4_mc_8x8_y_rnd0((u32 *)dv, (u32)cur_st, sv, (u32)ref_st, 8);
        } else if ((mvy & 1) == 0) {
            mpeg4_mc_8x8_x_rnd0((u32 *)du, (u32)cur_st, su, (u32)ref_st, 8);
            mpeg4_mc_8x8_x_rnd0((u32 *)dv, (u32)cur_st, sv, (u32)ref_st, 8);
        } else {
            mpeg4_mc_8x8_xy((u32 *)du, (u32)cur_st, su, (u32)ref_st, 8, 0x01010101U);
            mpeg4_mc_8x8_xy((u32 *)dv, (u32)cur_st, sv, (u32)ref_st, 8, 0x01010101U);
        }
    } else {
        if ((mvx & 1) == 0) {
            mpeg4_mc_8x8_y_rnd1((u32 *)du, (u32)cur_st, su, (u32)ref_st, 8);
            mpeg4_mc_8x8_y_rnd1((u32 *)dv, (u32)cur_st, sv, (u32)ref_st, 8);
        } else if ((mvy & 1) == 0) {
            mpeg4_mc_8x8_x_rnd1((u32 *)du, (u32)cur_st, su, (u32)ref_st, 8);
            mpeg4_mc_8x8_x_rnd1((u32 *)dv, (u32)cur_st, sv, (u32)ref_st, 8);
        } else {
            mpeg4_mc_8x8_xy((u32 *)du, (u32)cur_st, su, (u32)ref_st, 8, 0x02020202U);
            mpeg4_mc_8x8_xy((u32 *)dv, (u32)cur_st, sv, (u32)ref_st, 8, 0x02020202U);
        }
    }
}

/* @target 0x88363554 0x20 mpeg4_mv_copy */
Mpeg4Mv *mpeg4_mv_copy(Mpeg4Mv *dst, const Mpeg4Mv *src)
{
    dst->x = src->x;
    dst->y = src->y;
    dst->valid = src->valid;
    return dst;
}

/* @target 0x88363574 0x28 mpeg4_mv_accum */
Mpeg4Mv *mpeg4_mv_accum(Mpeg4Mv *dst, const Mpeg4Mv *src)
{
    dst->x += src->x;
    dst->y += src->y;
    return dst;
}

/* @target 0x8836359c 0x3c mpeg4_median3 */
s32 mpeg4_median3(s32 a, s32 b, s32 c)
{
    u32 d1 = (u32)(a - b) ^ (u32)(c - a);
    u32 d2 = (u32)(a - b) ^ (u32)(b - c);
    if ((s32)(d2 ^ d1) < 0) {
        return ((s32)d2 >> 31 & a) | ((s32)d1 >> 31 & b);
    }
    return c;
}

/* @target 0x883635d8 0x70 mpeg4_mv_median3 */
Mpeg4Mv *mpeg4_mv_median3(Mpeg4Mv *dst, const Mpeg4Mv *a, const Mpeg4Mv *b, const Mpeg4Mv *c)
{
    dst->x = mpeg4_median3(a->x, b->x, c->x);
    dst->y = mpeg4_median3(a->y, b->y, c->y);
    return dst;
}

/* @target 0x88363648 0xfc mpeg4_mv_predict */
Mpeg4Mv *mpeg4_mv_predict(Mpeg4Mv *dst, const Mpeg4Mv *a, const Mpeg4Mv *b, const Mpeg4Mv *c)
{
    s32 cnt = a->valid + b->valid + c->valid;
    Mpeg4Mv zero;

    if (cnt == 0) {
        dst->x = 0; dst->y = 0; dst->valid = 1;
        return dst;
    }
    if (cnt == 1) {
        if (a->valid == 1)      { dst->x = a->x; dst->y = a->y; }
        else if (b->valid == 1) { dst->x = b->x; dst->y = b->y; }
        else                    { dst->x = c->x; dst->y = c->y; }
        dst->valid = 1;
        return dst;
    }
    if (cnt == 2) {
        zero.pad = 0; zero.x = 0; zero.y = 0; zero.valid = 1;
        if (a->valid == 0)      { a = &zero; }
        else if (b->valid == 0) { b = &zero; }
        else                    { c = &zero; }
        mpeg4_mv_median3(dst, a, b, c);
        dst->valid = 1;
        return dst;
    }
    if (cnt == 3) {
        mpeg4_mv_median3(dst, a, b, c);
        dst->valid = 1;
    }
    return dst;
}

/* @target 0x88363744 0x6c mpeg4_mv_scale_chroma_1mv */
Mpeg4Mv *mpeg4_mv_scale_chroma_1mv(Mpeg4Mv *mv)
{
    u32 sx = (u32)(mv->x >> 31), sy = (u32)(mv->y >> 31);
    u32 ax = ((u32)mv->x ^ sx) - sx;
    u32 ay = ((u32)mv->y ^ sy) - sy;
    mv->x = (s32)(((((ax >> 1) & 0xfffffffeU) + ((ax & 3U) != 0U)) ^ sx) - sx);
    mv->y = (s32)(((((ay >> 1) & 0xfffffffeU) + ((ay & 3U) != 0U)) ^ sy) - sy);
    return mv;
}

/* @target 0x883637b0 0x8c mpeg4_mv_scale_chroma_4mv */
Mpeg4Mv *mpeg4_mv_scale_chroma_4mv(Mpeg4Mv *mv)
{
    u32 sx = (u32)(mv->x >> 31), sy = (u32)(mv->y >> 31);
    u32 ax = ((u32)mv->x ^ sx) - sx, rx = ax & 0xfU;
    u32 ay = ((u32)mv->y ^ sy) - sy, ry = ay & 0xfU;
    mv->x = (s32)(((((ax >> 3) & 0xfffffffeU) + (rx >= 3U) + (rx >= 14U)) ^ sx) - sx);
    mv->y = (s32)(((((ay >> 3) & 0xfffffffeU) + (ry >= 3U) + (ry >= 14U)) ^ sy) - sy);
    return mv;
}

static u32 load_u32_unaligned(const u32 *p, u32 sh, u32 rsh)
{
    return (sh == 0) ? p[0] : ((p[0] >> sh) | (p[1] << rsh));
}

/* @target 0x8836383c 0x1b8 mpeg4_mc_8x8_y_rnd0 */
void mpeg4_mc_8x8_y_rnd0(u32 *dst, u32 dst_st, u32 src, u32 src_st, s32 h)
{
    u32 sh = (src & 3U) * 8U, rsh = (32U - sh) & 31U;
    const u32 *p = (const u32 *)(src & 0xfffffffcU);
    u32 a0 = load_u32_unaligned(p, sh, rsh);
    u32 a1 = load_u32_unaligned(p + 1, sh, rsh);

    dst_st &= 0xfffffffcU; src_st &= 0xfffffffcU;
    while (h-- > 0) {
        u32 b0, b1;
        p = (const u32 *)((u32)p + src_st);
        b0 = load_u32_unaligned(p, sh, rsh);
        b1 = load_u32_unaligned(p + 1, sh, rsh);
        dst[0] = ((a0 & 0xfefefefeU) >> 1) + ((b0 & 0xfefefefeU) >> 1) + (a0 & b0 & 0x01010101U);
        dst[1] = ((a1 & 0xfefefefeU) >> 1) + ((b1 & 0xfefefefeU) >> 1) + (a1 & b1 & 0x01010101U);
        dst = (u32 *)((u32)dst + dst_st);
        a0 = b0; a1 = b1;
    }
}

/* @target 0x883639f4 0x1a0 mpeg4_mc_8x8_x_rnd0 */
void mpeg4_mc_8x8_x_rnd0(u32 *dst, u32 dst_st, u32 src, u32 src_st, s32 h)
{
    u32 sh = (src & 3U) * 8U, rsh = (32U - sh) & 31U;
    const u32 *p = (const u32 *)(src & 0xfffffffcU);

    dst_st &= 0xfffffffcU; src_st &= 0xfffffffcU;
    while (h-- > 0) {
        u32 a0 = load_u32_unaligned(p, sh, rsh);
        u32 a1 = load_u32_unaligned(p + 1, sh, rsh);
        u32 b0 = (a0 >> 8) | (a1 << 24);
        u32 b1 = (a1 >> 8) | (p[2] << ((24U - sh) & 31U));
        dst[0] = ((a0 & 0xfefefefeU) >> 1) + ((b0 & 0xfefefefeU) >> 1) + (a0 & b0 & 0x01010101U);
        dst[1] = ((a1 & 0xfefefefeU) >> 1) + ((b1 & 0xfefefefeU) >> 1) + (a1 & b1 & 0x01010101U);
        p = (const u32 *)((u32)p + src_st);
        dst = (u32 *)((u32)dst + dst_st);
    }
}

/* @target 0x88363b94 0x130 mpeg4_mc_8x8_copy */
void mpeg4_mc_8x8_copy(u32 *dst, u32 dst_st, u32 src, u32 src_st, u32 h)
{
    u32 sh = (src & 3U) * 8U, rsh = (32U - sh) & 31U;
    const u32 *p = (const u32 *)(src & 0xfffffffcU);

    dst_st &= 0xfffffffcU; src_st &= 0xfffffffcU;
    while (h-- > 0) {
        dst[0] = load_u32_unaligned(p, sh, rsh);
        dst[1] = load_u32_unaligned(p + 1, sh, rsh);
        p = (const u32 *)((u32)p + src_st);
        dst = (u32 *)((u32)dst + dst_st);
    }
}

/* @target 0x88363cc4 0x1b8 mpeg4_mc_8x8_y_rnd1 */
void mpeg4_mc_8x8_y_rnd1(u32 *dst, u32 dst_st, u32 src, u32 src_st, s32 h)
{
    u32 sh = (src & 3U) * 8U, rsh = (32U - sh) & 31U;
    const u32 *p = (const u32 *)(src & 0xfffffffcU);
    u32 a0 = load_u32_unaligned(p, sh, rsh);
    u32 a1 = load_u32_unaligned(p + 1, sh, rsh);

    dst_st &= 0xfffffffcU; src_st &= 0xfffffffcU;
    while (h-- > 0) {
        u32 b0, b1;
        p = (const u32 *)((u32)p + src_st);
        b0 = load_u32_unaligned(p, sh, rsh);
        b1 = load_u32_unaligned(p + 1, sh, rsh);
        dst[0] = ((a0 & 0xfefefefeU) >> 1) + ((b0 & 0xfefefefeU) >> 1) + ((a0 | b0) & 0x01010101U);
        dst[1] = ((a1 & 0xfefefefeU) >> 1) + ((b1 & 0xfefefefeU) >> 1) + ((a1 | b1) & 0x01010101U);
        dst = (u32 *)((u32)dst + dst_st);
        a0 = b0; a1 = b1;
    }
}

/* @target 0x88363e7c 0x1a0 mpeg4_mc_8x8_x_rnd1 */
void mpeg4_mc_8x8_x_rnd1(u32 *dst, u32 dst_st, u32 src, u32 src_st, s32 h)
{
    u32 sh = (src & 3U) * 8U, rsh = (32U - sh) & 31U;
    const u32 *p = (const u32 *)(src & 0xfffffffcU);

    dst_st &= 0xfffffffcU; src_st &= 0xfffffffcU;
    while (h-- > 0) {
        u32 a0 = load_u32_unaligned(p, sh, rsh);
        u32 a1 = load_u32_unaligned(p + 1, sh, rsh);
        u32 b0 = (a0 >> 8) | (a1 << 24);
        u32 b1 = (a1 >> 8) | (p[2] << ((24U - sh) & 31U));
        dst[0] = ((a0 & 0xfefefefeU) >> 1) + ((b0 & 0xfefefefeU) >> 1) + ((a0 | b0) & 0x01010101U);
        dst[1] = ((a1 & 0xfefefefeU) >> 1) + ((b1 & 0xfefefefeU) >> 1) + ((a1 | b1) & 0x01010101U);
        p = (const u32 *)((u32)p + src_st);
        dst = (u32 *)((u32)dst + dst_st);
    }
}

/* @target 0x8836401c 0x388 mpeg4_mc_8x8_xy */
void mpeg4_mc_8x8_xy(u32 *dst, u32 dst_st, u32 src, u32 src_st, s32 h, u32 rnd)
{
    u32 sh = (src & 3U) * 8U, rsh = (32U - sh) & 31U;
    const u32 *p = (const u32 *)(src & 0xfffffffcU);
    u32 a0 = load_u32_unaligned(p, sh, rsh), a1 = load_u32_unaligned(p + 1, sh, rsh);
    u32 b0 = (a0 >> 8) | (a1 << 24), b1 = (a1 >> 8) | (p[2] << ((24U - sh) & 31U));
    u32 lo0 = (a0 & 0x03030303U) + (b0 & 0x03030303U);
    u32 lo1 = (a1 & 0x03030303U) + (b1 & 0x03030303U);
    u32 hi0 = ((a0 & 0xfcfcfcfcU) >> 2) + ((b0 & 0xfcfcfcfcU) >> 2);
    u32 hi1 = ((a1 & 0xfcfcfcfcU) >> 2) + ((b1 & 0xfcfcfcfcU) >> 2);

    dst_st &= 0xfffffffcU; src_st &= 0xfffffffcU;
    while (h-- > 0) {
        u32 nlo0, nlo1, nhi0, nhi1;
        p = (const u32 *)((u32)p + src_st);
        a0 = load_u32_unaligned(p, sh, rsh); a1 = load_u32_unaligned(p + 1, sh, rsh);
        b0 = (a0 >> 8) | (a1 << 24); b1 = (a1 >> 8) | (p[2] << ((24U - sh) & 31U));
        nlo0 = (a0 & 0x03030303U) + (b0 & 0x03030303U);
        nlo1 = (a1 & 0x03030303U) + (b1 & 0x03030303U);
        nhi0 = ((a0 & 0xfcfcfcfcU) >> 2) + ((b0 & 0xfcfcfcfcU) >> 2);
        nhi1 = ((a1 & 0xfcfcfcfcU) >> 2) + ((b1 & 0xfcfcfcfcU) >> 2);
        dst[0] = hi0 + nhi0 + (((lo0 + rnd + nlo0) & 0x0c0c0c0cU) >> 2);
        dst[1] = hi1 + nhi1 + (((lo1 + rnd + nlo1) & 0x0c0c0c0cU) >> 2);
        dst = (u32 *)((u32)dst + dst_st);
        lo0 = nlo0; lo1 = nlo1; hi0 = nhi0; hi1 = nhi1;
    }
}

/* @target 0x883643a4 0x314 mpeg4_mc_16x16_y_rnd0 */
void mpeg4_mc_16x16_y_rnd0(u32 *dst, u32 dst_st, u32 src, u32 src_st, s32 h)
{
    u32 sh = (src & 3U) * 8U, rsh = (32U - sh) & 31U;
    const u32 *p = (const u32 *)(src & 0xfffffffcU);
    u32 a[4];
    s32 k;

    for (k = 0; k < 4; k++) { a[k] = load_u32_unaligned(p + k, sh, rsh); }
    dst_st &= 0xfffffffcU; src_st &= 0xfffffffcU;
    while (h-- > 0) {
        p = (const u32 *)((u32)p + src_st);
        for (k = 0; k < 4; k++) {
            u32 b = load_u32_unaligned(p + k, sh, rsh);
            dst[k] = ((a[k] & 0xfefefefeU) >> 1) + ((b & 0xfefefefeU) >> 1) + (a[k] & b & 0x01010101U);
            a[k] = b;
        }
        dst = (u32 *)((u32)dst + dst_st);
    }
}

/* @target 0x883646b8 0x2d0 mpeg4_mc_16x16_x_rnd0 */
void mpeg4_mc_16x16_x_rnd0(u32 *dst, u32 dst_st, u32 src, u32 src_st, s32 h)
{
    u32 sh = (src & 3U) * 8U, rsh = (32U - sh) & 31U;
    const u32 *p = (const u32 *)(src & 0xfffffffcU);

    dst_st &= 0xfffffffcU; src_st &= 0xfffffffcU;
    while (h-- > 0) {
        u32 a0 = load_u32_unaligned(p, sh, rsh), a1 = load_u32_unaligned(p + 1, sh, rsh);
        u32 a2 = load_u32_unaligned(p + 2, sh, rsh), a3 = load_u32_unaligned(p + 3, sh, rsh);
        u32 b0 = (a0 >> 8) | (a1 << 24), b1 = (a1 >> 8) | (a2 << 24);
        u32 b2 = (a2 >> 8) | (a3 << 24), b3 = (a3 >> 8) | (p[4] << ((24U - sh) & 31U));
        dst[0] = ((a0 & 0xfefefefeU) >> 1) + ((b0 & 0xfefefefeU) >> 1) + (a0 & b0 & 0x01010101U);
        dst[1] = ((a1 & 0xfefefefeU) >> 1) + ((b1 & 0xfefefefeU) >> 1) + (a1 & b1 & 0x01010101U);
        dst[2] = ((a2 & 0xfefefefeU) >> 1) + ((b2 & 0xfefefefeU) >> 1) + (a2 & b2 & 0x01010101U);
        dst[3] = ((a3 & 0xfefefefeU) >> 1) + ((b3 & 0xfefefefeU) >> 1) + (a3 & b3 & 0x01010101U);
        p = (const u32 *)((u32)p + src_st);
        dst = (u32 *)((u32)dst + dst_st);
    }
}

/* @target 0x88364988 0x1c4 mpeg4_mc_16x16_copy */
void mpeg4_mc_16x16_copy(u32 *dst, u32 dst_st, u32 src, u32 src_st, u32 h)
{
    u32 sh = (src & 3U) * 8U, rsh = (32U - sh) & 31U;
    const u32 *p = (const u32 *)(src & 0xfffffffcU);

    dst_st &= 0xfffffffcU; src_st &= 0xfffffffcU;
    while (h-- > 0) {
        dst[0] = load_u32_unaligned(p, sh, rsh);
        dst[1] = load_u32_unaligned(p + 1, sh, rsh);
        dst[2] = load_u32_unaligned(p + 2, sh, rsh);
        dst[3] = load_u32_unaligned(p + 3, sh, rsh);
        p = (const u32 *)((u32)p + src_st);
        dst = (u32 *)((u32)dst + dst_st);
    }
}

/* @target 0x88364b4c 0x314 mpeg4_mc_16x16_y_rnd1 */
void mpeg4_mc_16x16_y_rnd1(u32 *dst, u32 dst_st, u32 src, u32 src_st, s32 h)
{
    u32 sh = (src & 3U) * 8U, rsh = (32U - sh) & 31U;
    const u32 *p = (const u32 *)(src & 0xfffffffcU);
    u32 a[4];
    s32 k;

    for (k = 0; k < 4; k++) { a[k] = load_u32_unaligned(p + k, sh, rsh); }
    dst_st &= 0xfffffffcU; src_st &= 0xfffffffcU;
    while (h-- > 0) {
        p = (const u32 *)((u32)p + src_st);
        for (k = 0; k < 4; k++) {
            u32 b = load_u32_unaligned(p + k, sh, rsh);
            dst[k] = ((a[k] & 0xfefefefeU) >> 1) + ((b & 0xfefefefeU) >> 1) + ((a[k] | b) & 0x01010101U);
            a[k] = b;
        }
        dst = (u32 *)((u32)dst + dst_st);
    }
}

/* @target 0x88364e60 0x2d0 mpeg4_mc_16x16_x_rnd1 */
void mpeg4_mc_16x16_x_rnd1(u32 *dst, u32 dst_st, u32 src, u32 src_st, s32 h)
{
    u32 sh = (src & 3U) * 8U, rsh = (32U - sh) & 31U;
    const u32 *p = (const u32 *)(src & 0xfffffffcU);

    dst_st &= 0xfffffffcU; src_st &= 0xfffffffcU;
    while (h-- > 0) {
        u32 a0 = load_u32_unaligned(p, sh, rsh), a1 = load_u32_unaligned(p + 1, sh, rsh);
        u32 a2 = load_u32_unaligned(p + 2, sh, rsh), a3 = load_u32_unaligned(p + 3, sh, rsh);
        u32 b0 = (a0 >> 8) | (a1 << 24), b1 = (a1 >> 8) | (a2 << 24);
        u32 b2 = (a2 >> 8) | (a3 << 24), b3 = (a3 >> 8) | (p[4] << ((24U - sh) & 31U));
        dst[0] = ((a0 & 0xfefefefeU) >> 1) + ((b0 & 0xfefefefeU) >> 1) + ((a0 | b0) & 0x01010101U);
        dst[1] = ((a1 & 0xfefefefeU) >> 1) + ((b1 & 0xfefefefeU) >> 1) + ((a1 | b1) & 0x01010101U);
        dst[2] = ((a2 & 0xfefefefeU) >> 1) + ((b2 & 0xfefefefeU) >> 1) + ((a2 | b2) & 0x01010101U);
        dst[3] = ((a3 & 0xfefefefeU) >> 1) + ((b3 & 0xfefefefeU) >> 1) + ((a3 | b3) & 0x01010101U);
        p = (const u32 *)((u32)p + src_st);
        dst = (u32 *)((u32)dst + dst_st);
    }
}

/* @target 0x88365130 0x3d8 mpeg4_mc_16x16_xy */
void mpeg4_mc_16x16_xy(u32 *dst, u32 dst_st, u32 src, u32 src_st, s32 h, u32 rnd)
{
    mpeg4_mc_8x8_xy(dst,     dst_st, src,     src_st, h, rnd);
    mpeg4_mc_8x8_xy(dst + 2, dst_st, src + 8, src_st, h, rnd);
}
