#!/usr/bin/env python3
"""Inventory AVC ASIC register accesses and function ranges in a decrypted ME image."""
import sys, json, collections
sys.path.insert(0, __import__('os').path.dirname(__file__))
from medis import load, custom


def functions(words, base):
    # prologue: addiu sp, sp, -N  (0x27bdXXXX with negative imm)
    starts = [base + 4 * i for i, w in enumerate(words) if (w >> 16) == 0x27bd and (w & 0x8000)]
    return starts


def owner(starts, a):
    import bisect
    k = bisect.bisect_right(starts, a) - 1
    return starts[k] if k >= 0 else None


def scan(path, base):
    _, words = load(path)
    st = functions(words, base)
    regs = collections.defaultdict(lambda: {'rd': [], 'wr': []})
    for i, w in enumerate(words):
        c = custom(w)
        if c:
            a = base + 4 * i
            regs[c[2]]['rd' if c[0] == 'avc_rd' else 'wr'].append(a)
    funcs = collections.defaultdict(set)
    for r, d in regs.items():
        for k in ('rd', 'wr'):
            for a in d[k]:
                funcs[owner(st, a)].add(r)
    return words, st, regs, funcs


if __name__ == '__main__':
    path, base = sys.argv[1], int(sys.argv[2], 16)
    words, st, regs, funcs = scan(path, base)
    print('functions(prologues)=%d  avc_regs=%d  rd=%d wr=%d' % (
        len(st), len(regs), sum(len(v['rd']) for v in regs.values()), sum(len(v['wr']) for v in regs.values())))
    banks = collections.Counter(r >> 8 for r in regs)
    print('banks', dict(sorted(banks.items())))
    lo = min(min(v['rd'] + v['wr']) for v in regs.values()); hi = max(max(v['rd'] + v['wr']) for v in regs.values())
    print('avc access span %08x..%08x' % (lo, hi))
    if len(sys.argv) > 3:
        json.dump({'%04x' % r: {k: ['%08x' % a for a in v[k]] for k in v} for r, v in sorted(regs.items())},
                  open(sys.argv[3], 'w'), indent=1)
        json.dump({'%08x' % f: sorted('%04x' % r for r in rs) for f, rs in sorted(funcs.items())},
                  open(sys.argv[3] + '.funcs.json', 'w'), indent=1)
