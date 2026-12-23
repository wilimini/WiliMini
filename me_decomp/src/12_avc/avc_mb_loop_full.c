#include "me_types.h"

extern u32  avc_rd(u32 reg);
extern void avc_wr(u32 reg, u32 val);
extern void avc_set_error(u32 err);
extern void avc_mb_clear_mv_ctx(void *p);
extern void avc_mb_clear_cabac_ctx(void *p);
extern void avc_slice_end_read_ctx(void);
extern void avc_mvpred_read_results(s32 is_top);

extern u32  g_avc_error;
extern u8   g_sps[0x440];
extern u8   g_pps[0x20];
extern u8   g_slice[0x260];
extern u8   g_avc_mb_state[0x300];   /* base @ 0x003d0480 */
extern u8   g_avc_ref_l1_raw[0x120]; /* @ 0x003cf900 */
extern s32  g_avc_hw_ref_map[24];    /* @ 0x003cf780 */
extern u32  g_avc_mb_ring[0x400];    /* @ 0x003d08b8 */
extern u32  g_avc_mb_dummy[0x16];    /* @ 0x003d0700 */
extern u32  g_avc_mb_left0[0x16];    /* @ 0x003d0758 */
extern u32  g_avc_mb_left1[0x16];    /* @ 0x003d07b0 */
extern u32  g_avc_nb_top_l0;         /* @ 0x003d2908 */
extern u32  g_avc_nb_top_l1;         /* @ 0x003d290c */
extern u32  g_avc_nb_tl_l0;          /* @ 0x003d2910 */
extern u32  g_avc_nb_tl_l1;          /* @ 0x003d2914 */
extern const u16 g_avc_intra_mb_tbl[];  /* @ 0x003c6a50 */
extern const u8  g_avc_mb_part_tbl[];   /* @ 0x003c6a84 */
extern const u8  g_avc_b_bi_tbl[];      /* @ 0x003c6a9c */
extern const u8  g_avc_col_blk_tbl[];   /* @ 0x003c6ab4 */

#define MBS_U8(off)  (*(u8  *)(g_avc_mb_state + (off)))
#define MBS_U16(off) (*(u16 *)(g_avc_mb_state + (off)))
#define MBS_U32(off) (*(u32 *)(g_avc_mb_state + (off)))
#define MBS_PTR(off) (*(u32 **)(g_avc_mb_state + (off)))

static inline void avc_wait_reg3(u32 reg, u32 err)
{
    s32 i = 0x1000;
    while (i-- > 0) {
        if (avc_rd(reg) & 1u) return;
    }
    avc_set_error(err);
}

static inline u32 avc_cavlc_nb_code(u32 w)
{
    if ((s32)(w << 23) < 0) return 0;
    u32 idx = ((w >> 9) & 1u) | (((w >> 17) & 1u) << 1);
    return (0x3231u >> (idx << 2)) & 3u;
}

extern void avc_mb_header_begin(s32 pair_top);
extern void avc_mb_residual_cavlc(void);
extern void avc_mb_residual_cavlc_skip(s32 bottom);
extern void avc_mb_residual_cabac(void);
extern void avc_mb_residual_cabac_skip(s32 bottom);
extern u32  avc_mb_header_read(s32 is_bottom);
extern void avc_mb_mv_and_mc_setup(s32 first_in_pair, s32 skip);
extern s32  avc_mb_issue_recon(s32 skip);
extern void avc_mb_advance_recon_pos(s32 mbaff_bot);
extern void avc_mb_rotate_hdr_ptrs(void);
extern void avc_mb_rotate_recon_ptrs(void);
extern void avc_mb_write_info_regs(void);
extern void avc_mb_write_chroma_pred(u32 avail_l, s32 avail_t);
extern u32  avc_mb_get_intra_avail(s32 first_in_pair, s32 is_tr);
extern void avc_mb_load_col_pic_info(u32 *out_l0, u32 *out_l1, s32 idx, s32 scale_mode, u32 is_lt, s32 dist_scale);

// @target 0x8836b2a4 0x13c avc_decode_slice_data
s32 avc_decode_slice_data(void)
{
    s32 eos;
    avc_mb_header_begin(1);
    do {
        if (g_pps[2] == 0) avc_mb_residual_cavlc();
        else               avc_mb_residual_cabac();
        avc_mb_header_read(1);
        u16 x = MBS_U16(0x72);
        MBS_U16(0x72) = (u16)(x + 1);
        if (x == MBS_U16(0x64) - 1) {
            MBS_U16(0x72) = 0;
            MBS_U16(0x74) += 1;
        }
        MBS_U16(0x6e) += 1;
        avc_mb_rotate_hdr_ptrs();
        avc_mb_header_begin(1);
        if (g_avc_error != 0) return 0;
        avc_mb_mv_and_mc_setup(1, 0);
        eos = avc_mb_issue_recon(0);
        avc_mb_advance_recon_pos(0);
        avc_mb_rotate_recon_ptrs();
        if (MBS_U16(0x70) == MBS_U16(0x6c)) {
            if (eos) break;
            avc_set_error(0x15);
        }
    } while (!eos);
    return g_avc_error == 0;
}

// @target 0x8836b3e0 0x398 avc_decode_slice_data_mbaff
s32 avc_decode_slice_data_mbaff(void)
{
    s32 eos;
    avc_mb_header_begin(1);
    do {
        if (g_pps[2] == 0) avc_mb_residual_cavlc();
        else               avc_mb_residual_cabac();
        u32 skip = avc_mb_header_read(1);
        u32 ridx = MBS_U32(0x228);
        if (!skip) {
            MBS_U32(0x234) = (u32)(g_avc_mb_ring + ridx * 0x2c);
            MBS_U16(0x74) += 1;
            MBS_U16(0x6e) += 1;
            MBS_U32(0x22c) = (u32)(g_avc_mb_ring + ridx * 0x2c + 0x16);
            MBS_U32(0x24c) = (u32)(g_avc_mb_left1 + (1 - (MBS_U16(0x72) & 1)) * 0x2c);
            MBS_U32(0x240) = MBS_U32(0x234);
            avc_mb_header_begin(0);
            if (g_avc_error != 0) return 0;
            avc_mb_mv_and_mc_setup(1, 0);
            avc_mb_issue_recon(0);
            MBS_U16(0x78) += 1;
            MBS_U16(0x70) += 1;
            MBS_U32(0x27c) = MBS_U32(0x24c);
            MBS_U32(0x250) = MBS_U32(0x22c);
            MBS_U32(0x258) = MBS_U32(0x234);
            MBS_U32(0x25c) = (u32)g_avc_mb_dummy;
            if (g_pps[2] == 0) avc_mb_residual_cavlc_skip(0);
            else               avc_mb_residual_cabac_skip(0);
            avc_mb_header_read(0);
        } else {
            avc_wait_reg3(0x331, 4);
            avc_rd(0x33f);
            avc_wait_reg3(0x500, 0x0e);
            avc_wr(0x54f, 1);
            MBS_U32(0x234) = (u32)(g_avc_mb_ring + ridx * 0x2c);
            MBS_U16(0x74) += 1;
            MBS_U16(0x6e) += 1;
            MBS_U32(0x22c) = (u32)(g_avc_mb_ring + ridx * 0x2c + 0x16);
            MBS_U32(0x24c) = (u32)(g_avc_mb_left1 + (1 - (MBS_U16(0x72) & 1)) * 0x2c);
            MBS_U32(0x240) = MBS_U32(0x234);
            avc_mb_header_begin(0);
            if (g_avc_error != 0) return 0;
            if (g_pps[2] == 0) avc_mb_residual_cavlc_skip(1);
            else               avc_mb_residual_cabac_skip(1);
            avc_mb_header_read(0);
            avc_mb_mv_and_mc_setup(1, 1);
            avc_mb_issue_recon(1);
            MBS_U16(0x78) += 1;
            MBS_U16(0x70) += 1;
            MBS_U32(0x250) = MBS_U32(0x22c);
            MBS_U32(0x258) = MBS_U32(0x234);
            MBS_U32(0x27c) = MBS_U32(0x24c);
            MBS_U32(0x25c) = (u32)g_avc_mb_dummy;
        }
        u16 x = MBS_U16(0x72);
        MBS_U16(0x72) = (u16)(x + 1);
        if (x == MBS_U16(0x64) - 1) {
            MBS_U16(0x72) = 0;
            MBS_U16(0x74) += 1;
        } else {
            MBS_U16(0x74) -= 1;
        }
        MBS_U16(0x6e) += 1;
        avc_mb_rotate_hdr_ptrs();
        avc_mb_header_begin(1);
        if (g_avc_error != 0) return 0;
        avc_mb_mv_and_mc_setup(0, 0);
        eos = avc_mb_issue_recon(0);
        avc_mb_advance_recon_pos(1);
        avc_mb_rotate_recon_ptrs();
        if (MBS_U16(0x70) == MBS_U16(0x6c)) {
            if (eos) break;
            avc_set_error(0x15);
        }
    } while (!eos);
    return g_avc_error == 0;
}

// @target 0x8836b778 0x158 avc_mb_residual_cavlc
void avc_mb_residual_cavlc(void)
{
    avc_wait_reg3(0x33e, 0x16);
    avc_wr(0x304, MBS_PTR(0x230)[0] & 1u);
    avc_wr(0x305, MBS_PTR(0x234)[0] & 1u);
    avc_wr(0x341, MBS_PTR(0x244)[14]);
    avc_wr(0x342, MBS_PTR(0x234)[14]);
    u32 flags = avc_cavlc_nb_code(MBS_PTR(0x230)[0]) |
                (avc_cavlc_nb_code(MBS_PTR(0x234)[0]) << 2);
    if (MBS_U8(0x83) != 0) {
        avc_wr(0x343, MBS_PTR(0x248)[14]);
        avc_wr(0x344, MBS_PTR(0x23c)[14]);
        flags |= (avc_cavlc_nb_code(MBS_PTR(0x238)[0]) << 4) |
                 (avc_cavlc_nb_code(MBS_PTR(0x23c)[0]) << 6);
    }
    avc_wr(0x340, flags);
    avc_wr(0x34f, 0);
}

// @target 0x8836b8d0 0x110 avc_mb_residual_cavlc_skip
void avc_mb_residual_cavlc_skip(s32 bottom)
{
    avc_wait_reg3(0x33e, 0x16);
    u32 flags = avc_cavlc_nb_code(MBS_PTR(0x230)[0]);
    if (bottom == 0) {
        flags |= ((s32)(MBS_PTR(0x258)[0] << 14) < 0) ? 8u : 4u;
        avc_wr(0x342, MBS_PTR(0x258)[14]);
    } else {
        flags |= 0x0cu;
        avc_wr(0x342, 0);
    }
    flags |= (avc_cavlc_nb_code(MBS_PTR(0x238)[0]) << 4) |
             (avc_cavlc_nb_code(MBS_PTR(0x23c)[0]) << 6);
    avc_wr(0x340, flags);
    avc_wr(0x34f, 0);
}

// @target 0x8836b9e0 0x118 avc_calc_implicit_weight_entry
void avc_calc_implicit_weight_entry(s32 mode, s32 l0, s32 l1, s32 p0, s32 p1, s32 lt0, s32 lt1)
{
    s32 td = p1 - p0;
    s32 td_c = (td < -128) ? -128 : ((td > 127) ? 127 : td);
    s32 abs_td2 = td_c / 2;
    if (abs_td2 < 0) abs_td2 = -abs_td2;
    s32 tb = (s32)MBS_U32(mode * 4) - p0;
    if (tb < -128) tb = -128;
    if (tb > 127) tb = 127;

    u16 wpack = 0x2020;
    s32 dsf = 0;
    if (td != 0) {
        s32 tx = (0x4000 + abs_td2) / td_c;
        s32 v = tb * tx + 32;
        dsf = v >> 6;
        if ((u32)(dsf + 256) < 0x301u && lt0 == 0 && lt1 == 0) {
            u32 w1 = ((u32)v >> 8) & 0xffu;
            wpack = (u16)(((64u - w1) & 0xffu) | (w1 << 8));
        } else {
            if (dsf < -1024) dsf = -1024;
            if (dsf > 1023)  dsf = 1023;
        }
    }
    *(u16 *)(g_avc_mb_state + 0xa0 + ((mode * 8 + l1) * 8 + l0) * 2) = wpack;
    if (l1 == 0) {
        *(u16 *)(g_avc_mb_state + 0x18 + (mode * 8 + l0) * 2) =
            (u16)(((u32)dsf & 0x7fffu) | ((u32)(lt0 != 0 || td == 0) << 15));
    }
}

// @target 0x8836baf8 0x130 avc_mb_advance_recon_pos
void avc_mb_advance_recon_pos(s32 mbaff_bot)
{
    u32 x = MBS_U16(0x72);
    MBS_U16(0x76) = (u16)x;
    MBS_U16(0x78) = MBS_U16(0x74);
    u32 fbase = MBS_U32(0x50);
    u32 finit = MBS_U32(0x54);
    u32 is_last_row = ((u32)MBS_U16(0x74) + (u32)mbaff_bot == (u32)MBS_U16(0x66) - 1u);

    if (MBS_U32(0x8c) == 0) {
        if (x == 0) fbase = (fbase & 0xff6effffu) | (is_last_row ? 0x660000u : 0x440000u);
        else        fbase &= 0xffbbffffu;
        fbase = (x == (u32)MBS_U16(0x64) - 1u) ? (fbase | 0x80000u) : (fbase & 0xfff7ffffu);
        MBS_U32(0x50) = fbase;
        MBS_U32(0x54) = fbase;
    } else {
        if (x == 0) {
            u32 bits = is_last_row ? 0x260000u : 0x040000u;
            finit = (finit & 0xffeeffffu) | bits;
            fbase = (fbase & 0xffeeffffu) | bits;
        } else {
            fbase &= 0xfffbffffu;
            finit &= 0xfffbffffu;
        }
        if (x == (u32)MBS_U16(0x64) - 1u) { fbase |= 0x80000u; finit |= 0x80000u; }
        else                              { fbase &= 0xfff7ffffu; finit &= 0xfff7ffffu; }
        MBS_U32(0x50) = fbase;
        MBS_U32(0x54) = finit;
    }
    MBS_U16(0x70) += 1;
}

// @target 0x8836bc28 0x188 avc_mb_rotate_hdr_ptrs
void avc_mb_rotate_hdr_ptrs(void)
{
    u32 stride = MBS_U16(0x68);
    u32 prev = MBS_U32(0x228);
    u32 cur  = (prev + 1u == stride) ? 0u : (prev + 1u);
    u32 top  = (cur + 2u >= stride) ? (cur + 2u - stride) : (cur + 2u);
    if (prev >= stride) prev -= stride;
    MBS_U32(0x228) = cur;

    u32 x = MBS_U16(0x72);
    if (MBS_U8(0x83) == 0) {
        MBS_U32(0x240) = (u32)(g_avc_mb_ring + prev * 0x16);
        MBS_U32(0x230) = (x == 0) ? (u32)g_avc_mb_dummy : MBS_U32(0x240);
        MBS_U32(0x234) = (MBS_U16(0x74) == 0) ? (u32)g_avc_mb_dummy : (u32)(g_avc_mb_ring + top * 0x16);
        MBS_U32(0x244) = (x == 0) ? (u32)g_avc_mb_dummy : (u32)(g_avc_mb_left0 + (x & 1u) * 0x2c);
        MBS_U32(0x24c) = (u32)(g_avc_mb_left0 + ((x & 1u) ? 0 : 0x2c));
        MBS_U32(0x22c) = (u32)(g_avc_mb_ring + cur * 0x16);
    } else {
        MBS_U32(0x230) = (u32)(g_avc_mb_ring + prev * 0x2c);
        MBS_U32(0x240) = (u32)(g_avc_mb_ring + prev * 0x2c + 0x16);
        MBS_U32(0x234) = (MBS_U16(0x74) == 0) ? (u32)g_avc_mb_dummy : (u32)(g_avc_mb_ring + top * 0x2c);
        MBS_U32(0x23c) = (MBS_U16(0x74) == 0) ? (u32)g_avc_mb_dummy : (u32)(g_avc_mb_ring + top * 0x2c + 0x16);
        MBS_U32(0x248) = (u32)(g_avc_mb_left1 + (x & 1u) * 0x2c);
        MBS_U32(0x244) = (u32)(g_avc_mb_left0 + (x & 1u) * 0x2c);
        MBS_U32(0x238) = MBS_U32(0x240);
        if (x == 0) {
            MBS_U32(0x230) = (u32)g_avc_mb_dummy; MBS_U32(0x238) = (u32)g_avc_mb_dummy;
            MBS_U32(0x244) = (u32)g_avc_mb_dummy; MBS_U32(0x248) = (u32)g_avc_mb_dummy;
        }
        MBS_U32(0x24c) = (u32)(g_avc_mb_left0 + ((x & 1u) ? 0 : 0x2c));
        MBS_U32(0x22c) = (u32)(g_avc_mb_ring + cur * 0x2c);
    }
}

// @target 0x8836bdb0 0x1ac avc_mb_rotate_recon_ptrs
void avc_mb_rotate_recon_ptrs(void)
{
    u32 stride = MBS_U16(0x68);
    u32 idx = MBS_U32(0x228);
    u32 tl = (idx + 1u >= stride) ? (idx + 1u - stride) : (idx + 1u);
    u32 tr = (idx + 3u >= stride) ? (idx + 3u - stride) : (idx + 3u);
    u32 x = MBS_U16(0x76);
    u32 dummy_f = (x == 0 && MBS_U8(0x85) != 0) ? 2u : 0u;
    g_avc_mb_dummy[0] = (g_avc_mb_dummy[0] & 0xfffffffdu) | dummy_f;

    if (MBS_U8(0x83) == 0) {
        MBS_U32(0x260) = (MBS_U16(0x78) == 0 || x == 0) ? (u32)g_avc_mb_dummy : (u32)(g_avc_mb_ring + tl * 0x16);
        MBS_U32(0x25c) = (MBS_U16(0x78) == 0 || x == (u32)MBS_U16(0x64) - 1u) ? (u32)g_avc_mb_dummy : (u32)(g_avc_mb_ring + tr * 0x16);
    } else {
        MBS_U32(0x260) = (MBS_U16(0x78) == 0 || x == 0) ? (u32)g_avc_mb_dummy : (u32)(g_avc_mb_ring + tl * 0x2c);
        MBS_U32(0x270) = (MBS_U16(0x78) == 0 || x == 0) ? (u32)g_avc_mb_dummy : (u32)(g_avc_mb_ring + tl * 0x2c + 0x16);
        MBS_U32(0x25c) = (MBS_U16(0x78) == 0 || x == (u32)MBS_U16(0x64) - 1u) ? (u32)g_avc_mb_dummy : (u32)(g_avc_mb_ring + tr * 0x2c);
        MBS_U32(0x26c) = (MBS_U16(0x78) == 0 || x == (u32)MBS_U16(0x64) - 1u) ? (u32)g_avc_mb_dummy : (u32)(g_avc_mb_ring + tr * 0x2c + 0x16);
        MBS_U32(0x264) = MBS_U32(0x238);
        MBS_U32(0x268) = MBS_U32(0x23c);
        MBS_U32(0x278) = MBS_U32(0x248);
    }
    MBS_U32(0x27c) = MBS_U32(0x24c);
    MBS_U32(0x250) = MBS_U32(0x22c);
    MBS_U32(0x254) = MBS_U32(0x230);
    MBS_U32(0x258) = MBS_U32(0x234);
    MBS_U32(0x274) = MBS_U32(0x244);
}

// @target 0x8836bf5c 0x14c avc_mb_issue_recon
s32 avc_mb_issue_recon(s32 skip)
{
    u32 *cur = MBS_PTR(0x250);
    u32 cbf = ((MBS_PTR(0x254)[5] & 0xfu) << 16) | ((MBS_PTR(0x258)[5] & 0xf0000000u) >> 4);
    if (MBS_U8(0x83) != 0) {
        cbf |= ((MBS_PTR(0x264)[5] & 0xfu) << 20) | (MBS_PTR(0x268)[5] & 0xf0000000u);
    }
    s32 eos = 0;
    u32 nz0 = 0, nz1 = 0;
    if (!skip) {
        avc_wait_reg3(0x331, 4);
        u32 r332 = avc_rd(0x332);
        u32 r333 = avc_rd(0x333);
        eos = (s32)avc_rd(0x336);
        if (avc_rd(0x337) != 0) avc_set_error(0x12);
        nz0 = avc_rd(0x338);
        nz1 = avc_rd(0x339);
        avc_rd(0x33f);
        cbf |= (r333 & 0xffffu);
        cur[4] = r332;
        cur[5] = r333;
    } else {
        cur[4] = 0; cur[5] = 0;
    }
    avc_wr(0x481, cbf);
    avc_wr(0x4ff, 1);
    if (g_pps[2] == 0) {
        MBS_PTR(0x27c)[14] = nz0;
        cur[14] = nz1;
    }
    return eos;
}

// @target 0x8836c0a8 0x320 avc_mb_header_begin
void avc_mb_header_begin(s32 pair_top)
{
    avc_wait_reg3(0x300, 1);
    if (g_pps[2] == 0) {
        avc_wr(0x32f, 1);
        return;
    }
    avc_wr(0x302, MBS_U16(0x6e));
    if (!pair_top) {
        avc_wr(0x303, MBS_PTR(0x234)[0] & 1u);
    } else {
        u32 *l = MBS_PTR(0x230);
        u32 w = l[0];
        avc_wr(0x304, w & 1u);
        avc_wr(0x305, MBS_PTR(0x234)[0] & 1u);
        avc_wr(0x306, (w >> 8) & 1u);
        avc_wr(0x307, (w >> 9) & 1u);
        avc_wr(0x308, (w >> 2) & 0x3fu);
        avc_wr(0x309, (w >> 10) & 0x3fu);
        avc_wr(0x30a, (w >> 24) & 3u);
        avc_wr(0x30b, (u16)l[1]);
        avc_wr(0x30c, l[2]);
        if (MBS_U8(0x83) != 0) {
            u32 *lb = MBS_PTR(0x238);
            u32 *tb = MBS_PTR(0x23c);
            u32 wb = lb[0], wt = tb[0];
            avc_wr(0x319, (wb >> 9) & 1u);
            avc_wr(0x31a, (wb >> 2) & 0x3fu);
            avc_wr(0x31b, (wb >> 10) & 0x3fu);
            avc_wr(0x31c, (wb >> 24) & 3u);
            avc_wr(0x31d, (u16)lb[1]);
            avc_wr(0x31e, lb[2]);
            avc_wr(0x31f, (wt >> 8) & 1u);
            avc_wr(0x320, (wt >> 9) & 1u);
            avc_wr(0x321, (wt >> 2) & 0x3fu);
            avc_wr(0x322, (wt >> 10) & 0x3fu);
            avc_wr(0x323, (wt >> 24) & 3u);
            avc_wr(0x324, (u16)tb[1]);
            avc_wr(0x325, tb[2]);
        }
    }
    u32 *t = MBS_PTR(0x234), *p = MBS_PTR(0x240);
    u32 wt = t[0], wp = p[0];
    avc_wr(0x30d, (wt >> 8) & 1u);
    avc_wr(0x30e, (wt >> 9) & 1u);
    avc_wr(0x30f, (wt >> 2) & 0x3fu);
    avc_wr(0x310, (wt >> 10) & 0x3fu);
    avc_wr(0x311, (wt >> 24) & 3u);
    avc_wr(0x312, (u16)t[1]);
    avc_wr(0x313, t[2]);
    avc_wr(0x314, (wp >> 8) & 1u);
    avc_wr(0x315, (wp >> 9) & 1u);
    avc_wr(0x316, (wp >> 2) & 0x3fu);
    avc_wr(0x317, (wp >> 10) & 0x3fu);
    avc_wr(0x318, (u32)(((s32)(wp << 8)) >> 26));
    {
        s32 i;
        u32 *lc = MBS_PTR(0x244);
        for (i = 0; i < 8; i++) avc_wr(0x326, lc[14 + i]);
        for (i = 0; i < 8; i++) avc_wr(0x326, t[14 + i]);
        if (MBS_U8(0x83) != 0) {
            u32 *lcb = MBS_PTR(0x248), *tb = MBS_PTR(0x23c);
            for (i = 0; i < 8; i++) avc_wr(0x327, lcb[14 + i]);
            for (i = 0; i < 8; i++) avc_wr(0x327, tb[14 + i]);
        }
    }
    avc_wr(0x32f, 0);
}

// @target 0x8836c3c8 0xa8 avc_mb_residual_cabac
void avc_mb_residual_cabac(void)
{
    avc_wait_reg3(0x330, 2);
    avc_wr(0x330, MBS_PTR(0x230)[4]);
    avc_wr(0x331, MBS_PTR(0x230)[5]);
    avc_wr(0x332, MBS_PTR(0x234)[4]);
    avc_wr(0x333, MBS_PTR(0x234)[5]);
    if (MBS_U8(0x83) != 0) {
        avc_wr(0x334, MBS_PTR(0x238)[4]);
        avc_wr(0x335, MBS_PTR(0x238)[5]);
        avc_wr(0x336, MBS_PTR(0x23c)[4]);
        avc_wr(0x337, MBS_PTR(0x23c)[5]);
    }
    avc_wr(0x33f, 0);
}

// @target 0x8836c470 0x70 avc_mb_residual_cabac_skip
void avc_mb_residual_cabac_skip(s32 bottom)
{
    avc_wait_reg3(0x330, 2);
    if (!bottom) {
        avc_wr(0x332, MBS_PTR(0x234)[4]);
        avc_wr(0x333, MBS_PTR(0x234)[5]);
    } else {
        avc_wr(0x332, 0);
        avc_wr(0x333, 0);
    }
    avc_wr(0x33f, 0);
}

// @target 0x8836c4e0 0x264 avc_mb_header_read
u32 avc_mb_header_read(s32 is_bottom)
{
    u32 *cur = MBS_PTR(0x22c);
    avc_wait_reg3(0x301, 3);
    u32 r302 = avc_rd(0x302);
    u32 fld  = (r302 >> 1) & 1u;
    u32 skip = r302 & 1u;

    if (!is_bottom) {
        u32 *top = MBS_PTR(0x234);
        if ((s32)(top[0] << 22) < 0) {
            if (skip) {
                u32 lw = MBS_PTR(0x230)[0];
                fld = ((s32)(lw << 23) < 0) ? (MBS_PTR(0x23c)[0] & 1u & ~((MBS_PTR(0x23c)[0] >> 8) & 1u))
                                            : (lw & 1u);
            }
            top[0] = (top[0] & 0xfffffffcu) | fld | (fld << 1);
        } else {
            fld = top[0] & 1u;
        }
    }
    cur[0] = (cur[0] & 0xfffffcfcu) | fld | (fld << 1) | (skip << 9);

    if (!skip) {
        MBS_U32(0x60) = avc_rd(0x307);
        MBS_U32(0x64) = avc_rd(0x308);
        u32 r303 = avc_rd(0x303);
        u32 r304 = avc_rd(0x304);
        u32 r305 = avc_rd(0x305);
        u32 r309 = avc_rd(0x309);
        u32 r30a = avc_rd(0x30a);
        cur[2] = avc_rd(0x30b);
        cur[0] = (cur[0] & 0xfc030303u) | ((r303 & 0x3fu) << 2) | ((r304 & 0x3fu) << 10) |
                 ((r305 & 0x3fu) << 18) | ((r309 & 3u) << 24);
        *(u16 *)(cur + 1) = (u16)r30a;
        if (g_pps[2] != 0) {
            u32 *lc = MBS_PTR(0x24c);
            lc[14] = avc_rd(0x311); lc[15] = avc_rd(0x313); lc[16] = avc_rd(0x319);
            u32 v = avc_rd(0x31b);  lc[17] = v; cur[17] = v;
            cur[14] = avc_rd(0x316); cur[15] = avc_rd(0x317); cur[16] = avc_rd(0x31a);
            lc[18] = avc_rd(0x321); lc[19] = avc_rd(0x323); lc[20] = avc_rd(0x329);
            v = avc_rd(0x32b);      lc[21] = v; cur[21] = v;
            cur[18] = avc_rd(0x326); cur[19] = avc_rd(0x327); cur[20] = avc_rd(0x32a);
        }
    } else {
        avc_mb_clear_cabac_ctx(MBS_PTR(0x24c));
        avc_mb_clear_cabac_ctx(cur);
        cur[0] &= 0xfc030303u;
        cur[2] = 0;
        *(u16 *)(cur + 1) = 0;
    }
    if (MBS_U32(0x8c) != 0) {
        if ((*(u32 *)g_slice + MBS_U16(0x64) - 1u) == ((u32)MBS_U16(0x6e) >> (MBS_U8(0x83) & 31u))) {
            MBS_U8(0x58) = 1;
            avc_slice_end_read_ctx();
        } else {
            MBS_U8(0x58) = 0;
        }
    }
    avc_rd(0x32f);
    return skip;
}

// @target 0x8836c744 0x1a34 avc_mb_mv_and_mc_setup
void avc_mb_mv_and_mc_setup(s32 first_in_pair, s32 skip)
{
    u32 *cur = MBS_PTR(0x250);
    u32 mb_type = (cur[0] >> 2) & 0x3fu;
    MBS_U8(0x84) = (u8)mb_type;
    u32 st = MBS_U8(0x86);
    u32 intra_thresh = (0x1705u >> ((st & 3u) << 3)) & 0x1fu;
    u32 is_intra = (mb_type >= intra_thresh);
    cur[0] = (cur[0] & 0xfffeffffu) | (is_intra << 16);
    MBS_U16(0x220) = (u16)cur[1];
    u8 cur_fld = MBS_U8(0x83) & (u8)cur[0] & 1u;
    MBS_U8(0x85) = cur_fld;

    if (first_in_pair && MBS_U8(0x83)) {
        MBS_U8(0x84) = (u8)(cur_fld |
            (((MBS_PTR(0x254)[0] >> 1) & 1u) << 4) |
            (((MBS_PTR(0x25c)[0] >> 1) & 1u) << 3) |
            (((MBS_PTR(0x258)[0] >> 1) & 1u) << 2) |
            (MBS_PTR(0x260)[0] & 2u));
    }
    cur[0] &= 0xfffdffffu;
    if ((s32)(cur[0] << 22) < 0) {
        MBS_U32(0x58) = 1;
    } else if (!is_intra) {
        MBS_U32(0x58) = (u32)g_avc_mb_part_tbl[mb_type + st * 0x18] << 4;
    } else {
        u16 it = g_avc_intra_mb_tbl[mb_type - intra_thresh];
        MBS_U16(0x226) = it;
        MBS_U32(0x58) = (u32)it | 2u;
        if (mb_type == intra_thresh + 25u) {
            MBS_U32(0x58) |= 0x10000u;
            cur[0] |= 0x20000u;
        }
    }

    if (first_in_pair && MBS_U32(0x8c) != 0) {
        u32 fb = MBS_U32(0x50);
        fb = ((s32)(MBS_PTR(0x254)[0] << 23) < 0) ? (fb | 0x400000u) : (fb & 0xffbfffffu);
        if ((s32)(MBS_PTR(0x258)[0] << 23) < 0) {
            MBS_U32(0x50) = fb | 0x800000u;
            MBS_U32(0x54) |= 0x110000u;
        } else {
            MBS_U32(0x50) = fb & 0xff7fffffu;
            MBS_U32(0x54) &= 0xffeeffffu;
        }
    }

    if (is_intra) {
        avc_mb_clear_mv_ctx(cur);
        avc_mb_clear_mv_ctx(MBS_PTR(0x27c));
        if (MBS_U8(0x225) != 0) {
            u32 *mi = (u32 *)(MBS_U32(0x14) + (u32)MBS_U16(0x70) * 8u);
            *(u16 *)(mi + 1) = 0;
            mi[1] = (mi[1] & 0xff1fffffu) | ((MBS_U8(0x84) & 1u) << 21) | 0x100000u;
        }
        avc_mb_write_info_regs();
        u32 av_t = avc_mb_get_intra_avail(first_in_pair, 0);
        u32 lw = MBS_PTR(0x254)[0];
        u32 av_l0 = ((s32)(lw << 23) < 0) ? 0u : (MBS_U8(0x85) ? ((lw >> 16) & 1u) : 1u);
        u32 av_l1 = av_l0;
        if (MBS_U8(0x83) != 0) {
            u32 lwb = MBS_PTR(0x264)[0];
            av_l1 = ((s32)(lwb << 23) < 0) ? 0u : (MBS_U8(0x85) ? ((lwb >> 16) & 1u) : 1u);
            if (cur_fld == (lw & 1u)) {
                if (!first_in_pair) av_l0 = av_l1;
                else av_l1 = av_l0;
            }
        }
        if (MBS_U8(0x226) == 0) {
            u32 av_tr = avc_mb_get_intra_avail(first_in_pair, 1);
            avc_wait_reg3(0x580, 0x0b);
            u32 pm_l = *(u16 *)((u8 *)MBS_PTR(0x274) + 6);
            u32 pm_t = *(u16 *)((u8 *)MBS_PTR(0x258) + 6);
            u32 extra = 0;
            if (MBS_U8(0x83) != 0) {
                if (cur_fld == (lw & 1u)) {
                    if (!first_in_pair) pm_l = *(u16 *)((u8 *)MBS_PTR(0x278) + 6);
                    if (!first_in_pair || (cur_fld && (MBS_PTR(0x258)[0] & 1u)))
                        pm_t = *(u16 *)((u8 *)MBS_PTR(0x268) + 6);
                } else if (!cur_fld) {
                    pm_l = first_in_pair ? ((pm_l & 0xfu) | ((pm_l & 0xffu) << 4) | ((pm_l & 0xf0u) << 8))
                                         : ((pm_l & 0xf000u) | ((pm_l & 0xff00u) >> 4) | ((pm_l & 0xfffu) >> 8));
                    if (!first_in_pair) pm_t = *(u16 *)((u8 *)MBS_PTR(0x268) + 6);
                } else {
                    u32 pm_lb = *(u16 *)((u8 *)MBS_PTR(0x278) + 6);
                    pm_l = (pm_l & 0xfu) | ((pm_l & 0xf00u) >> 4) | ((pm_lb & 0xfu) << 8) | ((pm_lb & 0xf00u) << 4);
                    extra = 0x10000u;
                    if (!first_in_pair || (MBS_PTR(0x258)[0] & 1u))
                        pm_t = *(u16 *)((u8 *)MBS_PTR(0x268) + 6);
                }
            }
            avc_wr(0x580, pm_l); avc_wr(0x581, pm_t);
            avc_wr(0x582, MBS_U32(0x60)); avc_wr(0x583, MBS_U32(0x64));
            avc_wr(0x584, extra | (av_l1 << 9) | ((av_tr & 1u) << 6) | ((av_t & 1u) << 1) | av_l0);
            avc_wr(0x585, 0);
            avc_mb_write_chroma_pred(av_l0 | (av_l1 << 1), (s32)av_t);
            avc_wait_reg3(0x581, 0x0c);
            u32 r584 = avc_rd(0x584), r585 = avc_rd(0x585);
            u32 r582 = avc_rd(0x582), r583 = avc_rd(0x583);
            avc_rd(0x58f);
            avc_wr(0x436, r582); avc_wr(0x437, r583);
            *(u16 *)((u8 *)MBS_PTR(0x27c) + 6) = (u16)r584;
            *(u16 *)((u8 *)cur + 6) = (u16)r585;
            if (MBS_U8(0x85) && MBS_U8(0x83) && !cur_fld && (lw & 1u) &&
                (((lw >> 16) & 1u) != ((MBS_PTR(0x264)[0] >> 16) & 1u))) {
                u32 m0 = r582, m1 = r583;
                if ((m0 & 0xfu) == 2u) m0 |= 10u; if ((m0 & 0xfu) == 9u) m0 |= 11u;
                if ((m0 & 0xf00u) == 0x200u) m0 |= 0xa00u; if ((m0 & 0xf00u) == 0x900u) m0 |= 0xb00u;
                if ((m1 & 0xfu) == 2u) m1 |= 10u; if ((m1 & 0xfu) == 9u) m1 |= 11u;
                if ((m1 & 0xf00u) == 0x200u) m1 |= 0xa00u; if ((m1 & 0xf00u) == 0x900u) m1 |= 0xb00u;
                avc_wr(0x436, m0); avc_wr(0x437, m1);
            }
        } else {
            u32 i16 = MBS_U8(0x227);
            *(u16 *)((u8 *)MBS_PTR(0x27c) + 6) = 0x2222;
            *(u16 *)((u8 *)cur + 6) = 0x2222;
            if (i16 == 2u) {
                u32 l_ok = (MBS_U8(0x83) && cur_fld != (lw & 1u)) ? (av_l0 & av_l1) : av_l0;
                i16 = (0x2456u >> (((av_t & 5u) | (l_ok << 1)) << 2)) & 0xfu;
            }
            avc_wr(0x436, i16); avc_wr(0x437, 0);
            avc_mb_write_chroma_pred(av_l0 | (av_l1 << 1), (s32)av_t);
        }
        avc_wait_reg3(0x500, 0x0e);
        avc_wr(0x54f, 1);
        if ((s32)(cur[0] << 14) < 0) {
            *(u16 *)((u8 *)MBS_PTR(0x27c) + 6) = 0x2222;
            *(u16 *)((u8 *)cur + 6) = 0x2222;
        }
        avc_wr(0x431, MBS_U32(0x58));
        return;
    }

    /* Inter MB path */
    *(u16 *)((u8 *)MBS_PTR(0x27c) + 6) = 0x2222;
    *(u16 *)((u8 *)cur + 6) = 0x2222;
    avc_wait_reg3(0x500, 0x0e);

    u8 is_dir = 0;
    if (st == 1u) {
        u16 sub = MBS_U16(0x220);
        if (mb_type == 0) is_dir = 1;
        else if (mb_type == 0x16 && (!(sub & 0xfu) || !(sub & 0xf0u) || !(sub & 0xf00u) || !(sub & 0xf000u)))
            is_dir = 1;
    }
    MBS_U8(0x224) = is_dir;
    u32 dir_mask = 0;

    if (is_dir) {
        if (MBS_U8(0x3b) != 0) {
            s32 use_bot = (!cur_fld) ? (MBS_U8(0x3c) == 0) : ((MBS_U16(0x70) & 1) != 0);
            MBS_U32(0x40) = *(u32 *)(g_avc_ref_l1_raw + (use_bot ? 0x20 : 0x1c));
            MBS_U32(0x44) = *(u32 *)(g_avc_ref_l1_raw + (use_bot ? 0x18 : 0x14));
        }
        u32 idx0 = MBS_U16(0x70), idx1 = idx0;
        s32 smode = 0;
        switch (MBS_U8(0x3d)) {
        case 1: idx0 = idx0 * 2u - MBS_U16(0x76); idx1 = idx0 + MBS_U16(0x64); smode = 1; break;
        case 2:
            if ((s32)(*(u32 *)(MBS_U32(0x40) + idx0 * 16u + 4) << 10) < 0) {
                idx0 = idx0 * 2u + g_slice[0x0d]; idx1 = idx0; smode = 0;
            } else {
                idx0 <<= 1; idx1 = idx0 + 1; smode = 1;
            }
            break;
        case 3: idx0 = (u32)MBS_U16(0x64) * (MBS_U16(0x78) >> 1) + MBS_U16(0x76); idx1 = idx0; smode = 3; break;
        case 6: idx0 >>= 1; idx1 = idx0; smode = cur_fld ? 0 : 2; break;
        case 8: {
            s32 cf = (s32)(*(u32 *)(MBS_U32(0x40) + idx0 * 8u + 4) << 10);
            if (!cur_fld && cf < 0) { idx0 = (idx0 | 1u) - MBS_U8(0x3c); idx1 = idx0; smode = 2; }
            else if (cur_fld && cf >= 0) { idx0 &= ~1u; idx1 = idx0 + 1; smode = 1; }
            break;
        }
        }
        MBS_U32(0x00) = idx0; MBS_U32(0x04) = idx1;

        if (g_slice[0x25] == 0) {
            /* Temporal direct */
            u32 q;
            for (q = 0; q < 4u; q++) {
                if ((MBS_U16(0x220) >> (q * 4u)) & 0xfu) continue;
                u32 cidx = (q < 2u) ? idx0 : idx1;
                u32 *cp = (u32 *)(MBS_U32(0x40) + cidx * 8u);
                u32 l0_v[4] = {0,0,0,0}, l1_v[4] = {0,0,0,0};
                if ((s32)(cp[1] << 11) >= 0) {
                    u32 ri = (cp[0] >> ((q & 3u) << 3)) & 0x3fu;
                    u32 hw_r = (u32)g_avc_hw_ref_map[ri & 7u];
                    u32 rbits = ((hw_r & 1u) << 15) | ((hw_r & 0x1eu) << 27);
                    u16 dsf_w = *(u16 *)(g_avc_mb_state + 0x18 + hw_r * 2u);
                    u32 is_lt = dsf_w & 0x8000u;
                    s32 dsf   = ((s32)((u32)dsf_w << 17)) >> 17;
                    if (g_sps[0x41e] != 0) {
                        u32 a0, a1;
                        avc_mb_load_col_pic_info(&a0, &a1, (s32)(cidx * 8u + g_avc_col_blk_tbl[q]), smode, is_lt, dsf);
                        l0_v[0] = l0_v[1] = l0_v[2] = l0_v[3] = a0 | rbits;
                        l1_v[0] = l1_v[1] = l1_v[2] = l1_v[3] = a1;
                    } else {
                        s32 k;
                        for (k = 0; k < 4; k++) {
                            u32 a0, a1;
                            avc_mb_load_col_pic_info(&a0, &a1, (s32)(cidx * 16u + q * 4u + (u32)k), 0, is_lt, dsf);
                            l0_v[k] = a0 | rbits; l1_v[k] = a1;
                        }
                    }
                }
                s32 k;
                for (k = 0; k < 4; k++) {
                    avc_wr(0x524u + q * 4u + (u32)k, l0_v[k]);
                    avc_wr(0x534u + q * 4u + (u32)k, l1_v[k]);
                }
                dir_mask |= (0x11u << q);
            }
        } else {
            /* Spatial direct zero-MV mask */
            MBS_U16(0x222) = 0;
            if (MBS_U8(0x3a) != 0) {
                u32 m0 = *(u16 *)(MBS_U32(0x40) + idx0 * 8u + 4);
                u32 m1 = *(u16 *)(MBS_U32(0x40) + idx1 * 8u + 4);
                if (smode == 1) {
                    u32 m = (m0 & 0x33u) | (m1 & 0x3300u);
                    MBS_U16(0x222) = (u16)(m | (m << 2));
                } else if (smode == 0) {
                    MBS_U16(0x222) = g_sps[0x41e] ? (u16)(((m0 & 0x33u) | ((m1 & 0xcc00u) >> 2)) * 5u) : (u16)m0;
                } else if (smode == 2 || smode == 3) {
                    u16 par = (smode == 2) ? MBS_U16(0x70) : MBS_U16(0x78);
                    u32 m = !(par & 1u) ? ((m0 & 0x33u) | ((m0 & 0xccu) << 6))
                                        : (((m1 & 0x3300u) >> 6) | (m1 & 0xcc00u));
                    MBS_U16(0x222) = (u16)(!(par & 1u) ? (m | (m << 2)) : (m | (m >> 2)));
                }
            }
        }
    }

    avc_wr(0x546, dir_mask);
    avc_wr(0x503, MBS_U16(0x222));
    avc_wr(0x502, first_in_pair == 0);
    avc_wr(0x504, (mb_type & 0x1fu) | (((cur[0] >> 9) & 1u) << 5));
    avc_wr(0x505, MBS_U16(0x220));
    avc_wr(0x506, MBS_U32(0x54));
    avc_wr(0x507, MBS_U8(0x84));

    if (first_in_pair || (MBS_PTR(0x258)[0] & 0x10000u)) {
        u32 *l0p = MBS_PTR(0x274), *l1p = MBS_PTR(0x278);
        s32 k;
        for (k = 0; k < 4; k++) {
            avc_wr(0x508u + (u32)k, l0p[6 + k]); avc_wr(0x516u + (u32)k, l0p[10 + k]);
            avc_wr(0x50cu + (u32)k, l1p[6 + k]); avc_wr(0x51au + (u32)k, l1p[10 + k]);
        }
    }

    u32 *tp = MBS_PTR(0x258), *trp = MBS_PTR(0x25c), *tlp = MBS_PTR(0x260), *lp = MBS_PTR(0x274);
    if (!first_in_pair) {
        lp = MBS_PTR(0x278);
        if (!cur_fld) { trp = g_avc_mb_dummy; tlp = MBS_PTR(0x274); }
        else          { trp = MBS_PTR(0x26c); tp = MBS_PTR(0x268); tlp = MBS_PTR(0x270); }
    } else if (MBS_U8(0x83) != 0) {
        if (!cur_fld || (s32)(tp[0] << 30) >= 0)  tp  = MBS_PTR(0x268);
        if (!cur_fld || (s32)(trp[0] << 30) >= 0) trp = MBS_PTR(0x26c);
        if (!cur_fld || (s32)(tlp[0] << 30) >= 0) tlp = MBS_PTR(0x270);
    }
    {
        s32 k;
        for (k = 0; k < 4; k++) {
            avc_wr(0x510u + (u32)k, tp[6 + k]);
            avc_wr(0x51eu + (u32)k, tp[10 + k]);
        }
    }
    u32 tl0 = tlp[9], tl1 = tlp[13];
    avc_wr(0x548, tp[3]); avc_wr(0x547, lp[3]);
    avc_wr(0x514, trp[6]); avc_wr(0x522, trp[10]);
    avc_wr(0x515, tl0); avc_wr(0x523, tl1);

    if (MBS_U32(0x8c) != 0) {
        if ((s32)(tlp[0] << 23) < 0) {
            tl0 = 0x4000u; tl1 = 0x4000u;
            avc_wr(0x515, 0x4000u); avc_wr(0x523, 0x4000u);
        }
        if (MBS_U8(0x58) != 0) {
            MBS_U8(0x59) = (u8)((tp[0] >> 8) & 1u);
            MBS_U8(0x5a) = (u8)((trp[0] >> 8) & 1u);
            g_avc_nb_top_l0 = trp[6]; g_avc_nb_top_l1 = trp[10];
            g_avc_nb_tl_l0  = tl0;    g_avc_nb_tl_l1  = tl1;
        }
    }
    avc_wr(0x54f, (first_in_pair && skip) ? 2u : 0u);
    MBS_U32(0x5c) = dir_mask;
    avc_mb_write_info_regs();
    avc_wait_reg3(0x502, 0x10);

    if (MBS_U32(0x8c) != 0 && MBS_U8(0x58) != 0 && MBS_U8(0x59) == 1 && MBS_U8(0x5a) == 0) {
        avc_mvpred_read_results(first_in_pair);
    }

    u32 mv0[16], mv1[16];
    {
        s32 k;
        for (k = 0; k < 16; k++) mv0[k] = avc_rd(0x503u + (u32)k);
        for (k = 0; k < 4; k++) {
            u32 base = 0x440u + (u32)k * 0x10u;
            avc_wr(base + 2u, mv0[k * 4 + 0]); avc_wr(base + 4u, mv0[k * 4 + 1]);
            avc_wr(base + 6u, mv0[k * 4 + 2]); avc_wr(base + 8u, mv0[k * 4 + 3]);
        }
        u32 *lc = MBS_PTR(0x27c);
        lc[6] = mv0[5]; lc[7] = mv0[7]; lc[8] = mv0[13]; lc[9] = mv0[15];
        cur[6] = mv0[10]; cur[7] = mv0[11]; cur[8] = mv0[14]; cur[9] = mv0[15];
        if (MBS_U8(0x225) != 0 && st == 0) {
            u32 *dst = (u32 *)(MBS_U32(0x10) + (u32)MBS_U16(0x70) * (g_sps[0x41e] ? 0x20u : 0x40u));
            if (g_sps[0x41e] == 0) { for (k = 0; k < 16; k++) dst[k] = mv0[k]; }
            else {
                dst[0] = mv0[0]; dst[1] = mv0[2]; dst[2] = mv0[5]; dst[3] = mv0[7];
                dst[4] = mv0[8]; dst[5] = mv0[10]; dst[6] = mv0[13]; dst[7] = mv0[15];
            }
        }
        for (k = 0; k < 16; k++) mv1[k] = avc_rd(0x513u + (u32)k);
        for (k = 0; k < 4; k++) {
            u32 base = 0x440u + (u32)k * 0x10u;
            avc_wr(base + 3u, mv1[k * 4 + 0]); avc_wr(base + 5u, mv1[k * 4 + 1]);
            avc_wr(base + 7u, mv1[k * 4 + 2]); avc_wr(base + 9u, mv1[k * 4 + 3]);
        }
        lc[10] = mv1[5]; lc[11] = mv1[7]; lc[12] = mv1[13]; lc[13] = mv1[15];
        cur[10] = mv1[10]; cur[11] = mv1[11]; cur[12] = mv1[14]; cur[13] = mv1[15];
    }

    avc_wr(0x482, avc_rd(0x523));
    u8 dir_b = (u8)avc_rd(0x529);
    u32 r528 = avc_rd(0x528);
    u32 r530 = avc_rd(0x530), r531 = avc_rd(0x531);
    u32 r535 = avc_rd(0x535), r536 = avc_rd(0x536);
    MBS_U8(0x84) = dir_b; MBS_U32(0x88) = r535; MBS_U32(0x8c) = r536;
    if (!is_dir) {
        MBS_U32(0x58) = (MBS_U32(0x58) & 0xffff00ffu) | ((r528 >> 8 & 0xffu) << 8);
    } else {
        if (g_slice[0x25] == 0) { dir_b = (u8)avc_rd(0x52b); r528 = avc_rd(0x52a); }
        MBS_U32(0x58) = (mb_type == 0)
            ? ((MBS_U32(0x58) & 0xffff000fu) | ((r528 >> 4 & 0xfffu) << 4))
            : ((MBS_U32(0x58) & 0xffff00ffu) | ((r528 >> 8 & 0xffu) << 8));
    }
    avc_wr(0x440, r530); avc_wr(0x450, r531); avc_wr(0x441, dir_b);
    MBS_PTR(0x27c)[3] = avc_rd(0x532);
    cur[3] = avc_rd(0x533);

    if (MBS_U8(0x225) != 0 && st == 0) {
        u32 r534 = avc_rd(0x534);
        u32 r524 = avc_rd(0x524);
        u16 zm = (u16)r524;
        if (g_sps[0x41e]) {
            zm = (u16)((r524 & 0x505u) | ((r524 & 0x505u) << 1) | (r524 & 0xa0a0u) | ((r524 & 0xa0a0u) >> 1));
        }
        u32 *mi = (u32 *)(MBS_U32(0x14) + (u32)MBS_U16(0x70) * 8u);
        mi[0] = r534;
        mi[1] = (mi[1] & 0xff0f0000u) | zm | ((u32)(g_avc_mb_part_tbl[mb_type] & 3u) << 22) |
                ((MBS_U8(0x84) & 1u) << 21);
        *((u8 *)mi + 7) = (u8)(MBS_U32(0x58) >> 8);
    }
    avc_rd(0x52f);

    if ((g_pps[8] == 1 && st == 1u) || (g_pps[7] == 1 && st == 0u)) {
        if (cur_fld) { r535 = (r535 & 0xf7bdeu) >> 1; r536 = (r536 & 0xf7bdeu) >> 1; }
        u32 *w0l = (u32 *)MBS_U32(0x90), *w1l = (u32 *)MBS_U32(0x94);
        u32 *w0c = (u32 *)MBS_U32(0x98), *w1c = (u32 *)MBS_U32(0x9c);
        const u32 idx0_arr[4] = { r535 & 0x1fu, (r535 >> 10) & 0x1fu, r536 & 0x1fu, (r536 >> 10) & 0x1fu };
        const u32 idx1_arr[4] = { (r535 >> 5) & 0x1fu, (r535 >> 15) & 0x1fu, (r536 >> 5) & 0x1fu, (r536 >> 15) & 0x1fu };
        s32 k;
        avc_wr(0x43f, 7);
        for (k = 0; k < 4; k++) {
            u32 base = 0x440u + (u32)k * 0x10u;
            avc_wr(base + 10u, (w1l[idx1_arr[k]] << 16) | w0l[idx0_arr[k]]);
            avc_wr(base + 11u, w0c[idx0_arr[k]]);
            avc_wr(base + 12u, w1c[idx1_arr[k]]);
        }
    } else {
        u32 w[4] = { 0x101, 0x101, 0x101, 0x101 };
        avc_wr(0x43f, 3);
        if (g_pps[8] == 2 && st == 1u) {
            s32 b0 = ((dir_b & 3u) == 3u), b1, b2, b3;
            if (g_avc_b_bi_tbl[mb_type] == 1) { b1 = b0; b2 = ((dir_b & 0x0cu) == 0x0cu); b3 = b2; }
            else { b1 = ((dir_b & 0x0cu) == 0x0cu); b2 = ((dir_b & 0x30u) == 0x30u); b3 = ((dir_b & 0xc0u) == 0xc0u); }
            s32 tbl_off = cur_fld ? ((2 - first_in_pair) * 64) : 0;
            u16 *wtbl = (u16 *)(g_avc_mb_state + 0xa0) + tbl_off;
            if (b0) w[0] = wtbl[(r535 & 7u) | ((r535 >> 5 & 7u) << 3)];
            if (b1) w[1] = wtbl[((r535 >> 10) & 7u) | ((r535 >> 15 & 7u) << 3)];
            if (b2) w[2] = wtbl[(r536 & 7u) | ((r536 >> 5 & 7u) << 3)];
            if (b3) w[3] = wtbl[((r536 >> 10) & 7u) | ((r536 >> 15 & 7u) << 3)];
        }
        s32 k;
        for (k = 0; k < 4; k++) {
            u32 base = 0x440u + (u32)k * 0x10u;
            avc_wr(base + 10u, w[k]); avc_wr(base + 11u, w[k]); avc_wr(base + 12u, w[k]);
        }
    }
    avc_wr(0x431, MBS_U32(0x58));
}

// @target 0x8836e178 0x144 avc_mb_write_info_regs
void avc_mb_write_info_regs(void)
{
    avc_wait_reg3(0x400, 10);
    u32 *cur = MBS_PTR(0x250);
    s32 qp = (s32)MBS_U8(0x87) + (((s32)(cur[0] << 8)) >> 26);
    if (qp < 0) qp += 52;
    else if (qp >= 52) qp -= 52;
    MBS_U8(0x87) = (u8)qp;
    cur[0] = (cur[0] & 0x03ffffffu) | ((u32)qp << 26);

    u32 lw = MBS_PTR(0x254)[0], tw = MBS_PTR(0x258)[0];
    u32 r433 = ((u32)qp & 0x3fu) | ((lw >> 26) << 6) | ((tw >> 26) << 18);
    u32 r480 = ((lw >> 16) & 1u) | (((lw >> 17) & 1u) << 4) |
               (((tw >> 16) & 1u) << 2) | (((tw >> 17) & 1u) << 6);
    if (MBS_U8(0x83) != 0) {
        u32 lwb = MBS_PTR(0x264)[0], twb = MBS_PTR(0x268)[0];
        r433 |= ((lwb >> 26) << 12) | ((twb >> 26) << 24);
        r480 |= (((lwb >> 16) & 1u) << 1) | (((lwb >> 17) & 1u) << 5) |
                (((twb >> 16) & 1u) << 3) | (((twb >> 17) & 1u) << 7);
    }
    avc_wr(0x433, r433);
    avc_wr(0x480, r480);
    avc_wr(0x430, (MBS_U32(0x50) & 0xffff00ffu) | ((MBS_U16(0x78) & 0xffu) << 8) | MBS_U16(0x76));
    avc_wr(0x432, (cur[0] >> 10) & 0x3fu);
    avc_wr(0x434, MBS_U8(0x84));
}

// @target 0x8836e2bc 0x74 avc_mb_write_chroma_pred
void avc_mb_write_chroma_pred(u32 avail_l, s32 avail_t)
{
    u32 a0 = avail_l & 1u, a1 = avail_l >> 1;
    if (MBS_U8(0x83) && MBS_U8(0x85) == 0 && (MBS_PTR(0x254)[0] & 1u)) {
        a0 &= a1; a1 = a0;
    }
    u32 mode = (MBS_PTR(0x250)[0] >> 24) & 3u;
    if (mode == 0) {
        mode = (a0 ? 0x10u : 0u) | (a1 ? 0x20u : 0u) | (avail_t ? 0x0cu : 0u);
    }
    avc_wr(0x438, mode);
}

// @target 0x8836e330 0x8c avc_mb_get_intra_avail
u32 avc_mb_get_intra_avail(s32 first_in_pair, s32 is_tr)
{
    u32 *t0 = is_tr ? MBS_PTR(0x25c) : MBS_PTR(0x258);
    u32 *t1 = is_tr ? MBS_PTR(0x26c) : MBS_PTR(0x268);
    u32 w;
    if (MBS_U8(0x83) == 0) w = t0[0];
    else if (!first_in_pair) w = MBS_U8(0x85) ? t1[0] : t0[0];
    else if (!MBS_U8(0x85))  w = t1[0];
    else w = (t0[0] & 1u) ? t0[0] : t1[0];

    if ((s32)(w << 23) < 0) return 0;
    return MBS_U8(0x85) ? ((w >> 16) & 1u) : 1u;
}

// @target 0x8836e3bc 0xa4 avc_mb_load_col_pic_info
void avc_mb_load_col_pic_info(u32 *out_l0, u32 *out_l1, s32 idx, s32 scale_mode, u32 is_lt, s32 dist_scale)
{
    u32 raw = ((const u32 *)MBS_U32(0x44))[idx];
    s32 y_sh = (s32)((raw & 0xffff3fffu) << 4);
    u32 l0 = 0, l1 = 0;
    if (y_sh != 0) {
        s32 vy = y_sh >> 20;
        if (scale_mode == 1) vy = (vy - (y_sh >> 31)) >> 1;
        else if (scale_mode != 0) vy <<= 1;
        s32 vx = ((s32)(raw << 18)) >> 18;
        l0 = (raw & 0xf0003fffu) | (((u32)vy & 0xfffu) << 16);
        if (!is_lt) {
            s32 sx = (dist_scale * vx + 128) >> 8;
            s32 sy = (dist_scale * vy + 128) >> 8;
            l0 = ((u32)sx & 0x3fffu) | (((u32)sy & 0xfffu) << 16);
            l1 = ((u32)(sx - vx) & 0x3fffu) | (((u32)(sy - vy) & 0xfffu) << 16);
        }
    }
    *out_l0 = l0;
    *out_l1 = l1;
}
