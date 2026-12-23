#include "me_types.h"

extern void audio_src_fn_79f3c(void *buf, s32 val, u32 count);
extern void audio_src_fn_796d4(s16 *in, s16 *out, u16 g0, u16 g1, u32 count);
extern void audio_src_fn_79e88(s16 *in, s16 *out, s32 gain, u32 count);
extern void audio_src_fn_795c8(u32 *ctx);
extern void audio_src_fn_7a640(const void *src, void *dst, u32 count);
extern void audio_src_fn_7a6bc(s16 *a, s16 *b, s16 *out, u32 count);
extern void audio_src_fn_79e3c(s16 *in, s16 *out, u32 count);
extern s32 audio_src_fn_7a7dc(u16 rolloff, u32 min_d, u32 d);
extern s32 audio_src_fn_7af48(const u16 *cone, s32 angle);
extern u16 audio_src_fn_79dd4(s32 db_centi);
extern u16 audio_src_fn_7b630(u32 norm_dist);
extern s16 audio_src_fn_7b2ac(s32 acc, s32 prod);
extern s32 audio_src_fn_7bad4(s32 az, s32 el);

void audio_src_reverb_allpass(s16 *in, s16 *out, s16 *delay, u32 delay_len, s32 pos, const s32 *cfg, u32 count);
void audio_src_fir_filter(const s16 *in, s16 *out, const u32 *fir, u32 count, s32 accum);
void audio_src_hrtf_interp(s16 az, s16 el, void *dst);
void audio_src_hrtf_accum_tap(s32 az, s16 el, u32 weight, s32 *dst, s32 add_mode);

static inline s16 clamp_s16(s32 v) {
    if (v < -0x8000) v = -0x8000;
    if (v > 0x7fff) v = 0x7fff;
    return (s16)v;
}

/* @target 0x88379374 0x254 audio_src_reverb_process */
void audio_src_reverb_process(u32 *ctx, s16 **in_chs, s16 **out_lr, s16 *mix_buf, u32 count) {
    s16 *out_l = out_lr[0];
    s16 *out_r = out_lr[1];
    u16 *voices = (u16 *)ctx[3];

    if ((ctx[1] & 1U) == 0) return;

    audio_src_fn_79f3c(mix_buf, 0, count);
    u32 n_voices = ctx[0];
    u32 i;
    for (i = 0; i < n_voices; i++, voices += 4, in_chs++) {
        if ((voices[0] & 1U) != 0) {
            if ((voices[1] & 1U) == 0) {
                audio_src_fn_79e88(*in_chs, mix_buf, (s32)(s16)voices[2], count);
            } else {
                audio_src_fn_796d4(*in_chs, mix_buf, voices[3], voices[2], 16);
                audio_src_fn_79e88(*in_chs + 16, mix_buf + 16, (s32)(s16)voices[2], count - 16);
            }
        }
    }

    if ((*(u16 *)((u8 *)ctx + 6) & 0x4000U) != 0) {
        audio_src_fn_795c8(ctx);
    }

    u32 ring_len = *(const u32 *)0x003ca238;
    u32 ap_len_l = *(const u32 *)0x003ca23c;
    u32 ap_len_r = *(const u32 *)0x003ca240;

    while (count != 0) {
        u32 pos = ctx[4];
        s32 rd = (s32)pos - (s32)ring_len;
        if (rd < 0) rd += (s32)ring_len;
        u32 chunk = ring_len - (u32)rd;
        if (count < chunk) chunk = count;

        audio_src_reverb_allpass((s16 *)ctx[5] + rd, out_l, (s16 *)ctx[7], ap_len_l,
                                 (s32)ctx[6], (const s32 *)0x003ca244, chunk);
        audio_src_reverb_allpass((s16 *)ctx[5] + rd, out_r, (s16 *)ctx[9], ap_len_r,
                                 (s32)ctx[8], (const s32 *)0x003ca25c, chunk);
        audio_src_fn_7a640(mix_buf, (s16 *)ctx[5] + pos, chunk);

        count -= chunk;
        out_l += chunk;
        out_r += chunk;
        mix_buf += chunk;

        ctx[4] += chunk;
        if (ctx[4] >= ring_len) ctx[4] -= ring_len;
        ctx[6] += chunk;
        if (ctx[6] >= ap_len_l) ctx[6] -= ap_len_l;
        ctx[8] += chunk;
        if (ctx[8] >= ap_len_r) ctx[8] -= ap_len_r;
    }
}

/* @target 0x88379aa4 0x248 audio_src_hrtf_render_voice */
void audio_src_hrtf_render_voice(u8 *ctx, s32 voice_idx, const s16 *in_buf, s16 **out_lr,
                                 s16 *scratch, s32 count) {
    s16 *hist_tail = scratch + count;
    s16 *filt_out = hist_tail + 0x38;
    s16 *xfade_buf = filt_out + count;
    u16 *v = (u16 *)(*(u32 *)(ctx + 8) + (u32)voice_idx * 0x24);
    u16 *prev_v = v + 10;
    u32 fir[2];
    fir[0] = *(const u32 *)0x003ca274;
    fir[1] = *(const u32 *)0x003ca278;

    if ((v[0] & 1U) == 0) return;

    s16 *hist = ((s16 **)(*(u32 *)(ctx + 0x0c)))[voice_idx];
    audio_src_fn_7a640(hist, scratch, 0x38);
    audio_src_fn_7a640(in_buf, scratch + 0x38, (u32)count);
    audio_src_fn_7a640(hist_tail, hist, 0x38);

    /* Left ear */
    fir[1] = *(u32 *)(v + 2);
    audio_src_fir_filter(scratch + 0x20 - *(s32 *)(v + 6), filt_out, fir, (u32)count, 0);
    if ((v[1] & 1U) != 0) {
        fir[1] = *(u32 *)(prev_v + 0);
        audio_src_fir_filter(scratch + 0x20 - *(s32 *)(prev_v + 4), xfade_buf, fir, 16, 0);
        audio_src_fn_7a6bc(filt_out, xfade_buf, filt_out, 16);
    }
    audio_src_fn_79e3c(filt_out, out_lr[0], (u32)count);

    /* Right ear */
    fir[1] = *(u32 *)(v + 4);
    audio_src_fir_filter(scratch + 0x20 - *(s32 *)(v + 8), filt_out, fir, (u32)count, 0);
    if ((v[1] & 1U) != 0) {
        fir[1] = *(u32 *)(prev_v + 2);
        audio_src_fir_filter(scratch + 0x20 - *(s32 *)(prev_v + 6), xfade_buf, fir, 16, 0);
        audio_src_fn_7a6bc(filt_out, xfade_buf, filt_out, 16);
    }
    audio_src_fn_79e3c(filt_out, out_lr[1], (u32)count);
}

/* @target 0x88379fa0 0x268 audio_src_update_source_atten */
void audio_src_update_source_atten(const u16 *src, u16 *direct_dst, u16 *reverb_dst) {
    u16 dir_flags = 0;
    u16 rev_flags = 0;
    u16 dirty = src[1];
    u16 mode = src[0];

    if ((s16)dirty < 0) {
        if ((mode & 1U) == 0) {
            direct_dst[0] &= 0xfffeU;
            reverb_dst[0] &= 0xfffeU;
        } else {
            direct_dst[0] |= 1U;
            reverb_dst[0] |= 1U;
        }
        dir_flags = 0x8000U;
        rev_flags = 0x8000U;
    }
    if ((dirty & 0xc000U) != 0) {
        dir_flags |= 0x4000U;
    }

    if ((dirty & 0x3fU) != 0) {
        u32 dist = *(const u32 *)(src + 6);
        u32 min_d = *(const u32 *)(src + 8);
        u32 max_d = *(const u32 *)(src + 10);
        s32 db = (s32)(s16)src[2];

        if (dist > max_d) {
            if (*(const s32 *)(src + 14) == 0) {
                db += audio_src_fn_7a7dc(src[12], min_d, max_d);
            } else {
                db -= 10000;
            }
        } else if (dist > min_d) {
            db += audio_src_fn_7a7dc(src[12], min_d, dist);
        }

        db += audio_src_fn_7af48(src + 16, (s32)(s16)src[19]);
        s32 dir_db = clamp_s16(db);
        direct_dst[4] = audio_src_fn_79dd4(dir_db);
        dir_flags |= 2U;

        s32 rev_db = clamp_s16(db + (s16)src[3]);
        s32 rev_gain = (s32)audio_src_fn_79dd4(rev_db);
        reverb_dst[2] = (u16)rev_gain;
        if (dist < 1000U) {
            u32 t = ((u32)(((u64)(dist << 15) * 0x10624dd3ULL) >> 32) & 0x3fffffU) >> 6;
            u32 scale = ((t * 0x7333U) >> 15) + 0x0ccdU;
            reverb_dst[2] = (u16)((rev_gain * (s32)(scale & 0xffffU)) >> 15);
        }
        rev_flags |= 2U;
    }

    if ((dirty & 4U) == 0) {
        direct_dst[1] = dir_flags;
    } else {
        u32 dist = *(const u32 *)(src + 6);
        direct_dst[2] = src[4];
        direct_dst[3] = src[5];
        if (dist < 250U) {
            u32 norm = ((u32)(((u64)(dist << 15) * 0x10624dd3ULL) >> 32) & 0xfffffU) >> 4;
            u16 blend = audio_src_fn_7b630(norm);
            direct_dst[5] = (u16)(0x8000U - blend);
            direct_dst[6] = blend;
        } else {
            direct_dst[6] = 0x8000U;
            direct_dst[5] = 0;
        }
        direct_dst[1] = dir_flags | 0x000dU;
    }
    reverb_dst[1] = rev_flags;
}

/* @target 0x8837a208 0x438 audio_src_reverb_allpass */
void audio_src_reverb_allpass(s16 *in, s16 *out, s16 *delay, u32 delay_len, s32 pos,
                              const s32 *cfg, u32 count) {
    s32 p1 = pos - cfg[0];
    if (p1 < 0) p1 += (s32)delay_len;
    s32 p2 = p1 - cfg[2];
    if (p2 < 0) p2 += (s32)delay_len;
    s32 p3 = p2 - cfg[4];
    if (p3 < 0) p3 += (s32)delay_len;

    s16 g1 = (s16)cfg[1], ng1 = (s16)(-g1);
    s16 g2 = (s16)cfg[3], ng2 = (s16)(-g2);
    s16 g3 = (s16)cfg[5], ng3 = (s16)(-g3);

    s16 *d0 = delay + pos;
    s16 *d1 = delay + p1;
    s16 *d2 = delay + p2;
    s16 *d3 = delay + p3;

    while (count != 0) {
        s32 wrap = -1;
        u32 chunk = count;
        if ((u32)pos + chunk > delay_len) { chunk = delay_len - (u32)pos; wrap = 0; }
        if ((u32)p1 + chunk > delay_len)  { chunk = delay_len - (u32)p1;  wrap = 1; }
        if ((u32)p2 + chunk > delay_len)  { chunk = delay_len - (u32)p2;  wrap = 2; }
        if ((u32)p3 + chunk > delay_len)  { chunk = delay_len - (u32)p3;  wrap = 3; }

        u32 n = chunk;
        while (n-- != 0) {
            s16 x = *in++;
            s16 y1 = *d1;
            s32 w0 = ((s32)x >> 1) + (((s32)y1 * (s32)ng1) >> 15);
            *d0++ = (s16)w0;

            s16 y2 = *d2;
            s32 w1 = (s32)y1 + ((w0 * (s32)g1) >> 15) + (((s32)y2 * (s32)ng2) >> 15);
            *d1++ = (s16)w1;

            s16 y3 = *d3++;
            s32 w2 = (s32)y2 + ((w1 * (s32)g2) >> 15) + (((s32)y3 * (s32)ng3) >> 15);
            *d2++ = (s16)w2;

            s32 mix = (s32)*out + ((((s32)y3 + ((w2 * (s32)g3) >> 15)) * 0x5fff) >> 14);
            *out++ = clamp_s16(mix);
        }

        count -= chunk;
        pos += (s32)chunk;
        p1 += (s32)chunk;
        p2 += (s32)chunk;
        p3 += (s32)chunk;
        if (wrap == 0)      { pos = 0; d0 = delay; }
        else if (wrap == 1) { p1 = 0;  d1 = delay; }
        else if (wrap == 2) { p2 = 0;  d2 = delay; }
        else if (wrap == 3) { p3 = 0;  d3 = delay; }
    }
}

/* @target 0x8837a880 0x3f0 audio_src_fir_filter */
void audio_src_fir_filter(const s16 *in, s16 *out, const u32 *fir, u32 count, s32 accum) {
    u32 taps = fir[0];
    const s16 *coef = (const s16 *)fir[1];
    u32 i, j;

    if (taps == 23) {
        for (i = 0; i < count; i++) {
            s64 sum = 0;
            for (j = 0; j < 23; j++) {
                sum += (s64)(s32)in[i + j] * (s64)(s32)coef[j];
            }
            s32 val = (s32)(sum >> 15);
            if (accum != 0) val += (s32)out[i];
            out[i] = clamp_s16(val);
        }
    } else {
        for (i = 0; i < count; i++) {
            s16 acc = accum ? out[i] : 0;
            for (j = 0; j < taps; j++) {
                acc = audio_src_fn_7b2ac((s32)acc, (s32)in[i + j] * (s32)coef[j] * 2);
            }
            out[i] = acc;
        }
    }
}

/* @target 0x8837ac70 0x1f8 audio_src_hrtf_update_voice */
void audio_src_hrtf_update_voice(const u8 *master, const u16 *src, u16 *dst) {
    u16 out_flags = 0;
    u16 dirty = src[1];
    if ((*(const u16 *)(master + 2) & 1U) != 0) {
        dirty |= 2U;
    }
    if ((s16)dirty < 0) {
        out_flags = 0x8000U;
        dst[0] = src[0];
    }
    if ((dirty & 0x4000U) != 0) {
        out_flags |= 0x4000U;
    }
    if ((dirty & 7U) != 0) {
        s16 *old_l = *(s16 **)(dst + 10);
        s16 *old_r = *(s16 **)(dst + 12);
        *(u32 *)(dst + 10) = *(u32 *)(dst + 2);
        *(u32 *)(dst + 12) = *(u32 *)(dst + 4);
        *(u32 *)(dst + 14) = *(u32 *)(dst + 6);
        *(u32 *)(dst + 16) = *(u32 *)(dst + 8);
        *(s16 **)(dst + 2) = old_l;
        *(s16 **)(dst + 4) = old_r;

        audio_src_hrtf_interp((s16)src[2], (s16)src[3], dst + 2);

        u32 gain = (((u32)(*(const u16 *)(master + 4)) * (u32)src[4]) & 0x7fffffffU) >> 15;
        s32 dry = clamp_s16((s32)((gain * (u32)src[5]) >> 15));
        u32 wet = (gain * (0x8000U - (u32)src[5]) & 0x7fffffffU) >> 15;

        u32 k;
        for (k = 0; k < 23; k++) {
            old_l[k] = clamp_s16((s32)(wet * (s32)old_l[k]) >> 15);
            old_r[k] = clamp_s16((s32)(wet * (s32)old_r[k]) >> 15);
        }
        s16 dry_tap = (s16)(((s32)(s16)dry * 0x39c5) >> 15);
        old_l[22] = (s16)(old_l[22] + dry_tap);
        old_r[22] = (s16)(old_r[22] + dry_tap);
        out_flags |= 1U;

        u32 itd_scale = (u32)src[6];
        *(u32 *)(dst + 8) = (*(u32 *)(dst + 8) * itd_scale) >> 15;
        *(u32 *)(dst + 6) = (*(u32 *)(dst + 6) * itd_scale) >> 15;
    }
    dst[1] = out_flags;
}

/* @target 0x8837b6b0 0x218 audio_src_hrtf_interp */
void audio_src_hrtf_interp(s16 az, s16 el, void *dst) {
    s32 el_deg = ((s32)el * 180) >> 15;
    s32 abs_el = (el_deg < 0) ? -el_deg : el_deg;
    s32 az_deg = ((s32)az * 180) >> 15;
    if ((abs_el & 0xffff) == 90) az_deg = 0;

    s32 az0 = ((az_deg + 180) / 30) * 30 - 180;
    s32 el0 = ((el_deg + 90) / 30) * 30 - 90;
    s32 az1 = (az0 != az_deg) ? (az0 + 30) : az0;
    s32 el1 = (el0 != el_deg) ? (el0 + 30) : el0;

    u32 wa = 0x8000U;
    if (az0 != az1) {
        wa = ((u32)(((u64)(u32)((az1 - az_deg) * 0x8000) * 0x88888889ULL) >> 32) & 0xfffffU) >> 4;
    }
    u32 we = 0x8000U;
    if (el0 != el1) {
        we = ((u32)(((u64)(u32)((el1 - el_deg) * 0x8000) * 0x88888889ULL) >> 32) & 0xfffffU) >> 4;
    }

    audio_src_hrtf_accum_tap(az0, (s16)el0, (wa * we & 0x7fffffffU) >> 15, (s32 *)dst, 0);
    if (az0 != az1) {
        audio_src_hrtf_accum_tap(az1, (s16)el0, ((0x8000U - wa) * we & 0x7fffffffU) >> 15, (s32 *)dst, 1);
    }
    if (el0 != el1) {
        u32 we1 = (0x8000U - we) & 0xffffU;
        audio_src_hrtf_accum_tap(az0, (s16)el1, (wa * we1 & 0x7fffffffU) >> 15, (s32 *)dst, 1);
        if (az0 != az1) {
            audio_src_hrtf_accum_tap(az1, (s16)el1, ((0x8000U - wa) * we1 & 0x7fffffffU) >> 15, (s32 *)dst, 1);
        }
    }

    s32 *d = (s32 *)dst;
    d[3] = (s32)(((u32)d[3] + 0x200U) >> 10);
    d[2] = (s32)(((u32)d[2] + 0x200U) >> 10);
}

/* @target 0x8837b8c8 0x20c audio_src_hrtf_accum_tap */
void audio_src_hrtf_accum_tap(s32 az, s16 el, u32 weight, s32 *dst, s32 add_mode) {
    weight &= 0xffffU;
    s32 idx = audio_src_fn_7bad4(az, (s32)el);
    const u8 *tbl_l;
    const u8 *tbl_r;

    s32 abs_az = (az < 0) ? -az : az;
    s32 abs_el = (el < 0) ? -(s32)el : (s32)el;
    if (az != 0 && (abs_az & 0xffff) != 180 && (abs_el & 0xffff) != 90) {
        if (az < 0) {
            tbl_l = (const u8 *)0x003ca3ec + idx * 0x34;
            tbl_r = (const u8 *)0x003ca3b8 + idx * 0x34;
        } else {
            tbl_l = (const u8 *)0x003ca3b8 + idx * 0x34;
            tbl_r = (const u8 *)0x003ca3ec + idx * 0x34;
        }
    } else {
        tbl_l = tbl_r = (const u8 *)0x003ca3b8 + idx * 0x34;
    }

    s16 *out_l = (s16 *)dst[0];
    s16 *out_r = (s16 *)dst[1];
    u32 itd_l = ((*(const u32 *)(tbl_l + 0x30) * weight) & 0x1fffffU) >> 5;
    u32 itd_r = ((*(const u32 *)(tbl_r + 0x30) * weight) & 0x1fffffU) >> 5;
    u32 k;
    if (add_mode == 0) {
        dst[2] = (s32)itd_l;
        dst[3] = (s32)itd_r;
        for (k = 0; k < 23; k++) {
            out_l[k] = (s16)(((s32)(*(const s16 *)(tbl_l + k * 2)) * (s32)weight) >> 15);
            out_r[k] = (s16)(((s32)(*(const s16 *)(tbl_r + k * 2)) * (s32)weight) >> 15);
        }
    } else {
        dst[2] += (s32)itd_l;
        dst[3] += (s32)itd_r;
        for (k = 0; k < 23; k++) {
            out_l[k] = (s16)(out_l[k] + (s16)(((s32)(*(const s16 *)(tbl_l + k * 2)) * (s32)weight) >> 15));
            out_r[k] = (s16)(out_r[k] + (s16)(((s32)(*(const s16 *)(tbl_r + k * 2)) * (s32)weight) >> 15));
        }
    }
}
