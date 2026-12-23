#include "me_types.h"

extern void me_bus_clk_enable(void);
extern void me_bus_clk_disable(void);
extern void me_vme_bus_enable(void);
extern void me_vme_bus_disable(void);
extern s32 vme_status_bit9(void);
extern s32 vme_status_bit11(void);
extern void jpeg_csc_helper_209b4(void);
extern void jpeg_csc_helper_209d0(void);
extern void jpeg_vme_upload_coeffs(void *buf, s32 mcu_cnt, s32 blk_per_mcu);
extern void jpeg_vme_kick_idct(s32 mcu_cnt, u8 *ctx);
extern void jpeg_vme_readback_ycbcr(u32 mcu_cnt, u8 *ctx);
extern void jpeg_vme_build_dma_desc(u8 *ctx, s32 mcu_cnt, u8 *desc_base, s32 slot);
extern void jpeg_vme_pipeline_step(u8 *ctx, s32 mcu_cnt, void *coeff_buf);
extern u32 jpeg_handle_rst_marker(u8 *ctx);

static inline u32 ror32(u32 v, u32 n) {
    n &= 31U;
    return (v >> n) | (v << ((32U - n) & 31U));
}

static inline u32 jpeg_refill_bits(u32 bits, s32 *cnt_p, const u8 **pp, const u8 *end) {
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

static inline s8 jpeg_slow_huff(const u8 *tbl, u32 code16, u32 *out_shift) {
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
                        if (code16 >= *(const u16 *)(tbl + 0x2f8)) {
                            s = idx;
                        }
                    }
                }
            }
        }
    }
    *out_shift = s;
    u32 base = *(const u16 *)(tbl + 0x306 + s * 2);
    return (s8)tbl[0x2f7 + (base - (code16 >> s))];
}

/* @target 0x8830618c 0xc20 jpeg_decode_scan_vme */
s32 jpeg_decode_scan_vme(u8 *ctx, s32 rows) {
    s32 err = 0;
    u32 mcu_x0 = *(u16 *)(ctx + 0x1c34);
    u32 mcu_w = *(u16 *)(ctx + 0x1c3c);
    u32 row_mcus = mcu_w - mcu_x0;
    u32 total_mcus = (u32)rows * row_mcus;
    u32 batch = *(u32 *)(ctx + 0x1c50);
    u32 done_mcus = 0;
    s32 row_pos = 0;
    s32 prev_wrap = 0;
    u32 prev_cnt = 0;

    *(u32 *)(ctx + 0x3358) = batch;
    s16 *buf_prev = *(s16 **)(ctx + 0x3364);
    s16 *buf_cur  = *(s16 **)(ctx + 0x3360);
    s32 bit_cnt = (s8)ctx[0x1c30];
    u32 bits = *(u32 *)(ctx + 0x1c2c);
    u32 n_comp = *(u32 *)(ctx + 0x3354);
    u32 blk_per_mcu = *(u32 *)(ctx + 0x3350);

    *(u32 *)(ctx + 0x335c) = 0;
    *(u32 *)(ctx + 0x3368) = 0;
    *(u32 *)(ctx + 0x336c) = 0;

    me_bus_clk_enable();
    me_vme_bus_enable();

    const u8 *zz_off = (const u8 *)0x0035b87e;
    const u8 *end = *(const u8 **)(ctx + 0x1c28);

    while (done_mcus < total_mcus) {
        s16 *swap_buf = buf_prev;
        if (done_mcus + *(u32 *)(ctx + 0x1c50) > total_mcus) {
            batch = total_mcus - done_mcus;
        }

        u32 m = 0;
        s16 *blk_out = buf_cur;
        while (m < batch) {
            if (done_mcus != 0 && vme_status_bit9() == 0 && vme_status_bit11() == 0) {
                jpeg_vme_pipeline_step(ctx, (s32)prev_cnt, buf_prev);
            }

            u32 b;
            u8 **comp_list = (u8 **)(ctx + 0x1ab0);
            for (b = 0; b < blk_per_mcu; b++, blk_out += 64) {
                u8 *comp = comp_list[b];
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
                        if (bit_cnt >= 0) bits = jpeg_refill_bits(bits, &bit_cnt, &p, end);
                        u32 s;
                        val = jpeg_slow_huff(dc_tbl, (top8 << 8) | (bits >> 24), &s);
                        nbits = (s32)s - 8;
                        bit_cnt -= nbits;
                    }
                    bits = ror32(bits, (u32)nbits);
                    if (bit_cnt >= 0) bits = jpeg_refill_bits(bits, &bit_cnt, &p, end);
                    s32 sgn = (s32)bits >> 31;
                    u32 cat = (u32)(s32)val;
                    if (cat != 0) {
                        bit_cnt -= (s32)cat;
                        u16 raw = (u16)(bits >> (cat & 31U));
                        bits = ror32(bits, cat);
                        if (bit_cnt > 0) {
                            bits = jpeg_refill_bits(bits, &bit_cnt, &p, end);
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
                    if (bit_cnt >= 0) bits = jpeg_refill_bits(bits, &bit_cnt, &p, end);
                }

                const u8 *ac_tbl = *(const u8 **)(comp + 12);
                blk_out[0] = dc;
                s32 k = -63;
                do {
                    top8 = bits >> 24;
                    s32 entry = (s8)ac_tbl[top8];
                    u8 sym = ac_tbl[top8 + 0x100];
                    s32 hi = entry >> 4;
                    if (entry < 0) {
                        k += 1 + (entry & 0x0f);
                        s16 *qptr = (s16 *)(((u32)qt & ~0x7eU) | (((u32)k & 63U) << 1));
                        bit_cnt -= hi;
                        bits = ror32(bits, (u32)hi);
                        *(s16 *)((u8 *)blk_out + zz_off[(u32)k]) = (s16)((s8)sym * (*qptr));
                        if (bit_cnt > 0) bits = jpeg_refill_bits(bits, &bit_cnt, &p, end);
                    } else {
                        bits <<= (entry & 31U);
                        if (hi != 0) {
                            bit_cnt += 8;
                            if (bit_cnt >= 0) bits = jpeg_refill_bits(bits, &bit_cnt, &p, end);
                            u32 s;
                            sym = (u8)jpeg_slow_huff(ac_tbl, (top8 << 8) | (bits >> 24), &s);
                            entry = 8 - (s32)s;
                            bits <<= (entry & 31U);
                        }
                        bit_cnt += entry;
                        u32 cat = sym & 0x0fU;
                        if (bit_cnt >= 0) bits = jpeg_refill_bits(bits, &bit_cnt, &p, end);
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
                                bits = jpeg_refill_bits(bits, &bit_cnt, &p, end);
                                if (bit_cnt > -16) raw = (u16)((raw & 0xff00U) | (bits & 0xffU));
                            }
                            k += 1 + (s32)(sym >> 4);
                            s16 *qptr = (s16 *)(((u32)qt & ~0x7eU) | (((u32)k & 63U) << 1));
                            *(s16 *)((u8 *)blk_out + zz_off[(u32)k]) =
                                (s16)((raw - (u16)((0xffffffffU - (u32)sgn) >> (ncat & 31U))) * (*qptr));
                        }
                    }
                } while (k < 0);

                if (k != 0) {
                    err = (s32)0x80650009;
                    break;
                }
                *(const u8 **)(ctx + 0x1c24) = p;
            }

            s16 rst = *(s16 *)(ctx + 0x1c42);
            if (rst != 0) {
                *(s16 *)(ctx + 0x1c42) = (s16)(rst - 1);
                if (rst == 1) {
                    err = (s32)jpeg_handle_rst_marker(ctx);
                    if (err != 0) break;
                    bits = *(u32 *)(ctx + 0x1c2c);
                    bit_cnt = -24;
                }
            }
            if (err != 0) break;
            m++;
        }

        if (err == (s32)0x80650036 || err == (s32)0x80650009 || err == 0xd9) m++;

        if (done_mcus != 0 && vme_status_bit9() == 0 && vme_status_bit11() == 0) {
            jpeg_vme_pipeline_step(ctx, (s32)prev_cnt, buf_prev);
        }

        s32 wrap = (row_pos + (s32)m) - (s32)row_mcus;
        if (wrap > 0) {
            u32 c;
            for (c = 0; c < n_comp; c++) {
                *(u32 *)(ctx + 0x1b9c + c * 0x2c) += *(u32 *)(ctx + 0x1b94 + c * 0x2c) * prev_cnt * 8;
            }
            if (prev_wrap > 0) {
                for (c = 0; c < n_comp; c++) {
                    *(u32 *)(ctx + 0x1b9c + c * 0x2c) += *(u32 *)(ctx + 0x1b90 + c * 0x2c);
                }
            }
            jpeg_vme_build_dma_desc(ctx, (s32)m - wrap, *(u8 **)(ctx + 0x3370), 0);
            for (c = 0; c < n_comp; c++) {
                *(u32 *)(ctx + 0x1b9c + c * 0x2c) +=
                    *(u32 *)(ctx + 0x1b94 + c * 0x2c) * (u32)((s32)m - wrap) * 8 +
                    *(u32 *)(ctx + 0x1b90 + c * 0x2c);
            }
            jpeg_vme_build_dma_desc(ctx, wrap, *(u8 **)(ctx + 0x3370), 1);
        }

        if (done_mcus != 0) {
            while (*(u32 *)(ctx + 0x335c) < 5) {
                jpeg_csc_helper_209b4();
                jpeg_csc_helper_209d0();
                jpeg_vme_pipeline_step(ctx, (s32)prev_cnt, buf_prev);
            }
            *(u32 *)(ctx + 0x335c) = 0;
        }

        row_pos = (wrap >= 0) ? wrap : (row_pos + (s32)m);
        done_mcus += m;
        buf_prev = buf_cur;
        buf_cur = swap_buf;
        *(s32 *)(ctx + 0x3368) = wrap;
        if (wrap > 0) {
            void *t = *(void **)(ctx + 0x3370);
            *(void **)(ctx + 0x3370) = *(void **)(ctx + 0x3374);
            *(void **)(ctx + 0x3374) = t;
        }
        {
            u32 c;
            for (c = 0; c < n_comp; c++) {
                *(u32 *)(ctx + 0x1b9c + c * 0x2c) = *(u32 *)(ctx + 0x1b84 + c * 0x2c);
            }
        }
        prev_cnt = m;
        if (err == 0xd9) break;
        if (err != 0) {
            *(u16 *)(ctx + 0x1c32) = 0xffffU;
            break;
        }
        *(u32 *)(ctx + 0x1c2c) = bits;
        ctx[0x1c30] = (u8)bit_cnt;
        prev_wrap = wrap;
    }

    *(u32 *)(ctx + 0x1c50) = prev_cnt;
    jpeg_csc_helper_209b4();
    jpeg_vme_upload_coeffs(buf_prev, (s32)prev_cnt, (s32)blk_per_mcu);
    jpeg_csc_helper_209b4();
    jpeg_vme_kick_idct((s32)prev_cnt, ctx);
    {
        s16 *z = buf_prev;
        s16 *zend = buf_prev + blk_per_mcu * prev_cnt * 64;
        while (z < zend) {
            z[0] = 0; z[1] = 0; z[2] = 0; z[3] = 0;
            z += 4;
        }
    }
    jpeg_csc_helper_209b4();
    jpeg_csc_helper_209d0();
    jpeg_vme_readback_ycbcr(prev_cnt, ctx);
    jpeg_csc_helper_209b4();
    me_vme_bus_disable();
    me_bus_clk_disable();

    if (err == 0 || err == 0xd9) {
        *(s16 *)(ctx + 0x1c32) = (s16)(*(s16 *)(ctx + 0x1c32) + (s16)rows);
    }
    return err;
}
