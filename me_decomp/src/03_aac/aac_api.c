#include "me_types.h"

extern void aac_fn_07dd4(void *bs);
extern void aac_fn_0c658(void *ctx, void *bs);
extern const u8 g_aac_sfb_tbl[]; /* @ 0x0034855c */

// @target 0x88306f1c 0x0c me_cmd_aac_get_ctx_size_const
u32 me_cmd_aac_get_ctx_size_const(void)
{
    return 0x00200680u;
}

// @target 0x88306f28 0x0c me_cmd_aac_get_info_size
u32 me_cmd_aac_get_info_size(void)
{
    return 0x00018988u;
}

// @target 0x88306f34 0x10 me_cmd_aac_get_last_err
u32 me_cmd_aac_get_last_err(u32 *out_err, const u8 *ctx)
{
    *out_err = *(const u32 *)(ctx + 0x2084);
    return 0;
}

// @target 0x88306f44 0x24 me_cmd_aac_set_mode
s32 me_cmd_aac_set_mode(u32 mode, u8 *ctx)
{
    if (mode < 2u) {
        *(u32 *)(ctx + 0x14630) = mode;
        return 0;
    }
    return -1;
}

// @target 0x88306f68 0x10 me_cmd_aac_get_mode
u32 me_cmd_aac_get_mode(const u8 *ctx)
{
    return *(const u32 *)(ctx + 0x14630);
}

// @target 0x88306fd4 0x2c me_cmd_aac_get_drc_info
u32 me_cmd_aac_get_drc_info(u32 *p0, u32 *p1, u32 *p2, u32 *p3, const u8 *ctx)
{
    *p0 = *(const u32 *)(ctx + 0x14620);
    *p1 = *(const u32 *)(ctx + 0x14624);
    *p2 = *(const u32 *)(ctx + 0x14628);
    *p3 = 0;
    return 0;
}

// @target 0x883070b4 0x58 aac_finish_frame_err
void aac_finish_frame_err(u8 *ctx, u32 *out_consumed, u32 *out_samples, s32 err)
{
    u32 *bs = *(u32 **)(ctx + 0x5508);
    if (err != 0) {
        *(s32 *)(ctx + 0x2084) = err + 0x100;
    }
    aac_fn_07dd4(bs);
    *out_consumed = bs[1];
    *out_samples = 0;
}

// @target 0x883089c0 0x24 aac_get_sfb_count
u8 aac_get_sfb_count(s32 flag, const u8 *ctx)
{
    s32 idx = *(const s32 *)(ctx + 0xa0);
    return g_aac_sfb_tbl[idx * 4 + (flag == 0 ? 1 : 0)];
}

// @target 0x883089e4 0x20 aac_get_window_mode
u32 aac_get_window_mode(s32 flag, const u8 *ctx)
{
    if (flag == 0) {
        return 7;
    }
    return (*(const s32 *)(ctx + 0x9c) == 1) ? 12u : 0u;
}
