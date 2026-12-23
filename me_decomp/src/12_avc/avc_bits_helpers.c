#include "me_avc_hw.h"

extern AvcSps g_sps;
extern u8     g_pps[0x10];
extern u8     g_slice[0x250];
extern u32    g_avc_error;
extern u8     g_avc_sei_pic_timing_active; /* @ 0x003d0464 */
extern u32    g_avc_bit_pos;               /* @ 0x003d0468 */
extern u32    g_avc_max_mbs;               /* @ 0x003d046c */
extern u32    g_avc_mvpred_sub_dir;        /* @ 0x003d06a0 */
extern u8     g_avc_mbinfo_enabled;        /* @ 0x003d06a5 */
extern u8     g_avc_linebuf_scratch[];     /* @ 0x003d2a28 */

typedef struct AvcMbLoopStateMin {
    u8  pad00[0x50];
    u16 cur_mb_x;               /* offset +0x4cc in full struct */
    u8  pad52[0x31];
    u8  has_first_mb_offset_b3; /* offset +0x4ff in full struct */
} AvcMbLoopStateMin;

extern u16 g_avc_cur_mb_x;
extern u8  g_avc_has_first_mb_b3;

void avc_set_error(u32 code);

// @target 0x88367474 0x68 avc_next_nal
u32 avc_next_nal(void)
{
    int i = 0x1000;
    do {
        if ((AVC_RD(0x0350) & 1u) != 0) goto kick;
        i--;
    } while (i != 0);
    avc_set_error(6);
kick:
    AVC_WR0(0x0350);
    i = 0x1000;
    do {
        if ((AVC_RD(0x0370) & 1u) != 0) goto read_hdr;
        i--;
    } while (i != 0);
    avc_set_error(9);
read_hdr:
    return AVC_RD(0x0371) & 0xffu;
}

// @target 0x88368968 0x0c avc_reset_sei_state
void avc_reset_sei_state(void)
{
    g_avc_sei_pic_timing_active = 0;
}

// @target 0x88368974 0x0c avc_has_sei_pic_timing
u8 avc_has_sei_pic_timing(void)
{
    return g_avc_sei_pic_timing_active;
}

// @target 0x88368980 0x80 avc_reset_param_sets
void avc_reset_param_sets(void)
{
    u8 *p = (u8 *)&g_sps;
    u32 i;
    for (i = 0; i < 0x43cu; i++) {
        p[i] = 0;
    }
    for (i = 0; i < 0x10u; i++) {
        g_pps[i] = 0;
    }
    for (i = 0; i < 0x250u; i++) {
        g_slice[i] = 0;
    }
    g_sps.vui_defaults[0] = 0x17;
    g_sps.vui_defaults[1] = 0x17;
    g_sps.vui_defaults[2] = 0x17;
    g_sps.vui_defaults[3] = 0x18;
}

// @target 0x88368a00 0x0c avc_set_max_mbs
void avc_set_max_mbs(u32 mbs)
{
    g_avc_max_mbs = mbs;
}

// @target 0x88368c74 0x88 avc_bits_u
u32 avc_bits_u(u32 n)
{
    if (n == 0) {
        return 0;
    }
    g_avc_bit_pos += n;
    int i = 0x1000;
    do {
        if ((AVC_RD(0x0360) & 1u) != 0) goto kick;
        i--;
    } while (i != 0);
    avc_set_error(7);
kick:
    AVC_WR(0x0360, n);
    i = 0x1000;
    do {
        if ((AVC_RD(0x0361) & 1u) != 0) goto done;
        i--;
    } while (i != 0);
    avc_set_error(8);
done:
    return AVC_RD(0x0362);
}

// @target 0x88368cfc 0x94 avc_bits_ue
u32 avc_bits_ue(void)
{
    int i = 0x1000;
    do {
        if ((AVC_RD(0x0360) & 1u) != 0) goto kick;
        i--;
    } while (i != 0);
    avc_set_error(7);
kick:
    AVC_WR(0x0360, 0x3e);
    i = 0x1000;
    do {
        if ((AVC_RD(0x0361) & 1u) != 0) goto done;
        i--;
    } while (i != 0);
    avc_set_error(8);
done:
    g_avc_bit_pos += AVC_RD(0x0363);
    u32 val = AVC_RD(0x0362);
    if (AVC_RD(0x0364) != 0) {
        avc_set_error(0x13);
        val = 0;
    }
    return val;
}

// @target 0x88368d90 0x94 avc_bits_se
s32 avc_bits_se(void)
{
    int i = 0x1000;
    do {
        if ((AVC_RD(0x0360) & 1u) != 0) goto kick;
        i--;
    } while (i != 0);
    avc_set_error(7);
kick:
    AVC_WR(0x0360, 0x3f);
    i = 0x1000;
    do {
        if ((AVC_RD(0x0361) & 1u) != 0) goto done;
        i--;
    } while (i != 0);
    avc_set_error(8);
done:
    g_avc_bit_pos += AVC_RD(0x0363);
    s32 val = (s32)AVC_RD(0x0362);
    if (AVC_RD(0x0364) != 0) {
        avc_set_error(0x13);
        val = 0;
    }
    return val;
}

// @target 0x88368f64 0x0c avc_clear_error
void avc_clear_error(void)
{
    g_avc_error = 0;
}

// @target 0x88368f70 0x14 avc_set_error
void avc_set_error(u32 err_code)
{
    if (g_avc_error == 0) {
        g_avc_error = err_code;
    }
}

// @target 0x88368f84 0x48 avc_is_recoverable_slice_error
int avc_is_recoverable_slice_error(void)
{
    u32 e = g_avc_error;
    if ((e - 3u) < 2u || e == 0x11u || e == 0x12u) {
        return 1;
    }
    return e == 0x15u;
}

// @target 0x88368fcc 0x14 avc_is_unsupported_b_error
int avc_is_unsupported_b_error(void)
{
    return g_avc_error == 0x17u;
}

// @target 0x88368fe0 0x24 avc_mb_clear_cabac_ctx
void avc_mb_clear_cabac_ctx(u32 *mb)
{
    mb[0x15] = 0;
    mb[0x0e] = 0;
    mb[0x0f] = 0;
    mb[0x10] = 0;
    mb[0x11] = 0;
    mb[0x12] = 0;
    mb[0x13] = 0;
    mb[0x14] = 0;
}

// @target 0x88369004 0x28 avc_mb_clear_mv_ctx
void avc_mb_clear_mv_ctx(u32 *mb)
{
    mb[0x0d] = 0x4000u;
    mb[0x06] = 0x4000u;
    mb[0x07] = 0x4000u;
    mb[0x08] = 0x4000u;
    mb[0x09] = 0x4000u;
    mb[0x0a] = 0x4000u;
    mb[0x0b] = 0x4000u;
    mb[0x0c] = 0x4000u;
}

// @target 0x8836a5f0 0x80 avc_mvpred_pack_dir_mask
u32 avc_mvpred_pack_dir_mask(void)
{
    u32 mask = 0;
    int i;
    for (i = 0; i < 4; i++) {
        u32 sub = (g_avc_mvpred_sub_dir >> (i << 2)) & 0xfu;
        u32 bits;
        switch (sub) {
        case 0: case 3: case 8: case 9: case 12:
            bits = 0x000f000fu;
            break;
        case 1: case 4: case 5: case 10:
            bits = 0x0000000fu;
            break;
        case 2: case 6: case 7: case 11:
            bits = 0x000f0000u;
            break;
        default:
            continue;
        }
        mask |= bits << (i << 2);
    }
    return mask;
}

// @target 0x8836a860 0x4c avc_mvpred_sub_part_map
s32 avc_mvpred_sub_part_map(s32 idx)
{
    switch (idx) {
    case 0: case 1:
        return idx + 0x11;
    case 2: case 3: case 6: case 7:
    case 10: case 11: case 14: case 15:
        return idx - 2;
    case 4: case 5:
        return idx + 0x0f;
    case 8: case 9: case 12: case 13:
        return idx - 6;
    default:
        return 0x1e;
    }
}

// @target 0x8836abd4 0x78 avc_mvpred_scale_poc
void avc_mvpred_scale_poc(s32 *a, s32 *b, s32 m0, s32 m1)
{
    if (m0 == 0 && m1 == 1) {
        *b = *b << 1;
        *a = *a / 2;
    } else if (m0 == 1 && m1 == 0) {
        *b = *b / 2;
        *a = *a << 1;
    }
}

// @target 0x8836ac4c 0x8c avc_mvpred_load_col_mv
void avc_mvpred_load_col_mv(u32 mode, u32 p1, u32 p2, u32 p3, u32 p4, u32 p5,
                            u32 *out_flag, u32 *out_val)
{
    switch (mode) {
    case 0x10:
        *out_flag = g_avc_has_first_mb_b3;
        *out_val = p4;
        break;
    case 0x11: case 0x12: case 0x13: case 0x14:
        *out_flag = 1;
        *out_val = p2;
        break;
    case 0x15:
        *out_flag = 0;
        *out_val = p3;
        break;
    case 0x16: case 0x17: case 0x18: case 0x19:
    case 0x1a: case 0x1b: case 0x1c: case 0x1d:
        *out_flag = (g_avc_cur_mb_x == 0);
        *out_val = p1;
        break;
    case 0x1e:
        *out_flag = 1;
        *out_val = 0;
        break;
    default:
        *out_flag = 0;
        *out_val = p5;
        break;
    }
}

// @target 0x8836adb0 0x34 avc_clamp_min0_32
s32 avc_clamp_min0_32(s32 a, s32 b, s32 c)
{
    s32 r = (a >= 0) ? a : 32;
    if (b >= 0 && b < r) r = b;
    if (c >= 0 && c < r) r = c;
    return (r == 32) ? -1 : r;
}

// @target 0x8836ade4 0x1c avc_clamp_range
s32 avc_clamp_range(s32 a, s32 b, s32 c)
{
    /* Median of (a, b, c) */
    s32 mx = (a > c) ? a : c;
    s32 mn = (b < c) ? b : c;
    s32 ab = (a < b) ? b : a;
    if (mn < ab) ab = mn;
    if (mx < mn) mn = mx;
    return (mn < ab) ? mn : ab;
}

// @target 0x8836aee8 0x08 avc_ctx_hook_nop
void avc_ctx_hook_nop(void)
{
}

// @target 0x8836aef0 0x0c avc_get_linebuf_base
void *avc_get_linebuf_base(void)
{
    return g_avc_linebuf_scratch;
}

// @target 0x8836aefc 0x0c avc_set_mbinfo_enabled
void avc_set_mbinfo_enabled(u8 enabled)
{
    g_avc_mbinfo_enabled = enabled;
}

// @target 0x8836af08 0x0c avc_mbinfo_is_enabled
u8 avc_mbinfo_is_enabled(void)
{
    return g_avc_mbinfo_enabled;
}
