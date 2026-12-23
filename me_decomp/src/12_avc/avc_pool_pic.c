#include "me_avc_hw.h"

typedef struct AvcSlot {
    s32 refcount;
    u32 addr_units;
    u32 flags;
} AvcSlot;

typedef struct AvcPool {
    u32 id;
    u32 base_units;
    u32 step_units;
    s32 num_slots;
    u32 flags;
    AvcSlot **slots;
    u8  active;
    u8  pad19[3];
} AvcPool;

typedef struct AvcPoolManager {
    AvcPool **pools;
} AvcPoolManager;

extern AvcPoolManager g_avc_pool_mgr;
extern u32 g_avc_mbinfo_stride0; /* @ 0x003d2f4c */

extern AvcSlot *avc_pool_alloc_free_slot(AvcPool *pool);
extern AvcSlot *avc_pool_alloc_slot_by_idx(AvcPool *pool, u8 idx);
extern void avc_pool_remap_slots(AvcPool *pool, u32 a, u32 b, u32 c);
extern int  avc_pool_is_all_free(AvcPool *pool);
extern void avc_pool_count_free(AvcPool *pool, u32 *out);
extern void me_cpp_delete(void *ptr);

AvcSlot *avc_pool_mgr_alloc_any(AvcPoolManager *mgr, u32 pool_id);
AvcSlot *avc_pool_mgr_alloc_idx(AvcPoolManager *mgr, u32 pool_id, u8 idx);

// @target 0x8836e460 0x44 avc_refptr_assign
void avc_refptr_assign(AvcSlot **dst, AvcSlot **src)
{
    if (dst != src) {
        if (*dst != NULL) {
            (*dst)->refcount--;
        }
        *dst = *src;
        if (*dst != NULL) {
            (*dst)->refcount++;
        }
    }
}

// @target 0x8836e4a4 0x54 avc_buf_acquire
int avc_buf_acquire(AvcSlot **out, u32 pool_id)
{
    if (*out != NULL) {
        (*out)->refcount--;
    }
    *out = NULL;
    AvcSlot *s = avc_pool_mgr_alloc_any(&g_avc_pool_mgr, pool_id);
    if (s == NULL) {
        return 0;
    }
    s->refcount++;
    *out = s;
    return 1;
}

// @target 0x8836e4f8 0x58 avc_buf_acquire_indexed
int avc_buf_acquire_indexed(AvcSlot **out, u32 pool_id, u8 idx)
{
    if (*out != NULL) {
        (*out)->refcount--;
    }
    *out = NULL;
    AvcSlot *s = avc_pool_mgr_alloc_idx(&g_avc_pool_mgr, pool_id, idx);
    if (s == NULL) {
        return 0;
    }
    s->refcount++;
    *out = s;
    return 1;
}

// @target 0x8836e854 0x28 avc_pool_mgr_alloc_any
AvcSlot *avc_pool_mgr_alloc_any(AvcPoolManager *mgr, u32 pool_id)
{
    return avc_pool_alloc_free_slot(mgr->pools[pool_id]);
}

// @target 0x8836e87c 0x2c avc_pool_mgr_alloc_idx
AvcSlot *avc_pool_mgr_alloc_idx(AvcPoolManager *mgr, u32 pool_id, u8 idx)
{
    return avc_pool_alloc_slot_by_idx(mgr->pools[pool_id], idx);
}

// @target 0x8836e8a8 0x34 avc_pool_mgr_split_pool
void avc_pool_mgr_split_pool(AvcPoolManager *mgr, u32 pool_id, u32 a, u32 b, u32 c)
{
    avc_pool_remap_slots(mgr->pools[pool_id], a, b, c);
}

// @target 0x8836e8dc 0x70 avc_pool_mgr_all_free
int avc_pool_mgr_all_free(AvcPoolManager *mgr)
{
    int i;
    for (i = 0; i < 6; i++) {
        AvcPool *p = mgr->pools[i];
        if (p != NULL && avc_pool_is_all_free(p) == 0) {
            return 0;
        }
    }
    return 1;
}

// @target 0x8836ec1c 0x30 avc_pool_adjust_split
void avc_pool_adjust_split(u32 pool_id, u32 a, u32 b, u32 c)
{
    avc_pool_remap_slots(g_avc_pool_mgr.pools[pool_id], a, b, c);
}

// @target 0x8836ec4c 0x7c avc_pool_manager_check_free
int avc_pool_manager_check_free(void)
{
    if (g_avc_pool_mgr.pools == NULL) {
        return 1;
    }
    int i;
    for (i = 0; i < 6; i++) {
        AvcPool *p = g_avc_pool_mgr.pools[i];
        if (p != NULL && avc_pool_is_all_free(p) == 0) {
            return 0;
        }
    }
    return 1;
}

// @target 0x8836ecc8 0x58 avc_pool_query_stats
void avc_pool_query_stats(u32 pool_id, u32 *out)
{
    if (g_avc_pool_mgr.pools == NULL || pool_id > 5u || g_avc_pool_mgr.pools[pool_id] == NULL) {
        *out = ~0u;
        return;
    }
    avc_pool_count_free(g_avc_pool_mgr.pools[pool_id], out);
}

// @target 0x8836ed20 0x20 avc_pool_get_base
u32 avc_pool_get_base(u32 pool_id)
{
    return g_avc_pool_mgr.pools[pool_id]->base_units;
}

// @target 0x8836ed40 0x20 avc_pool_get_step
u32 avc_pool_get_step(u32 pool_id)
{
    return g_avc_pool_mgr.pools[pool_id]->step_units;
}

// @target 0x8836eef8 0x8c avc_pool_dtor_d1
void avc_pool_dtor_d1(AvcPool *pool)
{
    s32 i;
    for (i = 0; i < pool->num_slots; i++) {
        if (pool->slots[i] != NULL) {
            me_cpp_delete(pool->slots[i]);
        }
    }
    if (pool->slots != NULL) {
        me_cpp_delete(pool->slots);
    }
}

// @target 0x8836ef84 0x8c avc_pool_dtor_d2
void avc_pool_dtor_d2(AvcPool *pool)
{
    s32 i;
    for (i = 0; i < pool->num_slots; i++) {
        if (pool->slots[i] != NULL) {
            me_cpp_delete(pool->slots[i]);
        }
    }
    if (pool->slots != NULL) {
        me_cpp_delete(pool->slots);
    }
}

// @target 0x8836f2ec 0x48 avc_pic_alloc_frame_slots
int avc_pic_alloc_frame_slots(AvcSlot **slots)
{
    if (avc_buf_acquire(&slots[0], 2) == 0) {
        return 0;
    }
    return avc_buf_acquire(&slots[1], 3) != 0;
}

// @target 0x8836f334 0x38 avc_pic_get_poc
s32 avc_pic_get_poc(const u8 *pic)
{
    if (pic[0] == 1) {
        return *(const s32 *)(pic + 0x14);
    }
    if (pic[0] == 2) {
        return *(const s32 *)(pic + 0x28);
    }
    s32 top = *(const s32 *)(pic + 0x14);
    s32 bot = *(const s32 *)(pic + 0x28);
    return (bot < top) ? bot : top;
}

// @target 0x8836f4c4 0x70 avc_pic_release_top_slots
void avc_pic_release_top_slots(u8 *pic)
{
    AvcSlot **py = (AvcSlot **)(pic + 0x0c);
    AvcSlot **pc = (AvcSlot **)(pic + 0x10);
    if (*py != NULL) (*py)->refcount--;
    *py = NULL;
    if (*pc != NULL) (*pc)->refcount--;
    *pc = NULL;
    pic[0] &= ~1u;
}

// @target 0x8836f534 0x70 avc_pic_release_bot_slots
void avc_pic_release_bot_slots(u8 *pic)
{
    AvcSlot **py = (AvcSlot **)(pic + 0x20);
    AvcSlot **pc = (AvcSlot **)(pic + 0x24);
    if (*py != NULL) (*py)->refcount--;
    *py = NULL;
    if (*pc != NULL) (*pc)->refcount--;
    *pc = NULL;
    pic[0] &= ~2u;
}

// @target 0x8836f5a4 0x68 avc_pic_is_referenced
int avc_pic_is_referenced(const u8 *pic)
{
    u8 f = pic[0];
    if (f == 1) return pic[0x1c] != 0;
    if (f == 2) return pic[0x30] != 0;
    if (f == 3) return (pic[0x1c] != 0 || pic[0x30] != 0);
    return 0;
}

// @target 0x8836f724 0x3c avc_pic_fill_even_field_bufs
void avc_pic_fill_even_field_bufs(const u8 *pic, AvcPicBufs *out_pic)
{
    const AvcSlot *sy = *(const AvcSlot *const *)(pic + 0x0c);
    const AvcSlot *sc = *(const AvcSlot *const *)(pic + 0x10);
    out_pic->y_even = (sy != NULL) ? sy->addr_units : 0u;
    out_pic->c_even = (sc != NULL) ? sc->addr_units : 0u;
}

// @target 0x8836f760 0x3c avc_pic_fill_odd_field_bufs
void avc_pic_fill_odd_field_bufs(const u8 *pic, AvcPicBufs *out_pic)
{
    const AvcSlot *sy = *(const AvcSlot *const *)(pic + 0x20);
    const AvcSlot *sc = *(const AvcSlot *const *)(pic + 0x24);
    out_pic->y_odd = (sy != NULL) ? sy->addr_units : 0u;
    out_pic->c_odd = (sc != NULL) ? sc->addr_units : 0u;
}

// @target 0x8836f848 0x64 avc_pic_alloc_top_fixed
int avc_pic_alloc_top_fixed(u8 *pic)
{
    pic[0] |= 1u;
    if (avc_buf_acquire_indexed((AvcSlot **)(pic + 0x0c), 2, 0) == 0) {
        return 0;
    }
    return avc_buf_acquire_indexed((AvcSlot **)(pic + 0x10), 3, 0) != 0;
}

// @target 0x8836f8ac 0x64 avc_pic_alloc_bot_fixed
int avc_pic_alloc_bot_fixed(u8 *pic)
{
    pic[0] |= 2u;
    if (avc_buf_acquire_indexed((AvcSlot **)(pic + 0x20), 2, 1) == 0) {
        return 0;
    }
    return avc_buf_acquire_indexed((AvcSlot **)(pic + 0x24), 3, 1) != 0;
}

// @target 0x8836f910 0x2c avc_pic_alloc_mbinfo
int avc_pic_alloc_mbinfo(u8 *pic)
{
    pic[0] = 4;
    return avc_buf_acquire((AvcSlot **)(pic + 0x0c), 1) != 0;
}

// @target 0x8836f93c 0x20 avc_pic_get_mbinfo_addr
u32 avc_pic_get_mbinfo_addr(const u8 *pic)
{
    const AvcSlot *s = *(const AvcSlot *const *)(pic + 0x34);
    u32 base = (s != NULL) ? s->addr_units : 0u;
    return base + g_avc_mbinfo_stride0;
}
