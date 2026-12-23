#include "me_types.h"

extern u32 me_irq_mask; /* @ 0x003d35a8 */

typedef struct MeIrqNode {
    struct MeIrqNode *next;
    u32 handler_and_prio; /* (handler_addr & ~3) | (prio & 3) */
} MeIrqNode;

extern MeIrqNode *g_irq_free_list;       /* gp - 24632 */
extern MeIrqNode *g_irq_lists[32];       /* gp - 24764 */
extern u32        g_irq_dispatch_tbl[32];/* gp - 24892 */
extern MeIrqNode  g_irq_node_pool[32];   /* gp - 24628 */
extern u32        g_irq_default_handler; /* gp - 24636 */
extern u32        g_irq_vec_base;        /* 0x8838c7b8 */
extern u32        g_irq_ebase_addr;      /* 0x8838c780 */
extern u32        g_irq_default_stub8;   /* 0x8838c7e0 */
extern u32        g_irq_default_stub0a;  /* 0x8838c878 */
extern u32        g_irq_default_stub0b;  /* 0x8838c840 */

void me_irq_dispatch(void);

// @target 0x88321910 0xa4 me_irq_register
int me_irq_register(u32 irq, u32 prio, u32 *handler_slot)
{
    if (*handler_slot != 0) {
        return (int)0x80020034;
    }
    if (irq >= 32) {
        return (int)0x80020032;
    }
    MeIrqNode *node = g_irq_free_list;
    prio &= 3u;
    if (node != NULL) {
        g_irq_free_list = node->next;
    }
    MeIrqNode **pp = &g_irq_lists[irq];
    MeIrqNode *cur = *pp;
    node->handler_and_prio = ((u32)handler_slot & ~3u) | prio;
    while (cur != NULL) {
        if ((s32)(cur->handler_and_prio & 3u) >= (s32)prio) {
            break;
        }
        pp = &cur->next;
        cur = cur->next;
    }
    node->next = cur;
    *pp = node;
    me_irq_dispatch();
    return 0;
}

// @target 0x883219b4 0x7c me_irq_table_init
void me_irq_table_init(void)
{
    MeIrqNode *p = g_irq_node_pool;
    g_irq_free_list = p;
    int i;
    for (i = 30; i >= 0; i--) {
        p->next = p + 1;
        p++;
    }
    g_irq_node_pool[31].next = NULL;

    u32 vec = (u32)&g_irq_vec_base;
    __asm__ volatile("ctc0 %0, $9" :: "r"(vec));

    u32 *boot_hook = (u32 *)0x88300254u;
    *boot_hook = g_irq_default_handler;
    g_irq_default_handler = (u32)(boot_hook + 2);

    me_irq_register(8, 2, &g_irq_default_stub8);
    me_irq_dispatch();
}

// @target 0x88321a30 0xa8 me_irq_dispatch
void me_irq_dispatch(void)
{
    int i;
    for (i = 0; i < 32; i++) {
        MeIrqNode *cur = g_irq_lists[i];
        if (cur == NULL) {
            continue;
        }
        while (cur->next != NULL) {
            MeIrqNode *nxt = cur->next;
            u32 *cur_slot = (u32 *)(cur->handler_and_prio & ~3u);
            u32 nxt_entry = (nxt->handler_and_prio & ~3u) + 8u;
            *cur_slot = nxt_entry;
            cur = nxt;
        }
        *(u32 *)(cur->handler_and_prio & ~3u) = g_irq_default_handler;
    }

    for (i = 0; i < 32; i++) {
        MeIrqNode *head = g_irq_lists[i];
        if (head != NULL) {
            g_irq_dispatch_tbl[i] = (head->handler_and_prio & ~3u) + 8u;
        } else {
            g_irq_dispatch_tbl[i] = g_irq_default_handler;
        }
    }
}

// @target 0x88321b34 0x48 me_irq_controller_init
void me_irq_controller_init(void)
{
    u32 sr;
    __asm__ volatile("mfc0 %0, $12" : "=r"(sr));
    sr = (sr & ~0xff00u) | 0x0400u;
    __asm__ volatile("mtc0 %0, $12" :: "r"(sr));

    MMIO32(0xbc300008) = me_irq_mask;
    __asm__ volatile("ctc0 $0, $11");
    u32 vec = (u32)&g_irq_vec_base;
    __asm__ volatile("ctc0 %0, $9" :: "r"(vec));
    u32 ebase = (u32)&g_irq_ebase_addr;
    __asm__ volatile("mtc0 %0, $25" :: "r"(ebase));
}

// @target 0x88321b7c 0x40 me_irq_install_defaults
int me_irq_install_defaults(void)
{
    me_irq_register(0, 2, &g_irq_default_stub0a);
    me_irq_register(0, 3, &g_irq_default_stub0b);
    return 0;
}

// @target 0x88321ad8 0x0c me_intr_restore
void me_intr_restore(u32 state)
{
    __asm__ volatile("mtic %0, $0" :: "r"(state) : "memory");
}

// @target 0x88321ae4 0x10 me_intr_disable
u32 me_intr_disable(void)
{
    u32 old;
    __asm__ volatile(
        "mfic %0, $0\n\t"
        "mtic $0, $0"
        : "=r"(old) :: "memory");
    return old;
}

// @target 0x88321af4 0x40 me_irq_enable
int me_irq_enable(u32 irq)
{
    if (irq >= 32) {
        return (int)0x80020065;
    }
    u32 m = me_irq_mask | (1u << irq);
    MMIO32(0xbc300008) = m;
    me_irq_mask = m;
    return 0;
}

// @target 0x88321bbc 0x1c me_signal_sc_irq
int me_signal_sc_irq(void)
{
    __asm__ volatile("sync" ::: "memory");
    MMIO32(0xbc100044) = 1;
    __asm__ volatile("sync" ::: "memory");
    return 0;
}

// @target 0x88321bd8 0x2c me_hw_mutex_trylock
int me_hw_mutex_trylock(void)
{
    u32 id;
    __asm__ volatile("mfc0 %0, $22" : "=r"(id));
    id += 1;
    __asm__ volatile("sync" ::: "memory");
    MMIO32(0xbc100048) = id;
    u32 got = MMIO32(0xbc100048) & 3u;
    return (got == id) ? 0 : -1;
}

// @target 0x88321c04 0x1c me_hw_mutex_unlock
int me_hw_mutex_unlock(void)
{
    __asm__ volatile("sync" ::: "memory");
    MMIO32(0xbc100048) = 0;
    __asm__ volatile("sync" ::: "memory");
    return 0;
}

// @target 0x88321c20 0x4c me_atomic_read32
u32 me_atomic_read32(volatile u32 *ptr)
{
    u32 intr = me_intr_disable();
    while (me_hw_mutex_trylock() < 0) {
    }
    u32 val = *ptr;
    me_hw_mutex_unlock();
    me_intr_restore(intr);
    return val;
}

// @target 0x88321c6c 0x68 me_atomic_rmw32
u32 me_atomic_rmw32(volatile u32 *ptr, u32 and_mask, u32 or_mask)
{
    u32 intr = me_intr_disable();
    while (me_hw_mutex_trylock() < 0) {
    }
    u32 old = *ptr;
    *ptr = (old & and_mask) | or_mask;
    me_hw_mutex_unlock();
    me_intr_restore(intr);
    return old;
}
