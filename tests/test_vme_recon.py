#!/usr/bin/env python3
"""Bit-exact verification of WiliMini H.264 VME2 kernels in vme2-next-level's vmee emulator.

Transpiles decoder/vme/h264_vme_kernels.vmeg.c with vmegc.py --compat fat,
builds the exact generated C context builders as a 32-bit host helper binary,
loads every generated 112-word VME context into vmee.machine.Emulator, and
verifies 100% bit-exact agreement against reference H.264 4x4 IDCT, 8x8 IDCT,
residual add+clip, and AVC eDRAM chroma unpack/repack implementations.
"""

import ctypes
import os
import random
import struct
import subprocess
import sys
import tempfile
import unittest

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
VME2_ROOT = os.path.join(REPO_ROOT, "third_party", "vme2-next-level")
ME_CORE_ROOT = os.path.join(REPO_ROOT, "third_party", "psp-media-engine-custom-core")
VMEG_SRC = os.path.join(REPO_ROOT, "decoder", "vme", "h264_vme_kernels.vmeg.c")

sys.path.insert(0, VME2_ROOT)

import vmee.agu as _vmee_agu
import vmee.registers as _vmee_regs
from vmee.machine import Emulator
from vmee.memory import BASE_OFFSET, BUFFER_WORDS, TOP_OFFSET
from vmee.registers import CONTEXT_WORDS, XPCR_REGISTER, decode_xpcr


def _patch_vmee_psp3000_silicon():
    """Apply two PSP-3000 silicon-verified VME2 behaviors missing in upstream vmee:
    1. AGU mode 4 (step > 1): hardware increments pos += step and terminates on
       exact equality pos == count, so elements = count // step + 1 and count % step
       must be 0 (non-multiple stalls real hardware at reg00=0x00000810).
    2. XPCR write-pack (0x0000000f): hardware shifts the full bank-local write
       address (offset + i) >> 1 rather than offset + (i >> 1).
    """
    def _silicon_decode_count(value):
        step = value >> 16
        count = value & 0xffff
        if step > 1:
            return step, (count // step) + 1
        return step, count + 1

    _vmee_regs.decode_count = _silicon_decode_count

    def _silicon_mode4_offsets(view):
        step = view["step"] & (BUFFER_WORDS - 1)
        count = view["parent_count"]
        if step > 1 and count % step != 0:
            raise AssertionError(
                f"PSP-3000 silicon stall: mode 4 count={count} not a multiple of step={step}"
            )
        return [view["offset"] + i * step for i in range(view["elements"])]

    _vmee_agu.mode4_offsets = _silicon_mode4_offsets

    def _silicon_pack_writes_xpcr(self, writes, routes):
        xpcr = decode_xpcr(self.active[XPCR_REGISTER])
        grouped = {}
        for (_, view, offsets) in routes:
            pe = view["source_pe"]
            if xpcr["write_pack"][pe]:
                grouped.setdefault(pe, [addr for _, addr in offsets])
        if not grouped:
            return writes
        per_pe = {pe: [] for pe in grouped}
        addr_owner = {addr: pe for pe, addrs in grouped.items() for addr in addrs}
        out = []
        for addr, val in writes:
            pe = addr_owner.get(addr)
            if pe is None:
                out.append((addr, val))
            else:
                per_pe[pe].append(val)
        bank_mask = BUFFER_WORDS - 1
        for pe, vals in per_pe.items():
            addrs = grouped[pe]
            for k in range(len(vals) // 2):
                packed = ((vals[2 * k + 1] & 0xff) << 8) | (vals[2 * k] & 0xff)
                raw_addr = addrs[2 * k]
                bank_base = raw_addr & ~bank_mask
                local_off = (raw_addr & bank_mask) >> 1
                out.append((bank_base + local_off, packed))
        return out

    Emulator.pack_writes_xpcr = _silicon_pack_writes_xpcr


_patch_vmee_psp3000_silicon()


def s16(x):
    x &= 0xffff
    return x - 0x10000 if x & 0x8000 else x


def clip_u8(x):
    return 0 if x < 0 else (255 if x > 255 else x)


def ref_idct4_add(pred_4x4, block_16):
    """Exact bit-for-bit match of mefp_idct4_add() in decoder/src/mefp_recon.c."""
    b = [s16(v) for v in block_16]
    b[0] = s16(b[0] + 32)
    for i in range(4):
        z0 = b[i + 0] + b[i + 8]
        z1 = b[i + 0] - b[i + 8]
        z2 = (b[i + 4] >> 1) - b[i + 12]
        z3 = b[i + 4] + (b[i + 12] >> 1)
        b[i + 0] = s16(z0 + z3)
        b[i + 4] = s16(z1 + z2)
        b[i + 8] = s16(z1 - z2)
        b[i + 12] = s16(z0 - z3)
    out = [[0] * 4 for _ in range(4)]
    for i in range(4):
        z0 = b[0 + 4 * i] + b[2 + 4 * i]
        z1 = b[0 + 4 * i] - b[2 + 4 * i]
        z2 = (b[1 + 4 * i] >> 1) - b[3 + 4 * i]
        z3 = b[1 + 4 * i] + (b[3 + 4 * i] >> 1)
        out[0][i] = clip_u8(pred_4x4[0][i] + ((z0 + z3) >> 6))
        out[1][i] = clip_u8(pred_4x4[1][i] + ((z1 + z2) >> 6))
        out[2][i] = clip_u8(pred_4x4[2][i] + ((z1 - z2) >> 6))
        out[3][i] = clip_u8(pred_4x4[3][i] + ((z0 - z3) >> 6))
    return out


def ref_idct8_add(pred_8x8, block_64):
    """Exact bit-for-bit match of mefp_idct8_add() in decoder/src/mefp_recon.c."""
    b = [s16(v) for v in block_64]
    b[0] = s16(b[0] + 32)
    for i in range(8):
        c = [b[i + r * 8] for r in range(8)]
        a0 = c[0] + c[4]
        a2 = c[0] - c[4]
        a4 = (c[2] >> 1) - c[6]
        a6 = (c[6] >> 1) + c[2]
        b0 = a0 + a6
        b2 = a2 + a4
        b4 = a2 - a4
        b6 = a0 - a6

        a1 = -c[3] + c[5] - c[7] - (c[7] >> 1)
        a3 = c[1] + c[7] - c[3] - (c[3] >> 1)
        a5 = -c[1] + c[7] + c[5] + (c[5] >> 1)
        a7 = c[3] + c[5] + c[1] + (c[1] >> 1)

        b1 = (a7 >> 2) + a1
        b3 = a3 + (a5 >> 2)
        b5 = (a3 >> 2) - a5
        b7 = a7 - (a1 >> 2)

        b[i + 0 * 8] = s16(b0 + b7)
        b[i + 7 * 8] = s16(b0 - b7)
        b[i + 1 * 8] = s16(b2 + b5)
        b[i + 6 * 8] = s16(b2 - b5)
        b[i + 2 * 8] = s16(b4 + b3)
        b[i + 5 * 8] = s16(b4 - b3)
        b[i + 3 * 8] = s16(b6 + b1)
        b[i + 4 * 8] = s16(b6 - b1)

    out = [[0] * 8 for _ in range(8)]
    for i in range(8):
        r = [b[k + i * 8] for k in range(8)]
        a0 = r[0] + r[4]
        a2 = r[0] - r[4]
        a4 = (r[2] >> 1) - r[6]
        a6 = (r[6] >> 1) + r[2]
        b0 = a0 + a6
        b2 = a2 + a4
        b4 = a2 - a4
        b6 = a0 - a6

        a1 = -r[3] + r[5] - r[7] - (r[7] >> 1)
        a3 = r[1] + r[7] - r[3] - (r[3] >> 1)
        a5 = -r[1] + r[7] + r[5] + (r[5] >> 1)
        a7 = r[3] + r[5] + r[1] + (r[1] >> 1)

        b1 = (a7 >> 2) + a1
        b3 = a3 + (a5 >> 2)
        b5 = (a3 >> 2) - a5
        b7 = a7 - (a1 >> 2)

        out[0][i] = clip_u8(pred_8x8[0][i] + ((b0 + b7) >> 6))
        out[1][i] = clip_u8(pred_8x8[1][i] + ((b2 + b5) >> 6))
        out[2][i] = clip_u8(pred_8x8[2][i] + ((b4 + b3) >> 6))
        out[3][i] = clip_u8(pred_8x8[3][i] + ((b6 + b1) >> 6))
        out[4][i] = clip_u8(pred_8x8[4][i] + ((b6 - b1) >> 6))
        out[5][i] = clip_u8(pred_8x8[5][i] + ((b4 - b3) >> 6))
        out[6][i] = clip_u8(pred_8x8[6][i] + ((b2 - b5) >> 6))
        out[7][i] = clip_u8(pred_8x8[7][i] + ((b0 - b7) >> 6))
    return out


DRIVER_C = r"""
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "me_vme_kernels.h"

static void dump_ctxs(const uint32_t *ctxs, int n) {
    fwrite(ctxs, sizeof(uint32_t), (size_t)n * VME_CONTEXT_WORD_COUNT, stdout);
}

int main(int argc, char **argv) {
    if (argc < 2) return 1;
    if (strcmp(argv[1], "chroma_unpack") == 0) {
        uint32_t ctx[VME_CONTEXT_WORD_COUNT];
        h264_vme_build_chroma_unpack(ctx, atoi(argv[2]));
        dump_ctxs(ctx, 1);
    } else if (strcmp(argv[1], "chroma_repack") == 0) {
        uint32_t ctx[3][VME_CONTEXT_WORD_COUNT];
        h264_vme_build_chroma_repack(ctx[0], ctx[1], ctx[2], atoi(argv[2]));
        dump_ctxs(&ctx[0][0], 3);
    } else if (strcmp(argv[1], "idct4") == 0) {
        uint32_t ctx[H264_VME_IDCT4_CHAIN_LEN][VME_CONTEXT_WORD_COUNT];
        h264_vme_build_idct4_chain(ctx, atoi(argv[2]));
        dump_ctxs(&ctx[0][0], H264_VME_IDCT4_CHAIN_LEN);
    } else if (strcmp(argv[1], "add_clip") == 0) {
        uint32_t ctx[H264_VME_ADD_CLIP_CHAIN_LEN][VME_CONTEXT_WORD_COUNT];
        h264_vme_build_add_clip_chain(ctx, atoi(argv[2]), atoi(argv[3]),
                                      atoi(argv[4]), atoi(argv[5]),
                                      atoi(argv[6]), atoi(argv[7]));
        dump_ctxs(&ctx[0][0], H264_VME_ADD_CLIP_CHAIN_LEN);
    } else if (strcmp(argv[1], "idct8") == 0) {
        uint32_t ctx[H264_VME_IDCT8_CHAIN_LEN][VME_CONTEXT_WORD_COUNT];
        h264_vme_build_idct8_chain(ctx, atoi(argv[2]));
        dump_ctxs(&ctx[0][0], H264_VME_IDCT8_CHAIN_LEN);
    } else {
        return 2;
    }
    return 0;
}
"""


END2END_C = r"""
#include <stdint.h>
#include <string.h>
#include "me_vme_recon.h"
#include "me_vme_hw.h"

typedef int (*fn_s16_in_t)(const MeVmeDmaDesc *, uint32_t);
typedef int (*fn_u8_2d_t)(const MeVmeDmaDesc *, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
typedef int (*fn_chain_t)(const uint32_t *, uint32_t);

static fn_s16_in_t g_cb_s16_in;
static fn_u8_2d_t  g_cb_u8_in;
static fn_u8_2d_t  g_cb_u8_out;
static fn_chain_t  g_cb_chain;

/* Map host pointers into simulated physical DDR addresses 0x48000000+ */
static uintptr_t g_ptr_map_base[16];
static size_t    g_ptr_map_size[16];
static uint32_t  g_ptr_map_phys[16];
static int       g_ptr_map_n = 0;

void host_vme_reset_regions(void) { g_ptr_map_n = 0; }

void host_vme_register_region(const void *ptr, size_t size, uint32_t phys) {
    int i = g_ptr_map_n++;
    g_ptr_map_base[i] = (uintptr_t)ptr;
    g_ptr_map_size[i] = size;
    g_ptr_map_phys[i] = phys;
}

uint32_t host_vme_phys_ptr(const void *ptr) {
    uintptr_t a = (uintptr_t)ptr;
    for (int i = 0; i < g_ptr_map_n; ++i) {
        if (a >= g_ptr_map_base[i] && a < g_ptr_map_base[i] + g_ptr_map_size[i])
            return g_ptr_map_phys[i] + (uint32_t)(a - g_ptr_map_base[i]);
    }
    /* Register static g_vme_recon context / descriptor addresses lazily */
    uint32_t base_phys = 0x4a000000u + (uint32_t)g_ptr_map_n * 0x00100000u;
    host_vme_register_region(ptr, 0x00100000u, base_phys);
    return base_phys;
}

const void *host_vme_unmap_phys(uint32_t phys) {
    for (int i = 0; i < g_ptr_map_n; ++i) {
        if (phys >= g_ptr_map_phys[i] && phys < g_ptr_map_phys[i] + (uint32_t)g_ptr_map_size[i])
            return (const void *)(g_ptr_map_base[i] + (uintptr_t)(phys - g_ptr_map_phys[i]));
    }
    return NULL;
}

void host_vme_set_callbacks(fn_s16_in_t s16_in, fn_u8_2d_t u8_in,
                            fn_u8_2d_t u8_out, fn_chain_t chain) {
    g_cb_s16_in = s16_in;
    g_cb_u8_in  = u8_in;
    g_cb_u8_out = u8_out;
    g_cb_chain  = chain;
}

int host_vme_dma_s16_in(const MeVmeDmaDesc *descs, uint32_t count) {
    return g_cb_s16_in(descs, count);
}
int host_vme_dma_u8_2d_in(const MeVmeDmaDesc *descs, uint32_t count,
                          uint32_t stride_bytes, uint32_t grp_inner,
                          uint32_t grp_outer, uint32_t grp_u32_size) {
    return g_cb_u8_in(descs, count, stride_bytes, grp_inner, grp_outer, grp_u32_size);
}
int host_vme_dma_u8_2d_out(const MeVmeDmaDesc *descs, uint32_t count,
                           uint32_t stride_bytes, uint32_t grp_inner,
                           uint32_t grp_outer, uint32_t grp_u32_size) {
    return g_cb_u8_out(descs, count, stride_bytes, grp_inner, grp_outer, grp_u32_size);
}
int host_vme_kick_chain(const uint32_t *ctx_phys_list, uint32_t count) {
    return g_cb_chain(ctx_phys_list, count);
}

/* Helper to populate a realistic synthetic MefpFrameSlot + MeAvcMcState and run
 * the real me_vme_recon_inter_frame() implementation. */
typedef struct {
    MeAvcMcState  avc;
    MefpFrameSlot slot;
    uint32_t      done_bits[(MEFP_MAX_MBS + 31) / 32];
} HostFrameHarness;

HostFrameHarness *host_harness_alloc(void) {
    static HostFrameHarness h;
    memset(&h, 0, sizeof(h));
    return &h;
}

void host_harness_setup_avc(HostFrameHarness *h, int mb_w, int mb_h, int out_slot) {
    h->avc.active = 1;
    h->avc.has_4mb = 1;
    h->avc.bank_stride = AVC_BANK_STRIDE_MODE5;
    h->avc.mb_w = mb_w;
    h->avc.mb_h = mb_h;
    MeAvcDpbLayout l = me_avc_dpb_layout_for((unsigned)mb_w, (unsigned)mb_h, AVC_DPB_END_MODE5);
    h->avc.max_slots = (int)l.slots;
    h->avc.has_chroma = l.full_chroma;
    h->avc.y_base_16b = AVC_DPB_START >> 3;
    h->avc.y_step_16b = l.y_half >> 3;
    h->avc.c_base_16b = h->avc.y_base_16b + l.slots * h->avc.y_step_16b * 2u;
    h->avc.c_step_16b = l.c_half >> 3;
    h->avc.last_out_slot = out_slot;
}

void host_harness_get_avc_geom(const HostFrameHarness *h, uint32_t out[5]) {
    out[0] = h->avc.bank_stride;
    out[1] = h->avc.y_base_16b;
    out[2] = h->avc.y_step_16b;
    out[3] = h->avc.c_base_16b;
    out[4] = h->avc.c_step_16b;
}

void host_harness_set_frame(HostFrameHarness *h, int mb_w, int mb_h, int ls, int uvls,
                            uint8_t *y, uint8_t *cb, uint8_t *cr, int16_t *coeff_pool) {
    h->slot.cur_data[0] = y;
    h->slot.cur_data[1] = cb;
    h->slot.cur_data[2] = cr;
    h->slot.linesize = ls;
    h->slot.uvlinesize = uvls;
    h->slot.mb_width = mb_w;
    h->slot.mb_height = mb_h;
    h->slot.coeff_pool = coeff_pool;
    h->slot.mb_count = 0;
    /* Standard FFmpeg scan8 block offsets for luma (0..15), Cb (16..19), Cr (32..35) */
    static const int lx[16] = { 0,4,0,4, 8,12,8,12, 0,4,0,4, 8,12,8,12 };
    static const int ly[16] = { 0,0,4,4, 0,0,4,4, 8,8,12,12, 8,8,12,12 };
    for (int i = 0; i < 16; ++i)
        h->slot.block_offset[i] = ly[i] * ls + lx[i];
    static const int cx[4] = { 0,4,0,4 };
    static const int cy[4] = { 0,0,4,4 };
    for (int k = 0; k < 4; ++k) {
        h->slot.block_offset[16 + k] = cy[k] * uvls + cx[k];
        h->slot.block_offset[32 + k] = cy[k] * uvls + cx[k];
    }
}

void host_harness_add_mb(HostFrameHarness *h, int idx, int mb_x, int mb_y,
                         int kind, int flags, int hw_done,
                         uint32_t coeff_start, uint32_t luma_mask, uint16_t chroma_mask) {
    MefpMbCmd *m = &h->slot.mbs[idx];
    memset(m, 0, sizeof(*m));
    m->mb_x = (uint8_t)mb_x;
    m->mb_y = (uint8_t)mb_y;
    m->kind = (uint8_t)kind;
    m->flags = (uint8_t)flags;
    m->coeff_start = coeff_start;
    m->luma_res_mask = luma_mask;
    m->chroma_res_mask = chroma_mask;
    if ((unsigned)(idx + 1) > h->slot.mb_count)
        h->slot.mb_count = (unsigned)(idx + 1);
    if (hw_done)
        h->avc.mb_done_bits[idx >> 5] |= (1u << (idx & 31));
}

unsigned host_harness_run(HostFrameHarness *h, int write_through) {
    unsigned out_cnt = 0;
    me_vme_recon_init();
    unsigned ret = me_vme_recon_inter_frame(&h->avc, &h->slot, write_through, h->done_bits, &out_cnt);
    me_vme_recon_shutdown();
    return ret;
}

int host_harness_mb_done(const HostFrameHarness *h, int idx) {
    return (int)((h->done_bits[idx >> 5] >> (idx & 31)) & 1u);
}
"""


class MeVmeDmaDescC(ctypes.Structure):
    _fields_ = [
        ("ext_phys", ctypes.c_uint32),
        ("count_or_dims", ctypes.c_uint32),
        ("spad_off", ctypes.c_uint32),
    ]


def run_chain(emu, contexts):
    for ctx in contexts:
        emu.load_context(ctx)
        emu.trigger()
    assert not emu.warnings, f"vmee emitted hardware warnings: {emu.warnings}"


class TestH264VmeKernels(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.gen_c = os.path.join(cls.tmp.name, "h264_vme_kernels.c")
        cls.drv_c = os.path.join(cls.tmp.name, "driver.c")
        cls.helper_bin = os.path.join(cls.tmp.name, "ctx_builder")

        res = subprocess.run(
            [
                sys.executable,
                os.path.join(VME2_ROOT, "vmegc.py"),
                "--compat", "fat",
                "--no-cache",
                VMEG_SRC,
                "-o", cls.gen_c,
            ],
            capture_output=True,
            text=True,
            check=True,
        )
        warn_lines = [l for l in res.stderr.splitlines() if "warning:" in l.lower()]
        if warn_lines:
            raise AssertionError("vmegc emitted warnings:\n" + "\n".join(warn_lines))

        with open(os.path.join(cls.tmp.name, "psptypes.h"), "w", encoding="utf-8") as f:
            f.write(
                "#include <stdint.h>\n"
                "typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;\n"
                "typedef int8_t s8; typedef int16_t s16; typedef int32_t s32; typedef int64_t s64;\n"
                "typedef volatile uint32_t vu32;\n"
            )
        with open(os.path.join(cls.tmp.name, "h264dec.h"), "w", encoding="utf-8") as f:
            f.write(
                "typedef struct { int dummy; } H264QpelContext;\n"
                "typedef struct { int dummy; } H264ChromaContext;\n"
                "typedef struct { int dummy; } H264PredContext;\n"
                "typedef struct { int dummy; } H264DSPContext;\n"
            )
        with open(cls.drv_c, "w", encoding="utf-8") as f:
            f.write(DRIVER_C)
        cls.e2e_c = os.path.join(cls.tmp.name, "e2e_harness.c")
        cls.e2e_so = os.path.join(cls.tmp.name, "libvme_e2e.so")
        with open(cls.e2e_c, "w", encoding="utf-8") as f:
            f.write(END2END_C)

        cc = os.environ.get("CC", "cc")
        subprocess.run(
            [
                cc, "-O2", "-Wall", "-Wextra",
                "-Wno-pointer-to-int-cast", "-Wno-unused-variable",
                "-DH264_VME_HOST_TEST=1",
                f"-I{cls.tmp.name}",
                f"-I{ME_CORE_ROOT}",
                f"-I{os.path.join(REPO_ROOT, 'decoder', 'src')}",
                cls.gen_c, cls.drv_c,
                "-o", cls.helper_bin,
            ],
            check=True,
        )
        subprocess.run(
            [
                cc, "-shared", "-fPIC", "-O2", "-Wall", "-Wextra",
                "-Wno-pointer-to-int-cast", "-Wno-unused-variable",
                "-DH264_VME_HOST_TEST=1",
                "-D_Static_assert(cond,msg)=",
                f"-I{cls.tmp.name}",
                f"-I{ME_CORE_ROOT}",
                f"-I{os.path.join(REPO_ROOT, 'decoder', 'src')}",
                cls.gen_c,
                os.path.join(REPO_ROOT, "decoder", "src", "me_vme_recon.c"),
                cls.e2e_c,
                "-o", cls.e2e_so,
            ],
            check=True,
        )

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def build_ctxs(self, *args):
        raw = subprocess.check_output([self.helper_bin, *[str(a) for a in args]])
        n_words = len(raw) // 4
        self.assertEqual(n_words % CONTEXT_WORDS, 0)
        words = struct.unpack(f"<{n_words}I", raw)
        return [
            list(words[i : i + CONTEXT_WORDS])
            for i in range(0, n_words, CONTEXT_WORDS)
        ]

    def test_chroma_unpack_and_repack_roundtrip(self):
        rng = random.Random(20260401)
        for n_mb in (1, 2, 3, 15, 32):
            ce_cb = [[rng.randint(0, 255) for _ in range(32)] for _ in range(n_mb)]
            ce_cr = [[rng.randint(0, 255) for _ in range(32)] for _ in range(n_mb)]
            co_cb = [[rng.randint(0, 255) for _ in range(32)] for _ in range(n_mb)]
            co_cr = [[rng.randint(0, 255) for _ in range(32)] for _ in range(n_mb)]
            # Inject byte extremes (0, 127, 128, 255) to catch sign-extension bugs
            ce_cb[0][0:4] = [0, 127, 128, 255]
            ce_cr[0][0:4] = [255, 128, 127, 0]
            co_cb[0][0:4] = [128, 255, 0, 127]
            co_cr[0][0:4] = [127, 0, 255, 128]

            emu = Emulator()
            for mb in range(n_mb):
                for i in range(32):
                    w_e = s16((ce_cr[mb][i] << 8) | ce_cb[mb][i])
                    w_o = s16((co_cr[mb][i] << 8) | co_cb[mb][i])
                    emu.scratchpad.write(TOP_OFFSET + 2 * BUFFER_WORDS + mb * 32 + i, w_e)
                    emu.scratchpad.write(TOP_OFFSET + 3 * BUFFER_WORDS + mb * 32 + i, w_o)

            ctxs = self.build_ctxs("chroma_unpack", n_mb * 32 - 1)
            run_chain(emu, ctxs)

            # Verify packed planar outputs in BASE_0..3
            for mb in range(n_mb):
                for j in range(16):
                    exp_cbe = (ce_cb[mb][2 * j + 1] << 8) | ce_cb[mb][2 * j]
                    exp_cre = (ce_cr[mb][2 * j + 1] << 8) | ce_cr[mb][2 * j]
                    exp_cbo = (co_cb[mb][2 * j + 1] << 8) | co_cb[mb][2 * j]
                    exp_cro = (co_cr[mb][2 * j + 1] << 8) | co_cr[mb][2 * j]
                    self.assertEqual(emu.scratchpad.read(BASE_OFFSET + 0 * BUFFER_WORDS + mb * 16 + j) & 0xffff, exp_cbe)
                    self.assertEqual(emu.scratchpad.read(BASE_OFFSET + 1 * BUFFER_WORDS + mb * 16 + j) & 0xffff, exp_cre)
                    self.assertEqual(emu.scratchpad.read(BASE_OFFSET + 2 * BUFFER_WORDS + mb * 16 + j) & 0xffff, exp_cbo)
                    self.assertEqual(emu.scratchpad.read(BASE_OFFSET + 3 * BUFFER_WORDS + mb * 16 + j) & 0xffff, exp_cro)

            # Round-trip repack back into AVC eDRAM interleaved format (up to 32 MBs per half-bank)
            if n_mb <= 32:
                emu2 = Emulator()
                for mb in range(n_mb):
                    for j in range(16):
                        idx = mb * 16 + j
                        emu2.scratchpad.write(TOP_OFFSET + 0 * BUFFER_WORDS + idx, s16((ce_cb[mb][2 * j + 1] << 8) | ce_cb[mb][2 * j]))
                        emu2.scratchpad.write(TOP_OFFSET + 1 * BUFFER_WORDS + idx, s16((ce_cr[mb][2 * j + 1] << 8) | ce_cr[mb][2 * j]))
                        emu2.scratchpad.write(TOP_OFFSET + 2 * BUFFER_WORDS + idx, s16((co_cb[mb][2 * j + 1] << 8) | co_cb[mb][2 * j]))
                        emu2.scratchpad.write(TOP_OFFSET + 3 * BUFFER_WORDS + idx, s16((co_cr[mb][2 * j + 1] << 8) | co_cr[mb][2 * j]))

                n_pairs = n_mb * 16
                cnt_even = (n_pairs | 1) - 1
                repack_ctxs = self.build_ctxs("chroma_repack", cnt_even)
                run_chain(emu2, repack_ctxs)

                for mb in range(n_mb):
                    for i in range(32):
                        got_e = emu2.scratchpad.read(BASE_OFFSET + 0 * BUFFER_WORDS + mb * 32 + i) & 0xffff
                        got_o = emu2.scratchpad.read(BASE_OFFSET + 2 * BUFFER_WORDS + mb * 32 + i) & 0xffff
                        self.assertEqual(got_e, (ce_cr[mb][i] << 8) | ce_cb[mb][i])
                        self.assertEqual(got_o, (co_cr[mb][i] << 8) | co_cb[mb][i])

    def test_idct4_add_clip_pack_bit_exact(self):
        rng = random.Random(20260402)
        for n_blocks in (1, 2, 3, 7, 15, 16, 60, 120):
            coeffs_list = []
            preds_list = []
            for b in range(n_blocks):
                if b == 0:
                    # Extreme negative & positive saturation test
                    coeffs = [-4096, 2047, -2048, 1024, 512, -512, 255, -255,
                              128, -128, 64, -64, 33, -33, 32, -32]
                    pred = [[0, 255, 128, 127], [255, 0, 127, 128],
                            [1, 254, 64, 192], [254, 1, 192, 64]]
                elif b == 1:
                    # Rounding boundary test: -33 -> (-33+32)>>6 = -1, -32 -> 0
                    coeffs = [-33] + [0] * 15
                    pred = [[100] * 4 for _ in range(4)]
                elif b == 2:
                    coeffs = [0] * 16
                    pred = [[rng.randint(0, 255) for _ in range(4)] for _ in range(4)]
                else:
                    coeffs = [rng.randint(-4000, 4000) for _ in range(16)]
                    pred = [[rng.randint(0, 255) for _ in range(4)] for _ in range(4)]
                coeffs_list.append(coeffs)
                preds_list.append(pred)

            emu = Emulator()
            # Load 4x4 coefficients into TOP_0..3 (row r -> TOP_r[4*b + col])
            for b, coeffs in enumerate(coeffs_list):
                for r in range(4):
                    for c in range(4):
                        emu.scratchpad.write(TOP_OFFSET + r * BUFFER_WORDS + 4 * b + c, coeffs[r * 4 + c])

            idct4_ctxs = self.build_ctxs("idct4", n_blocks)
            run_chain(emu, idct4_ctxs)

            # Load packed 2x u8 prediction pixels into TOP_0..3 (sign-extended like 0x64/0x75)
            for b, pred in enumerate(preds_list):
                for r in range(4):
                    w0 = s16((pred[r][1] << 8) | pred[r][0])
                    w1 = s16((pred[r][3] << 8) | pred[r][2])
                    emu.scratchpad.write(TOP_OFFSET + r * BUFFER_WORDS + 2 * b + 0, w0)
                    emu.scratchpad.write(TOP_OFFSET + r * BUFFER_WORDS + 2 * b + 1, w1)

            # Add + Clip + XPCR Pack: res=Q0(0x000), tmp_pred=Q1(0x200), tmp_out=Q2(0x400), pack_dst=Q0(0x000)
            ac_ctxs = self.build_ctxs("add_clip", n_blocks * 4, 0, 0x000, 0x200, 0x400, 0x000)
            run_chain(emu, ac_ctxs)

            # Verify 100% bit-exact match with ref_idct4_add
            for b in range(n_blocks):
                expected = ref_idct4_add(preds_list[b], coeffs_list[b])
                for r in range(4):
                    p01 = emu.scratchpad.read(BASE_OFFSET + r * BUFFER_WORDS + 2 * b + 0) & 0xffff
                    p23 = emu.scratchpad.read(BASE_OFFSET + r * BUFFER_WORDS + 2 * b + 1) & 0xffff
                    got = [p01 & 0xff, (p01 >> 8) & 0xff, p23 & 0xff, (p23 >> 8) & 0xff]
                    self.assertEqual(got, expected[r], f"n={n_blocks} block={b} row={r}")

    def test_idct8_add_clip_pack_bit_exact(self):
        rng = random.Random(20260403)
        for n_blocks in (1, 2, 3, 15, 60):
            coeffs_list = []
            preds_list = []
            for b in range(n_blocks):
                if b == 0:
                    # Realistic High Profile extreme + saturation edges
                    coeffs = [rng.randint(-1200, 1200) for _ in range(64)]
                    coeffs[0] = 6000
                    pred = [[(r * 37 + c * 29) & 0xff for c in range(8)] for r in range(8)]
                elif b == 1:
                    coeffs = [-33] + [0] * 63
                    pred = [[128] * 8 for _ in range(8)]
                else:
                    coeffs = [rng.randint(-900, 900) for _ in range(64)]
                    pred = [[rng.randint(0, 255) for _ in range(8)] for _ in range(8)]
                coeffs_list.append(coeffs)
                preds_list.append(pred)

            emu = Emulator()
            # Load 8x8 coefficients: even rows (0,2,4,6) -> TOP_0..3[0x000], odd rows (1,3,5,7) -> TOP_0..3[0x400]
            for b, coeffs in enumerate(coeffs_list):
                for k, r in enumerate((0, 2, 4, 6)):
                    for c in range(8):
                        emu.scratchpad.write(TOP_OFFSET + k * BUFFER_WORDS + 0x000 + 8 * b + c, coeffs[r * 8 + c])
                for k, r in enumerate((1, 3, 5, 7)):
                    for c in range(8):
                        emu.scratchpad.write(TOP_OFFSET + k * BUFFER_WORDS + 0x400 + 8 * b + c, coeffs[r * 8 + c])

            idct8_ctxs = self.build_ctxs("idct8", n_blocks)
            run_chain(emu, idct8_ctxs)

            # Load packed 2x u8 prediction pixels into TOP_0..3:
            #   Q0 (0x000): rows (0, 1, 6, 7) matching idct8_p2_f0_r6 output in BASE Q0
            #   Q2 (0x400): rows (2, 3, 4, 5) matching idct8_p2_f1_r6 output in BASE Q2
            row_groups = ((0, 1, 6, 7), (2, 3, 4, 5))
            for g, rows in enumerate(row_groups):
                top_q = 0x000 if g == 0 else 0x400
                for b, pred in enumerate(preds_list):
                    for k, r in enumerate(rows):
                        for p in range(4):
                            w = s16((pred[r][2 * p + 1] << 8) | pred[r][2 * p])
                            emu.scratchpad.write(TOP_OFFSET + k * BUFFER_WORDS + top_q + 4 * b + p, w)

            # Add+Clip+Pack Half 0: res=0x000, pred=TOP[0x000], tmp_pred=0x600, tmp_out=0x200, pack_dst=0x000
            ac0 = self.build_ctxs("add_clip", n_blocks * 8, 0x000, 0x000, 0x600, 0x200, 0x000)
            run_chain(emu, ac0)
            # Add+Clip+Pack Half 1: res=0x400, pred=TOP[0x400], tmp_pred=0x600, tmp_out=0x200, pack_dst=0x100
            ac1 = self.build_ctxs("add_clip", n_blocks * 8, 0x400, 0x400, 0x600, 0x200, 0x100)
            run_chain(emu, ac1)

            for b in range(n_blocks):
                expected = ref_idct8_add(preds_list[b], coeffs_list[b])
                for g, rows in enumerate(row_groups):
                    base_q = 0x000 if g == 0 else 0x100
                    for k, r in enumerate(rows):
                        got = []
                        for p in range(4):
                            w = emu.scratchpad.read(BASE_OFFSET + k * BUFFER_WORDS + base_q + 4 * b + p) & 0xffff
                            got.append(w & 0xff)
                            got.append((w >> 8) & 0xff)
                        self.assertEqual(got, expected[r], f"8x8 n={n_blocks} block={b} row={r}")

    def test_full_frame_end_to_end_pipeline(self):
        """Run actual me_vme_recon_inter_frame() end-to-end via vmee Emulator on a
        20x12 (240 MB) mixed H.264 frame with Mode-5 AVC eDRAM layout, testing:
          - Direct AVC eDRAM -> DDR untile & chroma de-interleave (multi-batch + tail)
          - Zero-residual Inter MBs
          - DC-only 4x4 and 8x8 Inter MBs
          - Full 4x4 Luma + Chroma IDCT (>120 blocks -> multi-batch + tail)
          - Full 8x8 High Profile Luma IDCT (>60 blocks -> multi-batch + tail)
          - Mixed Intra MBs (skipped cleanly, DDR untouched)
          - Reference write-through back into AVC eDRAM out_slot (ye/yo/ce/co)
        """
        lib = ctypes.CDLL(self.e2e_so)
        lib.host_harness_alloc.restype = ctypes.c_void_p
        lib.host_vme_unmap_phys.argtypes = [ctypes.c_uint32]
        lib.host_vme_unmap_phys.restype = ctypes.c_void_p
        lib.host_vme_register_region.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_uint32]
        lib.host_harness_setup_avc.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int, ctypes.c_int]
        lib.host_harness_get_avc_geom.argtypes = [ctypes.c_void_p, ctypes.POINTER(ctypes.c_uint32)]
        lib.host_harness_set_frame.argtypes = [
            ctypes.c_void_p, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int,
            ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p,
        ]
        lib.host_harness_add_mb.argtypes = [
            ctypes.c_void_p, ctypes.c_int, ctypes.c_int, ctypes.c_int,
            ctypes.c_int, ctypes.c_int, ctypes.c_int,
            ctypes.c_uint32, ctypes.c_uint32, ctypes.c_uint16,
        ]
        lib.host_harness_run.argtypes = [ctypes.c_void_p, ctypes.c_int]
        lib.host_harness_run.restype = ctypes.c_uint32
        lib.host_harness_mb_done.argtypes = [ctypes.c_void_p, ctypes.c_int]
        lib.host_harness_mb_done.restype = ctypes.c_int

        mb_w, mb_h = 20, 12
        n_mbs = mb_w * mb_h  # 240 MBs
        ls = mb_w * 16 + 64      # 384
        uvls = mb_w * 8 + 32     # 192
        out_slot = 1

        edram = bytearray(4 * 1024 * 1024)
        cur_y = (ctypes.c_uint8 * (ls * mb_h * 16))()
        cur_cb = (ctypes.c_uint8 * (uvls * mb_h * 8))()
        cur_cr = (ctypes.c_uint8 * (uvls * mb_h * 8))()
        # Fill DDR with sentinel 0x5a so we confirm Intra MBs remain untouched
        ctypes.memset(cur_y, 0x5a, ctypes.sizeof(cur_y))
        ctypes.memset(cur_cb, 0x5a, ctypes.sizeof(cur_cb))
        ctypes.memset(cur_cr, 0x5a, ctypes.sizeof(cur_cr))
        coeff_pool = (ctypes.c_int16 * 65536)()

        lib.host_vme_reset_regions()
        lib.host_vme_register_region(cur_y, ctypes.sizeof(cur_y), 0x48000000)
        lib.host_vme_register_region(cur_cb, ctypes.sizeof(cur_cb), 0x48200000)
        lib.host_vme_register_region(cur_cr, ctypes.sizeof(cur_cr), 0x48400000)
        lib.host_vme_register_region(coeff_pool, ctypes.sizeof(coeff_pool), 0x48600000)

        h = lib.host_harness_alloc()
        lib.host_harness_setup_avc(h, mb_w, mb_h, out_slot)
        geom = (ctypes.c_uint32 * 5)()
        lib.host_harness_get_avc_geom(h, geom)
        bank_stride, y_base_16b, y_step_16b, c_base_16b, c_step_16b = [int(geom[i]) for i in range(5)]

        def edram_mb_offs(mx, my):
            boff = bank_stride if (mx & 1) else 0
            band = mx >> 1
            y_off = band * (mb_h * 8 * 16) + (my * 8 * 16)
            yb = y_base_16b + out_slot * y_step_16b * 2
            ye = yb * 8 + boff + y_off
            yo = (yb + y_step_16b) * 8 + boff + y_off
            c_off = band * (mb_h * 4 * 16) + (my * 4 * 16)
            cb = c_base_16b + out_slot * c_step_16b * 2
            ce = cb * 8 + boff + c_off
            co = (cb + c_step_16b) * 8 + boff + c_off
            return ye, yo, ce, co

        lib.host_harness_set_frame(h, mb_w, mb_h, ls, uvls, cur_y, cur_cb, cur_cr, coeff_pool)

        # Build synthetic frame with rich coverage of all Inter modes + Intra MBs
        rng = random.Random(20260405)
        ref_y = bytearray([0x5a] * (ls * mb_h * 16))
        ref_cb = bytearray([0x5a] * (uvls * mb_h * 8))
        ref_cr = bytearray([0x5a] * (uvls * mb_h * 8))
        ref_edram_after = {}

        lx = [0, 4, 0, 4, 8, 12, 8, 12, 0, 4, 0, 4, 8, 12, 8, 12]
        ly = [0, 0, 4, 4, 0, 0, 4, 4, 8, 8, 12, 12, 8, 8, 12, 12]
        cx = [0, 4, 0, 4]
        cy = [0, 0, 4, 4]

        cp_pos = 0
        expected_vme_mbs = set()
        n4_total = 0
        n8_total = 0

        for idx in range(n_mbs):
            mx, my = idx % mb_w, idx // mb_w
            ye, yo, ce, co = edram_mb_offs(mx, my)

            # Populate AVC eDRAM with random prediction pixels
            pred_y = [[rng.randint(0, 255) for _ in range(16)] for _ in range(16)]
            pred_cb = [[rng.randint(0, 255) for _ in range(8)] for _ in range(8)]
            pred_cr = [[rng.randint(0, 255) for _ in range(8)] for _ in range(8)]
            for r in range(8):
                edram[ye + r * 16 : ye + r * 16 + 16] = bytes(pred_y[2 * r])
                edram[yo + r * 16 : yo + r * 16 + 16] = bytes(pred_y[2 * r + 1])
            for r in range(4):
                edram[ce + r * 16 : ce + r * 16 + 16] = bytes(
                    v for k in range(8) for v in (pred_cb[2 * r][k], pred_cr[2 * r][k])
                )
                edram[co + r * 16 : co + r * 16 + 16] = bytes(
                    v for k in range(8) for v in (pred_cb[2 * r + 1][k], pred_cr[2 * r + 1][k])
                )

            # Mix Intra MBs (every 19th MB) and SW-MC Inter MBs (every 37th MB)
            if idx % 19 == 0:
                lib.host_harness_add_mb(h, idx, mx, my, 1, 0, 0, 0, 0, 0)
                continue
            if idx % 37 == 0:
                lib.host_harness_add_mb(h, idx, mx, my, 0, 0, 0, 0, 0, 0)
                continue

            expected_vme_mbs.add(idx)
            cstart = cp_pos
            lmask = 0
            cmask = 0
            flags = 0

            rec_y = [row[:] for row in pred_y]
            rec_cb = [row[:] for row in pred_cb]
            rec_cr = [row[:] for row in pred_cr]

            mode = idx % 5
            if mode == 0:
                # Zero residual Inter MB
                pass
            elif mode in (1, 2):
                # 4x4 Luma (mix of DC-only + full 4x4) + Chroma (mix of DC-only + full 4x4)
                for i in range(16):
                    if (idx + i) % 5 == 0:
                        dc = rng.randint(-2000, 2000)
                        coeff_pool[cp_pos] = dc
                        coeff_pool[cp_pos + 1] = 0
                        cp_pos += 2
                        lmask |= 1 << (2 * i)
                        d = (dc + 32) >> 6
                        for rr in range(4):
                            for cc in range(4):
                                rec_y[ly[i] + rr][lx[i] + cc] = clip_u8(rec_y[ly[i] + rr][lx[i] + cc] + d)
                    elif (idx + i) % 3 == 0:
                        blk = [rng.randint(-1500, 1500) for _ in range(16)]
                        for t_i, v in enumerate(blk):
                            coeff_pool[cp_pos + t_i] = v
                        cp_pos += 16
                        lmask |= 2 << (2 * i)
                        n4_total += 1
                        sub_p = [[rec_y[ly[i] + rr][lx[i] + cc] for cc in range(4)] for rr in range(4)]
                        sub_o = ref_idct4_add(sub_p, blk)
                        for rr in range(4):
                            for cc in range(4):
                                rec_y[ly[i] + rr][lx[i] + cc] = sub_o[rr][cc]
            elif mode in (3, 4):
                # High Profile 8x8 Luma (mix of DC-only + full 8x8)
                flags = 1  # MEFP_FLAG_DCT8
                for k in range(4):
                    bx, by = lx[k * 4], ly[k * 4]
                    if (idx + k) % 4 == 0:
                        dc = rng.randint(-2000, 2000)
                        coeff_pool[cp_pos] = dc
                        coeff_pool[cp_pos + 1] = 0
                        cp_pos += 2
                        lmask |= 1 << (2 * k)
                        d = (dc + 32) >> 6
                        for rr in range(8):
                            for cc in range(8):
                                rec_y[by + rr][bx + cc] = clip_u8(rec_y[by + rr][bx + cc] + d)
                    elif (idx + k) % 2 == 0:
                        blk = [rng.randint(-800, 800) for _ in range(64)]
                        for t_i, v in enumerate(blk):
                            coeff_pool[cp_pos + t_i] = v
                        cp_pos += 64
                        lmask |= 2 << (2 * k)
                        n8_total += 1
                        sub_p = [[rec_y[by + rr][bx + cc] for cc in range(8)] for rr in range(8)]
                        sub_o = ref_idct8_add(sub_p, blk)
                        for rr in range(8):
                            for cc in range(8):
                                rec_y[by + rr][bx + cc] = sub_o[rr][cc]

            if mode in (1, 3):
                # Add Cb and Cr 4x4 residuals
                for plane, rec_c, shift in ((0, rec_cb, 0), (1, rec_cr, 8)):
                    for k in range(4):
                        if (idx + k + plane) % 3 == 0:
                            dc = rng.randint(-1500, 1500)
                            coeff_pool[cp_pos] = dc
                            coeff_pool[cp_pos + 1] = 0
                            cp_pos += 2
                            cmask |= 1 << (shift + 2 * k)
                            d = (dc + 32) >> 6
                            for rr in range(4):
                                for cc in range(4):
                                    rec_c[cy[k] + rr][cx[k] + cc] = clip_u8(rec_c[cy[k] + rr][cx[k] + cc] + d)
                        elif (idx + k + plane) % 3 == 1:
                            blk = [rng.randint(-1200, 1200) for _ in range(16)]
                            for t_i, v in enumerate(blk):
                                coeff_pool[cp_pos + t_i] = v
                            cp_pos += 16
                            cmask |= 2 << (shift + 2 * k)
                            n4_total += 1
                            sub_p = [[rec_c[cy[k] + rr][cx[k] + cc] for cc in range(4)] for rr in range(4)]
                            sub_o = ref_idct4_add(sub_p, blk)
                            for rr in range(4):
                                for cc in range(4):
                                    rec_c[cy[k] + rr][cx[k] + cc] = sub_o[rr][cc]

            lib.host_harness_add_mb(h, idx, mx, my, 0, flags, 1, cstart, lmask, cmask)

            # Store expected DDR output and expected AVC eDRAM write-through
            for r in range(16):
                off = (my * 16 + r) * ls + mx * 16
                ref_y[off : off + 16] = bytes(rec_y[r])
            for r in range(8):
                off = (my * 8 + r) * uvls + mx * 8
                ref_cb[off : off + 8] = bytes(rec_cb[r])
                ref_cr[off : off + 8] = bytes(rec_cr[r])
            ref_edram_after[idx] = (ye, yo, ce, co, rec_y, rec_cb, rec_cr)

        # Ensure multi-batch + tail coverage for both 4x4 (>120) and 8x8 (>60)
        self.assertGreater(n4_total, 120)
        self.assertGreater(n8_total, 60)

        emu = Emulator()

        def read_u32_phys(phys):
            if 0x40000000 <= phys < 0x40400000:
                off = phys - 0x40000000
                return struct.unpack_from("<I", edram, off)[0]
            ptr = lib.host_vme_unmap_phys(phys)
            self.assertIsNotNone(ptr, f"unmapped phys read {phys:#x}")
            return ctypes.c_uint32.from_address(ptr).value

        def write_u32_phys(phys, val):
            if 0x40000000 <= phys < 0x40400000:
                off = phys - 0x40000000
                struct.pack_into("<I", edram, off, val & 0xffffffff)
                return
            ptr = lib.host_vme_unmap_phys(phys)
            self.assertIsNotNone(ptr, f"unmapped phys write {phys:#x}")
            ctypes.c_uint32.from_address(ptr).value = val & 0xffffffff

        S16_IN_CB = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.POINTER(MeVmeDmaDescC), ctypes.c_uint32)
        U8_2D_CB = ctypes.CFUNCTYPE(
            ctypes.c_int, ctypes.POINTER(MeVmeDmaDescC), ctypes.c_uint32,
            ctypes.c_uint32, ctypes.c_uint32, ctypes.c_uint32, ctypes.c_uint32,
        )
        CHAIN_CB = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.POINTER(ctypes.c_uint32), ctypes.c_uint32)

        stats = {"s16_in": 0, "u8_in": 0, "u8_out": 0, "chains": 0, "ctxs": 0}

        def cb_s16_in(descs, count):
            stats["s16_in"] += 1
            for i in range(count):
                d = descs[i]
                n_u32 = (d.count_or_dims & 0xffff) + 1
                for w_i in range(n_u32):
                    w = read_u32_phys(d.ext_phys + w_i * 4)
                    emu.scratchpad.write(d.spad_off + w_i * 2 + 0, s16(w & 0xffff))
                    emu.scratchpad.write(d.spad_off + w_i * 2 + 1, s16((w >> 16) & 0xffff))
            return 0

        def cb_u8_in(descs, count, stride, grp_inner, grp_outer, grp_u32_size):
            stats["u8_in"] += 1
            for i in range(count):
                d = descs[i]
                h_rows = (d.count_or_dims >> 16) + 1
                w_u32 = (d.count_or_dims & 0xffff) + 1
                idx_u32 = 0
                for r in range(h_rows):
                    for c in range(w_u32):
                        w = read_u32_phys(d.ext_phys + r * stride + c * 4)
                        sp = d.spad_off + (idx_u32 // grp_u32_size) * grp_outer + (idx_u32 % grp_u32_size) * 2 * grp_inner
                        emu.scratchpad.write(sp + 0, s16(w & 0xffff))
                        emu.scratchpad.write(sp + grp_inner, s16((w >> 16) & 0xffff))
                        idx_u32 += 1
            return 0

        def cb_u8_out(descs, count, stride, grp_inner, grp_outer, grp_u32_size):
            stats["u8_out"] += 1
            for i in range(count):
                d = descs[i]
                h_rows = (d.count_or_dims >> 16) + 1
                w_u32 = (d.count_or_dims & 0xffff) + 1
                idx_u32 = 0
                for r in range(h_rows):
                    for c in range(w_u32):
                        sp = d.spad_off + (idx_u32 // grp_u32_size) * grp_outer + (idx_u32 % grp_u32_size) * 2 * grp_inner
                        lo = emu.scratchpad.read(sp + 0) & 0xffff
                        hi = emu.scratchpad.read(sp + grp_inner) & 0xffff
                        write_u32_phys(d.ext_phys + r * stride + c * 4, (hi << 16) | lo)
                        idx_u32 += 1
            return 0

        def cb_chain(ctx_phys_list, count):
            stats["chains"] += 1
            for i in range(count):
                stats["ctxs"] += 1
                ptr = lib.host_vme_unmap_phys(ctx_phys_list[i])
                self.assertIsNotNone(ptr, f"unmapped ctx {ctx_phys_list[i]:#x}")
                words = [ctypes.c_uint32.from_address(ptr + k * 4).value for k in range(CONTEXT_WORDS)]
                emu.load_context(words)
                emu.trigger()
                self.assertEqual(emu.warnings, [], f"vmee warnings: {emu.warnings}")
            return 0

        c_s16 = S16_IN_CB(cb_s16_in)
        c_u8i = U8_2D_CB(cb_u8_in)
        c_u8o = U8_2D_CB(cb_u8_out)
        c_chn = CHAIN_CB(cb_chain)
        lib.host_vme_set_callbacks(c_s16, c_u8i, c_u8o, c_chn)

        got_cnt = lib.host_harness_run(h, 1)
        self.assertEqual(got_cnt, len(expected_vme_mbs))
        for idx in range(n_mbs):
            self.assertEqual(lib.host_harness_mb_done(h, idx), 1 if idx in expected_vme_mbs else 0)

        # Verify 100% bit-exact DDR output across ALL 240 MBs (including untouched Intra sentinels)
        self.assertEqual(bytes(cur_y), bytes(ref_y))
        self.assertEqual(bytes(cur_cb), bytes(ref_cb))
        self.assertEqual(bytes(cur_cr), bytes(ref_cr))

        # Verify 100% bit-exact AVC eDRAM reference write-through (ye/yo/ce/co) for all VME MBs
        for idx, (ye, yo, ce, co, rec_y, rec_cb, rec_cr) in ref_edram_after.items():
            for r in range(8):
                self.assertEqual(edram[ye + r * 16 : ye + r * 16 + 16], bytes(rec_y[2 * r]), f"eDRAM ye mb={idx} r={r}")
                self.assertEqual(edram[yo + r * 16 : yo + r * 16 + 16], bytes(rec_y[2 * r + 1]), f"eDRAM yo mb={idx} r={r}")
            for r in range(4):
                exp_ce = bytes(v for k in range(8) for v in (rec_cb[2 * r][k], rec_cr[2 * r][k]))
                exp_co = bytes(v for k in range(8) for v in (rec_cb[2 * r + 1][k], rec_cr[2 * r + 1][k]))
                self.assertEqual(edram[ce + r * 16 : ce + r * 16 + 16], exp_ce, f"eDRAM ce mb={idx} r={r}")
                self.assertEqual(edram[co + r * 16 : co + r * 16 + 16], exp_co, f"eDRAM co mb={idx} r={r}")

        print(f"\n[E2E VME frame] 240 MBs ({got_cnt} VME Inter, {n4_total} 4x4, {n8_total} 8x8): "
              f"100% bit-exact DDR + AVC eDRAM write-through! stats={stats}")


if __name__ == "__main__":
    unittest.main()
