#!/usr/bin/env python3
"""Put a Koa record (patch or rhythm set) straight into an XV-5080 plugin state, for A/B renders.

    koastate.py TEMPLATE.state BANK.bin N OUT.state [--dry]

N counts from 0 over the bank file's 128 slots. A rhythm set also switches the plugin to its rhythm set (state id
0x00200000 = 1). Each state id 0x03E0xxxx (patch) or 0x03E4xxxx (rhythm) is a block (high byte) and an address;
its Koa byte is the block's Koa start plus the address. A field longer than one address (its descriptor says so)
spans them, 4 bits each, the high ones first."""
import os
import struct
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'rom', 'modxv3080'))
import xvkoa  # noqa: E402
import xvparams as P  # noqa: E402
import xvplugin  # noqa: E402

_rd, _ = xvplugin.pe_rdata(os.path.expanduser('~/.vstwin/Program Files/Roland/XV-5080/XV-5080.vst3'))
DESC = P.Descriptors(_rd, xvplugin.scan(_rd)[1])
# first descriptor of each block; the rhythm set's effects have the patch's address layout
FIRST_P = {0: 606, 1: 688, 2: 834, 3: 919, 8: 1003, 0x10: 1045, 0x11: 1045, 0x12: 1045, 0x13: 1045}
FIRST_R = {0: 1242, 1: 688, 2: 834, 3: 919, **{8 + k: 1577 for k in range(88)}}
LAST = {606: 687, 688: 833, 834: 918, 919: 1002, 1003: 1044, 1045: 1199, 1242: 1259, 1577: 1771}


def spans(first):
    """address -> number of addresses (4 bits each when more than one) of the block's fields"""
    out = {}
    for d in range(first, LAST[first] + 1):
        w = DESC.entry(d)[1]
        if w == -4:
            continue
        n = 0
        while DESC.entry(d - n - 1)[1] == -4:
            n += 1
        out[d - first - n] = n + 1
    return out


SPANS = {f: spans(f) for f in LAST}

PATCH = {0: 84, 1: 164, 2: 309, 3: 393, 8: 476, 0x10: 517, 0x11: 671, 0x12: 825, 0x13: 979}
RHYTHM = {0: 1133, 1: 1151, 2: 1296, 3: 1380, **{8 + k: 1463 + 195 * k for k in range(88)}}


def inject(tpl, rec, dry=False):
    d = bytearray(tpl)
    pairs = [(i, *struct.unpack_from('>II', d, 4 + 8 * i)) for i in range((len(d) - 4) // 8)]
    rhythm = xvkoa.is_rhythm(rec)
    group, base, first = (0x3E4, RHYTHM, FIRST_R) if rhythm else (0x3E0, PATCH, FIRST_P)
    n = 0
    for i, k, v in pairs:
        if k == 0x00200000:
            struct.pack_into('>I', d, 8 + 8 * i, 1 if rhythm else 0)
        if k >> 16 != group:
            continue
        blk, a = k >> 8 & 0xFF, k & 0xFF
        if blk not in base:
            continue
        span = rec[base[blk] + a:base[blk] + a + SPANS[first[blk]].get(a, 1)]
        val = span[0] if len(span) == 1 else int(''.join(f'{x & 15:x}' for x in span), 16)
        struct.pack_into('>I', d, 8 + 8 * i, val)
        n += 1
    if dry:
        for i, k, v in pairs:
            if k in (group << 16 | 0x0100, group << 16 | 0x0201, group << 16 | 0x0301):
                struct.pack_into('>I', d, 8 + 8 * i, 0)
    return bytes(d), n


if __name__ == '__main__':
    tpl, bank, n, out = sys.argv[1:5]
    model, recs = xvkoa.records(bank)
    rec = recs[int(n)]
    data, count = inject(open(tpl, 'rb').read(), rec, '--dry' in sys.argv)
    open(out, 'wb').write(data)
    print(f'{xvkoa.name(rec)}: {count} values{" (rhythm set)" if xvkoa.is_rhythm(rec) else ""}')
