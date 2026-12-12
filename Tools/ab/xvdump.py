#!/usr/bin/env python3
"""xvdump.py CARD N [FILTER]: the fields of patch N of an XVC1 card, as stored (struct xv_patch)"""
import struct
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'rom', 'modxv3080'))
import xvparams as P


def fields(rec):
    at = 12
    for sname, member, flds, base in P.GROUPS:
        layout, size = P.LAYOUTS[sname]
        for b in range(len(base) if isinstance(base, tuple) else 1):
            pos = at + size * b
            for n, ds, wide, arr in layout:
                vals = [struct.unpack_from('<H' if wide else '<B', rec, pos + i * (2 if wide else 1))[0]
                        for i in range(len(ds))]
                pos += len(ds) * (2 if wide else 1)
                yield (member + (str(b) if isinstance(base, tuple) else ''), n, vals if arr else vals[0])
        at += size * (len(base) if isinstance(base, tuple) else 1)


if __name__ == '__main__':
    d = open(sys.argv[1], 'rb').read()
    h = struct.unpack_from('<4s8H16s4I', d)
    n = int(sys.argv[2])
    rec = d[h[12] + n * P.PATCH_SIZE:h[12] + (n + 1) * P.PATCH_SIZE]
    print(rec[:12].decode('latin1'))
    flt = sys.argv[3] if len(sys.argv) > 3 else ''
    cur = None
    for g, n, v in fields(rec):
        if flt and not (g.startswith(flt) or flt == n):
            continue
        if g != cur:
            print(f'[{g}]')
            cur = g
        print(f'  {n} = {v}')
