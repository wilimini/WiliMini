#include "me_types.h"

extern void avc_reflist_b_field_ctor_c1(u32 *self, u32 dpb);
extern void avc_reflist_init_both(u8 *self, const u8 *sh, s32 cur_poc);
extern s32  avc_pic_is_referenced(void *pic);
extern void *avc_dpb_find_min_pic_num(void *dpb, s32 min_val);
extern void avc_dpb_release_slot(void *dpb, void *slot);
extern void avc_pic_release_all_slots(u8 *pic);
extern u32  avc_dpb_add_ref_pic(u8 *dpb, u8 *pic);
extern u32  avc_pic_merge_fields(u8 *dst, u8 *src);
extern void avc_refptr_assign(void *dst, void *src);
extern void avc_pic_array_dtor(void *dpb);
extern s32  avc_has_sei_pic_timing(void);
extern void avc_pic_attach_sei(void *pic, void *sei_slot);
extern void avc_pic_update_min_poc(void *pic, s32 poc);
extern s32  me_tail_fn_8de24(void *q, void *pic);
extern void avc_outq_emit_single(void *dpb, void *out);
extern s32  avc_pic_is_in_use(u8 *pic);
extern s32  avc_pic_get_poc(void *pic);
extern void avc_pic_fill_even_field_bufs(void *pic, void *bufs);
extern void avc_pic_fill_odd_field_bufs(void *pic, void *bufs);
extern void me_tail_fn_8e028(void *out, void *desc);
extern void *avc_dpb_find_short_term(void *dpb, u32 frame_num);
extern u32  avc_dpb_unmark_long_term(u8 *dpb, u32 lt_idx, u8 mask);

extern const float g_avc_dpb_mb_factor;  /* @ 0x0035a8fc */
extern const float g_avc_dpb_max_bytes;  /* @ 0x0035a900 */
extern const u32 g_avc_mmco_pmf_tbl[]; /* @ 0x003c6d04 */

extern u32  avc_mmco_exec_list(u8 *mmco, const u8 *ops, u8 *pic);
extern void avc_outq_emit_ready(u32 *dpb, void *out);
extern void avc_outq_append_desc(void *dpb, u32 *q, void *out);

// @target 0x88372f4c 0x1c0 avc_reflist_b_field_ctor_c2
void avc_reflist_b_field_ctor_c2(u32 *self, u32 dpb)
{
    avc_reflist_b_field_ctor_c1(self, dpb);
}

// @target 0x88373130 0xc4 avc_dpb_wrap_frame_nums
void avc_dpb_wrap_frame_nums(u8 *lists, const u8 *sh, s32 cur_poc)
{
    s32 fn = *(const s32 *)(sh + 8);
    if (fn < *(s32 *)(lists + 0x619c)) {
        s32 i;
        u8 *p = lists + 4;
        for (i = 0; i < 16; i++, p += 0x4c) {
            *(s32 *)(p + 4) -= *(s32 *)(lists + 0x4c4);
        }
    }
    *(s32 *)(lists + 0x619c) = fn;
    lists[0x6198] = sh[0x23d];
    lists[0x6199] = sh[0x23e];

    u8 stype = sh[4];
    s32 is_b = (stype == 1 || stype == 6);
    u8 *rl;
    if (sh[0x0c] == 0) rl = lists + (is_b ? 0x2a00 : 0x04d8);
    else               rl = lists + (is_b ? 0x3cac : 0x0e4c);
    *(u8 **)(lists + 0x4d4) = rl;
    avc_reflist_init_both(rl, sh, cur_poc);
}

// @target 0x883731f4 0x11c avc_dpb_apply_mmco
void avc_dpb_apply_mmco(u8 *lists, const u8 *ops, u8 *pic)
{
    lists[0x61a0] = 0;
    if (avc_pic_is_referenced(pic)) {
        s32 i;
        u8 *p = lists + 4;
        for (i = 0; i < 16; i++, p += 0x4c) avc_pic_release_all_slots(p);
        lists[0x4c0] = 0;
        if (lists[0x6198] != 0) *(u32 *)(pic + 8) = 0;
        if (lists[0x4c0] >= lists[0x4c1]) return;
    } else if (lists[0x6199] == 0) {
        if (lists[0x4c0] >= lists[0x4c1]) {
            void *slot = avc_dpb_find_min_pic_num(lists, -*(s32 *)(lists + 0x4c4));
            if (slot) avc_dpb_release_slot(lists, slot);
        }
    } else {
        u8 mask = (u8)avc_mmco_exec_list(lists + 0x4c8, ops, pic);
        lists[0x61a0] = mask;
        if (mask & 0x20) {
            *(u32 *)(pic + 4) = 0;
            *(u32 *)(lists + 0x619c) = 0;
        }
        if (mask & 0x40) return;
    }
    avc_dpb_add_ref_pic(lists, pic);
}

// @target 0x883734a4 0x124 avc_outq_find_min_poc
u32 avc_outq_find_min_poc(u32 *q)
{
    static const u8 offs[7] = { 0x3c, 0x38, 0x34, 0x24, 0x20, 0x10, 0x0c };
    s32 cnt = (s32)q[0x2d9];
    if (cnt == 0) return 0;
    u8 *node = (u8 *)q[0];
    u8 *pic = node ? *(u8 **)(node + 0x50) : (u8 *)q[0x15];
    q[0x2d9] = (u32)(cnt - ((pic[0] == 3) ? 2 : 1));
    if (!node) return 0;

    node[0] = 0;
    q[0] = *(u32 *)(node + 0x54);
    s32 i;
    for (i = 0; i < 7; i++) {
        s32 *p = *(s32 **)(pic + offs[i]);
        if (p) (*p)--;
    }
    *(u32 *)(node + 0x50) = 0;
    if (node < (u8 *)q[0x2d7]) q[0x2d7] = (u32)node;
    q[0x2d8]--;
    return 1;
}

// @target 0x883735c8 0x1f0 avc_outq_pair_fields
u32 avc_outq_pair_fields(u8 *arr, u8 *pic)
{
    s32 i;
    if ((u8)(pic[0] - 1) < 2u) {
        u8 *p = arr;
        for (i = 0; i < 0x21; i++, p += 0x48) {
            if ((u8)(p[0] - 1) < 2u && *(u32 *)(p + 4) == *(u32 *)(pic + 4)) {
                avc_pic_merge_fields(p, pic);
                return 1;
            }
        }
    }
    for (i = 0; i < 0x21; i++) {
        u8 *dst = arr + i * 0x48;
        if (dst[0] == 0) {
            dst[0] = pic[0]; dst[1] = pic[1];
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
            *(s32 *)(arr + 0x948) += 1;
            return 1;
        }
    }
    return 0;
}

// @target 0x8837382c 0x120 avc_poc_init_sps
void avc_poc_init_sps(u8 *dpb, const u8 *sps, const u8 *vui)
{
    s32 mb_h = (2 - sps[0x41c]) * (*(const s32 *)(sps + 0x418) + 1);
    s32 mb_w = *(const s32 *)(sps + 0x414) + 1;
    float frame_bytes = (float)(u32)(mb_w * mb_h * 0x100) * g_avc_dpb_mb_factor;
    dpb[0x2074] = 0;
    *(u32 *)(dpb + 0x2080) = 0;
    s32 max_dpb = (s32)(g_avc_dpb_max_bytes / frame_bytes);
    if (max_dpb > 16) max_dpb = 16;
    if (max_dpb > (s32)dpb[0x206b]) max_dpb = (s32)dpb[0x206b];
    dpb[0x2068] = (u8)max_dpb;
    dpb[0x2069] = (u8)max_dpb;
    if (sps[0x432] != 0) dpb[0x2074] = vui[0x2c];

    if (dpb[0x206a] != 0) {
        if (dpb[0x206a] != dpb[0x2069] ||
            *(s32 *)(dpb + 0x206c) != mb_w ||
            *(s32 *)(dpb + 0x2070) != mb_h) {
            avc_pic_array_dtor(dpb);
        }
    }
    *(s32 *)(dpb + 0x206c) = mb_w;
    *(s32 *)(dpb + 0x2070) = mb_h;
    dpb[0x206a] = dpb[0x2069];
}

// @target 0x8837394c 0xe4 avc_outq_attach_sei
void avc_outq_attach_sei(u8 *dpb, u32 *sei_slot)
{
    avc_refptr_assign(dpb + 0x2064, sei_slot);
    u8 *sei = *sei_slot ? *(u8 **)(*sei_slot + 4) : 0;
    if (sei[0] & 4) *(u32 *)(dpb + 0x2080) = *(u32 *)(sei + 0x60);
    if (dpb[0x201c] == 0) {
        if ((sei[0] & 1) && *(s32 *)(dpb + 0x2084) == 0) {
            *(u32 *)(dpb + 0x2084) = 1;
            *(u32 *)(dpb + 0x207c) = 0;
            *(u32 *)(dpb + 0x2078) = 0;
        } else {
            if ((sei[0] & 2) && avc_has_sei_pic_timing() == 1) {
                *(s32 *)(dpb + 0x207c) = *(s32 *)(dpb + 0x2078) + *(s32 *)(sei + 0x18);
            }
            if (sei[0] & 1) {
                *(u32 *)(dpb + 0x2078) = *(u32 *)(dpb + 0x207c);
            }
        }
    }
}

// @target 0x88373a30 0x188 avc_outq_submit_pic
u32 avc_outq_submit_pic(u8 *dpb, u8 *pic)
{
    avc_pic_attach_sei(pic, dpb + 0x2064);
    u8 *dst = dpb + 0x201c;
    if (dst[0] == 0) {
        dst[0] = pic[0]; dst[1] = pic[1];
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
        return 1;
    }
    if ((u8)(pic[0] - 1) > 1u) return 0;
    return avc_pic_merge_fields(dst, pic) != 0;
}

// @target 0x88373bb8 0x3f4 avc_outq_bump_and_emit
s32 avc_outq_bump_and_emit(u32 *dpb, u8 *out, s32 mode)
{
    s32 *sei_slot = (s32 *)dpb[0x819];
    u8 *sei = 0;
    if (sei_slot) {
        sei = (u8 *)sei_slot[1];
        (*sei_slot)--;
    }
    dpb[0x819] = 0;

    if (mode == 1) {
        avc_pic_update_min_poc(dpb + 0x807, (s32)dpb[0x81f]);
    } else if (mode == 2) {
        *((u8 *)dpb + 0x2075) = 0;
    } else if (mode == 0) {
        if ((sei[0] & 2) && avc_has_sei_pic_timing() == 1) {
            avc_pic_update_min_poc(dpb + 0x807, (s32)dpb[0x81f] + *(s32 *)(sei + 0x1c));
        } else {
            *((u8 *)dpb + 0x2075) = 0;
        }
    }

    u8 *pending = (u8 *)(dpb + 0x807);
    if (avc_pic_is_referenced(pending)) {
        while (dpb[0x2d9] != 0) {
            u8 *node = (u8 *)dpb[0];
            u8 *pic = node ? *(u8 **)(node + 0x50) : (u8 *)dpb[0x15];
            if (pic[0x45] == 0) {
                avc_outq_append_desc(dpb, dpb, out);
            } else {
                pic[0x44] = 1;
                *(u32 *)(pic + 0x14) = 0;
                *(u32 *)(pic + 0x28) = 0;
                if (me_tail_fn_8de24(dpb + 0x52d, pic) == 1) {
                    dpb[0x806] += (pic[0] == 3) ? 2u : 1u;
                }
                avc_outq_find_min_poc(dpb);
            }
        }
    }

    u8 ptype = pending[0];
    if ((u8)(ptype - 1) < 2u) return 1;
    if (ptype != 0) {
        if (*((u8 *)dpb + 0x2062) != 0) {
            if ((s32)dpb[0x820] == 0) *((u8 *)dpb + 0x2063) = 1;
            if ((s32)dpb[0x820] >= 0) dpb[0x820]--;
        }
        u32 ins = (u32)me_tail_fn_8de24(dpb, pending);
        if (ins == 1) dpb[0x2d9] += (pending[0] == 3) ? 2u : 1u;
        if ((ins & 0xffu) == 0) return 0;
        if (!avc_outq_pair_fields((u8 *)(dpb + 0x2da), pending)) return 0;
        avc_pic_release_all_slots(pending);
    }

    if (*((u8 *)dpb + 0x2075) == 1) avc_outq_emit_single(dpb, out);
    else                           avc_outq_emit_ready(dpb, out);

    while ((s32)dpb[0x2d9] > (s32)((u32)(*((u8 *)dpb + 0x2068)) << 1)) {
        avc_outq_append_desc(dpb, dpb, out);
    }

    {
        s32 i;
        for (i = 0; i < 0x21; i++) {
            u8 *p = (u8 *)(dpb + 0x2da + i * 0x12);
            if (avc_pic_is_in_use(p)) {
                avc_pic_release_all_slots(p);
                dpb[0x52c]--;
            }
        }
    }

    u32 max_slots = *((u8 *)dpb + 0x2069);
    while ((s32)dpb[0x52c] > (s32)max_slots && (s32)dpb[0x2d9] > 0) {
        s32 i;
        avc_outq_append_desc(dpb, dpb, out);
        for (i = 0; i < 0x21; i++) {
            u8 *p = (u8 *)(dpb + 0x2da + i * 0x12);
            if (avc_pic_is_in_use(p)) {
                avc_pic_release_all_slots(p);
                dpb[0x52c]--;
            }
        }
        max_slots = *((u8 *)dpb + 0x2069);
    }

    if (*(s32 *)(out + 0x50c) != 0) *((u8 *)dpb + 0x2075) = 1;
    return (s32)dpb[0x52c] <= (s32)max_slots;
}

// @target 0x88373ff0 0xb8 avc_outq_emit_ready
void avc_outq_emit_ready(u32 *dpb, void *out)
{
    u32 *q = dpb + 0x52d;
    if (dpb[0x806] != 0) {
        u8 *node = (u8 *)q[0];
        u8 *pic = node ? *(u8 **)(node + 0x50) : (u8 *)q[0x15];
        if (pic[0x45] != 0) {
            if (*(u32 *)(pic + 0x40) <= dpb[0x81f]) {
                avc_outq_append_desc(dpb, q, out);
                return;
            }
        }
    }
    if (dpb[0x2d9] == 0) return;
    u8 *node = (u8 *)dpb[0];
    u8 *pic = node ? *(u8 **)(node + 0x50) : (u8 *)dpb[0x15];
    if (pic[0x45] == 0 || *(u32 *)(pic + 0x40) > dpb[0x81f]) return;
    avc_outq_append_desc(dpb, dpb, out);
}

// @target 0x883740a8 0xd0 avc_outq_drain_all
void avc_outq_drain_all(u8 *dpb, void *out)
{
    s32 i;
    while (*(s32 *)(dpb + 0x2018) != 0) {
        avc_outq_append_desc(dpb, (u32 *)(dpb + 0x14b4), out);
    }
    while (*(s32 *)(dpb + 0xb64) != 0) {
        avc_outq_append_desc(dpb, (u32 *)dpb, out);
    }
    for (i = 0; i < 0x21; i++) {
        u8 *p = dpb + 0xb68 + i * 0x48;
        if (avc_pic_is_in_use(p)) {
            avc_pic_release_all_slots(p);
            *(s32 *)(dpb + 0x14b0) -= 1;
        }
    }
}

// @target 0x883741e0 0x11c avc_outq_append_desc
void avc_outq_append_desc(void *dpb, u32 *q, void *out)
{
    u8 desc[0x30];
    u8 *node = (u8 *)q[0];
    u8 *pic = node ? *(u8 **)(node + 0x50) : (u8 *)q[0x15];
    (void)dpb;
    desc[0] = pic[0];
    desc[1] = (u8)(pic[0x47] != 0);
    *(s32 *)(desc + 4) = avc_pic_get_poc(pic);
    u32 *s38 = *(u32 **)(pic + 0x38);
    u32 *s3c = *(u32 **)(pic + 0x3c);
    *(u32 *)(desc + 8)   = s38 ? s38[1] : 0;
    *(u32 *)(desc + 0xc) = s3c ? s3c[1] : 0;
    avc_pic_fill_even_field_bufs(pic, desc + 0x10);
    avc_pic_fill_odd_field_bufs(pic, desc + 0x10);
    me_tail_fn_8e028(out, desc);
    avc_outq_find_min_poc(q);
}

// @target 0x883742fc 0x84 avc_outq_try_pair
s32 avc_outq_try_pair(u8 *dpb, u8 *pic)
{
    s32 ok = (s32)avc_outq_pair_fields(dpb + 0xb68, pic);
    s32 i;
    for (i = 0; i < 0x21; i++) {
        u8 *p = dpb + 0xb68 + i * 0x48;
        if (avc_pic_is_in_use(p)) {
            avc_pic_release_all_slots(p);
            *(s32 *)(dpb + 0x14b0) -= 1;
        }
    }
    return ok != 0;
}

// @target 0x88374518 0x98 avc_mmco_assign_lt
void avc_mmco_assign_lt(u32 *mmco, const u8 *op, u8 *pic)
{
    u32 lt_idx = *(const u32 *)(op + 0x0c);
    if (*(u8 *)(mmco + 1) != 0) {
        u8 *slot = (u8 *)avc_dpb_find_short_term((void *)mmco[0], *(u32 *)(pic + 4));
        if (slot) {
            avc_pic_merge_fields(slot + 4, pic);
            *(u32 *)(slot + 0x0c) = lt_idx;
            return;
        }
    }
    avc_dpb_unmark_long_term((u8 *)mmco[0], lt_idx, 3);
    *(u32 *)(pic + 8) = lt_idx;
    avc_dpb_add_ref_pic((u8 *)mmco[0], pic);
}

// @target 0x883745b0 0x100 avc_mmco_exec_list
u32 avc_mmco_exec_list(u8 *mmco, const u8 *ops, u8 *pic)
{
    u32 is_field = (u32)(pic[0] != 3);
    mmco[4] = (u8)is_field;
    *(u32 *)(mmco + 8) = (u32)((*(s32 *)(pic + 4) << is_field) + (s32)is_field);
    u32 mask = 0;
    while (*(const s32 *)ops != 0) {
        u32 op = ops[0];
        u32 fn_or_off = g_avc_mmco_pmf_tbl[op * 2];
        s32 delta_v   = (s32)g_avc_mmco_pmf_tbl[op * 2 + 1];
        u8 *adj = mmco + (delta_v >> 1);
        void (*fn)(void *, const void *, void *);
        if (delta_v & 1) {
            fn = *(void (**)(void *, const void *, void *))(*(u32 *)adj + fn_or_off);
        } else {
            fn = (void (*)(void *, const void *, void *))fn_or_off;
        }
        fn(adj, ops, pic);
        mask |= (1u << (op & 31u)) & 0xffu;
        ops += 0x14;
    }
    return mask;
}
