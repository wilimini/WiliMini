#include "me_types.h"

extern u32  avc_rd(u32 reg);
extern void avc_wr(u32 reg, u32 val);
extern void avc_clear_error(void);
extern void avc_set_error(u32 err);
extern s32  avc_decode_slice_data(void);
extern s32  avc_decode_slice_data_mbaff(void);
extern u32  avc_mvpred_pack_dir_mask(void);
extern s32  avc_mvpred_sub_part_map(u32 blk);
extern void avc_mvpred_load_col_mv(s32 idx, u32 a, u32 b, u32 c, u32 d, u32 e, s32 *out0, u32 *out1);
extern void avc_mvpred_scale_poc(u32 *ref, s32 *mv, u32 cur_fld, u32 nb_fld);
extern u32  avc_clamp_min0_32(u32 a, u32 b, u32 c);
extern s32  avc_clamp_range(s32 a, s32 b, s32 c);
extern void avc_mb_clear_mv_ctx(void *p);
extern void avc_mb_clear_cabac_ctx(void *p);
extern void avc_calc_implicit_weight_entry(s32 mode, s32 l0, s32 l1, s32 p0, s32 p1, s32 lt0, s32 lt1);

extern u32  g_avc_error;
extern u8   g_sps[0x440];
extern u8   g_pps[0x20];
extern u8   g_slice[0x260];
extern u8   g_avc_mb_state[0x300];   /* base @ 0x003d0480 */
extern u32  g_avc_hw_ref_codes[16];  /* @ 0x003cf740 */
extern u32  g_avc_poc_bot[16];       /* @ 0x003cf6c0 */
extern u32  g_avc_poc_top[16];       /* @ 0x003cf700 */
extern u8   g_avc_ref_l0_raw[0x120]; /* @ 0x003cf7e0 */
extern u8   g_avc_ref_l1_raw[0x120]; /* @ 0x003cf900 */
extern u32  g_avc_mb_mv_out[32];     /* @ 0x003d2918 */
extern u32  g_avc_cabac_end_ctx[32]; /* @ 0x003d2998 */
extern u32  g_avc_sub_part_cnt[4];   /* @ 0x003d2a18 */
extern u32  g_avc_nb_top_l0;         /* @ 0x003d2908 */
extern u32  g_avc_nb_top_l1;         /* @ 0x003d290c */
extern u32  g_avc_nb_tl_l0;          /* @ 0x003d2910 */
extern u32  g_avc_nb_tl_l1;          /* @ 0x003d2914 */
extern u32  g_avc_mb_ring[0x400];    /* @ 0x003d08b8 */
extern u32  g_avc_mb_dummy[0x16];    /* @ 0x003d0700 */
extern u32  g_avc_mb_left0[0x16];    /* @ 0x003d0758 */
extern u32  g_avc_mb_left1[0x16];    /* @ 0x003d07b0 */
extern u32  g_avc_mb_cur0[0x16];     /* @ 0x003d0808 */
extern u32  g_avc_mb_cur1[0x16];     /* @ 0x003d0860 */
extern const u8  g_avc_mb_part_tbl[]; /* @ 0x003c6a84 */
extern const u32 g_avc_b_dir_mask[];  /* @ 0x003c6ac4 */
extern const u8  g_avc_b_sub_tbl[];   /* @ 0x003c6b24 */

#define MBS_U8(off)  (*(u8  *)(g_avc_mb_state + (off)))
#define MBS_U16(off) (*(u16 *)(g_avc_mb_state + (off)))
#define MBS_U32(off) (*(u32 *)(g_avc_mb_state + (off)))

static inline void avc_wait_reg2(u32 reg, u32 err)
{
    s32 i = 0x1000;
    while (i-- > 0) {
        if (avc_rd(reg) & 1u) return;
    }
    avc_set_error(err);
}

extern void avc_build_implicit_weight_table(s32 l0, s32 l1);
extern void avc_mb_linebuf_reset_slice(void);
extern void avc_mb_linebuf_init(void);
extern s32  avc_mvpred_temporal_direct(s32 is_p, u32 blk, u32 dir_mask, s32 part_mode, s32 is_bot, u32 ref_l0, u32 ref_l1);
extern s32  avc_mvpred_col_mode_a(s32 blk, s32 is_bot);
extern s32  avc_mvpred_col_ref_map(s32 blk, u32 part_mode);
extern s32  avc_mvpred_col_mode_b(s32 blk, s32 is_bot);
extern void avc_mvpred_load_col_ref(s32 list_id, s32 pos, s32 unavail, u32 *out);

// @target 0x8836902c 0x6a8 avc_slice_regs_setup
s32 avc_slice_regs_setup(s32 *out_state)
{
    avc_clear_error();
    u32 st = g_slice[4];
    if (st > 4u) st -= 5u;
    if (st == 3u) st = 0u;
    if (st == 4u) st = 2u;
    MBS_U8(0x86) = (u8)st;

    u32 mbaff = MBS_U8(0x83);
    u32 r401 = (u32)g_slice[0x0c] | ((u32)g_slice[0x0d] << 1) | (mbaff << 2) |
               ((u32)g_slice[0x36] << 4) | ((u32)g_slice[0x37] << 8) |
               (((u32)g_pps[11] & 0x1fu) << 16);
    if (g_pps[8] == 2 && st == 1u) r401 = (r401 & 0xfffff00fu) | 0x01000550u;

    avc_wait_reg2(0x400, 10);
    avc_wr(0x400, (u32)MBS_U16(0x64) | ((u32)MBS_U16(0x66) << 8));
    avc_wr(0x401, r401);
    avc_wr(0x402, (((u32)(s8)g_slice[0x2f] & 0xfu) << 8) |
                  (((u32)(s8)g_slice[0x2e] & 0xfu) << 3) |
                  (g_slice[0x2d] & 3u));
    MBS_U8(0x87) = (u8)((s8)g_pps[9] + (s8)g_slice[0x2a] + 26);

    avc_wait_reg2(0x500, 0x0e);
    {
        s32 i;
        for (i = 0; i < 8; i++) {
            avc_wr(0x550, g_avc_hw_ref_codes[i]);
            avc_wr(0x551, g_avc_hw_ref_codes[8 + i]);
        }
    }
    avc_wr(0x501, st | (mbaff << 4));
    avc_wr(0x500, g_slice[0x0c]);

    MBS_U8(0x80) = 0; MBS_U8(0x81) = 0; MBS_U8(0x82) = 0;
    MBS_U32(0x8c) = (*(u32 *)g_slice != 0);
    MBS_U32(0x50) |= 0xc00000u;
    MBS_U32(0x54) = 0x00150000u;

    avc_wait_reg2(0x350, 6);
    avc_wr(0x350, g_pps[2] ? 2u : 3u);

    MBS_U8(0x84) = g_slice[0x0c];
    avc_wait_reg2(0x300, 1);
    avc_wr(0x304, 0);
    avc_wr(0x305, 0);
    avc_wr(0x300, (((u32)g_slice[0x28] & 0x1fu) << 5) | ((u32)g_slice[0x27] & 0x1fu));
    avc_wr(0x301, st | (mbaff << 4) | (((u32)MBS_U8(0x87) & 0x7fu) << 8) | (((u32)g_slice[0x29] & 3u) << 16));
    avc_wr(0x303, MBS_U8(0x84));

    avc_wait_reg2(0x400, 10);
    avc_wr(0x43f, 3);
    {
        s32 b, r;
        for (b = 0; b < 4; b++) {
            u32 base = 0x440u + (u32)b * 0x10u;
            for (r = 0; r < 10; r++) avc_wr(base + (u32)r, 0);
            avc_wr(base + 10u, 0x101);
            avc_wr(base + 11u, 0x101);
            avc_wr(base + 12u, 0x101);
        }
    }

    if (st == 1u) {
        MBS_U8(0x3a) = (*(u32 *)(g_avc_ref_l1_raw + 0x10) == 0);
        u32 n0 = mbaff ? ((u32)g_slice[0x27] * 2u + 1u) : (u32)g_slice[0x27];
        u32 n1 = mbaff ? ((u32)g_slice[0x28] * 2u + 1u) : (u32)g_slice[0x28];
        u32 i0, i1;
        for (i0 = 0; i0 <= n0; i0++) {
            for (i1 = 0; i1 <= n1; i1++) {
                avc_build_implicit_weight_table((s32)i0, (s32)i1);
            }
        }
    }

    MBS_U32(0x90) = (u32)(g_slice + 0x3c);
    MBS_U32(0x94) = (u32)(g_slice + 0xbc);
    MBS_U32(0x98) = (u32)(g_slice + 0x13c);
    MBS_U32(0x9c) = (u32)(g_slice + 0x1bc);
    avc_mb_linebuf_reset_slice();

    {
        s32 cur_poc = (s32)MBS_U32(0x00);
        s32 d0 = *(s32 *)(g_avc_ref_l1_raw + 8) - cur_poc;
        s32 d1 = *(s32 *)(g_avc_ref_l1_raw + 12) - cur_poc;
        if (d0 < 0) d0 = -d0;
        if (d1 < 0) d1 = -d1;
        MBS_U8(0x3b) = (u8)(g_slice[0x0c] == 0 && g_avc_ref_l1_raw[3] == 0);
        MBS_U8(0x3c) = (u8)(d0 < d1);
        MBS_U8(0x3d) = (u8)(g_avc_ref_l1_raw[3] + (u8)MBS_U32(0x0c) * 3u);
        MBS_U32(0x40) = *(u32 *)(g_avc_ref_l1_raw + 0x1c);
        MBS_U32(0x44) = *(u32 *)(g_avc_ref_l1_raw + 0x14);
        MBS_U16(0x222) = 0;
    }

    if (g_avc_error == 0) {
        s32 ok = mbaff ? avc_decode_slice_data_mbaff() : avc_decode_slice_data();
        u16 recon = MBS_U16(0x70);
        u16 total = MBS_U16(0x6c);
        *out_state = (recon == total) ? 2 : 1;
        if (!ok || *out_state == 2) {
            u32 target = (recon == total) ? (u32)total : (u32)recon;
            u32 prev = 0, stuck = 0, w = MBS_U16(0x64);
            for (;;) {
                u32 st2 = avc_rd(2);
                if (st2 != prev) { stuck = 0; prev = st2; }
                u32 done = (st2 & 0xffu) + 1u + ((st2 >> 8) & 0xffu) * w;
                if (done == target || ++stuck >= 0x1000u) break;
            }
            if (ok && *out_state == 2) {
                if (recon != total) avc_set_error(0x15);
                else if (stuck >= 0x1000u) avc_set_error(0x11);
            }
        }
    }
    return g_avc_error == 0;
}

// @target 0x883696d4 0x11c avc_slice_end_read_ctx
void avc_slice_end_read_ctx(void)
{
    s32 i;
    for (i = 0; i < 32; i++) g_avc_cabac_end_ctx[i] = avc_rd(0x30cu + (u32)i);
}

// @target 0x883697f0 0x584 avc_mvpred_read_results
void avc_mvpred_read_results(s32 is_top)
{
    u32 mask = MBS_U32(0x5c);
    if (mask == 0xffu) return;

    u32 r535 = avc_rd(0x535);
    u32 r536 = avc_rd(0x536);
    s32 q, k;
    for (q = 0; q < 4; q++) {
        if (mask & (1u << q)) {
            for (k = 0; k < 4; k++) {
                g_avc_mb_mv_out[q * 4 + k]      = avc_rd(0x503u + (u32)(q * 4 + k));
                g_avc_mb_mv_out[16 + q * 4 + k] = avc_rd(0x513u + (u32)(q * 4 + k));
            }
        }
    }
    avc_rd(0x52f);

    u8 st = MBS_U8(0x86);
    u8 mb_type = MBS_U8(0x84);
    u8 part = g_avc_mb_part_tbl[mb_type + st * 0x18];
    if (part == 3) {
        u32 sub = MBS_U16(0x220);
        if (st == 0) {
            for (q = 0; q < 4; q++) g_avc_sub_part_cnt[q] = (sub >> (q * 4)) & 3u;
        } else {
            for (q = 0; q < 4; q++) g_avc_sub_part_cnt[q] = g_avc_b_sub_tbl[(sub >> (q * 4)) & 0xfu];
        }
    } else {
        for (q = 0; q < 4; q++) g_avc_sub_part_cnt[q] = 0;
    }

    u32 dir_mask = 0xffffu;
    if (st != 0) dir_mask = (mb_type < 0x16) ? g_avc_b_dir_mask[mb_type] : avc_mvpred_pack_dir_mask();

    u32 ref_l0 = ((r536 & 0x7c1fu) << 5) | (r535 & 0x7c1fu);
    u32 ref_l1 = ((r535 >> 5) & 0x7c1fu) | (r536 & 0xf83e0u);
    u32 blk = 0;
    while (blk < 16u) {
        if (mask & (1u << (blk >> 2))) {
            blk += 4u;
        } else if (st == 0 && ((s32)(**(u32 **)(g_avc_mb_state + 0x250) << 22) < 0)) {
            for (k = 0; k < 16; k++) {
                g_avc_mb_mv_out[k] = 0;
                g_avc_mb_mv_out[16 + k] = 0x4000u;
            }
            blk = 16u;
        } else {
            u32 next_blk = (u32)avc_mvpred_temporal_direct(st == 0, blk, dir_mask, part, is_top == 0, ref_l0, ref_l1);
            if (MBS_U8(0x224) != 0) {
                u32 sub = MBS_U16(0x220);
                u32 zmask = MBS_U16(0x222);
                u32 b;
                for (b = blk; b < next_blk; b++) {
                    if ((sub & (0xfu << (b & 0xcu))) == 0) {
                        if ((g_avc_mb_mv_out[b] & g_avc_mb_mv_out[16 + b] & 0x4000u) != 0) {
                            g_avc_mb_mv_out[b] = 0;
                            g_avc_mb_mv_out[16 + b] = 0;
                        }
                        if ((zmask >> b) & 1u) {
                            if ((g_avc_mb_mv_out[b] & 0xf0008000u) == 0) g_avc_mb_mv_out[b] = 0;
                            if ((g_avc_mb_mv_out[16 + b] & 0xf0008000u) == 0) g_avc_mb_mv_out[16 + b] = 0;
                        }
                    }
                }
            }
            blk = next_blk;
        }
    }

    avc_wait_reg2(0x500, 0x0e);
    for (k = 0; k < 32; k++) avc_wr(0x524u + (u32)k, g_avc_mb_mv_out[k]);
    avc_wr(0x546, 0xff);
    avc_wr(0x54f, 2);
    avc_wait_reg2(0x502, 0x10);
}

// @target 0x88369d74 0x8fc avc_mvpred_temporal_direct
s32 avc_mvpred_temporal_direct(s32 is_p, u32 blk, u32 dir_mask, s32 part_mode, s32 is_bot, u32 ref_l0, u32 ref_l1)
{
    u32 bmask = 0xffffu;
    s32 step = 16;
    if (part_mode == 1) {
        bmask = 0xffu << (blk & 31u);
        step = 8;
    } else if (part_mode == 2) {
        bmask = 0xf0fu << (blk & 31u);
        step = (blk == 0) ? 4 : 12;
    } else if (part_mode == 3) {
        u32 sub_i = blk & 3u, sh = blk & 0xcu;
        u32 sp = g_avc_sub_part_cnt[blk >> 2];
        if (sub_i == 0) {
            if (sp == 0)      { bmask = 0xfu << sh; step = 4; }
            else if (sp == 1) { bmask = 0x3u << sh; step = 2; }
            else if (sp == 2) { bmask = 0x5u << sh; step = 1; }
            else              { bmask = 0x1u << sh; step = 1; }
        } else if (sub_i == 1) {
            if (sp == 2)      { bmask = 0xau << sh; step = 3; }
            else              { bmask = 0x2u << sh; step = 1; }
        } else if (sub_i == 2) {
            if (sp == 1)      { bmask = 0xcu << sh; step = 2; }
            else              { bmask = 0x4u << sh; step = 1; }
        } else {
            bmask = 0x8u << sh; step = 1;
        }
    }

    u32 fbits = MBS_U8(0x84);
    u32 cur_fld = fbits & 1u;
    u32 f_top   = (fbits >> 2) & 1u;
    u32 f_tr    = (fbits >> 3) & 1u;
    u32 f_left  = (fbits >> 4) & 1u;
    u32 f_tl    = (fbits >> 1) & 1u;
    if (is_bot == 1 && cur_fld == 0) { f_top = 0; f_tr = 0; f_tl = f_left; }

    u32 qblk = blk;
    s32 qpart = part_mode;
    if (!is_p && part_mode == 3 && ((MBS_U16(0x220) & (0xfu << (blk & 0xcu))) == 0)) {
        qblk = 0; qpart = 0;
    }

    s32 pos_a = avc_mvpred_col_mode_a((s32)qblk, is_bot);
    s32 pos_b = avc_mvpred_sub_part_map(qblk);
    s32 pos_c = avc_mvpred_col_ref_map((s32)qblk, (u32)qpart);
    s32 ua = 0, ub = 0, uc = 0, ud = 0;
    u32 fa = 0, fb = 0, fc = 0, fd = 0;
    avc_mvpred_load_col_mv(pos_a, f_left, f_top, f_tr, f_tl, cur_fld, &ua, &fa);
    avc_mvpred_load_col_mv(pos_b, f_left, f_top, f_tr, f_tl, cur_fld, &ub, &fb);
    avc_mvpred_load_col_mv(pos_c, f_left, f_top, f_tr, f_tl, cur_fld, &uc, &fc);
    s32 pos_d = 0;
    if (uc == 1) {
        pos_d = avc_mvpred_col_mode_b((s32)qblk, is_bot);
        avc_mvpred_load_col_mv(pos_d, f_left, f_top, f_tr, f_tl, cur_fld, &ud, &fd);
    }

    s32 l;
    for (l = 0; l < 2; l++) {
        u32 lm = (dir_mask >> ((l & 1) << 4)) & 0xffffu;
        if (!((lm >> blk) & 1u)) {
            u32 i;
            for (i = blk; i < 16u; i++) {
                if ((bmask >> i) & 1u) g_avc_mb_mv_out[l * 16 + i] = 0x4000u;
            }
        } else {
            u32 ma = 0, mb = 0, mc = 0;
            avc_mvpred_load_col_ref(l, pos_a, ua, &ma);
            avc_mvpred_load_col_ref(l, pos_b, ub, &mb);
            s32 uc_eff = uc;
            u32 fc_eff = fc;
            if (uc == 0) {
                avc_mvpred_load_col_ref(l, pos_c, 0, &mc);
            } else {
                avc_mvpred_load_col_ref(l, pos_d, ud, &mc);
                uc_eff = ud; fc_eff = fd;
            }
            s32 mva_y = ((s32)(ma << 4)) >> 20, mva_x = ((s32)(ma << 18)) >> 18;
            s32 mvb_y = ((s32)(mb << 4)) >> 20, mvb_x = ((s32)(mb << 18)) >> 18;
            s32 mvc_y = ((s32)(mc << 4)) >> 20, mvc_x = ((s32)(mc << 18)) >> 18;
            u32 ra = (ma & 0x4000u) ? 0xffffffffu : (((ma & 0xffffu) >> 15) | ((ma >> 27) & 0x1eu));
            u32 rb = (mb & 0x4000u) ? 0xffffffffu : (((mb & 0xffffu) >> 15) | ((mb >> 27) & 0x1eu));
            u32 rc = (mc & 0x4000u) ? 0xffffffffu : (((mc & 0xffffu) >> 15) | ((mc >> 27) & 0x1eu));

            s32 mvd_y = 0, mvd_x = 0;
            if ((s32)(**(u32 **)(g_avc_mb_state + 0x250) << 22) >= 0) {
                u32 w = g_avc_cabac_end_ctx[l * 16 + blk];
                mvd_y = ((s32)(w << 4)) >> 20;
                mvd_x = ((s32)(w << 18)) >> 18;
            }
            u32 rpack = (l == 0) ? ref_l0 : ref_l1;
            u32 qidx = blk >> 2;
            u32 ref = (qidx == 0) ? (rpack & 0x1fu) :
                      (qidx == 1) ? ((rpack >> 10) & 0x1fu) :
                      (qidx == 2) ? ((rpack >> 5) & 0x1fu) :
                                    ((rpack >> 15) & 0x1fu);

            if (MBS_U8(0x83) == 1) {
                if ((s32)ra >= 0) avc_mvpred_scale_poc(&ra, &mva_y, cur_fld, fa);
                if ((s32)rb >= 0) avc_mvpred_scale_poc(&rb, &mvb_y, cur_fld, fb);
                if ((s32)rc >= 0) avc_mvpred_scale_poc(&rc, &mvc_y, cur_fld, fc_eff);
            }

            s32 py, px;
            if (!is_p && (((s32)(**(u32 **)(g_avc_mb_state + 0x250) << 22) < 0) ||
                          MBS_U8(0x84) == 0 ||
                          (MBS_U8(0x84) == 0x16 && ((MBS_U16(0x220) & (0xfu << (blk & 0xcu))) == 0)))) {
                ref = avc_clamp_min0_32(ra, rb, rc);
                goto median_pred;
            } else if (part_mode == 2) {
                if (!(blk & 4u) && ra == ref) { py = mva_y; px = mva_x; }
                else if ((blk & 4u) && rc == ref) { py = mvc_y; px = mvc_x; }
                else goto median_pred;
            } else if (part_mode == 1) {
                if ((blk & 8u) && ra == ref) { py = mva_y; px = mva_x; }
                else if (!(blk & 8u) && rb == ref) { py = mvb_y; px = mvb_x; }
                else goto median_pred;
            } else {
median_pred:
                if (ub == 1 && uc_eff == 1) { py = mva_y; px = mva_x; }
                else if (ra == ref && rb != ref && rc != ref) { py = mva_y; px = mva_x; }
                else if (ra != ref && rb == ref && rc != ref) { py = mvb_y; px = mvb_x; }
                else if (ra != ref && rb != ref && rc == ref) { py = mvc_y; px = mvc_x; }
                else {
                    py = avc_clamp_range(mva_y, mvb_y, mvc_y);
                    px = avc_clamp_range(mva_x, mvb_x, mvc_x);
                }
            }

            u32 packed = 0x4000u;
            if (ref != 0xffffffffu) {
                packed = ((ref & 1u) << 15) | ((ref & 0x1eu) << 27) |
                         ((u32)(mvd_x + px) & 0x3fffu) | (((u32)(mvd_y + py) & 0xfffu) << 16);
            }
            u32 i;
            for (i = blk; i < 16u; i++) {
                if ((bmask >> i) & 1u) g_avc_mb_mv_out[l * 16 + i] = packed;
            }
        }
        if (is_p) {
            u32 i;
            for (i = blk; i < 16u; i++) {
                if ((bmask >> i) & 1u) g_avc_mb_mv_out[16 + i] = 0x4000u;
            }
            break;
        }
    }
    return (s32)blk + step;
}

// @target 0x8836a670 0x1f0 avc_mvpred_col_mode_a
s32 avc_mvpred_col_mode_a(s32 blk, s32 is_bot)
{
    u32 lf = (MBS_U8(0x84) >> 4) & 1u;
    u32 cf = MBS_U8(0x84) & 1u;
    u8 mbaff = MBS_U8(0x83);

    switch (blk) {
    case 0:
        if (!mbaff || !is_bot) return 0x16;
        if (!cf && !lf) return 0x1a;
        if (!cf && lf)  return 0x18;
        return (!lf) ? 0x16 : 0x1a;
    case 1: case 3: case 5: case 7: case 9: case 11: case 13: case 15:
        return blk - 1;
    case 2:
        if (!mbaff) return 0x17;
        if (!is_bot) {
            if (!cf && !lf) return 0x17;
            if (!cf && lf)  return 0x16;
            return (!lf) ? 0x18 : 0x17;
        }
        if (!cf && !lf) return 0x1b;
        if (!cf && lf)  return 0x18;
        return (!lf) ? 0x18 : 0x1b;
    case 4: case 6: case 12: case 14:
        return blk - 3;
    case 8:
        if (!mbaff) return 0x18;
        if (!is_bot) {
            if (!cf && !lf) return 0x18;
            if (!cf && lf)  return 0x17;
            return (!lf) ? 0x1a : 0x18;
        }
        if (!cf && !lf) return 0x1c;
        if (!cf && lf)  return 0x19;
        return (!lf) ? 0x1a : 0x1c;
    case 10:
        if (!mbaff) return 0x19;
        if (!is_bot) {
            if (!cf && !lf) return 0x19;
            if (!cf && lf)  return 0x17;
            return (!lf) ? 0x1c : 0x19;
        }
        if (!cf && !lf) return 0x1d;
        if (!cf && lf)  return 0x19;
        return (!lf) ? 0x1c : 0x1d;
    default:
        return 0x1e;
    }
}

// @target 0x8836a8ac 0x124 avc_mvpred_col_ref_map
s32 avc_mvpred_col_ref_map(s32 blk, u32 part_mode)
{
    switch (blk) {
    case 0:
        if (part_mode < 2u) return 0x15;
        if (part_mode == 2u) return 0x13;
        return (g_avc_sub_part_cnt[0] > 1u) ? 0x12 : 0x13;
    case 1:  return 0x13;
    case 2:  return (g_avc_sub_part_cnt[0] == 1u) ? 0x1e : 1;
    case 4:  return (part_mode == 2u) ? 0x15 : ((g_avc_sub_part_cnt[1] > 1u) ? 0x14 : 0x15);
    case 5:  return 0x15;
    case 6:  return (g_avc_sub_part_cnt[1] == 1u) ? 0x1e : 5;
    case 8:  return (part_mode == 1u) ? 0x1e : ((g_avc_sub_part_cnt[2] > 1u) ? 3 : 6);
    case 9:  return 6;
    case 10: return (g_avc_sub_part_cnt[2] == 1u) ? 0x1e : 9;
    case 12: return (g_avc_sub_part_cnt[3] > 1u) ? 7 : 0x1e;
    case 14: return (g_avc_sub_part_cnt[3] == 1u) ? 0x1e : 0x0d;
    default: return 0x1e;
    }
}

// @target 0x8836a9d0 0x204 avc_mvpred_col_mode_b
s32 avc_mvpred_col_mode_b(s32 blk, s32 is_bot)
{
    u32 lf = (MBS_U8(0x84) >> 4) & 1u;
    u32 cf = MBS_U8(0x84) & 1u;
    u8 mbaff = MBS_U8(0x83);

    switch (blk) {
    case 0:
        if (mbaff == 1 && is_bot == 1 && !cf && lf) return 0x1b;
        return 0x10;
    case 1: return 0x11;
    case 2:
        if (!mbaff) return 0x16;
        if (!is_bot) {
            if (!cf && !lf) return 0x16;
            if (!cf && lf)  return 0x1a;
            return (!lf) ? 0x17 : 0x16;
        }
        if (!cf && !lf) return 0x1a;
        if (!cf && lf)  return 0x1c;
        return (!lf) ? 0x17 : 0x1a;
    case 3: case 7: case 11: case 15: return blk - 3;
    case 4: case 5: return blk + 0x0e;
    case 6: case 14: return blk - 5;
    case 8:
        if (!mbaff) return 0x17;
        if (!is_bot) {
            if (!cf && !lf) return 0x17;
            if (!cf && lf)  return 0x1a;
            return (!lf) ? 0x19 : 0x17;
        }
        if (!cf && !lf) return 0x1b;
        if (!cf && lf)  return 0x1c;
        return (!lf) ? 0x19 : 0x1b;
    case 9: case 13: return blk - 7;
    case 10:
        if (!mbaff) return 0x18;
        if (!is_bot) {
            if (!cf && !lf) return 0x18;
            if (!cf && lf)  return 0x1b;
            return (!lf) ? 0x1b : 0x18;
        }
        if (!cf && !lf) return 0x1c;
        if (!cf && lf)  return 0x1d;
        return (!lf) ? 0x1b : 0x1c;
    case 12: return 3;
    default: return 0x1e;
    }
}

// @target 0x8836acd8 0xd8 avc_mvpred_load_col_ref
void avc_mvpred_load_col_ref(s32 list_id, s32 pos, s32 unavail, u32 *out)
{
    u32 v;
    if (pos == 0x10) {
        v = (list_id == 0) ? g_avc_nb_tl_l0 : g_avc_nb_tl_l1;
    } else if (pos == 0x15) {
        v = (list_id == 0) ? g_avc_nb_top_l0 : g_avc_nb_top_l1;
    } else if ((pos >= 0x11 && pos <= 0x14) || pos == 0x1e) {
        v = 0x4000u;
    } else if (pos >= 0x16 && pos <= 0x19) {
        u32 *base = *(u32 **)(g_avc_mb_state + 0x274);
        v = base[6 + list_id * 4 + (pos - 0x16)];
    } else if (pos >= 0x1a && pos <= 0x1d) {
        u32 *base = *(u32 **)(g_avc_mb_state + 0x278);
        v = base[6 + list_id * 4 + (pos - 0x1a)];
    } else {
        v = g_avc_mb_mv_out[list_id * 16 + pos];
    }
    if (unavail || (v & 0x4000u)) v = 0x4000u;
    *out = v;
}

// @target 0x8836ae00 0xe8 avc_setup_ref_lists
void avc_setup_ref_lists(s32 poc, u32 top_poc, u32 bot_poc, u32 field, u32 mbinfo, u32 col)
{
    MBS_U32(0x0c) = field & 0xffu;
    u16 w = (u16)(*(u32 *)(g_sps + 0x414) + 1u);
    MBS_U16(0x64) = w;
    MBS_U8(0x83)  = g_sps[0x41d] & (u8)(~g_slice[0x0c]) & 1u;
    MBS_U16(0x68) = (u16)(w + 2);
    MBS_U8(0x85)  = g_pps[13];
    MBS_U32(0x50) = 0x00150000u;
    u16 h = (u16)(((2u - g_sps[0x41c]) * (*(u32 *)(g_sps + 0x418) + 1u)) / (g_slice[0x0c] + 1u));
    MBS_U16(0x66) = h;
    MBS_U16(0x6c) = (u16)(w * h);
    MBS_U16(0x6e) = 0; MBS_U16(0x70) = 0;
    MBS_U16(0x72) = 0; MBS_U16(0x76) = 0;
    MBS_U16(0x74) = 0; MBS_U16(0x78) = 0;
    MBS_U32(0x00) = (u32)poc;
    MBS_U32(0x04) = top_poc;
    MBS_U32(0x08) = bot_poc;
    MBS_U32(0x10) = mbinfo;
    MBS_U32(0x14) = col;
    avc_mb_linebuf_init();
    MBS_U8(0x58) = 0;
}

// @target 0x8836af14 0x148 avc_mb_linebuf_init
void avc_mb_linebuf_init(void)
{
    u32 cnt = (u32)MBS_U16(0x68) << 1;
    u32 *p = g_avc_mb_ring;
    u32 i;
    for (i = 0; i < cnt; i++, p += 0x16) {
        p[0] &= 0xfffcfffdu;
        p[3] = 0; p[4] = 0; p[5] = 0;
    }
    g_avc_mb_left0[0] &= 0xfffcfffdu; g_avc_mb_left0[3] = 0; g_avc_mb_left0[4] = 0; g_avc_mb_left0[5] = 0;
    avc_mb_clear_mv_ctx(g_avc_mb_left0);
    g_avc_mb_left1[0] &= 0xfffcfffdu; g_avc_mb_left1[3] = 0; g_avc_mb_left1[4] = 0; g_avc_mb_left1[5] = 0;
    avc_mb_clear_mv_ctx(g_avc_mb_left1);
    g_avc_mb_dummy[0] &= 0xfffcfffdu; g_avc_mb_dummy[3] = 0; g_avc_mb_dummy[4] = 0; g_avc_mb_dummy[5] = 0;
    avc_mb_clear_mv_ctx(g_avc_mb_dummy);
    avc_mb_clear_cabac_ctx(g_avc_mb_dummy);

    for (i = 0x230; i <= 0x278; i += 4) MBS_U32(i) = (u32)g_avc_mb_dummy;
    MBS_U32(0x27c) = (u32)g_avc_mb_cur0;
    MBS_U32(0x250) = (u32)g_avc_mb_ring;
    MBS_U32(0x228) = 0;
    MBS_U32(0x22c) = (u32)g_avc_mb_ring;
    MBS_U32(0x24c) = (u32)g_avc_mb_cur0;
}

// @target 0x8836b05c 0x104 avc_build_implicit_weight_table
void avc_build_implicit_weight_table(s32 l0, s32 l1)
{
    s32 lt0 = *(s32 *)(g_avc_ref_l0_raw + l0 * 0x24 + 0x10);
    s32 lt1 = *(s32 *)(g_avc_ref_l1_raw + l1 * 0x24 + 0x10);
    avc_calc_implicit_weight_entry(0, l0, l1, *(s32 *)(g_avc_ref_l0_raw + l0 * 0x24 + 4),
                                   *(s32 *)(g_avc_ref_l1_raw + l1 * 0x24 + 4), lt0, lt1);
    avc_calc_implicit_weight_entry(1, l0, l1, (s32)g_avc_poc_top[l0], (s32)g_avc_poc_top[8 + l1], lt0, lt1);
    avc_calc_implicit_weight_entry(2, l0, l1, (s32)g_avc_poc_bot[l0], (s32)g_avc_poc_bot[8 + l1], lt0, lt1);
}

// @target 0x8836b160 0x144 avc_mb_linebuf_reset_slice
void avc_mb_linebuf_reset_slice(void)
{
    u32 cnt = (u32)MBS_U16(0x68) << 1;
    u32 *p = g_avc_mb_ring;
    u32 i;
    for (i = 0; i < cnt; i++, p += 0x16) {
        p[0] = (p[0] & 0xfc030102u) | 0x100u;
        p[1] = 0; p[2] = 0;
        avc_mb_clear_cabac_ctx(p);
    }
    g_avc_mb_left0[0] = (g_avc_mb_left0[0] & 0xfc030102u) | 0x100u;
    g_avc_mb_left0[1] = 0; g_avc_mb_left0[2] = 0;
    avc_mb_clear_cabac_ctx(g_avc_mb_left0);
    avc_mb_clear_cabac_ctx(g_avc_mb_cur0);

    g_avc_mb_left1[0] = (g_avc_mb_left1[0] & 0xfc030102u) | 0x100u;
    g_avc_mb_left1[1] = 0; g_avc_mb_left1[2] = 0;
    avc_mb_clear_cabac_ctx(g_avc_mb_left1);
    avc_mb_clear_cabac_ctx(g_avc_mb_cur1);

    g_avc_mb_dummy[0] = (g_avc_mb_dummy[0] & 0xfc030102u) | 0x100u;
    g_avc_mb_dummy[1] = 0; g_avc_mb_dummy[2] = 0;
}
