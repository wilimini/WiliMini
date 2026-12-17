#!/usr/bin/env python3
"""Allegrex/ME disassembler helper: decodes custom AVC ASIC ops (op 0x1a/0x2c, rs=7)."""
import struct, sys, re
from capstone import Cs, CS_ARCH_MIPS, CS_MODE_MIPS32, CS_MODE_LITTLE_ENDIAN

REG = ['zero','at','v0','v1','a0','a1','a2','a3','t0','t1','t2','t3','t4','t5','t6','t7',
       's0','s1','s2','s3','s4','s5','s6','s7','t8','t9','k0','k1','gp','sp','fp','ra']
md = Cs(CS_ARCH_MIPS, CS_MODE_MIPS32 + CS_MODE_LITTLE_ENDIAN)


def load(path):
    data = open(path, 'rb').read()
    return data, struct.unpack('<%dI' % (len(data) // 4), data[:len(data) // 4 * 4])


def custom(w):
    op, rs, rt, imm = w >> 26, (w >> 21) & 31, (w >> 16) & 31, w & 0xffff
    if rs == 7 and op == 0x1a:
        return 'avc_rd', REG[rt], imm
    if rs == 7 and op == 0x2c:
        return 'avc_wr', REG[rt], imm
    return None


def allegrex(w):
    # SPECIAL funct 0x2c/0x2d are Allegrex max/min; capstone prints them as .word.
    if w >> 26 == 0 and (w >> 6) & 31 == 0 and (w & 0x3f) in (0x2c, 0x2d):
        rd, rs, rt = (w >> 11) & 31, (w >> 21) & 31, (w >> 16) & 31
        return '%s $%s, $%s, $%s' % ('max' if w & 0x3f == 0x2c else 'min', REG[rd], REG[rs], REG[rt])
    return None


def dis(words, base, i):
    w = words[i]
    a = allegrex(w)
    if a:
        return a
    c = custom(w)
    if c:
        return '%s %s, 0x%04x' % (c[0], c[1], c[2]) if c[0] == 'avc_rd' else '%s 0x%04x, %s' % (c[0], c[2], c[1])
    for ins in md.disasm(struct.pack('<I', w), base + 4 * i):
        return '%s %s' % (ins.mnemonic, ins.op_str)
    return '.word 0x%08x' % w


def listing(path, base, start, end):
    _, words = load(path)
    for a in range(start, end, 4):
        i = (a - base) // 4
        print('%08x: %08x  %s' % (a, words[i], dis(words, base, i)))


if __name__ == '__main__':
    path, base, start, end = sys.argv[1], int(sys.argv[2], 16), int(sys.argv[3], 16), int(sys.argv[4], 16)
    listing(path, base, start, end)
