#!/usr/bin/env python3
"""VS.bin and PATCH.bin for Mod-VS, from the V-Synth 2.00 update (V-SynthDiskImage.bin).

    vsrom.py --disk ".../Update Files/V-SynthDiskImage.bin"
    vsrom.py --list ...           the waves and their header fields

VS.bin (little endian):
  0   "VSR1"
  4   u16 number of waves, u16 entry size (48), u32 sample rate (44100)
  12  u32 offset of the wave table (64), u32 offset of the PCM, u32 PCM length in 16-bit words
  28  ... zero to 64
  wave entry (48 bytes), one per preset wave 1..224 (index 0 = wave 1):
    0  name[16] (the file name after "__NNN_", zero padded)
    16 u32 first word in the PCM, u32 length in samples
    24 u32 loop start, u32 loop end (samples, from the start of the wave; end is the last sample played)
    32 u32 tempo * 10000 (vpsc +28; 120.0000 for one-shots)
    36 u16 period of the analysed pitch in 1/16 samples (vpdt +0x12, the first event's; 0 = none)
    38 u8 original key (vpsc +10), u8 loop mode (vplp +24: 0 one shot, 1 one way, 2 alternate)
    40 u32 loop start (vpsc +16 / 16), u32 loop end (vpsc +20 / 16): the wave's second loop record
  PCM: mono 16-bit, 44.1 kHz, every wave followed by 32 zero samples (the interpolators read past the end).

PATCH.bin is the disk's "V-Synth Patch.bin" as it is: a 48-byte header, then 512 patch bodies of 5370 bytes
(the .p00 body, vslib.py). The data is Roland's: keep the files private.
"""
import argparse, os, struct, subprocess, sys, tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vslib

PAD = 32


def waves(files):
    out = []
    for path in sorted(p for p in files if p.startswith('VPW/') and p.lower().endswith('.vpw')):
        base = os.path.basename(path)[:-4]
        num = int(base[2:5])
        name = base[6:]
        out.append((num, name, vslib.riff_chunks(files[path])))
    out.sort()
    if [w[0] for w in out] != list(range(1, len(out) + 1)):
        raise SystemExit('preset waves are not numbered 1..N')
    return out


def decode(rdac, data):
    with tempfile.TemporaryDirectory(dir=os.environ.get('TMPDIR')) as d:
        a, b = os.path.join(d, 'in.data'), os.path.join(d, 'out.raw')
        open(a, 'wb').write(data)
        subprocess.run([rdac, a, b], check=True)
        return open(b, 'rb').read()


def fields(c):
    sc, lp = c[b'vpsc'], c[b'vplp']
    key = sc[10]
    tempo = struct.unpack_from('<I', sc, 28)[0]
    ls2, le2 = (struct.unpack_from('<I', sc, 16)[0] >> 4), (struct.unpack_from('<I', sc, 20)[0] >> 4)
    l = struct.unpack_from('<5I', lp, 0)
    flags = lp[24] & 3                  # vplp +24: loop mode 0 one shot, 1 one way (forward), 2 alternate
    dt = c.get(b'vpdt', b'')
    period = struct.unpack_from('<H', dt, 0x12)[0] if len(dt) >= 0x14 else 0
    return key, tempo, l[1], l[2], ls2, le2, flags, period


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--disk', required=True)
    ap.add_argument('--rdac', help='the wave decoder (default: built from rdac.c)')
    ap.add_argument('-o', '--out', default=os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'RomCard', 'ROM', 'VS'))
    ap.add_argument('--list', action='store_true')
    a = ap.parse_args()
    if not a.rdac:
        here = os.path.dirname(os.path.abspath(__file__))
        a.rdac = os.path.join(here, 'build', 'rdac')
        os.makedirs(os.path.dirname(a.rdac), exist_ok=True)
        subprocess.run(['cc', '-O2', '-o', a.rdac, os.path.join(here, 'rdac.c')], check=True)
    disk = vslib.disk_image(open(a.disk, 'rb').read())
    files = vslib.fat_files(disk, vslib.VOL_WAVES)
    ws = waves(files)
    if a.list:
        for num, name, c in ws:
            key, tempo, ls, le, ls2, le2, flags, period = fields(c)
            print('%3d %-16s key %3d tempo %7.2f loop %d..%d (%d..%d) sw %d period %.2f len %d' % (
                num, name, key, tempo / 10000, ls, le, ls2, le2, flags, period / 16, len(c[b'data']) - 8))
        return
    os.makedirs(a.out, exist_ok=True)
    table, pcm = bytearray(), bytearray()
    for num, name, c in ws:
        raw = decode(a.rdac, c[b'data'])
        n = len(raw) // 2
        key, tempo, ls, le, ls2, le2, flags, period = fields(c)
        le = min(le, n - 1)
        ls = min(ls, le)
        first = len(pcm) // 2
        pcm += raw + bytes(2 * PAD)
        table += struct.pack('<16sIIIIIHBBII', name.encode('latin1')[:16], first, n, ls, le, tempo, period, key,
                             flags, min(ls2, n - 1), min(le2, n - 1))
    hdr = struct.pack('<4sHHIIII', b'VSR1', len(ws), 48, 44100, 64, 64 + len(table), len(pcm) // 2)
    hdr += bytes(64 - len(hdr))
    with open(os.path.join(a.out, 'VS.bin'), 'wb') as f:
        f.write(hdr + table + pcm)
    bank = files['V-Synth Patch.bin']
    if len(bank) != 48 + 512 * vslib.BODY:
        raise SystemExit('unexpected V-Synth Patch.bin size %d' % len(bank))
    open(os.path.join(a.out, 'PATCH.bin'), 'wb').write(bank)
    print('VS.bin: %d waves, %.1f MB PCM; PATCH.bin: 512 patches' % (len(ws), len(pcm) / 1e6))


if __name__ == '__main__':
    main()
