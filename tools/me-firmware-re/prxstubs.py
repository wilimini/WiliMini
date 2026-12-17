#!/usr/bin/env python3
"""List imports and exports of a decrypted kernel PRX (ELF as written by pspdecrypt).

Prints one line per import stub (`stub_address library NID`) and per export
(`export library NID -> address`). Addresses are segment-relative, which is
what medis.py expects when you pass base 0.
"""
import argparse
import struct


def segment(path):
    data = open(path, 'rb').read()
    if data[:4] != b'\x7fELF':
        raise SystemExit('not a decrypted ELF PRX: %s' % path)
    phoff = struct.unpack_from('<I', data, 0x1c)[0]
    _, offset, _, paddr, filesz = struct.unpack_from('<5I', data, phoff)
    seg = data[offset:offset + filesz]
    return seg, (paddr & 0x7fffffff) - offset  # module info, segment-relative


def cstr(seg, address):
    return seg[address:seg.index(b'\0', address)].decode() if address else '(system)'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('prx')
    parser.add_argument('--dump-segment', help='also write the loadable segment to this file')
    args = parser.parse_args()
    seg, info = segment(args.prx)
    if args.dump_segment:
        open(args.dump_segment, 'wb').write(seg)
    name = seg[info + 4:info + 32].split(b'\0')[0].decode()
    gp, ent_top, ent_end, stub_top, stub_end = struct.unpack_from('<5I', seg, info + 32)
    print('module %s gp=%#x' % (name, gp))
    a = ent_top
    while a < ent_end:
        lib, _, _, size, nvar, nfunc, table = struct.unpack_from('<IHHBBHI', seg, a)
        for k in range(nfunc):
            nid = struct.unpack_from('<I', seg, table + 4 * k)[0]
            addr = struct.unpack_from('<I', seg, table + 4 * (nfunc + nvar) + 4 * k)[0]
            print('export %s 0x%08x -> %05x' % (cstr(seg, lib), nid, addr))
        a += size * 4
    a = stub_top
    while a < stub_end:
        lib, _, _, size, _, nfunc, nids, funcs = struct.unpack_from('<IHHBBHII', seg, a)
        for k in range(nfunc):
            print('%05x %s 0x%08x' % (funcs + 8 * k, cstr(seg, lib), struct.unpack_from('<I', seg, nids + 4 * k)[0]))
        a += size * 4


if __name__ == '__main__':
    main()
