#!/usr/bin/env python3
"""Relocate a PRX to fixed addresses and write a flat image plus a symbol list.

    prx2bin.py MODULE.prx OUT_PREFIX

Writes OUT_PREFIX.bin (segments at their link addresses, segment 0 at 0, every
relocation applied as the PSP loader would with each segment at its own
address) and OUT_PREFIX.syms (``address name`` per line: import stubs with NID
names, exports, module info). A disassembler or decompiler can then load the
image as raw little-endian MIPS32 at base 0. Handles 0x700000A1 (compressed)
and 0x700000A0 relocation sections.
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import prxdis  # noqa: E402

# Relocation type numbers. 0x700000A0 sections use the ELF R_MIPS_* values; the
# compressed 0x700000A1 format has its own (4 = HI16 with the LO16 addend inline).
TYPES_A0 = {'w32': {2}, 'hi': {5}, 'lo': {6}, 'j26': {4}}
TYPES_A1 = {'w32': {2}, 'hi': {4}, 'lo': {1, 5}, 'j26': {3, 6, 7}}
R_MIPS_HI16, R_MIPS_LO16 = 5, 6


def parse_a1(b, segva):
    """Yield (location, type, target segment, hi16 addend or None)."""
    fb, tb = b[2], b[3]
    nseg = len(segva)
    sb = 1
    while (1 << sb) < nseg:
        sb += 1
    p = 4
    ft = b[p:p + b[p]]; p += b[p]
    tt = b[p:p + b[p]]; p += b[p]
    base = 0
    offseg = 0
    while p + 2 <= len(b):
        cmd = b[p] | b[p + 1] << 8; p += 2
        flag = ft[cmd & ((1 << fb) - 1)]
        seg = (cmd >> fb) & ((1 << sb) - 1)
        ty = tt[(cmd >> (fb + sb)) & ((1 << tb) - 1)]
        if flag & 1 == 0:
            offseg = seg
            if flag & 6 == 0:
                base = cmd >> (sb + fb)
            elif flag & 6 == 4:
                base = struct.unpack_from('<I', b, p)[0]; p += 4
            continue
        sh = tb + sb + fb
        scmd = cmd - 0x10000 if cmd & 0x8000 else cmd
        if flag & 6 == 0:
            base += scmd >> sh
        elif flag & 6 == 2:
            base += ((scmd >> sh) << 16) | b[p] | b[p + 1] << 8; p += 2
        elif flag & 6 == 4:
            base = struct.unpack_from('<I', b, p)[0]; p += 4
        addend = None
        if ty == 4:
            if flag & 0x38 in (0, 0x10):
                addend = struct.unpack_from('<h', b, p)[0]; p += 2
        yield (base + segva[offseg]) & 0xffffffff, ty, seg, addend


def apply(path):
    p = prxdis.Prx(path)
    d = open(path, 'rb').read()
    phoff, = struct.unpack_from('<I', d, 28)
    phnum, = struct.unpack_from('<H', d, 44)
    segs = []
    for i in range(phnum):
        t, off, va, pa, fsz, msz = struct.unpack_from('<6I', d, phoff + 32 * i)
        if t == 1:
            segs.append((off, va, fsz))
    mem = bytearray(p.mem)
    for off, va, fsz in segs:  # start again from unrelocated bytes
        mem[va:va + fsz] = d[off:off + fsz]
    segva = p.segva
    relocs = []
    for i in range(phnum):
        t, off, va, pa, fsz, msz = struct.unpack_from('<6I', d, phoff + 32 * i)
        if t == 0x700000A1:
            relocs += list(parse_a1(d[off:off + fsz], segva))
        elif t == 0x700000A0:
            raw = [struct.unpack_from('<II', d, off + k) for k in range(0, fsz, 8)]
            for k, (o, inf) in enumerate(raw):
                ty, oseg, aseg = inf & 0xFF, (inf >> 8) & 0xFF, (inf >> 16) & 0xFF
                addend = None
                if ty == R_MIPS_HI16:
                    for o2, inf2 in raw[k + 1:]:
                        if inf2 & 0xFF == R_MIPS_LO16:
                            lo_loc = segva[(inf2 >> 8) & 0xFF] + o2
                            addend = struct.unpack_from('<h', d, segs[0][0] + lo_loc)[0] if lo_loc < segs[0][2] else 0
                            break
                relocs.append((segva[oseg] + o, ty, aseg, addend))
    a1 = any(struct.unpack_from('<I', d, phoff + 32 * i)[0] == 0x700000A1 for i in range(phnum))
    T = TYPES_A1 if a1 else TYPES_A0
    n = 0
    for loc, ty, sg, addend in relocs:
        if loc + 4 > len(mem):
            continue
        base = segva[sg]
        ins = struct.unpack_from('<I', mem, loc)[0]
        if ty in T['w32']:
            ins = (ins + base) & 0xFFFFFFFF
        elif ty in T['hi']:
            full = ((ins & 0xFFFF) << 16) + (addend or 0) + base
            ins = (ins & 0xFFFF0000) | (((full + 0x8000) >> 16) & 0xFFFF)
        elif ty in T['lo']:
            ins = (ins & 0xFFFF0000) | (((ins & 0xFFFF) + base) & 0xFFFF)
        elif ty in T['j26']:
            tgt = ((ins & 0x3FFFFFF) << 2) + base
            ins = (ins & 0xFC000000) | ((tgt >> 2) & 0x3FFFFFF)
        else:
            continue
        struct.pack_into('<I', mem, loc, ins)
        n += 1
    syms = {}
    for addr, name in p.stubs.items():
        syms[addr] = name
    for lib, nid, name, addr, var in p.exports:
        syms.setdefault(addr, name)
    syms.setdefault(p.mi, 'module_info')
    return mem, syms, n, len(relocs)


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    mem, syms, n, total = apply(sys.argv[1])
    open(sys.argv[2] + '.bin', 'wb').write(mem)
    with open(sys.argv[2] + '.syms', 'w') as f:
        for a in sorted(syms):
            f.write('%08x %s\n' % (a, syms[a]))
    print('%d bytes, %d of %d relocations applied, %d symbols' % (len(mem), n, total, len(syms)))


if __name__ == '__main__':
    main()
