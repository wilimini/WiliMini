#!/usr/bin/env python3
"""Check whether H.264 High-profile residuals can be re-expressed exactly in
Main-profile form at a low QP.

Two cases are tested with bit-exact integer models of the H.264 dequantisation
and inverse transforms (clauses 8.5.12 and 8.5.13; flat scaling matrices):

* luma: an 8x8-transform residual (High) re-expressed as four 4x4-transform
  blocks at QP 0..3;
* chroma: a 4:2:0 chroma residual (2x2 DC + 4 AC blocks) at the original chroma
  QP, re-expressed at chroma QP 0..1 (needed because changing the MB's QP_Y
  changes QP_C as well).

Random sparse coefficient blocks stand in for real streams. A first guess comes
from the linear inverse (what an encoder's forward transform and quantisation
compute). Misses are then fixed with a small greedy search over +-1/+-2 level
changes, and pairs of +-1 changes.

Usage: requant_check.py [--samples N] [--seed S] [--hard]
"""
import argparse
import itertools
import random

import numpy as np

V4 = [[10, 16, 13], [11, 18, 14], [13, 20, 16], [14, 23, 18], [16, 25, 20], [18, 29, 23]]
V8 = [[20, 18, 32, 19, 25, 24], [22, 19, 35, 21, 28, 26], [26, 23, 42, 24, 33, 31],
      [28, 25, 45, 26, 35, 33], [32, 28, 51, 30, 40, 38], [36, 32, 58, 34, 46, 43]]


def _ls4(m):
    s = np.zeros((4, 4), dtype=np.int64)
    for i in range(4):
        for j in range(4):
            k = 0 if (i % 2 == 0 and j % 2 == 0) else 1 if (i % 2 == 1 and j % 2 == 1) else 2
            s[i, j] = 16 * V4[m][k]
    return s


def _ls8(m):
    s = np.zeros((8, 8), dtype=np.int64)
    for i in range(8):
        for j in range(8):
            if i % 4 == 0 and j % 4 == 0:
                k = 0
            elif i % 2 == 1 and j % 2 == 1:
                k = 1
            elif i % 4 == 2 and j % 4 == 2:
                k = 2
            elif (i % 4 == 0 and j % 2 == 1) or (i % 2 == 1 and j % 4 == 0):
                k = 3
            elif (i % 4 == 0 and j % 4 == 2) or (i % 4 == 2 and j % 4 == 0):
                k = 4
            else:
                k = 5
            s[i, j] = 16 * V8[m][k]
    return s


LS4 = [_ls4(m) for m in range(6)]
LS8 = [_ls8(m) for m in range(6)]


def deq4(c, qp):
    s = c * LS4[qp % 6]
    if qp >= 24:
        return s << (qp // 6 - 4)
    return (s + (1 << (3 - qp // 6))) >> (4 - qp // 6)


def deq8(c, qp):
    s = c * LS8[qp % 6]
    if qp >= 36:
        return s << (qp // 6 - 6)
    return (s + (1 << (5 - qp // 6))) >> (6 - qp // 6)


def idct4_1d(d):
    e0 = d[0] + d[2]; e1 = d[0] - d[2]
    e2 = (d[1] >> 1) - d[3]; e3 = d[1] + (d[3] >> 1)
    return [e0 + e3, e1 + e2, e1 - e2, e0 - e3]


def idct8_1d(d):
    a0 = d[0] + d[4]; a4 = d[0] - d[4]
    a2 = (d[2] >> 1) - d[6]; a6 = d[2] + (d[6] >> 1)
    b0 = a0 + a6; b2 = a4 + a2; b4 = a4 - a2; b6 = a0 - a6
    a1 = -d[3] + d[5] - d[7] - (d[7] >> 1)
    a3 = d[1] + d[7] - d[3] - (d[3] >> 1)
    a5 = -d[1] + d[7] + d[5] + (d[5] >> 1)
    a7 = d[3] + d[5] + d[1] + (d[1] >> 1)
    b1 = a1 + (a7 >> 2); b7 = a7 - (a1 >> 2)
    b3 = a3 + (a5 >> 2); b5 = (a3 >> 2) - a5
    return [b0 + b7, b2 + b5, b4 + b3, b6 + b1, b6 - b1, b4 - b3, b2 - b5, b0 - b7]


def idct(d, f, n):
    t = np.array([f(list(d[i])) for i in range(n)], dtype=np.int64)
    u = np.array([f(list(t[:, j])) for j in range(n)], dtype=np.int64).T
    return (u + 32) >> 6


def rec4(c, qp):
    return idct(deq4(c, qp), idct4_1d, 4)


def rec8(c, qp):
    return idct(deq8(c, qp), idct8_1d, 8)


def chroma_rec(dc2, ac, qp):
    """4:2:0 chroma: 2x2 DC levels and four 4x4 AC level blocks -> 4 residual blocks."""
    h = np.array([[1, 1], [1, -1]], dtype=np.int64)
    f = h @ dc2 @ h
    dcc = ((f * LS4[qp % 6][0, 0]) << (qp // 6)) >> 5
    out = []
    for k in range(4):
        d = deq4(ac[k], qp)
        d[0, 0] = dcc[k // 2, k % 2]
        out.append(idct(d, idct4_1d, 4))
    return out


def inverse_map(qp):
    """Inverse of the (float) linear model of rec4: residual -> levels."""
    t = np.array([[1, 1, 1, .5], [1, .5, -1, -1], [1, -.5, -1, 1], [1, -1, 1, -.5]])
    m = np.zeros((16, 16))
    for k in range(16):
        c = np.zeros((4, 4), dtype=np.int64)
        c[k // 4, k % 4] = 1 << 10
        d = deq4(c, qp).astype(float)
        m[:, k] = (t @ d @ t.T / 64.0 / (1 << 10)).reshape(16)
    return np.linalg.inv(m)


def greedy(c, err_fn, positions, pairs=True, max_iter=60):
    err = err_fn(c)
    for _ in range(max_iter):
        if not err:
            break
        best = (err, None)
        for p in positions:
            for dl in (-1, 1, -2, 2):
                c2 = c.copy(); c2[p] += dl
                e2 = err_fn(c2)
                if e2 < best[0]:
                    best = (e2, c2)
        if best[1] is None and pairs:
            for i, p in enumerate(positions):
                for q in positions[i + 1:]:
                    for dp in (-1, 1):
                        for dq in (-1, 1):
                            c2 = c.copy(); c2[p] += dp; c2[q] += dq
                            e2 = err_fn(c2)
                            if e2 < best[0]:
                                best = (e2, c2)
        if best[1] is None:
            break
        err, c = best
    return err, c


ALL16 = [(i, j) for i in range(4) for j in range(4)]
AC15 = ALL16[1:]


def requant_luma4(r, qp, minv):
    c = np.rint(minv @ r.reshape(16).astype(float)).astype(np.int64).reshape(4, 4)
    first = not (rec4(c, qp) - r).any()
    err, c = greedy(c, lambda x: int(np.abs(rec4(x, qp) - r).sum()), ALL16)
    return first, err, c


def requant_chroma(rs, qp, minv):
    acs = [np.rint(minv @ r.reshape(16).astype(float)).astype(np.int64).reshape(4, 4) for r in rs]
    want = np.array([deq4(np.pad(a[:1, :1], ((0, 3), (0, 3))), qp)[0, 0] for a in acs], dtype=float)
    f = want.reshape(2, 2) * 32.0 / (LS4[qp % 6][0, 0] * (1 << (qp // 6)))
    h = np.array([[1, 1], [1, -1]], dtype=float)
    dc2 = np.rint(h @ f @ h / 4).astype(np.int64)

    def total(dc, ac):
        return int(sum(np.abs(x - r).sum() for x, r in zip(chroma_rec(dc, ac, qp), rs)))

    for _ in range(4):
        for k in range(4):
            def err_k(a, k=k):
                t = list(acs); t[k] = a
                return int(np.abs(chroma_rec(dc2, t, qp)[k] - rs[k]).sum())
            _, acs[k] = greedy(acs[k], err_k, AC15, pairs=False, max_iter=40)
        tot = total(dc2, acs)
        if not tot:
            return 0
        best = (tot, None)
        for p in [(0, 0), (0, 1), (1, 0), (1, 1)]:
            for dl in (-1, 1):
                d2 = dc2.copy(); d2[p] += dl
                e2 = total(d2, acs)
                if e2 < best[0]:
                    best = (e2, d2)
        if best[1] is None:
            return tot
        dc2 = best[1]
    return total(dc2, acs)


def requant_chroma_strong(rs, qp, minv):
    """Slower fallback: try every 2x2 DC level offset in [-2, 2] around the
    rounded guess, then solve each block's AC levels with pair moves."""
    acs0 = [np.rint(minv @ r.reshape(16).astype(float)).astype(np.int64).reshape(4, 4) for r in rs]
    want = np.array([deq4(np.pad(a[:1, :1], ((0, 3), (0, 3))), qp)[0, 0] for a in acs0], dtype=float)
    f = want.reshape(2, 2) * 32.0 / (LS4[qp % 6][0, 0] * (1 << (qp // 6)))
    h = np.array([[1, 1], [1, -1]], dtype=float)
    dc0 = np.rint(h @ f @ h / 4).astype(np.int64)
    for d in itertools.product((0, -1, 1, -2, 2), repeat=4):
        dc2 = dc0 + np.array(d).reshape(2, 2)
        acs = [a.copy() for a in acs0]
        ok = True
        for k in range(4):
            def err_k(a, k=k):
                t = list(acs); t[k] = a
                return int(np.abs(chroma_rec(dc2, t, qp)[k] - rs[k]).sum())
            e, acs[k] = greedy(acs[k], err_k, AC15, pairs=True, max_iter=60)
            if e:
                ok = False
                break
        if ok:
            return 0
    return 1


def random_8x8(rnd, hard):
    qp = rnd.choice((16, 20, 24, 28, 32, 36, 40) if hard else (22, 26, 30, 34))
    c = np.zeros((8, 8), dtype=np.int64)
    for _ in range(rnd.randint(1, 30 if hard else 12)):
        i = min(7, int(abs(rnd.gauss(0, 2.2)))); j = min(7, int(abs(rnd.gauss(0, 2.2))))
        c[i, j] += rnd.choice((-1, 1)) * max(1, int(abs(rnd.gauss(0, 8 if hard else 3))))
    return rec8(c, qp)


def random_chroma(rnd):
    qp = rnd.choice((20, 24, 28, 32, 36))
    dc = np.array([[rnd.randint(-20, 20) for _ in range(2)] for _ in range(2)], dtype=np.int64)
    ac = []
    for _ in range(4):
        a = np.zeros((4, 4), dtype=np.int64)
        for _ in range(rnd.randint(0, 4)):
            p = rnd.randint(1, 15)
            a[p // 4, p % 4] += rnd.choice((-1, 1)) * rnd.randint(1, 4)
        ac.append(a)
    return chroma_rec(dc, ac, qp)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--samples', type=int, default=200)
    ap.add_argument('--seed', type=int, default=1)
    ap.add_argument('--hard', action='store_true', help='denser, larger residuals and a wider QP range')
    a = ap.parse_args()

    print('| Luma QP | 8x8 blocks exact | 4x4 first guess exact | worst pixel error | max abs level |')
    print('| --- | --- | --- | --- | --- |')
    for qp in (0, 1, 2, 3):
        rnd = random.Random(a.seed)
        minv = inverse_map(qp)
        ok8 = first = worst = maxlev = 0
        for _ in range(a.samples):
            r8 = random_8x8(rnd, a.hard)
            ok = True
            for by in (0, 4):
                for bx in (0, 4):
                    r = r8[by:by + 4, bx:bx + 4]
                    f, err, c = requant_luma4(r, qp, minv)
                    first += f
                    maxlev = max(maxlev, int(np.abs(c).max()))
                    if err:
                        ok = False
                        worst = max(worst, int(np.abs(rec4(c, qp) - r).max()))
            ok8 += ok
        print('| %d | %d/%d | %d/%d | %d | %d |' % (qp, ok8, a.samples, first, 4 * a.samples, worst, maxlev))

    print()
    print('| Chroma QP | MB chroma planes exact |')
    print('| --- | --- |')
    for qp in (0, 1):
        rnd = random.Random(a.seed)
        minv = inverse_map(qp)
        n = max(1, a.samples // 2)
        ok = sum(requant_chroma(random_chroma(rnd), qp, minv) == 0 for _ in range(n))
        print('| %d | %d/%d |' % (qp, ok, n))


if __name__ == '__main__':
    main()
