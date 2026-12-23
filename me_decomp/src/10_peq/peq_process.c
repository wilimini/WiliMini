#include "me_types.h"

extern void me_dcache_writeback_invalidate_all(void);
extern void jpeg_csc_helper_209b4(void);
extern void jpeg_csc_helper_209d0(void);
extern void vme_dma_load_a(const void *src, u32 vme_addr, u32 size);
extern void vme_dma_load_b(void *dst, u32 vme_addr, u32 size);
extern void vme_dma_2d_b(void *src, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5, u32 a6, u32 a7);
extern void vme_dma_2d_d(void *dst, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5, u32 a6, u32 a7);
extern void me_vme_bus_enable(void);
extern void me_vme_bus_disable(void);
extern void vme_load_microcode(const void *ucode);
extern void vme_cmd_18_sync(void);
extern s32 atrac3_fn_38734(s32 lo, s32 hi, s32 shift);

extern void peq_vme_hw_4ec6c(s32 shift);
extern void peq_vme_hw_4ec98(u32 n);
extern void peq_vme_hw_4ecd8(u32 n);
extern void peq_vme_hw_4ed28(u32 n);
extern void peq_vme_hw_4ed60(u32 n);
extern void peq_vme_hw_4ed84(u32 n);
extern void peq_vme_hw_4eda4(u32 n);
extern void peq_vme_hw_4ede4(u32 n);
extern void peq_vme_hw_4ee10(u32 n);
extern void peq_vme_hw_4ee50(u32 n);
extern void peq_vme_hw_4ee94(u32 n);
extern void peq_vme_hw_4eed4(u32 n);
extern void peq_vme_hw_4ef20(u32 n);
extern void peq_vme_hw_4ef4c(u32 n);
extern void peq_vme_hw_4ef78(u32 n);
extern void peq_vme_hw_4efa8(u32 n);
extern void peq_vme_hw_4efd4(u32 n);
extern void peq_vme_hw_4f004(u32 n);
extern void peq_vme_hw_4f034(u32 n);
extern void peq_vme_hw_4f080(u32 n);
extern void peq_vme_hw_4f0a4(u32 n);

static inline void peq_run_stage(u32 ucode_addr, u32 samples, void (*patch_fn)(u32)) {
    vme_load_microcode((const void *)ucode_addr);
    jpeg_csc_helper_209b4();
    if (samples != 0x400) {
        patch_fn(samples);
        jpeg_csc_helper_209b4();
    }
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();
}

/* @target 0x8834e1f8 0xa74 peq_vme_process_block */
void peq_vme_process_block(u32 samples, void *out_buf, void *in_buf, u8 *ctx) {
    u32 param_blk[0x9c / 4];
    s32 attack_coeff = *(s32 *)(ctx + 0x30);
    s32 release_coeff = *(s32 *)(ctx + 0x34);
    u32 i;

    param_blk[0] = *(u32 *)(ctx + 0x24);
    param_blk[1] = *(u32 *)(ctx + 0x28);
    param_blk[2] = *(u32 *)(ctx + 0x2c);
    param_blk[3] = (u32)attack_coeff;
    param_blk[4] = (u32)release_coeff;
    for (i = 0; i < 12; i++) param_blk[5 + i] = ((const u32 *)0x003bffa8)[i];
    for (i = 0; i < 8; i++)  param_blk[17 + i] = ((const u32 *)0x003bffd8)[i];
    param_blk[25] = *(u32 *)(ctx + 0x38);
    param_blk[26] = *(u32 *)(ctx + 0x3c);
    param_blk[27] = *(u32 *)(ctx + 0x40);
    param_blk[28] = *(u32 *)(ctx + 0x44);
    for (i = 0; i < 6; i++)  param_blk[29 + i] = ((const u32 *)0x003bfff8)[i];
    for (i = 0; i < 3; i++)  param_blk[35 + i] = ((const u32 *)0x003c0010)[i];
    param_blk[38] = *(u32 *)(ctx + 0x04);

    me_dcache_writeback_invalidate_all();
    jpeg_csc_helper_209b4();
    vme_dma_load_a(param_blk, 0x8000, 0x9c);
    jpeg_csc_helper_209b4();
    vme_dma_2d_b(in_buf, 0, samples << 1, 1, 0, 0x800, 1, 4);
    jpeg_csc_helper_209b4();
    me_vme_bus_enable();

    peq_run_stage(0x003c001c, samples, peq_vme_hw_4ec98);
    peq_run_stage(0x003c01c0, samples, peq_vme_hw_4ecd8);
    peq_run_stage(0x003c0364, samples, peq_vme_hw_4ed28);
    peq_run_stage(0x003c0508, samples, peq_vme_hw_4ed60);
    peq_run_stage(0x003c1228, samples, peq_vme_hw_4ed84);

    s32 *peak_buf = (s32 *)(ctx + 0x48);
    void *state_buf = (void *)(ctx + 0x4048);
    u32 blocks = samples >> 3;

    me_dcache_writeback_invalidate_all();
    vme_dma_load_b(peak_buf, 0x1000, 0x800);
    jpeg_csc_helper_209b4();
    vme_dma_load_b(state_buf, 0x8000, 0x9c);
    jpeg_csc_helper_209b4();

    /* Per-8-sample peak detection */
    for (i = 0; i < blocks; i++) {
        s32 *grp = peak_buf + i * 8;
        s32 mx = grp[0];
        u32 j;
        for (j = 1; j < 8; j++) {
            if (grp[j] > mx) mx = grp[j];
        }
        peak_buf[i] = mx;
    }

    /* Attack/release envelope follower */
    s32 *env = (s32 *)(ctx + 0x2048);
    env[0] = *(s32 *)(ctx + 0x40e0);
    for (i = 0; i < blocks; i++) {
        s32 prev = env[i];
        s32 cur = peak_buf[i];
        u32 next_env;
        if (prev < cur) {
            s64 prod = (s64)(cur - prev) * (s64)attack_coeff;
            next_env = (u32)prev + (u32)(prod >> 23);
        } else {
            s64 prod = (s64)prev * (s64)release_coeff;
            next_env = (u32)(prod >> 23);
        }
        env[i + 1] = (s32)next_env;
    }
    u32 last_env = (u32)env[blocks];
    *(u32 *)(ctx + 0x04) = last_env;
    *(u32 *)(ctx + 0x40e0) = last_env;

    /* Normalize envelope into exponent table lookup + Q23 mantissa */
    for (i = 0; i < blocks; i++) {
        u32 val = (u32)env[i + 1];
        u32 exp = 0;
        while (((val >> 22) & 1U) == 0 && exp < 11) {
            exp++;
            val <<= 1;
        }
        if (exp == 11) val = 0x7fffffU;
        *(u32 *)(ctx + 0x248 + i * 4) = *(u32 *)(ctx + 0x405c + exp * 4);
        *(u32 *)(ctx + 0x1048 + i * 4) = val - 0x800000U;
    }

    me_dcache_writeback_invalidate_all();
    vme_dma_load_a(peak_buf, 0x1000, 0x800);
    jpeg_csc_helper_209b4();
    vme_dma_load_a(state_buf, 0x8000, 0x9c);
    jpeg_csc_helper_209b4();

    peq_run_stage(0x003c13cc, samples, peq_vme_hw_4eda4);
    peq_run_stage(0x003c1570, samples, peq_vme_hw_4ede4);
    peq_run_stage(0x003c1714, samples, peq_vme_hw_4ee10);
    peq_run_stage(0x003c18b8, samples, peq_vme_hw_4ee50);
    peq_run_stage(0x003c1a5c, samples, peq_vme_hw_4ee94);
    peq_run_stage(0x003c0ee0, samples, peq_vme_hw_4eed4);

    me_dcache_writeback_invalidate_all();
    vme_dma_load_b(peak_buf, 0x1000, 0x800);
    jpeg_csc_helper_209b4();
    vme_dma_load_b(state_buf, 0x8000, 0x9c);
    jpeg_csc_helper_209b4();

    /* Compressor / limiter threshold gain calculation */
    s32 hi_thresh = *(s32 *)(ctx + 0x40ac);
    s32 hi_slope  = *(s32 *)(ctx + 0x40b0);
    s32 lo_thresh = *(s32 *)(ctx + 0x40b4);
    s32 lo_slope  = *(s32 *)(ctx + 0x40b8);
    for (i = 0; i < blocks; i++) {
        s32 level = peak_buf[i];
        if (level > hi_thresh) {
            s64 prod = (s64)(level - hi_thresh) * (s64)hi_slope;
            env[i] = atrac3_fn_38734((s32)prod, (s32)(prod >> 32), 23);
        } else if (level < lo_thresh) {
            s64 prod = (s64)(lo_thresh - level) * (s64)lo_slope;
            env[i] = atrac3_fn_38734((s32)prod, (s32)(prod >> 32), 23);
        } else {
            env[i] = 0;
        }
    }

    for (i = 0; i < blocks; i++) {
        s32 g = env[i];
        s32 ag = (g < 0) ? -g : g;
        u32 idx = 0;
        if (ag > 0x80000) {
            do {
                g += 0x100000;
                idx++;
                ag = (g < 0) ? -g : g;
            } while (ag > 0x80000 && idx < 7);
        }
        peak_buf[i] = g << 3;
        *(u32 *)(ctx + 0x3048 + i * 4) = *(u32 *)(ctx + 0x408c + idx * 4);
    }

    me_dcache_writeback_invalidate_all();
    vme_dma_load_a(peak_buf, 0x1000, 0x800);
    jpeg_csc_helper_209b4();
    vme_dma_load_a(env, 0x1800, 0x800);
    jpeg_csc_helper_209b4();
    vme_dma_load_a(state_buf, 0x8000, 0x9c);
    jpeg_csc_helper_209b4();

    peq_run_stage(0x003c0850, samples, peq_vme_hw_4ef20);
    peq_run_stage(0x003c09f4, samples, peq_vme_hw_4ef4c);
    peq_run_stage(0x003c0b98, samples, peq_vme_hw_4ef78);
    peq_run_stage(0x003c0d3c, samples, peq_vme_hw_4efa8);
    peq_run_stage(0x003c06ac, samples, peq_vme_hw_4efd4);
    peq_run_stage(0x003c1084, samples, peq_vme_hw_4f004);
    peq_run_stage(0x003c1da4, samples, peq_vme_hw_4f034);

    vme_load_microcode((const void *)0x003c1c00);
    jpeg_csc_helper_209b4();
    peq_vme_hw_4ec6c(23 - *(s32 *)(ctx + 0x2c));
    jpeg_csc_helper_209b4();
    if (samples != 0x400) {
        peq_vme_hw_4f080(samples);
        jpeg_csc_helper_209b4();
    }
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();

    peq_run_stage(0x003c1f48, samples, peq_vme_hw_4f0a4);

    jpeg_csc_helper_209b4();
    vme_dma_2d_d(out_buf, 0, samples << 1, 1, 0, 0x800, 1, 2);
    jpeg_csc_helper_209b4();
    me_vme_bus_disable();
}
