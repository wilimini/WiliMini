#!/usr/bin/env python3
"""Measure what a High -> Main (CAVLC) transcoder would face on a real stream.

Input: a per-MB dump written by FFmpeg built with ffmpeg-mbdump.patch:

    WILI_MBDUMP=clip.mbd ffmpeg -threads 1 -i clip.mp4 -f null -

Reports, per clip:
  * MB type mix per slice type (skip, inter, inter with 8x8 transform, I4x4,
    I8x8, I16x16, PCM);
  * Intra 8x8 in P/B pictures and the intra "cascade": intra MBs that predict,
    directly or through other intra MBs, from an Intra 8x8 MB and so would
    need software repair after the hardware pass;
  * for every inter MB with the 8x8 transform, whether its exact luma and
    chroma residual can be re-expressed as 4x4 blocks at QP 0, 1 or 2, with
    every level within the Main-profile CAVLC range (|level| <= 2063).

Usage: mbstats.py CLIP.mbd [...] [--limit-mbs N]
"""
import argparse
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import requant_check as rq  # noqa: E402

HDR = np.dtype([('pic', '<i4'), ('slice_type', '<i2'), ('slice_num', '<i2'), ('mb_x', '<i2'),
                ('mb_y', '<i2'), ('mb_type', '<u4'), ('qp', '<i2'), ('cqp0', '<i2'), ('cqp1', '<i2'),
                ('cbp', '<i2'), ('ref', '<i2'), ('flags', '<i2')])
RES_WORDS = 16 * 16 + 2 * 64
INTRA4x4, INTRA16x16, PCM, SKIP, DCT8 = 0x1, 0x2, 0x4, 0x800, 0x01000000
SLICE_NAME = {1: 'I', 2: 'P', 3: 'B'}
LEVEL_MAX = 2063  # always codable in Main-profile CAVLC (level_prefix <= 15, suffixLength 0)


def load(path):
    raw = open(path, 'rb').read()
    hdrs, res, pos = [], {}, 0
    while pos < len(raw):
        h = np.frombuffer(raw, HDR, 1, pos)[0]
        pos += HDR.itemsize
        idx = len(hdrs)
        hdrs.append(h)
        t = int(h['mb_type'])
        if not (t & (INTRA4x4 | INTRA16x16 | PCM)) and (t & DCT8):
            res[idx] = np.frombuffer(raw, '<i2', RES_WORDS, pos).astype(np.int64)
            pos += 2 * RES_WORDS
    return np.array(hdrs, dtype=HDR), res


def kind(t):
    if t & PCM:
        return 'PCM'
    if t & INTRA16x16:
        return 'I16x16'
    if t & INTRA4x4:
        return 'I8x8' if t & DCT8 else 'I4x4'
    if t & SKIP:
        return 'skip'
    return 'inter8x8T' if t & DCT8 else 'inter'


KINDS = ['skip', 'inter', 'inter8x8T', 'I4x4', 'I8x8', 'I16x16', 'PCM']


def cascade(h):
    """Per picture: MBs that need software repair, given Intra 8x8 placeholders."""
    out = {}
    for pic in np.unique(h['pic']):
        sel = h[h['pic'] == pic]
        w = int(sel['mb_x'].max()) + 1
        grid = {(int(r['mb_x']), int(r['mb_y'])): r for r in sel}
        wrong = set()
        for r in sel:  # decoding order = raster order here
            x, y, t = int(r['mb_x']), int(r['mb_y']), int(r['mb_type'])
            if kind(t) == 'I8x8':
                wrong.add((x, y))
                continue
            if not (t & (INTRA4x4 | INTRA16x16)):
                continue
            for nx, ny in ((x - 1, y), (x, y - 1), (x + 1, y - 1), (x - 1, y - 1)):
                n = grid.get((nx, ny))
                if n is not None and 0 <= nx < w and n['slice_num'] == r['slice_num'] and (nx, ny) in wrong:
                    wrong.add((x, y))
                    break
        out[int(pic)] = (int(sel[0]['slice_type']), len(sel), len(wrong),
                         sum(kind(int(r['mb_type'])) == 'I8x8' for r in sel))
    return out


def batch_rec4(c, qp):
    """Vectorised rq.rec4 over shape (N, 4, 4)."""
    s = c * rq.LS4[qp % 6]
    d = (s << (qp // 6 - 4)) if qp >= 24 else (s + (1 << (3 - qp // 6))) >> (4 - qp // 6)

    def tr(v, axis):
        v0, v1, v2, v3 = (np.take(v, k, axis=axis) for k in range(4))
        e0 = v0 + v2; e1 = v0 - v2; e2 = (v1 >> 1) - v3; e3 = v1 + (v3 >> 1)
        return np.stack([e0 + e3, e1 + e2, e1 - e2, e0 - e3], axis=axis)

    return (tr(tr(d, 2), 1) + 32) >> 6


def requant_mb_luma(blocks, qp, minv):
    """blocks: (16, 4, 4) exact residual. Returns (exact, max_level)."""
    c = np.rint(np.einsum('ij,nj->ni', minv, blocks.reshape(16, 16).astype(float))).astype(np.int64).reshape(16, 4, 4)
    bad = np.nonzero((batch_rec4(c, qp) != blocks).any(axis=(1, 2)))[0]
    for b in bad:
        err, cb = rq.greedy(c[b], lambda x, r=blocks[b]: int(np.abs(rq.rec4(x, qp) - r).sum()), rq.ALL16)
        if err:
            return False, int(np.abs(c).max())
        c[b] = cb
    return True, int(np.abs(c).max())


def luma_blocks(res):
    y = res[:256].reshape(16, 16)
    return np.array([y[by:by + 4, bx:bx + 4] for by in range(0, 16, 4) for bx in range(0, 16, 4)])


def chroma_planes(res):
    out = []
    for c in range(2):
        p = res[256 + 64 * c:256 + 64 * (c + 1)].reshape(8, 8)
        out.append([p[by:by + 4, bx:bx + 4] for by in (0, 4) for bx in (0, 4)])
    return out


def chroma_offset(h):
    m = h[(h['qp'] < 29) & (h['qp'] > 2)]
    return int(np.median(m['cqp0'] - m['qp'])) if len(m) else 0


def analyse(path, limit):
    h, res = load(path)
    name = os.path.basename(path)
    print('## ' + name)
    print()
    n_pics = len(np.unique(h['pic']))
    print('%d pictures, %d MBs, chroma_qp_index_offset %d' % (n_pics, len(h), chroma_offset(h)))
    print()
    print('| Slice | MBs | ' + ' | '.join(KINDS) + ' |')
    print('| --- | --- |' + ' --- |' * len(KINDS))
    for st in (1, 2, 3):
        sel = h[h['slice_type'] == st]
        if not len(sel):
            continue
        ks = [kind(int(t)) for t in sel['mb_type']]
        print('| %s | %d | ' % (SLICE_NAME[st], len(sel)) +
              ' | '.join('%.1f%%' % (100.0 * ks.count(k) / len(sel)) for k in KINDS) + ' |')
    print()

    cas = cascade(h)
    pb = [v for v in cas.values() if v[0] != 1]
    ip = [v for v in cas.values() if v[0] == 1]
    pb_mbs = sum(v[1] for v in pb)
    pb_with = sum(1 for v in pb if v[3])
    pb_wrong = sum(v[2] for v in pb)
    pb_i8 = sum(v[3] for v in pb)
    i_with = sum(1 for v in ip if v[3])
    print('- I pictures: %d, of which %d contain Intra 8x8 (whole picture in software).' % (len(ip), i_with))
    print('- P/B pictures: %d, of which %d contain Intra 8x8.' % (len(pb), pb_with))
    print('- P/B MBs needing software repair: %d of %d (%.2f%%); %d are Intra 8x8, %d more by cascade.'
          % (pb_wrong, pb_mbs, 100.0 * pb_wrong / max(1, pb_mbs), pb_i8, pb_wrong - pb_i8))
    worst = max((v[2] / v[1] for v in pb), default=0.0)
    print('- Worst P/B picture: %.1f%% of its MBs need repair.' % (100 * worst))
    total = len(h)
    sw = sum(v[1] for v in ip if v[3]) + pb_wrong
    print('- All MBs reconstructed in software (I pictures with Intra 8x8 + P/B repair): %.2f%%.'
          % (100.0 * sw / total))
    print()

    off = chroma_offset(h)
    keys = sorted(res)
    if limit:
        keys = keys[::max(1, len(keys) // limit)][:limit]
    minv = {q: rq.inverse_map(q) for q in (0, 1, 2)}
    cminv = {q: rq.inverse_map(q) for q in (0, 1, 2)}
    found = {0: 0, 1: 0, 2: 0}
    failed = 0
    maxlev_all = 0
    for k in keys:
        r = res[k]
        lb = luma_blocks(r)
        cp = chroma_planes(r)
        chroma_nz = [any(b.any() for b in plane) for plane in cp]
        ok_q = None
        for q in (0, 1, 2):
            ok, ml = requant_mb_luma(lb, q, minv[q])
            if not ok or ml > LEVEL_MAX:
                continue
            qc = max(0, q + off)  # below QP 30 the chroma QP table is the identity
            if qc > 2:
                continue
            if all(not nz or rq.requant_chroma([b.copy() for b in plane], qc, cminv[qc]) == 0
                   or rq.requant_chroma_strong([b.copy() for b in plane], qc, cminv[qc]) == 0
                   for plane, nz in zip(cp, chroma_nz)):
                ok_q = q
                maxlev_all = max(maxlev_all, ml)
                break
        if ok_q is None:
            failed += 1
        else:
            found[ok_q] += 1
    n = len(keys)
    print('Inter MBs with the 8x8 transform: %d%s.' % (len(res), ' (sampled %d)' % n if n != len(res) else ''))
    print()
    print('| Result | MBs | Share |')
    print('| --- | --- | --- |')
    for q in (0, 1, 2):
        print('| exact at QP %d (first QP that works) | %d | %.2f%% |' % (q, found[q], 100.0 * found[q] / max(1, n)))
    print('| not exact or level > %d at QP 0-2 | %d | %.2f%% |' % (LEVEL_MAX, failed, 100.0 * failed / max(1, n)))
    print()
    print('Largest level among exact MBs: %d.' % maxlev_all)
    print()


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('dumps', nargs='+')
    ap.add_argument('--limit-mbs', type=int, default=0, help='sample at most N 8x8-transform MBs per clip')
    a = ap.parse_args()
    for p in a.dumps:
        analyse(p, a.limit_mbs)


if __name__ == '__main__':
    main()
