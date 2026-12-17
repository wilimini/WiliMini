#!/usr/bin/env python3
"""Find calls to a given imported NID in decrypted kernel PRXs and print the a0 setup."""
import struct, sys, glob, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from medis import dis
NID = int(sys.argv[2], 16)
for path in sorted(glob.glob(os.path.join(sys.argv[1], '*.prx'))):
    d = open(path, 'rb').read()
    if d[:4] != b'\x7fELF': continue
    phoff = struct.unpack_from('<I', d, 0x1c)[0]; p = struct.unpack_from('<8I', d, phoff)
    seg = d[p[1]:p[1] + p[4]]; mi = (p[3] & 0x7fffffff) - p[1]
    try:
        st, se = struct.unpack_from('<2I', seg, mi + 32 + 12)
    except struct.error: continue
    a = st; stub = None
    while st <= a < se and a + 20 <= len(seg):
        nm, ver, fl, esz, vc, fc, nids, funcs = struct.unpack_from('<IHHBBHII', seg, a)
        if esz == 0: break
        for k in range(fc):
            if nids + 4 * k + 4 <= len(seg) and struct.unpack_from('<I', seg, nids + 4 * k)[0] == NID:
                stub = funcs + 8 * k
        a += esz * 4
    if stub is None: continue
    w = struct.unpack('<%dI' % (len(seg) // 4), seg[:len(seg) // 4 * 4])
    jal = 0x0c000000 | (stub >> 2)
    for i, x in enumerate(w):
        if x == jal:
            ctx = '; '.join(dis(w, 0, k) for k in range(max(0, i - 3), i + 2))
            print('%-22s call@%05x: %s' % (os.path.basename(path), 4 * i, ctx))
