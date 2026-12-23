#include "me_types.h"

extern void vme_dma_2d_b(u32 addr, u32 vme_dst, u32 w, u32 h, u32 s, u32 p5, u32 p6, u32 c2);
extern void vme_dma_2d_d(u32 addr, u32 vme_dst, u32 w, u32 h, u32 s, u32 p5, u32 p6, u32 c2);
extern void vme_wait_dma(void);
extern int  atrac3p_parse_config(u32 *out_rate, u32 *out_ch_cfg, s32 *out_fs, const u8 *hdr); /* @ 0x8833acdc */
extern void atrac3p_read_bits_41914(u32 nbits, void *bs, u32 *p2, u32 *out); /* @ 0x88341914 */

extern const u8 g_atrac3p_ch_tbl[];      /* @ 0x0039da4c */
extern const u8 g_atrac3p_sub_ch_tbl[];  /* @ 0x0039da54 */

// @target 0x88338d10 0x18 atrac3p_valid_srate
int atrac3p_valid_srate(u32 srate)
{
    return (srate == 44100u || srate == 48000u);
}

// @target 0x88338d28 0x0c atrac3p_valid_ch_cfg
int atrac3p_valid_ch_cfg(s32 cfg)
{
    return (u32)(cfg - 1) < 7u;
}

// @target 0x88338d34 0x0c atrac3p_valid_frame_size
int atrac3p_valid_frame_size(s32 sz)
{
    return (u32)(sz - 1) < 0x1000u;
}

// @target 0x88338d40 0x2c atrac3p_valid_out_channels
int atrac3p_valid_out_channels(u32 cfg, u32 nch)
{
    return (nch == (u32)g_atrac3p_ch_tbl[cfg & 7u] || nch == 2u);
}

// @target 0x88338d6c 0x24 atrac3p_valid_sub_idx
int atrac3p_valid_sub_idx(s32 idx, const u8 *ctx)
{
    if (idx < 0 || idx >= *(const s32 *)(ctx + 0x70)) {
        return 0;
    }
    return 1;
}

// @target 0x88338d9c 0x0c me_cmd_atrac3plus_get_ctx_size
u32 me_cmd_atrac3plus_get_ctx_size(void)
{
    return 0x00020400u;
}

// @target 0x88338db0 0x0c me_cmd_atrac3plus_get_info_size
u32 me_cmd_atrac3plus_get_info_size(void)
{
    return 0xd0100826u;
}

// @target 0x88338dbc 0x20 atrac3p_set_flag84
u32 atrac3p_set_flag84(s32 flag, u8 *ctx)
{
    if (flag == 0) {
        *(u32 *)(ctx + 0x84) = 0;
        return 0;
    }
    *(u32 *)(ctx + 0x84) = 1;
    return 1;
}

// @target 0x88338ec0 0x30 me_cmd_atrac3plus_check
u32 me_cmd_atrac3plus_check(u32 *out_rate, u32 *out_ch_cfg, s32 *out_fs, const u8 *hdr)
{
    if (atrac3p_parse_config(out_rate, out_ch_cfg, out_fs, hdr) == 0) {
        return 0x80004005u;
    }
    return 0;
}

// @target 0x88339050 0x84 atrac3p_get_sub_channels
u32 atrac3p_get_sub_channels(s32 sub_idx, u32 *out_ch, u8 *ctx)
{
    if (atrac3p_valid_sub_idx(sub_idx, ctx) == 0) {
        *(u32 *)(ctx + 0x78) = 0x205u;
        return 0x80004005u;
    }
    *out_ch = g_atrac3p_sub_ch_tbl[sub_idx + *(s32 *)(ctx + 0x68) * 5];
    return 0;
}

// @target 0x883390d4 0x8c me_cmd_atrac3plus_get_total_ch
u32 me_cmd_atrac3plus_get_total_ch(s32 *out_total, u8 *ctx)
{
    *out_total = 0;
    s32 i;
    for (i = 0; i < *(s32 *)(ctx + 0x70); i++) {
        u32 ch;
        if (atrac3p_get_sub_channels(i, &ch, ctx) != 0) {
            return 0x80004005u;
        }
        *out_total += (s32)ch;
    }
    return 0;
}

// @target 0x883391a0 0x48 me_cmd_atrac3plus_reset
u32 me_cmd_atrac3plus_reset(s32 mode, u8 *ctx)
{
    if (mode == 1 || mode == 8 || mode == 0x800) {
        *(s32 *)(ctx + 0x88) = mode;
        return 0;
    }
    *(u32 *)(ctx + 0x78) = 0x8001u;
    *(u32 *)(ctx + 0x88) = 1;
    return 0x80004005u;
}

// @target 0x88339cf4 0x10 me_cmd_atrac3plus_get_last_err
u32 me_cmd_atrac3plus_get_last_err(u32 *out_err, const u8 *ctx)
{
    *out_err = *(const u32 *)(ctx + 0x78);
    return 0;
}

// @target 0x88339d04 0x70 atrac3p_get_sub_err
u32 atrac3p_get_sub_err(s32 sub_idx, u32 *out_err, const u8 *ctx)
{
    if (atrac3p_valid_sub_idx(sub_idx, ctx) == 0) {
        *out_err = 0x205u;
        return 0x80004005u;
    }
    *out_err = *(const u32 *)(ctx + sub_idx * 0x10 + 8);
    return 0;
}

// @target 0x88339d74 0x0c atrac3p_clear_err
u32 atrac3p_clear_err(u8 *ctx)
{
    *(u32 *)(ctx + 0x78) = 0;
    return 0;
}

// @target 0x88339d80 0x5c atrac3p_clear_sub_err
u32 atrac3p_clear_sub_err(s32 sub_idx, u8 *ctx)
{
    if (atrac3p_valid_sub_idx(sub_idx, ctx) == 0) {
        *(u32 *)(ctx + sub_idx * 0x10 + 8) = 0x205u;
        return 0x80004005u;
    }
    *(u32 *)(ctx + sub_idx * 0x10 + 8) = 0;
    return 0;
}

// @target 0x88339f28 0x54 atrac3p_parse_pkt_hdr
u32 atrac3p_parse_pkt_hdr(const u8 *pkt, u8 *out_cfg, u32 *out_sub, u8 *ctx)
{
    if ((((u32)pkt[0] << 8) | pkt[1]) == 0x0fd0u) {
        out_cfg[0] = pkt[2];
        out_cfg[1] = pkt[3];
        *out_sub = *(const u32 *)(pkt + 4);
        return 0;
    }
    *(u32 *)(ctx + 0x78) = 0x211u;
    return 0x80004005u;
}

// @target 0x88339fe0 0x6c atrac3p_vme_dma_in
void atrac3p_vme_dma_in(u32 base, u32 vme_dst, s32 mode, s32 nch, s32 ch, s32 blk, s32 total)
{
    if (mode == 2) {
        vme_dma_2d_b(base + (u32)(ch * blk * 2), vme_dst, (u32)blk,
                     (u32)(total / blk), (u32)(nch * blk), 0x800, 1, 4);
        vme_wait_dma();
    }
}

// @target 0x8833a04c 0x8c atrac3p_vme_dma_out
void atrac3p_vme_dma_out(u32 base, u32 vme_dst, s32 mode, s32 ch, s32 blk, s32 total)
{
    if (mode == 2) {
        s32 h = 1;
        s32 w = total;
        if (blk <= total) {
            h = total / blk;
            w = blk;
        }
        vme_dma_2d_d(base + (u32)(ch * blk * 2), vme_dst, (u32)w,
                     (u32)h, (u32)(blk << 1), 0x800, 1, 4);
        vme_wait_dma();
    }
}

// @target 0x8833ad54 0x4c atrac3p_read_2bits
u32 atrac3p_read_2bits(void *bs, u32 *p_pos, u32 *out_pos)
{
    u32 val;
    atrac3p_read_bits_41914(2, bs, p_pos, &val);
    *out_pos = *p_pos;
    return val;
}
