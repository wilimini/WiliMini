#!/usr/bin/env python3
"""
PSP Media Engine VME (Virtual Mobile Engine) Microcode Disassembler & Analyzer.

Decodes 420-byte (0x1a4 = 105 x u32) VME hardware configuration microcode
binaries (MMIO 0x440f8000..0x440f81a0) from either:
  - A KL4E-decompressed ME eDRAM data image (me_t2img.img.2 or meimg.img.2)
  - A standalone 420-byte raw VME microcode binary (.bin)

Usage:
  vme_disasm.py scan  <me_t2img.img.2> [--base 0x00340000] [--tsv out.tsv]
  vme_disasm.py dump  <me_t2img.img.2> <addr_hex> [--base 0x00340000]
  vme_disasm.py bin   <ucode_420b.bin>
  vme_disasm.py diff  <me_t2img.img.2> <meimg.img.2>
"""

import argparse
import collections
import struct
import sys
from pathlib import Path

UCODE_WORDS = 105
UCODE_BYTES = UCODE_WORDS * 4  # 420 = 0x1a4
VME_AGU_MAGIC = 0x06880688

ALU_OPS = {
    0x0: "MUL/PASS",
    0x2: "ADD/SUB",
    0x3: "OP3",
    0x4: "MAC/ACC",
    0x6: "LOGIC6",
    0x7: "BIT/MASK",
    0xa: "SHIFT",
    0xc: "AND",
    0xd: "OP_D",
    0xe: "OP_E",
    0xf: "OP_F",
}

KNOWN_CONSTANTS = {
    0x005a8279: "sqrt(2)/2 (Q23)",
    0x002d413c: "sqrt(2)/4 (Q23)",
    0x00400000: "0.5 (Q23)",
    0x000166e9: "1.402 BT.601 Cr->R (Q16)",
    0x0001c5a2: "1.772 BT.601 Cb->B (Q16)",
    0x0000b6d2: "0.71414 BT.601 Cr->G (Q16)",
    0x0000581a: "0.34414 BT.601 Cb->G (Q16)",
    0xffffff80: "-128 (chroma DC offset)",
    0x00020000: "+128<<10 (JPEG level shift)",
    0x000000ff: "255 (u8 upper clamp)",
    0x3c6ef35f: "1013904223 (LCG PRNG inc)",
}

# Known subsystem address ranges in me_t2img.img.2 (base 0x00340000)
T2_SUBSYSTEMS = [
    (0x00358dcc, 0x0035a8fc, "AAC/SBR"),
    (0x0035b8c0, 0x0035cacc, "JPEG_IDCT"),
    (0x0036c224, 0x00371c60, "ATRAC3"),
    (0x0039d8a8, 0x003a8c08, "ATRAC3+"),
    (0x003b2280, 0x003bd364, "MP3"),
    (0x003bd380, 0x003c20ec, "PEQ"),
    (0x003c2130, 0x003c3684, "MPEG4"),
    (0x003c8168, 0x003c9a03, "AudioProc"),
    (0x003c9a04, 0x003ca238, "JPEG_CSC"),
    (0x003cf4f8, 0x003cf69c, "VME_Init"),
]


def classify_t2(addr: int) -> str:
    for lo, hi, name in T2_SUBSYSTEMS:
        if lo <= addr <= hi:
            return name
    return "Unknown"


def decode_pe(idx: int, word: int, imm_a: int, imm_b: int) -> str:
    if word == 0:
        return f"PE{idx}: NOP (0x00000000)"
    src_a_hi = (word >> 28) & 0xF
    en_ext = (word >> 25) & 0x7
    src_b_lane = (word >> 23) & 0x3
    mul_stage = (word >> 20) & 0x7
    alu_op = (word >> 16) & 0xF
    imm_byp = (word >> 12) & 0xF
    acc_mode = (word >> 8) & 0xF
    sat = (word >> 7) & 0x1
    rnd = (word >> 6) & 0x1
    shift = word & 0x3F

    parts = []
    if word & 0x00200000:
        parts.append("MUL")
    op_name = ALU_OPS.get(alu_op, f"OP{alu_op:X}")
    if alu_op != 0 or not parts:
        parts.append(op_name)
    if acc_mode == 0xC:
        parts.append("ACC")
    elif acc_mode:
        parts.append(f"ACC{acc_mode:X}")
    if imm_byp & 0x8:
        parts.append("BYP")
    if imm_byp & 0x4:
        parts.append("IMM")
    if imm_byp & 0x2:
        parts.append("F13")
    if rnd:
        parts.append("RND")
    if sat:
        parts.append("SAT")
    if shift:
        parts.append(f"ASR#{shift}")

    flags = " ".join(parts)
    imm_str = ""
    if imm_a or imm_b:
        notes = []
        if imm_a:
            n = KNOWN_CONSTANTS.get(imm_a, "")
            notes.append(f"immA=0x{imm_a:08x}" + (f" ({n})" if n else ""))
        if imm_b:
            n = KNOWN_CONSTANTS.get(imm_b, "")
            notes.append(f"immB=0x{imm_b:08x}" + (f" ({n})" if n else ""))
        imm_str = " | " + ", ".join(notes)

    return (
        f"PE{idx}: 0x{word:08x}  [{flags:<32s}] "
        f"srcA={src_a_hi:X} en={en_ext} laneB={src_b_lane} stg={mul_stage}"
        f"{imm_str}"
    )


def decode_xbar(name: str, val: int) -> str:
    nibs = [(val >> (4 * i)) & 0xF for i in range(4)]
    return f"{name}=0x{val:04x} [L0<-{nibs[0]:X}, L1<-{nibs[1]:X}, L2<-{nibs[2]:X}, L3<-{nibs[3]:X}]"


def decode_agu(idx: int, words) -> str:
    lane = idx // 3
    port = ("RD_A", "RD_B", "WR_C")[idx % 3]
    w0, w1, w2, w3, w4, w5 = words
    en = (w0 >> 31) & 1
    if not en:
        return f"  AGU{idx:02d} (L{lane}.{port}): DISABLED (w0=0x{w0:08x})"

    width = "32b" if (w0 & 0x04000000) else "16b"
    lmode = (w0 >> 24) & 0x3
    delay = (w0 >> 16) & 0x1F
    base = w0 & 0x1FFF

    s1 = (w1 >> 16) & 0xFFF
    c1 = w1 & 0x7FFF
    rep1 = bool(w1 & 0x8000)

    extras = []
    if w2 not in (0x00008000, 0x00000000):
        extras.append(f"L2=0x{w2:08x}")
    if w3 not in (0x0000c000, 0x00000000):
        extras.append(f"L3=0x{w3:08x}")
    if w4 != 0x00020000:
        extras.append(f"wrap=0x{w4:08x}")
    if w5 != 0x00030000:
        extras.append(f"cfg5=0x{w5:08x}")
    ext_s = ("  " + " ".join(extras)) if extras else ""

    return (
        f"  AGU{idx:02d} (L{lane}.{port}): {width} mode={lmode} delay={delay:2d}cyc "
        f"base=0x{base:04x}  inner=(stride={s1}, end={c1}{', REP' if rep1 else ''}){ext_s}"
    )


def disassemble_ucode(words, label: str = "") -> str:
    lines = []
    if label:
        lines.append(f"=== VME Microcode: {label} ===")
    if words[32] != VME_AGU_MAGIC:
        lines.append(f"  [WARN] w32 (+0x80) = 0x{words[32]:08x} (expected 0x{VME_AGU_MAGIC:08x})")

    lines.append("  -- Processing Elements (PE0..PE3 Stage 1, PE4..PE7 Stage 2) --")
    for i in range(8):
        if i < 4 or words[i] != 0 or words[8 + 2 * i] != 0 or words[9 + 2 * i] != 0:
            lines.append("  " + decode_pe(i, words[i], words[8 + 2 * i], words[9 + 2 * i]))

    lines.append("  -- Datapath / Crossbar / Clamp --")
    lines.append(
        f"  dp_ctrl: w24=0x{words[24]:08x} w25=0x{words[25]:08x} "
        f"w26=0x{words[26]:08x} w27(s2)=0x{words[27]:08x} w31(clamp)=0x{words[31]:08x}"
    )
    lines.append(
        "  xbar:    "
        + decode_xbar("inA", words[28]) + " | "
        + decode_xbar("inB", words[29]) + " | "
        + decode_xbar("out", words[30])
    )

    lines.append("  -- Address Generator Units (12 AGUs = 4 Lanes x 3 Ports) --")
    for k in range(12):
        agu_w = words[33 + k * 6 : 33 + (k + 1) * 6]
        if agu_w[0] & 0x80000000:
            lines.append(decode_agu(k, agu_w))
    return "\n".join(lines)


def scan_image(data: bytes, base: int):
    results = []
    for off in range(0, len(data) - UCODE_BYTES + 1, 4):
        if struct.unpack_from("<I", data, off + 0x80)[0] == VME_AGU_MAGIC:
            words = struct.unpack_from(f"<{UCODE_WORDS}I", data, off)
            results.append((base + off, off, words))
    return results


def main():
    ap = argparse.ArgumentParser(description="PSP VME microcode disassembler")
    sub = ap.add_subparsers(dest="cmd", required=True)

    p_scan = sub.add_parser("scan", help="Scan ME data image for all VME microcode binaries")
    p_scan.add_argument("image", type=Path)
    p_scan.add_argument("--base", type=lambda s: int(s, 0), default=0x00340000)
    p_scan.add_argument("--tsv", type=Path, default=None)

    p_dump = sub.add_parser("dump", help="Disassemble one VME microcode at address")
    p_dump.add_argument("image", type=Path)
    p_dump.add_argument("addr", type=lambda s: int(s, 0))
    p_dump.add_argument("--base", type=lambda s: int(s, 0), default=0x00340000)

    p_bin = sub.add_parser("bin", help="Disassemble a standalone 420-byte VME microcode file")
    p_bin.add_argument("file", type=Path)

    p_diff = sub.add_parser("diff", help="Diff VME microcodes between two ME data images")
    p_diff.add_argument("img_a", type=Path)
    p_diff.add_argument("img_b", type=Path)
    p_diff.add_argument("--base-a", type=lambda s: int(s, 0), default=0x00340000)
    p_diff.add_argument("--base-b", type=lambda s: int(s, 0), default=0x00101000)

    args = ap.parse_args()

    if args.cmd == "scan":
        data = args.image.read_bytes()
        items = scan_image(data, args.base)
        print(f"Found {len(items)} VME microcodes ({len(items)*UCODE_BYTES:,} bytes) in {args.image.name}")
        counts = collections.Counter(classify_t2(a) for a, _, _ in items)
        for name, cnt in counts.most_common():
            print(f"  {name:14s}: {cnt:3d}")
        if args.tsv:
            with args.tsv.open("w") as f:
                f.write("idx\taddr\tfile_off\tsubsystem\tactive_pes\tactive_agus\tw24\tw25\tw26\tw27\txbar\tw31\n")
                for i, (a, off, w) in enumerate(items):
                    apes = sum(1 for j in range(8) if w[j])
                    aagus = sum(1 for k in range(12) if w[33 + k * 6] & 0x80000000)
                    f.write(
                        f"{i}\t0x{a:08x}\t0x{off:05x}\t{classify_t2(a)}\t{apes}\t{aagus}\t"
                        f"{w[24]:08x}\t{w[25]:08x}\t{w[26]:08x}\t{w[27]:08x}\t"
                        f"{w[28]:04x}/{w[29]:04x}/{w[30]:04x}\t{w[31]:08x}\n"
                    )
            print(f"Wrote {args.tsv}")

    elif args.cmd == "dump":
        data = args.image.read_bytes()
        off = args.addr - args.base
        if off < 0 or off + UCODE_BYTES > len(data):
            sys.exit(f"Address 0x{args.addr:08x} out of range for base 0x{args.base:08x}")
        words = struct.unpack_from(f"<{UCODE_WORDS}I", data, off)
        print(disassemble_ucode(words, f"0x{args.addr:08x} ({classify_t2(args.addr)})"))

    elif args.cmd == "bin":
        raw = args.file.read_bytes()
        if len(raw) != UCODE_BYTES:
            sys.exit(f"Expected {UCODE_BYTES} bytes, got {len(raw)}")
        words = struct.unpack(f"<{UCODE_WORDS}I", raw)
        print(disassemble_ucode(words, args.file.name))

    elif args.cmd == "diff":
        da, db = args.img_a.read_bytes(), args.img_b.read_bytes()
        ia, ib = scan_image(da, args.base_a), scan_image(db, args.base_b)
        ca = collections.Counter(da[o : o + UCODE_BYTES] for _, o, _ in ia)
        cb = collections.Counter(db[o : o + UCODE_BYTES] for _, o, _ in ib)
        print(f"{args.img_a.name}: {len(ia)} | {args.img_b.name}: {len(ib)} | Identical: {sum((ca & cb).values())}")
        only_a, only_b = ca - cb, cb - ca
        for a, o, w in ia:
            if da[o : o + UCODE_BYTES] in only_a:
                print(f"  Only in {args.img_a.name}: 0x{a:08x} ({classify_t2(a)})")
        for a, o, w in ib:
            if db[o : o + UCODE_BYTES] in only_b:
                print(f"  Only in {args.img_b.name}: 0x{a:08x}")


if __name__ == "__main__":
    main()
