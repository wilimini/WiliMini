#include "me_types.h"

static s32 jpeg_build_huff_table(u8 *ctx, const u8 **pp, s32 rem) {
    u8 cum_cnt[16];
    const u8 *p = *pp;

    while (rem > 0) {
        u8 tc_th = *p++;
        u32 th = tc_th & 0x0fU;
        if (th > 3) return (s32)0x80650006;

        s32 base_off = (((s32)((u32)tc_th << 27) >> 31) * -0x316) + (s32)(th * 0x62c);
        s32 tbl_off = base_off + 0x200;
        s32 total = 0;
        s32 i;
        for (i = 0; i < 16; i++) {
            total += *p++;
            cum_cnt[i] = (u8)total;
        }
        if (total > 255) return (s32)0x80650005;

        s32 code = 0;
        s32 fast_end = 0;
        u32 bits = 1;
        u32 prev_bits = 8;
        s32 idx;
        for (idx = 0; idx < total; idx++) {
            u8 sym = *p++;
            u32 val = sym;
            while (cum_cnt[bits - 1] <= idx) bits++;
            u32 lo = val & 0x0fU;
            if (lo == 0) {
                val = (-val) & 0xffU;
                if (val > 0x20) val = 0x20;
            }
            if (bits < 9) {
                fast_end = code + (0x100 >> bits);
                if (fast_end > 0x100) return (s32)0x80650005;
                if (lo == 0 || (s32)(bits + lo) > 8) {
                    s32 bl = (s32)bits;
                    if ((tc_th & 0x10U) == 0) {
                        val = (u32)(-(s32)lo);
                        bl = -(s32)bits;
                    }
                    while (code < fast_end) {
                        ctx[tbl_off + code] = (u8)bl;
                        ctx[tbl_off + code + 0x100] = (u8)val;
                        code++;
                    }
                } else {
                    s32 bl = (s32)(bits + lo);
                    if ((tc_th & 0x10U) != 0) {
                        bl = (s32)(val >> 4) - bl * 16;
                    }
                    while (code < fast_end) {
                        u32 shifted = (u32)code << ((bits + 24) & 31U);
                        u32 mag = (shifted >> ((-lo) & 31U)) - ((u32)((s32)(~shifted) >> 31) >> ((-lo) & 31U));
                        ctx[tbl_off + code] = (u8)bl;
                        ctx[tbl_off + code + 0x100] = (u8)mag;
                        code++;
                    }
                }
            } else {
                if ((tc_th & 0x10U) == 0) val = (u32)(-(s32)lo);
                ctx[tbl_off + 0x2f6 + ((s32)cum_cnt[7] - idx)] = (u8)val;
                if (prev_bits < bits) {
                    if (prev_bits < 9) {
                        if (bits >= 10) {
                            s32 k;
                            for (k = 6; k > (s32)(15 - bits); k--) {
                                *(u16 *)(ctx + base_off + 0x504 - (6 - k) * 2) = 0;
                            }
                        }
                    } else {
                        s32 k;
                        for (k = (s32)(15 - prev_bits); k > (s32)(15 - bits); k--) {
                            *(u16 *)(ctx + tbl_off + 0x2f8 + k * 2) = (u16)(code << ((16 - prev_bits) & 31U));
                        }
                        *(u16 *)(ctx + tbl_off + 0x306 + (16 - prev_bits) * 2) =
                            (u16)(cum_cnt[7] + (code - idx) - 1);
                    }
                    code <<= (bits - prev_bits) & 31U;
                    prev_bits = bits;
                }
                code++;
            }
        }

        if (prev_bits == 8) {
            while (fast_end < 0x100) {
                ctx[tbl_off + fast_end] = ctx[tbl_off + fast_end - 1];
                ctx[tbl_off + fast_end + 0x100] = ctx[tbl_off + fast_end + 0xff];
                fast_end++;
            }
        } else {
            u8 fill = (u8)((s32)((tc_th & 0x10U) >> 1) * 5);
            while (fast_end < 0x100) {
                ctx[tbl_off + fast_end] = fill;
                fast_end++;
            }
            if (code - total < 0) return (s32)0x80650005;
            *(u16 *)(ctx + tbl_off + 0x306 + (16 - bits) * 2) = (u16)(cum_cnt[7] + (code - total) - 1);
            s32 k;
            for (k = (s32)(15 - prev_bits); k >= 0; k--) {
                *(u16 *)(ctx + tbl_off + 0x2f8 + k * 2) = (u16)(code << ((16 - prev_bits) & 31U));
            }
        }

        rem -= total + 0x11;
        ctx[base_off + 0x4f7] = 1;
    }
    *pp = p;
    return (rem >= 0) ? 0 : (s32)0x80650025;
}

/* @target 0x88305428 0xd64 jpeg_parse_markers */
u32 jpeg_parse_markers(u8 *ctx) {
    /* For MJPEG modes 2/3, preload standard DHT tables from ROM at 0x0035b400 */
    if ((u8)(ctx[0x1c31] - 2U) < 2U) {
        const u8 *saved = *(const u8 **)(ctx + 0x1c24);
        const u8 *rom_dht = (const u8 *)0x0035b400;
        *(const u8 **)(ctx + 0x1c24) = rom_dht;
        s32 r = jpeg_build_huff_table(ctx, &rom_dht, 0x1a0);
        *(const u8 **)(ctx + 0x1c24) = saved;
        if (r < 0) return (u32)r;
    }

    const u8 *p = *(const u8 **)(ctx + 0x1c24);
    const u8 *end = *(const u8 **)(ctx + 0x1c28);

    while (p < end) {
        if (*p != 0xff) {
            p++;
            continue;
        }
        u32 marker = p[1];
        if (marker == 0xff) {
            p++;
            continue;
        }
        if (marker == 0xd9 || marker == 0xda) {
            *(const u8 **)(ctx + 0x1c24) = p + 2;
            return marker;
        }

        const u8 *seg = p + 4;
        s32 seg_len = (((s32)p[2] << 8) | p[3]) - 2;
        if (seg_len < 0 || seg + seg_len >= end) {
            return 0x80650004U;
        }
        const u8 *next_p = seg + seg_len;
        *(const u8 **)(ctx + 0x1c24) = seg;
        u32 err = 0;

        if (marker == 0xc0) {
            /* SOF0 */
            *(u32 *)(ctx + 0x3350) = 0;
            if (seg[0] != 8) {
                err = 0x80650015U;
            } else if ((ctx[0x1c45] & 0x0fU) != 0) {
                err = 0x80650029U;
            } else {
                u16 h = (u16)(((u16)seg[1] << 8) | seg[2]);
                u16 w = (u16)(((u16)seg[3] << 8) | seg[4]);
                *(u16 *)(ctx + 0x1c4e) = h;
                *(u16 *)(ctx + 0x1c4c) = w;
                if (h == 0 || w == 0) {
                    err = 0x80650003U;
                } else {
                    u32 ncomp = seg[5];
                    if (ncomp >= 4) {
                        err = 0x80650017U;
                    } else if (seg_len != (s32)(ncomp * 3 + 6)) {
                        err = 0x80650027U;
                    } else {
                        u32 sub = ctx[0x1c45];
                        s32 mcu_w = 8, mcu_h = 8;
                        const u8 *cp = seg + 6;
                        u32 i;
                        for (i = 0; i < ncomp; i++, cp += 3) {
                            u8 *comp = ctx + i * 0x2c;
                            comp[0x1b74] = cp[0];
                            u8 hv = cp[1];
                            u32 blks;
                            if (i == 0) {
                                u32 hs = hv >> 4;
                                u32 vs = hv & 0x0fU;
                                if (hs == 0 || vs == 0 || hs == 3 || vs == 3 || hs > 4 || vs > 4) {
                                    err = 0x80650016U;
                                    break;
                                }
                                if (hs > 3) hs = 3;
                                if (vs > 3) vs = 3;
                                blks = hs * vs;
                                sub += hs * 4 + vs;
                                mcu_w = (s32)(hs << 3);
                                mcu_h = (s32)(vs << 3);
                            } else {
                                if (hv != 0x11) {
                                    err = 0x80650016U;
                                    break;
                                }
                                blks = 1;
                            }
                            if (cp[2] > 3) {
                                err = 0x80650022U;
                                break;
                            }
                            comp[0x1b75] = (u8)blks;
                            *(u8 **)(comp + 0x1b78) = ctx + (u32)cp[2] * 0x80;
                            *(u32 *)(ctx + 0x3350) += blks;
                        }
                        if (err == 0) {
                            for (; i < 4; i++) {
                                ctx[0x1b74 + i * 0x2c] = ctx[0x1b74 + (i - 1) * 0x2c];
                            }
                            *(u16 *)(ctx + 0x1c3c) = (u16)((w + mcu_w - 1) / mcu_w);
                            *(u16 *)(ctx + 0x1c3e) = (u16)((h + mcu_h - 1) / mcu_h);
                            u8 sub_byte = (u8)sub;
                            if (ncomp == 1) {
                                if ((sub & 0x0fU) != 5) err = 0x80650016U;
                                else sub_byte = 0x15;
                            } else if (ncomp == 3 && (sub & 0xf0U) == 0) {
                                u32 id3 = ((u32)ctx[0x1b74] << 16) | ((u32)ctx[0x1ba0] << 8) | ctx[0x1bcc];
                                sub_byte = (u8)(sub | ((id3 == 0x524742U) ? 0x50U : 0x20U));
                            } else if (ncomp == 4 && (sub & 0xf0U) == 0) {
                                sub_byte = 0x30;
                            }
                            if (err == 0) {
                                *(u32 *)(ctx + 0x3354) = ncomp;
                                ctx[0x1c45] = sub_byte;
                                u32 sub_lo = sub_byte & 0x0fU;
                                if (sub_lo != 9 && sub_lo != 10) {
                                    /* Prescale DQT tables for software IDCT */
                                    const u16 *scale = (const u16 *)0x0035b6c0;
                                    s32 q;
                                    for (q = 0; q < 4; q++) {
                                        s16 tmp[64];
                                        s16 *qt = (s16 *)(ctx + q * 0x80);
                                        s32 k;
                                        for (k = 0; k < 64; k++) tmp[k] = qt[k];
                                        for (k = 0; k < 64; k++) {
                                            qt[k] = (s16)(((s32)tmp[k] * (s32)scale[(u32)(k - 1) & 63U] + 0x800) >> 12);
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        } else if (marker == 0xc2) {
            ctx[0x1c47] = 1;
        } else if (marker == 0xc4) {
            const u8 *dp = seg;
            err = (u32)jpeg_build_huff_table(ctx, &dp, seg_len);
        } else if (marker == 0xdb) {
            /* DQT */
            const u8 *qp = seg;
            s32 rem = seg_len;
            while (rem > 0) {
                u8 pq_tq = *qp++;
                u32 tq = pq_tq & 0x0fU;
                if (tq > 3) { err = 0x80650007U; break; }
                s32 k;
                for (k = 0; k < 64; k++) {
                    u16 v = *qp++;
                    if (pq_tq & 0x10U) v = (u16)((v << 8) | *qp++);
                    *(u16 *)(ctx + (tq * 64 + ((u32)(k + 1) & 63U)) * 2) = v;
                }
                rem -= ((pq_tq & 0x10U) ? 0x81 : 0x41);
            }
            if (err == 0 && rem < 0) err = 0x80650024U;
        } else if (marker == 0xdd) {
            /* DRI */
            if (seg_len != 2) {
                err = 0x80650026U;
            } else {
                u16 dri = (u16)(((u16)seg[0] << 8) | seg[1]);
                ctx[0x1c44] = 0xd0;
                *(u16 *)(ctx + 0x1c42) = dri;
                *(u16 *)(ctx + 0x1c40) = dri;
            }
        } else if (marker == 0xe0 || marker == 0xe1) {
            if ((ctx[0x1c45] & 0xf0U) == 0) ctx[0x1c45] = 0x20;
        } else if (marker == 0xc9 || marker == 0xcc || marker == 0xcd) {
            return 0x80650032U;
        } else if (marker == 0xc3) {
            return 0x80650031U;
        } else if (marker > 0xc4 && marker < 0xd8) {
            return 0x80650035U;
        }

        *(const u8 **)(ctx + 0x1c24) = next_p;
        if ((s32)err < 0) return err;
        p = next_p;
    }
    return 0x80650004U;
}
