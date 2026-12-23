#include "me_types.h"

extern u32 me_intr_disable(void);
extern void me_intr_restore(u32 state);
extern void me_dcache_wb_all(void); /* @ 0x8838bc10 */
extern void *me_memset(void *dst, u32 word_val, usize n);

typedef struct MeHeapNode {
    struct MeHeapNode *next;
    struct MeHeapNode *prev;
    u32 state; /* 0 = free, 0x00180001 = used */
    u32 size;  /* total block size including 16-byte header */
} MeHeapNode;

extern MeHeapNode *g_me_heap_tail; /* gp - 27872 */

#define ME_HEAP_BASE  ((MeHeapNode *)0x00180000u)
#define ME_HEAP_MAGIC 0x00180001u

void *me_heap_alloc(u32 size);
int me_heap_free(void *ptr);

// @target 0x883215a4 0x1c me_cpp_new
void *me_cpp_new(u32 size)
{
    return me_heap_alloc(size);
}

// @target 0x883215c0 0x1c me_cpp_new_array
void *me_cpp_new_array(u32 size)
{
    return me_heap_alloc(size);
}

// @target 0x883215dc 0x1c me_cpp_delete
void me_cpp_delete(void *ptr)
{
    me_heap_free(ptr);
}

// @target 0x883215f8 0x1c me_cpp_delete_array
void me_cpp_delete_array(void *ptr)
{
    me_heap_free(ptr);
}

// @target 0x88321614 0xe4 me_heap_alloc
void *me_heap_alloc(u32 size)
{
    u32 need = ((size + 3u) & ~3u) + 16u;
    u32 intr = me_intr_disable();
    MeHeapNode *cur = ME_HEAP_BASE;

    while (cur != NULL) {
        if (cur->state == 0 && cur->size >= need) {
            break;
        }
        cur = cur->next;
    }

    if (cur == NULL) {
        me_intr_restore(intr);
        return NULL;
    }

    u32 rem = cur->size - need;
    cur->state = ME_HEAP_MAGIC;
    if (rem >= 17u) {
        MeHeapNode *orig_next = cur->next;
        MeHeapNode *split = (MeHeapNode *)((u8 *)cur + need);
        cur->size = need;
        split->prev = cur;
        split->next = orig_next;
        if (orig_next != NULL) {
            orig_next->prev = split;
        }
        split->size = rem;
        cur->next = split;
        split->state = 0;
    }

    if (g_me_heap_tail < cur) {
        g_me_heap_tail = cur;
    }
    me_intr_restore(intr);
    me_dcache_wb_all();
    return (void *)((u8 *)cur + 16);
}

// @target 0x883216f8 0x10c me_heap_free
int me_heap_free(void *ptr)
{
    if (ptr == NULL) {
        return 0;
    }
    MeHeapNode *target = (MeHeapNode *)((u8 *)ptr - 16);
    u32 intr = me_intr_disable();
    MeHeapNode *cur = g_me_heap_tail;

    while (cur != NULL) {
        if (cur == target && cur->state == ME_HEAP_MAGIC) {
            break;
        }
        cur = cur->prev;
    }

    if (cur == NULL) {
        me_intr_restore(intr);
        return (int)0x80000103;
    }

    MeHeapNode *prev = cur->prev;
    if (prev != NULL && prev->state == 0) {
        MeHeapNode *pnext = prev->next;
        prev->size += pnext->size;
        prev->next = pnext->next;
        cur = prev;
    }

    MeHeapNode *next = cur->next;
    if (next != NULL && next->state == 0) {
        cur->size += next->size;
        next = next->next;
        cur->next = next;
    }

    if (next != NULL) {
        next->prev = cur;
    } else {
        g_me_heap_tail = cur->prev;
    }
    cur->state = 0;
    me_intr_restore(intr);
    return 0;
}

// @target 0x88321804 0x80 me_heap_check
int me_heap_check(void)
{
    u32 intr = me_intr_disable();
    MeHeapNode *cur = ME_HEAP_BASE;

    for (;;) {
        if (cur->state != ME_HEAP_MAGIC && cur->state != 0) {
            *(volatile u32 *)1 = 1;
        }
        MeHeapNode *next = cur->next;
        if (next == NULL) {
            break;
        }
        if (next->prev != cur) {
            *(volatile u32 *)3 = 1;
        }
        if ((u32)((u8 *)next - (u8 *)cur) != cur->size) {
            *(volatile u32 *)5 = 1;
        }
        cur = next;
    }

    me_intr_restore(intr);
    return 0;
}

// @target 0x88321884 0x24 me_heap_init
MeHeapNode *me_heap_init(void)
{
    MeHeapNode *head = g_me_heap_tail;
    head->size = 0x80000u;
    head->prev = NULL;
    head->next = NULL;
    head->state = 0;
    return head;
}

// @target 0x883218a8 0x68 me_heap_calloc
void *me_heap_calloc(u32 count, u32 size)
{
    u64 prod = (u64)count * (u64)size;
    u32 total = ((u32)prod + 3u) & ~3u;
    if ((u32)(prod >> 32) != 0) {
        return NULL;
    }
    void *p = me_heap_alloc(total);
    if (p != NULL) {
        me_memset(p, 0, total);
    }
    return p;
}
