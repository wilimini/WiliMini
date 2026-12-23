#include "me_types.h"

extern void  voice_flt_86874(s32 order, u32 lpc_addr, u32 in_addr, float *out_buf, s32 len);
extern float voice_flt_85e90(const float *buf, s32 len);
extern void  voice_flt_85de0(u32 p0, u32 p1, u32 *p2);
extern void  voice_fn_85d60(u32 p0, s32 flag, u32 p2);

extern const float g_f_1_0;      /* @ 0x00340024 */
extern const float g_f_const_20; /* @ 0x00340020 */
extern const float g_f_35ab5c;
extern const float g_f_35ab60;
extern const float g_f_35ab64;
extern const float g_f_35a994;
extern const float g_f_35a97c;
extern const float g_f_35a980;
extern const u32   g_u_35a988;

void voice_music_update_score(float g30, float g10, s32 is_music, s32 prev_music,
                              s16 *p_score, s16 *p_cnt, s16 *p_bonus);

// @target 0x8838b344 0x1a4 voice_acelp_build_codevec
void voice_acelp_build_codevec(const s32 *pos_list, const float *signs, s32 npulses,
                               const float *imp_resp, float *codevec, float *filtered,
                               u32 *track_codes)
{
    int i;
    for (i = 0; i < 40; i++) {
        codevec[i] = 0.0f;
        filtered[i] = 0.0f;
    }
    for (i = 0; i < 5; i++) {
        track_codes[i] = ~0u;
    }
    float amp = g_f_1_0;
    while (npulses > 0) {
        s32 p = *pos_list++;
        u32 idx = (u32)(p / 5);
        s32 trk = p % 5;
        if (signs[p] > 0.0f) {
            codevec[p] += amp;
            const float *h = imp_resp;
            s32 k;
            for (k = p; k < 40; k++) {
                filtered[k] += *h++;
            }
        } else {
            idx += 8u;
            codevec[p] -= amp;
            const float *h = imp_resp;
            s32 k;
            for (k = p; k < 40; k++) {
                filtered[k] -= *h++;
            }
        }
        u32 cur = track_codes[trk];
        if ((s32)cur < 0) {
            track_codes[trk] = idx;
        } else {
            u32 packed;
            if (((idx ^ cur) & 8u) == 0) {
                packed = ((s32)idx < (s32)cur) ? (idx * 16u + cur) : (cur * 16u + idx);
            } else {
                packed = ((idx & 7u) < (cur & 7u)) ? (cur * 16u + idx) : (idx * 16u + cur);
            }
            track_codes[trk] = packed | 0x100u;
        }
        npulses--;
    }
}

// @target 0x8838b4e8 0x108 voice_acelp_pack_3pulses
s32 voice_acelp_pack_3pulses(u32 a, u32 b, u32 c)
{
    u32 tmp;
    if ((b & 7u) < (a & 7u)) { tmp = a; a = b; b = tmp; }
    if ((c & 7u) < (a & 7u)) { tmp = a; a = c; c = tmp; }
    if ((c & 7u) < (b & 7u)) { tmp = b; b = c; c = tmp; }

    s32 sbits = (s32)(((a >> 1) & 4u) + ((b >> 2) & 2u) + ((c >> 3) & 1u));
    switch (sbits) {
    case 0: case 7:
        return (s32)((a & 7u) * 128u + (b & 7u) * 16u + c);
    case 1: case 6:
        return (s32)((c & 7u) * 128u + (a & 7u) * 16u + b);
    case 2: case 5:
        return (s32)((b & 7u) * 128u + (a & 7u) * 16u + c);
    case 3: case 4:
        return (s32)((b & 7u) * 128u + (c & 7u) * 16u + a);
    default:
        return 0;
    }
}

// @target 0x8838b5f0 0x370 voice_music_detect_frame
void voice_music_detect_frame(u32 in_addr, u32 lpc10_addr, u32 lpc30_addr, s32 *out_music,
                              const float *lsf_prev, const float *lsf_cur, u32 p6, s32 prev_music,
                              u32 p8, u32 *p9, s16 *p_score, s16 *p_cnt, s16 *p_bonus, u32 ctx_addr)
{
    float res0[40], res1[40];
    float *in_f = (float *)in_addr;

    voice_flt_86874(30, lpc30_addr + 0x7cu, in_addr, res0, 80);
    float g30_a = voice_flt_85e90(in_f, 80) - voice_flt_85e90(res0, 80);

    voice_flt_85de0(lpc30_addr, p8, p9);
    voice_flt_86874(30, lpc30_addr, in_addr, res0, 40);
    voice_flt_86874(30, lpc30_addr + 0x7cu, in_addr + 0xa0u, res1, 40);
    float g30_b = voice_flt_85e90(in_f, 80) - voice_flt_85e90(res0, 80);

    voice_flt_86874(10, lpc10_addr, in_addr, res0, 40);
    voice_flt_86874(10, lpc10_addr + 0x2cu, in_addr + 0xa0u, res1, 40);
    float g10 = voice_flt_85e90(in_f, 80) - voice_flt_85e90(res0, 80);

    s16 sc = *p_score;
    float thr = g10 - ((float)sc * g_f_35ab5c + g_f_1_0);
    if (thr < g30_b && thr < g30_a && g30_a > 0.0f && g30_b > 0.0f && sc >= 13000) {
        *out_music = 1;
    } else {
        *out_music = 0;
    }

    float dist = 0.0f;
    int i;
    for (i = 0; i < 10; i++) {
        float d = lsf_cur[i] - lsf_prev[i];
        dist += d * d;
    }
    float dist_thr = (sc >= 32000) ? g_f_35ab60 : 0.0f;
    if (dist < dist_thr && *out_music == 0 && prev_music == 1 && g30_a > 0.0f && g30_b > 0.0f) {
        *out_music = 1;
    }

    float ener = voice_flt_85e90(in_f, 80);
    if (ener < g_f_35a994) {
        *out_music = 0;
        if (*p_score > 13000) {
            *p_score = 13000;
        }
    } else {
        voice_fn_85d60(p6, *out_music, ctx_addr + 0x16f4u);
        voice_music_update_score(g30_a, g10, *out_music, prev_music, p_score, p_cnt, p_bonus);
    }

    if (*out_music == 0) {
        *p9 = g_u_35a988;
    }
}

// @target 0x8838b960 0x26c voice_music_update_score
void voice_music_update_score(float g30, float g10, s32 is_music, s32 prev_music,
                              s16 *p_score, s16 *p_cnt, s16 *p_bonus)
{
    s16 sc = *p_score;
    if (is_music == 1) {
        s16 c = (s16)(*p_cnt + 1);
        if (c > 21) c = 21;
        *p_cnt = c;
        s16 b = (*p_bonus > 0x7f04) ? 0x7fff : (s16)(*p_bonus + 250);
        *p_bonus = b;
        if (c == 20) {
            sc = (sc > 0x763a) ? 0x7fff : (s16)(sc + 2500);
            *p_score = sc;
        } else if (c >= 21) {
            sc = (s16)(sc + 500);
            *p_score = sc;
        }
    } else if (is_music == 0 && prev_music == 1) {
        if (*p_cnt < 20) {
            sc = (s16)(sc - (5000 - *p_bonus));
            *p_score = sc;
        }
        *p_cnt = 0;
        *p_bonus = 0;
    }

    if (sc < 13000) {
        if (g30 > g10 + g_f_35a97c)      sc = (s16)(sc + 3200);
        else if (g30 > g10 + g_f_35a980) sc = (s16)(sc + 2400);
        else if (g30 > g10 + g_f_const_20) sc = (s16)(sc + 1600);
        else if (g30 > g10 + g_f_1_0)    sc = (s16)(sc + 800);
        else if (g30 > g10)              sc = (s16)(sc + 400);
        *p_score = sc;
    }

    if (g30 < g10 - g_f_35ab64)          sc = (s16)(sc - 6400);
    else if (g30 < g10 - g_f_35a97c)     sc = (s16)(sc - 3200);
    else if (g30 < g10 - g_f_35a980)     sc = (s16)(sc - 1600);
    else if (g30 < g10 - g_f_const_20)   sc = (s16)(sc - 800);
    else if (g30 < g10 - g_f_1_0)        sc = (s16)(sc - 400);

    if (sc > 32000) sc = 32000;
    else if (sc < 0) sc = 0;
    *p_score = sc;
}

// @target 0x8838bbcc 0x44 voice_music_reset_frame
void voice_music_reset_frame(u32 *p0, u32 *p1, u32 *p2, s16 *p_score)
{
    if (*p_score > 10000) {
        s16 s = (s16)(*p_score - 2621);
        *p_score = (s < 10000) ? 10000 : s;
    }
    *p0 = 0;
    *p2 = g_u_35a988;
    *p1 = 0;
}
