#include "me_avc_hw.h"

extern void avc_refptr_assign(void *dst, void *src);
extern u32  avc_pic_get_mbinfo_addr(const u8 *pic);
extern s32  avc_pic_get_poc(const u8 *pic);
extern void avc_pic_fill_even_field_bufs(const u8 *pic, AvcPicBufs *out_pic);
extern void avc_pic_fill_odd_field_bufs(const u8 *pic, AvcPicBufs *out_pic);
extern void avc_pic_release_all_slots(void *pic);
void avc_outq_flush_and_clear(u8 *q, void *out);
extern void *avc_fn_70b80(void);
extern void avc_reflist_node_free(void *node);
extern void *avc_dpb_find_max_poc_lt(void *dpb, s32 poc);
extern void *avc_dpb_find_min_poc_gt(void *dpb, s32 poc);
extern void avc_reflist_push_entry(void *list, void *pic);

void avc_dpb_clear_all_refs(u8 *dpb);
void avc_dpb_release_slot(u8 *dpb, u8 *slot);

// @target 0x8836f95c 0x38 avc_pic_attach_sei
void avc_pic_attach_sei(u8 *pic, void *sei_ref)
{
    void *dst = (pic[0] == 2) ? (void *)(pic + 0x3c) : (void *)(pic + 0x38);
    avc_refptr_assign(dst, sei_ref);
}

// @target 0x8836f994 0x28 avc_pic_update_min_poc
void avc_pic_update_min_poc(u8 *pic, s32 poc)
{
    if (pic[0x45] == 0) {
        pic[0x45] = 1;
        *(s32 *)(pic + 0x40) = poc;
        return;
    }
    if (*(s32 *)(pic + 0x40) > poc) {
        *(s32 *)(pic + 0x40) = poc;
    }
}

// @target 0x883703f8 0x44 avc_build_out_pic_bufs
void avc_build_out_pic_bufs(u8 *ctx, AvcPicBufs *out_pic)
{
    avc_pic_fill_even_field_bufs(ctx + 0x822c, out_pic);
    avc_pic_fill_odd_field_bufs(ctx + 0x822c, out_pic);
}

// @target 0x883705a8 0x4c avc_dpb_flush_all
void avc_dpb_flush_all(u8 *ctx, void *out)
{
    avc_dpb_clear_all_refs(ctx + 0x2088);
    avc_outq_flush_and_clear(ctx, out);
    ctx[0x828d] = 0;
}

// @target 0x88370938 0x34 avc_reflist_pop_front
int avc_reflist_pop_front(void **head)
{
    if (*head != NULL) {
        void *node = *head;
        *head = *(void **)node;
        avc_reflist_node_free(node);
    }
    return 1;
}

// @target 0x8837096c 0x44 avc_reflist_find
void *avc_reflist_find(u32 **head, u32 key2, u32 key1)
{
    u32 *cur = *head;
    while (cur != NULL) {
        if (cur[2] == key2 && cur[1] == key1) {
            return cur;
        }
        cur = (u32 *)cur[0];
    }
    return NULL;
}

// @target 0x88370fe0 0x80 avc_dpb_unmark_long_term_gt
void avc_dpb_unmark_long_term_gt(u8 *dpb, s32 max_lt_idx)
{
    int i;
    u8 *slot = dpb;
    for (i = 0; i < 16; i++) {
        if (slot[4] != 0 && *(s32 *)(slot + 0x0c) > max_lt_idx) {
            avc_dpb_release_slot(dpb, slot);
        }
        slot += 0x4c;
    }
}

// @target 0x88371060 0x3c avc_dpb_find_short_term
u8 *avc_dpb_find_short_term(u8 *dpb, s32 frame_num)
{
    int i;
    u8 *slot = dpb;
    for (i = 0; i < 16; i++) {
        if (slot[4] != 0 && *(s32 *)(slot + 8) == frame_num) {
            return slot;
        }
        slot += 0x4c;
    }
    return NULL;
}

// @target 0x8837109c 0x3c avc_dpb_find_long_term
u8 *avc_dpb_find_long_term(u8 *dpb, s32 lt_idx)
{
    int i;
    u8 *slot = dpb;
    for (i = 0; i < 16; i++) {
        if (slot[4] != 0 && *(s32 *)(slot + 0x0c) == lt_idx) {
            return slot;
        }
        slot += 0x4c;
    }
    return NULL;
}

// @target 0x883710d8 0x5c avc_dpb_find_max_pic_num
u8 *avc_dpb_find_max_pic_num(u8 *dpb, s32 max_lim)
{
    s32 best_val = -*(s32 *)(dpb + 0x4c4);
    u8 *best = NULL;
    u8 *slot = dpb;
    int i;
    for (i = 0; i < 16; i++) {
        if (slot[4] != 0 && *(s32 *)(slot + 0x0c) == -1) {
            s32 pn = *(s32 *)(slot + 8);
            if (pn < max_lim && pn > best_val) {
                best_val = pn;
                best = slot;
            }
        }
        slot += 0x4c;
    }
    return best;
}

// @target 0x88371134 0x58 avc_dpb_find_min_pic_num
u8 *avc_dpb_find_min_pic_num(u8 *dpb, s32 min_lim)
{
    s32 best_val = *(s32 *)(dpb + 0x4c4);
    u8 *best = NULL;
    u8 *slot = dpb;
    int i;
    for (i = 0; i < 16; i++) {
        if (slot[4] != 0 && *(s32 *)(slot + 0x0c) == -1) {
            s32 pn = *(s32 *)(slot + 8);
            if (pn > min_lim && pn < best_val) {
                best_val = pn;
                best = slot;
            }
        }
        slot += 0x4c;
    }
    return best;
}

// @target 0x8837118c 0x84 avc_dpb_find_by_poc
u8 *avc_dpb_find_by_poc(u8 *dpb, s32 target_poc)
{
    u8 *slot = dpb;
    int i;
    for (i = 0; i < 16; i++) {
        if (slot[0x48] != 0 && *(s32 *)(slot + 0x0c) == -1) {
            if (avc_pic_get_poc(slot + 4) == target_poc) {
                return slot;
            }
        }
        slot += 0x4c;
    }
    return NULL;
}

// @target 0x8837138c 0x50 avc_dpb_find_min_lt_idx
u8 *avc_dpb_find_min_lt_idx(u8 *dpb, s32 min_lim)
{
    s32 best_val = *(s32 *)(dpb + 0x4c4);
    u8 *best = NULL;
    u8 *slot = dpb;
    int i;
    for (i = 0; i < 16; i++) {
        if (slot[4] != 0) {
            s32 lt = *(s32 *)(slot + 0x0c);
            if (lt > min_lim && lt < best_val) {
                best_val = lt;
                best = slot;
            }
        }
        slot += 0x4c;
    }
    return best;
}

// @target 0x883713dc 0x64 avc_dpb_fill_ref_bufs
void avc_dpb_fill_ref_bufs(u8 *dpb, AvcPicBufs *out_arr, s32 count)
{
    u8 *pic = dpb + 4;
    while (count > 0) {
        avc_pic_fill_even_field_bufs(pic, out_arr);
        avc_pic_fill_odd_field_bufs(pic, out_arr);
        pic += 0x4c;
        out_arr++;
        count--;
    }
}

// @target 0x8837146c 0x50 avc_dpb_clear_all_refs
void avc_dpb_clear_all_refs(u8 *dpb)
{
    u8 *pic = dpb + 4;
    int i;
    for (i = 0; i < 16; i++) {
        avc_pic_release_all_slots(pic);
        pic += 0x4c;
    }
    dpb[0x4c0] = 0;
}

// @target 0x883714bc 0x4c avc_dpb_release_slot
void avc_dpb_release_slot(u8 *dpb, u8 *slot)
{
    if ((u8)(slot[4] - 1u) < 2u) {
        dpb[0x4c0] -= 1;
    } else {
        dpb[0x4c0] -= 2;
    }
    avc_pic_release_all_slots(slot + 4);
}

// @target 0x88371648 0x6c avc_reflist_append_b_l0_past
void avc_reflist_append_b_l0_past(u8 *list, s32 poc)
{
    void *dpb = *(void **)(list + 0x494);
    for (;;) {
        u8 *pic = (u8 *)avc_dpb_find_max_poc_lt(dpb, poc);
        if (pic == NULL) {
            break;
        }
        poc = avc_pic_get_poc(pic + 4);
        avc_reflist_push_entry(list, pic);
    }
}

// @target 0x883716b4 0x6c avc_reflist_append_b_l1_future
void avc_reflist_append_b_l1_future(u8 *list, s32 poc)
{
    void *dpb = *(void **)(list + 0x494);
    for (;;) {
        u8 *pic = (u8 *)avc_dpb_find_min_poc_gt(dpb, poc);
        if (pic == NULL) {
            break;
        }
        poc = avc_pic_get_poc(pic + 4);
        avc_reflist_push_entry(list, pic);
    }
}

extern void avc_dpb_store_ref(u8 *dpb, void *pic);
extern void avc_dpb_array_init(u8 *dpb);
extern void avc_fn_727e8(void *p, void *dpb);
extern void avc_fn_729b8(void *p, void *dpb);
extern void avc_fn_72c2c(void *p, void *dpb);
extern void avc_fn_72f4c(void *p, void *dpb);
extern int  avc_pic_pool_alloc_copy(void *pool, const void *pic);
extern void avc_outq_append_desc(void *q, void *pool, void *out);
extern void avc_outq_drain_all(void *q, void *out);

// @target 0x88371720 0x54 avc_reflist_append_p_short_term
void avc_reflist_append_p_short_term(u8 *list)
{
    u8 *dpb = *(u8 **)(list + 0x494);
    s32 lim = 0x10000;
    for (;;) {
        u8 *pic = avc_dpb_find_max_pic_num(dpb, lim);
        if (pic == NULL) {
            break;
        }
        lim = *(s32 *)(pic + 8);
        avc_reflist_push_entry(list, pic);
    }
}

// @target 0x883718fc 0x54 avc_reflist_append_long_term
void avc_reflist_append_long_term(u8 *list)
{
    u8 *dpb = *(u8 **)(list + 0x494);
    s32 lim = -1;
    for (;;) {
        u8 *pic = avc_dpb_find_min_lt_idx(dpb, lim);
        if (pic == NULL) {
            break;
        }
        lim = *(s32 *)(pic + 0x0c);
        avc_reflist_push_entry(list, pic);
    }
}

// @target 0x8837310c 0x24 avc_dpb_apply_sps
void avc_dpb_apply_sps(u8 *dpb, const AvcSps *sps)
{
    dpb[0x4c1] = (u8)(sps->num_ref_frames << 1);
    *(s32 *)(dpb + 0x4c4) = 1 << ((sps->log2_max_frame_num_minus4 + 4u) & 31u);
}

// @target 0x88373310 0x74 avc_dpb_insert_with_evict
void avc_dpb_insert_with_evict(u8 *dpb, void *pic)
{
    if (dpb[0x4c0] >= dpb[0x4c1]) {
        u8 *oldest = avc_dpb_find_min_pic_num(dpb, -*(s32 *)(dpb + 0x4c4));
        if (oldest != NULL) {
            avc_dpb_release_slot(dpb, oldest);
        }
    }
    avc_dpb_store_ref(dpb, pic);
}

// @target 0x883733e4 0x60 avc_dpb_init_lists
void avc_dpb_init_lists(u8 *dpb)
{
    avc_dpb_array_init(dpb);
    *(u8 **)(dpb + 0x4c8) = dpb;
    avc_fn_727e8(dpb + 0x4d8, dpb);
    avc_fn_729b8(dpb + 0xe4c, dpb);
    avc_fn_72c2c(dpb + 0x2a00, dpb);
    avc_fn_72f4c(dpb + 0x3cac, dpb);
    dpb[0x61a0] = 0;
}

// @target 0x88373444 0x60 avc_outq_push_pic
void avc_outq_push_pic(u8 *q, const u8 *pic)
{
    if (avc_pic_pool_alloc_copy(q, pic) == 1) {
        s32 add = (pic[0] == 3) ? 2 : 1;
        *(s32 *)(q + 0xb64) += add;
    }
}

// @target 0x88373fac 0x44 avc_outq_emit_single
void avc_outq_emit_single(u8 *q, void *out)
{
    u8 *pool = q + 0x14b4;
    if (*(s32 *)(q + 0x2018) != 0) {
        avc_outq_append_desc(q, pool, out);
    } else if (*(s32 *)(q + 0xb64) != 0) {
        avc_outq_append_desc(q, q, out);
    }
}

// @target 0x88374178 0x68 avc_outq_flush_and_clear
void avc_outq_flush_and_clear(u8 *q, void *out)
{
    q[0x206a] = 0;
    if (q[0x201c] != 0) {
        avc_pic_release_all_slots(q + 0x201c);
    }
    avc_outq_drain_all(q, out);
    *(u32 *)(q + 0x206c) = 0;
}

// @target 0x883744d8 0x24 avc_mmco_set_max_lt
void avc_mmco_set_max_lt(u8 **p_dpb, const u8 *mmco)
{
    avc_dpb_unmark_long_term_gt(*p_dpb, *(const s32 *)(mmco + 0x10) - 1);
}

// @target 0x883744fc 0x1c avc_mmco_reset_all
void avc_mmco_reset_all(u8 **p_dpb)
{
    avc_dpb_clear_all_refs(*p_dpb);
}
