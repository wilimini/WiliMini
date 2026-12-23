#include "me_types.h"

extern void *me_heap_alloc(u32 size);
extern int   me_heap_free(void *ptr);

extern void src_zero_s16(void *dst, u32 val, u32 count); /* @ 0x88379f3c */
extern void *src_init_sub_a(void **p_mem, u32 *p_scratch, u32 nch); /* @ 0x88379888 */
extern void  src_apply_params(void *st, u16 *p0, void *p1); /* @ 0x88379124 */
extern void  src_run_sub_b(u32 *st, void *in_ptrs, void *out_ptrs, void *tmp, u32 nsamples); /* @ 0x88379374 */
extern void  src_clear_sub_a(void *st); /* @ 0x88379a48 */
extern void  src_run_sub_a_ch(u32 *st, u32 ch, void *in_p, void *out_ptrs, void *tmp, u32 nsamples); /* @ 0x88379aa4 */
extern void  src_update_ch_param(u16 *hdr, void *in_p, void *dst_p); /* @ 0x8837a758 */

typedef struct SrcGlobal {
    s32  nsamples;
    void *state;
    u32  stack_bytes;
} SrcGlobal;

extern SrcGlobal *g_src_ctx; /* @ 0x003d3358 */

void src_calc_sizes(u32 *out3, u32 nch, u32 nsamples);
void *src_init_state(void **p_mem, u32 *p_scratch, u32 nch);
void src_process_channels(u32 *st, void *in_ptrs, void **out_ptrs, void *tmp, u32 nsamples);
void src_interleave_stereo(const u16 *left, const u16 *right, u16 *out, u32 count);
void src_calc_sub_a_sizes(u32 *out3, u32 nch, u32 nsamples);
void src_calc_sub_b_sizes(u32 *out3, u32 nch, u32 nsamples);
void *src_init_sub_b(void **p_mem, u32 *p_scratch, u32 nch);
void src_process_sub_a(u32 *st, void **in_ptrs, void *out_ptrs, void *tmp, u32 nsamples);

// @target 0x88378cac 0xb4 me_cmd_src_open
int me_cmd_src_open(u32 nch, s32 nsamples)
{
    u32 sizes[3];
    src_calc_sizes(sizes, nch, (u32)nsamples);
    SrcGlobal *g = (SrcGlobal *)me_heap_alloc(sizes[0] + sizes[1] + 12u);
    g_src_ctx = g;
    if (g != NULL) {
        void *mem = (void *)(g + 1);
        u32 scratch = (u32)mem + sizes[0];
        g->nsamples = nsamples;
        g->stack_bytes = sizes[2] + (u32)(nsamples * 4);
        g->state = src_init_state(&mem, &scratch, nch);
    }
    return (g == NULL);
}

// @target 0x88378d60 0xd4 me_cmd_src_process
void me_cmd_src_process(void **params, void *in_ptrs, u16 *out_pcm)
{
    SrcGlobal *g = g_src_ctx;
    u32 n = (u32)g->nsamples;
    u8 *buf = (u8 *)__builtin_alloca((g->stack_bytes + 15u) & ~15u);
    void *lr[2];
    lr[0] = buf;
    lr[1] = buf + n * 2u;
    void *tmp = buf + n * 4u;

    src_apply_params(g->state, (u16 *)params[0], params[1]);
    src_process_channels((u32 *)g->state, in_ptrs, lr, tmp, n);
    src_interleave_stereo((const u16 *)lr[0], (const u16 *)lr[1], out_pcm, n);
}

// @target 0x88378e34 0x30 me_cmd_src_close
void me_cmd_src_close(void)
{
    me_heap_free(g_src_ctx);
    g_src_ctx = NULL;
}

// @target 0x88378e64 0x9c src_interleave_stereo
void src_interleave_stereo(const u16 *left, const u16 *right, u16 *out, u32 count)
{
    if ((count & 3u) == 0) {
        while (count != 0) {
            out[0] = left[0]; out[1] = right[0];
            out[2] = left[1]; out[3] = right[1];
            out[4] = left[2]; out[5] = right[2];
            out[6] = left[3]; out[7] = right[3];
            left += 4;
            right += 4;
            out += 8;
            count -= 4;
        }
    } else {
        while (count != 0) {
            out[0] = *left++;
            out[1] = *right++;
            out += 2;
            count--;
        }
    }
}

// @target 0x88378fec 0x98 src_calc_sizes
void src_calc_sizes(u32 *out3, u32 nch, u32 nsamples)
{
    u32 sa[3], sb[3];
    src_calc_sub_a_sizes(sa, nch, nsamples);
    src_calc_sub_b_sizes(sb, nch, nsamples);
    out3[2] = (sb[2] < sa[2]) ? sa[2] : sb[2];
    out3[0] = sa[0] + nch * 0x18u + 0x24u + sb[0];
    out3[1] = sa[1] + sb[1];
}

// @target 0x88379084 0xa0 src_process_channels
void src_process_channels(u32 *st, void *in_ptrs, void **out_ptrs, void *tmp, u32 nsamples)
{
    src_zero_s16(out_ptrs[0], 0, nsamples);
    src_zero_s16(out_ptrs[1], 0, nsamples);
    src_process_sub_a((u32 *)st[1], (void **)in_ptrs, out_ptrs, tmp, nsamples);
    src_run_sub_b((u32 *)st[5], in_ptrs, out_ptrs, tmp, nsamples);
}

// @target 0x883792e8 0x68 src_init_sub_b
void *src_init_sub_b(void **p_mem, u32 *p_scratch, u32 nch)
{
    u32 *st = (u32 *)*p_mem;
    *p_mem = (void *)(st + 10 + nch * 2u);
    st[3] = (u32)(st + 10);
    u32 i;
    for (i = 0; i < nch; i++) {
        *(u16 *)(st + 11 + i * 2u) = 0;
    }
    u32 sc = *p_scratch;
    st[0] = nch;
    *p_scratch = sc + 0xc90u;
    st[7] = sc + 200u;
    st[9] = sc + 0x6acu;
    st[5] = sc;
    return st;
}

// @target 0x88379350 0x24 src_calc_sub_b_sizes
void src_calc_sub_b_sizes(u32 *out3, u32 nch, u32 nsamples)
{
    out3[2] = nsamples * 4u + 0x5e4u;
    out3[0] = nch * 8u + 0x28u;
    out3[1] = 0xc90u;
}

// @target 0x883795c8 0x5c src_clear_sub_b
void src_clear_sub_b(u32 *st)
{
    src_zero_s16((void *)st[5], 0, 100);
    src_zero_s16((void *)st[7], 0, 0x2f2);
    src_zero_s16((void *)st[9], 0, 0x2f2);
    st[8] = 0;
    st[4] = 0;
    st[6] = 0;
}

// @target 0x88379624 0xb0 src_update_sub_b
void src_update_sub_b(u32 *st, u16 *hdr, u8 *in_params)
{
    u16 h1 = hdr[1];
    u16 flags = 0;
    if ((s16)h1 < 0) {
        flags = 0x8000u;
        *(u16 *)(st + 1) = hdr[0];
    }
    if ((h1 & 0x4000u) != 0) {
        flags |= 0x4000u;
    }
    *(u16 *)((u8 *)st + 6) = flags;
    u32 i;
    for (i = 0; i < st[0]; i++) {
        src_update_ch_param(hdr, in_params + i * 8u, (u8 *)st[3] + i * 8u);
    }
}

// @target 0x8837994c 0x3c src_calc_sub_a_sizes
void src_calc_sub_a_sizes(u32 *out3, u32 nch, u32 nsamples)
{
    out3[2] = nsamples * 6u + 0x70u;
    out3[0] = nch * 0x24u + 0x10u;
    out3[1] = nch * 0x13cu;
}

// @target 0x88379988 0xc0 src_process_sub_a
void src_process_sub_a(u32 *st, void **in_ptrs, void *out_ptrs, void *tmp, u32 nsamples)
{
    if ((st[1] & 1u) != 0) {
        if ((*(u16 *)((u8 *)st + 6) & 0x4000u) != 0) {
            src_clear_sub_a(st);
        }
        u32 i;
        for (i = 0; i < st[0]; i++) {
            src_run_sub_a_ch(st, i, in_ptrs[i], out_ptrs, tmp, nsamples);
        }
    }
}
