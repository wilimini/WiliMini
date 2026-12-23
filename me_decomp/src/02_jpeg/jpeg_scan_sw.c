#include "me_types.h"

static inline u32 ror32(u32 v, u32 n) {
    n &= 31U;
    return (v >> n) | (v << ((32U - n) & 31U));
}

static inline u32 jpeg_sw_refill(u32 bits, s32 *cnt_p, const u8 **pp, const u8 *end) {
    s32 cnt = *cnt_p - 24;
    *cnt_p = cnt;
    u32 cur = ror32(bits, (u32)cnt);
    const u8 *p = *pp;
    if (p < end) {
        u32 b0 = p[0];
        u32 b1 = p[1];
        cur = (cur & 0xffff00ffU) | (b0 << 8);
        if (b0 == 0xff) {
            if (b1 != 0) goto done;
            p++;
            b1 = p[1];
        }
        cur = (cur & 0xffff0000U) | (b0 << 8) | b1;
        u8 b2 = p[2];
        if (b1 == 0xff) {
            p++;
            if (b2 != 0) goto done;
            b2 = p[2];
        }
        cur = (cur & 0x00ff0000U) | (b0 << 8) | b1 | ((u32)b2 << 24);
        if (b2 == 0xff) {
            p++;
            if (p[2] != 0) p -= 2;
        }
        p += 3;
    }
done:
    *pp = p;
    return ror32(cur, (u32)(-cnt));
}

static inline s8 jpeg_sw_slow_huff(const u8 *tbl, u32 code16, u32 *out_shift) {
    u32 idx = (code16 < *(const u16 *)(tbl + 0x304)) ? 1U : 0U;
    u32 s = idx + 6;
    if (code16 >= *(const u16 *)(tbl + 0x302)) {
        s = idx + 5;
        if (code16 >= *(const u16 *)(tbl + 0x300)) {
            s = idx + 4;
            if (code16 >= *(const u16 *)(tbl + 0x2fe)) {
                s = idx + 3;
                if (code16 >= *(const u16 *)(tbl + 0x2fc)) {
                    s = idx + 2;
                    if (code16 >= *(const u16 *)(tbl + 0x2fa)) {
                        s = idx + 1;
                        if (code16 >= *(const u16 *)(tbl + 0x2f8)) s = idx;
                    }
                }
            }
        }
    }
    *out_shift = s;
    u32 base = *(const u16 *)(tbl + 0x306 + s * 2);
    return (s8)tbl[0x2f7 + (base - (code16 >> s))];
}

static inline u8 clamp_pix(s32 v, s32 lo) {
    v += 0x2020;
    if (v < lo) v = lo;
    if (v > 0x3fff) v = 0x3fff;
    return (u8)(v >> 6);
}

static inline u32 pack4(u8 a, u8 b, u8 c, u8 d) {
    return (u32)a | ((u32)b << 8) | ((u32)c << 16) | ((u32)d << 24);
}

/* @target 0x883041bc 0xefc jpeg_decode_scan_sw_idct */
s32 jpeg_decode_scan_sw_idct(u8 *ctx) {
    s16 blk[64] __attribute__((aligned(64)));
    u32 max_pos = 0;
    s32 bit_cnt = (s8)ctx[0x1c30];
    u32 bits = *(u32 *)(ctx + 0x1c2c);
    s32 mcu_x = -(s32)(*(u16 *)(ctx + 0x1c34));
    u32 visible_w = *(u16 *)(ctx + 0x1c38);
    if ((s32)(*(s16 *)(ctx + 0x1c32)) < (s32)(u32)(*(u16 *)(ctx + 0x1c36))) {
        visible_w = 0;
    }

    __asm__ volatile ("cache 0x1c, 0(%0)" :: "r"(&blk[0]));
    __asm__ volatile ("cache 0x1c, 64(%0)" :: "r"(&blk[0]));
    {
        s32 i;
        for (i = 0; i < 64; i++) blk[i] = 0;
    }

    const u8 *zz_off = (const u8 *)0x0035b5fe;
    const u8 *end = *(const u8 **)(ctx + 0x1c28);
    s32 lo_clamp = (ctx[0x1c31] != 0) ? 1 : 0;
    s32 x_limit = (s32)(*(u16 *)(ctx + 0x1c3c)) - (s32)(*(u16 *)(ctx + 0x1c34));
    s32 err = 0;

    for (;;) {
        u32 comp_idx = 0;
        u8 *comp = *(u8 **)(ctx + 0x1ab0);
        while (comp != 0) {
            const u8 *dc_tbl = *(const u8 **)(comp + 8);
            s16 *qt = *(s16 **)(comp + 4);
            const u8 *p = *(const u8 **)(ctx + 0x1c24);
            s16 dc = *(s16 *)(comp + 2);

            u32 top8 = bits >> 24;
            s32 nbits = (s8)dc_tbl[top8];
            s8 val = (s8)dc_tbl[top8 + 0x100];
            if (nbits <= 0) {
                bit_cnt -= nbits;
                if (nbits == 0) {
                    bit_cnt += 8;
                    bits <<= 8;
                    if (bit_cnt >= 0) bits = jpeg_sw_refill(bits, &bit_cnt, &p, end);
                    u32 s;
                    val = jpeg_sw_slow_huff(dc_tbl, (top8 << 8) | (bits >> 24), &s);
                    nbits = (s32)s - 8;
                    bit_cnt -= nbits;
                }
                bits = ror32(bits, (u32)nbits);
                if (bit_cnt >= 0) bits = jpeg_sw_refill(bits, &bit_cnt, &p, end);
                s32 sgn = (s32)bits >> 31;
                u32 cat = (u32)(s32)val;
                if (cat != 0) {
                    bit_cnt -= (s32)cat;
                    u16 raw = (u16)(bits >> (cat & 31U));
                    bits = ror32(bits, cat);
                    if (bit_cnt > 0) {
                        bits = jpeg_sw_refill(bits, &bit_cnt, &p, end);
                        if (bit_cnt > -16) raw = (u16)((raw & 0xff00U) | (bits & 0xffU));
                    }
                    dc = (s16)(dc + (s16)((raw - (u16)((0xffffffffU - (u32)sgn) >> (cat & 31U))) * qt[1]));
                    *(s16 *)(comp + 2) = dc;
                }
            } else {
                bit_cnt += nbits;
                bits <<= (nbits & 31U);
                dc = (s16)(dc + (s16)val * qt[1]);
                *(s16 *)(comp + 2) = dc;
                if (bit_cnt >= 0) bits = jpeg_sw_refill(bits, &bit_cnt, &p, end);
            }
            blk[0] = dc;

            const u8 *ac_tbl = *(const u8 **)(comp + 12);
            s32 k = -63;
            do {
                top8 = bits >> 24;
                s32 entry = (s8)ac_tbl[top8];
                u8 sym = ac_tbl[top8 + 0x100];
                s32 hi = entry >> 4;
                if (entry < 0) {
                    k += 1 + (entry & 0x0f);
                    s16 *qptr = (s16 *)(((u32)qt & ~0x7eU) | (((u32)k & 63U) << 1));
                    u32 pos = zz_off[(u32)k];
                    bit_cnt -= hi;
                    bits = ror32(bits, (u32)hi);
                    if (pos > max_pos) max_pos = pos;
                    *(s16 *)((u8 *)blk + pos) = (s16)((s8)sym * (*qptr));
                    if (bit_cnt > 0) bits = jpeg_sw_refill(bits, &bit_cnt, &p, end);
                } else {
                    bits <<= (entry & 31U);
                    if (hi != 0) {
                        bit_cnt += 8;
                        if (bit_cnt >= 0) bits = jpeg_sw_refill(bits, &bit_cnt, &p, end);
                        u32 s;
                        sym = (u8)jpeg_sw_slow_huff(ac_tbl, (top8 << 8) | (bits >> 24), &s);
                        entry = 8 - (s32)s;
                        bits <<= (entry & 31U);
                    }
                    bit_cnt += entry;
                    u32 cat = sym & 0x0fU;
                    if (bit_cnt >= 0) bits = jpeg_sw_refill(bits, &bit_cnt, &p, end);
                    if (cat == 0) {
                        if (sym == 0x10) k += 16;
                        else k = (s32)(s8)sym;
                    } else {
                        s32 sgn = (s32)bits >> 31;
                        u32 ncat = (u32)(-(s32)cat);
                        bit_cnt += (s32)cat;
                        u16 raw = (u16)(bits >> (ncat & 31U));
                        bits = ror32(bits, ncat);
                        if (bit_cnt > 0) {
                            bits = jpeg_sw_refill(bits, &bit_cnt, &p, end);
                            if (bit_cnt > -16) raw = (u16)((raw & 0xff00U) | (bits & 0xffU));
                        }
                        k += 1 + (s32)(sym >> 4);
                        s16 *qptr = (s16 *)(((u32)qt & ~0x7eU) | (((u32)k & 63U) << 1));
                        u32 pos = zz_off[(u32)k];
                        if (pos > max_pos) max_pos = pos;
                        *(s16 *)((u8 *)blk + pos) =
                            (s16)((raw - (u16)((0xffffffffU - (u32)sgn) >> (ncat & 31U))) * (*qptr));
                    }
                }
            } while (k < 0);

            if (k != 0) {
                err = (s32)0x80650009;
                *(u16 *)(ctx + 0x1c32) = 0xffffU;
                goto unlock_exit;
            }
            *(const u8 **)(ctx + 0x1c24) = p;

            if ((u32)mcu_x < visible_w) {
                /* 1D Row IDCT */
                s32 r;
                s32 max_row = (s32)(max_pos >> 4);
                for (r = 0; r <= max_row; r++) {
                    s16 *row = &blk[r * 8];
                    if (row[1] == 0 && row[2] == 0 && row[3] == 0 && row[4] == 0 &&
                        row[5] == 0 && row[6] == 0 && row[7] == 0) {
                        s16 v = row[0];
                        if (v != 0) {
                            row[1] = row[2] = row[3] = row[4] = row[5] = row[6] = row[7] = v;
                        }
                    } else {
                        s32 s0 = row[0], s1 = row[1], s2 = row[2], s3 = row[3];
                        s32 s4 = row[4], s5 = row[5], s6 = row[6], s7 = row[7];
                        s32 t0 = s0 + s4, t1 = s0 - s4;
                        s32 t2 = s2 + s6, t3 = (((s2 - s6) * 0x5a82) >> 14) - t2;
                        s32 e0 = t0 + t2, e3 = t0 - t2, e1 = t1 + t3, e2 = t1 - t3;
                        s32 o0 = s5 - s3, o1 = s1 - s7, o2 = o0 + o1;
                        s32 o3 = s5 + s3, o4 = s1 + s7, o5 = o4 + o3;
                        s32 z1 = ((o0 * 0xa73d + o2 * -0x7642) >> 14) + o5;
                        s32 z2 = (((o4 - o3) * 0x5a82) >> 14) + z1;
                        s32 z3 = ((o1 * 0x4546 + o2 * -0x7642) >> 14) + z2;
                        row[0] = (s16)(e0 - o5); row[1] = (s16)(e1 + z1);
                        row[2] = (s16)(e2 - z2); row[3] = (s16)(e3 + z3);
                        row[4] = (s16)(e3 - z3); row[5] = (s16)(e2 + z2);
                        row[6] = (s16)(e1 - z1); row[7] = (s16)(e0 + o5);
                    }
                }

                /* 1D Column IDCT + Store to planar output */
                u32 *dst = *(u32 **)(comp + 0x10);
                s32 stride = *(s32 *)(comp + 0x14);
                s32 step = (s32)comp[0x19];
                s32 c;
                s16 *col = &blk[8];
                for (c = 0; c < 8; c++) {
                    col = (s16 *)((u8 *)col - step);
                    if (max_pos < 0x10) {
                        u8 px = clamp_pix(col[0], lo_clamp);
                        u32 w = pack4(px, px, px, px);
                        dst[0] = w; dst[1] = w;
                    } else if (max_pos < 0x20) {
                        s32 c0 = col[0], c1 = col[8];
                        s32 a = (c1 * 0x0cbb) >> 14, b = (c1 * 0x2441) >> 14, d = (c1 * 0x3642) >> 14;
                        dst[0] = pack4(clamp_pix(c0 + c1, lo_clamp), clamp_pix(c0 + d, lo_clamp),
                                       clamp_pix(c0 + b, lo_clamp), clamp_pix(c0 + a, lo_clamp));
                        dst[1] = pack4(clamp_pix(c0 - a, lo_clamp), clamp_pix(c0 - b, lo_clamp),
                                       clamp_pix(c0 - d, lo_clamp), clamp_pix(c0 - c1, lo_clamp));
                    } else if (max_pos < 0x30) {
                        s32 c0 = col[0], c1 = col[8], c2 = col[16];
                        s32 t = (c2 * 0x1a82) >> 14;
                        s32 a = (c1 * 0x0cbb) >> 14, b = (c1 * 0x2441) >> 14, d = (c1 * 0x3642) >> 14;
                        dst[0] = pack4(clamp_pix(c0 + t + c1, lo_clamp), clamp_pix(c0 + c2 + d, lo_clamp),
                                       clamp_pix(c0 - c2 + b, lo_clamp), clamp_pix(c0 - t + a, lo_clamp));
                        dst[1] = pack4(clamp_pix(c0 - t - a, lo_clamp), clamp_pix(c0 - c2 - b, lo_clamp),
                                       clamp_pix(c0 + c2 - d, lo_clamp), clamp_pix(c0 + t - c1, lo_clamp));
                    } else {
                        s32 s0 = col[0],  s1 = col[8],  s2 = col[16], s3 = col[24];
                        s32 s4 = col[32], s5 = col[40], s6 = col[48], s7 = col[56];
                        s32 t0 = s0 + s4, t1 = s0 - s4;
                        s32 t2 = s2 + s6, t3 = (((s2 - s6) * 0x5a82) >> 14) - t2;
                        s32 e0 = t0 + t2, e3 = t0 - t2, e1 = t1 + t3, e2 = t1 - t3;
                        s32 o0 = s5 - s3, o1 = s1 - s7, o2 = o0 + o1;
                        s32 o3 = s5 + s3, o4 = s1 + s7, o5 = o4 + o3;
                        s32 z1 = ((o0 * 0xa73d + o2 * -0x7642) >> 14) + o5;
                        s32 z2 = (((o4 - o3) * 0x5a82) >> 14) + z1;
                        s32 z3 = ((o1 * 0x4546 + o2 * -0x7642) >> 14) + z2;
                        dst[0] = pack4(clamp_pix(e0 + o5, lo_clamp), clamp_pix(e1 - z1, lo_clamp),
                                       clamp_pix(e2 + z2, lo_clamp), clamp_pix(e3 - z3, lo_clamp));
                        dst[1] = pack4(clamp_pix(e3 + z3, lo_clamp), clamp_pix(e2 - z2, lo_clamp),
                                       clamp_pix(e1 + z1, lo_clamp), clamp_pix(e0 - o5, lo_clamp));
                    }
                    dst = (u32 *)((u8 *)dst + stride);
                }

                /* Zero used block lines */
                {
                    s32 z;
                    for (z = 0; z <= max_row * 8 + 7; z++) blk[z] = 0;
                }
                *(u32 *)(comp + 0x10) += *(u32 *)(ctx + 0x1b14 + comp_idx * 4);
                max_pos = 0;
            }

            comp_idx++;
            comp = *(u8 **)(ctx + 0x1ab0 + comp_idx * 4);
        }

        /* Restart interval check */
        s16 rst = *(s16 *)(ctx + 0x1c42);
        if (rst != 0) {
            *(s16 *)(ctx + 0x1c42) = (s16)(rst - 1);
            if (rst == 1) {
                const u8 *p = *(const u8 **)(ctx + 0x1c24);
                s32 lim = 0x600;
                for (;;) {
                    if (p + 1 >= end) { err = (s32)0x80650036; *(u16 *)(ctx + 0x1c32) = 0xffffU; goto unlock_exit; }
                    if (*p == 0xff) break;
                    p++;
                    if (--lim < 1) { err = (s32)0x80650036; *(u16 *)(ctx + 0x1c32) = 0xffffU; goto unlock_exit; }
                }
                u8 code = p[1];
                if (code != ctx[0x1c44]) {
                    if (code == 0xd9) {
                        err = 0xd9;
                        *(const u8 **)(ctx + 0x1c24) = p;
                    } else {
                        err = (s32)0x80650036;
                        *(u16 *)(ctx + 0x1c32) = 0xffffU;
                    }
                    goto unlock_exit;
                }
                *(u16 *)(ctx + 0x1c42) = *(u16 *)(ctx + 0x1c40);
                p += 2;
                ctx[0x1c44] = (u8)((code + 1U) & 0xf7U);
                *(u16 *)(ctx + 0x1b76) = 0;
                *(u16 *)(ctx + 0x1ba2) = 0;
                *(u16 *)(ctx + 0x1bce) = 0;
                *(u16 *)(ctx + 0x1bfa) = 0;
                bits = 0;
                s32 sh = 24;
                while (sh >= 0 && p < end) {
                    bits |= (u32)(*p) << sh;
                    sh -= 8;
                    if (*p == 0xff) {
                        if (p[1] != 0) p -= 2;
                        p++;
                    }
                    p++;
                }
                *(const u8 **)(ctx + 0x1c24) = p;
                bit_cnt = -24;
                *(u32 *)(ctx + 0x1c2c) = bits;
            }
        }

        if (++mcu_x >= x_limit) {
            *(u32 *)(ctx + 0x1c2c) = bits;
            *(s16 *)(ctx + 0x1c32) = (s16)(*(s16 *)(ctx + 0x1c32) + 1);
            ctx[0x1c30] = (u8)bit_cnt;
            err = 0;
            break;
        }
    }

unlock_exit:
    __asm__ volatile ("cache 0x16, 0(%0)" :: "r"(&blk[0]));
    __asm__ volatile ("cache 0x16, 64(%0)" :: "r"(&blk[0]));
    return err;
}
