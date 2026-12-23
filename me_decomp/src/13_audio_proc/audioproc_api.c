#include "me_types.h"

extern int  me_bus_clk_enable(void);
extern int  me_bus_clk_disable(void);
extern void audioproc_fn_76510(void *ctx);
extern void audioproc_fn_76674(void *ctx);

// @target 0x88375fb0 0x1c audioproc_clk_enable
void audioproc_clk_enable(void)
{
    me_bus_clk_enable();
}

// @target 0x88375fcc 0x1c audioproc_clk_disable
void audioproc_clk_disable(void)
{
    me_bus_clk_disable();
}

// @target 0x88375fe8 0x14 audioproc_valid_rate
int audioproc_valid_rate(s32 rate)
{
    return (u32)(rate - 1) < 48000u;
}

// @target 0x88375ffc 0x38 audioproc_valid_framesize
int audioproc_valid_framesize(s32 in_sz, s32 out_sz)
{
    if (in_sz != out_sz) {
        return 0;
    }
    if (in_sz < 1 || (in_sz & 3) != 0 || in_sz > 2048) {
        return 0;
    }
    return 1;
}

// @target 0x88376034 0x0c audioproc_valid_channels
int audioproc_valid_channels(s32 ch)
{
    return (u32)(ch - 1) < 2u;
}

// @target 0x88376040 0x3c audioproc_clamp_speed
int audioproc_clamp_speed(s32 *p_speed)
{
    s32 s = *p_speed;
    if (s < 0x400) {
        *p_speed = 0x400;
        return 1;
    }
    if (s > 0x1000) {
        *p_speed = 0x1000;
        return 1;
    }
    return 0;
}

// @target 0x8837607c 0x3c audioproc_valid_rate_framesize
int audioproc_valid_rate_framesize(s32 rate, s32 framesize)
{
    return (rate >= 30000 || framesize <= 1024) &&
           (rate > 48000  || framesize <= 2048);
}

// @target 0x883760b8 0x10 audioproc_get_workbuf_size
int audioproc_get_workbuf_size(u32 *out_sz)
{
    *out_sz = 0x48b0u;
    return 0;
}

// @target 0x88376440 0x14 audioproc_is_ready
int audioproc_is_ready(u8 *ctx)
{
    return (*(s32 *)(ctx + 0x3320) << 1) < *(s32 *)(ctx + 0x40d8);
}

// @target 0x88376454 0x18 audioproc_set_mode_454
int audioproc_set_mode_454(u8 *ctx, s32 val)
{
    if (val >= 0) {
        *(s32 *)(ctx + 0x40ec) = val;
    }
    return val < 0;
}

// @target 0x8837648c 0x08 audioproc_has_data
u32 audioproc_has_data(u8 *ctx)
{
    return *(u32 *)(ctx + 0x40f0);
}

// @target 0x88376494 0x08 audioproc_is_done
u32 audioproc_is_done(u8 *ctx)
{
    return *(u32 *)(ctx + 0x40f4);
}

// @target 0x8837649c 0x1c audioproc_set_flag_49c
int audioproc_set_flag_49c(u8 *ctx, u32 val)
{
    if (val <= 1u) {
        *(u32 *)(ctx + 0x40f0) = val;
    }
    return val > 1u;
}

// @target 0x883764b8 0x1c audioproc_set_flag_4b8
int audioproc_set_flag_4b8(u8 *ctx, u32 val)
{
    if (val <= 1u) {
        *(u32 *)(ctx + 0x40f4) = val;
    }
    return val > 1u;
}

// @target 0x883764d4 0x08 audioproc_set_input
void audioproc_set_input(u8 *ctx, void *in_buf)
{
    *(void **)(ctx + 0x3310) = in_buf;
}

// @target 0x883764e4 0x2c audioproc_reset_state
void audioproc_reset_state(void *ctx)
{
    audioproc_fn_76510(ctx);
    audioproc_fn_76674(ctx);
}
