#include "me_types.h"

extern void *me_memcpy(void *dst, const void *src, usize n);
extern void *me_memset(void *dst, u32 word_val, usize n);
extern int me_bus_clk_enable(void);
extern int me_bus_clk_disable(void);
extern int me_vme_bus_enable(void);
extern int me_vme_bus_disable(void);
extern int me_set_bus_freq(int num, int den);
extern void vme_set_clock_cfg(u32 cfg);

extern u32 g_vme_profile_cur[7];
extern const u32 g_vme_profile_default[7];
extern u8 g_me_status_buf[];

static inline void *to_uncached(void *p)
{
    return (void *)(((u32)p & 0x1fffffffu) | 0xa0000000u);
}

// @target 0x883004d0 0x88 me_cmd_set_vme_profile
int me_cmd_set_vme_profile(u32 mode)
{
    void *dst = to_uncached(g_vme_profile_cur);
    u32 reg34 = 3;

    if (mode != 0) {
        me_memcpy(dst, g_vme_profile_default, 28);
        if ((mode & 2u) != 0) {
            reg34 = 0;
        }
    } else {
        me_memset(dst, 0, 28);
    }

    me_bus_clk_enable();
    MMIO32(0x440ff034) = reg34;
    me_bus_clk_disable();
    return 0;
}

// @target 0x88300558 0x18 me_cmd_get_status_buf
void *me_cmd_get_status_buf(void)
{
    return to_uncached(g_me_status_buf);
}

// @target 0x88300570 0xa8 me_cmd_set_clock
int me_cmd_set_clock(int num, int den)
{
    int ret = me_set_bus_freq(num, den);
    if (ret < 0) {
        return ret;
    }

    MMIO32(0xbfc0070c) = MMIO32(0xbc200004);
    me_bus_clk_enable();
    me_vme_bus_enable();

    int base_mhz = (int)MMIO32(0xbfc00710);
    if (den * 166 < base_mhz * num) {
        vme_set_clock_cfg(0x1031bu);
    } else {
        vme_set_clock_cfg(0x0031bu);
    }

    me_vme_bus_disable();
    me_bus_clk_disable();
    return ret;
}
