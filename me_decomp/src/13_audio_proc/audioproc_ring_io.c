#include "me_types.h"

extern void me_vme_bus_enable(void);
extern void me_vme_bus_disable(void);
extern void me_dcache_writeback_range(void *addr, u32 size);
extern void me_dcache_invalidate_range(void *addr, u32 size);
extern void vme_load_microcode(const void *ucode);
extern void jpeg_csc_helper_209b4(void);
extern void jpeg_csc_helper_209d0(void);
extern void vme_cmd_18_sync(void);
extern void vme_cmd_03_start(void);
extern void vme_dma_load_a(const void *src, u32 vme_addr, u32 size);
extern void vme_dma_load_b(void *dst, u32 vme_addr, u32 size);
extern void *me_memset_fast(void *dst, u8 val, u32 n);

extern void audioproc_helper_75fb0(void);
extern void audioproc_helper_75fcc(void);
extern s32  audioproc_helper_75fe8(s32 sr);
extern s32  audioproc_fn_75ffc(s32 in_sz, s32 out_sz);
extern s32  audioproc_helper_76034(s32 nch);
extern s32  audioproc_fn_76040(s32 *speed);
extern s32  audioproc_helper_7607c(s32 sr, s32 in_sz);
extern void audioproc_helper_764e4(u8 *ctx, s32 sr, s32 in_sz, s32 out_sz, s32 nch);
extern s32  audioproc_calc_speed_ratio(s32 speed);
extern void audioproc_vme_crossfade(s32 len);
extern void audioproc_tsm_update_ready(u8 *ctx);
extern void audioproc_tsm_pitch_search(u8 *ctx, s32 speed);
extern u32  audioproc_tsm_process(u8 *ctx, s32 in_samples, const void *in_buf, s32 speed);
extern void audioproc_vme_load_tables(void);
extern void audioproc_vme_zero_head(void);
extern void audioproc_decim_init(u32 *filt, s32 taps);

void audioproc_vme_load_xfade_pair(u8 *ctx, s32 p0, s32 p1, s32 ch, u32 split, s32 mode);
void audioproc_vme_store_xfade(u8 *ctx, s32 p0, s32 ch, s32 split, s32 mode);
void audioproc_vme_cfg_corr_bank0(s32 a, s32 b);
void audioproc_vme_cfg_corr_bank1(s32 a, s32 b);
void audioproc_vme_cfg_corr_bank2(s32 a, s32 b);
void audioproc_vme_cfg_corr_bank3(s32 a, s32 b);
void audioproc_vme_cfg_corr_dst(s32 a, s32 b);

/* @target 0x88375d04 0x2ac audioproc_tsm_expand */
s32 audioproc_tsm_expand(u8 *ctx, s32 speed) {
    if (*(s32 *)(ctx + 0x40d8) < (*(s32 *)(ctx + 0x3320) << 1)) {
        *(u32 *)(ctx + 0x40f4) = 0;
        audioproc_tsm_update_ready(ctx);
        return 0;
    }

    if (*(s32 *)(ctx + 0x4108) == 0) {
        *(s32 *)(ctx + 0x410c) = speed;
        audioproc_tsm_pitch_search(ctx, speed);
    } else {
        speed = *(s32 *)(ctx + 0x410c);
    }

    s32 pitch = *(s32 *)(ctx + 0x40d0);
    s32 decim = *(s32 *)(ctx + 0x4104);
    if (pitch == 0) {
        *(u32 *)(ctx + 0x40e0) = 0;
        *(u32 *)(ctx + 0x4108) = 0;
        *(s32 *)(ctx + 0x40dc) = (*(s32 *)(ctx + 0x3338) / decim) * decim;
        return 1;
    }

    me_vme_bus_enable();
    if (*(s32 *)(ctx + 0x4108) == 0) {
        *(u32 *)(ctx + 0x4108) = 1;
        *(s32 *)(ctx + 0x40dc) = pitch;
        *(u32 *)(ctx + 0x40e0) = 0;
        return 1;
    }

    s32 rpos = *(s32 *)(ctx + 0x4110);
    s32 rsz = *(s32 *)(ctx + 0x3330);
    s32 nch = *(s32 *)(ctx + 0x331c);
    s32 p2 = rpos + pitch;
    s32 p2_mod = p2 % rsz;
    s32 ch;

    if (p2 < rsz && p2 + pitch > rsz) {
        for (ch = 0; ch < nch; ch++) {
            audioproc_vme_load_xfade_pair(ctx, rpos, p2_mod, ch, (u32)(rsz - p2), 0);
            audioproc_vme_crossfade(*(s32 *)(ctx + 0x40d0));
            audioproc_vme_store_xfade(ctx, rpos, ch, rsz - p2, 0);
        }
    } else if (rpos < rsz && rpos + pitch > rsz) {
        for (ch = 0; ch < nch; ch++) {
            audioproc_vme_load_xfade_pair(ctx, rpos, p2_mod, ch, (u32)(rsz - rpos), 1);
            audioproc_vme_crossfade(*(s32 *)(ctx + 0x40d0));
            audioproc_vme_store_xfade(ctx, rpos, ch, rsz - rpos, 1);
        }
    } else {
        for (ch = 0; ch < nch; ch++) {
            audioproc_vme_load_xfade_pair(ctx, rpos, p2_mod, ch, 0, 2);
            audioproc_vme_crossfade(*(s32 *)(ctx + 0x40d0));
            audioproc_vme_store_xfade(ctx, rpos, ch, 0, 0);
        }
    }
    me_vme_bus_disable();

    *(u32 *)(ctx + 0x40e0) = 0;
    s32 ratio = audioproc_calc_speed_ratio(speed);
    s32 step = (ratio * *(s32 *)(ctx + 0x40d0)) >> 10;
    s32 q = (decim == 2) ? ((step + 1) >> 1) : ((step + 2) >> 2);
    *(u32 *)(ctx + 0x4108) = 0;
    *(s32 *)(ctx + 0x40dc) = q * decim;
    return 1;
}

/* @target 0x883760e0 0xec audioproc_tsm_open */
u32 audioproc_tsm_open(u8 *ctx, s32 sr, s32 in_sz, s32 out_sz, s32 nch) {
    *(u8 **)(ctx + 0x40f8) = ctx + 0x4040;
    audioproc_helper_75fb0();
    u32 err = 0x201;
    if (audioproc_helper_75fe8(sr) != 0) {
        err = 0x202;
        if (audioproc_fn_75ffc(in_sz, out_sz) != 0) {
            err = 0x203;
            if (audioproc_helper_76034(nch) != 0) {
                err = 0x202;
                if (audioproc_helper_7607c(sr, in_sz) != 0) {
                    audioproc_helper_764e4(ctx, sr, in_sz, out_sz, nch);
                    audioproc_helper_75fcc();
                    return 0;
                }
            }
        }
    }
    *(u32 *)(ctx + 0x48ac) = err;
    audioproc_helper_75fcc();
    return 0x80004005U;
}

/* @target 0x883761cc 0x274 audioproc_tsm_run_frame */
s32 audioproc_tsm_run_frame(u8 *ctx, s32 in_samples, void *out_buf, s32 speed) {
    s32 spd = speed;
    audioproc_helper_75fb0();
    audioproc_vme_zero_head();
    *(u32 *)(ctx + 0x48ac) = 0;

    s32 clamped = audioproc_fn_76040(&spd);
    if (clamped != 0) *(u32 *)(ctx + 0x48ac) = 0x101;

    *(void **)(ctx + 0x3314) = out_buf;
    s32 nwords = (*(s32 *)(ctx + 0x3334) >> 2) + 1;
    u32 sz = (u32)(nwords * 4);
    void *b0 = ctx + 0x3340, *b1 = ctx + 0x3680, *b2 = ctx + 0x39c0, *b3 = ctx + 0x3d00;

    me_dcache_writeback_range(b0, sz); me_dcache_writeback_range(b1, sz);
    me_dcache_writeback_range(b2, sz); me_dcache_writeback_range(b3, sz);
    if (nwords > 0) {
        vme_dma_load_a(b0, 0x0600, (u32)nwords); jpeg_csc_helper_209b4();
        vme_dma_load_a(b1, 0x0e00, (u32)nwords); jpeg_csc_helper_209b4();
        vme_dma_load_a(b2, 0x1600, (u32)nwords); jpeg_csc_helper_209b4();
        vme_dma_load_a(b3, 0x1e00, (u32)nwords); jpeg_csc_helper_209b4();
    }
    me_dcache_invalidate_range(b0, sz); me_dcache_invalidate_range(b1, sz);
    me_dcache_invalidate_range(b2, sz); me_dcache_invalidate_range(b3, sz);

    audioproc_vme_load_tables();
    audioproc_tsm_process(ctx, in_samples, *(const void **)(ctx + 0x3310), spd);

    me_dcache_writeback_range(b0, sz); me_dcache_writeback_range(b1, sz);
    me_dcache_writeback_range(b2, sz); me_dcache_writeback_range(b3, sz);
    if (nwords > 0) {
        vme_dma_load_b(b0, 0x0600, (u32)nwords); jpeg_csc_helper_209b4();
        vme_dma_load_b(b1, 0x0e00, (u32)nwords); jpeg_csc_helper_209b4();
        vme_dma_load_b(b2, 0x1600, (u32)nwords); jpeg_csc_helper_209b4();
        vme_dma_load_b(b3, 0x1e00, (u32)nwords); jpeg_csc_helper_209b4();
    }
    me_dcache_invalidate_range(b0, sz); me_dcache_invalidate_range(b1, sz);
    me_dcache_invalidate_range(b2, sz); me_dcache_invalidate_range(b3, sz);
    audioproc_helper_75fcc();
    return clamped != 0;
}

/* @target 0x88376510 0x164 audioproc_tsm_init_params */
void audioproc_tsm_init_params(u8 *ctx, s32 sr, s32 in_sz, s32 out_sz, s32 nch) {
    *(s32 *)(ctx + 0x333c) = out_sz;
    *(s32 *)(ctx + 0x3318) = sr;
    *(s32 *)(ctx + 0x3338) = in_sz;
    if (sr < 30000) {
        *(u32 *)(ctx + 0x4104) = 2;
        *(u32 *)(ctx + 0x40fc) = 0x1b;
    } else {
        *(u32 *)(ctx + 0x40fc) = 0x23;
        *(u32 *)(ctx + 0x4104) = 4;
    }
    audioproc_decim_init(*(u32 **)(ctx + 0x40f8), *(s32 *)(ctx + 0x40fc));
    s32 decim = *(s32 *)(ctx + 0x4104);
    *(s32 *)(ctx + 0x4100) = *(s32 *)(ctx + 0x40fc) / 2;
    *(s32 *)(ctx + 0x331c) = nch;
    *(u32 *)(ctx + 0x410c) = 0x800;
    *(u32 *)(ctx + 0x40dc) = 0; *(u32 *)(ctx + 0x4108) = 0;
    *(u32 *)(ctx + 0x40d8) = 0; *(u32 *)(ctx + 0x40e0) = 0;
    *(u32 *)(ctx + 0x40e4) = 0; *(u32 *)(ctx + 0x40d0) = 0;
    *(u32 *)(ctx + 0x40e8) = 0; *(u32 *)(ctx + 0x40ec) = 0;
    *(u32 *)(ctx + 0x40f0) = 0; *(u32 *)(ctx + 0x40f4) = 0;

    s32 pmax = decim * ((sr / 80) / decim);
    s32 pmin = decim * ((sr / 250) / decim);
    s32 rsz = pmax * 2 + in_sz + *(s32 *)(ctx + 0x40fc) / 2 + 3;
    *(s32 *)(ctx + 0x3324) = pmin;
    *(s32 *)(ctx + 0x3320) = pmax;
    *(s32 *)(ctx + 0x3330) = rsz;
    *(s32 *)(ctx + 0x3334) = rsz / decim + 1;
    *(s32 *)(ctx + 0x332c) = pmin / decim;
    *(s32 *)(ctx + 0x3328) = pmax / decim;
}

/* @target 0x88376674 0x60 audioproc_tsm_clear_ring */
void audioproc_tsm_clear_ring(u8 *ctx) {
    u32 bytes = (u32)(*(s32 *)(ctx + 0x3330) << 1);
    me_memset_fast(ctx, 0, bytes);
    me_memset_fast(ctx + 0x1988, 0, bytes);
    *(u32 *)(ctx + 0x4110) = 0;
}

static void load_ring_to_vme_banks(const s16 *ch_base, s32 pos, s32 len, u32 vme_off, s32 split) {
    s32 i;
    if (split <= 0) {
        const s16 *p = ch_base + pos;
        for (i = 0; i <= len / 4; i++, p += 4) {
            ((volatile s32 *)(0x44020000U + vme_off))[i] = p[0];
            ((volatile s32 *)(0x44022000U + vme_off))[i] = p[1];
            ((volatile s32 *)(0x44024000U + vme_off))[i] = p[2];
            ((volatile s32 *)(0x44026000U + vme_off))[i] = p[3];
        }
        return;
    }
    s32 s4 = split >> 2;
    const s16 *p = ch_base + pos;
    for (i = 0; i <= s4; i++, p += 4) {
        ((volatile s32 *)(0x44020000U + vme_off))[i] = p[0];
        ((volatile s32 *)(0x44022000U + vme_off))[i] = p[1];
        ((volatile s32 *)(0x44024000U + vme_off))[i] = p[2];
        ((volatile s32 *)(0x44026000U + vme_off))[i] = p[3];
    }
    s32 rem = split & 3;
    s32 skip = 0;
    s32 next_i = s4;
    if (rem == 1) {
        ((volatile s32 *)(0x44022000U + vme_off))[s4] = ch_base[0];
        ((volatile s32 *)(0x44024000U + vme_off))[s4] = ch_base[1];
        ((volatile s32 *)(0x44026000U + vme_off))[s4] = ch_base[2];
        skip = 3; next_i = s4 + 1;
    } else if (rem == 2) {
        ((volatile s32 *)(0x44024000U + vme_off))[s4] = ch_base[0];
        ((volatile s32 *)(0x44026000U + vme_off))[s4] = ch_base[1];
        skip = 2; next_i = s4 + 1;
    } else if (rem == 3) {
        ((volatile s32 *)(0x44026000U + vme_off))[s4] = ch_base[0];
        skip = 1; next_i = s4 + 1;
    }
    s32 rest = len - split - skip;
    p = ch_base + skip;
    for (i = 0; i <= rest / 4; i++, p += 4) {
        ((volatile s32 *)(0x44020000U + vme_off))[next_i + i] = p[0];
        ((volatile s32 *)(0x44022000U + vme_off))[next_i + i] = p[1];
        ((volatile s32 *)(0x44024000U + vme_off))[next_i + i] = p[2];
        ((volatile s32 *)(0x44026000U + vme_off))[next_i + i] = p[3];
    }
}

/* @target 0x883766d4 0x778 audioproc_vme_load_xfade_pair */
void audioproc_vme_load_xfade_pair(u8 *ctx, s32 p0, s32 p1, s32 ch, u32 split, s32 mode) {
    s32 pitch = *(s32 *)(ctx + 0x40d0);
    const s16 *ch_base = (const s16 *)(ctx + ch * 0x1988);
    if (mode == 0) {
        load_ring_to_vme_banks(ch_base, p0, pitch, 0x0014, 0);
        load_ring_to_vme_banks(ch_base, p1, pitch, 0x03d8, (s32)split);
    } else if (mode == 1) {
        load_ring_to_vme_banks(ch_base, p0, pitch, 0x0014, (s32)split);
        load_ring_to_vme_banks(ch_base, p1, pitch, 0x03d8, 0);
    } else {
        load_ring_to_vme_banks(ch_base, p0, pitch, 0x0014, 0);
        load_ring_to_vme_banks(ch_base, p1, pitch, 0x03d8, 0);
    }
}

/* @target 0x88376e4c 0x1d0 audioproc_vme_store_xfade */
void audioproc_vme_store_xfade(u8 *ctx, s32 p0, s32 ch, s32 split, s32 mode) {
    s32 pitch = *(s32 *)(ctx + 0x40d0);
    s16 *tmp = (s16 *)(ctx + 0x4114);
    s32 i;
    for (i = 0; i <= pitch / 4; i++) {
        tmp[i * 4 + 0] = (s16)((volatile s32 *)0x44001000)[i];
        tmp[i * 4 + 1] = (s16)((volatile s32 *)0x44003000)[i];
        tmp[i * 4 + 2] = (s16)((volatile s32 *)0x44005000)[i];
        tmp[i * 4 + 3] = (s16)((volatile s32 *)0x44007000)[i];
    }
    s16 *ch_base = (s16 *)(ctx + ch * 0x1988);
    if (mode == 0) {
        for (i = 0; i < pitch; i++) ch_base[p0 + i] = tmp[i];
    } else {
        for (i = 0; i < split; i++) ch_base[p0 + i] = tmp[i];
        for (i = 0; i < pitch - split; i++) ch_base[i] = tmp[split + i];
    }
}

static void corr_bank_call(s32 b, s32 addr, s32 cnt) {
    if (b == 0) audioproc_vme_cfg_corr_bank0(addr, cnt);
    else if (b == 1) audioproc_vme_cfg_corr_bank1(addr, cnt);
    else if (b == 2) audioproc_vme_cfg_corr_bank2(addr, cnt);
    else audioproc_vme_cfg_corr_bank3(addr, cnt);
}

/* @target 0x8837701c 0x3c0 audioproc_vme_deinterleave_corr */
void audioproc_vme_deinterleave_corr(s32 cnt, s32 base, s32 phase) {
    if ((u32)phase > 3U) return;
    vme_load_microcode((const void *)0x003c84b0);
    jpeg_csc_helper_209b4();
    s32 i;
    for (i = 0; i < 4; i++) {
        s32 b = (phase + i) & 3;
        s32 off = base + 0x600 + ((phase + i) >> 2);
        corr_bank_call(b, off, cnt);
        audioproc_vme_cfg_corr_dst(10 + i, cnt);
        if (i > 0) jpeg_csc_helper_209d0();
        vme_cmd_18_sync();
        if (i < 3) vme_cmd_03_start();
    }
    jpeg_csc_helper_209d0();
}

/* @target 0x883773dc 0x2f0 audioproc_vme_broadcast_corr */
void audioproc_vme_broadcast_corr(s32 count, s32 offset, s32 mode) {
    static const u32 bank_addr[4] = { 0x44001800U, 0x44003800U, 0x44005800U, 0x44007800U };
    s32 p = offset % 4;
    s32 w = (offset / 4) * 4;
    s32 d1 = (mode > 0x7ff) ? 1 : 0;
    s32 d2 = (mode > 0x7ff) ? 2 : 0;
    s32 d3 = (mode > 0x7ff) ? 3 : 0;
    s32 lane;
    for (lane = 0; lane < 4; lane++) {
        s32 b = (p + lane) & 3;
        s32 extra = ((p + lane) >= 4) ? 4 : 0;
        volatile const u32 *src = (volatile const u32 *)(bank_addr[b] + w + extra);
        s32 i;
        for (i = lane; i <= count; i += 4, src++) {
            u32 v = *src;
            ((volatile u32 *)0x44026014)[i - d3] = v;
            ((volatile u32 *)0x44024014)[i - d2] = v;
            ((volatile u32 *)0x44022014)[i - d1] = v;
            ((volatile u32 *)0x44020014)[i]      = v;
        }
    }
}

/* @target 0x883776cc 0x23c audioproc_vme_upload_input */
void audioproc_vme_upload_input(u8 *ctx, const s16 *in, u32 n) {
    s32 n4 = (s32)n / 4;
    s32 i;
    if (*(s32 *)(ctx + 0x331c) == 2) {
        s32 ch;
        for (ch = 0; ch < 2; ch++) {
            u32 base = (u32)ch * 0x800U;
            *(volatile s32 *)(0x44000020U + (n & ~3U) + base) = in[(n - 2) * 2 + (u32)ch];
            *(volatile s32 *)(0x44002020U + (n & ~3U) + base) = in[(n - 1) * 2 + (u32)ch];
            *(volatile s32 *)(0x44004020U + base) = in[0 * 2 + (u32)ch];
            *(volatile s32 *)(0x44006020U + base) = in[1 * 2 + (u32)ch];
        }
        for (i = 1; i < n4; i++) {
            const s16 *p = in + (i * 4 - 2) * 2;
            for (ch = 0; ch < 2; ch++) {
                u32 off = (u32)i * 4U + (u32)ch * 0x800U;
                *(volatile s32 *)(0x44000020U + off) = p[0 + ch];
                *(volatile s32 *)(0x44002020U + off) = p[2 + ch];
                *(volatile s32 *)(0x44004020U + off) = p[4 + ch];
                *(volatile s32 *)(0x44006020U + off) = p[6 + ch];
            }
        }
    } else {
        *(volatile s32 *)0x44004020 = in[0];
        *(volatile s32 *)0x44006020 = in[1];
        *(volatile s32 *)(0x44000020U + (n & ~3U)) = in[n - 2];
        *(volatile s32 *)(0x44002020U + (n & ~3U)) = in[n - 1];
        for (i = 1; i < n4; i++) {
            const s16 *p = in + i * 4 - 2;
            u32 off = (u32)i * 4U;
            *(volatile s32 *)(0x44000020U + off) = p[0];
            *(volatile s32 *)(0x44002020U + off) = p[1];
            *(volatile s32 *)(0x44004020U + off) = p[2];
            *(volatile s32 *)(0x44006020U + off) = p[3];
        }
    }
}

/* @target 0x88377908 0x154 audioproc_tsm_append_ring */
void audioproc_tsm_append_ring(u8 *ctx, const s16 *in, s32 count) {
    s32 rpos = *(s32 *)(ctx + 0x4110);
    s32 avail = *(s32 *)(ctx + 0x40d8);
    s32 rsz = *(s32 *)(ctx + 0x3330);
    s32 delay = *(s32 *)(ctx + 0x4100);
    s32 nch = *(s32 *)(ctx + 0x331c);
    s32 start = rpos + avail + delay;
    s32 i, c;

    if (start >= rsz || start + count <= rsz) {
        s32 base = start % rsz;
        for (i = 0; i < count; i++) {
            s16 *dst = (s16 *)ctx + base + i;
            for (c = 0; c < nch; c++, dst += 0xcc4) *dst = *in++;
        }
    } else {
        s32 first = rsz - start;
        for (i = 0; i < first; i++) {
            s16 *dst = (s16 *)ctx + start + i;
            for (c = 0; c < nch; c++, dst += 0xcc4) *dst = *in++;
        }
        for (i = 0; i < count - first; i++) {
            s16 *dst = (s16 *)ctx + i;
            for (c = 0; c < nch; c++, dst += 0xcc4) *dst = *in++;
        }
    }
}

/* @target 0x88377a5c 0x3c audioproc_vme_cfg_corr_bank0 */
void audioproc_vme_cfg_corr_bank0(s32 addr, s32 cnt) {
    *(volatile u32 *)0x440f8000 = 0x02008000U; *(volatile u32 *)0x440f8004 = 0x02008000U;
    *(volatile u32 *)0x440f8008 = 0x02008000U; *(volatile u32 *)0x440f800c = 0x02008000U;
    *(volatile u32 *)0x440f809c = (u32)addr - 0x7c000000U;
    *(volatile u32 *)0x440f80a0 = (u32)cnt + 0xffffU;
}

/* @target 0x88377a98 0x3c audioproc_vme_cfg_corr_bank1 */
void audioproc_vme_cfg_corr_bank1(s32 addr, s32 cnt) {
    *(volatile u32 *)0x440f8000 = 0x02808000U; *(volatile u32 *)0x440f8004 = 0x02808000U;
    *(volatile u32 *)0x440f8008 = 0x02808000U; *(volatile u32 *)0x440f800c = 0x02808000U;
    *(volatile u32 *)0x440f80e4 = (u32)addr - 0x7c000000U;
    *(volatile u32 *)0x440f80e8 = (u32)cnt + 0xffffU;
}

/* @target 0x88377ad4 0x3c audioproc_vme_cfg_corr_bank2 */
void audioproc_vme_cfg_corr_bank2(s32 addr, s32 cnt) {
    *(volatile u32 *)0x440f8000 = 0x03008000U; *(volatile u32 *)0x440f8004 = 0x03008000U;
    *(volatile u32 *)0x440f8008 = 0x03008000U; *(volatile u32 *)0x440f800c = 0x03008000U;
    *(volatile u32 *)0x440f812c = (u32)addr - 0x7c000000U;
    *(volatile u32 *)0x440f8130 = (u32)cnt + 0xffffU;
}

/* @target 0x88377b10 0x3c audioproc_vme_cfg_corr_bank3 */
void audioproc_vme_cfg_corr_bank3(s32 addr, s32 cnt) {
    *(volatile u32 *)0x440f8000 = 0x03808000U; *(volatile u32 *)0x440f8004 = 0x03808000U;
    *(volatile u32 *)0x440f8008 = 0x03808000U; *(volatile u32 *)0x440f800c = 0x03808000U;
    *(volatile u32 *)0x440f8174 = (u32)addr - 0x7c000000U;
    *(volatile u32 *)0x440f8178 = (u32)cnt + 0xffffU;
}

/* @target 0x88377b4c 0x44 audioproc_vme_cfg_corr_dst */
void audioproc_vme_cfg_corr_dst(s32 dst, s32 cnt) {
    u32 b8 = (u32)(cnt * 4) + 0x3fffcU;
    u32 b4 = (u32)dst - 0x7bfa0000U;
    *(volatile u32 *)0x440f80b4 = b4; *(volatile u32 *)0x440f80b8 = b8;
    *(volatile u32 *)0x440f80fc = b4; *(volatile u32 *)0x440f8100 = b8;
    *(volatile u32 *)0x440f8144 = b4; *(volatile u32 *)0x440f8148 = b8;
    *(volatile u32 *)0x440f818c = b4; *(volatile u32 *)0x440f8190 = b8;
}

/* @target 0x88377b90 0x94 audioproc_vme_cfg_corr_phase0 */
void audioproc_vme_cfg_corr_phase0(s32 src, s32 dst, s32 cnt) {
    u32 c = (u32)cnt + 0xffffU;
    u32 s = (u32)src - 0x7c000000U;
    u32 d = (u32)dst - 0x7bfa0000U;
    *(volatile u32 *)0x440f8000 = 0x02008000U; *(volatile u32 *)0x440f8004 = 0x02808000U;
    *(volatile u32 *)0x440f8008 = 0x03008000U; *(volatile u32 *)0x440f800c = 0x03808000U;
    *(volatile u32 *)0x440f809c = s; *(volatile u32 *)0x440f80a0 = c;
    *(volatile u32 *)0x440f80b4 = d; *(volatile u32 *)0x440f80b8 = c;
    *(volatile u32 *)0x440f80e4 = s; *(volatile u32 *)0x440f80e8 = c;
    *(volatile u32 *)0x440f80fc = d; *(volatile u32 *)0x440f8100 = c;
    *(volatile u32 *)0x440f812c = s; *(volatile u32 *)0x440f8130 = c;
    *(volatile u32 *)0x440f8144 = d; *(volatile u32 *)0x440f8148 = c;
    *(volatile u32 *)0x440f8174 = s; *(volatile u32 *)0x440f8178 = c;
    *(volatile u32 *)0x440f818c = d; *(volatile u32 *)0x440f8190 = c;
}

/* @target 0x88377c24 0xa0 audioproc_vme_cfg_corr_phase1 */
void audioproc_vme_cfg_corr_phase1(s32 src, s32 dst, s32 cnt) {
    u32 c = (u32)cnt + 0xffffU;
    u32 s = (u32)src - 0x7c000000U;
    u32 d = (u32)dst - 0x7bfa0000U;
    *(volatile u32 *)0x440f8000 = 0x02808000U; *(volatile u32 *)0x440f8004 = 0x03008000U;
    *(volatile u32 *)0x440f8008 = 0x03808000U; *(volatile u32 *)0x440f800c = 0x02008000U;
    *(volatile u32 *)0x440f809c = (u32)src - 0x7bffffffU; *(volatile u32 *)0x440f80a0 = c;
    *(volatile u32 *)0x440f80b4 = d;                      *(volatile u32 *)0x440f80b8 = c;
    *(volatile u32 *)0x440f80e4 = s;                      *(volatile u32 *)0x440f80e8 = c;
    *(volatile u32 *)0x440f80fc = d;                      *(volatile u32 *)0x440f8100 = c;
    *(volatile u32 *)0x440f812c = s;                      *(volatile u32 *)0x440f8130 = c;
    *(volatile u32 *)0x440f8144 = d;                      *(volatile u32 *)0x440f8148 = c;
    *(volatile u32 *)0x440f8174 = s;                      *(volatile u32 *)0x440f8178 = c;
    *(volatile u32 *)0x440f818c = d;                      *(volatile u32 *)0x440f8190 = c;
}
