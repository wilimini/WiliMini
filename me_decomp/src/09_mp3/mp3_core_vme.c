#include "me_types.h"

extern const char g_mp3_hw_name[];      /* @ 0x003a8c08 "TACHYON" */
extern const s16  g_mp3_bitrate_tbl[];  /* @ 0x003a8c4c */
extern const u8   g_mp3_jsbound_tbl[];  /* @ 0x003a8c24 */

#define VME_DSP(off) MMIO32(0x440f8000u + (off))

u32 mp3_read_bits(u32 *bs, s32 nbits);

// @target 0x88346240 0x0c me_cmd_mp3_get_hw_name
const char *me_cmd_mp3_get_hw_name(void)
{
    return g_mp3_hw_name;
}

// @target 0x8834624c 0x0c me_cmd_mp3_get_version
u32 me_cmd_mp3_get_version(void)
{
    return 0x00030600u;
}

// @target 0x88346470 0x7c me_cmd_mp3_get_bitrate
s32 me_cmd_mp3_get_bitrate(const u32 *hdr, s32 *out_kbps)
{
    *out_kbps = -1;
    if (hdr[0] >= 3u) {
        return -10;
    }
    if (hdr[1] != 3u) {
        return -3;
    }
    if ((hdr[3] - 1u) >= 14u) {
        return -4;
    }
    *out_kbps = (s32)g_mp3_bitrate_tbl[((s32)hdr[0] % 2) * 15 + (s32)hdr[3]];
    return 0;
}

// @target 0x883465e4 0x28 me_cmd_mp3_get_param_a
s32 me_cmd_mp3_get_param_a(const u32 *hdr, u32 *out)
{
    *out = ~0u;
    if (hdr[11] >= 4u) {
        return -6;
    }
    *out = hdr[11];
    return 0;
}

// @target 0x8834660c 0x28 me_cmd_mp3_get_param_b
s32 me_cmd_mp3_get_param_b(const u32 *hdr, u32 *out)
{
    *out = ~0u;
    if (hdr[0] >= 3u) {
        return -10;
    }
    *out = hdr[0];
    return 0;
}

// @target 0x88346634 0x28 me_cmd_mp3_get_param_c
s32 me_cmd_mp3_get_param_c(const u32 *hdr, u32 *out)
{
    *out = ~0u;
    if (hdr[7] >= 4u) {
        return -11;
    }
    *out = hdr[7];
    return 0;
}

// @target 0x88346758 0x1c me_cmd_mp3_set_in_size
s32 me_cmd_mp3_set_in_size(s32 size, u8 *ctx)
{
    if (size <= 1) {
        return -21;
    }
    *(s32 *)(ctx + 0x3b60) = size;
    return 0;
}

// @target 0x88346774 0x30 me_cmd_mp3_get_ctx_info
s32 me_cmd_mp3_get_ctx_info(s32 mode, u32 *out_size, s32 *out_err)
{
    if (mode == 2) {
        *out_size = 0x00003b68u;
        *out_err = 0;
        return 0;
    }
    *out_size = 0;
    *out_err = -18;
    return -18;
}

// @target 0x88346a60 0x7c mp3_setup_frame_params
void mp3_setup_frame_params(u32 *frame, s32 *out_srate_idx)
{
    const s32 *hdr = (const s32 *)frame[0];
    s32 mode = hdr[7];
    frame[1] = (u32)mode;
    frame[5] = 32;
    frame[3] = (mode == 3) ? 1u : 2u;
    if (mode == 1) {
        frame[4] = g_mp3_jsbound_tbl[hdr[1] * 4 + hdr[8]];
    } else {
        frame[4] = 32;
    }
    *out_srate_idx = hdr[4] + hdr[0] * 3;
}

// @target 0x88346adc 0x1c mp3_read_bit1
u32 mp3_read_bit1(u32 *bs)
{
    return mp3_read_bits(bs, 1);
}

// @target 0x88346af8 0x70 mp3_read_bits
u32 mp3_read_bits(u32 *bs, s32 nbits)
{
    bs[1] += (u32)nbits;
    const u8 *p = (const u8 *)(bs[0] + bs[3]);
    u32 bit_off = *(u8 *)(bs + 4);
    u32 val = ((u32)p[0] << 16) | ((u32)p[1] << 8) | (u32)p[2];
    u32 next_bit = bit_off + (u32)nbits;
    bs[3] += next_bit >> 3;
    *(u8 *)(bs + 4) = (u8)(next_bit & 7u);
    return (val >> (24u - next_bit)) & ((1u << nbits) - 1u);
}

// @target 0x88346b68 0x08 mp3_bs_get_bit_count
u32 mp3_bs_get_bit_count(const u32 *bs)
{
    return bs[1];
}

// @target 0x88346c94 0x08 mp3_ring_get_bits
u32 mp3_ring_get_bits(const u8 *ctx)
{
    return *(const u32 *)(ctx + 0x3b44);
}

// @target 0x88346ebc 0x20 mp3_ring_rewind_bytes
void mp3_ring_rewind_bytes(s32 nbytes, u8 *ctx)
{
    *(s32 *)(ctx + 0x3b4c) -= nbytes;
    *(s32 *)(ctx + 0x3b44) -= nbytes * 8;
}

// @target 0x88346edc 0x24 mp3_ring_skip_bytes
void mp3_ring_skip_bytes(s32 nbytes, u8 *ctx)
{
    *(s32 *)(ctx + 0x3b44) += nbytes * 8;
    *(u32 *)(ctx + 0x3b4c) = (u32)(*(s32 *)(ctx + 0x3b4c) + nbytes) & 0x7ffu;
}

// @target 0x88346f00 0x3c mp3_ring_skip_bits
void mp3_ring_skip_bits(s32 count, s32 width, u8 *ctx)
{
    s32 total = count * width;
    u32 bits = (u32)(*(s32 *)(ctx + 0x3b48) + total);
    *(u32 *)(ctx + 0x3b4c) = (u32)(*(s32 *)(ctx + 0x3b4c) + (s32)(bits >> 3)) & 0x7ffu;
    *(s32 *)(ctx + 0x3b44) += total;
    *(u32 *)(ctx + 0x3b48) = bits & 7u;
}

// @target 0x8834a88c 0x14 mp3_vme_set_ptr0
void mp3_vme_set_ptr0(u32 off)
{
    VME_DSP(0x084) = off + 0x84000000u;
}

// @target 0x8834a8a0 0x24 mp3_vme_set_ptrs4
void mp3_vme_set_ptrs4(u32 off)
{
    u32 v = off + 0x85000000u;
    VME_DSP(0x09c) = v;
    VME_DSP(0x0e4) = v;
    VME_DSP(0x12c) = v;
    VME_DSP(0x174) = v;
}

// @target 0x8834a8c4 0x2c mp3_vme_set_bank_a
void mp3_vme_set_bank_a(u32 off)
{
    VME_DSP(0x09c) = off + 0x86000000u;
    VME_DSP(0x0b4) = off + 0x86060000u;
    VME_DSP(0x0e4) = off + 0x86000000u;
    VME_DSP(0x0fc) = off + 0x86060000u;
}

// @target 0x8834a8f0 0x2c mp3_vme_set_bank_b
void mp3_vme_set_bank_b(u32 off)
{
    VME_DSP(0x12c) = off + 0x86000000u;
    VME_DSP(0x144) = off + 0x86060000u;
    VME_DSP(0x174) = off + 0x86000000u;
    VME_DSP(0x18c) = off + 0x86060000u;
}

// @target 0x8834a91c 0x24 mp3_vme_synth_slot0
void mp3_vme_synth_slot0(void)
{
    VME_DSP(0x09c) = 0x86000240u;
    VME_DSP(0x18c) = 0x86060240u;
}

// @target 0x8834a940 0x24 mp3_vme_synth_slot1
void mp3_vme_synth_slot1(void)
{
    VME_DSP(0x09c) = 0x86000252u;
    VME_DSP(0x144) = 0x86060240u;
}

// @target 0x8834a964 0x24 mp3_vme_synth_slot2
void mp3_vme_synth_slot2(void)
{
    VME_DSP(0x09c) = 0x86000264u;
    VME_DSP(0x0fc) = 0x86060240u;
}

// @target 0x8834a988 0x24 mp3_vme_synth_slot3
void mp3_vme_synth_slot3(void)
{
    VME_DSP(0x09c) = 0x86000276u;
    VME_DSP(0x0b4) = 0x86060240u;
}

// @target 0x8834a9ac 0x30 mp3_vme_imdct_slot0
void mp3_vme_imdct_slot0(void)
{
    VME_DSP(0x09c) = 0x860001b0u;
    VME_DSP(0x0a4) = 0x0012807eu;
    VME_DSP(0x0b4) = 0x860603c0u;
}

// @target 0x8834a9dc 0x30 mp3_vme_imdct_slot1
void mp3_vme_imdct_slot1(void)
{
    VME_DSP(0x0b4) = 0x860603d2u;
    VME_DSP(0x0e4) = 0x860001b0u;
    VME_DSP(0x0ec) = 0x0012807eu;
}

// @target 0x8834aa0c 0x30 mp3_vme_imdct_slot2
void mp3_vme_imdct_slot2(void)
{
    VME_DSP(0x0b4) = 0x860603e4u;
    VME_DSP(0x12c) = 0x860001b0u;
    VME_DSP(0x134) = 0x0012807eu;
}

// @target 0x8834aa3c 0x30 mp3_vme_imdct_slot3
void mp3_vme_imdct_slot3(void)
{
    VME_DSP(0x0b4) = 0x860603f6u;
    VME_DSP(0x174) = 0x860001b0u;
    VME_DSP(0x17c) = 0x0012807eu;
}
