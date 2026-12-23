#include "me_types.h"

typedef struct AvcDpbSizeOut {
    u32 total_bytes;
    u32 split_flag;
} AvcDpbSizeOut;

extern void avc_get_edram_req(u32 *edram_req);
extern void *avc_claim_global_ctx(void *ctx_mem);
extern int  avc_ctx_init(void *ctx, u32 edram_base);
extern void avc_ctx_destroy(void *ctx);
extern void avc_pool_manager_destroy(void);
extern int  avc_au_addr_ok(void *ctx, u32 phys_addr);
extern int  avc_decode_au_dispatch(void *ctx, u32 phys_addr, u32 au_size);
extern int  avc_collect_output_pictures(void *ctx, void *info, void *frames, u32 mode);
extern void avc_flush_output(void *ctx, void *info, void *frames);
extern int  avc_alloc_dpb_edram(void *ctx, AvcDpbSizeOut *size_out, u32 w, u32 h, u32 max_refs, u32 mode);
extern int  avc_set_mbinfo_buf(void *ctx, u32 a, u32 buf, u32 w, u32 h);
extern int  avc_copy_sei_info(void *ctx, void *out_a4);
extern int  avc_get_crop_rect(void *ctx, void *out_10);
extern int  avc_get_last_error(void);
extern int  avc_get_pool_stats(void *ctx);
extern int  avc_stub_return_zero(void);
extern void avc_set_option(void *ctx, u32 val);
extern void avc_dpb_ctor(void *dpb);
extern void avc_ctx_hook_nop(void);

int avc_ctx_is_valid(void *ctx);

// @target 0x88365508 0x20 me_cmd_000
u32 me_cmd_000(u32 *edram_req)
{
    avc_get_edram_req(edram_req);
    return 0x8344u;
}

// @target 0x88365528 0xa4 me_cmd_001
int me_cmd_001(void **out_ctx, void *ctx_mem, u32 edram_base)
{
    if ((edram_base & 0x3fffffu) != 0) {
        return -6;
    }
    if (avc_ctx_is_valid(ctx_mem) != 0) {
        return -4;
    }
    void *ctx = avc_claim_global_ctx(ctx_mem);
    if (ctx == NULL) {
        return -8;
    }
    if (avc_ctx_init(ctx, edram_base) == 0) {
        avc_ctx_destroy(ctx);
        return -8;
    }
    *out_ctx = ctx;
    return 1;
}

// @target 0x883655cc 0x114 avc_decode_frame
int avc_decode_frame(void *ctx, u32 au_addr, u32 au_size, void *info,
                     void *frames, void *out, u32 mode)
{
    if ((au_addr & 0x1ffu) != 0) {
        return -6;
    }
    if (au_size >= 0x80000u) {
        return -5;
    }
    if (mode >= 3u) {
        return -2;
    }
    if (avc_ctx_is_valid(ctx) == 0) {
        return -4;
    }
    u32 phys = au_addr & 0x0fffffffu;
    if (avc_au_addr_ok(ctx, phys) == 0) {
        return -6;
    }
    *(u32 *)((u8 *)info + 0x24) = 0;
    int r = avc_decode_au_dispatch(ctx, phys, au_size);
    if (r == 1) {
        if (avc_collect_output_pictures(ctx, info, frames, mode) == 0) {
            return -8;
        }
    }
    return r;
}

// @target 0x883656e0 0x60 me_cmd_003
int me_cmd_003(void *ctx, void *info, void *frames)
{
    if (avc_ctx_is_valid(ctx) == 0) {
        return -4;
    }
    *(u32 *)((u8 *)info + 0x24) = 0;
    avc_flush_output(ctx, info, frames);
    return 1;
}

// @target 0x88365740 0x48 avc_delete
int avc_delete(void *ctx)
{
    if (avc_ctx_is_valid(ctx) == 0) {
        return -4;
    }
    avc_ctx_destroy(ctx);
    avc_pool_manager_destroy();
    return 1;
}

// @target 0x88365788 0xa4 avc_set_dpb_size
int avc_set_dpb_size(void *ctx, AvcDpbSizeOut *size_out, u32 width, u32 height,
                     u32 max_refs, u32 mode)
{
    if (avc_ctx_is_valid(ctx) == 0) {
        return -4;
    }
    if (mode != 0u && mode != 3u) {
        return -2;
    }
    return avc_alloc_dpb_edram(ctx, size_out, width, height, max_refs, mode);
}

// @target 0x8836582c 0x28 avc_mbinfo_size
u32 avc_mbinfo_size(u32 width, u32 height)
{
    u32 mbs = (width >> 4) * (height >> 4);
    if (mbs < 1350u) {
        mbs <<= 1;
    }
    return mbs * 0xa0u;
}

// @target 0x88365854 0x7c avc_set_mbinfo_buf_checked
int avc_set_mbinfo_buf_checked(void *ctx, u32 a, u32 buf, u32 width, u32 height)
{
    if (avc_ctx_is_valid(ctx) == 0) {
        return -4;
    }
    return avc_set_mbinfo_buf(ctx, a, buf, width, height);
}

// @target 0x883658fc 0x0c me_cmd_006
void me_cmd_006(u32 *out)
{
    *out = 0xd4u;
}

// @target 0x88365908 0x4c me_cmd_009
int me_cmd_009(void *ctx, void *out_a4)
{
    if (avc_ctx_is_valid(ctx) == 0) {
        return -4;
    }
    return avc_copy_sei_info(ctx, out_a4);
}

// @target 0x88365954 0x4c me_cmd_00a
int me_cmd_00a(void *ctx, void *out_10)
{
    if (avc_ctx_is_valid(ctx) == 0) {
        return -4;
    }
    return avc_get_crop_rect(ctx, out_10);
}

// @target 0x883659a0 0x1c avc_api_get_last_error
int avc_api_get_last_error(void)
{
    return avc_get_last_error();
}

// @target 0x883659bc 0x1c avc_api_get_pool_stats
int avc_api_get_pool_stats(void *ctx)
{
    return avc_get_pool_stats(ctx);
}

// @target 0x883659d8 0x1c avc_api_stub_zero
int avc_api_stub_zero(void)
{
    return avc_stub_return_zero();
}

// @target 0x883659f4 0x1c me_cmd_00b
void me_cmd_00b(void *ctx, u32 value)
{
    avc_set_option(ctx, value);
}

// @target 0x88365a10 0x18 avc_ctx_is_valid
int avc_ctx_is_valid(void *ctx)
{
    return *(u32 *)ctx == 0x00dec264u;
}

// @target 0x88365a94 0x6c avc_ctx_construct
void avc_ctx_construct(u32 *ctx)
{
    ctx[0] = 0x00dec264u;
    avc_dpb_ctor(ctx + 1);
    ctx[0x20c4] = 0x0002b400u;
    *(u8 *)(ctx + 0x20c5) = 3;
    ctx[0x20c6] = ~0u;
    ctx[0x20c7] = 0;
    ctx[0x20c0] = 0;
    ctx[0x20c1] = 3;
    ctx[0x20c2] = 0;
    avc_ctx_hook_nop();
}
