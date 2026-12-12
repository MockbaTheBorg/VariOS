#!/usr/bin/env python3
"""Find the XV-3080 patch banks in Roland Cloud plugin binaries, and the patch tables of SRX card images.

    xvplugin.py PLUGIN.vst3          lists the patch banks and the descriptor table found in it

Every Roland Cloud SRX plugin, the JV-1080 and the XV-5080 plugin carry the same patch banks in their .rdata, at
other places: the SRX card banks (one per card) and, in the JV-1080 / XV-5080 plugins only, ten banks of internal
patches. A bank is a run of 664-byte records, each starting with the patch name as 12 x 7 bits (MSB first). The
fields of a record are described by a table of 12-byte descriptors (xvparams.py), found here as the first long run
of plausible descriptors. Found by scanning, so no addresses are tied to one plugin version.

The SRX BRASS and SRX PIANO 2 cards have no plugin bank: their ROM images hold "type 4" patch tables (a directory
of 20-byte entries at 0x80, the count at 0x42), of which only the names and the wave numbers are decoded so far.
"""
import struct
import sys

RECORD = 664

# first patch name of a bank -> (card key, SRX wave group id); None = an internal bank
BANK_NAMES = {
    'Kick 1  Menu': ('studio', 1), 'PremierGrand': ('piano1', 2), 'Y2K Plus One': ('ep', 3),
    'Epic Strings': ('strings', 4), 'SecretDancer': ('dance1', 5), 'WarmVlns SRX': ('orchestra', 6),
    'Stereo Piano': ('keyboards', 7), 'Autopilot': ('dance2', 8), 'World Sounds': ('world', 9),
}
INTERNAL_FIRST = ('UltimatGrand', 'So true...', 'GK Dubguitar', 'FS Flute', 'HPF Sweep', 'Digital Aahs',
                  'ConcertGrand', 'Da Chronic', 'Minor Thirds', 'Grand X')


def pe_rdata(path):
    """(.rdata bytes, its virtual address) of a PE file"""
    with open(path, 'rb') as f:
        data = f.read()
    pe = struct.unpack_from('<I', data, 0x3C)[0]
    if data[pe:pe + 4] != b'PE\0\0':
        raise ValueError(f'{path}: not a PE file')
    nsec = struct.unpack_from('<H', data, pe + 6)[0]
    opt_size = struct.unpack_from('<H', data, pe + 20)[0]
    image_base = struct.unpack_from('<Q', data, pe + 24 + 24)[0]
    for i in range(nsec):
        e = pe + 24 + opt_size + 40 * i
        if data[e:e + 8].rstrip(b'\0') == b'.rdata':
            vsize, va, rsize, raw = struct.unpack_from('<IIII', data, e + 8)
            return data[raw:raw + rsize], image_base + va
    raise ValueError(f'{path}: no .rdata section')


def read_bits(buf, bit, n):
    v = 0
    for i in range(n):
        v = v << 1 | (buf[(bit + i) >> 3] >> (7 - ((bit + i) & 7)) & 1)
    return v


def read_name(buf, bit):
    return ''.join(chr(c) if 32 <= c < 127 else ' ' for c in (read_bits(buf, bit + 7 * i, 7) for i in range(12)))


def scan(rdata):
    """-> ([(offset, count, first name)] of record runs, offset of the record descriptor table)"""
    n = len(rdata)

    def clean(off):
        b = rdata[off:off + 11]
        return all(32 <= read_bits(b, 7 * k, 7) < 127 for k in range(12)) and b[0] >> 1 != 32

    runs = []
    i = 0
    while i < n - RECORD:
        if clean(i):
            j, cnt = i, 0
            while j < n - RECORD and clean(j):
                cnt += 1
                j += RECORD
            if cnt >= 40:
                runs.append((i, cnt, read_name(rdata[i:i + 11], 0).rstrip()))
            i = j
        else:
            i += 1
    desc = None
    i = 0
    while i < n - 12 and desc is None:
        j = i
        while j < n - 12:
            st, w, bp = struct.unpack_from('<HbB', rdata, j)
            if st > 2048 or not 0 <= bp <= 7 or not (w == -128 or 1 <= abs(w) <= 16 or st == w == bp == 0):
                break
            j += 12
        if (j - i) // 12 >= 900:
            desc = i
        i = j + 1 if j > i else i + 1
    if desc is not None:
        # the run starts one entry early (its first entry also passes); the real table has the name fields
        # (12 x 7 bits from byte 0) at descriptors 606..617
        for d in (desc, desc + 12, desc + 24):
            if all(struct.unpack_from('<HbB', rdata, d + 12 * (606 + k)) == ((7 * k) >> 3, 7, (7 * k) & 7)
                   for k in range(12)):
                desc = d
                break
        else:
            desc = None
    return runs, desc


TYPE4_WAVES = {574: (2148, 2164, 2828, 2844), 646: (2276, 2292, 3068, 3084)}


def type4_patches(plain):
    """[(name, [4 wave refs])] from a card image's type-4 patch tables; [] if it has none"""
    out = []
    ntab = struct.unpack_from('>H', plain, 0x42)[0]
    for i in range(ntab):
        t, _, addr, ln = struct.unpack_from('>HHII', plain, 0x80 + 20 * i)
        if t != 4 or not ln:
            continue
        rec = 646 if ln % 574 else 574
        if rec not in TYPE4_WAVES:
            continue
        cnt = struct.unpack_from('>H', plain, addr)[0]
        for j in range(cnt):
            b = plain[addr + rec * j:addr + rec * (j + 1)]
            out.append((read_name(b, 112).rstrip(), [read_bits(b, o, 8) for o in TYPE4_WAVES[rec]]))
    return out


if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    rdata, va = pe_rdata(sys.argv[1])
    runs, desc = scan(rdata)
    for off, cnt, name in runs:
        what = BANK_NAMES.get(name) or (('internal', 0) if name in INTERNAL_FIRST else '?')
        print(f'records {off:#x} x{cnt:<4} {name!r:16} {what}')
    print(f'descriptors {desc:#x}' if desc is not None else 'no descriptor table')
