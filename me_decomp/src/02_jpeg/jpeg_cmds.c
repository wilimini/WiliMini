#include "me_types.h"

// @target 0x883022b0 0x08 me_cmd_jpeg_get_ver_b
u32 me_cmd_jpeg_get_ver_b(void)
{
    return 0;
}

// @target 0x88302594 0x08 me_cmd_jpeg_get_ver_a
u32 me_cmd_jpeg_get_ver_a(void)
{
    return 0x3400u;
}

// @target 0x88302fbc 0x10 me_cmd_jpeg_finish
u8 me_cmd_jpeg_finish(u32 ctx)
{
    return *(const u8 *)(((ctx + 0x7fu) & ~0x7fu) + 0x1c45u);
}

// @target 0x88302fcc 0x34 me_cmd_jpeg_reset
s32 me_cmd_jpeg_reset(u32 ctx)
{
    u8 flags = *(const u8 *)(ctx + 0x1c45u);
    u32 a = (u32)*(const u16 *)(ctx + 0x1c38u) << (((flags & 0xfu) >> 2) + 18u);
    u32 b = ((u32)*(const u16 *)(ctx + 0x1c3au) - (u32)*(const u16 *)(ctx + 0x1c36u)) << ((flags & 3u) + 2u);
    return (s32)(a + b);
}
