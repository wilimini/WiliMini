#!/usr/bin/env python3
"""
Compile all C/C++ files in scratch/me_decomp/src/ using psp-gcc-4.1.0:local
and verify every @target function against me_t2img.img.
"""
import glob
import os
import re
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import diff_fn

DECOMP_ROOT = diff_fn.DECOMP_ROOT
ME_IMG = diff_fn.ME_IMG
BASE_ADDR = diff_fn.BASE_ADDR

def main():
    srcs = sorted(glob.glob(f"{DECOMP_ROOT}/src/**/*.[cC]*", recursive=True))
    srcs = [s for s in srcs if s.endswith((".c", ".cpp"))]
    if not srcs:
        print("No source files found.")
        return

    os.makedirs(f"{DECOMP_ROOT}/build", exist_ok=True)
    # Compile all in one docker call for speed
    cmds = []
    objs = {}
    for s in srcs:
        rel_s = os.path.relpath(s, DECOMP_ROOT)
        obj_name = rel_s.replace("/", "_").replace(".", "_") + ".o"
        rel_o = f"build/{obj_name}"
        objs[s] = f"{DECOMP_ROOT}/{rel_o}"
        is_cpp = s.endswith(".cpp")
        tool = "psp-g++" if is_cpp else "psp-gcc"
        extra = "-fno-exceptions -fno-rtti" if is_cpp else ""
        cmds.append(
            f"{tool} -O2 -G0 -fno-pic -mno-abicalls -ffreestanding -fno-optimize-sibling-calls "
            f"{extra} -I /work/include -c {rel_s} -o {rel_o}"
        )

    res = subprocess.run(
        ["docker", "run", "--rm", "-v", f"{DECOMP_ROOT}:/work", "-w", "/work",
         "psp-gcc-4.1.0:local", "sh", "-ec", " && ".join(cmds)],
        capture_output=True, text=True
    )
    if res.returncode != 0:
        print("BUILD FAILED:\n" + res.stderr, file=sys.stderr)
        sys.exit(1)

    with open(ME_IMG, "rb") as f:
        img = f.read()

    tot_fns = 0
    tot_orig_insns = 0
    tot_mnem_match = 0
    tot_exact_insns = 0
    same_len_fns = 0

    by_sub = {}
    for s in srcs:
        sub = os.path.relpath(s, f"{DECOMP_ROOT}/src").split(os.sep)[0]
        by_sub.setdefault(sub, [0, 0, 0, 0])  # fns, orig_insns, mnem_match, same_len
        for addr, size, sym in diff_fn.parse_targets(s):
            off = addr - BASE_ADDR
            orig = diff_fn.disasm_raw_bytes(img[off:off+size], addr)
            comp = diff_fn.disasm_elf_sym(objs[s], sym)
            n = max(len(orig), len(comp))
            exact = 0
            mnem = 0
            for i in range(min(len(orig), len(comp))):
                if orig[i][1] == comp[i][1]:
                    exact += 1
                    mnem += 1
                elif diff_fn.norm_insn(orig[i][2]).split(" ")[0] == diff_fn.norm_insn(comp[i][2]).split(" ")[0]:
                    mnem += 1
            tot_fns += 1
            tot_orig_insns += len(orig)
            tot_mnem_match += mnem
            tot_exact_insns += exact
            if len(orig) == len(comp):
                same_len_fns += 1
                by_sub[sub][3] += 1
            by_sub[sub][0] += 1
            by_sub[sub][1] += len(orig)
            by_sub[sub][2] += mnem

    print(f"{'Subsystem':18s} {'Funcs':>6s} {'ExactLen':>9s} {'Insns':>7s} {'MnemMatch':>10s}")
    print("-" * 56)
    for sub in sorted(by_sub):
        fns, ins, mm, sl = by_sub[sub]
        pct = 100.0 * mm / ins if ins else 0.0
        print(f"{sub:18s} {fns:6d} {sl:9d} {ins:7d} {pct:9.1f}%")
    print("-" * 56)
    pct_tot = 100.0 * tot_mnem_match / tot_orig_insns if tot_orig_insns else 0.0
    print(f"{'TOTAL REWRITTEN':18s} {tot_fns:6d} {same_len_fns:9d} {tot_orig_insns:7d} {pct_tot:9.1f}%")
    print(f"Coverage of me_t2img.img: {tot_fns}/1528 functions ({100.0*tot_fns/1528:.2f}%), "
          f"{tot_orig_insns*4}/550476 bytes ({100.0*tot_orig_insns*4/550476:.2f}%)")

if __name__ == "__main__":
    main()
