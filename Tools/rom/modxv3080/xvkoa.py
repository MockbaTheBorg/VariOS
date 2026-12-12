#!/usr/bin/env python3
"""Roland Cloud Koa bank files: the Patch/PR-*.bin banks next to each XV-5080, JV-1080 and SRX plugin.

    xvkoa.py BANK.bin [PLUGIN.vst3]      list the patches of a bank

A file is 'KoaBankFile00003', 'PG-' and the model ('XV5080', 'JV1080', 'NEX02' ...), then 128 records of 23255
bytes. A record holds the patch as the XV-5080 SysEx parameter blocks, one byte per address, laid end to end:

    0     name (12 bytes), then 0 = patch, 1 = rhythm set
    84    patch common (80 addresses, the name again first)
    164   MFX (145)
    309   chorus (84)
    393   reverb (83)
    476   tone mix table (41)
    517   tones 1-4 (154 each)

A rhythm set record has its own blocks, as the XV-5080 rhythm set's:
    1133  rhythm common (18: the name, level at 12)
    1151  MFX, 1296 chorus, 1380 reverb (as a patch's)
    1463  keys 1-88, MIDI notes 21-108 (195 each)

The values are SysEx values: a field the descriptor table centres on its subtrahend is centred on 64; a 16-bit
field takes 4 addresses (4 bits each, the high ones first), a field up to 255 takes 2. The descriptor table that
says where each field sits is the one xvparams.py reads from a plugin's .rdata."""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xvparams as P  # noqa: E402

REC = 23255
MAGIC = b'KoaBankFile00003'
FIRST = {'xv_common': 606, 'xv_mfx': 688, 'xv_chorus': 834, 'xv_reverb': 919, 'xv_tmt': 1003, 'xv_tone': 1045}
BASE = {'xv_common': 84, 'xv_mfx': 164, 'xv_chorus': 309, 'xv_reverb': 393, 'xv_tmt': 476, 'xv_tone': 517}
TONE = 154
# the rhythm key fields with one value per wave layer
RKEY_LAYERED = {'wave_group_id', 'wave_l', 'wave_r', 'wave_switch', 'wave_group_type', 'wave_gain', 'fxm_switch',
                'fxm_color', 'fxm_depth', 'tempo_sync', 'wave_coarse', 'wave_fine', 'wave_pan', 'wave_random_pan',
                'wave_alt_pan', 'wave_level', 'vel_lo', 'vel_hi', 'vel_fade_lo', 'vel_fade_hi'}
RHYTHM_COMMON, RHYTHM_MFX, RHYTHM_CHORUS, RHYTHM_REVERB, RHYTHM_KEYS, RKEY = 1133, 1151, 1296, 1380, 1463, 195


def records(path):
    """(model, [128 records]) of a Koa bank file"""
    with open(path, 'rb') as f:
        b = f.read()
    at = len(b) - 128 * REC
    if b[:16] != MAGIC or at < 16 or b[16:19] != b'PG-':
        raise ValueError(f'{path}: not a Koa bank file')
    return b[19:at].decode('latin1'), [b[at + i * REC:at + (i + 1) * REC] for i in range(128)]


def name(rec):
    return rec[:12].decode('latin1')


def is_rhythm(rec):
    return rec[12] == 1


def is_empty(rec):
    return name(rec).startswith('---')


class Decoder:
    def __init__(self, desc):
        self.desc = desc
        self.lead = {}

    def _lead(self, d):
        """nibble dummies (width -4) just before descriptor d: the field's first address is that many lower"""
        if d not in self.lead:
            n = 0
            while self.desc.entry(d - n - 1)[1] == -4:
                n += 1
            self.lead[d] = n
        return self.lead[d]

    def field(self, rec, base, first, d):
        """raw (record-encoded) value of descriptor d in the block at base"""
        n = self._lead(d)
        at = base + d - first - n
        v = 0
        for b in rec[at:at + n + 1]:
            v = (v << 4 if n else 0) | b
        st, w, bp, sub, df, mn, mx = self.desc.entry(d)
        if sub and abs(w) <= 8:
            v += sub - 64
        return v

    def group(self, rec, sname, at, first):
        """the C struct bytes of one block: from the record at `at` (descriptor `first` = address 0); without a
        record, every field at its descriptor default"""
        layout, size = P.LAYOUTS[sname]
        out = bytearray()
        for n, ds, wide, arr in layout:
            for d in ds:
                v = self.field(rec, at, first, d) if rec else self.desc.entry(d)[4]
                out += struct.pack('<H' if wide else '<B', v & (0xFFFF if wide else 0xFF))
        return bytes(out) + bytes(size - len(out))          # the struct's padding

    def patch(self, rec):
        """struct xv_patch bytes (xvpatch.h) of a patch record"""
        out = bytearray(rec[:12])
        for sname, member, fields, base in P.GROUPS:
            for k in range(len(base) if isinstance(base, tuple) else 1):
                out += self.group(rec, sname, BASE[sname] + TONE * k, FIRST[sname])
        assert len(out) == P.PATCH_SIZE, len(out)
        return bytes(out)

    def rhythm(self, rec):
        """(struct xv_patch, struct xv_rkey x 88) bytes of a rhythm set record. The patch carries the set's name,
        level and effects; its other common parameters are the defaults and its tones are off."""
        fx = {'xv_mfx': RHYTHM_MFX, 'xv_chorus': RHYTHM_CHORUS, 'xv_reverb': RHYTHM_REVERB}
        out = bytearray(rec[:12])
        for sname, member, fields, base in P.GROUPS:
            for k in range(len(base) if isinstance(base, tuple) else 1):
                g = self.group(rec if sname in fx else None, sname, fx.get(sname, 0), FIRST[sname])
                if sname == 'xv_common':
                    g = bytearray(g)
                    g[self.offset('xv_common', 'level')] = rec[RHYTHM_COMMON + 12]
                elif sname == 'xv_tmt':
                    g = bytearray(g)
                    for t in range(4):
                        g[self.offset('xv_tmt', 'tone_switch') + t] = 0
                out += g
        keys = b''.join(self.rkey(rec[RHYTHM_KEYS + RKEY * k:RHYTHM_KEYS + RKEY * (k + 1)])
                        for k in range(P.RKEY_KEYS))
        return bytes(out), keys

    def values(self, rec, sname, at, first):
        """{field: value or [values]} of one block, as group() packs it"""
        return {n: [self.field(rec, at, first, d) if rec else self.desc.entry(d)[4] for d in ds] if arr else
                (self.field(rec, at, first, ds[0]) if rec else self.desc.entry(ds[0])[4])
                for n, ds, wide, arr in P.LAYOUTS[sname][0]}

    def rkey(self, rec):
        """struct xv_rkey bytes of one key record (195 bytes)"""
        k = self.values(rec, 'rkey_raw', 0, P.RKEY_FIRST)
        head = bytearray()
        for f in P.RKEY_HEAD:
            head += bytes(k[f[0]]) if isinstance(f, tuple) else bytes([k[f]])
        tones = b''.join(self.pack('xv_tone', self.layer(k, n)) for n in range(4))
        return bytes(head) + tones

    def layer(self, k, n):
        """layer n of a rhythm key as a tone: fixed pitch, no LFO, the key's envelopes and filter"""
        t = self.values(None, 'xv_tone', 0, FIRST['xv_tone'])
        lay = {name: k[name][n] for name in RKEY_LAYERED}
        for name, v in k.items():
            if name in t and name not in RKEY_LAYERED and name not in ('coarse', 'fine', 'pan', 'level'):
                t[name] = v
        for name in ('wave_group_id', 'wave_group_type', 'wave_l', 'wave_r', 'wave_gain', 'fxm_switch', 'fxm_color',
                     'fxm_depth', 'tempo_sync'):
            t[name] = k[name][n]
        clamp = lambda v: max(0, min(127, v))
        t['coarse'] = clamp(64 + k['coarse'] - 60 + lay['wave_coarse'] - 64)
        t['fine'] = clamp(k['fine'] + lay['wave_fine'] - 64)
        t['pan'] = clamp(k['pan'] + lay['wave_pan'] - 64)
        t['level'] = lay['wave_level']
        t['random_pan'] = k['random_pan'] if lay['wave_random_pan'] else 0
        t['alt_pan'] = (64, k['alt_pan'], 128 - k['alt_pan'])[min(lay['wave_alt_pan'], 2)]
        t['rx_bender'] = 1 if k['bend_range'] else 0
        t['pitch_keyfollow'] = 32                           # 0 %: the key's pitch, whatever note plays it
        t['cutoff_keyfollow'] = 32
        t['delay_mode'] = t['delay_time'] = 0
        for name in ('lfo1_pitch', 'lfo1_tvf', 'lfo1_tva', 'lfo1_pan', 'lfo2_pitch', 'lfo2_tvf', 'lfo2_tva',
                     'lfo2_pan'):
            t[name] = 64
        return t

    @staticmethod
    def pack(sname, vals):
        out = bytearray()
        for n, ds, wide, arr in P.LAYOUTS[sname][0]:
            for v in (vals[n] if arr else [vals[n]]):
                out += struct.pack('<H' if wide else '<B', v & (0xFFFF if wide else 0xFF))
        return bytes(out) + bytes(P.LAYOUTS[sname][1] - len(out))

    @staticmethod
    def offset(sname, name):
        pos = 0
        for n, ds, wide, arr in P.LAYOUTS[sname][0]:
            if n == name:
                return pos
            pos += len(ds) * (2 if wide else 1)
        raise KeyError(name)


if __name__ == '__main__':
    model, recs = records(sys.argv[1])
    print(model)
    for i, r in enumerate(recs):
        if not is_empty(r):
            print(f'{i + 1:3d} {name(r)}{"  (rhythm)" if is_rhythm(r) else ""}')
