#!/usr/bin/env python3
"""Static analysis helper for decrypted PSP PRX (ELF type 0xFFA0) modules.

Loads the module at base 0, applies data-word relocations from both the old
(0x700000A0) and the compressed (0x700000A1) relocation formats, and annotates
lui/addiu pairs with the segment-relative address they resolve to.

usage: prxdis.py FILE info | dis START END | str | data ADDR LEN | hex ADDR LEN | usbdesc

NID names come from $PRXDIS_NIDS or nids.json next to this script (see nidb.py); without it,
imports print as LIBRARY_NID.
"""
import struct, sys, json, os
from capstone import Cs, CS_ARCH_MIPS, CS_MODE_MIPS32, CS_MODE_LITTLE_ENDIAN
_NP = os.environ.get('PRXDIS_NIDS') or os.path.join(os.path.dirname(os.path.abspath(__file__)), 'nids.json')
NIDS = json.load(open(_NP)) if os.path.exists(_NP) else {}
md = Cs(CS_ARCH_MIPS, CS_MODE_MIPS32 + CS_MODE_LITTLE_ENDIAN)

class Prx:
    def __init__(s, path):
        d = open(path, 'rb').read()
        phoff, = struct.unpack_from('<I', d, 28); phnum, = struct.unpack_from('<H', d, 44)
        segs = []
        for i in range(phnum):
            t, off, va, pa, fsz, msz = struct.unpack_from('<6I', d, phoff + 32 * i)
            if t == 1: segs.append((off, va, pa, fsz, msz))
        top = max(va + msz for _, va, _, _, msz in segs)
        s.mem = bytearray(top)
        for off, va, pa, fsz, msz in segs: s.mem[va:va + fsz] = d[off:off + fsz]
        s.text_end = segs[0][1] + segs[0][3]
        s.segva = [va for _, va, _, _, _ in segs]
        s.rseg = {}  # loc -> (type, addr_seg)
        for i in range(phnum):
            t, off, va, pa, fsz, msz = struct.unpack_from('<6I', d, phoff + 32 * i)
            if t == 0x700000a1: s._rel2(d[off:off + fsz], len(segs))
            elif t == 0x700000a0:
                for k in range(0, fsz, 8):
                    o, inf = struct.unpack_from('<II', d, off + k)
                    s.rseg[s.segva[(inf >> 8) & 0xff] + o] = (inf & 0xff, (inf >> 16) & 0xff)
        for loc, (ty, sg) in s.rseg.items():
            if ty == 2 and loc + 4 <= len(s.mem):
                v = struct.unpack_from('<I', s.mem, loc)[0]
                struct.pack_into('<I', s.mem, loc, (v + s.segva[sg]) & 0xffffffff)
        pa = segs[0][2]; s.mi = (pa & 0x7fffffff) - segs[0][0]
        s.name = s.mem[s.mi + 4:s.mi + 32].split(b'\0')[0].decode()
        s.gp, s.et, s.ee, s.st, s.se = struct.unpack_from('<5I', s.mem, s.mi + 32)
        s.stubs = {}; s.imports = []
        a = s.st
        while a < s.se:
            nm, ver, fl, esz, vc, fc, nids, funcs = struct.unpack_from('<IHHBBHII', s.mem, a)
            lib = s.cstr(nm)
            for k in range(fc):
                nid = s.w(nids + 4 * k); nn = NIDS.get('%08x' % nid, '%s_%08X' % (lib, nid))
                s.stubs[funcs + 8 * k] = nn; s.imports.append((lib, nid, nn, funcs + 8 * k))
            a += esz * 4
        s.exports = []
        a = s.et
        while a < s.ee:
            nm, ver, at, esz, vc, fc, ent = struct.unpack_from('<IHHBBHI', s.mem, a)
            lib = s.cstr(nm) if nm else '(syslib)'
            for k in range(fc + vc):
                nid = s.w(ent + 4 * k); addr = s.w(ent + 4 * (fc + vc) + 4 * k)
                s.exports.append((lib, nid, NIDS.get('%08x' % nid, '%s_%08X' % (lib, nid)), addr, k >= fc))
            a += esz * 4
        s.labels = {addr: n for _, _, n, addr, _ in s.exports}
    def _rel2(s, b, nseg):
        fb, tb = b[2], b[3]
        sb = 1
        while (1 << sb) < nseg: sb += 1
        p = 4; ft = b[p:p + b[p]]; p += b[p]; tt = b[p:p + b[p]]; p += b[p]
        base = 0; offseg = 0
        while p + 2 <= len(b):
            cmd = b[p] | b[p + 1] << 8; p += 2
            flag = ft[(cmd & ((1 << fb) - 1))]
            seg = (cmd >> fb) & ((1 << sb) - 1)
            ty = tt[(cmd >> (fb + sb)) & ((1 << tb) - 1)]
            if flag & 1 == 0:
                offseg = seg
                if flag & 6 == 0: base = cmd >> (sb + fb)
                elif flag & 6 == 4: base = struct.unpack_from('<I', b, p)[0]; p += 4
                continue
            sh = tb + sb + fb
            scmd = cmd - 0x10000 if cmd & 0x8000 else cmd
            if flag & 6 == 0: base += scmd >> sh
            elif flag & 6 == 2: base += ((scmd >> sh) << 16) | b[p] | b[p + 1] << 8; p += 2
            elif flag & 6 == 4: base = struct.unpack_from('<I', b, p)[0]; p += 4
            if ty == 4 and flag & 0x38 in (0, 0x10): p += 2
            s.rseg[(base + s.segva[offseg]) & 0xffffffff] = (ty, seg)
    def w(s, a): return struct.unpack_from('<I', s.mem, a)[0]
    def cstr(s, a):
        e = s.mem.index(b'\0', a); return s.mem[a:e].decode('latin-1')
    def strat(s, a):
        if 0 <= a < len(s.mem) - 1 and a >= s.text_end - 0x8000:
            e = s.mem.find(b'\0', a)
            t = s.mem[a:e]
            if 2 <= len(t) < 120 and all(32 <= c < 127 or c in (9, 10) for c in t): return t.decode()
        return None
    def dis(s, start, end, out=sys.stdout):
        hi = {}
        for a in range(start, end, 4):
            w = s.w(a); txt = '.word 0x%08x' % w; note = ''
            for ins in md.disasm(struct.pack('<I', w), a):
                txt = '%s %s' % (ins.mnemonic, ins.op_str)
            op = w >> 26; rs = (w >> 21) & 31; rt = (w >> 16) & 31; imm = w & 0xffff; simm = imm - 0x10000 if imm & 0x8000 else imm
            rs_ = s.rseg.get(a)
            sb_ = s.segva[rs_[1]] if rs_ else 0
            if op == 0x0f: hi[rt] = (imm << 16) + sb_
            elif op in (0x09, 0x0d, 0x23, 0x21, 0x25, 0x24, 0x20, 0x2b, 0x29, 0x28) and rs in hi:
                v = (hi[rs] | imm) if op == 0x0d else (hi[rs] + simm) & 0xffffffff
                st = s.strat(v); note = '; =0x%x' % v + (' "%s"' % st if st else '')
                if op in (0x09, 0x0d) and rt == rs: hi[rt] = v
            if op == 0x03:
                t = (w & 0x3ffffff) << 2; note = '; ' + s.stubs.get(t, s.labels.get(t, 'sub_%x' % t))
            if a in s.labels: out.write('\n%s:\n' % s.labels[a])
            out.write('%06x: %08x  %-34s %s\n' % (a, w, txt, note))
    def strings(s):
        a = 0; m = s.mem
        while a < len(m):
            e = m.find(b'\0', a)
            if e < 0: break
            t = m[a:e]
            if len(t) >= 4 and all(32 <= c < 127 for c in t): print('%06x %s' % (a, t.decode()))
            a = e + 1

if __name__ == '__main__':
    p = Prx(sys.argv[1]); cmd = sys.argv[2]
    if cmd == 'info':
        print('module', p.name, 'gp=%x text_end=%x memsz=%x' % (p.gp, p.text_end, len(p.mem)))
        for e in p.exports: print('EXP %-28s %08x %-40s %06x%s' % (e[0], e[1], e[2], e[3], ' var' if e[4] else ''))
        for i in p.imports: print('IMP %-28s %08x %-40s %06x' % i)
    elif cmd == 'dis': p.dis(int(sys.argv[3], 16), int(sys.argv[4], 16))
    elif cmd == 'str': p.strings()
    elif cmd == 'data':
        a = int(sys.argv[3], 16); n = int(sys.argv[4], 16)
        for o in range(a, a + n, 16): print('%06x: %s' % (o, ' '.join('%08x' % p.w(x) for x in range(o, min(o + 16, a + n), 4))))

def hexb(p, a, n):
    for o in range(a, a + n, 16): print('%06x: %s' % (o, ' '.join('%02x' % c for c in p.mem[o:min(o + 16, a + n)])))


def usbdesc(p):
    """Print USB descriptor templates (device descriptor then the descriptors after it)."""
    mem = bytes(p.mem); i = mem.find(b'\x12\x01\x00\x02')
    while i >= 0:
        print('device @%x: %s' % (i, mem[i:i + 18].hex(' ')))
        k = i + 18
        while k < min(i + 0x140, len(mem) - 1):
            b, t = mem[k], mem[k + 1]
            if (b, t) in ((9, 2), (9, 4), (7, 5), (9, 5)) or (t in (0x24, 0x25) and 4 <= b <= 16):
                print('  @%x %s' % (k, mem[k:k + b].hex(' '))); k += b
            else: k += 1
        i = mem.find(b'\x12\x01\x00\x02', i + 1)


if __name__ == '__main__' and sys.argv[2] == 'hex': hexb(Prx(sys.argv[1]), int(sys.argv[3], 16), int(sys.argv[4], 16))
if __name__ == '__main__' and sys.argv[2] == 'usbdesc': usbdesc(Prx(sys.argv[1]))
