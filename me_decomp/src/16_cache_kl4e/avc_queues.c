#include "me_types.h"

extern void me_cpp_delete(void *ptr);
extern void avc_fn_70ae4(void *p);
extern void avc_refptr_assign(void *dst, const void *src);

extern void *g_vtbl_stream_base;   /* 0x003ce280 */
extern void *g_vtbl_stream_a;      /* 0x003ce268 */
extern void *g_vtbl_stream_b;      /* 0x003ce250 */
extern void *g_vtbl_stream_c;      /* 0x003ce238 */
extern void *g_vtbl_stream_d;      /* 0x003ce220 */
extern void *g_vtbl_stream_q;      /* 0x003ce308 */
extern void *g_vtbl_ring_queue;    /* 0x003ce370 */

typedef struct AvcDpbPic {
    u8   field_flags;   /* +0x00 */
    u8   flag01;        /* +0x01 */
    u8   pad02[2];
    u32  val04;         /* +0x04 */
    u32  val08;         /* +0x08 */
    s32 *y_even_slot;   /* +0x0c */
    s32 *c_even_slot;   /* +0x10 */
    s32  top_poc;       /* +0x14 */
    u32  val18;         /* +0x18 */
    u32  val1c;         /* +0x1c */
    s32 *y_odd_slot;    /* +0x20 */
    s32 *c_odd_slot;    /* +0x24 */
    s32  bot_poc;       /* +0x28 */
    u32  val2c;         /* +0x2c */
    u8   ref_flags;     /* +0x30 */
    u8   pad31[3];
    s32 *mbinfo_slot;   /* +0x34 */
    s32 *sei_top;       /* +0x38 */
    s32 *sei_bot;       /* +0x3c */
    s32  min_poc;       /* +0x40 */
    u8   has_poc;       /* +0x44 */
    u8   output_flags;  /* +0x45 */
    u8   pad46[2];
} AvcDpbPic; /* 0x48 = 72 bytes = 18 words */

typedef struct AvcDpbRingQueue {
    s32 capacity;
    AvcDpbPic items[16];
    s32 head;   /* word 0x121 */
    s32 tail;   /* word 0x122 */
    s32 count;  /* word 0x123 */
} AvcDpbRingQueue;

typedef struct AvcOutRingQueue {
    s32 capacity;
    u32 items[32][10];
    s32 head;   /* word 0x141 */
    s32 tail;   /* word 0x142 */
    s32 count;  /* word 0x143 */
} AvcOutRingQueue;

typedef struct AvcPoolNode {
    u8 used;
    u8 pad[3];
    u32 data[19];
    AvcDpbPic *pic; /* +0x50 */
    struct AvcPoolNode *next; /* +0x54 */
} AvcPoolNode; /* 0x58 = 88 bytes = 22 words */

typedef struct AvcPicPool {
    AvcPoolNode *active_head;  /* +0x000 */
    AvcPoolNode nodes[33];     /* +0x004..+0xb5b */
    AvcPoolNode *alloc_cursor; /* +0xb5c (word 0x2d7) */
    u32 field_b60;             /* word 0x2d8 */
    u32 field_b64;             /* word 0x2d9 */
    AvcDpbPic pics[33];        /* word 0x2da.. */
} AvcPicPool;

void avc_dpb_pic_dtor(AvcDpbPic *pic);
int  avc_ring_queue_pop(AvcDpbRingQueue *q);
void avc_dpb_pic_copy_ctor(AvcDpbPic *dst, const AvcDpbPic *src);
AvcPoolNode *avc_pic_pool_alloc(AvcPicPool *pool);

static inline void release_slot(s32 *p)
{
    if (p != NULL) {
        (*p)--;
    }
}

static inline void addref_slot(s32 *p)
{
    if (p != NULL) {
        (*p)++;
    }
}

static inline void destroy_stream_base(u32 *self)
{
    self[0] = (u32)&g_vtbl_stream_base;
    if (self != (u32 *)0xffffffe0u) {
        u32 *p = self + 10;
        while (p != self + 8) {
            p--;
            avc_fn_70ae4(p);
        }
    }
    if (self != (u32 *)0xffffffe8u) {
        u32 *p = self + 8;
        while (p != self + 6) {
            p--;
            avc_fn_70ae4(p);
        }
    }
}

static inline void drain_four_queues(u32 *self)
{
    self[0] = (u32)&g_vtbl_stream_q;
    while (avc_ring_queue_pop((AvcDpbRingQueue *)(self + 0x37b)) != 0) {}
    while (avc_ring_queue_pop((AvcDpbRingQueue *)(self + 599)) != 0) {}
    while (avc_ring_queue_pop((AvcDpbRingQueue *)(self + 0x133)) != 0) {}
    while (avc_ring_queue_pop((AvcDpbRingQueue *)(self + 0x0f)) != 0) {}
}

static inline void call_vdtor(u32 obj)
{
    void (**vtbl)(u32) = *(void (***)(u32))obj;
    vtbl[0](obj);
}

// @target 0x8838c980 0x44 avc_outlist_pop
void avc_outlist_pop(AvcOutRingQueue *q)
{
    s32 n = q->count;
    if (n > 0) {
        n--;
        q->count = n;
        if (n < 1) {
            q->count = 0;
            return;
        }
        s32 h = q->head + 1;
        q->head = h;
        if (h >= q->capacity) {
            q->head = 0;
        }
    }
}

// @target 0x8838c9c4 0xf4 avc_pic_array_dtor
void avc_pic_array_dtor(AvcPoolNode **head_ptr)
{
    AvcPoolNode *cur = *head_ptr;
    while (cur != NULL) {
        cur->used = 0;
        avc_dpb_pic_dtor(cur->pic);
        cur = cur->next;
    }
    *head_ptr = NULL;
}

// @target 0x8838cab8 0x20 avc_refptr_release
void avc_refptr_release(s32 **slot_ptr)
{
    s32 *p = *slot_ptr;
    if (p != NULL) {
        (*p)--;
    }
}

// @target 0x8838cad8 0xb0 avc_dpb_pic_dtor
void avc_dpb_pic_dtor(AvcDpbPic *pic)
{
    release_slot(pic->sei_bot);
    release_slot(pic->sei_top);
    release_slot(pic->mbinfo_slot);
    release_slot(pic->c_odd_slot);
    release_slot(pic->y_odd_slot);
    release_slot(pic->c_even_slot);
    release_slot(pic->y_even_slot);
}

// @target 0x8838cb88 0xc0 avc_stream_a_dtor_d1
void avc_stream_a_dtor_d1(u32 *self)
{
    self[0] = (u32)&g_vtbl_stream_a;
    call_vdtor(self[2]);
    call_vdtor(self[4]);
    destroy_stream_base(self);
}

// @target 0x8838cc48 0xe8 avc_stream_b_dtor_d1
void avc_stream_b_dtor_d1(u32 *self)
{
    self[0] = (u32)&g_vtbl_stream_b;
    call_vdtor(self[2]);
    call_vdtor(self[3]);
    call_vdtor(self[4]);
    call_vdtor(self[5]);
    destroy_stream_base(self);
}

// @target 0x8838cd30 0x118 avc_stream_c_dtor_d1
void avc_stream_c_dtor_d1(u32 *self)
{
    self[0] = (u32)&g_vtbl_stream_c;
    call_vdtor(self[2]);
    call_vdtor(self[4]);
    drain_four_queues(self);
    destroy_stream_base(self);
}

// @target 0x8838ce48 0x140 avc_stream_d_dtor_d1
void avc_stream_d_dtor_d1(u32 *self)
{
    self[0] = (u32)&g_vtbl_stream_d;
    call_vdtor(self[2]);
    call_vdtor(self[3]);
    call_vdtor(self[4]);
    call_vdtor(self[5]);
    drain_four_queues(self);
    destroy_stream_base(self);
}

// @target 0x8838cf88 0x8c avc_ring_queue_pop
int avc_ring_queue_pop(AvcDpbRingQueue *q)
{
    s32 n = q->count;
    if (n > 0) {
        avc_dpb_pic_dtor(&q->items[q->head]);
        s32 next_n = q->count - 1;
        q->count = next_n;
        if (next_n < 1) {
            q->count = 0;
        } else {
            s32 h = q->head + 1;
            q->head = h;
            if (h >= q->capacity) {
                q->head = 0;
            }
        }
    }
    return n > 0;
}

// @target 0x8838d0a0 0x94 avc_stream_base_dtor_d0
void avc_stream_base_dtor_d0(u32 *self)
{
    destroy_stream_base(self);
    me_cpp_delete(self);
}

// @target 0x8838d134 0xc8 avc_stream_a_dtor_d0
void avc_stream_a_dtor_d0(u32 *self)
{
    self[0] = (u32)&g_vtbl_stream_a;
    call_vdtor(self[2]);
    call_vdtor(self[4]);
    destroy_stream_base(self);
    me_cpp_delete(self);
}

// @target 0x8838d1fc 0xf0 avc_stream_b_dtor_d0
void avc_stream_b_dtor_d0(u32 *self)
{
    self[0] = (u32)&g_vtbl_stream_b;
    call_vdtor(self[2]);
    call_vdtor(self[3]);
    call_vdtor(self[4]);
    call_vdtor(self[5]);
    destroy_stream_base(self);
    me_cpp_delete(self);
}

// @target 0x8838d2ec 0x120 avc_stream_c_dtor_d0
void avc_stream_c_dtor_d0(u32 *self)
{
    self[0] = (u32)&g_vtbl_stream_c;
    call_vdtor(self[2]);
    call_vdtor(self[4]);
    drain_four_queues(self);
    destroy_stream_base(self);
    me_cpp_delete(self);
}

// @target 0x8838d40c 0x148 avc_stream_d_dtor_d0
void avc_stream_d_dtor_d0(u32 *self)
{
    self[0] = (u32)&g_vtbl_stream_d;
    call_vdtor(self[2]);
    call_vdtor(self[3]);
    call_vdtor(self[4]);
    call_vdtor(self[5]);
    drain_four_queues(self);
    destroy_stream_base(self);
    me_cpp_delete(self);
}

// @target 0x8838d62c 0x160 avc_pic_pool_ctor
void avc_pic_pool_ctor(AvcPicPool *pool)
{
    pool->active_head = NULL;
    int i;
    for (i = 0; i < 33; i++) {
        pool->nodes[i].used = 0;
        pool->nodes[i].pic = NULL;
    }
    pool->field_b60 = 0;
    pool->field_b64 = 0;
    pool->alloc_cursor = &pool->nodes[0];
    for (i = 0; i < 33; i++) {
        AvcDpbPic *p = &pool->pics[i];
        p->field_flags = 0;
        p->val08 = ~0u;
        p->y_even_slot = NULL;
        p->c_even_slot = NULL;
        p->top_poc = 0;
        p->val18 = ~0u;
        p->y_odd_slot = NULL;
        p->c_odd_slot = NULL;
        p->bot_poc = 0;
        p->val2c = ~0u;
        p->ref_flags = 0;
        p->mbinfo_slot = NULL;
        p->sei_top = NULL;
        p->sei_bot = NULL;
        p->has_poc = 0;
        p->output_flags = 0;
    }
}

#define DEFINE_QUEUE_DTOR_PAIR(name_d1, addr_d1, name_d0, addr_d0) \
void name_d1(u32 *self) { \
    self[0] = (u32)&g_vtbl_ring_queue; \
    while (avc_ring_queue_pop((AvcDpbRingQueue *)(self + 1)) != 0) {} \
} \
void name_d0(u32 *self) { \
    self[0] = (u32)&g_vtbl_ring_queue; \
    while (avc_ring_queue_pop((AvcDpbRingQueue *)(self + 1)) != 0) {} \
    me_cpp_delete(self); \
}

// @target 0x8838d7c4 0x38 avc_queue_wrap0_dtor_d1
// @target 0x8838d7fc 0x50 avc_queue_wrap0_dtor_d0
DEFINE_QUEUE_DTOR_PAIR(avc_queue_wrap0_dtor_d1, 0x8838d7c4, avc_queue_wrap0_dtor_d0, 0x8838d7fc)

// @target 0x8838d84c 0x38 avc_queue_wrap1_dtor_d1
// @target 0x8838d884 0x50 avc_queue_wrap1_dtor_d0
DEFINE_QUEUE_DTOR_PAIR(avc_queue_wrap1_dtor_d1, 0x8838d84c, avc_queue_wrap1_dtor_d0, 0x8838d884)

// @target 0x8838d8d4 0x38 avc_queue_wrap2_dtor_d1
// @target 0x8838d90c 0x50 avc_queue_wrap2_dtor_d0
DEFINE_QUEUE_DTOR_PAIR(avc_queue_wrap2_dtor_d1, 0x8838d8d4, avc_queue_wrap2_dtor_d0, 0x8838d90c)

// @target 0x8838d95c 0x38 avc_queue_wrap3_dtor_d1
// @target 0x8838d994 0x50 avc_queue_wrap3_dtor_d0
DEFINE_QUEUE_DTOR_PAIR(avc_queue_wrap3_dtor_d1, 0x8838d95c, avc_queue_wrap3_dtor_d0, 0x8838d994)

// @target 0x8838d9e4 0xe4 avc_stream_q_dtor_d1
void avc_stream_q_dtor_d1(u32 *self)
{
    drain_four_queues(self);
    destroy_stream_base(self);
}

// @target 0x8838dac8 0xec avc_stream_q_dtor_d0
void avc_stream_q_dtor_d0(u32 *self)
{
    drain_four_queues(self);
    destroy_stream_base(self);
    me_cpp_delete(self);
}

// @target 0x8838dbb4 0x84 avc_ring_queue_push
u8 avc_ring_queue_push(AvcDpbRingQueue *q, const AvcDpbPic *pic)
{
    s32 n = q->count;
    if (n == 0) {
        q->tail = -1;
        q->head = 0;
    }
    if (n >= q->capacity) {
        return 0;
    }
    s32 t = q->tail + 1;
    q->tail = t;
    if (t >= q->capacity) {
        q->tail = 0;
    }
    q->count = n + 1;
    if (&q->items[q->tail] != NULL) {
        avc_dpb_pic_copy_ctor(&q->items[q->tail], pic);
    }
    return 1;
}

// @target 0x8838dc38 0x138 avc_dpb_pic_copy_ctor
void avc_dpb_pic_copy_ctor(AvcDpbPic *dst, const AvcDpbPic *src)
{
    dst->field_flags = src->field_flags;
    dst->flag01 = src->flag01;
    dst->val04 = src->val04;
    dst->val08 = src->val08;
    dst->y_even_slot = src->y_even_slot; addref_slot(dst->y_even_slot);
    dst->c_even_slot = src->c_even_slot; addref_slot(dst->c_even_slot);
    dst->top_poc = src->top_poc;
    dst->val18 = src->val18;
    dst->val1c = src->val1c;
    dst->y_odd_slot = src->y_odd_slot;   addref_slot(dst->y_odd_slot);
    dst->c_odd_slot = src->c_odd_slot;   addref_slot(dst->c_odd_slot);
    dst->bot_poc = src->bot_poc;
    dst->val2c = src->val2c;
    dst->ref_flags = src->ref_flags;
    dst->mbinfo_slot = src->mbinfo_slot; addref_slot(dst->mbinfo_slot);
    dst->sei_top = src->sei_top;         addref_slot(dst->sei_top);
    dst->sei_bot = src->sei_bot;         addref_slot(dst->sei_bot);
    dst->min_poc = src->min_poc;
    dst->has_poc = src->has_poc;
    dst->output_flags = src->output_flags;
}

// @target 0x8838dd70 0x38 avc_queue_wrap4_dtor_d1
// @target 0x8838dda8 0x50 avc_queue_wrap4_dtor_d0
DEFINE_QUEUE_DTOR_PAIR(avc_queue_wrap4_dtor_d1, 0x8838dd70, avc_queue_wrap4_dtor_d0, 0x8838dda8)

// @target 0x8838ddf8 0x2c avc_stream_base_ctor
void avc_stream_base_ctor(u32 *self, u32 arg1)
{
    self[0] = (u32)&g_vtbl_stream_base;
    self[1] = arg1;
    self[9] = 0;
    self[3] = 0;
    self[5] = 0;
    self[6] = 0;
    self[7] = 0;
    self[8] = 0;
}

// @target 0x8838de24 0x204 avc_pic_pool_alloc_copy
AvcPoolNode *avc_pic_pool_alloc_copy(AvcPicPool *pool, const AvcDpbPic *src)
{
    AvcPoolNode *node = avc_pic_pool_alloc(pool);
    if (node == NULL) {
        return NULL;
    }
    AvcDpbPic *dst = node->pic;
    dst->field_flags = src->field_flags;
    dst->flag01 = src->flag01;
    dst->val04 = src->val04;
    dst->val08 = src->val08;
    avc_refptr_assign(&dst->y_even_slot, &src->y_even_slot);
    avc_refptr_assign(&dst->c_even_slot, &src->c_even_slot);
    dst->top_poc = src->top_poc;
    dst->val18 = src->val18;
    dst->val1c = src->val1c;
    avc_refptr_assign(&dst->y_odd_slot, &src->y_odd_slot);
    avc_refptr_assign(&dst->c_odd_slot, &src->c_odd_slot);
    dst->bot_poc = src->bot_poc;
    dst->val2c = src->val2c;
    dst->ref_flags = src->ref_flags;
    avc_refptr_assign(&dst->mbinfo_slot, &src->mbinfo_slot);
    avc_refptr_assign(&dst->sei_top, &src->sei_top);
    avc_refptr_assign(&dst->sei_bot, &src->sei_bot);
    dst->min_poc = src->min_poc;
    dst->has_poc = src->has_poc;
    dst->output_flags = src->output_flags;
    return node;
}

// @target 0x8838e028 0xb0 avc_outlist_push
u8 avc_outlist_push(AvcOutRingQueue *q, const u32 *entry)
{
    s32 n = q->count;
    if (n == 0) {
        q->tail = -1;
        q->head = 0;
    }
    if (n >= q->capacity) {
        return 0;
    }
    s32 t = q->tail + 1;
    q->tail = t;
    if (t >= q->capacity) {
        q->tail = 0;
    }
    q->count = n + 1;
    u32 *dst = q->items[q->tail];
    int i;
    for (i = 0; i < 10; i++) {
        dst[i] = entry[i];
    }
    return 1;
}

// @target 0x8838e0d8 0xb4 avc_pic_pool_alloc
AvcPoolNode *avc_pic_pool_alloc(AvcPicPool *pool)
{
    AvcPoolNode *cur = pool->alloc_cursor;
    AvcPoolNode *end = &pool->nodes[33];
    while (cur < end) {
        if (cur->used == 0) {
            pool->alloc_cursor = cur + 1;
            cur->used = 1;
            return cur;
        }
        cur++;
    }
    cur = &pool->nodes[0];
    while (cur < pool->alloc_cursor) {
        if (cur->used == 0) {
            pool->alloc_cursor = cur + 1;
            cur->used = 1;
            return cur;
        }
        cur++;
    }
    return NULL;
}
