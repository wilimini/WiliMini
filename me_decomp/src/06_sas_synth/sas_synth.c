#include "me_types.h"

extern void sas_reverb_set_type(u32 *ctx, u32 flags);
extern u16 *sas_render_voices(u16 *out, u8 *ctx, s32 planar_flag);
extern u32 *sas_reverb_mix(u32 **ctx, s32 *mix_buf, u32 *out);
extern void me_memcpy_unaligned(void *dst, const void *src, u32 len);
extern void me_dcache_writeback_range(const void *addr, u32 len);
extern s32  atrac3_decode_frame_inner(void *in_buf, void *out_pcm, s32 *scratch, void *state, u32 ctx);

extern const u8  g_sas_vag_coef0[];    /* @ 0x003cf2d0 */
extern const u8  g_sas_vag_coef1[];    /* @ 0x003cf2d5 */
extern const u32 g_sas_reverb_presets[]; /* @ 0x003cf2dc */

static inline s32 sas_clamp16(s32 v)
{
    if (v > 0x7fff) return 0x7fff;
    if (v < -0x8000) return -0x8000;
    return v;
}

static inline s32 sas_step_env(u32 *voice, u32 *out_env, u8 *out_stage)
{
    u32 env = voice[13];
    u32 stage = *(u8 *)((u8 *)voice + 0x33);
    u32 rate = voice[stage + 6];
    u8 curve = *(u8 *)((u8 *)voice + stage + 0x2c);

    switch (curve) {
    case 0:
        env = env + rate;
        break;
    case 1:
        env = env - rate;
        break;
    case 2:
        env = env + (rate >> (((s32)(0x30000000u - env) >> 31) & 2u));
        break;
    case 3:
        if (rate != 0)
            env = (u32)(((u64)env * (u64)(0u - rate)) >> 32);
        else
            env = env + rate;
        break;
    case 4:
        env = env + ((s32)(((u64)(0x40000000u - env) * (u64)rate) >> 32) + 0x4000);
        break;
    case 5:
        env = rate;
        break;
    default:
        env = (env >> 1) + (env >> 3);
        break;
    }

    if (stage == 1) {
        if ((s32)env <= (s32)voice[10]) {
            if ((s32)env < 0) env = 0;
            *(u8 *)((u8 *)voice + 0x33) = 2;
        }
    } else {
        if ((s32)env > 0x3fffffff) env = 0x40000000u;
        if ((s32)(stage - 1) < 0) {
            *(u8 *)((u8 *)voice + 0x33) = (u8)(env == 0x40000000u);
        } else if ((curve & 1) && ((s32)env < 0x4000)) {
            return 1; /* voice ended */
        }
    }
    *out_env = env;
    *out_stage = *(u8 *)((u8 *)voice + 0x33);
    return 0;
}

// @target 0x88321cd4 0x70 me_cmd_sas_render
u32 me_cmd_sas_render(u8 *ctx, u16 *out, u32 flags)
{
    u32 grains;
    if ((flags & 0xff00u) != 0) {
        sas_reverb_set_type((u32 *)ctx, flags);
    }
    grains = *(u8 *)(ctx + 8);
    do {
        out = sas_render_voices(out, ctx, 1);
        grains--;
    } while (grains != 0);
    return 0;
}

// @target 0x88321d44 0xf8 me_cmd_sas_render_mix
u32 me_cmd_sas_render_mix(u8 *ctx, u32 *out, u32 flags, s32 vol_l, s32 vol_r)
{
    s16 tmp[128];
    u32 grains;

    if ((flags & 0xff00u) != 0) {
        sas_reverb_set_type((u32 *)ctx, flags);
    }
    grains = *(u8 *)(ctx + 8);
    do {
        s16 *end = (s16 *)sas_render_voices((u16 *)tmp, ctx, 0);
        s16 *p = tmp;
        u32 *dst = out;
        do {
            s32 l = (s32)p[0] + (((s16)(*dst & 0xffff) * vol_l) >> 12);
            s32 r = (s32)p[1] + (((s16)(*dst >> 16) * vol_r) >> 12);
            l = sas_clamp16(l);
            r = sas_clamp16(r);
            *dst = ((u32)l & 0xffffu) | ((u32)r << 16);
            p += 2;
            dst++;
        } while (p != end);
        out = dst;
        grains--;
    } while (grains != 0);
    return 0;
}

// @target 0x88321e3c 0x12b8 sas_render_voices
u16 *sas_render_voices(u16 *out, u8 *ctx, s32 planar_flag)
{
    s32 mix[129];
    u8  at3_state[4];
    u32 *voice = (u32 *)(ctx + 0x714);
    s32 i;

    for (i = 0; i < 128; i++) mix[i] = 0;

    { s32 v; for (v = 31; v >= 0; v--, voice += 14) {
        s8 stage = *(s8 *)((u8 *)voice + 0x33);
        u32 pitch = *(u16 *)((u8 *)voice + 10);
        if (stage < 0) {
voice_stop:
            {
                u8 type = (u8)voice[2];
                if ((type & 0x30) == 0) {
                    u32 bit = 0x80000000u >> ((u32)v & 31u);
                    voice[13] = 0;
                    if (stage == 5 || stage == -2) {
                        u16 *st = (u16 *)voice[5];
                        *(u32 *)(ctx + 0xe14) &= ~bit;
                        *(u8 *)((u8 *)voice + 0x33) = 0;
                        st[0x1c] = 0; st[0x1d] = 0;
                        st[0x24] = 0; st[0x25] = 0;
                        st[0] = *(u8 *)((u8 *)voice + 9);
                        *(u32 *)(st + 0x22) = voice[0];
                        *(u32 *)(st + 0x1e) = voice[0];
                        *(u32 *)(st + 0x20) = voice[1];
                        if ((s8)type == 5) {
                            *(u32 *)(st + 0x20) = *(u32 *)(st + 0x1e) + (u32)(u16)voice[1] * 2u;
                            *(u32 *)(st + 0x22) = (*(u8 *)((u8 *)voice + 9) == 0)
                                ? 0u
                                : *(u32 *)(st + 0x1e) + (u32)*(u16 *)((u8 *)voice + 6) * 2u;
                        }
                        if ((s8)type == 6) {
                            u8 *a3 = (u8 *)voice[0];
                            if (*(s32 *)(a3 + 0xb8) < 1) {
                                *(u8 *)((u8 *)voice + 0x33) = 0xff;
                            } else {
                                *(s32 *)((u8 *)st + 0x38) = *(s32 *)(a3 + 0xb8);
                                *(s32 *)((u8 *)st + 0x3c) = *(s32 *)(a3 + 0xb8) + *(s32 *)(a3 + 0xac);
                                st[0] = *(u16 *)(a3 + 0x98);
                                *(u32 *)((u8 *)st + 8) = *(u32 *)(a3 + 0x0c);
                                *(u32 *)((u8 *)st + 4) = *(u32 *)(a3 + 0x0c) + 0x1bbc;
                                *(u16 *)((u8 *)st + 0x0c) = *(u16 *)(a3 + 0x90);
                                if (*(s32 *)(a3 + 0xbc) != 0) {
                                    *(u32 *)(a3 + 0xb8) = 0;
                                }
                            }
                        }
                    } else {
                        *(u32 *)(ctx + 0xe14) |= bit;
                        *(u8 *)((u8 *)voice + 0x33) = 0xff;
                    }
                }
            }
            continue;
        }
        if (pitch == 0) continue;

        u8 type = (u8)voice[2];
        switch (type) {
        case 0x11:
            *(u8 *)((u8 *)voice + 0x33) = 4;
            pitch = 0;
            *(u16 *)((u8 *)voice + 10) = 0;
            /* fall through */
        case 1: { /* VAG ADPCM */
            s16 *st = (s16 *)voice[5];
            u32 phase = *(u32 *)(st + 0x24);
            u8 *src = *(u8 **)(st + 0x1e);
            s32 *dst = mix;
            do {
                u8 *next_src = src;
                if ((s32)phase >= 0) {
                    if (src >= *(u8 **)(st + 0x20)) goto voice_stop;
                    u8 flg = src[1];
                    next_src = src + 16;
                    if (flg == 7) goto voice_stop;
                    if (st[0] != 0) {
                        if (flg == 6) *(u8 **)(st + 0x22) = src;
                        else if (flg == 3) next_src = *(u8 **)(st + 0x22);
                    }
                    u8 hdr = src[0];
                    s32 p1 = st[0x1d];
                    s32 p2 = st[0x1c];
                    s32 flt = hdr >> 4;
                    u32 c1 = g_sas_vag_coef1[flt];
                    u32 c0 = g_sas_vag_coef0[flt];
                    s32 shift = (hdr & 0xf) + 10;
                    st[1] = (s16)p1;
                    s16 *outp = st + 1;
                    { s32 k; for (k = 0; k < 14; k++) {
                        u8 b = src[2 + k];
                        u32 hi = b >> 4;
                        p2 = sas_clamp16((((s32)(hi + (u32)b * 0x10000000u) >> shift) - (s32)(p2 * c1 - p1 * c0)) >> 6);
                        outp[1] = (s16)p2;
                        p1 = sas_clamp16((((s32)(hi * 0x10000000u) >> shift) - (s32)(p1 * c1 - p2 * c0)) >> 6);
                        outp[2] = (s16)p1;
                        outp += 2;
                    } }
                    phase -= 0x1c000u;
                }
                s32 idx = ((s32)phase >> 12) + 0x1d;
                s32 smp = st[idx] - ((((s32)st[idx] - (s32)st[idx + 1]) * (s32)(phase & 0xfff)) >> 12);
                s32 env12 = (s32)voice[13] >> 12;
                phase += pitch;
                dst[0] += (smp * (((s16)(voice[3] & 0xffff) * env12) >> 16)) >> 5;
                dst[1] += (smp * ((*(s16 *)((u8 *)voice + 0xe) * env12) >> 16)) >> 5;
                dst[2] += (smp * (((s16)(voice[4] & 0xffff) * env12) >> 16)) >> 5;
                dst[3] += (smp * ((*(s16 *)((u8 *)voice + 0x12) * env12) >> 16)) >> 5;
                u32 new_env; u8 new_st;
                if (sas_step_env(voice, &new_env, &new_st)) goto voice_stop;
                voice[13] = new_env;
                dst += 4;
                src = next_src;
            } while (dst != mix + 128);
            *(u8 **)(st + 0x1e) = src;
            *(u32 *)(st + 0x24) = phase;
            break;
        }
        case 0x12:
            *(u8 *)((u8 *)voice + 0x33) = 4;
            /* fall through */
        case 2: { /* Noise LFSR */
            u8 *st = (u8 *)voice[5];
            u32 lfsr_clk = *(u32 *)(st + 0x3c);
            u32 lfsr = *(u32 *)(st + 0x48);
            s32 cnt = *(s32 *)(st + 0x38);
            s32 *dst = mix;
            do {
                s32 smp = (s16)lfsr;
                s32 env12 = (s32)voice[13] >> 12;
                dst[0] += (smp * (((s16)(voice[3] & 0xffff) * env12) >> 16)) >> 5;
                dst[1] += (smp * ((*(s16 *)((u8 *)voice + 0xe) * env12) >> 16)) >> 5;
                dst[2] += (smp * (((s16)(voice[4] & 0xffff) * env12) >> 16)) >> 5;
                dst[3] += (smp * ((*(s16 *)((u8 *)voice + 0x12) * env12) >> 16)) >> 5;
                u32 new_env; u8 new_st;
                if (sas_step_env(voice, &new_env, &new_st)) goto voice_stop;
                voice[13] = new_env;
                cnt--;
                if (cnt < 0) {
                    u32 carry = (lfsr_clk & 1u) << 31;
                    lfsr_clk = (lfsr_clk >> 1) | carry;
                    cnt = (s32)voice[1];
                    if (carry != 0) {
                        lfsr = (lfsr << 1) | (((0x69u >> ((lfsr & 0xfffu) >> 9)) ^ ((lfsr & 0x7fffffffu) >> 14)) & 1u);
                    }
                }
                dst += 4;
            } while (dst != mix + 128);
            *(u32 *)(st + 0x3c) = lfsr_clk;
            *(s32 *)(st + 0x38) = cnt;
            *(u32 *)(st + 0x48) = lfsr;
            break;
        }
        case 0x13:
            *(u8 *)((u8 *)voice + 0x33) = 4;
            /* fall through */
        case 3: { /* Triangle / sawtooth wave */
            u8 *st = (u8 *)voice[5];
            s32 ph = *(s32 *)(st + 0x48);
            u32 duty = voice[0];
            s32 *dst = mix;
            do {
                u32 half = duty >> 1;
                if (ph >= (s32)(0xac44u - half)) ph -= 0xac44;
                s16 smp;
                if (ph < (s32)half) {
                    smp = (s16)((u32)(ph << 15) / duty);
                } else {
                    smp = (s16)(0x4000 - ((ph - (s32)half) * 0x8000) / (s32)(0xac44u - duty));
                }
                s32 env12 = (s32)voice[13] >> 12;
                dst[0] += ((s32)smp * (((s16)(voice[3] & 0xffff) * env12) >> 16)) >> 5;
                dst[1] += ((s32)smp * ((*(s16 *)((u8 *)voice + 0xe) * env12) >> 16)) >> 5;
                dst[2] += ((s32)smp * (((s16)(voice[4] & 0xffff) * env12) >> 16)) >> 5;
                dst[3] += ((s32)smp * ((*(s16 *)((u8 *)voice + 0x12) * env12) >> 16)) >> 5;
                u32 new_env; u8 new_st;
                if (sas_step_env(voice, &new_env, &new_st)) goto voice_stop;
                voice[13] = new_env;
                ph += (s32)pitch;
                dst += 4;
            } while (dst != mix + 128);
            *(s32 *)(st + 0x48) = ph;
            break;
        }
        case 0x14:
            *(u8 *)((u8 *)voice + 0x33) = 4;
            /* fall through */
        case 4: { /* Square / pulse wave */
            u8 *st = (u8 *)voice[5];
            u32 ph = *(u32 *)(st + 0x48);
            u32 duty = voice[0];
            s32 *dst = mix;
            do {
                s32 smp = (ph < duty) ? 0x2000 : -0x2000;
                s32 env12 = (s32)voice[13] >> 12;
                dst[0] += (smp * (((s16)(voice[3] & 0xffff) * env12) >> 16)) >> 5;
                dst[1] += (smp * ((*(s16 *)((u8 *)voice + 0xe) * env12) >> 16)) >> 5;
                dst[2] += (smp * (((s16)(voice[4] & 0xffff) * env12) >> 16)) >> 5;
                dst[3] += (smp * ((*(s16 *)((u8 *)voice + 0x12) * env12) >> 16)) >> 5;
                u32 new_env; u8 new_st;
                if (sas_step_env(voice, &new_env, &new_st)) goto voice_stop;
                voice[13] = new_env;
                ph += pitch;
                if (ph > 0xac43u) ph -= 0xac44u;
                dst += 4;
            } while (dst != mix + 128);
            *(u32 *)(st + 0x48) = ph;
            break;
        }
        case 0x15:
            *(u8 *)((u8 *)voice + 0x33) = 4;
            pitch = 0;
            *(u16 *)((u8 *)voice + 10) = 0;
            /* fall through */
        case 5: { /* Raw PCM16 */
            u8 *st = (u8 *)voice[5];
            s16 *cur = *(s16 **)(st + 0x3c);
            u32 phase = *(u32 *)(st + 0x48);
            s16 *end = *(s16 **)(st + 0x40);
            s32 *dst = mix;
            do {
                s16 s0 = cur[0];
                s32 s1 = (cur == end)
                    ? (*(s16 **)(st + 0x44) ? **(s16 **)(st + 0x44) : 0)
                    : (s32)cur[1];
                while ((s32)phase >= 0) {
                    if (cur == end) {
                        cur = *(s16 **)(st + 0x44);
                        if (!cur) goto voice_stop;
                    } else {
                        cur++;
                    }
                    phase -= 0x1000u;
                }
                s32 smp = (s32)s0 - ((((s32)s0 - s1) * (s32)(phase & 0xfff)) >> 12);
                s32 env12 = (s32)voice[13] >> 12;
                phase += pitch;
                dst[0] += (smp * (((s16)(voice[3] & 0xffff) * env12) >> 16)) >> 5;
                dst[1] += (smp * ((*(s16 *)((u8 *)voice + 0xe) * env12) >> 16)) >> 5;
                dst[2] += (smp * (((s16)(voice[4] & 0xffff) * env12) >> 16)) >> 5;
                dst[3] += (smp * ((*(s16 *)((u8 *)voice + 0x12) * env12) >> 16)) >> 5;
                u32 new_env; u8 new_st;
                if (sas_step_env(voice, &new_env, &new_st)) goto voice_stop;
                voice[13] = new_env;
                dst += 4;
            } while (dst != mix + 128);
            *(s16 **)(st + 0x3c) = cur;
            *(u32 *)(st + 0x48) = phase;
            break;
        }
        case 0x16:
            *(u8 *)((u8 *)voice + 0x33) = 4;
            pitch = 0;
            *(u16 *)((u8 *)voice + 10) = 0;
            /* fall through */
        case 6: { /* ATRAC3 voice */
            u16 *st = (u16 *)voice[5];
            u32 phase = *(u32 *)(st + 0x24);
            u32 *src = *(u32 **)(st + 0x1c);
            u32 *pcm_buf = *(u32 **)(st + 2);
            s32 *dst = mix;
            do {
                s32 smp = 0;
                s32 silence = 0;
                while ((s32)phase >= 0) {
                    u32 *next_src = (u32 *)((u8 *)src + st[0]);
                    u32 *in_ptr = src;
                    u32 a3_ctx;
                    if (next_src > *(u32 **)(st + 0x1e)) {
                        u8 *a3 = (u8 *)voice[0];
                        s32 next_buf = *(s32 *)(a3 + 0xbc);
                        if (next_buf == 0) {
                            *(u8 *)(voice + 2) = 0;
                            goto voice_stop;
                        }
                        if (next_buf < 0) {
                            silence = 1;
                            break;
                        }
                        u32 rem = (u32)((u8 *)*(u32 **)(st + 0x1e) - (u8 *)src);
                        if (rem > *(u32 *)(a3 + 0xc4)) {
                            *(u8 *)(voice + 2) = 0;
                            goto voice_stop;
                        }
                        me_memcpy_unaligned(pcm_buf, src, rem);
                        me_memcpy_unaligned((u8 *)pcm_buf + rem, (void *)next_buf, st[0] - rem);
                        next_src = (u32 *)(next_buf + st[0] - rem);
                        me_dcache_writeback_range(pcm_buf, st[0]);
                        *(u32 *)((u8 *)st + 0x3c) = (u32)(*(s32 *)(a3 + 0xbc) + *(s32 *)(a3 + 0xc4));
                        *(u32 *)(a3 + 0xbc) = 0xffffffffu;
                        a3_ctx = *(u32 *)((u8 *)st + 8);
                        in_ptr = pcm_buf;
                    } else {
                        a3_ctx = *(u32 *)(st + 4);
                    }
                    u32 saved_tail = pcm_buf[0x200];
                    if (atrac3_decode_frame_inner(in_ptr, pcm_buf + 1, mix + 128, at3_state, a3_ctx) != 0) {
                        *(u8 *)(voice + 2) = 0;
                        goto voice_stop;
                    }
                    s32 skip = *(s16 *)((u8 *)st + 0x0c) - 0x400;
                    if (skip <= 0) {
                        *(u16 *)((u8 *)st + 0x0c) = 0;
                        phase += (u32)(skip * 0x1000);
                        pcm_buf[0] = saved_tail;
                        src = next_src;
                    } else {
                        *(s16 *)((u8 *)st + 0x0c) = (s16)skip;
                    }
                }
                if (!silence) {
                    s32 idx = (s32)phase >> 12;
                    s16 *p = (s16 *)((u8 *)pcm_buf + idx * 2 + 0x800);
                    smp = (s32)p[0] - ((((s32)p[0] - (s32)p[1]) * (s32)(phase & 0xfff)) >> 12);
                    phase += pitch;
                }
                s32 env12 = (s32)voice[13] >> 12;
                dst[0] += (smp * (((s16)(voice[3] & 0xffff) * env12) >> 16)) >> 5;
                dst[1] += (smp * ((*(s16 *)((u8 *)voice + 0xe) * env12) >> 16)) >> 5;
                dst[2] += (smp * (((s16)(voice[4] & 0xffff) * env12) >> 16)) >> 5;
                dst[3] += (smp * ((*(s16 *)((u8 *)voice + 0x12) * env12) >> 16)) >> 5;
                u32 new_env; u8 new_st;
                if (sas_step_env(voice, &new_env, &new_st)) goto voice_stop;
                voice[13] = new_env;
                dst += 4;
            } while (dst != mix + 128);
            *(u32 **)((u8 *)st + 0x38) = src;
            *(u32 *)((u8 *)st + 0x48) = phase;
            break;
        }
        default:
            goto voice_stop;
        }
    } }

    if (!planar_flag || *(u8 *)(ctx + 9) == 0) {
        return (u16 *)sas_reverb_mix((u32 **)ctx, mix, (u32 *)out);
    } else {
        u32 stride = (u32)*(u8 *)(ctx + 8) * 32u;
        u16 *p0 = out;
        u16 *p1 = p0 + stride;
        u16 *p2 = p1 + stride;
        u16 *p3 = p2 + stride;
        s32 *src = mix;
        for (i = 0; i < 32; i++, src += 4) {
            *p0++ = (u16)sas_clamp16(src[0] >> 9);
            *p1++ = (u16)sas_clamp16(src[1] >> 9);
            *p2++ = (u16)sas_clamp16(src[2] >> 9);
            *p3++ = (u16)sas_clamp16(src[3] >> 9);
        }
        return p0;
    }
}

// @target 0x883230f4 0x3a0 sas_reverb_set_type
void sas_reverb_set_type(u32 *ctx, u32 flags)
{
    u32 *rv = (u32 *)ctx[0];
    s32 type = (s8)flags;

    if (flags & 0x800u) {
        s16 d;
        d = *(s16 *)(rv + 2) - *(s16 *)((u8 *)ctx + 0xe1a);
        *(s16 *)((u8 *)rv + 10) = *(s16 *)((u8 *)ctx + 0xe1a);
        *(s16 *)(rv + 3) = d;
        *(u16 *)((u8 *)rv + 0xe) = d ? 0x20 : 0;

        d = *(s16 *)(ctx + 0x387);
        *(s16 *)((u8 *)rv + 0x12) = d;
        d = *(s16 *)(rv + 4) - d;
        *(s16 *)(rv + 5) = d;
        *(u16 *)((u8 *)rv + 0x16) = d ? 0x20 : 0;

        u8 wet_dry = *(u8 *)(ctx + 0x386);
        u16 dry_tgt = (u16)((wet_dry & 1u) * 0x20u);
        d = *(s16 *)(rv + 6) - (s16)dry_tgt;
        *(u16 *)((u8 *)rv + 0x1a) = dry_tgt;
        *(s16 *)(rv + 7) = d;
        *(u16 *)((u8 *)rv + 0x1e) = d ? 0x20 : 0;

        u16 wet_tgt = (u16)((wet_dry & 2u) * 0x10u);
        d = *(s16 *)(rv + 8) - (s16)wet_tgt;
        *(u16 *)((u8 *)rv + 0x22) = wet_tgt;
        *(s16 *)(rv + 9) = d;
        *(u16 *)((u8 *)rv + 0x26) = d ? 0x20 : 0;
    }

    if (type == -1) {
        rv[10] = 0;
        return;
    }

    if (flags & 0x300u) {
        s16 p[30];
        const u32 *src = (const u32 *)((const u8 *)g_sas_reverb_presets + type * 0x3c);
        u32 *dst = (u32 *)p;
        { s32 i; for (i = 0; i < 15; i++) dst[i] = src[i]; }

        if ((u32)(type - 6) < 2u) {
            s16 dly = (s16)(((flags >> 16) & 0xffu) + 1);
            s16 d16 = (s16)(dly * 16);
            p[11] = (s16)(dly * 32 - p[1]);
            p[28] = (s16)(d16 + ((u16)p[29] >> 1));
            p[12] = (s16)(d16 - p[2]);
            p[13] = (s16)(p[14] + d16);
            p[17] = (s16)(p[18] + d16);
            p[27] = (s16)(p[29] + d16);
            p[8]  = (s16)((flags >> 24) << 8);
        }

        *(s16 *)((u8 *)rv + 0x4e) = p[3];
        *(s16 *)(rv + 0x14)       = p[4];
        *(s16 *)((u8 *)rv + 0x52) = p[5];
        *(s16 *)(rv + 0x15)       = p[6];
        *(s16 *)((u8 *)rv + 0x56) = p[7];
        *(s16 *)((u8 *)rv + 0x4a) = p[9];
        *(s16 *)(rv + 0x13)       = p[10];
        *(s16 *)(rv + 0x16)       = p[8];

        *(s16 *)((u8 *)rv + 0x5a) = (s16)(p[11] - p[13]);
        *(s16 *)((u8 *)rv + 0x62) = (s16)(p[11] - p[15]);
        *(s16 *)((u8 *)rv + 0x6a) = (s16)(p[11] - p[17]);
        *(s16 *)(rv + 0x18)       = (s16)(p[12] - p[14]);
        *(s16 *)(rv + 0x1a)       = (s16)(p[12] - p[16]);
        *(s16 *)(rv + 0x1c)       = (s16)(p[12] - p[18]);
        *(s16 *)(rv + 0x17)       = (s16)(p[19] - p[21]);
        *(s16 *)(rv + 0x19)       = (s16)(p[19] - p[23]);
        *(s16 *)(rv + 0x1b)       = (s16)(p[19] - p[25]);
        *(s16 *)((u8 *)rv + 0x5e) = (s16)(p[20] - p[22]);
        *(s16 *)((u8 *)rv + 0x66) = (s16)(p[20] - p[24]);
        *(s16 *)((u8 *)rv + 0x6e) = (s16)(p[20] - p[26]);

        { s32 k; for (k = 0; k < 4; k++) {
            u8 *base = (u8 *)rv + k * 2;
            u16 mx = *(u16 *)(base + 0x5a);
            if (mx < *(u16 *)(base + 0x62)) mx = *(u16 *)(base + 0x62);
            if (mx < *(u16 *)(base + 0x6a)) mx = *(u16 *)(base + 0x6a);
            *(u16 *)(base + 0x3e) = mx;
        } }

        *(u16 *)((u8 *)rv + 0x46) = (u16)p[27];
        *(u16 *)(rv + 0x12)       = (u16)p[28];
        *(s16 *)((u8 *)rv + 0x4a) = (s16)(p[2] << 1);
        *(u16 *)(rv + 0xd)        = 0;
        u32 a1 = (u32)((u8 *)rv + p[0] * 8 + 0x72);
        u32 a2 = a1 + (u32)(u16)p[27] * 2u;
        rv[0xc] = a2 + (u32)(u16)p[28] * 2u;
        *(s16 *)((u8 *)rv + 0x36) = (s16)(p[0] - 1);
        rv[10] = a1;
        rv[11] = a2;
        *(u16 *)(rv + 0xf)        = 0;
        *(u16 *)((u8 *)rv + 0x3a) = 0;
        *(u16 *)(rv + 0xe)        = 0;
    }

    if (flags & 0x700u) {
        u16 *p = (u16 *)((u8 *)rv + 0x72);
        u16 *end = (u16 *)(rv[0xc] + (u32)*(u16 *)((u8 *)rv + 0x4a) * 2u);
        while (p < end) *p++ = 0;
        rv[0] = 0;
        rv[1] = 0;
    }
}

// @target 0x88323494 0x834 sas_reverb_mix
u32 *sas_reverb_mix(u32 **ctx, s32 *mix_buf, u32 *out)
{
    s32 *rv = (s32 *)ctx[0];
    u32 *end = out + 32;

    if (rv[10] == 0) {
        *(u16 *)((u8 *)rv + 0x26) = 0;
        s16 wl = (s16)(((u32)*(u16 *)((u8 *)rv + 10) * (u32)*(u16 *)((u8 *)rv + 0x22)) >> 5);
        *(s16 *)((u8 *)rv + 10) = wl;
        s16 wr = (s16)(((u32)*(u16 *)((u8 *)rv + 0x12) * (u32)*(u16 *)((u8 *)rv + 0x22)) >> 5);
        *(s16 *)((u8 *)rv + 0x12) = wr;
        s16 cr = (s16)(((u32)*(u16 *)(rv + 4) * (u32)*(u16 *)(rv + 8)) >> 5);
        *(s16 *)(rv + 5) = (s16)(wr - cr);
        s16 cl = (s16)(((u32)*(u16 *)(rv + 2) * (u32)*(u16 *)(rv + 8)) >> 5);
        *(s16 *)(rv + 3) = (s16)(wl - cl);
        *(u16 *)(rv + 8) = *(u16 *)((u8 *)rv + 0x22);
        *(s16 *)(rv + 2) = cl;
        *(s16 *)(rv + 4) = cr;

        do {
            u16 c;
            if ((c = *(u16 *)((u8 *)rv + 0xe)) != 0) {
                *(u16 *)((u8 *)rv + 0xe) = (u16)(c - 1);
                *(s16 *)(rv + 2) = (s16)(*(s16 *)((u8 *)rv + 10) + (((s16)rv[3] * (s32)(c - 1)) >> 5));
            }
            if ((c = *(u16 *)((u8 *)rv + 0x16)) != 0) {
                *(u16 *)((u8 *)rv + 0x16) = (u16)(c - 1);
                *(s16 *)(rv + 4) = (s16)(*(s16 *)((u8 *)rv + 0x12) + (((s16)rv[5] * (s32)(c - 1)) >> 5));
            }
            if ((c = *(u16 *)((u8 *)rv + 0x1e)) != 0) {
                *(u16 *)((u8 *)rv + 0x1e) = (u16)(c - 1);
                *(s16 *)(rv + 6) = (s16)(*(s16 *)((u8 *)rv + 0x1a) + (((s16)rv[7] * (s32)(c - 1)) >> 5));
            }
            s32 l = (((mix_buf[0] >> 5) * (s32)*(u16 *)(rv + 6)) + ((s32)*(u16 *)(rv + 2) * (mix_buf[2] >> 12))) >> 9;
            s32 r = (((mix_buf[1] >> 5) * (s32)*(u16 *)(rv + 6)) + ((s32)*(u16 *)(rv + 4) * (mix_buf[3] >> 12))) >> 9;
            *out++ = ((u32)sas_clamp16(l) & 0xffffu) | ((u32)sas_clamp16(r) << 16);
            mix_buf += 4;
        } while (out != end);
        return out;
    }

    s32 prev_l = rv[0];
    s32 prev_r = rv[1];
    do {
        u16 c;
        if ((c = *(u16 *)((u8 *)rv + 0x26)) != 0) {
            *(u16 *)((u8 *)rv + 0x26) = (u16)(c - 2);
            *(s16 *)(rv + 8) = (s16)(*(s16 *)((u8 *)rv + 0x22) + (((s16)rv[9] * (s32)(c - 1)) >> 5));
        }
        u32 idx = *(u16 *)(rv + 0xd);
        u32 mask = *(u16 *)((u8 *)rv + 0x36);
        s16 fb = (s16)rv[0x16];
        u32 wet_gain = *(u16 *)(rv + 8);
        s16 iir = *(s16 *)((u8 *)rv + 0x4e);

        /* Left channel comb/delay */
        s32 in_l = (mix_buf[6] >> 5) * (s32)wet_gain;
        s16 d0 = *(s16 *)((u8 *)rv + ((idx - *(u16 *)((u8 *)rv + 0x3e)) & mask) * 8 + 0x72);
        s32 v0 = sas_clamp16((in_l - ((s32)*(s16 *)((u8 *)rv + ((idx - *(u16 *)((u8 *)rv + 0x6a)) & mask) * 8 + 0x72) * (s32)fb >> 4)) >> 11);
        *(s16 *)((u8 *)rv + idx * 8 + 0x72) = (s16)(d0 + (((v0 - d0) * (s32)iir) >> 11));

        s16 d1 = (s16)rv[((idx - *(u16 *)(rv + 0x10)) & mask) * 2 + 0x1d];
        s32 v1 = sas_clamp16((in_l - ((s32)(s16)rv[((idx - *(u16 *)(rv + 0x1b)) & mask) * 2 + 0x1d] * (s32)fb >> 4)) >> 11);
        *(u16 *)(rv + 0xd) = (u16)((idx + 1u) & mask);
        *(s16 *)(rv + idx * 2 + 0x1d) = (s16)(d1 + (((v1 - d1) * (s32)iir) >> 11));

        /* Left allpass 1 & 2 */
        s16 ap1 = *(s16 *)((u8 *)rv + 0x4a);
        s16 *ap1_p = (s16 *)(rv[10] + (u32)*(u16 *)(rv + 0xe) * 2u);
        s32 ap1_d = *ap1_p;
        s32 sum_l = ((((s32)*(s16 *)((u8 *)rv + ((idx - *(u16 *)((u8 *)rv + 0x62)) & mask) * 8 + 0x72) * (s32)*(s16 *)((u8 *)rv + 0x52) +
                       (s32)*(s16 *)((u8 *)rv + ((idx - *(u16 *)((u8 *)rv + 0x5a)) & mask) * 8 + 0x72) * (s32)(s16)rv[0x14] +
                       (s32)(s16)rv[((idx - *(u16 *)(rv + 0x17)) & mask) * 2 + 0x1d] * (s32)(s16)rv[0x15] +
                       (s32)(s16)rv[((idx - *(u16 *)(rv + 0x19)) & mask) * 2 + 0x1d] * (s32)*(s16 *)((u8 *)rv + 0x56)) >> 12) -
                     ((ap1_d * (s32)ap1) >> 15));
        *ap1_p = (s16)sas_clamp16(sum_l);
        u32 next_e = (u32)*(u16 *)(rv + 0xe) + 1u;
        if (next_e == *(u16 *)((u8 *)rv + 0x46)) next_e = 0;
        *(u16 *)(rv + 0xe) = (u16)next_e;

        s16 *ap2_p = (s16 *)(rv[0xc] + (u32)*(u16 *)(rv + 0xf) * 2u);
        s32 ap2_d = *ap2_p;
        s16 ap2 = (s16)rv[0x13];
        s32 out_l = (((sum_l * (s32)ap1) >> 15) + ap1_d) - ((ap2_d * (s32)ap2) >> 15);
        *ap2_p = (s16)sas_clamp16(out_l);
        mix_buf[6] = ((out_l * (s32)ap2) >> 15) + ap2_d;

        /* Right channel comb/delay */
        s32 in_r = (mix_buf[7] >> 5) * (s32)wet_gain;
        s16 d2 = (s16)rv[((idx - *(u16 *)(rv + 0x11)) & mask) * 2 + 0x1e];
        s32 v2 = sas_clamp16((in_r - ((s32)(s16)rv[((idx - *(u16 *)(rv + 0x1c)) & mask) * 2 + 0x1e] * (s32)fb >> 4)) >> 11);
        *(s16 *)(rv + idx * 2 + 0x1e) = (s16)(d2 + (((v2 - d2) * (s32)iir) >> 11));

        s16 d3 = *(s16 *)((u8 *)rv + ((idx - *(u16 *)((u8 *)rv + 0x42)) & mask) * 8 + 0x76);
        s32 v3 = sas_clamp16((in_r - ((s32)*(s16 *)((u8 *)rv + ((idx - *(u16 *)((u8 *)rv + 0x6e)) & mask) * 8 + 0x76) * (s32)fb >> 4)) >> 11);
        *(s16 *)((u8 *)rv + idx * 8 + 0x76) = (s16)(d3 + (((v3 - d3) * (s32)iir) >> 11));

        /* Right allpass 1 & 2 */
        s16 *ap1_r = (s16 *)(rv[11] + (u32)*(u16 *)((u8 *)rv + 0x3a) * 2u);
        s32 ap1_rd = *ap1_r;
        s32 sum_r = ((((s32)(s16)rv[((idx - *(u16 *)(rv + 0x1a)) & mask) * 2 + 0x1e] * (s32)*(s16 *)((u8 *)rv + 0x52) +
                       (s32)(s16)rv[((idx - *(u16 *)(rv + 0x18)) & mask) * 2 + 0x1e] * (s32)(s16)rv[0x14] +
                       (s32)*(s16 *)((u8 *)rv + ((idx - *(u16 *)((u8 *)rv + 0x5e)) & mask) * 8 + 0x76) * (s32)(s16)rv[0x15] +
                       (s32)*(s16 *)((u8 *)rv + ((idx - *(u16 *)((u8 *)rv + 0x66)) & mask) * 8 + 0x76) * (s32)*(s16 *)((u8 *)rv + 0x56)) >> 12) -
                     ((ap1_rd * (s32)ap1) >> 15));
        *ap1_r = (s16)sas_clamp16(sum_r);
        u32 next_3a = (u32)*(u16 *)((u8 *)rv + 0x3a) + 1u;
        if (next_3a == *(u16 *)(rv + 0x12)) next_3a = 0;
        *(u16 *)((u8 *)rv + 0x3a) = (u16)next_3a;

        s16 *ap2_r = (s16 *)(rv[0xc] + (u32)*(u16 *)(rv + 0xf) * 2u + 2u);
        s32 ap2_rd = *ap2_r;
        s32 out_r = (((sum_r * (s32)ap1) >> 15) + ap1_rd) - ((ap2_rd * (s32)ap2) >> 15);
        *ap2_r = (s16)sas_clamp16(out_r);
        u32 next_f = (u32)*(u16 *)(rv + 0xf) + 2u;
        if (next_f == *(u16 *)((u8 *)rv + 0x4a)) next_f = 0;
        *(u16 *)(rv + 0xf) = (u16)next_f;
        mix_buf[7] = ((out_r * (s32)ap2) >> 15) + ap2_rd;

        if ((c = *(u16 *)((u8 *)rv + 0xe)) != 0) {
            *(u16 *)((u8 *)rv + 0xe) = (u16)(c - 2);
            *(s16 *)(rv + 2) = (s16)(*(s16 *)((u8 *)rv + 10) + (((s16)rv[3] * (s32)(c - 1)) >> 5));
        }
        if ((c = *(u16 *)((u8 *)rv + 0x16)) != 0) {
            *(u16 *)((u8 *)rv + 0x16) = (u16)(c - 2);
            *(s16 *)(rv + 4) = (s16)(*(s16 *)((u8 *)rv + 0x12) + (((s16)rv[5] * (s32)(c - 1)) >> 5));
        }
        if ((c = *(u16 *)((u8 *)rv + 0x1e)) != 0) {
            *(u16 *)((u8 *)rv + 0x1e) = (u16)(c - 1);
            *(s16 *)(rv + 6) = (s16)(*(s16 *)((u8 *)rv + 0x1a) + (((s16)rv[7] * (s32)(c - 1)) >> 5));
        }
        s32 s0_l = (((prev_l + (s32)*(u16 *)(rv + 2) * mix_buf[6]) >> 1) + ((mix_buf[0] >> 4) * (s32)*(u16 *)(rv + 6))) >> 10;
        s32 s0_r = (((prev_r + (s32)*(u16 *)(rv + 4) * mix_buf[7]) >> 1) + ((mix_buf[1] >> 4) * (s32)*(u16 *)(rv + 6))) >> 10;
        out[0] = ((u32)sas_clamp16(s0_l) & 0xffffu) | ((u32)sas_clamp16(s0_r) << 16);

        if ((c = *(u16 *)((u8 *)rv + 0x1e)) != 0) {
            *(u16 *)((u8 *)rv + 0x1e) = (u16)(c - 1);
            *(s16 *)(rv + 6) = (s16)(*(s16 *)((u8 *)rv + 0x1a) + (((s16)rv[7] * (s32)(c - 1)) >> 5));
        }
        s32 s1_l = (prev_l + ((mix_buf[4] >> 4) * (s32)*(u16 *)(rv + 6))) >> 10;
        s32 s1_r = (prev_r + ((mix_buf[5] >> 4) * (s32)*(u16 *)(rv + 6))) >> 10;
        out[1] = ((u32)sas_clamp16(s1_l) & 0xffffu) | ((u32)sas_clamp16(s1_r) << 16);

        out += 2;
        mix_buf += 8;
    } while (out != end);

    rv[0] = prev_l;
    rv[1] = prev_r;
    return out;
}
