#include "me_types.h"

extern void *avc_dpb_find_min_pic_num(void *dpb, s32 min_val);
extern void  avc_dpb_release_slot(void *dpb, void *slot);
extern void *avc_dpb_find_short_term(void *dpb, u32 frame_num);
extern void  avc_refptr_assign(void *dst, void *src);
extern u32   avc_pic_merge_fields(u8 *dst, u8 *src);
extern void *avc_dpb_find_long_term(void *dpb, u32 lt_idx);
extern void  avc_pic_release_top_slots(void *pic);
extern void  avc_pic_release_bot_slots(void *pic);
extern s32   avc_pic_get_poc(void *pic);
extern void *avc_dpb_find_by_poc(void *dpb, s32 poc);
extern void  avc_ring_queue_push(void *q, void *pic);
extern s32   avc_reflist_find(void *list, s32 key, u32 kind);
extern void  me_tail_fn_8ddf8(void *self, void *dpb);

extern u8    g_avc_refnode_pool[];   /* @ 0x003d2f58 (flag at +0xc = 0x3d2f64) */
extern void *g_avc_vtable_p_frame;   /* @ 0x003ce268 */
extern void *g_avc_vtable_p_field;   /* @ 0x003ce238 */
extern void *g_avc_vtable_b_frame;   /* @ 0x003ce250 */
extern void *g_avc_vtable_b_field;   /* @ 0x003ce220 */
extern void *g_avc_vtable_q_p;       /* @ 0x003ce35c */
extern void *g_avc_vtable_q_bl0;     /* @ 0x003ce348 */
extern void *g_avc_vtable_q_bl1;     /* @ 0x003ce334 */
extern void *g_avc_vtable_q_lt;      /* @ 0x003ce320 */

extern void *avc_reflist_node_alloc(void);
extern void  avc_reflist_node_free(u8 *node);
extern void  avc_reflist_finalize(u32 *self, void *sh);

// @target 0x883708c0 0x78 avc_reflist_insert
u32 avc_reflist_insert(u32 **head, const u32 *item)
{
    u32 *node = (u32 *)avc_reflist_node_alloc();
    node[0] = 0;
    node[1] = item[0];
    node[2] = item[1];
    if (*head == 0) {
        *head = node;
    } else {
        u32 *cur = *head;
        while (cur[0] != 0) cur = (u32 *)cur[0];
        cur[0] = (u32)node;
    }
    return 1;
}

// @target 0x883709b0 0x88 avc_reflist_remove
u32 avc_reflist_remove(u32 **head, s32 key, s32 kind)
{
    u32 *cur = *head;
    u32 *prev = cur;
    while (cur != 0) {
        if ((s32)cur[2] == key && (s32)cur[1] == kind) {
            if (cur == prev) *head = (u32 *)cur[0];
            else prev[0] = cur[0];
            avc_reflist_node_free((u8 *)cur);
            return 1;
        }
        prev = cur;
        cur = (u32 *)cur[0];
    }
    return 0;
}

// @target 0x88370a38 0x44 avc_reflist_front
void avc_reflist_front(u32 **dst, u32 **src)
{
    if (*dst == 0) {
        *dst = *src;
    } else {
        u32 *cur = *dst;
        while (cur[0] != 0) cur = (u32 *)cur[0];
        cur[0] = (u32)(*src);
    }
    *src = 0;
}

// @target 0x88370a7c 0x68 avc_reflist_equal
s32 avc_reflist_equal(u32 **a_head, u32 **b_head)
{
    u32 *a = *a_head;
    u32 *b = *b_head;
    while (a != 0 && b != 0) {
        if (a[1] != b[1] || a[2] != b[2]) return 0;
        a = (u32 *)a[0];
        b = (u32 *)b[0];
    }
    return ((u32)a | (u32)b) == 0;
}

// @target 0x88370ae4 0x48 avc_reflist_clear
void avc_reflist_clear(u32 **head)
{
    while (*head != 0) {
        u32 *cur = *head;
        *head = (u32 *)cur[0];
        avc_reflist_node_free((u8 *)cur);
    }
}

// @target 0x88370b2c 0x54 avc_reflist_swap_first_two
u32 avc_reflist_swap_first_two(u32 **head)
{
    u32 *first = *head;
    u32 *cur = first;
    s32 cnt = 0;
    while (cur != 0) { cur = (u32 *)cur[0]; cnt++; }
    if (cnt < 2) return 0;
    u32 *second = (u32 *)first[0];
    u32 third = second[0];
    *head = second;
    second[0] = (u32)first;
    first[0] = third;
    return 1;
}

// @target 0x88370b80 0x4c avc_reflist_node_alloc
void *avc_reflist_node_alloc(void)
{
    s32 i = 0;
    while (i < 64 && g_avc_refnode_pool[i * 16 + 0xc] == 0) i++;
    g_avc_refnode_pool[i * 16 + 0xc] = 0;
    return &g_avc_refnode_pool[i * 16];
}

// @target 0x88370bcc 0x0c avc_reflist_node_free
void avc_reflist_node_free(u8 *node)
{
    node[0x0c] = 1;
}

// @target 0x88370bfc 0x40 avc_dpb_evict_oldest_short_term
void avc_dpb_evict_oldest_short_term(u8 *dpb)
{
    void *slot = avc_dpb_find_min_pic_num(dpb, -*(s32 *)(dpb + 0x4c4));
    if (slot) avc_dpb_release_slot(dpb, slot);
}

// @target 0x88370c44 0x22c avc_dpb_add_ref_pic
u32 avc_dpb_add_ref_pic(u8 *dpb, u8 *pic)
{
    u8 *existing = (u8 *)avc_dpb_find_short_term(dpb, *(u32 *)(pic + 4));
    if (!existing) {
        s32 idx = 0;
        while (idx < 16 && dpb[idx * 0x4c + 4] != 0) idx++;
        if (idx >= 16) return 0;

        u8 *dst = dpb + idx * 0x4c + 4;
        dst[0] = pic[0];
        dst[1] = pic[1];
        *(u32 *)(dst + 4) = *(u32 *)(pic + 4);
        *(u32 *)(dst + 8) = *(u32 *)(pic + 8);
        avc_refptr_assign(dst + 0x0c, pic + 0x0c);
        avc_refptr_assign(dst + 0x10, pic + 0x10);
        *(u32 *)(dst + 0x14) = *(u32 *)(pic + 0x14);
        *(u32 *)(dst + 0x18) = *(u32 *)(pic + 0x18);
        dst[0x1c] = pic[0x1c];
        avc_refptr_assign(dst + 0x20, pic + 0x20);
        avc_refptr_assign(dst + 0x24, pic + 0x24);
        *(u32 *)(dst + 0x28) = *(u32 *)(pic + 0x28);
        *(u32 *)(dst + 0x2c) = *(u32 *)(pic + 0x2c);
        dst[0x30] = pic[0x30];
        avc_refptr_assign(dst + 0x34, pic + 0x34);
        avc_refptr_assign(dst + 0x38, pic + 0x38);
        avc_refptr_assign(dst + 0x3c, pic + 0x3c);
        *(u32 *)(dst + 0x40) = *(u32 *)(pic + 0x40);
        dst[0x44] = pic[0x44]; dst[0x45] = pic[0x45];
        dst[0x46] = pic[0x46]; dst[0x47] = pic[0x47];

        if ((u8)(pic[0] - 1) > 1u) {
            u8 cnt = (u8)(dpb[0x4c0] + 2);
            dpb[0x4c0] = (cnt & 1) ? (u8)(cnt + 1) : cnt;
            return 1;
        }
    } else {
        if ((u8)(pic[0] - 1) > 1u || (u8)(existing[4] - 1) > 1u) return 0;
        avc_pic_merge_fields(existing + 4, pic);
    }
    dpb[0x4c0]++;
    return 1;
}

// @target 0x88370f28 0xb8 avc_dpb_unmark_long_term
u32 avc_dpb_unmark_long_term(u8 *dpb, u32 lt_idx, u8 mask)
{
    u8 *slot = (u8 *)avc_dpb_find_long_term(dpb, lt_idx);
    if (!slot || *(s32 *)(slot + 0x0c) == -1) return 0;
    if (mask == 1) {
        avc_pic_release_top_slots(slot + 4);
    } else if (mask == 2) {
        avc_pic_release_bot_slots(slot + 4);
    } else if (mask == 3) {
        avc_dpb_release_slot(dpb, slot);
        return 1;
    } else {
        return 0;
    }
    dpb[0x4c0]--;
    return 1;
}

// @target 0x88371210 0xbc avc_dpb_find_max_poc_lt
void *avc_dpb_find_max_poc_lt(u8 *dpb, s32 cur_poc)
{
    void *best = 0;
    s32 best_poc = (s32)0x80000000u;
    s32 i;
    for (i = 0; i < 16; i++, dpb += 0x4c) {
        if (dpb[0x48] != 0 && *(s32 *)(dpb + 0x0c) == -1) {
            s32 p = avc_pic_get_poc(dpb + 4);
            if (p < cur_poc && p >= best_poc) {
                best_poc = p;
                best = dpb;
            }
        }
    }
    return best;
}

// @target 0x883712cc 0xc0 avc_dpb_find_min_poc_gt
void *avc_dpb_find_min_poc_gt(u8 *dpb, s32 cur_poc)
{
    void *best = 0;
    s32 best_poc = 0x7fffffff;
    s32 i;
    for (i = 0; i < 16; i++, dpb += 0x4c) {
        if (dpb[0x48] != 0 && *(s32 *)(dpb + 0x0c) == -1) {
            s32 p = avc_pic_get_poc(dpb + 4);
            if (p > cur_poc && p <= best_poc) {
                best_poc = p;
                best = dpb;
            }
        }
    }
    return best;
}

// @target 0x883715a8 0xa0 avc_dpb_array_init
void avc_dpb_array_init(u8 *dpb)
{
    s32 i;
    u8 *p = dpb;
    for (i = 0; i < 16; i++, p += 0x4c) {
        p[0] = (u8)(i << 1);
        p[4] = 0;
        *(u32 *)(p + 0x0c) = 0xffffffffu;
        *(u32 *)(p + 0x10) = 0; *(u32 *)(p + 0x14) = 0;
        *(u32 *)(p + 0x18) = 0; *(u32 *)(p + 0x1c) = 0xffffffffu;
        p[0x20] = 0;
        *(u32 *)(p + 0x24) = 0; *(u32 *)(p + 0x28) = 0;
        *(u32 *)(p + 0x2c) = 0; *(u32 *)(p + 0x30) = 0xffffffffu;
        p[0x34] = 0;
        *(u32 *)(p + 0x38) = 0; *(u32 *)(p + 0x3c) = 0; *(u32 *)(p + 0x40) = 0;
        p[0x48] = 0; p[0x49] = 0; p[0x4a] = 0; p[0x4b] = 0;
    }
    dpb[0x4c1] = 0x20;
    dpb[0x4c0] = 0;
}

// @target 0x88371774 0xc8 avc_reflist_build_b_l0
void avc_reflist_build_b_l0(u8 *self, s32 cur_poc)
{
    u8 *dpb = *(u8 **)(self + 0x494);
    u8 *slot = (u8 *)avc_dpb_find_by_poc(dpb, cur_poc);
    if (slot) avc_ring_queue_push(self + 4, slot + 4);
    s32 p = cur_poc;
    while ((slot = (u8 *)avc_dpb_find_max_poc_lt(dpb, p)) != 0) {
        p = avc_pic_get_poc(slot + 4);
        avc_ring_queue_push(self + 4, slot + 4);
    }
    p = cur_poc;
    while ((slot = (u8 *)avc_dpb_find_min_poc_gt(dpb, p)) != 0) {
        p = avc_pic_get_poc(slot + 4);
        avc_ring_queue_push(self + 4, slot + 4);
    }
}

// @target 0x8837183c 0xc0 avc_reflist_build_b_l1
void avc_reflist_build_b_l1(u8 *self, s32 cur_poc)
{
    u8 *dpb = *(u8 **)(self + 0x494);
    u8 *slot;
    s32 p = cur_poc;
    while ((slot = (u8 *)avc_dpb_find_min_poc_gt(dpb, p)) != 0) {
        p = avc_pic_get_poc(slot + 4);
        avc_ring_queue_push(self + 4, slot + 4);
    }
    slot = (u8 *)avc_dpb_find_by_poc(dpb, cur_poc);
    if (slot) avc_ring_queue_push(self + 4, slot + 4);
    p = cur_poc;
    while ((slot = (u8 *)avc_dpb_find_max_poc_lt(dpb, p)) != 0) {
        p = avc_pic_get_poc(slot + 4);
        avc_ring_queue_push(self + 4, slot + 4);
    }
}

// @target 0x88371950 0x11c avc_reflist_init_both
void avc_reflist_init_both(u8 *self, const u8 *sh, s32 cur_poc)
{
    s32 i;
    for (i = 0; i < 2; i++) {
        avc_reflist_clear((u32 **)(self + 0x18 + i * 4));
        avc_reflist_clear((u32 **)(self + 0x20 + i * 4));
    }
    u8 is_field = sh[0x0c];
    s32 curr_pic_num = (*(const s32 *)(sh + 8) << (is_field & 31)) + is_field;
    s32 max_pic_num  = *(s32 *)(*(u8 **)(self + 4) + 0x4c4) << (is_field & 31);
    *(s32 *)(self + 0x2c) = curr_pic_num;
    *(s32 *)(self + 0x30) = max_pic_num;
    *(s32 *)(self + 0x34) = curr_pic_num;
    *(s32 *)(self + 0x38) = curr_pic_num;
    self[0x28] = sh[0x0d];

    u32 *q;
    q = *(u32 **)(self + 0x08); (*(void (**)(void *, s32))(*q + 8))(q, cur_poc);
    q = *(u32 **)(self + 0x10); (*(void (**)(void *, s32))(*q + 8))(q, cur_poc);
    if ((q = *(u32 **)(self + 0x0c)) != 0) (*(void (**)(void *, s32))(*q + 8))(q, cur_poc);
    if ((q = *(u32 **)(self + 0x14)) != 0) (*(void (**)(void *, s32))(*q + 8))(q, cur_poc);

    avc_reflist_finalize((u32 *)self, (void *)sh);
}

// @target 0x88371aa0 0xa8 avc_reflist_finalize
void avc_reflist_finalize(u32 *self, void *sh)
{
    void (*build)(void *, void *, u32, u32, void *) =
        *(void (**)(void *, void *, u32, u32, void *))(*self + 0x0c);
    build(self, self + 6, self[2], self[4], sh);
    if (self[3] != 0) {
        build(self, self + 7, self[3], self[5], sh);
        if (avc_reflist_equal((u32 **)(self + 6), (u32 **)(self + 7))) {
            avc_reflist_swap_first_two((u32 **)(self + 7));
        }
    }
}

// @target 0x88371b48 0x160 avc_reflist_reorder_cmd
void avc_reflist_reorder_cmd(u8 *self, u32 list_id, u32 idc, s32 abs_diff, u32 lt_num)
{
    u32 item[2];
    list_id &= 0xffu;
    idc &= 0xffu;
    if (idc >= 3u) return;

    u8 *base = self + list_id * 4;
    if (idc == 2u) {
        if (avc_reflist_find(base + 0x18, (s32)lt_num, 2)) {
            avc_reflist_remove((u32 **)(base + 0x18), (s32)lt_num, 2);
        }
        item[0] = 2; item[1] = lt_num;
        avc_reflist_insert((u32 **)(base + 0x20), item);
    } else {
        s32 pred = *(s32 *)(base + 0x34);
        s32 max_pn = *(s32 *)(self + 0x30);
        if (idc == 0u) {
            pred -= (abs_diff + 1);
            if (pred < 0) pred += max_pn;
        } else {
            pred += (abs_diff + 1);
            if (pred >= max_pn) pred -= max_pn;
        }
        s32 pn = (pred > *(s32 *)(self + 0x2c)) ? (pred - max_pn) : pred;
        if (avc_reflist_find(base + 0x18, pn, 1)) {
            avc_reflist_remove((u32 **)(base + 0x18), pn, 1);
        }
        item[0] = 1; item[1] = (u32)pn;
        avc_reflist_insert((u32 **)(base + 0x20), item);
        *(s32 *)(base + 0x34) = pred;
    }
}

static void avc_init_subqueue(u32 *q, void *vtable, u32 dpb)
{
    q[0] = (u32)vtable;
    q[1] = 0x10;
    q[0x122] = 0xffffffffu;
    q[0x123] = 0xffffffffu;
    q[0x124] = 0;
    q[0x125] = dpb;
}

// @target 0x883727e8 0xbc avc_reflist_p_frame_ctor
void avc_reflist_p_frame_ctor(u32 *self, u32 dpb)
{
    me_tail_fn_8ddf8(self, (void *)dpb);
    self[0] = (u32)&g_avc_vtable_p_frame;
    avc_init_subqueue(self + 0x0f, &g_avc_vtable_q_p, dpb);
    self[2] = (u32)(self + 0x0f);
    avc_init_subqueue(self + 0x136, &g_avc_vtable_q_lt, dpb);
    self[4] = (u32)(self + 0x136);
}

// @target 0x883728a4 0x114 avc_reflist_p_field_ctor_c1
void avc_reflist_p_field_ctor_c1(u32 *self, u32 dpb)
{
    me_tail_fn_8ddf8(self, (void *)dpb);
    self[0] = (u32)&g_avc_vtable_p_field;
    self[0x0f] = 0x10;  self[0x130] = 0xffffffffu; self[0x131] = 0xffffffffu; self[0x132] = 0;
    self[0x133] = 0x10; self[0x254] = 0xffffffffu; self[0x255] = 0xffffffffu; self[0x256] = 0;
    self[0x257] = 0x10; self[0x378] = 0xffffffffu; self[0x379] = 0xffffffffu; self[0x37a] = 0;
    self[0x37b] = 0x10; self[0x49c] = 0xffffffffu; self[0x49d] = 0xffffffffu; self[0x49e] = 0;
    avc_init_subqueue(self + 0x49f, &g_avc_vtable_q_p, dpb);
    self[2] = (u32)(self + 0x49f);
    avc_init_subqueue(self + 0x5c6, &g_avc_vtable_q_lt, dpb);
    self[4] = (u32)(self + 0x5c6);
}

// @target 0x883729b8 0x114 avc_reflist_p_field_ctor_c2
void avc_reflist_p_field_ctor_c2(u32 *self, u32 dpb)
{
    avc_reflist_p_field_ctor_c1(self, dpb);
}

// @target 0x88372acc 0x160 avc_reflist_b_frame_ctor_c1
void avc_reflist_b_frame_ctor_c1(u32 *self, u32 dpb)
{
    me_tail_fn_8ddf8(self, (void *)dpb);
    self[0] = (u32)&g_avc_vtable_b_frame;
    avc_init_subqueue(self + 0x0f,  &g_avc_vtable_q_bl0, dpb); self[2] = (u32)(self + 0x0f);
    avc_init_subqueue(self + 0x136, &g_avc_vtable_q_bl1, dpb); self[3] = (u32)(self + 0x136);
    avc_init_subqueue(self + 0x25d, &g_avc_vtable_q_lt,  dpb); self[4] = (u32)(self + 0x25d);
    avc_init_subqueue(self + 0x384, &g_avc_vtable_q_lt,  dpb); self[5] = (u32)(self + 0x384);
}

// @target 0x88372c2c 0x160 avc_reflist_b_frame_ctor_c2
void avc_reflist_b_frame_ctor_c2(u32 *self, u32 dpb)
{
    avc_reflist_b_frame_ctor_c1(self, dpb);
}

// @target 0x88372d8c 0x1c0 avc_reflist_b_field_ctor_c1
void avc_reflist_b_field_ctor_c1(u32 *self, u32 dpb)
{
    me_tail_fn_8ddf8(self, (void *)dpb);
    self[0] = (u32)&g_avc_vtable_b_field;
    self[0x0f] = 0x10;  self[0x130] = 0xffffffffu; self[0x131] = 0xffffffffu; self[0x132] = 0;
    self[0x133] = 0x10; self[0x254] = 0xffffffffu; self[0x255] = 0xffffffffu; self[0x256] = 0;
    self[0x257] = 0x10; self[0x378] = 0xffffffffu; self[0x379] = 0xffffffffu; self[0x37a] = 0;
    self[0x37b] = 0x10; self[0x49c] = 0xffffffffu; self[0x49d] = 0xffffffffu; self[0x49e] = 0;
    avc_init_subqueue(self + 0x49f, &g_avc_vtable_q_bl0, dpb); self[2] = (u32)(self + 0x49f);
    avc_init_subqueue(self + 0x5c6, &g_avc_vtable_q_bl1, dpb); self[3] = (u32)(self + 0x5c6);
    avc_init_subqueue(self + 0x6ed, &g_avc_vtable_q_lt,  dpb); self[4] = (u32)(self + 0x6ed);
    avc_init_subqueue(self + 0x814, &g_avc_vtable_q_lt,  dpb); self[5] = (u32)(self + 0x814);
}
