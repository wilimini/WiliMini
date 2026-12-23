#!/usr/bin/env python3
"""
Compile a C/C++ file with the old psp-gcc-4.1.0 Docker container (or host psp-gcc)
and diff each annotated function instruction-by-instruction against me_t2img.img.

Annotate functions in C/C++ source with:
    // @target 0x88367094 0x14 symbol_name
or pass --addr, --size, --sym on the CLI.
"""
import argparse
import os
import re
import struct
import subprocess
import sys
import tempfile

BASE_ADDR = 0x88300000
DECOMP_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ME_IMG = os.environ.get("ME_IMG", os.path.join(DECOMP_ROOT, "me_t2img.img"))
HOST_OBJDUMP = os.environ.get(
    "PSP_OBJDUMP",
    os.path.join(os.environ.get("PSPDEV", ""), "bin", "psp-objdump")
    if os.environ.get("PSPDEV") else "psp-objdump",
)

MIPS_REGS = [
    "zero","at","v0","v1","a0","a1","a2","a3",
    "t0","t1","t2","t3","t4","t5","t6","t7",
    "s0","s1","s2","s3","s4","s5","s6","s7",
    "t8","t9","k0","k1","gp","sp","fp","ra",
]

def decode_avc_word(word):
    op = word & 0xffe00000
    if op == 0x68e00000:
        rt = (word >> 16) & 0x1f
        reg = word & 0xffff
        return f"avc_rd\t{MIPS_REGS[rt]}, 0x{reg:04x}"
    if op == 0xb0e00000:
        rt = (word >> 16) & 0x1f
        reg = word & 0xffff
        return f"avc_wr\t{MIPS_REGS[rt]}, 0x{reg:04x}"
    return None

def disasm_raw_bytes(data, start_addr):
    with tempfile.NamedTemporaryFile(suffix=".bin", delete=False) as tf:
        tf.write(data)
        tmp = tf.name
    try:
        out = subprocess.check_output(
            [HOST_OBJDUMP, "-D", "-b", "binary", "-m", "mips:allegrex", "-EL",
             f"--adjust-vma=0x{start_addr:x}", tmp],
            text=True, stderr=subprocess.DEVNULL
        )
    finally:
        os.unlink(tmp)
    insns = []
    for line in out.splitlines():
        m = re.match(r"\s*([0-9a-f]+):\s+([0-9a-f]{8})\s+(.*)", line)
        if m:
            addr = int(m.group(1), 16)
            word = int(m.group(2), 16)
            txt = m.group(3).strip()
            avc = decode_avc_word(word)
            if avc:
                txt = avc
            insns.append((addr, word, txt))
    return insns

def disasm_elf_sym(obj_path, sym_name):
    out = subprocess.check_output(
        [HOST_OBJDUMP, "-d", "-r", obj_path],
        text=True, stderr=subprocess.DEVNULL
    )
    insns = []
    in_sym = False
    for line in out.splitlines():
        hm = re.match(r"^[0-9a-f]+ <([^>]+)>:", line)
        if hm:
            in_sym = (hm.group(1) == sym_name)
            continue
        if not in_sym:
            continue
        m = re.match(r"\s*([0-9a-f]+):\s+([0-9a-f]{8})\s+(.*)", line)
        if m:
            addr = int(m.group(1), 16)
            word = int(m.group(2), 16)
            txt = m.group(3).strip()
            avc = decode_avc_word(word)
            if avc:
                txt = avc
            insns.append((addr, word, txt))
        elif "R_MIPS_" in line and insns:
            # Attach relocation note
            a, w, t = insns[-1]
            insns[-1] = (a, w, t + "  [" + line.strip().split()[-1] + "]")
    return insns

def norm_insn(txt):
    # Strip trailing comments / reloc annotations for mnemonic comparison
    t = txt.split("#")[0].split("[")[0].strip()
    t = re.sub(r"\s+", " ", t)
    return t

def compile_src(src_path, out_obj, compiler="docker-4.1.0", opt="-O2", extra_flags=None):
    is_cpp = src_path.endswith((".cpp", ".cc", ".cxx"))
    flags = [opt, "-G0", "-fno-pic", "-mno-abicalls", "-ffreestanding",
             "-fno-optimize-sibling-calls",
             "-Wall", "-Wextra", "-Wno-unused-parameter"]
    if is_cpp:
        flags += ["-fno-exceptions", "-fno-rtti"]
    if extra_flags:
        flags += extra_flags

    if compiler == "docker-4.1.0":
        tool = "psp-g++" if is_cpp else "psp-gcc"
        rel_src = os.path.relpath(os.path.abspath(src_path), DECOMP_ROOT)
        rel_obj = os.path.relpath(os.path.abspath(out_obj), DECOMP_ROOT)
        cmd = [
            "docker", "run", "--rm",
            "-v", f"{DECOMP_ROOT}:/work",
            "-w", "/work",
            "psp-gcc-4.1.0:local",
            tool, *flags, "-I", "/work/include", "-c", rel_src, "-o", rel_obj
        ]
    else:
        psp_bin = os.path.join(os.environ.get("PSPDEV", ""), "bin") if os.environ.get("PSPDEV") else ""
        tool = os.path.join(psp_bin, "psp-g++" if is_cpp else "psp-gcc") if psp_bin else ("psp-g++" if is_cpp else "psp-gcc")
        cmd = [tool, *flags, "-I", f"{DECOMP_ROOT}/include", "-c", src_path, "-o", out_obj]

    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode != 0:
        print(f"COMPILE FAILED ({compiler}):\n{res.stderr}", file=sys.stderr)
        sys.exit(1)

def parse_targets(src_path):
    targets = []
    with open(src_path) as f:
        for line in f:
            m = re.search(r"@target\s+0x([0-9a-fA-F]+)\s+0x([0-9a-fA-F]+)\s+(\S+)", line)
            if m:
                targets.append((int(m.group(1), 16), int(m.group(2), 16), m.group(3)))
    return targets

def diff_one(orig, comp, sym, addr, verbose=True):
    n = max(len(orig), len(comp))
    exact_word = 0
    exact_mnem = 0
    for i in range(n):
        ow = orig[i][1] if i < len(orig) else None
        cw = comp[i][1] if i < len(comp) else None
        ot = orig[i][2] if i < len(orig) else "<missing>"
        ct = comp[i][2] if i < len(comp) else "<missing>"
        if ow is not None and cw is not None:
            if ow == cw:
                exact_word += 1
                exact_mnem += 1
            elif norm_insn(ot).split(" ")[0] == norm_insn(ct).split(" ")[0]:
                exact_mnem += 1
    tot = len(orig) if orig else 1
    print(f"=== {sym} @ 0x{addr:08x} | orig={len(orig)} insns, comp={len(comp)} insns | "
          f"exact_word={exact_word}/{tot} ({100*exact_word/tot:.1f}%) | "
          f"mnem_match={exact_mnem}/{tot} ({100*exact_mnem/tot:.1f}%) ===")
    if verbose:
        for i in range(n):
            o_str = f"{orig[i][0]:08x}: {orig[i][1]:08x} {orig[i][2]}" if i < len(orig) else ""
            c_str = f"{comp[i][0]:04x}: {comp[i][1]:08x} {comp[i][2]}" if i < len(comp) else ""
            mark = "  "
            if i >= len(orig) or i >= len(comp):
                mark = "!!"
            elif orig[i][1] != comp[i][1]:
                o_op = norm_insn(orig[i][2]).split(" ")[0]
                c_op = norm_insn(comp[i][2]).split(" ")[0]
                mark = "~ " if o_op == c_op else "! "
            print(f"{mark} {o_str:48s} | {c_str}")
    return exact_word, len(orig), len(comp)

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("src", help="C or C++ source file inside me_decomp/")
    ap.add_argument("--compiler", default="docker-4.1.0", choices=["docker-4.1.0", "host-15.2"])
    ap.add_argument("--opt", default="-O2")
    ap.add_argument("--addr", help="Target address hex (overrides @target)")
    ap.add_argument("--size", help="Target byte size hex (overrides @target)")
    ap.add_argument("--sym", help="Symbol name (overrides @target)")
    ap.add_argument("-q", "--quiet", action="store_true")
    args = ap.parse_args()

    os.makedirs(f"{DECOMP_ROOT}/build", exist_ok=True)
    obj_path = f"{DECOMP_ROOT}/build/{os.path.basename(args.src)}.o"
    compile_src(args.src, obj_path, compiler=args.compiler, opt=args.opt)

    if args.addr and args.size and args.sym:
        targets = [(int(args.addr, 16), int(args.size, 16), args.sym)]
    else:
        targets = parse_targets(args.src)
        if not targets:
            print("No @target annotations found in source!", file=sys.stderr)
            sys.exit(1)

    with open(ME_IMG, "rb") as f:
        img = f.read()

    for addr, size, sym in targets:
        off = addr - BASE_ADDR
        orig = disasm_raw_bytes(img[off:off+size], addr)
        comp = disasm_elf_sym(obj_path, sym)
        diff_one(orig, comp, sym, addr, verbose=not args.quiet)

if __name__ == "__main__":
    main()
