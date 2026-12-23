#include "me_types.h"

extern void vme_dma_stride_a(u32 desc, u32 count, u32 stride, u32 a3, u32 a4, u32 a5);
extern void vme_dma_stride_d(u32 desc, u32 count, u32 stride, u32 a3, u32 a4, u32 a5);

extern s32  mpeg4_acdc_get_luma_dc_scaler(u32 acdc, s32 qp);
extern s32  mpeg4_acdc_get_chroma_dc_scaler(u32 acdc, s32 qp);
extern void mpeg4_acdc_predict_dc(u32 acdc, s32 dc_scaler, s32 diag_dc, s16 *left_dc, s16 *top_dc);
extern void mpeg4_acdc_apply_ac_pred_flag(u32 acdc, s32 ac_pred);
extern void mpeg4_acdc_decode_rvlc_block(u32 acdc, u32 bs, s32 intra, s32 start_idx, u32 scan_tbl);
extern u32  mpeg4_acdc_decode_vlc_dc_block(u32 acdc, u32 bs);
extern u32  mpeg4_acdc_decode_rvlc_dc_block(u32 acdc, u32 bs);

extern const u32 g_mpeg4_resync_stuffing_tbl[8];
extern const s32 g_mpeg4_vlc_max_level_intra[64];
extern const s32 g_mpeg4_vlc_max_level_inter[128];
extern const s32 g_mpeg4_vlc_max_run_intra[64];
extern const s32 g_mpeg4_vlc_max_run_inter[64];

#define VME_CTRL_REG (*(volatile u32 *)0x440ff004)

static u32 bswap32(u32 v)
{
    return (v << 24) | ((v & 0xff00U) << 8) | ((v >> 8) & 0xff00U) | (v >> 24);
}

/* Forward declarations */
void mpeg4_bs_refill(u32 bs, u32 need);
u32  mpeg4_bs_read_tail_word(u32 bs);
u32  mpeg4_bs_byte_align(u32 bs);
void mpeg4_acdc_zero_16b_chunks(u32 *dst, u32 nbytes);
void mpeg4_acdc_add_pred_row(u32 acdc, s16 *pred);
void mpeg4_acdc_add_pred_col(u32 acdc, s16 *pred);
void mpeg4_acdc_save_pred_row(u32 acdc, s16 *pred);
void mpeg4_acdc_save_pred_col(u32 acdc, s16 *pred);
void mpeg4_acdc_reset_block_pred(u32 acdc, s32 mb_x);
u32  mpeg4_acdc_dequant_dense(u32 acdc, s16 *block);
u32  mpeg4_acdc_dequant_sparse(u32 acdc, s16 *block, u32 mask);
u32  mpeg4_acdc_dequant_inter(u32 acdc, s16 *block, u32 mask);
u32  mpeg4_acdc_decode_dc_size_luma(u32 acdc, u32 bs);
u32  mpeg4_acdc_decode_dc_size_chroma(u32 acdc, u32 bs);
s32  mpeg4_acdc_decode_dc_diff(u32 acdc, u32 bs, u32 size);
void mpeg4_acdc_decode_dc_coeff(u32 acdc, u32 bs, s32 blk);
void mpeg4_acdc_decode_ac_dispatch(u32 acdc, u32 bs, s32 intra, s32 start_idx, u32 scan_tbl);
u32  mpeg4_acdc_decode_dc_dispatch(u32 acdc, u32 bs);
void mpeg4_acdc_decode_vlc_block(u32 acdc, u32 bs, s32 intra, s32 start_idx, u32 scan_tbl);

/* @target 0x88358824 0x4c mpeg4_vme_kick_inter16_pred_in */
void mpeg4_vme_kick_inter16_pred_in(s32 count, u32 stride, u32 desc)
{
    VME_CTRL_REG |= 0x8000U;
    vme_dma_stride_a(desc, (u32)(count << 2), stride, 1, 0x400, 4);
}

/* @target 0x88358870 0x4c mpeg4_vme_kick_inter8_out */
void mpeg4_vme_kick_inter8_out(s32 count, u32 stride, u32 desc)
{
    VME_CTRL_REG |= 0x8000U;
    vme_dma_stride_d(desc, (u32)(count << 1), stride, 1, 0x400, 2);
}

/* @target 0x883588bc 0x4c mpeg4_vme_kick_inter16_out */
void mpeg4_vme_kick_inter16_out(s32 count, u32 stride, u32 desc)
{
    VME_CTRL_REG |= 0x8000U;
    vme_dma_stride_d(desc, (u32)(count << 2), stride, 1, 0x400, 4);
}

/* @target 0x88358908 0x30 mpeg4_bs_restore */
u32 mpeg4_bs_restore(u32 bs, const u32 *saved)
{
    *(u32 *)(bs + 0x04) = saved[1];
    *(u32 *)(bs + 0x08) = saved[2];
    *(u32 *)(bs + 0x0c) = saved[3];
    *(u32 *)(bs + 0x10) = saved[4];
    *(u32 *)(bs + 0x14) = saved[5];
    return bs;
}

/* @target 0x88358938 0x54 mpeg4_bs_skip_bits */
void mpeg4_bs_skip_bits(u32 bs, u32 n)
{
    s32 rem = *(s32 *)(bs + 0x10) - (s32)n;
    if (rem > 0) {
        *(u32 *)(bs + 0x10) = (u32)rem;
        *(u32 *)(bs + 0x04) = (*(u32 *)(bs + 0x04) << (n & 31)) | (*(u32 *)(bs + 0x08) >> ((u32)rem & 31));
    } else {
        mpeg4_bs_refill(bs, (u32)(-rem));
    }
}

/* @target 0x8835898c 0xbc mpeg4_bs_refill */
void mpeg4_bs_refill(u32 bs, u32 need)
{
    u32 next_ptr = *(u32 *)(bs + 0x0c) + 4;
    u32 w;

    *(u32 *)(bs + 0x04) = *(u32 *)(bs + 0x08) << (need & 31);
    *(u32 *)(bs + 0x10) = 32U - need;
    *(u32 *)(bs + 0x0c) = next_ptr;
    if (next_ptr < (*(u32 *)(bs + 0x14) & 0xfffffffcU)) {
        w = *(const u32 *)next_ptr;
    } else {
        w = mpeg4_bs_read_tail_word(bs);
    }
    w = bswap32(w);
    *(u32 *)(bs + 0x08) = w;
    if (need != 0) {
        *(u32 *)(bs + 0x04) |= w >> (*(u32 *)(bs + 0x10) & 31);
    }
}

/* @target 0x88358a48 0x44 mpeg4_bs_read_tail_word */
u32 mpeg4_bs_read_tail_word(u32 bs)
{
    u32 tail = *(u32 *)(bs + 0x14) & 3U;
    if (*(u32 *)(bs + 0x0c) == (*(u32 *)(bs + 0x14) & 0xfffffffcU) && tail != 0) {
        u32 sh = 32U - tail * 8;
        return (*(const u32 *)(*(u32 *)(bs + 0x0c)) << (sh & 31)) >> (sh & 31);
    }
    return 0;
}

/* @target 0x88358a8c 0x144 mpeg4_bs_init */
void mpeg4_bs_init(u32 bs, u32 start, s32 bit_off, u32 end)
{
    u32 aligned = start & 0xfffffffcU;
    u32 next_ptr = aligned + 4;
    u32 w = bswap32(*(const u32 *)aligned);
    u32 skip;

    *(u32 *)(bs + 0x0c) = next_ptr;
    *(u32 *)(bs + 0x10) = 32;
    *(u32 *)(bs + 0x04) = w;
    *(u32 *)(bs + 0x14) = end;
    if (end < next_ptr) {
        u32 sh = (next_ptr - end) * 8;
        *(u32 *)(bs + 0x04) = (w >> (sh & 31)) << (sh & 31);
    }
    if (next_ptr < (end & 0xfffffffcU)) {
        w = *(const u32 *)next_ptr;
    } else {
        w = mpeg4_bs_read_tail_word(bs);
    }
    *(u32 *)(bs + 0x08) = bswap32(w);
    skip = (start & 3U) * 8 + (u32)bit_off;
    if (skip != 0) {
        mpeg4_bs_skip_bits(bs, skip);
    }
}

/* @target 0x88358bd0 0x3c mpeg4_bs_get_pos */
void mpeg4_bs_get_pos(u32 bs, u32 *byte_pos, u32 *bit_pos)
{
    u32 pos = (u32)(*(s32 *)(bs + 0x0c) - ((*(s32 *)(bs + 0x10) + 7) >> 3));
    u32 bit = (u32)(-(*(s32 *)(bs + 0x10))) & 7U;
    if (*(u32 *)(bs + 0x14) <= pos) {
        pos = *(u32 *)(bs + 0x14);
        bit = 0;
    }
    *byte_pos = pos;
    *bit_pos = bit;
}

/* @target 0x88358c0c 0x64 mpeg4_bs_byte_align */
u32 mpeg4_bs_byte_align(u32 bs)
{
    u32 rem = *(u32 *)(bs + 0x10);
    u32 pad = rem & 7U;
    if (pad != 0) {
        mpeg4_bs_skip_bits(bs, pad);
    }
    return pad;
}

/* @target 0x88358c70 0x74 mpeg4_bs_check_next_resync */
u32 mpeg4_bs_check_next_resync(u32 bs, u32 marker_bits)
{
    u32 pad = (*(u32 *)(bs + 0x10) - 1U) & 7U;
    u32 val = *(u32 *)(bs + 4) >> ((~(pad + marker_bits)) & 31);
    u32 prefix = val >> (marker_bits & 31);

    if (prefix == g_mpeg4_resync_stuffing_tbl[pad]) {
        return (val << ((32U - marker_bits) & 31)) >> ((32U - marker_bits) & 31);
    }
    if (pad == 7 && prefix == 0) {
        return val >> (pad + 1);
    }
    return 0xffffffffU;
}

/* @target 0x88358ce4 0xc8 mpeg4_bs_find_next_start_code */
u32 mpeg4_bs_find_next_start_code(u32 bs)
{
    mpeg4_bs_byte_align(bs);
    while ((u32)(*(s32 *)(bs + 0x0c) - ((*(s32 *)(bs + 0x10) + 7) >> 3)) < *(u32 *)(bs + 0x14)) {
        u32 w = *(u32 *)(bs + 4);
        if ((w >> 8) == 1) {
            return w;
        }
        mpeg4_bs_skip_bits(bs, 8);
    }
    return 0;
}

/* @target 0x88358dac 0xcc mpeg4_bs_seek_resync */
void mpeg4_bs_seek_resync(u32 bs, u32 marker_bits)
{
    mpeg4_bs_byte_align(bs);
    while ((u32)(*(s32 *)(bs + 0x0c) - ((*(s32 *)(bs + 0x10) + 7) >> 3)) < *(u32 *)(bs + 0x14)) {
        u32 w = *(u32 *)(bs + 4);
        if ((w >> ((33U - marker_bits) & 31)) == 0) {
            return;
        }
        mpeg4_bs_skip_bits(bs, 8);
    }
}

/* @target 0x88358e78 0x30 mpeg4_acdc_zero_16b_chunks */
void mpeg4_acdc_zero_16b_chunks(u32 *dst, u32 nbytes)
{
    u32 cnt = nbytes >> 4;
    while (cnt != 0) {
        cnt--;
        dst[0] = 0; dst[1] = 0; dst[2] = 0; dst[3] = 0;
        dst += 4;
    }
}

/* @target 0x88358ea8 0x98 mpeg4_acdc_reset_frame */
void mpeg4_acdc_reset_frame(u32 acdc)
{
    s32 mb_w = *(s32 *)(acdc + 0x188c);
    s32 i;
    u16 *py = *(u16 **)(acdc + 0x18a4);
    u16 *pu = *(u16 **)(acdc + 0x18a8);
    u16 *pv = *(u16 **)(acdc + 0x18ac);

    mpeg4_acdc_zero_16b_chunks((u32 *)py, (u32)(mb_w << 5));
    mpeg4_acdc_zero_16b_chunks((u32 *)pu, (u32)(mb_w << 4));
    mpeg4_acdc_zero_16b_chunks((u32 *)pv, (u32)(mb_w << 4));
    for (i = 0; i < mb_w; i++) {
        py[i * 16] = 0x400;
        py[i * 16 + 8] = 0x400;
        pu[i * 8] = 0x400;
        pv[i * 8] = 0x400;
    }
}

/* @target 0x88358f40 0x84 mpeg4_acdc_reset_row */
void mpeg4_acdc_reset_row(u32 acdc)
{
    s32 i;
    for (i = 0; i < 6; i++) {
        *(u16 *)(acdc + 0x1894 + i * 2) = 0x400;
    }
    mpeg4_acdc_zero_16b_chunks((u32 *)(acdc + 0x18b0), 0x10);
    mpeg4_acdc_zero_16b_chunks((u32 *)(acdc + 0x18c0), 0x10);
    mpeg4_acdc_zero_16b_chunks((u32 *)(acdc + 0x18d0), 0x10);
    mpeg4_acdc_zero_16b_chunks((u32 *)(acdc + 0x18e0), 0x10);
    *(u16 *)(acdc + 0x18b0) = 0x400;
    *(u16 *)(acdc + 0x18c0) = 0x400;
    *(u16 *)(acdc + 0x18d0) = 0x400;
    *(u16 *)(acdc + 0x18e0) = 0x400;
}

/* @target 0x88358fc4 0x90 mpeg4_acdc_apply_ac_pred */
void mpeg4_acdc_apply_ac_pred(u32 acdc, s16 *left_pred, s16 *top_pred)
{
    s32 dir = *(s32 *)(acdc + 0x18f8);
    if (dir == 1) {
        mpeg4_acdc_add_pred_col(acdc, left_pred);
    } else if (dir == 2) {
        mpeg4_acdc_add_pred_row(acdc, top_pred);
    }
    mpeg4_acdc_save_pred_col(acdc, left_pred);
    mpeg4_acdc_save_pred_row(acdc, top_pred);
}

/* @target 0x88359054 0x50 mpeg4_acdc_div_round */
s32 mpeg4_acdc_div_round(s32 num, s32 den)
{
    if (den != 0) {
        s32 d2 = den << 1;
        if (num < 0) {
            return -((den - num * 2) / d2);
        }
        return (num * 2 + den) / d2;
    }
    return num;
}

/* @target 0x883590a4 0x1d0 mpeg4_acdc_add_pred_row */
void mpeg4_acdc_add_pred_row(u32 acdc, s16 *pred)
{
    s32 n = *(s32 *)(acdc + 0x18f0);
    s32 qp = *(s32 *)(acdc + 0x18fc);
    u32 *levels = (u32 *)(acdc + 0x1684);
    u32 *pos = (u32 *)(acdc + 0x1784);
    s32 seen[8];
    s32 i, k;

    for (i = 0; i < 8; i++) { seen[i] = 0; }
    for (i = 0; i < n; i++) {
        u32 p = pos[i];
        if ((p & 0xfffffff8U) == 0) {
            s32 lv = (s32)(levels[i] >> 1);
            if ((levels[i] & 1) != 0) { lv = -lv; }
            lv += mpeg4_acdc_div_round((s32)pred[p], qp);
            if (lv == 0) {
                n--;
                levels[i] = levels[n];
                pos[i] = pos[n];
                *(s32 *)(acdc + 0x18f0) = n;
                i--;
            } else {
                levels[i] = (lv < 0) ? ((u32)(-lv * 2) | 1U) : (u32)(lv * 2);
            }
            seen[p] = 1;
        }
    }
    for (k = 1; k < 8; k++) {
        if (seen[k] == 0 && pred[k] != 0) {
            s32 lv = mpeg4_acdc_div_round((s32)pred[k], qp);
            if (lv != 0) {
                levels[n] = (lv < 0) ? ((u32)(-lv * 2) | 1U) : (u32)(lv * 2);
                pos[n] = (u32)k;
                n++;
            }
        }
    }
    *(s32 *)(acdc + 0x18f0) = n;
}

/* @target 0x88359274 0x1d4 mpeg4_acdc_add_pred_col */
void mpeg4_acdc_add_pred_col(u32 acdc, s16 *pred)
{
    s32 n = *(s32 *)(acdc + 0x18f0);
    s32 qp = *(s32 *)(acdc + 0x18fc);
    u32 *levels = (u32 *)(acdc + 0x1684);
    u32 *pos = (u32 *)(acdc + 0x1784);
    s32 seen[8];
    s32 i, k;

    for (i = 0; i < 8; i++) { seen[i] = 0; }
    for (i = 0; i < n; i++) {
        u32 p = pos[i];
        if ((p & 7U) == 0) {
            s32 row = (s32)(p >> 3);
            s32 lv = (s32)(levels[i] >> 1);
            if ((levels[i] & 1) != 0) { lv = -lv; }
            lv += mpeg4_acdc_div_round((s32)pred[row], qp);
            if (lv == 0) {
                n--;
                levels[i] = levels[n];
                pos[i] = pos[n];
                *(s32 *)(acdc + 0x18f0) = n;
                i--;
            } else {
                levels[i] = (lv < 0) ? ((u32)(-lv * 2) | 1U) : (u32)(lv * 2);
            }
            seen[row] = 1;
        }
    }
    for (k = 1; k < 8; k++) {
        if (seen[k] == 0 && pred[k] != 0) {
            s32 lv = mpeg4_acdc_div_round((s32)pred[k], qp);
            if (lv != 0) {
                levels[n] = (lv < 0) ? ((u32)(-lv * 2) | 1U) : (u32)(lv * 2);
                pos[n] = (u32)(k << 3);
                n++;
            }
        }
    }
    *(s32 *)(acdc + 0x18f0) = n;
}

/* @target 0x88359448 0x84 mpeg4_acdc_save_pred_row */
void mpeg4_acdc_save_pred_row(u32 acdc, s16 *pred)
{
    s32 n = *(s32 *)(acdc + 0x18f0);
    s16 qp = (s16)*(s32 *)(acdc + 0x18fc);
    u32 *levels = (u32 *)(acdc + 0x1684);
    u32 *pos = (u32 *)(acdc + 0x1784);
    s32 i;

    for (i = 1; i < 8; i++) { pred[i] = 0; }
    for (i = 0; i < n; i++) {
        if ((pos[i] & 0xfffffff8U) == 0) {
            s16 lv = (s16)(levels[i] >> 1);
            if ((levels[i] & 1) != 0) { lv = (s16)-lv; }
            pred[pos[i]] = (s16)(lv * qp);
        }
    }
}

/* @target 0x883594cc 0x84 mpeg4_acdc_save_pred_col */
void mpeg4_acdc_save_pred_col(u32 acdc, s16 *pred)
{
    s32 n = *(s32 *)(acdc + 0x18f0);
    s16 qp = (s16)*(s32 *)(acdc + 0x18fc);
    u32 *levels = (u32 *)(acdc + 0x1684);
    u32 *pos = (u32 *)(acdc + 0x1784);
    s32 i;

    for (i = 1; i < 8; i++) { pred[i] = 0; }
    for (i = 0; i < n; i++) {
        if ((pos[i] & 7U) == 0) {
            s16 lv = (s16)(levels[i] >> 1);
            if ((levels[i] & 1) != 0) { lv = (s16)-lv; }
            pred[pos[i] >> 3] = (s16)(lv * qp);
        }
    }
}

/* @target 0x88359550 0xc0 mpeg4_acdc_reset_block_pred */
void mpeg4_acdc_reset_block_pred(u32 acdc, s32 mb_x)
{
    u32 *py = (u32 *)(*(u32 *)(acdc + 0x18a4) + mb_x * 0x20);
    u32 *pu = (u32 *)(*(u32 *)(acdc + 0x18a8) + mb_x * 0x10);
    u32 *pv = (u32 *)(*(u32 *)(acdc + 0x18ac) + mb_x * 0x10);

    *(u16 *)(acdc + 0x1894) = *(u16 *)(py + 4);
    *(u16 *)(acdc + 0x189c) = *(u16 *)pu;
    *(u16 *)(acdc + 0x189e) = *(u16 *)pv;
    py[0] = 0x400; py[1] = 0; py[2] = 0; py[3] = 0;
    py[4] = 0x400; py[5] = 0; py[6] = 0; py[7] = 0;
    pu[0] = 0x400; pu[1] = 0; pu[2] = 0; pu[3] = 0;
    pv[0] = 0x400; pv[1] = 0; pv[2] = 0; pv[3] = 0;
    *(u32 *)(acdc + 0x18b0) = 0x400; *(u32 *)(acdc + 0x18b4) = 0;
    *(u32 *)(acdc + 0x18b8) = 0;     *(u32 *)(acdc + 0x18bc) = 0;
    *(u32 *)(acdc + 0x18c0) = 0x400; *(u32 *)(acdc + 0x18c4) = 0;
    *(u32 *)(acdc + 0x18c8) = 0;     *(u32 *)(acdc + 0x18cc) = 0;
    *(u32 *)(acdc + 0x18d0) = 0x400; *(u32 *)(acdc + 0x18d4) = 0;
    *(u32 *)(acdc + 0x18d8) = 0;     *(u32 *)(acdc + 0x18dc) = 0;
    *(u32 *)(acdc + 0x18e0) = 0x400; *(u32 *)(acdc + 0x18e4) = 0;
    *(u32 *)(acdc + 0x18e8) = 0;     *(u32 *)(acdc + 0x18ec) = 0;
}

/* @target 0x88359610 0x2b0 mpeg4_acdc_decode_dp_dc */
u32 mpeg4_acdc_decode_dp_dc(u32 acdc, u32 bs, s32 qp, s32 mb_x, u32 *dc_out, u32 *dir_out)
{
    s32 dc_sc, diag;
    s16 *top;

    *(s32 *)(acdc + 0x18fc) = qp;
    dc_sc = mpeg4_acdc_get_luma_dc_scaler(acdc, qp);

    top = (s16 *)(*(u32 *)(acdc + 0x18a4) + mb_x * 0x20);
    diag = *(s16 *)(acdc + 0x1894);
    *(u16 *)(acdc + 0x1898) = *(u16 *)(acdc + 0x18b0);
    *(u16 *)(acdc + 0x1896) = (u16)top[0];
    *(u32 *)(acdc + 0x18f0) = 0;
    mpeg4_acdc_decode_dc_coeff(acdc, bs, 0);
    mpeg4_acdc_predict_dc(acdc, dc_sc, diag, (s16 *)(acdc + 0x18b0), top);
    dc_out[0] = *(u32 *)(acdc + 0x18f4);
    dir_out[0] = *(u32 *)(acdc + 0x18f8);

    diag = *(s16 *)(acdc + 0x1896);
    *(u16 *)(acdc + 0x1894) = (u16)top[8];
    *(u32 *)(acdc + 0x18f0) = 0;
    mpeg4_acdc_decode_dc_coeff(acdc, bs, 1);
    mpeg4_acdc_predict_dc(acdc, dc_sc, diag, (s16 *)(acdc + 0x18b0), top + 8);
    dc_out[1] = *(u32 *)(acdc + 0x18f4);
    dir_out[1] = *(u32 *)(acdc + 0x18f8);

    diag = *(s16 *)(acdc + 0x1898);
    *(u16 *)(acdc + 0x189a) = (u16)top[0];
    *(u32 *)(acdc + 0x18f0) = 0;
    mpeg4_acdc_decode_dc_coeff(acdc, bs, 2);
    mpeg4_acdc_predict_dc(acdc, dc_sc, diag, (s16 *)(acdc + 0x18c0), top);
    dc_out[2] = *(u32 *)(acdc + 0x18f4);
    dir_out[2] = *(u32 *)(acdc + 0x18f8);

    diag = *(s16 *)(acdc + 0x189a);
    *(u32 *)(acdc + 0x18f0) = 0;
    mpeg4_acdc_decode_dc_coeff(acdc, bs, 3);
    mpeg4_acdc_predict_dc(acdc, dc_sc, diag, (s16 *)(acdc + 0x18c0), top + 8);
    dc_out[3] = *(u32 *)(acdc + 0x18f4);
    dir_out[3] = *(u32 *)(acdc + 0x18f8);

    dc_sc = mpeg4_acdc_get_chroma_dc_scaler(acdc, qp);
    top = (s16 *)(*(u32 *)(acdc + 0x18a8) + mb_x * 0x10);
    diag = *(s16 *)(acdc + 0x189c);
    *(u16 *)(acdc + 0x189c) = (u16)top[0];
    *(u32 *)(acdc + 0x18f0) = 0;
    mpeg4_acdc_decode_dc_coeff(acdc, bs, 4);
    mpeg4_acdc_predict_dc(acdc, dc_sc, diag, (s16 *)(acdc + 0x18d0), top);
    dc_out[4] = *(u32 *)(acdc + 0x18f4);
    dir_out[4] = *(u32 *)(acdc + 0x18f8);

    top = (s16 *)(*(u32 *)(acdc + 0x18ac) + mb_x * 0x10);
    diag = *(s16 *)(acdc + 0x189e);
    *(u16 *)(acdc + 0x189e) = (u16)top[0];
    *(u32 *)(acdc + 0x18f0) = 0;
    mpeg4_acdc_decode_dc_coeff(acdc, bs, 5);
    mpeg4_acdc_predict_dc(acdc, dc_sc, diag, (s16 *)(acdc + 0x18e0), top);
    dc_out[5] = *(u32 *)(acdc + 0x18f4);
    dir_out[5] = *(u32 *)(acdc + 0x18f8);

    return *(u32 *)(acdc + 0x1908);
}

static u32 dequant_finish_intra(u32 acdc, s16 *blk)
{
    s32 n = *(s32 *)(acdc + 0x18f0);
    blk[0] = (s16)*(s32 *)(acdc + 0x18f4);
    if (n == 0) {
        return *(u32 *)(acdc + 4);
    }
    if (n < 9) {
        return mpeg4_acdc_dequant_sparse(acdc, blk, *(u32 *)(acdc + 4));
    }
    return mpeg4_acdc_dequant_dense(acdc, blk);
}

/* @target 0x883598c0 0xc28 mpeg4_acdc_decode_intra_dp_ac */
u32 mpeg4_acdc_decode_intra_dp_ac(u32 acdc, u32 bs, s16 *coeff, u32 *mask_out,
                                  s32 qp, u32 cbp, const u32 *dc_in, const s32 *dir_in,
                                  s32 mb_x, s32 use_dp)
{
    s32 b;
    static const u32 cbp_bit[6] = { 0x800, 0x400, 0x200, 0x100, 0x80, 0x40 };
    static const u32 left_off[6] = { 0x18b0, 0x18b0, 0x18c0, 0x18c0, 0x18d0, 0x18e0 };
    static const u32 diag_off[6] = { 0x1894, 0x1896, 0x1898, 0x189a, 0x189c, 0x189e };

    *(s32 *)(acdc + 0x18fc) = qp;
    if (use_dp == 0) {
        s32 ac_pred = dir_in[0];
        s32 dc_sc_l = mpeg4_acdc_get_luma_dc_scaler(acdc, qp);
        s32 dc_sc_c = mpeg4_acdc_get_chroma_dc_scaler(acdc, qp);
        for (b = 0; b < 6; b++) {
            s16 *left = (s16 *)(acdc + left_off[b]);
            s16 *top;
            s32 diag = *(s16 *)(acdc + diag_off[b]);
            s32 sc = (b < 4) ? dc_sc_l : dc_sc_c;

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
            if ((cbp & cbp_bit[b]) == 0) {
                *(u32 *)(acdc + 0x18f0) = 0;
                *(u32 *)(acdc + 0x18f4) = 0;
                mpeg4_acdc_predict_dc(acdc, sc, diag, left, top);
                mpeg4_acdc_apply_ac_pred_flag(acdc, ac_pred);
            } else {
                u32 last = mpeg4_acdc_decode_dc_dispatch(acdc, bs);
                s32 has_dc = (*(s32 *)(acdc + 0x18f4) != 0);
                mpeg4_acdc_predict_dc(acdc, sc, diag, left, top);
                mpeg4_acdc_apply_ac_pred_flag(acdc, ac_pred);
                if (last == 0) {
                    mpeg4_acdc_decode_ac_dispatch(acdc, bs, 1, has_dc,
                        acdc + *(u32 *)(acdc + 0x18f8) * 0x100 + 0x104);
                }
            }
            mpeg4_acdc_apply_ac_pred(acdc, left, top);
            mask_out[b] = dequant_finish_intra(acdc, coeff + b * 64);
        }
    } else {
        for (b = 0; b < 6; b++) {
            s16 *left = (s16 *)(acdc + left_off[b]);
            s16 *top;

            *(u32 *)(acdc + 0x18f0) = 0;
            *(u32 *)(acdc + 0x18f4) = dc_in[b];
            *(s32 *)(acdc + 0x18f8) = dir_in[b];
            if (b == 0) {
                top = (s16 *)(*(u32 *)(acdc + 0x18a4) + mb_x * 0x20);
                *(u16 *)(acdc + 0x1898) = (u16)left[0];
                *(u16 *)(acdc + 0x1896) = (u16)top[0];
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
            if ((cbp & cbp_bit[b]) != 0) {
                mpeg4_acdc_decode_ac_dispatch(acdc, bs, 1, 1,
                    acdc + (u32)dir_in[b] * 0x100 + 0x104);
            }
            mpeg4_acdc_apply_ac_pred(acdc, left, top);
            mask_out[b] = dequant_finish_intra(acdc, coeff + b * 64);
        }
    }
    return *(u32 *)(acdc + 0x1908);
}

/* @target 0x8835a4e8 0x1ec mpeg4_acdc_decode_inter_dp */
u32 mpeg4_acdc_decode_inter_dp(u32 acdc, u32 bs, s16 *coeff, u32 *mask_out, s32 qp, u32 cbp, s32 mb_x)
{
    s32 b;
    static const u32 cbp_bit[6] = { 0x800, 0x400, 0x200, 0x100, 0x80, 0x40 };

    *(s32 *)(acdc + 0x18fc) = qp;
    for (b = 0; b < 6; b++) {
        if ((cbp & cbp_bit[b]) != 0) {
            mpeg4_acdc_decode_ac_dispatch(acdc, bs, 0, 0, acdc + 0x104);
            mask_out[b] = mpeg4_acdc_dequant_inter(acdc, coeff + b * 64, 0);
        }
    }
    mpeg4_acdc_reset_block_pred(acdc, mb_x);
    return *(u32 *)(acdc + 0x1908);
}

/* @target 0x8835a6d4 0x7c mpeg4_acdc_dequant_dense */
u32 mpeg4_acdc_dequant_dense(u32 acdc, s16 *block)
{
    u32 qp = *(u32 *)(acdc + 0x18fc);
    s32 i = *(s32 *)(acdc + 0x18f0) - 1;
    u32 *levels = (u32 *)(acdc + 0x1684);
    u32 *pos = (u32 *)(acdc + 0x1784);

    while (i >= 0) {
        u32 sign = levels[i] & 1U;
        s32 lim = (s32)sign + 0x7ff;
        s32 lv = (s32)(levels[i] >> 1);
        s16 s = (s16)-(s32)sign;
        if (lv > lim) { lv = lim; }
        lv = (lv * 2 + 1) * (s32)qp - (s32)((qp & 1U) ^ 1U);
        if (lv > lim) { lv = lim; }
        block[pos[i]] = (s16)(((s16)lv + s) ^ s);
        i--;
    }
    return 0xffffffffU;
}

/* @target 0x8835a750 0x94 mpeg4_acdc_dequant_sparse */
u32 mpeg4_acdc_dequant_sparse(u32 acdc, s16 *block, u32 mask)
{
    u32 qp = *(u32 *)(acdc + 0x18fc);
    s32 i = *(s32 *)(acdc + 0x18f0) - 1;
    u32 *levels = (u32 *)(acdc + 0x1684);
    u32 *pos = (u32 *)(acdc + 0x1784);
    u32 *mask_tbl = (u32 *)(acdc + 4);

    while (i >= 0) {
        u32 sign = levels[i] & 1U;
        s32 lim = (s32)sign + 0x7ff;
        s32 lv = (s32)(levels[i] >> 1);
        s16 s = (s16)-(s32)sign;
        u32 p = pos[i];
        if (lv > lim) { lv = lim; }
        lv = (lv * 2 + 1) * (s32)qp - (s32)((qp & 1U) ^ 1U);
        if (lv > lim) { lv = lim; }
        block[p] = (s16)(((s16)lv + s) ^ s);
        mask |= mask_tbl[p];
        i--;
    }
    return mask;
}

/* @target 0x8835a7e4 0x94 mpeg4_acdc_dequant_inter */
u32 mpeg4_acdc_dequant_inter(u32 acdc, s16 *block, u32 mask)
{
    s32 n = *(s32 *)(acdc + 0x18f0);
    u32 qp = *(u32 *)(acdc + 0x18fc);
    u32 *levels = (u32 *)(acdc + 0x1684);
    u32 *pos = (u32 *)(acdc + 0x1784);
    u32 *mask_tbl = (u32 *)(acdc + 4);
    s32 i;

    for (i = 0; i < n; i++) {
        u32 sign = levels[i] & 1U;
        s32 lim = (s32)sign + 0x7ff;
        s32 lv = (s32)(levels[i] >> 1);
        s16 s = (s16)-(s32)sign;
        u32 p = pos[i];
        if (lv > lim) { lv = lim; }
        lv = (lv * 2 + 1) * (s32)qp - (s32)((qp & 1U) ^ 1U);
        if (lv > lim) { lv = lim; }
        block[p] = (s16)(((s16)lv + s) ^ s);
        mask |= mask_tbl[p];
    }
    return mask;
}

/* @target 0x8835a878 0xb4 mpeg4_acdc_decode_dc_size_luma */
u32 mpeg4_acdc_decode_dc_size_luma(u32 acdc, u32 bs)
{
    u32 w = *(u32 *)(bs + 4);
    u32 entry;

    if ((w >> 21) < 0x40U) {
        entry = *(u32 *)(acdc + 0x584 + (w >> 21) * 4);
    } else {
        entry = *(u32 *)(acdc + 0x404 + (w >> 27) * 4);
    }
    if (entry == 0) {
        *(u32 *)(acdc + 0x1908) |= 0x100;
        return 0;
    }
    mpeg4_bs_skip_bits(bs, entry & 0x3f);
    return entry >> 16;
}

/* @target 0x8835a92c 0xc0 mpeg4_acdc_decode_dc_size_chroma */
u32 mpeg4_acdc_decode_dc_size_chroma(u32 acdc, u32 bs)
{
    u32 w = *(u32 *)(bs + 4);
    u32 top12 = w >> 20;
    u32 entry, nbits;

    if (top12 < 0x40U) {
        entry = *(u32 *)(acdc + 0x584 + top12 * 4);
    } else {
        entry = *(u32 *)(acdc + 0x484 + (w >> 26) * 4);
    }
    if (entry == 0) {
        *(u32 *)(acdc + 0x1908) |= 0x100;
        return 0;
    }
    nbits = (top12 < 0x40U ? 1U : 0U) + (entry & 0x3fU);
    mpeg4_bs_skip_bits(bs, nbits);
    return entry >> 16;
}

/* @target 0x8835a9ec 0x9c mpeg4_acdc_decode_dc_diff */
s32 mpeg4_acdc_decode_dc_diff(u32 acdc, u32 bs, u32 size)
{
    u32 v = *(u32 *)(bs + 4) >> ((0U - size) & 31);
    s32 neg;
    (void)acdc;

    mpeg4_bs_skip_bits(bs, size);
    neg = (s32)((~v << ((0U - size) & 31)) & 0x80000000U) >> ((~size) & 31);
    return (s32)(v + (u32)neg) - (neg >> (size & 31));
}

/* @target 0x8835aa88 0xec mpeg4_acdc_decode_dc_coeff */
void mpeg4_acdc_decode_dc_coeff(u32 acdc, u32 bs, s32 blk)
{
    u32 size = (blk < 4) ? mpeg4_acdc_decode_dc_size_luma(acdc, bs)
                         : mpeg4_acdc_decode_dc_size_chroma(acdc, bs);
    if (size == 0) {
        if (*(s32 *)(acdc + 0x1908) == 0) {
            *(u32 *)(acdc + 0x18f4) = 0;
        }
        return;
    }
    {
        s32 diff = mpeg4_acdc_decode_dc_diff(acdc, bs, size);
        if (size < 9) {
            *(s32 *)(acdc + 0x18f4) = diff;
        } else {
            s32 marker = (s32)*(u32 *)(bs + 4);
            mpeg4_bs_skip_bits(bs, 1);
            if (marker < 0) {
                *(s32 *)(acdc + 0x18f4) = diff;
            } else {
                *(u32 *)(acdc + 0x1908) |= 0x10;
            }
        }
    }
}

/* @target 0x8835ab74 0x38 mpeg4_acdc_decode_ac_dispatch */
void mpeg4_acdc_decode_ac_dispatch(u32 acdc, u32 bs, s32 intra, s32 start_idx, u32 scan_tbl)
{
    if (*(s32 *)(acdc + 0x1904) == 0) {
        mpeg4_acdc_decode_vlc_block(acdc, bs, intra, start_idx, scan_tbl);
    } else {
        mpeg4_acdc_decode_rvlc_block(acdc, bs, intra, start_idx, scan_tbl);
    }
}

/* @target 0x8835abac 0x38 mpeg4_acdc_decode_dc_dispatch */
u32 mpeg4_acdc_decode_dc_dispatch(u32 acdc, u32 bs)
{
    if (*(s32 *)(acdc + 0x1904) == 0) {
        return mpeg4_acdc_decode_vlc_dc_block(acdc, bs);
    }
    return mpeg4_acdc_decode_rvlc_dc_block(acdc, bs);
}

/* @target 0x8835abe4 0x310 mpeg4_acdc_decode_vlc_block */
void mpeg4_acdc_decode_vlc_block(u32 acdc, u32 bs, s32 intra, s32 start_idx, u32 scan_tbl)
{
    s32 n = 0;
    s32 idx = start_idx - 1;
    u32 *levels = (u32 *)(acdc + 0x1684);
    u32 *pos = (u32 *)(acdc + 0x1784);
    const u32 *scan = (const u32 *)scan_tbl;

    for (;;) {
        u32 w = *(u32 *)(bs + 4);
        s32 esc = 0;
        u32 entry, v, last, run, level;

        if ((w >> 25) == 3) {
            u32 mode = (w >> 23) & 3U;
            if (mode == 3) {
                s32 sign_mask, lv;
                if ((~w & 0x8004U) != 0) {
                    *(u32 *)(acdc + 0x1908) |= 0x10;
                    return;
                }
                mpeg4_bs_skip_bits(bs, 30);
                idx += (s32)((w >> 16) & 0x3fU) + 1;
                last = (w >> 22) & 1U;
                if (idx > 63) {
                    *(u32 *)(acdc + 0x1908) |= 0x40;
                    return;
                }
                sign_mask = (s32)(w << 17) >> 31;
                lv = (s32)(w << 17) >> 20;
                levels[n] = (u32)((lv ^ sign_mask) * 2 - sign_mask * 3);
                pos[n] = scan[idx];
                n++;
                if (last != 0) {
                    *(s32 *)(acdc + 0x18f0) = n;
                    return;
                }
                continue;
            }
            if (mode == 2) {
                w <<= 9;
                esc = 9;
            } else {
                w <<= 8;
                esc = 8;
            }
        }
        if (w < 0x08800000U) {
            entry = *(u32 *)(acdc + 0xe84 + (w >> 20) * 4);
        } else {
            entry = *(u32 *)(acdc + 0x684 + (w >> 23) * 4);
        }
        if (entry == 0) {
            *(u32 *)(acdc + 0x1908) |= 0x20;
            return;
        }
        v = (intra != 0) ? (entry >> 12) : entry;
        last = (v >> 18) & 1U;
        run = (v >> 12) & 0x3fU;
        level = (v >> 7) & 0x1fU;
        if (esc == 8) {
            level += (u32)(intra ? g_mpeg4_vlc_max_level_intra[last * 32 + run]
                                 : g_mpeg4_vlc_max_level_inter[last * 64 + run]);
        } else if (esc == 9) {
            run += (u32)(intra ? g_mpeg4_vlc_max_run_intra[last * 32 + level]
                               : g_mpeg4_vlc_max_run_inter[last * 32 + level]) + 1U;
        }
        idx += (s32)run + 1;
        if (idx > 63) {
            *(u32 *)(acdc + 0x1908) |= 0x40;
            return;
        }
        levels[n] = level * 2U - (u32)((s32)(w << (entry & 31)) >> 31);
        pos[n] = scan[idx];
        mpeg4_bs_skip_bits(bs, (entry & 0x3fU) + (u32)esc + 1U);
        n++;
        if (last != 0) {
            *(s32 *)(acdc + 0x18f0) = n;
            return;
        }
    }
}
