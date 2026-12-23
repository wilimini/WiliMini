#include "me_types.h"

extern void me_vme_bus_enable(void);
extern void me_vme_bus_disable(void);
extern void vme_load_microcode(const void *ucode);
extern void jpeg_csc_helper_209b4(void);
extern void jpeg_csc_helper_209d0(void);
extern void vme_cmd_18_sync(void);
extern void vme_cmd_08(void);
extern void vme_cmd_03_start(void);

extern void audioproc_vme_hw_752e0(s32 n);
extern void audioproc_vme_hw_75300(s32 n);
extern void audioproc_vme_hw_75324(s32 n);
extern void audioproc_vme_hw_753a0(void);
extern void audioproc_vme_hw_75418(u32 a0, s32 a1, s32 a2, s32 a3);
extern void audioproc_vme_hw_75498(s32 a0);
extern void audioproc_vme_hw_754d8(s32 a0);
extern void audioproc_vme_hw_75a60(s32 a0, s32 a1);
extern void audioproc_vme_hw_75ac4(s32 a0, s32 a1, s32 a2);
extern void audioproc_vme_hw_75b14(s32 a0, s32 a1, s32 a2);
extern void audioproc_vme_hw_75bcc(s32 a0, s32 a1, s32 a2);
extern void audioproc_vme_hw_75c2c(s32 a0);
extern void audioproc_vme_hw_75c78(s32 a0, s32 a1);
extern void audioproc_vme_cfg_corr_phase0(s32 a0, s32 a1, s32 a2);
extern void audioproc_vme_cfg_corr_phase1(s32 a0, s32 a1, s32 a2);
extern void audioproc_vme_cfg_corr_phase2(s32 a0, s32 a1, s32 a2);
extern void audioproc_vme_cfg_corr_phase3(s32 a0, s32 a1, s32 a2);
extern s32  audioproc_fn_75d04(u8 *ctx, s32 speed);
extern void audioproc_fn_766d4(u8 *ctx, s32 p0, s32 p1, s32 ch, s32 split, s32 mode);
extern void audioproc_fn_76e4c(u8 *ctx, s32 p0, s32 ch, s32 split, s32 mode);
extern void audioproc_fn_7701c(s32 a0, s32 a1, s32 a2);
extern void audioproc_fn_773dc(s32 a0, s32 a1, s32 a2);
extern void audioproc_fn_776cc(u8 *ctx, const void *in, s32 n);
extern void audioproc_fn_77908(u8 *ctx, const void *in, s32 n);
extern void audioproc_fn_77fb8(s32 n);
extern void audioproc_fn_78010(void *filt, s32 n, s32 decim, u32 out_pos);

void audioproc_tsm_update_ready(u8 *ctx);
void audioproc_tsm_flush_full(u8 *ctx);
void audioproc_tsm_flush_avail(u8 *ctx);
void audioproc_tsm_reset_out(u8 *ctx);
s32  audioproc_tsm_compress(u8 *ctx, s32 speed);
void audioproc_tsm_pitch_search(u8 *ctx, s32 speed);

/* @target 0x883746b0 0x48 audioproc_msb_pos */
s32 audioproc_msb_pos(u32 v) {
    u32 mask = 0x40000000U;
    s32 i = 1;
    while ((v & mask) == 0) {
        mask >>= 1;
        if (++i > 30) return 0;
    }
    return 31 - i;
}

/* @target 0x883746f8 0xa8 audioproc_calc_speed_ratio */
s32 audioproc_calc_speed_ratio(s32 speed) {
    s32 msb_s = audioproc_msb_pos((u32)speed);
    s32 diff = (speed <= 0x800) ? (0x800 - speed) : (speed - 0x800);
    s32 msb_d = audioproc_msb_pos((u32)diff);
    u32 sh_d = (u32)(14 - msb_d);
    s32 denom = diff << (sh_d & 31U);
    u32 sh_n = (u32)(29 - msb_s);
    s32 q = (speed << (sh_n & 31U)) / denom;
    return (q << ((sh_d - sh_n + 16U) & 31U)) >> 6;
}

/* @target 0x883747a0 0xcc audioproc_vme_crossfade */
void audioproc_vme_crossfade(s32 len) {
    *(volatile s32 *)0x44001000 = 0x8000 / (len + 1);
    s32 n4 = len >> 2;
    *(volatile u32 *)0x44020000 = 0x10000U;
    vme_load_microcode((const void *)0x003c8b40); jpeg_csc_helper_209b4();
    audioproc_vme_hw_752e0(n4); vme_cmd_18_sync();
    vme_load_microcode((const void *)0x003c8ce4); jpeg_csc_helper_209b4();
    audioproc_vme_hw_752e0(n4); jpeg_csc_helper_209d0(); vme_cmd_18_sync();
    vme_load_microcode((const void *)0x003c8e88); jpeg_csc_helper_209b4();
    audioproc_vme_hw_75300(n4); jpeg_csc_helper_209d0(); vme_cmd_18_sync();
    jpeg_csc_helper_209d0();
}

/* @target 0x8837486c 0xf0 audioproc_vme_shift_decim */
void audioproc_vme_shift_decim(s32 src, s32 dst, s32 count, s32 phase) {
    me_vme_bus_enable();
    vme_load_microcode((const void *)0x003c84b0);
    jpeg_csc_helper_209b4();
    if (phase == 0) audioproc_vme_cfg_corr_phase0(src, dst, count);
    else if (phase == 1) audioproc_vme_cfg_corr_phase1(src, dst, count);
    else if (phase == 2) audioproc_vme_cfg_corr_phase2(src, dst, count);
    else audioproc_vme_cfg_corr_phase3(src, dst, count);
    vme_cmd_18_sync();
    jpeg_csc_helper_209d0();
    vme_cmd_08();
    me_vme_bus_disable();
}

/* @target 0x8837495c 0x94 audioproc_tsm_advance_ring */
void audioproc_tsm_advance_ring(u8 *ctx, s32 samples) {
    s32 decim = *(s32 *)(ctx + 0x4104);
    s32 aligned = (samples / decim) * decim;
    *(s32 *)(ctx + 0x40e0) -= aligned;
    *(s32 *)(ctx + 0x40d8) -= aligned;
    *(s32 *)(ctx + 0x40dc) -= aligned;
    s32 ring_sz = *(s32 *)(ctx + 0x3330);
    *(s32 *)(ctx + 0x4110) = (*(s32 *)(ctx + 0x4110) + aligned) % ring_sz;
    u32 d_cnt = (u32)(aligned / decim);
    audioproc_vme_shift_decim(((s32)d_cnt >> 2) + 0x600, 0x600,
                              ((ring_sz / decim) - (s32)d_cnt) >> 2, (s32)(d_cnt & 3U));
}

/* @target 0x883749f0 0x150 audioproc_tsm_copy_out */
void audioproc_tsm_copy_out(u8 *ctx, s32 count) {
    s32 nch = *(s32 *)(ctx + 0x331c);
    s32 rpos = *(s32 *)(ctx + 0x4110);
    s32 roff = *(s32 *)(ctx + 0x40e0);
    s32 rsz = *(s32 *)(ctx + 0x3330);
    s32 start = rpos + roff;
    s16 *dst = *(s16 **)(ctx + 0x3314) + *(s32 *)(ctx + 0x40e4) * nch;
    s32 i, c;

    if (start >= rsz || start + count <= rsz) {
        s32 base = start % rsz;
        for (i = 0; i < count; i++) {
            const s16 *src = (const s16 *)ctx + base + i;
            for (c = 0; c < nch; c++, src += 0xcc4) *dst++ = *src;
        }
    } else {
        s32 first = rsz - start;
        for (i = 0; i < first; i++) {
            const s16 *src = (const s16 *)ctx + start + i;
            for (c = 0; c < nch; c++, src += 0xcc4) *dst++ = *src;
        }
        for (i = 0; i < count - first; i++) {
            const s16 *src = (const s16 *)ctx + i;
            for (c = 0; c < nch; c++, src += 0xcc4) *dst++ = *src;
        }
    }
}

/* @target 0x88374b40 0x70 audioproc_tsm_passthrough */
void audioproc_tsm_passthrough(u8 *ctx) {
    *(s32 *)(ctx + 0x40dc) = *(s32 *)(ctx + 0x40d8);
    if (*(s32 *)(ctx + 0x40d8) - *(s32 *)(ctx + 0x40e0) <
        *(s32 *)(ctx + 0x333c) - *(s32 *)(ctx + 0x40e4)) {
        audioproc_tsm_flush_avail(ctx);
    } else if (*(s32 *)(ctx + 0x40e8) < 2) {
        audioproc_tsm_flush_full(ctx);
    } else {
        audioproc_tsm_reset_out(ctx);
    }
}

/* @target 0x88374bb0 0x90 audioproc_tsm_flush_full */
void audioproc_tsm_flush_full(u8 *ctx) {
    s32 need = *(s32 *)(ctx + 0x333c) - *(s32 *)(ctx + 0x40e4);
    audioproc_tsm_copy_out(ctx, need);
    s32 pos = *(s32 *)(ctx + 0x40e0) + need;
    *(s32 *)(ctx + 0x40e4) = *(s32 *)(ctx + 0x333c);
    *(s32 *)(ctx + 0x40e0) = pos;
    if (*(s32 *)(ctx + 0x4108) == 0) {
        s32 adv = *(s32 *)(ctx + 0x40dc);
        if (adv < 0) adv = 0;
        if (pos < adv) adv = pos;
        audioproc_tsm_advance_ring(ctx, adv);
    }
    *(u32 *)(ctx + 0x40f4) = 1;
    *(s32 *)(ctx + 0x40e8) += 1;
    *(u32 *)(ctx + 0x40e4) = 0;
    audioproc_tsm_update_ready(ctx);
}

/* @target 0x88374c40 0x80 audioproc_tsm_flush_avail */
void audioproc_tsm_flush_avail(u8 *ctx) {
    s32 avail = *(s32 *)(ctx + 0x40d8) - *(s32 *)(ctx + 0x40e0);
    audioproc_tsm_copy_out(ctx, avail);
    s32 pos = *(s32 *)(ctx + 0x40e0) + avail;
    *(s32 *)(ctx + 0x40e4) += avail;
    *(s32 *)(ctx + 0x40e0) = pos;
    if (*(s32 *)(ctx + 0x4108) == 0) {
        s32 adv = *(s32 *)(ctx + 0x40dc);
        if (adv < 0) adv = 0;
        if (pos < adv) adv = pos;
        audioproc_tsm_advance_ring(ctx, adv);
    }
    *(u32 *)(ctx + 0x40f4) = 0;
    audioproc_tsm_update_ready(ctx);
}

/* @target 0x88374cc0 0x74 audioproc_tsm_flush_to_mark */
void audioproc_tsm_flush_to_mark(u8 *ctx) {
    s32 mark = *(s32 *)(ctx + 0x40dc);
    s32 cnt = mark - *(s32 *)(ctx + 0x40e0);
    audioproc_tsm_copy_out(ctx, cnt);
    s32 pos = *(s32 *)(ctx + 0x40e0) + cnt;
    s32 flag = *(s32 *)(ctx + 0x4108);
    *(s32 *)(ctx + 0x40e4) += cnt;
    *(s32 *)(ctx + 0x40e0) = pos;
    if (flag == 0) {
        s32 adv = (mark < 0) ? 0 : mark;
        if (pos < adv) adv = pos;
        audioproc_tsm_advance_ring(ctx, adv);
    }
}

/* @target 0x88374d34 0x24 audioproc_tsm_reset_out */
void audioproc_tsm_reset_out(u8 *ctx) {
    *(u32 *)(ctx + 0x40e8) = 0;
    *(u32 *)(ctx + 0x40f4) = 0;
    audioproc_tsm_update_ready(ctx);
}

/* @target 0x88374d58 0xf8 audioproc_tsm_step */
s32 audioproc_tsm_step(u8 *ctx, s32 speed) {
    s32 avail = *(s32 *)(ctx + 0x40d8);
    s32 mark  = *(s32 *)(ctx + 0x40dc);
    s32 pos   = *(s32 *)(ctx + 0x40e0);
    s32 need  = *(s32 *)(ctx + 0x333c) - *(s32 *)(ctx + 0x40e4);

    if (avail < mark) {
        if (avail - pos < need) {
            audioproc_tsm_flush_avail(ctx);
            return 0;
        }
    } else if (mark - pos < need) {
        audioproc_tsm_flush_to_mark(ctx);
        if (speed <= 0x800 || *(s32 *)(ctx + 0x4108) != 0) {
            return audioproc_fn_75d04(ctx, speed);
        }
        return audioproc_tsm_compress(ctx, speed);
    }

    if (*(s32 *)(ctx + 0x40e8) < 2) audioproc_tsm_flush_full(ctx);
    else audioproc_tsm_reset_out(ctx);
    return 0;
}

/* @target 0x88374e50 0x4c audioproc_tsm_push_input */
void audioproc_tsm_push_input(u8 *ctx, const void *in, s32 n) {
    audioproc_fn_776cc(ctx, in, n);
    audioproc_fn_77908(ctx, in, n);
}

/* @target 0x88374e9c 0x11c audioproc_tsm_process */
u32 audioproc_tsm_process(u8 *ctx, s32 in_samples, const void *in_buf, s32 speed) {
    if (in_samples > 0) {
        *(u32 *)(ctx + 0x40e8) = 0;
        audioproc_tsm_push_input(ctx, in_buf, in_samples);
        s32 decim = *(s32 *)(ctx + 0x4104);
        s32 cur = *(s32 *)(ctx + 0x40d8);
        if (*(s32 *)(ctx + 0x331c) == 2) audioproc_fn_77fb8(in_samples);
        audioproc_fn_78010(*(void **)(ctx + 0x40f8), in_samples, decim, (u32)(cur / decim));
        *(s32 *)(ctx + 0x40d8) += in_samples;
        *(s32 *)(ctx + 0x40ec) += 1;
        audioproc_tsm_update_ready(ctx);
    }
    if (*(s32 *)(ctx + 0x40d8) + *(s32 *)(ctx + 0x4100) > *(s32 *)(ctx + 0x3330)) return 0;
    if (*(s32 *)(ctx + 0x40f4) == 0) {
        for (;;) {
            if (speed == 0x800 && *(s32 *)(ctx + 0x4108) == 0) {
                audioproc_tsm_passthrough(ctx);
                return 1;
            }
            if (audioproc_tsm_step(ctx, speed) == 0) break;
        }
    }
    return 1;
}

/* @target 0x88374fb8 0x34 audioproc_tsm_update_ready */
void audioproc_tsm_update_ready(u8 *ctx) {
    if (*(s32 *)(ctx + 0x40ec) < 2 &&
        *(s32 *)(ctx + 0x40d8) <= (*(s32 *)(ctx + 0x3320) << 1)) {
        *(u32 *)(ctx + 0x40f0) = 1;
    } else {
        *(u32 *)(ctx + 0x40f0) = 0;
    }
}

/* @target 0x88374fec 0x2f4 audioproc_tsm_find_best_lag */
void audioproc_tsm_find_best_lag(u8 *ctx, s32 speed) {
    s32 corr[240];
    s32 pmin = *(s32 *)(ctx + 0x332c);
    s32 pmax = *(s32 *)(ctx + 0x3328);
    u32 span = (u32)((pmax - pmin) + 4) & ~3U;
    *(u32 *)(ctx + 0x40d0) = 0;

    s32 i;
    for (i = 0; i <= (s32)span; i += 4) {
        s32 idx = i >> 2;
        corr[i + 0] = ((volatile s32 *)0x44001450)[idx];
        corr[i + 1] = ((volatile s32 *)0x44003450)[idx];
        corr[i + 2] = ((volatile s32 *)0x44005450)[idx];
        corr[i + 3] = ((volatile s32 *)0x44007450)[idx];
    }

    *(volatile u32 *)0x44001000 = 0;
    *(volatile u32 *)0x44003000 = 0;
    me_vme_bus_enable();
    vme_load_microcode((const void *)0x003c830c); jpeg_csc_helper_209b4();
    audioproc_vme_hw_753a0(); vme_cmd_18_sync();
    vme_load_microcode((const void *)0x003c902c); jpeg_csc_helper_209b4();
    audioproc_vme_hw_75418(span, 0, 0, pmin - 16); audioproc_vme_hw_75498(0);
    jpeg_csc_helper_209d0(); vme_cmd_18_sync(); vme_cmd_03_start();
    audioproc_vme_hw_75418(span, 1, 0, pmin - 15); audioproc_vme_hw_754d8(0);
    jpeg_csc_helper_209d0(); vme_cmd_18_sync(); vme_cmd_03_start();
    audioproc_vme_hw_75418(span, 2, 0x32, pmin - 14); audioproc_vme_hw_75498(0x32);
    jpeg_csc_helper_209d0(); vme_cmd_18_sync(); vme_cmd_03_start();
    audioproc_vme_hw_75418(span, 3, 0x32, pmin - 13); audioproc_vme_hw_754d8(0x32);
    jpeg_csc_helper_209d0(); vme_cmd_18_sync(); jpeg_csc_helper_209d0();
    me_vme_bus_disable();

    s32 best = 0x7fffffff;
    s32 decim = *(s32 *)(ctx + 0x4104);
    for (i = 0; pmin + i <= pmax; i++) {
        s32 err = ((volatile s32 *)0x44000800)[i];
        if (err < 0) err = 0;
        if (err > 0 && err < best && corr[i] > 0) {
            *(s32 *)(ctx + 0x40d0) = decim * (pmin + i);
            best = err;
        }
    }

    s32 thresh = ((speed > 0x800) ? *(s32 *)(ctx + 0x3320) : pmax) * 100;
    if (*(s32 *)(ctx + 0x40d0) == 0) {
        s32 e0 = ((volatile s32 *)0x44005004)[pmax - pmin];
        s32 e1 = ((volatile s32 *)0x44007004)[pmax - pmin];
        if (e0 < thresh || e1 < thresh) {
            *(u32 *)(ctx + 0x40d0) = *(u32 *)(ctx + 0x3324);
        }
    }
}

/* @target 0x88375518 0x268 audioproc_tsm_compress */
s32 audioproc_tsm_compress(u8 *ctx, s32 speed) {
    if (*(s32 *)(ctx + 0x40d8) < (*(s32 *)(ctx + 0x3320) << 1)) {
        *(u32 *)(ctx + 0x40f4) = 0;
        audioproc_tsm_update_ready(ctx);
        return 0;
    }

    audioproc_tsm_pitch_search(ctx, speed);
    s32 pitch = *(s32 *)(ctx + 0x40d0);
    s32 decim = *(s32 *)(ctx + 0x4104);
    if (pitch == 0) {
        *(u32 *)(ctx + 0x40e0) = 0;
        *(s32 *)(ctx + 0x40dc) = (*(s32 *)(ctx + 0x3338) / decim) * decim;
        return 1;
    }

    s32 ratio = audioproc_calc_speed_ratio(speed);
    s32 step = (ratio * pitch) >> 10;
    s32 q = (decim == 2) ? ((step + 1) >> 1) : ((step + 2) >> 2);
    *(s32 *)(ctx + 0x40e0) = pitch;
    *(s32 *)(ctx + 0x40dc) = decim * q;

    me_vme_bus_enable();
    s32 rpos = *(s32 *)(ctx + 0x4110);
    s32 rsz = *(s32 *)(ctx + 0x3330);
    s32 nch = *(s32 *)(ctx + 0x331c);
    s32 p2 = rpos + pitch;
    s32 p2_mod = p2 % rsz;
    s32 ch;

    if (p2 < rsz && p2 + pitch > rsz) {
        for (ch = 0; ch < nch; ch++) {
            audioproc_fn_766d4(ctx, p2_mod, rpos, ch, rsz - p2, 1);
            audioproc_vme_crossfade(*(s32 *)(ctx + 0x40d0));
            audioproc_fn_76e4c(ctx, p2_mod, ch, rsz - p2, 1);
        }
    } else if (rpos < rsz && rpos + pitch > rsz) {
        for (ch = 0; ch < nch; ch++) {
            audioproc_fn_766d4(ctx, p2_mod, rpos, ch, rsz - rpos, 0);
            audioproc_vme_crossfade(*(s32 *)(ctx + 0x40d0));
            audioproc_fn_76e4c(ctx, p2_mod, ch, rsz - rpos, 0);
        }
    } else {
        for (ch = 0; ch < nch; ch++) {
            audioproc_fn_766d4(ctx, p2_mod, rpos, ch, 0, 2);
            audioproc_vme_crossfade(*(s32 *)(ctx + 0x40d0));
            audioproc_fn_76e4c(ctx, p2_mod, ch, 0, 0);
        }
    }
    me_vme_bus_disable();
    return 1;
}

/* @target 0x88375780 0x2e0 audioproc_tsm_pitch_search */
void audioproc_tsm_pitch_search(u8 *ctx, s32 speed) {
    s32 pmax = *(s32 *)(ctx + 0x3328);
    s32 pmin = *(s32 *)(ctx + 0x332c);

    me_vme_bus_enable();
    audioproc_fn_773dc(pmax, 0, 0x1000);
    audioproc_fn_7701c((pmax + 2) >> 1, 0, 0);
    vme_load_microcode((const void *)0x003c8168); jpeg_csc_helper_209b4();
    audioproc_vme_hw_75324(pmax << 1); vme_cmd_18_sync();
    vme_load_microcode((const void *)0x003c91d0); jpeg_csc_helper_209b4(); jpeg_csc_helper_209d0();

    s32 mx = *(volatile s32 *)0x44001000;
    if (*(volatile s32 *)0x44003000 > mx) mx = *(volatile s32 *)0x44003000;
    if (*(volatile s32 *)0x44005000 > mx) mx = *(volatile s32 *)0x44005000;
    if (*(volatile s32 *)0x44007000 > mx) mx = *(volatile s32 *)0x44007000;
    s32 bits = 0;
    while (mx > 0) { mx >>= 1; bits++; }
    s32 sh = (bits * 2 < 15) ? 0 : (bits * 2 - 16);
    s32 sh1 = sh + 1;

    audioproc_vme_hw_75a60(pmin, sh1); vme_cmd_18_sync();
    vme_load_microcode((const void *)0x003c9374); jpeg_csc_helper_209b4();
    audioproc_vme_hw_75ac4(pmin, pmax, sh1); jpeg_csc_helper_209d0(); vme_cmd_18_sync();
    vme_load_microcode((const void *)0x003c9518); jpeg_csc_helper_209b4();
    audioproc_vme_hw_75b14(pmin, pmax, sh1); jpeg_csc_helper_209d0(); vme_cmd_18_sync();
    vme_load_microcode((const void *)0x003c96bc); jpeg_csc_helper_209b4();
    audioproc_vme_hw_75bcc(pmin, pmax, sh1); jpeg_csc_helper_209d0(); vme_cmd_18_sync();
    vme_load_microcode((const void *)0x003c9860); jpeg_csc_helper_209b4();
    audioproc_vme_hw_75c2c(sh);
    audioproc_vme_hw_75c78(pmin, 0);
    jpeg_csc_helper_209d0();

    s32 i;
    for (i = pmin - 4; i < pmin; i++) {
        ((volatile u32 *)0x44000028)[i] = 0;
        ((volatile u32 *)0x44002028)[i] = 0;
        ((volatile u32 *)0x44004028)[i] = 0;
        ((volatile u32 *)0x44006028)[i] = 0;
    }

    vme_cmd_18_sync();
    vme_cmd_03_start();
    s32 idx = 1;
    for (i = pmin + 4; i <= pmax; i += 4, idx++) {
        audioproc_vme_hw_75c78(i, idx);
        jpeg_csc_helper_209d0();
        vme_cmd_18_sync();
    }
    jpeg_csc_helper_209d0();
    me_vme_bus_disable();
    audioproc_tsm_find_best_lag(ctx, speed);
}
