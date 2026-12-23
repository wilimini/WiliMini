#include "me_types.h"

extern void *me_heap_alloc(u32 size);
extern int me_heap_free(void *ptr);
extern void me_dcache_wb_inv_range(void *addr, u32 size); /* @ 0x8838bc38 */
extern void me_dcache_inv_range(void *addr, u32 size);    /* @ 0x8838bcbc */

extern int atrac3_decode_frame(void *in_buf, void *out_buf, u32 *consumed, u32 *out_samples, void *ctx); /* @ 0x883346a8 */

extern int me_clk_enable_bit6(void);
extern int me_clk_disable_bit6(void);
extern int atrac3plus_parse_hdr(void *in_buf, u32 *p40, u32 *p44, void *ctx); /* @ 0x88339f28 */
extern int atrac3plus_check_cfg(u32 *p52, u32 *p60, u32 *p64, u32 *p40);       /* @ 0x88338ec0 */
extern int atrac3plus_apply_cfg(u32 a0, u32 a1, u32 a2, void *ctx);           /* @ 0x88338ef0 */
extern int atrac3plus_set_sub(u32 *p44, void *ctx);                           /* @ 0x88339ddc */
extern int atrac3plus_decode_frame(void *in_buf, void *out_buf, u32 *consumed, u32 *out_samples, u32 mode, void *ctx); /* @ 0x883399b8 */

extern int mp3_check_buf(u32 in_len, void *ctx);                              /* @ 0x88346758 */
extern int mp3_parse_hdr(void *in_buf, u32 *bit_off, void *hdr_out, void *ctx); /* @ 0x88346258 */
extern int mp3_decode_frame(void *in_buf, void *out_buf, u32 *p48, u32 *p52, u32 *consumed, u32 *out_samples, void *ctx); /* @ 0x88346988 */
extern void mp3_handle_err8(void *hdr, u32 *consumed_ptr, u32 consumed_val);  /* @ 0x8834665c */

typedef struct Atrac3PlusCmdParams {
    u32 pad00[3];
    void *ctx;         /* +0x0c */
    u32 pad10[2];
    u8  *in_buf;       /* +0x18 */
    u32 consumed;      /* +0x1c */
    void *out_buf;     /* +0x20 */
    u32 out_bytes;     /* +0x24 */
    u32 hdr_a;         /* +0x28 */
    u32 hdr_b;         /* +0x2c */
    u32 has_hdr;       /* +0x30 */
    u32 cfg0;          /* +0x34 */
    u32 mode;          /* +0x38 */
    u32 cfg1;          /* +0x3c */
    u32 cfg2;          /* +0x40 */
    u32 pad44;
    u32 channels;      /* +0x48 */
    u32 pad4c[7];      /* total 0x68 bytes */
} Atrac3PlusCmdParams;

typedef struct Mp3CmdParams {
    u32 pad00[2];
    s32 err_mode;      /* +0x08 */
    void *ctx;         /* +0x0c */
    u32 pad10[2];
    u8  *in_buf;       /* +0x18 */
    u32 consumed;      /* +0x1c */
    void *out_buf;     /* +0x20 */
    u32 out_bytes;     /* +0x24 */
    u32 in_size;       /* +0x28 */
    u32 bit_off;       /* +0x2c */
    u32 info0;         /* +0x30 */
    u32 info1;         /* +0x34 */
    u32 hdr_info[12];  /* +0x38..0x67, total 0x68 bytes */
} Mp3CmdParams;

// @target 0x883012cc 0x184 me_cmd_atrac3plus_decode
int me_cmd_atrac3plus_decode(Atrac3PlusCmdParams *p)
{
    u8 stack_buf[8192 + 64];
    u32 consumed = 0;
    u32 out_bytes = 0;
    u8 *in = p->in_buf;
    int ret;

    if (p->has_hdr != 0) {
        ret = atrac3plus_parse_hdr(in, &p->hdr_a, &p->hdr_b, p->ctx);
        if (ret < 0) goto done;
        ret = atrac3plus_check_cfg(&p->cfg0, &p->cfg1, &p->cfg2, &p->hdr_a);
        if (ret < 0) goto done;
        ret = atrac3plus_apply_cfg(p->cfg0, p->cfg1, p->cfg2, p->ctx);
        if (ret < 0) goto done;
        ret = atrac3plus_set_sub(&p->hdr_b, p->ctx);
        if (ret < 0) goto done;
        in += 8;
    }

    void *out = p->out_buf;
    if (out == NULL) {
        out = (void *)(((u32)stack_buf + 63u) & ~63u);
    }

    me_clk_enable_bit6();
    ret = atrac3plus_decode_frame(in, out, &p->consumed, &p->out_bytes, p->mode, p->ctx);
    me_clk_disable_bit6();

    if (ret >= 0) {
        consumed = p->consumed;
        out_bytes = p->out_bytes;
        if (p->mode == 1u) {
            if (p->channels == 1u) {
                out_bytes = (out_bytes * p->channels) << 1;
            } else {
                out_bytes <<= 2;
            }
        } else {
            out_bytes = (out_bytes * p->channels) << 1;
        }
        consumed += (u32)(in - p->in_buf);
    }

done:
    p->out_bytes = out_bytes;
    p->consumed = consumed;
    me_dcache_wb_inv_range(p->in_buf, consumed);
    me_dcache_wb_inv_range(p, sizeof(Atrac3PlusCmdParams));
    return ret;
}

// @target 0x88301450 0x148 me_cmd_mp3_decode_wrapper
int me_cmd_mp3_decode_wrapper(Mp3CmdParams *p)
{
    u32 byte_off = 0;
    u32 total_consumed;
    u32 flush_len;
    u8 *in = p->in_buf;

    int ret = mp3_check_buf(p->in_size, p->ctx);
    if (ret != 0) {
        total_consumed = byte_off + 1u;
        p->out_bytes = 0;
        flush_len = p->in_size;
        goto done;
    }

    ret = mp3_parse_hdr(in, &p->bit_off, p->hdr_info, p->ctx);
    byte_off = p->bit_off >> 3;
    if (ret != 0) {
        total_consumed = (p->err_mode == -2) ? p->in_size : (byte_off + 1u);
        p->out_bytes = 0;
        flush_len = p->in_size;
        goto done;
    }

    me_clk_enable_bit6();
    ret = mp3_decode_frame(in + byte_off, p->out_buf, &p->info0, &p->info1,
                           &p->consumed, &p->out_bytes, p->ctx);
    me_clk_disable_bit6();

    total_consumed = p->consumed + byte_off;
    flush_len = total_consumed;
    u32 out_bytes = p->out_bytes << 1;

    if (ret == -8) {
        mp3_handle_err8(p->hdr_info, &total_consumed, total_consumed);
        total_consumed += byte_off;
        p->out_bytes = 0;
        flush_len = p->in_size;
    } else if (ret == 0) {
        p->out_bytes = out_bytes;
    } else {
        total_consumed = byte_off + 1u;
        p->out_bytes = 0;
        flush_len = p->in_size;
    }

done:
    p->consumed = total_consumed;
    me_dcache_wb_inv_range(in, flush_len);
    me_dcache_wb_inv_range(p, sizeof(Mp3CmdParams));
    return ret;
}

extern void audioproc_get_workbuf_size(u32 *out_sz); /* @ 0x883760b8 */
extern int  audioproc_init(void *work, u32 a1, u32 a2, u32 a3, u32 ch); /* @ 0x883760e0 */
extern int  audioproc_process(void *work, u32 nsamples, void *in_buf, void *out_buf); /* @ 0x883761cc */
extern int  audioproc_is_ready(void *work); /* @ 0x88376440 */
extern void audioproc_set_mode_454(void *work, u32 v); /* @ 0x88376454 */
extern int  audioproc_has_data(void *work); /* @ 0x8837648c */
extern int  audioproc_is_done(void *work); /* @ 0x88376494 */
extern void audioproc_set_flag_49c(void *work, u32 v); /* @ 0x8837649c */
extern void audioproc_set_flag_4b8(void *work, u32 v); /* @ 0x883764b8 */
extern void audioproc_set_input(void *work, void *in_buf); /* @ 0x883764d4 */

extern void *g_aproc_work_aligned; /* @ 0x003d044c */
extern u32   g_aproc_samples;      /* @ 0x003d0450 */
extern u32   g_aproc_started;      /* @ 0x003d0454 */
extern void *g_aproc_work_raw;     /* @ 0x003d0458 */
extern u32   g_aproc_param0;       /* @ 0x003d045c */

typedef struct Atrac3CmdParams {
    u32 pad00[3];
    void *ctx;         /* +0x0c */
    u32 pad10[2];
    void *in_buf;      /* +0x18 */
    u32 consumed;      /* +0x1c */
    void *out_buf;     /* +0x20 */
    u32 out_bytes;     /* +0x24 */
    u32 pad28[3];
    u32 channels;      /* +0x34 */
    u32 pad38[12];     /* total 0x68 bytes */
} Atrac3CmdParams;

// @target 0x883011d4 0xf8 me_cmd_atrac3_decode
int me_cmd_atrac3_decode(Atrac3CmdParams *p)
{
    u8 stack_buf[4096 + 64];
    void *aligned = (void *)(((u32)stack_buf + 63u) & ~63u);
    void *out = p->out_buf;
    void *in = p->in_buf;
    if (out == NULL) {
        out = aligned;
    }

    int ret = atrac3_decode_frame(in, out, &p->consumed, &p->out_bytes, p->ctx);
    u32 bytes = p->out_bytes << 1;
    p->out_bytes = bytes;

    if (ret >= 0 && bytes == 2048u && p->channels == 2u && out != aligned) {
        /* Mono -> stereo in-place expansion (1024 samples) */
        u16 *src = (u16 *)((u8 *)out + 2046);
        u16 *dst = (u16 *)((u8 *)out + 4092);
        int i;
        for (i = 1023; i >= 0; i--) {
            u16 s = *src--;
            dst[0] = s;
            dst[1] = s;
            dst -= 2;
        }
        p->out_bytes <<= 1;
        me_dcache_wb_inv_range(out, p->out_bytes);
    }

    me_dcache_wb_inv_range(in, p->consumed);
    me_dcache_wb_inv_range(p, sizeof(Atrac3CmdParams));
    return ret;
}

int me_cmd_audioprocess_close(void);

// @target 0x88301598 0xe0 me_cmd_audioprocess_open
int me_cmd_audioprocess_open(u32 param0, u32 nsamples)
{
    if (g_aproc_work_raw != NULL) {
        return (int)0x80000020;
    }
    u32 sz;
    audioproc_get_workbuf_size(&sz);
    void *raw = me_heap_alloc(sz + 126u);
    if (raw == NULL) {
        return (int)0x80000022;
    }
    void *aligned = (void *)(((u32)raw + 63u) & ~63u);
    g_aproc_work_aligned = aligned;
    if (audioproc_init(aligned, param0, nsamples, nsamples, 2) < 0) {
        me_heap_free(raw);
        return (int)0x800002ff;
    }
    g_aproc_work_raw = raw;
    g_aproc_samples = nsamples;
    g_aproc_param0 = param0;
    g_aproc_started = 0;
    return 0;
}

// @target 0x88301678 0x21c me_cmd_audioprocess_run
int me_cmd_audioprocess_run(void *a0, void *in_buf, void *a2)
{
    u32 nsamples = g_aproc_samples;
    if (g_aproc_work_aligned == NULL) {
        return (int)0x80000001;
    }
    if (in_buf != NULL) {
        u32 start = (u32)in_buf & ~63u;
        u32 end = (u32)in_buf + (nsamples << 2);
        u32 len = ((end - start) + 63u) & ~63u;
        me_dcache_inv_range((void *)start, len);
    }

    audioproc_set_input(g_aproc_work_aligned, in_buf);
    u32 status = 1;

    if (g_aproc_started == 0) {
        if (audioproc_is_ready(g_aproc_work_aligned) != 0) {
            g_aproc_started = 1;
            audioproc_set_flag_4b8(g_aproc_work_aligned, 0);
            audioproc_set_mode_454(g_aproc_work_aligned, 0);
        } else {
            audioproc_set_flag_4b8(g_aproc_work_aligned, 1);
            int r = audioproc_process(g_aproc_work_aligned, nsamples, a0, a2);
            return (r < 0) ? (int)0x800002ff : (int)status;
        }
    }

    if (audioproc_has_data(g_aproc_work_aligned) == 0) {
        nsamples = 0;
        status = 0;
    }

    int r = audioproc_process(g_aproc_work_aligned, nsamples, a0, a2);
    if (r < 0) {
        return (int)0x800002ff;
    }

    if (audioproc_is_done(g_aproc_work_aligned) != 0 &&
        audioproc_has_data(g_aproc_work_aligned) == 0) {
        status |= 2u;
        if (audioproc_is_ready(g_aproc_work_aligned) == 0) {
            audioproc_set_flag_49c(g_aproc_work_aligned, 1);
        }
        audioproc_set_mode_454(g_aproc_work_aligned, 0);
        audioproc_set_flag_4b8(g_aproc_work_aligned, 0);
        return (int)status;
    }

    if (in_buf == NULL) {
        me_cmd_audioprocess_close();
        me_cmd_audioprocess_open(g_aproc_param0, g_aproc_samples);
    }
    return (int)status;
}

// @target 0x88301894 0x30 me_cmd_audioprocess_close
int me_cmd_audioprocess_close(void)
{
    me_heap_free(g_aproc_work_raw);
    g_aproc_work_raw = NULL;
    return 0;
}
