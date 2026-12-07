"""Roland V-Synth 2.0 data in Python: the update files, the factory disk, patches (.p00) and waves (.vpw).

Sources (none of them ship with Mod-VS; the tools read them from the user's V-Synth 2.00 update):
  V-Synth.rom            "SYRB1" flash image: a table of (address, size, checksum, file offset) blocks for the
                         4 MB NOR at 0xA0000000. The OS 2.00 is a zlib container at 0xA0030000 (the VariOS layout).
  V-SynthDiskImage.bin   "SYSA1": 0x1C-byte header, then one zlib stream = the 32,768,000-byte internal flash, with
                         two FAT12 volumes (512-byte sectors): at 0x6E00 Internal.prj (patches .p00, wave links
                         .w00), at 0xFA6E00 VPW\\*.vpw (the 224 preset waves) and the bank files.

Patch body (0x14FA bytes after the 0x20-byte SVD0/PATa/KATE header; bit fields MSB first, as VariOS-8):
  0x000 common (84) | 0x054 MFX (68) | 0x098 chorus (28) | 0x0B4 reverb (50) | 0x0E6 + 78z structure |
  0x5C6 + 112z envelopes | 0xCC6 + 20z LFOs | 0xE06 + 34z COSM1 | 0x1026 + 34z COSM2 | 0x1246 beam/pad/arp (6) |
  0x124C + 34z control | 0x146C + 4z (V2) OSC 1/2 detune and sub oscillator (descriptor offsets 78-81) |
  0x14AC zone knob sets and step tracks (not used); z = zone 0..15 (the factory patches use zone 0).
  This is the VariOS-8 layout (docs/re/re_varios8_params.md) with V2's additions appended.
The parameter descriptors (byte offset in the block, width, bit shift, bias, default, min, max) come from the OS
image's table at 0x8C3A0768 (12 bytes an entry, same format as VariOS-8's 0x8C2BB264), names from 0x8C36EE30
(name index = descriptor index - 77 in the patch range). Both are read from the ROM at run time, never copied.
"""
import struct, zlib

B = 0x8C000000
DESC = 0x8C3A0768
NAMES = 0x8C36EE30
NAME_SHIFT = 77

# (block, first descriptor, end descriptor, body base, stride)
BLOCKS = [
    ('common', 0x103, 0x176, 0x000, 0), ('mfx', 0x176, 0x1FC, 0x054, 0), ('chorus', 0x1FC, 0x230, 0x098, 0),
    ('reverb', 0x230, 0x293, 0x0B4, 0), ('struct', 0x293, 0x30D, 0x0E6, 78),
    ('struct', 0x30D, 0x313, 0x146C - 78, 4),           # V2's OSC detune / sub oscillator, after the VariOS-8 body
    ('env', 0x314, 0x3BE, 0x5C6, 112), ('lfo', 0x3BE, 0x3E7, 0xCC6, 20), ('cosm1', 0x3E7, 0x42B, 0xE06, 34),
    ('cosm2', 0x3E7, 0x42B, 0x1026, 34), ('beam', 0x42B, 0x439, 0x1246, 0), ('control', 0x44A, 0x48D, 0x124C, 34),
]
BODY = 0x14FA


def nor_image(rom):
    """V-Synth.rom -> the 4 MB NOR contents."""
    if rom[:8] != b'SYRB1   ':
        raise ValueError('not a V-Synth .rom (SYRB1)')
    nor = bytearray(b'\xff' * 0x400000)
    i = 0x10
    while True:
        a, n, ck, off = struct.unpack_from('>IIII', rom, i)
        i += 16
        if a < 0xA0000000 or a >= 0xA0400000:
            break
        if ck == 0xE0000100 and off == 0:
            continue
        nor[a - 0xA0000000:a - 0xA0000000 + n] = rom[off:off + n]
    return bytes(nor)


def os_image(rom):
    nor = nor_image(rom)
    o = 0x30000
    usize, csize = struct.unpack_from('>II', nor, o + 0x14)
    return zlib.decompress(nor[o + 0x1C:o + 0x1C + csize])


def disk_image(sysa):
    if sysa[4:9] != b'SYSA1':
        raise ValueError('not a V-Synth disk image (SYSA1)')
    return zlib.decompress(sysa[0x1C:])


class Desc:
    def __init__(self, img):
        self.img = img

    def entry(self, i):
        return struct.unpack_from('<HbBHHHH', self.img, DESC - B + 12 * i)

    def name(self, i):
        a = struct.unpack_from('<I', self.img, NAMES - B + 4 * (i - NAME_SHIFT))[0] - B
        return self.img[a:self.img.index(b'\0', a)].decode('latin1').strip()

    def fields(self):
        """[(block, zone stride, descriptor index, name, body bit of zone 0, width, bias, default, min, max)]"""
        out = []
        for blk, lo, hi, base, stride in BLOCKS:
            for i in range(lo, hi):
                off, w, sh, bias, de, mn, mx = self.entry(i)
                name = self.name(i)
                if w == 0 or (w < 0 and name == '!(dummy)'):
                    continue            # negative width: a multi-byte value; its nibble aliases are dummies
                out.append((blk, stride, i, name, (base + off) * 8 + sh, abs(w), bias, de, mn, mx))
        return out


def getbits(body, bit, w):
    v = 0
    for k in range(w):
        b = bit + k
        v = (v << 1) | ((body[b >> 3] >> (7 - (b & 7))) & 1)
    return v


def patch_body(p00):
    if p00[:6] != b'\x00\x1eSVD0' or p00[0x10:0x18] != b'PATaKATE':
        raise ValueError('not a V-Synth patch')
    off, size = struct.unpack_from('>II', p00, 0x18)
    return p00[off:off + size]


def decode(body, fields, zone=0):
    """{block: {name: value}} with value = raw - bias, out-of-range raws reported as None"""
    r = {}
    for blk, stride, i, name, bit, w, bias, de, mn, mx in fields:
        raw = getbits(body, bit + 8 * stride * zone, w)
        if mn != mx and not mn <= raw <= mx:
            v = None
        else:
            v = raw - bias
        r.setdefault(blk, {})[name if name != '!(dummy)' else '#%03x' % i] = v
    return r


def name_of(body):
    """the 12-character patch name: 7-bit characters from body bit 8"""
    return ''.join(chr(getbits(body, 8 + 7 * k, 7)) for k in range(12)).rstrip()


# ---------------- waves (.vpw) ----------------

def riff_chunks(d):
    i = 12 if d[:4] == b'RIFF' else 0
    r = {}
    while i + 8 <= len(d):
        t = d[i:i + 4]
        n = struct.unpack_from('<I', d, i + 4)[0]
        r[t] = d[i + 8:i + 8 + n]
        i += 8 + n
    return r


# ---------------- the disk image's FAT12 volumes ----------------

VOL_WAVES = 0xFA6E00          # VPW\*.vpw, "V-Synth Patch.bin", "V-Synth Wave.bin"
VOL_PROJECT = 0x6E00          # Internal.prj


def fat_files(disk, at):
    """{path: bytes} of the FAT12/16 volume at byte `at` of the disk; long names, '/' between folders"""
    bs = disk[at:at + 512]
    bps, spc, res, nfat, nroot = struct.unpack_from('<HBHBH', bs, 11)
    fatsz = struct.unpack_from('<H', bs, 22)[0]
    total = struct.unpack_from('<H', bs, 19)[0] or struct.unpack_from('<I', bs, 32)[0]
    fat = disk[at + res * bps:at + (res + fatsz) * bps]
    root_at = at + (res + nfat * fatsz) * bps
    data_at = root_at + ((nroot * 32 + bps - 1) // bps) * bps
    clusters = (total - (data_at - at) // bps) // spc
    fat12 = clusters < 4085

    def nxt(c):
        if fat12:
            v = struct.unpack_from('<H', fat, c * 3 // 2)[0]
            v = v >> 4 if c & 1 else v & 0xFFF
            return v if v < 0xFF8 else None
        v = struct.unpack_from('<H', fat, c * 2)[0]
        return v if v < 0xFFF8 else None

    def chain(c, size=None):
        out = bytearray()
        while c is not None and c >= 2:
            o = data_at + (c - 2) * spc * bps
            out += disk[o:o + spc * bps]
            c = nxt(c)
        return bytes(out[:size]) if size is not None else bytes(out)

    files = {}

    def walk(raw, prefix):
        lfn = {}
        for i in range(0, len(raw), 32):
            e = raw[i:i + 32]
            if e[0] == 0:
                break
            if e[0] == 0xE5:
                lfn = {}
                continue
            if e[11] == 0x0F:
                seq = e[0] & 0x1F
                part = (e[1:11] + e[14:26] + e[28:32]).decode('utf-16le', 'replace')
                lfn[seq] = part.split('\0')[0].replace('￿', '')
                continue
            short = e[0:8].decode('latin1').rstrip() + ('.' + e[8:11].decode('latin1').rstrip() if e[8:11].strip() else '')
            name = ''.join(lfn[k] for k in sorted(lfn)) if lfn else short
            lfn = {}
            if e[11] & 0x08 or name in ('.', '..'):
                continue
            c = struct.unpack_from('<H', e, 26)[0]
            size = struct.unpack_from('<I', e, 28)[0]
            if e[11] & 0x10:
                walk(chain(c), prefix + name + '/')
            else:
                files[prefix + name] = chain(c, size)

    walk(disk[root_at:root_at + nroot * 32], '')
    return files
