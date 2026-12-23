#include "me_types.h"

/* Sony KL4E (LZ + adaptive 8-bit range coder) decompressor.
 * Error codes:
 *   -0x7ffffefc (0x80000104): destination buffer overflow
 *   -0x7ffffef8 (0x80000108): invalid match distance / stream error
 */

static inline u32 rc_bit(u32 *range_p, u32 *code_p, const u8 **in_p, u8 *prob_p, u32 shift, u32 add) {
    u32 range = *range_p;
    u32 code = *code_p;
    u8 p = *prob_p;
    if ((range >> 24) == 0) {
        code = (code << 8) | (u32)(*(*in_p)++);
        range <<= 8;
    }
    u32 bound = (range >> 8) * (u32)p;
    u32 new_p = (u32)p - ((u32)p >> shift);
    if (code < bound) {
        *range_p = bound;
        *code_p = code;
        *prob_p = (u8)(new_p + add);
        return 1;
    } else {
        *range_p = range - bound;
        *code_p = code - bound;
        *prob_p = (u8)new_p;
        return 0;
    }
}

/* @target 0x8838be64 0x904 kl4e_decompress */
s32 kl4e_decompress(void *dst, u32 dst_size, const void *src, u32 *out_end) {
    u8 *out = (u8 *)dst;
    u8 *out_end_lim = out + dst_size;
    const u8 *in = (const u8 *)src;
    s32 hdr = (s32)(s8)in[0];
    u32 code = ((u32)in[1] << 24) | ((u32)in[2] << 16) | ((u32)in[3] << 8) | (u32)in[4];
    in += 5;

    /* Raw uncompressed stream when bit 7 of header byte is set */
    if (hdr < 0) {
        if (out + code >= out_end_lim) {
            return (s32)0x80000104;
        }
        u8 *target = out + code;
        while (out != target) {
            *++out = *in++;
        }
        if (out_end) {
            *out_end = (u32)in;
        }
        return (s32)(out - (u8 *)dst);
    }

    /* Probability model tables on stack (matches 0x1608 frame layout) */
    u8 lit_probs[8][255];
    u8 state_probs[8 * 8];
    u8 dist_tree_probs[256 + 64];
    u32 dist_extra_probs[52];
    u8 len_lo_probs[256];
    u8 len_mid_probs[256];
    u8 len_hi_probs[256];
    u8 len_ext_probs[256];

    u32 init_p = 0x80U - (((u32)hdr & 0x1fU) >> 3) * 0x10U;
    u32 fill = init_p | (init_p << 8) | (init_p << 16) | (init_p << 24);
    u32 i;
    for (i = 0; i < sizeof(lit_probs); i += 4) *(u32 *)((u8 *)lit_probs + i) = fill;
    for (i = 0; i < sizeof(state_probs); i += 4) *(u32 *)(state_probs + i) = fill;
    for (i = 0; i < sizeof(dist_tree_probs); i += 4) *(u32 *)(dist_tree_probs + i) = fill;
    for (i = 0; i < 52; i++) dist_extra_probs[i] = fill;
    for (i = 0; i < 256; i += 4) {
        *(u32 *)(len_lo_probs + i) = fill;
        *(u32 *)(len_mid_probs + i) = fill;
        *(u32 *)(len_hi_probs + i) = fill;
        *(u32 *)(len_ext_probs + i) = fill;
    }

    u32 range = 0xffffffffU;
    u32 prev_byte = 0;
    u32 state = 0;
    u32 lit_shift = (u32)hdr & 7U;

    for (;;) {
        /* Decode literal byte */
        u32 ctx = (((prev_byte & ~0x700U) | (((u32)out & 7U) << 8)) >> lit_shift) & 7U;
        u32 sym = 1;
        do {
            u32 bit = rc_bit(&range, &code, &in, &lit_probs[ctx][sym - 1], 3, 0x1f);
            sym = (sym << 1) | bit;
        } while (sym < 0x100U);

        prev_byte = sym & 0xffU;
        *out++ = (u8)prev_byte;

        /* Loop while next flag indicates a match */
        for (;;) {
            if (rc_bit(&range, &code, &in, &state_probs[state], 4, 0x0f) == 0) {
                if (state > 0) state--;
                if (out == out_end_lim) return (s32)0x80000104;
                break; /* decode next literal */
            }

            /* Decode match length class (0..6) */
            s32 len_cls = -1;
            u32 st = state;
            for (;;) {
                u32 bit = rc_bit(&range, &code, &in, &state_probs[st + 8], 4, 0x0f);
                if (bit == 0) {
                    if (len_cls < 0) goto short_dist;
                    break;
                }
                len_cls++;
                st += 8;
                if (len_cls == 5) break;
            }

            /* Decode match length */
            u32 lctx = ((u32)len_cls << 5) | ((((u32)out << (len_cls & 31)) & 3U) << 3) | ((st + 8) & 7U);
            s32 extra = len_cls - 3;
            u32 len_hi = 1;
            if (extra >= 0) {
                len_hi = 2 + rc_bit(&range, &code, &in, &len_ext_probs[lctx], 3, 0x1f);
                if (extra > 0) {
                    len_hi = (len_hi << 1) | rc_bit(&range, &code, &in, &len_ext_probs[lctx], 3, 0x1f);
                    s32 rem = extra - 1;
                    while (rem > 0) {
                        if ((range >> 24) == 0) {
                            code = (code << 8) | (u32)(*in++);
                            range <<= 8;
                        }
                        range >>= 1;
                        u32 b = (code < range) ? 1U : 0U;
                        if (!b) code -= range;
                        len_hi = (len_hi << 1) | b;
                        rem--;
                    }
                }
            }

            u32 match_len = (len_hi << 1) | rc_bit(&range, &code, &in, &len_lo_probs[lctx], 3, 0x1f);
            if (len_cls > 0) {
                match_len = (match_len << 1) | rc_bit(&range, &code, &in, &len_mid_probs[lctx], 3, 0x1f);
                if (len_cls != 1) {
                    match_len = (match_len << 1) | rc_bit(&range, &code, &in, &len_hi_probs[lctx], 3, 0x1f);
                    if (match_len == 0xffU) {
                        /* End of stream marker */
                        if (out_end) *out_end = (u32)in;
                        return (s32)(out - (u8 *)dst);
                    }
                }
            } else if ((match_len & 1U) == 0) {
                goto short_dist;
            }

            /* Decode match distance slot */
            {
                u32 dslot = 8;
                u32 lim = 0x100;
                u8 *dtree = dist_tree_probs + len_cls;
                s32 slot_idx;
                for (;;) {
                    u32 bit = rc_bit(&range, &code, &in, &dtree[dslot], 3, 0x1f);
                    dslot = (dslot << 1) + (bit ? 8U : 0U);
                    slot_idx = (s32)dslot - (s32)lim;
                    if (slot_idx >= 0) break;
                }
                u32 dist;
                if (slot_idx == 0) {
                    dist = 0;
                    if (out == (u8 *)dst) return (s32)0x80000108;
                } else {
                    slot_idx -= 8;
                    s32 dcls = slot_idx >> 3;
                    s32 dextra = dcls - 3;
                    u32 dp = dist_extra_probs[slot_idx >> 2];
                    u32 dhi = 1;
                    if (dextra >= 0) {
                        u8 p3 = (u8)(dp >> 24);
                        dhi = 2 + rc_bit(&range, &code, &in, &p3, 3, 0x1f);
                        if (dextra > 0) {
                            dhi = (dhi << 1) | rc_bit(&range, &code, &in, &p3, 3, 0x1f);
                            s32 rem = dextra - 1;
                            while (rem > 0) {
                                if ((range >> 24) == 0) {
                                    code = (code << 8) | (u32)(*in++);
                                    range <<= 8;
                                }
                                range >>= 1;
                                u32 b = (code < range) ? 1U : 0U;
                                if (!b) code -= range;
                                dhi = (dhi << 1) | b;
                                rem--;
                            }
                        }
                        dp = (dp & 0x00ffffffU) | ((u32)p3 << 24);
                    }
                    u8 p0 = (u8)(dp & 0xffU);
                    dist = (dhi << 1) | rc_bit(&range, &code, &in, &p0, 3, 0x1f);
                    dp = (dp & 0xffffff00U) | (u32)p0;
                    if (dcls > 0) {
                        u8 p1 = (u8)((dp >> 8) & 0xffU);
                        dist = (dist << 1) | rc_bit(&range, &code, &in, &p1, 3, 0x1f);
                        dp = (dp & 0xffff00ffU) | ((u32)p1 << 8);
                        if (dcls > 1) {
                            u8 p2 = (u8)((dp >> 16) & 0xffU);
                            dist = (dist << 1) | rc_bit(&range, &code, &in, &p2, 3, 0x1f);
                            dp = (dp & 0xff00ffffU) | ((u32)p2 << 16);
                        }
                    }
                    dist_extra_probs[slot_idx >> 2] = dp;
                    if ((u32)(out - (u8 *)dst) <= dist) return (s32)0x80000108;
                }

                /* Copy match bytes */
                u8 *match_end = out + match_len;
                u8 *copy_src = out - dist - 1;
                if (match_end >= out_end_lim) return (s32)0x80000104;
                if (match_end <= (u8 *)(((u32)(out_end_lim - 0x40)) & ~0x3fU)) {
                    __asm__ volatile ("cache 0x18, 0x40(%0)" :: "r"(out));
                }
                state = 6U | ((u32)match_end & 1U);
                while (out < match_end) {
                    *out++ = *copy_src++;
                }
                prev_byte = (u32)out[-1];
                continue;
            }

short_dist:
            {
                u32 dslot = 8;
                u32 lim = 0x40;
                u8 *dtree = dist_tree_probs;
                s32 slot_idx;
                for (;;) {
                    u32 bit = rc_bit(&range, &code, &in, &dtree[dslot], 3, 0x1f);
                    dslot = (dslot << 1) + (bit ? 8U : 0U);
                    slot_idx = (s32)dslot - (s32)lim;
                    if (slot_idx >= 0) break;
                }
                u32 dist = (u32)(slot_idx >> 3);
                if ((u32)(out - (u8 *)dst) <= dist) return (s32)0x80000108;
                if (out + 2 >= out_end_lim) return (s32)0x80000104;
                u8 *copy_src = out - dist - 1;
                *out++ = *copy_src++;
                *out++ = *copy_src++;
                prev_byte = (u32)out[-1];
                state = 6U | ((u32)out & 1U);
            }
        }
    }
}
