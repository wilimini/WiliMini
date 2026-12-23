#include "me_types.h"

extern void *me_cpp_new(u32 size);
extern void *me_cpp_new_array(u32 size);
extern void  me_cpp_delete(void *p);
extern void  me_cpp_delete_array(void *p);
extern void  avc_pool_dtor_d2(void *pool);
extern s32   avc_buf_acquire(void **slot, u32 pool_id);
extern void  avc_refptr_assign(void *dst, void *src);
extern void  me_tail_fn_8d62c(void *dpb);
extern void  avc_dpb_init_lists(void *lists);
extern void  avc_poc_init_sps(void *dpb, void *sps, void *vui);
extern void  avc_helper_7310c(void *lists, void *sps);
extern s32   avc_pic_alloc_top_fixed(void *pic);
extern s32   avc_pic_alloc_bot_fixed(void *pic);
extern s32   avc_pic_alloc_mbinfo(void *pic);
extern void *avc_dpb_find_short_term(void *lists, u32 frame_num);
extern void  avc_outq_attach_sei(void *dpb, void *out);
extern void  avc_pic_array_dtor(void *dpb);
extern void  avc_dpb_wrap_frame_nums(void *lists, void *sh, s32 poc);
extern u32   avc_pic_get_mbinfo_addr(void *pic);
extern void  avc_dpb_apply_mmco(void *lists, void *mmco, void *pic);
extern s32   avc_pic_get_poc(void *pic);
extern s32   avc_outq_submit_pic(void *dpb, void *pic);
extern void  avc_outq_drain_all(void *dpb, void *out);
extern u32   avc_outq_bump_and_emit(void *dpb, void *out, u32 mode);
extern void  avc_dpb_insert_with_evict(void *lists, void *pic);
extern s32   avc_outq_try_pair(void *dpb, void *pic);

extern void **g_avc_pool_mgr_pools;
extern u8     g_avc_refnode_free[];  /* @ 0x003d2f64 */
extern s32    g_avc_col_off_top;     /* @ 0x003d2f50 */
extern s32    g_avc_col_off_bot;     /* @ 0x003d2f54 */
extern void  *g_avc_poc0_vtable;     /* @ 0x003ce2d0 */
extern void  *g_avc_poc1_vtable;     /* @ 0x003ce2b4 */
extern void  *g_avc_poc2_vtable;     /* @ 0x003ce298 */

extern void avc_pool_ctor_c2(u32 *self, const u32 *desc);
extern void avc_pic_release_all_slots(u8 *pic);
extern u32  avc_pic_alloc_both_fields(u8 *pic);
extern u32  avc_dpb_store_picture(u8 *dpb, const u8 *sh);

// @target 0x8836e550 0xb0 avc_pool_mgr_ctor_c1
void avc_pool_mgr_ctor_c1(u32 *self, const s32 *table)
{
    u32 *arr = (u32 *)me_cpp_new_array(0x18);
    s32 i;
    *self = (u32)arr;
    for (i = 0; i < 6; i++) arr[i] = 0;
    while (table[0] != 6) {
        u32 *pool = (u32 *)me_cpp_new(0x1c);
        avc_pool_ctor_c2(pool, (const u32 *)table);
        ((u32 *)(*self))[table[0]] = (u32)pool;
        table += 5;
    }
}

// @target 0x8836e600 0xb0 avc_pool_mgr_ctor_c2
void avc_pool_mgr_ctor_c2(u32 *self, const s32 *table)
{
    avc_pool_mgr_ctor_c1(self, table);
}

// @target 0x8836e6b0 0x94 avc_pool_mgr_dtor
void avc_pool_mgr_dtor(u32 *self)
{
    s32 i;
    for (i = 0; i < 6; i++) {
        u32 *arr = (u32 *)(*self);
        if (arr[i] != 0) {
            avc_pool_dtor_d2((void *)arr[i]);
            me_cpp_delete((void *)arr[i]);
        }
    }
    if (*self != 0) me_cpp_delete_array((void *)(*self));
    g_avc_pool_mgr_pools = 0;
}

// @target 0x8836ea30 0x140 avc_pool_manager_init
s32 avc_pool_manager_init(const s32 *table)
{
    if (g_avc_pool_mgr_pools != 0) {
        avc_pool_mgr_dtor((u32 *)g_avc_pool_mgr_pools);
        me_cpp_delete(g_avc_pool_mgr_pools);
    }
    g_avc_pool_mgr_pools = 0;
    u32 *mgr = (u32 *)me_cpp_new(4);
    avc_pool_mgr_ctor_c1(mgr, table);
    g_avc_pool_mgr_pools = (void **)mgr;
    return mgr != 0;
}

// @target 0x8836eb70 0xac avc_pool_manager_destroy
void avc_pool_manager_destroy(void)
{
    if (g_avc_pool_mgr_pools != 0) {
        void *mgr = g_avc_pool_mgr_pools;
        avc_pool_mgr_dtor((u32 *)mgr);
        me_cpp_delete(mgr);
    }
    g_avc_pool_mgr_pools = 0;
}

// @target 0x8836ed60 0xcc avc_pool_ctor_c1
void avc_pool_ctor_c1(u32 *self, const u32 *desc)
{
    s32 i;
    self[0] = desc[0];
    self[1] = desc[1];
    self[2] = desc[2];
    self[3] = desc[3];
    self[4] = desc[4];
    *(u8 *)(self + 6) = 1;
    self[5] = (u32)me_cpp_new_array(self[3] << 2);
    for (i = 0; i < (s32)self[3]; i++) {
        u32 *slot = (u32 *)me_cpp_new(0x0c);
        slot[0] = 0;
        slot[1] = self[1] + self[2] * (u32)i;
        slot[2] = (u32)i;
        ((u32 **)self[5])[i] = slot;
    }
}

// @target 0x8836ee2c 0xcc avc_pool_ctor_c2
void avc_pool_ctor_c2(u32 *self, const u32 *desc)
{
    avc_pool_ctor_c1(self, desc);
}

// @target 0x8836f010 0x88 avc_pool_count_free
void avc_pool_count_free(u8 *pool, u32 *out)
{
    u32 **slots = *(u32 ***)(pool + 0x14);
    s32 n = *(s32 *)(pool + 0x0c);
    s32 i;
    out[0] = slots[0][1];
    for (i = 0; i < n && i < 8; i++) out[i + 1] = slots[i][0];
    for (; i < 8; i++) out[i + 1] = 0xffffffffu;
}

// @target 0x8836f098 0x50 avc_pool_alloc_free_slot
s32 *avc_pool_alloc_free_slot(u8 *pool)
{
    s32 n = *(s32 *)(pool + 0x0c);
    s32 **slots = *(s32 ***)(pool + 0x14);
    s32 i;
    for (i = 0; i < n; i++) {
        if (slots[i][0] == 0) {
            slots[i][0]++;
            return slots[i];
        }
    }
    return 0;
}

// @target 0x8836f0e8 0x5c avc_pool_alloc_slot_by_idx
s32 *avc_pool_alloc_slot_by_idx(u8 *pool, u32 idx)
{
    s32 n = *(s32 *)(pool + 0x0c);
    s32 **slots = *(s32 ***)(pool + 0x14);
    u32 i;
    for (i = idx & 0xffu; (s32)i < n; i += 2) {
        if (slots[i][0] == 0) {
            slots[i][0]++;
            return slots[i];
        }
    }
    return 0;
}

// @target 0x8836f144 0xf4 avc_pool_remap_slots
void avc_pool_remap_slots(u8 *pool, u32 min_addr, u32 new_base, u32 stride)
{
    s32 n = *(s32 *)(pool + 0x0c);
    u32 **slots = *(u32 ***)(pool + 0x14);
    s32 i = 0;
    while (i < n && slots[i][1] <= min_addr) i++;
    for (; i < n; i++) {
        if (slots[i] != 0) me_cpp_delete(slots[i]);
        u32 *slot = (u32 *)me_cpp_new(0x0c);
        slot[0] = 0;
        slot[1] = new_base;
        slot[2] = (u32)i;
        new_base += stride;
        slots[i] = slot;
    }
}

// @target 0x8836f238 0x30 avc_pool_is_all_free
s32 avc_pool_is_all_free(u8 *pool)
{
    s32 n = *(s32 *)(pool + 0x0c);
    s32 **slots = *(s32 ***)(pool + 0x14);
    s32 sum = 0, i;
    for (i = 0; i < n; i++) sum += slots[i][0];
    return sum == 0;
}

// @target 0x8836f268 0x4c avc_pic_alloc_frame_slots
s32 avc_pic_alloc_frame_slots(void **slots)
{
    if (!avc_buf_acquire(&slots[0], 2)) return 0;
    return avc_buf_acquire(&slots[1], 3) != 0;
}

// @target 0x8836f36c 0x88 avc_pic_is_in_use
s32 avc_pic_is_in_use(u8 *pic)
{
    u8 type = pic[0];
    if (type == 2) {
        s32 *p = *(s32 **)(pic + 0x20);
        return p && (*p == 1);
    }
    if (type == 1 || type == 4) {
        s32 *p = *(s32 **)(pic + 0x0c);
        return p && (*p == 1);
    }
    s32 *p0 = *(s32 **)(pic + 0x0c);
    s32 *p1 = *(s32 **)(pic + 0x20);
    return (p0 && *p0 == 1) && (p1 && *p1 == 1);
}

// @target 0x8836f3f4 0xd0 avc_pic_release_all_slots
void avc_pic_release_all_slots(u8 *pic)
{
    static const u8 offs[7] = { 0x0c, 0x10, 0x20, 0x24, 0x34, 0x38, 0x3c };
    s32 i;
    for (i = 0; i < 7; i++) {
        s32 **pp = (s32 **)(pic + offs[i]);
        if (*pp) (**pp)--;
        *pp = 0;
    }
    *(u32 *)(pic + 8) = 0xffffffffu;
    pic[0x47] = 0;
    pic[0] = 0;
    *(u32 *)(pic + 4) = 0;
    pic[0x44] = 0; pic[0x45] = 0; pic[0x46] = 0;
}

// @target 0x8836f60c 0x118 avc_pic_merge_fields
u32 avc_pic_merge_fields(u8 *dst, u8 *src)
{
    dst[0x46] |= src[0x46];
    if (dst[0] == 1 && src[0] == 2) {
        dst[0] = 3;
        avc_refptr_assign(dst + 0x20, src + 0x20);
        avc_refptr_assign(dst + 0x24, src + 0x24);
        *(u32 *)(dst + 0x28) = *(u32 *)(src + 0x28);
        *(u32 *)(dst + 0x2c) = *(u32 *)(src + 0x2c);
        dst[0x30] = src[0x30];
        avc_refptr_assign(dst + 0x3c, src + 0x3c);
        return 1;
    }
    if (dst[0] == 2 && src[0] == 1) {
        dst[0] = 3;
        avc_refptr_assign(dst + 0x0c, src + 0x0c);
        avc_refptr_assign(dst + 0x10, src + 0x10);
        *(u32 *)(dst + 0x14) = *(u32 *)(src + 0x14);
        *(u32 *)(dst + 0x18) = *(u32 *)(src + 0x18);
        dst[0x1c] = src[0x1c];
        avc_refptr_assign(dst + 0x38, src + 0x38);
        return 1;
    }
    return 0;
}

// @target 0x8836f79c 0xac avc_pic_alloc_both_fields
u32 avc_pic_alloc_both_fields(u8 *pic)
{
    pic[0] = 3;
    if (!avc_buf_acquire((void **)(pic + 0x0c), 2)) return 0;
    if (!avc_buf_acquire((void **)(pic + 0x10), 3)) return 0;
    if (!avc_buf_acquire((void **)(pic + 0x20), 2)) return 0;
    if (!avc_buf_acquire((void **)(pic + 0x24), 3)) return 0;
    return (u32)avc_buf_acquire((void **)(pic + 0x34), 4) & 0xffu;
}

// @target 0x8836fdd4 0xc4 avc_dpb_ctor
void avc_dpb_ctor(u8 *dpb)
{
    s32 i;
    me_tail_fn_8d62c(dpb);
    avc_dpb_init_lists(dpb + 0x2088);
    dpb[0x822c] = 0;
    *(u32 *)(dpb + 0x8234) = 0xffffffffu;
    *(u32 *)(dpb + 0x8240) = 0;
    *(u32 *)(dpb + 0x8244) = 0xffffffffu;
    *(u32 *)(dpb + 0x8254) = 0;
    *(u32 *)(dpb + 0x8258) = 0xffffffffu;
    *(u32 *)(dpb + 0x8238) = 0;
    *(u32 *)(dpb + 0x823c) = 0;
    dpb[0x8248] = 0;
    *(u32 *)(dpb + 0x824c) = 0;
    *(u32 *)(dpb + 0x8250) = 0;
    dpb[0x825c] = 0;
    dpb[0x8273] = 0; dpb[0x8270] = 0; dpb[0x8271] = 0; dpb[0x8272] = 0;
    *(u32 *)(dpb + 0x8260) = 0;
    *(u32 *)(dpb + 0x8264) = 0;
    *(u32 *)(dpb + 0x8268) = 0;
    *(u32 *)(dpb + 0x8278) = 0;
    dpb[0x828d] = 0;
    *(u32 *)(dpb + 0x8284) = 0;
    for (i = 0; i < 64; i++) g_avc_refnode_free[i * 16] = 1;
}

// @target 0x8836fe98 0x17c avc_dpb_reset_on_sps_or_idr
void avc_dpb_reset_on_sps_or_idr(u8 *dpb, u8 *sps, void *vui)
{
    u32 *old_poc = *(u32 **)(dpb + 0x8278);
    if (old_poc) {
        void (*dtor)(void *) = *(void (**)(void *))(*old_poc);
        dtor(old_poc);
    }
    u8 poc_type = sps[8];
    s32 max_fn = 1 << ((sps[7] + 4) & 31);
    u32 *poc_obj = (u32 *)(dpb + 0x8290);
    if (poc_type == 0) {
        poc_obj[0] = (u32)&g_avc_poc0_vtable;
        poc_obj[1] = 1u << ((sps[9] + 4) & 31);
        poc_obj[4] = 0; poc_obj[5] = 0;
        poc_obj[6] = (u32)sps;
        poc_obj[7] = 0; poc_obj[8] = 0;
        *(u8 *)(poc_obj + 9) = 0;
        *(u32 **)(dpb + 0x8278) = poc_obj;
    } else if (poc_type == 1 || poc_type == 2) {
        poc_obj[0] = (poc_type == 1) ? (u32)&g_avc_poc1_vtable : (u32)&g_avc_poc2_vtable;
        poc_obj[1] = (u32)max_fn;
        poc_obj[4] = 0; poc_obj[5] = 0;
        poc_obj[6] = (u32)sps;
        *(u32 **)(dpb + 0x8278) = poc_obj;
    }
    dpb[0x827c] = sps[0x431];
    dpb[0x827d] = sps[0x41d];
    *(s32 *)(dpb + 0x8280) = max_fn;
    avc_poc_init_sps(dpb, sps, vui);
    avc_helper_7310c(dpb + 0x2088, sps);
    dpb[0x828d] = 1;
}

// @target 0x88370014 0x2ac avc_dpb_begin_picture
s32 avc_dpb_begin_picture(u8 *dpb, const u8 *sh, u32 nal_ref_idc, u32 nal_unit_type, void *out)
{
    u32 ntype = nal_unit_type & 0xffu;
    u32 frame_num = *(const u32 *)(sh + 8);
    if (ntype == 5) {
        *(u32 *)(dpb + 0x8284) = 0;
    } else if (dpb[0x827c] == 1) {
        u32 prev_fn = *(u32 *)(dpb + 0x8284);
        if (frame_num != prev_fn &&
            frame_num != (u32)((s32)(prev_fn + 1) % *(s32 *)(dpb + 0x8280))) {
            if (!avc_dpb_store_picture(dpb, sh)) return 0;
        }
    }
    {
        u32 *poc_obj = *(u32 **)(dpb + 0x8278);
        void (*calc_poc)(void *, const void *, u32, u32) =
            *(void (**)(void *, const void *, u32, u32))(*poc_obj + 8);
        calc_poc(poc_obj, sh, ntype, nal_ref_idc & 0xffu);
    }
    dpb[0x8274] = (u8)nal_ref_idc;
    *(u32 *)(dpb + 0x8288) = frame_num;
    dpb[0x828c] = sh[4];

    if (sh[0x0c] == 0) {
        if (!avc_pic_alloc_both_fields(dpb + 0x822c)) return 0;
        u32 *poc_obj = *(u32 **)(dpb + 0x8278);
        *(u32 *)(dpb + 0x8240) = poc_obj[2];
        *(u32 *)(dpb + 0x8254) = poc_obj[3];
        dpb[0x8270] = 1;
        dpb[0x8248] = (u8)(ntype == 5);
        dpb[0x825c] = 0;
        dpb[0x822d] = dpb[0x827d] ? 2 : 1;
    } else {
        s32 ok;
        u32 *poc_obj = *(u32 **)(dpb + 0x8278);
        if (sh[0x0d] == 0) {
            ok = avc_pic_alloc_top_fixed(dpb + 0x822c);
            dpb[0x8270] = 1;
            *(u32 *)(dpb + 0x8240) = poc_obj[2];
            dpb[0x8248] = (u8)(ntype == 5);
            dpb[0x825c] = 0;
            *(u32 *)(dpb + 0x8254) = 0;
        } else {
            ok = avc_pic_alloc_bot_fixed(dpb + 0x822c);
            dpb[0x825c] = (u8)(ntype == 5);
            *(u32 *)(dpb + 0x8254) = poc_obj[3];
            dpb[0x8270] = 1;
            *(u32 *)(dpb + 0x8240) = 0;
            dpb[0x8248] = 0;
        }
        if (!ok) return 0;
        dpb[0x822d] = 0;
        u8 *pair = (u8 *)avc_dpb_find_short_term(dpb + 0x2088, frame_num);
        if (!pair) {
            if (!(avc_buf_acquire((void **)(dpb + 0x8260), 4) & 0xff)) return 0;
        } else {
            avc_refptr_assign(dpb + 0x8260, pair + 0x38);
        }
    }
    *(u32 *)(dpb + 0x8230) = frame_num;
    dpb[0x8272] |= dpb[0x8274];
    avc_outq_attach_sei(dpb, out);
    if (ntype == 5 && sh[0x23c] != 0) {
        avc_pic_array_dtor(dpb);
    }
    if (dpb[0x8274] != 0) {
        *(u32 *)(dpb + 0x8284) = *(u32 *)(dpb + 0x8288);
    }
    return 1;
}

// @target 0x883702c0 0x64 avc_dpb_prepare_slice
void avc_dpb_prepare_slice(u8 *dpb, const u8 *sh)
{
    s32 *poc_obj = *(s32 **)(dpb + 0x8278);
    s32 poc;
    if (sh[0x0c] == 0) {
        poc = (poc_obj[3] < poc_obj[2]) ? poc_obj[3] : poc_obj[2];
    } else if (sh[0x0d] == 0) {
        poc = poc_obj[2];
    } else {
        poc = poc_obj[3];
    }
    avc_dpb_wrap_frame_nums(dpb + 0x2088, (void *)sh, poc);
}

// @target 0x88370324 0x64 avc_dpb_get_cur_mbinfo_addr
u32 avc_dpb_get_cur_mbinfo_addr(u8 *dpb)
{
    u8 t = dpb[0x822c];
    if (t == 2) return avc_pic_get_mbinfo_addr(dpb + 0x822c);
    if (t == 1 || t == 3) {
        u32 *p = *(u32 **)(dpb + 0x8260);
        return p ? p[1] : 0;
    }
    return 0;
}

// @target 0x88370388 0x70 avc_dpb_get_cur_col_addr
s32 avc_dpb_get_cur_col_addr(u8 *dpb)
{
    u8 t = dpb[0x822c];
    u32 *p = *(u32 **)(dpb + 0x8260);
    s32 base = p ? (s32)p[1] : 0;
    if (t == 2) return base + g_avc_col_off_bot;
    if (t == 1 || t == 3) return base + g_avc_col_off_top;
    return 0;
}

// @target 0x8837043c 0x16c avc_dpb_finish_picture
u32 avc_dpb_finish_picture(u8 *dpb, void *mmco, void *out, u32 mode)
{
    if (dpb[0x8274] == 0) {
        s32 *p = *(s32 **)(dpb + 0x8260);
        if (p) (*p)--;
        *(u32 *)(dpb + 0x8260) = 0;
    } else {
        avc_dpb_apply_mmco(dpb + 0x2088, mmco, dpb + 0x822c);
    }
    if (dpb[0x8228] & 0x20) {
        *(u32 *)(dpb + 0x8230) = 0;
        s32 poc = avc_pic_get_poc(dpb + 0x822c);
        s32 *poc_obj = *(s32 **)(dpb + 0x8278);
        dpb[0x8270] = 1;
        *(s32 *)(dpb + 0x8240) = poc_obj[2] - poc;
        *(s32 *)(dpb + 0x8254) = poc_obj[3] - poc;
    }
    if (!avc_outq_submit_pic(dpb, dpb + 0x822c)) return 0;
    avc_pic_release_all_slots(dpb + 0x822c);
    if (dpb[0x8228] & 0x20) {
        u32 *poc_obj = *(u32 **)(dpb + 0x8278);
        void (*rst)(void *) = *(void (**)(void *))(*poc_obj + 0x0c);
        rst(poc_obj);
        *(u32 *)(dpb + 0x8284) = 0;
        avc_outq_drain_all(dpb, out);
    }
    return avc_outq_bump_and_emit(dpb, out, mode);
}

// @target 0x883705f4 0x2cc avc_dpb_store_picture
u32 avc_dpb_store_picture(u8 *dpb, const u8 *sh)
{
    s32 max_fn = *(s32 *)(dpb + 0x8280);
    s32 fn = (*(s32 *)(dpb + 0x8284) + 1) % max_fn;
    s32 target_fn = *(const s32 *)(sh + 8);
    while (fn != target_fn) {
        u8 gap_pic[0x48];
        s32 i;
        for (i = 0; i < 0x48; i++) gap_pic[i] = 0;
        *(u32 *)(gap_pic + 0x08) = 0xffffffffu;
        *(u32 *)(gap_pic + 0x18) = 0xffffffffu;
        *(u32 *)(gap_pic + 0x2c) = 0xffffffffu;
        if (!avc_pic_alloc_mbinfo(gap_pic)) {
            avc_pic_release_all_slots(gap_pic);
            return 0;
        }
        u32 *poc_obj = *(u32 **)(dpb + 0x8278);
        s32 (*has_gap)(void *) = *(s32 (**)(void *))(*poc_obj + 0x10);
        if (has_gap(poc_obj)) {
            u8 fake_sh[0x24];
            for (i = 0; i < 0x24; i++) fake_sh[i] = 0;
            *(s32 *)(fake_sh + 8) = fn;
            void (*calc_poc)(void *, void *, u32, u32) =
                *(void (**)(void *, void *, u32, u32))(*poc_obj + 8);
            calc_poc(poc_obj, fake_sh, 1, 1);
            *(u32 *)(gap_pic + 0x14) = poc_obj[2];
            *(u32 *)(gap_pic + 0x28) = poc_obj[3];
            gap_pic[0x44] = 1;
        }
        *(s32 *)(gap_pic + 4) = fn;
        avc_dpb_insert_with_evict(dpb + 0x2088, gap_pic);
        avc_outq_try_pair(dpb, gap_pic);
        avc_pic_release_all_slots(gap_pic);
        fn = (fn + 1) % max_fn;
    }
    return 1;
}
