#include "me_types.h"

extern void *me_memcpy(void *dst, const void *src, usize n);
extern void *me_memset(void *dst, u32 word_val, usize n);
extern void me_dcache_wb_all(void);                      /* @ 0x8838bc10 */
extern void me_dcache_wb_inv_range(void *addr, u32 sz);  /* @ 0x8838bc38 */
extern u32 me_intr_disable(void);
extern void me_intr_restore(u32 state);
extern int me_signal_sc_irq(void);
extern int me_cmd_avc_hw_reset(void);
extern int kl4e_decompress(void *dst, u32 dst_size, const u8 *src, u32 flags);
extern void me_irq_table_init(void);
extern int me_irq_install_defaults(void);
extern void *me_heap_init(void);
extern int me_irq_enable(u32 irq);
extern void me_irq_controller_init(void);
extern void vme_hw_init(void);
extern int me_cmd_set_clock(int num, int den);
extern int me_apply_clock_profile(u32 profile);

extern u32 g_me_cmd_table[400]; /* gp - 31500 = 0x003ce870 */
extern u32 g_me_icache_hook;    /* @ 0x003d0240 */

void me_main_loop(void);

// @target 0x88300000 0x2d0 me_boot
void me_boot(const u8 *payload)
{
    MMIO32(0xbc000010) = 0xfffffff3u;
    MMIO32(0xbc000014) = 0xffffffffu;
    MMIO32(0xbc000018) = 0xffffffffu;
    MMIO32(0xbc00001c) = 0xffffffffu;
    MMIO32(0xbc000020) = 0xffffffffu;
    MMIO32(0xbc000024) = 0xffffffffu;
    MMIO32(0xbc000028) = 0xffffffffu;
    MMIO32(0xbc00002c) = 0xffffffffu;

    if (((u32)payload + 0x78000000u) > 0x003fffffu) {
        /* Resume from suspend: restore ME RAM from saved buffer */
        u32 sz = MMIO32(0xbfc0071c);
        me_memcpy((void *)0, payload, sz);
        MMIO32(0xbfc00700) = 0xfffffffcu;
        me_memset((void *)payload, 0, sz);
        me_dcache_wb_all();
        MMIO32(0xbc100050) = MMIO32(0xbfc00704);
        MMIO32(0xbc200000) = MMIO32(0xbfc00708);
        me_cmd_avc_hw_reset();
    } else {
        /* Cold boot: clear 4 MiB EDRAM and KL4E-decompress .img.2 to 0x00340000 */
        me_memset((void *)0, 0, 0x00400000u);
        int rc = -1;
        u32 magic = ((u32)payload[0] << 24) | ((u32)payload[1] << 16) |
                    ((u32)payload[2] << 8)  |  (u32)payload[3];
        if (magic == 0x4b4c3445u) { /* "KL4E" */
            rc = kl4e_decompress((void *)0x00340000u, 0x000c0000u, payload + 4, 0);
        }
        me_memset((void *)0x8838e194u, 0, 0x71a6cu);
        if (rc < 0) {
            MMIO32(0xbfc00700) = 0xfffffffbu;
            MMIO32(0xbfc00710) = (u32)rc;
            for (;;) {}
        }
        me_irq_table_init();
        me_irq_install_defaults();
        me_heap_init();
        me_irq_enable(0x1f);
    }

    me_irq_controller_init();
    MMIO32(0xbc000030) = 0x300u;
    MMIO32(0xbc000034) = 0x3f00u;
    MMIO32(0xbc000038) = 0;
    MMIO32(0xbc000040) = 0;
    MMIO32(0xbc000044) = MMIO32(0xbc000044) & 0xffffffc0u;
    MMIO32(0xbc000000) = 0;
    MMIO32(0xbc000008) = 0xffffffffu;
    MMIO32(0xbc00000c) = 0xffffffffu;

    vme_hw_init();
    u32 clk_div = MMIO32(0xbfc0070c);
    me_cmd_set_clock((int)((clk_div & 0x01ffffffu) >> 16), (int)(clk_div & 0x1ffu));
    me_apply_clock_profile(MMIO32(0xbfc00714));
    me_intr_restore(1);
    me_dcache_wb_all();
    MMIO32(0xbc000004) = 0x55550000u;
    me_main_loop();
}

// @target 0x883002e4 0x90 me_fatal_exit
void me_fatal_exit(void *dump_dst, u32 dump_size)
{
    MMIO32(0xbfc0071c) = dump_size;
    MMIO32(0xbfc00704) = MMIO32(0xbc100050);
    MMIO32(0xbfc00708) = MMIO32(0xbc200000);
    MMIO32(0xbfc0070c) = MMIO32(0xbc200004);
    me_dcache_wb_all();
    me_memcpy(dump_dst, NULL, dump_size);
    me_dcache_wb_all();
    MMIO32(0xbfc00700) = (u32)-2;
    __asm__ volatile("sync" ::: "memory");
    me_intr_disable();
    for (;;) {
        __asm__ volatile(".word 0x70000000" ::: "memory");
    }
}

typedef int (*MeCmdHandler)(u32 a0, u32 a1, u32 a2, u32 a3,
                            u32 a4, u32 a5, u32 a6, u32 a7);

// @target 0x88300374 0x15c me_main_loop
void me_main_loop(void)
{
    u32 *cmd_tbl = (u32 *)(((u32)g_me_cmd_table & 0x1fffffffu) | 0xa0000000u);
    volatile u32 *ipc = (volatile u32 *)0xbfc00600u;

    for (;;) {
        u32 saved_ic;
        __asm__ volatile("mfic %0, $0" : "=r"(saved_ic));
        int result = (int)0x80000003;

        for (;;) {
            __asm__ volatile("mtic $0, $0" ::: "memory");
            u32 pending;
            __asm__ volatile("cfc0 %0, $11" : "=r"(pending));
            if (pending != 0) {
                break;
            }
            u32 saved_clk = MMIO32(0xbc200000);
            s32 bus_clk = (s32)MMIO32(0xbc200004);
            u32 idle_clk = ((bus_clk >> 17) != 0) ? 0x10002u : (u32)((bus_clk << 1) - 0x10000);
            MMIO32(0xbc200000) = idle_clk;
            __asm__ volatile("cache 0x1e, 0(%0)" :: "r"(&g_me_icache_hook) : "memory");
            u32 hook = g_me_icache_hook;
            __asm__ volatile("cache 0x0a, 0(%0)" :: "r"(hook) : "memory");
            __asm__ volatile("cache 0x0a, 0(%0)" :: "r"(hook + 64u) : "memory");
            u32 ebase;
            __asm__ volatile("mfc0 %0, $25" : "=r"(ebase));
            __asm__ volatile("cache 0x0a, 0(%0)" :: "r"(ebase) : "memory");
            __asm__ volatile(".word 0x70000000" ::: "memory");
            MMIO32(0xbc200000) = saved_clk;
            __asm__ volatile("mtic %0, $0" :: "r"(saved_ic) : "memory");
        }

        __asm__ volatile("ctc0 $0, $11" ::: "memory");
        __asm__ volatile("mtic %0, $0" :: "r"(saved_ic) : "memory");

        u32 cmd = ipc[0];
        u32 fn_addr = 0;
        if (cmd < 400u) {
            fn_addr = cmd_tbl[cmd];
            if (fn_addr != 0) {
                MeCmdHandler fn = (MeCmdHandler)fn_addr;
                result = fn(ipc[2], ipc[3], ipc[4], ipc[5],
                            ipc[6], ipc[7], ipc[8], ipc[9]);
                if ((fn_addr & 2u) == 0) {
                    me_dcache_wb_inv_range((void *)0x08400000u, 0x03c00000u);
                }
            }
        }
        ipc[10] = (u32)result;
        me_signal_sc_irq();
        (void)cmd_tbl[0];
        __asm__ volatile("cache 0x0a, 0(%0)" :: "r"(fn_addr) : "memory");
    }
}
