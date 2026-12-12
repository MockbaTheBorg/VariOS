#!/usr/bin/env python3
"""Put one Mod-XV3080 patch into an XV-5080 plugin state, for A/B renders with vst3winhost.

    xvstate.py TEMPLATE.state CARD.bin PATCH OUT.state [--dry]

The plugin's state is u32 BE header, then (u32 BE parameter id, u32 BE value) pairs. Ids 0x03E0xxxx are the
temporary patch, keyed by its XV-5080 SysEx offset (common 0x0000, MFX 0x0100, chorus 0x0200, reverb 0x0300,
TMT 0x0800, tones 0x1000 + 0x100 t). A field's offset is its descriptor number minus the block's first one; a
16-bit field's value descriptor comes 3 after its offset (the nibble dummies first).
--dry: MFX type 0, chorus and reverb level 0 (our render has no effects)."""
import struct
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'rom', 'modxv3080'))
import xvparams as P  # noqa: E402
import xvplugin  # noqa: E402

PLUGIN = os.path.expanduser('~/.vstwin/Program Files/Roland/XV-5080/XV-5080.vst3')
_rd, _ = xvplugin.pe_rdata(PLUGIN)
DESC = P.Descriptors(_rd, xvplugin.scan(_rd)[1])


def lead(d):
    """nibble dummies (width -4) just before descriptor d: the field's first address is that many lower"""
    n = 0
    while DESC.entry(d - n - 1)[1] == -4:
        n += 1
    return n

def state_value(d, raw):
    """the plugin keeps a signed 8-bit field centred on 64, the record keeps it centred on its subtrahend"""
    st, w, bp, sub, df, mn, mx = DESC.entry(d)
    return raw - sub + 64 if sub and abs(w) <= 8 else raw


FIRST = {'xv_common': 606, 'xv_mfx': 688, 'xv_chorus': 834, 'xv_reverb': 919, 'xv_tmt': 1003, 'xv_tone': 1045}
BLOCK = {'xv_common': 0x0000, 'xv_mfx': 0x0100, 'xv_chorus': 0x0200, 'xv_reverb': 0x0300, 'xv_tmt': 0x0800}


def unpack(b):
    """struct xv_patch bytes -> {(block address, offset): value}"""
    out, at = {}, 12
    for sname, member, fields, base in P.GROUPS:
        layout, size = P.LAYOUTS[sname]
        for k in range(len(base) if isinstance(base, tuple) else 1):
            blk = 0x1000 + 0x100 * k if sname == 'xv_tone' else BLOCK[sname]
            pos = at
            for n, ds, wide, arr in layout:
                for d in ds:
                    v = struct.unpack_from('<H' if wide else '<B', b, pos)[0]
                    pos += 2 if wide else 1
                    out[blk + d - FIRST[sname] - lead(d)] = state_value(d, v)
            at += size
    return out


SETS = []


def field_at(t, name):
    """(offset in struct xv_patch, wide) of tone t's field (t < 0: common)"""
    groups = {g[0]: g for g in P.GROUPS}
    at = 12
    for sname, member, fields, base in P.GROUPS:
        layout, size = P.LAYOUTS[sname]
        if (sname == 'xv_tone') == (t >= 0) and (t >= 0 or sname == 'xv_common'):
            pos = at + (size * t if t >= 0 else 0)
            for n, ds, wide, arr in layout:
                if n == name:
                    return pos, wide
                pos += len(ds) * (2 if wide else 1)
        at += size * (len(base) if isinstance(base, tuple) else 1)
    raise KeyError(name)


def put_field(rec, t, name, value):
    """name.i = element i of an array field"""
    name, _, i = name.partition('.')
    pos, wide = field_at(t, name)
    struct.pack_into('<H' if wide else '<B', rec, pos + int(i or 0) * (2 if wide else 1), value)


TMT_SWITCH = 12 + 64 + 82 + 44 + 44 + 5          # struct xv_patch: tmt.tone_switch


def card_patch(path, n, solo=None, root=None):
    """the patch's values; solo: only that tone on. root: a folder whose ROM/XV/ copy of the card gets the patch
    as changed, at the same place"""
    d = open(path, 'rb').read()
    h = struct.unpack_from('<4s8H16s4I', d)
    assert h[0] == b'XVC1' and h[5] == P.PATCH_SIZE
    at = h[12] + n * P.PATCH_SIZE
    rec = bytearray(d[at:at + P.PATCH_SIZE])
    if solo is not None:
        for t in range(4):
            if t != solo:
                rec[TMT_SWITCH + t] = 0
    for t, name, value in SETS:
        put_field(rec, t, name, value)
    if root:
        import os
        dst = os.path.join(root, 'ROM', 'XV', os.path.basename(path))
        if os.path.islink(dst):
            os.unlink(dst)
            open(dst, 'wb').write(d)
        with open(dst, 'r+b') as f:
            f.seek(at)
            f.write(rec)
    return rec[:12].decode('latin1'), unpack(bytes(rec))


def main():
    tpl, card, n, out = sys.argv[1:5]
    for i, a in enumerate(sys.argv):
        if a == '--set':
            t, name, value = sys.argv[i + 1].split(':')
            SETS.append((int(t), name, int(value)))
    solo = int(sys.argv[sys.argv.index('--solo') + 1]) if '--solo' in sys.argv else None
    root = sys.argv[sys.argv.index('--root') + 1] if '--root' in sys.argv else None
    name, vals = card_patch(card, int(n), solo, root)
    if '--dry' in sys.argv:
        vals[0x0100] = 0                    # MFX type thru
        vals[0x0201] = 0                    # chorus level
        vals[0x0301] = 0                    # reverb level
    d = bytearray(open(tpl, 'rb').read())
    seen = set()
    for i in range((len(d) - 4) // 8):
        k, v = struct.unpack_from('>II', d, 4 + 8 * i)
        if k >> 16 == 0x3E0 and (k & 0xFFFF) in vals:
            struct.pack_into('>I', d, 8 + 8 * i, vals[k & 0xFFFF])
            seen.add(k & 0xFFFF)
    open(out, 'wb').write(d)
    missing = sorted(a for a in vals if a not in seen)
    print(f'{name}: {len(seen)} values set; not in the state: {" ".join(hex(a) for a in missing)}')


if __name__ == '__main__':
    main()
