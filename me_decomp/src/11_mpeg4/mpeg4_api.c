#include "me_types.h"

extern void mpeg4_helper_4fca0(void *ctx);
extern void mpeg4_helper_57234(void *ctx);
extern void mpeg4_fn_50320(void *ctx);
extern s32  mpeg4_fn_54dd0(void *ctx, void *out);
extern void mpeg4_fn_50240(void *ctx);
extern void me_dcache_writeback_range(void *addr, u32 size);

// @target 0x8834f0c8 0x0c me_cmd_mpeg4_get_version
u32 me_cmd_mpeg4_get_version(void)
{
    return 0x00030003u;
}

// @target 0x8834f1e0 0x3c me_cmd_mpeg4_reset
u32 me_cmd_mpeg4_reset(void *ctx)
{
    if (ctx == NULL) {
        return 0x00100000u;
    }
    mpeg4_helper_4fca0(ctx);
    mpeg4_helper_57234(ctx);
    return 0;
}

// @target 0x8834f2e8 0x2c me_cmd_mpeg4_close
u32 me_cmd_mpeg4_close(void *ctx)
{
    if (ctx == NULL) {
        return 0x00100000u;
    }
    mpeg4_fn_50320(ctx);
    return 0;
}

// @target 0x8834f314 0x70 me_cmd_mpeg4_flush
s32 me_cmd_mpeg4_flush(void *ctx, void *out_buf)
{
    if (ctx == NULL) {
        return 0x00100000;
    }
    s32 r = mpeg4_fn_54dd0(ctx, out_buf);
    if (r != 0) {
        mpeg4_fn_50240(ctx);
    }
    me_dcache_writeback_range(out_buf, 0x100);
    return r;
}
