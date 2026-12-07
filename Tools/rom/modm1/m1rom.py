#!/usr/bin/env python3
"""Build M1.bin and PLUS1.bin, the Korg M1 wave data that Mod-M1 loads from B:\\ROM\\M1\\, from the M1's own ROM dumps.

    m1rom.py -o M1.bin --os IC32.bin IC23.bin --pcm DIR_OR_ZIP [--kits M1preld.syx]
    m1rom.py --originals "FOLDER" -o M1.bin --plus1-out PLUS1.bin      the zips as found there
    m1rom.py --list ...                                         print the multisounds and drums

The output holds Korg data: keep it private.

What the M1 ROMs hold (found 2026-12-03 in OS rev 19; README "ROM layout"):
  OS     IC32 = low byte, IC23 = high byte of the 16-bit words (the CPU is a NEC V50, little endian).
         Data base 0x175C0 (file offset of the data segment). At file 0x1DF38 the multisound directory:
         100 x 14 bytes: u16 zone list, u8 kind (0 PCM, 2 DWGS), u8 zones, name[10]. A zone is 10 bytes:
         u16 sample record, u8 top key, u8 (5), s8 cents, u8 root key, s8 level, s8 cutoff, 2 x 0 (level and
         cutoff: offsets, as Korg's plugin reads the same bytes in its zones; 2026-12-04). A sample record is 14 bytes:
         u16 0, u32 start, u32 loop start (bit 26: looped), u32 end (bit 20: upper 1M words; for the whole sample).
         The 44 drum sounds use the records at 0x5B9E + 14 * i, in the order of the drum names.
         DWGS waves share one zone list of 8 records whose addresses are offsets inside the wave; wave k
         (multisound 77 + k) starts at word k * 0x3FC.
  PCM    IC36-39 low bytes, IC40-43 high bytes: 2M signed 16-bit words at 31.25 kHz. A zone's sample sounds at
         its root key minus its cents.

Two files of one layout: M1.bin is the M1 (rev19 OS, its PCM, the factory kits and programs), PLUS1.bin the Plus+1
board alone (multisounds 100-145, drums 45-89, its own 2M words of PCM, its sample addresses counted from them; no
kits or programs). The loader appends the second to the first; it needs 100 multisounds and 44 drums in M1.bin.

File layout (little endian, every table 4-byte aligned):
  header  64 bytes: "M1R3", u16 multis, zones, samples, drums, u32 rate (Hz), pcm words, u32 offset of the
          multi, zone, sample, drum, kit tables and of the PCM, name[16], u32 offset of the programs
          ("M1R1", the first version, ends at the name and has no programs; "M1R2" has 6-byte zones)
  multi   16 bytes: name[10], u8 kind (0 PCM, 1 DWGS), u8 zones, u16 first zone, u16 0
  zone     8 bytes: u8 top key, root key, s8 cents, u8 0, u16 sample, s8 level, s8 cutoff (the M1's zone bytes 6-7:
           level 1 + v * 330 / 32768 of the amp level, cutoff v steps of the VDF cutoff)
  sample  16 bytes: u32 start, loop start, end (one past the last word), u8 looped, 3 x 0
  drum     2 bytes: u16 sample, per drum sound 1..44 (INT PLUS1.bin: 45..89)
  kits   840 bytes: the four factory drum kits (30 x 7 bytes each, as in the M1's global data), or zeros;
         a card (m1cards.py): 1792 bytes, its four kits of 64 keys (the size is the programs' offset minus this one)
  progs  14300 bytes: the 100 factory programs (143 bytes each, unpacked SysEx), or zeros. A bank file with
         combinations but not their programs (a 4D dump, single combinations) plays them with these.
  curves (INT M1.bin only, after the programs at the next 4-byte boundary) "CRV2", then u16 tables from the rev19 OS:
         EG rise[256] (OS 0x10C22), EG fall[256] (0x10E22), velocity[256] (0x116AB), MG rate[100] (0x1E94E), MG
         delay[100] (0x10B5A), pitch MG depth[100] (0x109CA), VDF MG depth[100] (0x10A92; "CRV1" files lack it). Korg's M1 plugin has the same tables (2026-12-04) and
         shows how they are used: an EG segment's time index is
         330 * time * (32768 + modulation) >> 22; a rise adds rise[i] to a 16-bit phase each tick (linear), a fall
         takes fall[i] * phase >> 16 off it (exponential); a tick is 660 samples of 31.25 kHz. The MG phase (16 bits)
         gains rate[f] a tick; an MG delay counter gains delay[v] a tick to 65535 (MG off below half, then fading
         in); the pitch MG swings depth[i] x 12387 / 65536 pitch units (128 a semitone), the VDF MG
         VDF depth[i] cutoff units (0..8191, 768 an octave). Velocity: see engine.c.
  pcm     the 2M words
"""
import argparse
import io
import os
import struct
import sys
import zipfile

RATE = 31250                    # Hz; DWGS zones and a piano period agree within 5 cents (README)
DATA = 0x175C0
DIRECTORY = 0x1DF38
NMULTI = 100
DRUM_RECORDS = 0x5B9E
NDRUMS = 44
DWGS_ZONES = 0x5E06
DWGS_FIRST = 77
DWGS_WAVE = 0x3FC
PCM_WORDS = 0x200000
KITS = 840
KITS64 = 4 * 64 * 7                     # a card's kits: 64 keys each (m1cards.py)
CURVES = ((0x10C22, 256), (0x10E22, 256), (0x116AB, 256), (0x1E94E, 100), (0x10B5A, 100), (0x109CA, 100), (0x10A92, 100))   # Rom.curves
PROGS = 100 * 143

HEADER = struct.Struct("<4s4H8I16sI")
MULTI = struct.Struct("<10s2BHH")
ZONE = struct.Struct("<BBbBHbb")
SAMPLE = struct.Struct("<3IB3x")


def interleave(lo, hi):
    out = bytearray(len(lo) * 2)
    out[0::2] = lo
    out[1::2] = hi
    return bytes(out)


class Rom:
    """the M1 OS (128 KB) and PCM (4 MB) images"""

    def __init__(self, os_image, pcm):
        if len(os_image) != 0x20000 or not os_image.find(b"KORG  Music Workstation  M1") > 0:
            raise ValueError("not an M1 OS image (IC32 low byte, IC23 high byte)")
        if len(pcm) != PCM_WORDS * 2:
            raise ValueError("the PCM image must be 4 MB")
        self.os, self.pcm = os_image, pcm

    def u16(self, a):
        return self.os[a] | self.os[a + 1] << 8

    def u32(self, a):
        return int.from_bytes(self.os[a:a + 4], "little")

    def record(self, ptr, base=0):
        """sample record -> (start, loop, end, looped), as absolute words"""
        a = DATA + ptr
        s, l, e = self.u32(a + 2), self.u32(a + 6), self.u32(a + 10)
        bank = (e >> 20 & 1) << 20
        looped = (l >> 26) & 1
        s, l, e = (s & 0xFFFFF) + bank + base, (l & 0xFFFFF) + bank + base, (e & 0xFFFFF) + bank + base
        if not looped:              # a one-shot: the loop field marks a short tail, on 4 drums past the end
            e, l = max(l, e), max(l, e)
        if not (s <= e <= PCM_WORDS and l <= e):
            raise ValueError(f"bad sample record {ptr:#x}: {s:#x} {l:#x} {e:#x}")
        return s, l, e, looped

    def curves(self):
        """the EG rise / fall, velocity and MG rate tables of the OS (see the docstring), as the "CRV2" block"""
        t = [[self.u16(at + 2 * i) for i in range(n)] for at, n in CURVES]
        if t[0][0] != 65535 or t[1][0] != 65535 or t[2][0] != 60 or t[3][:2] != [0, 1] or t[4][0] != 65535 \
                or t[5][99] != 8191 or t[6][:2] != [0, 8] or t[6][99] != 8068:
            raise ValueError("EG / MG / velocity tables not where rev19 has them")
        return b"CRV2" + b"".join(struct.pack("<%dH" % len(x), *x) for x in t)

    def multis(self):
        """[(name, kind, [(top, root, cents, record)])]"""
        out = []
        for i in range(NMULTI):
            a = DIRECTORY + 14 * i
            ptr, kind, n = self.u16(a), self.os[a + 2], self.os[a + 3]
            name = self.os[a + 4:a + 14].decode("ascii")
            zones = []
            for z in range(n):
                b = DATA + ptr + 10 * z
                cents, lv, cf = (x - 256 * (x > 127) for x in self.os[b + 4:b + 5] + self.os[b + 6:b + 8])
                zones.append((self.os[b + 2], self.os[b + 5], cents, self.u16(b), (lv, cf)))
            out.append((name, kind, zones))
        return out

    def drum_names(self):
        table = DIRECTORY + 14 * NMULTI
        return [self.os[DATA + self.u16(table + 2 * i):][:10].decode("ascii") for i in range(NDRUMS)]

    def sounds(self):
        """multisounds [(name, kind, [(top, root, cents, sample, (level, cutoff))])] and drums [sample], sample =
        (start, loop, end, looped) in absolute words"""
        out = []
        for i, (mname, kind, mz) in enumerate(self.multis()):
            if (kind == 2) != (i >= DWGS_FIRST):
                raise ValueError(f"multisound {i} {mname!r}: unexpected kind {kind}")
            base = (i - DWGS_FIRST) * DWGS_WAVE if kind == 2 else 0
            out.append((mname, kind, [(t, r, c, self.record(p, base), x) for t, r, c, p, x in mz]))
        return out, [self.record(DRUM_RECORDS + 14 * i) for i in range(NDRUMS)]


class PlusRom:
    """an M1 with the Plus+1 upgrade (InVision Interactive): its own OS (plus+1_lsb / _msb) and a second
    2M-word PCM ROM (U201-U204, 16-bit little-endian words, in that order). Found 2026-12-03 (README "Plus+1"):
    data base 0x17150; directory at 0x1DC44, 146 x 14 bytes as in rev19; zones 8 bytes (rev19's 10 without the
    trailing zeros); sample records 8 bytes: u16 length (end - start), u16 loop length (end - loop; negative on
    one-shots whose loop field lies past the end), u32 end with bit 26 looped, bit 20 upper 1M words, bit 22 the
    Plus+1 ROM. 89 drum records at 0x5A4C, their names at 0x1E440. Multisounds 0-99 and drums 1-44 match rev19.
    DWGS: 77-99 as rev19, 143-145 (Sync 1-3) at Plus+1 words k * 0x3FC."""
    DATA, DIRECTORY, NMULTI, DRUMS, NDRUMS, NAMES = 0x17150, 0x1DC44, 146, 0x5A4C, 89, 0x1E440
    PLUS_DWGS = 143

    def __init__(self, os_image, pcm):
        if len(os_image) != 0x20000 or not os_image.find(b"KORG  Music Workstation  M1") > 0:
            raise ValueError("not an M1 OS image")
        if len(pcm) != PCM_WORDS * 4:
            raise ValueError("the PCM image must be 8 MB (M1 + Plus+1)")
        self.os, self.pcm = os_image, pcm

    def u16(self, a):
        return self.os[a] | self.os[a + 1] << 8

    def record(self, ptr, base=0):
        a = self.DATA + ptr
        length, loop_len, e = self.u16(a), self.u16(a + 2), int.from_bytes(self.os[a + 4:a + 8], "little")
        looped = (e >> 26) & 1
        end = (e & 0xFFFFF) + ((e >> 20) & 1) * 0x100000 + ((e >> 22) & 1) * PCM_WORDS + base
        if not looped and loop_len >= 0x8000:
            loop_len -= 0x10000
        s, l = end - length, end - loop_len
        if not looped:
            end = l = max(l, end)
        if not (0 <= s <= end <= 2 * PCM_WORDS and l <= end):
            raise ValueError(f"bad sample record {ptr:#x}: {s:#x} {l:#x} {end:#x}")
        return s, l, end, looped

    def sounds(self):
        out = []
        for i in range(self.NMULTI):
            a = self.DIRECTORY + 14 * i
            ptr, kind, n = self.u16(a), self.os[a + 2], self.os[a + 3]
            name = self.os[a + 4:a + 14].decode("ascii")
            if (kind == 2) != (DWGS_FIRST <= i < NMULTI or i >= self.PLUS_DWGS):
                raise ValueError(f"multisound {i} {name!r}: unexpected kind {kind}")
            base = 0
            if kind == 2:
                base = (i - DWGS_FIRST) * DWGS_WAVE if i < NMULTI else (i - self.PLUS_DWGS) * DWGS_WAVE   # bit 22: Plus+1 ROM
            zones = []
            for z in range(n):
                b = self.DATA + ptr + 8 * z
                cents, lv, cf = (x - 256 * (x > 127) for x in self.os[b + 4:b + 5] + self.os[b + 6:b + 8])
                zones.append((self.os[b + 2], self.os[b + 5], cents, self.record(self.u16(b), base), (lv, cf)))
            out.append((name, kind, zones))
        return out, [self.record(self.DRUMS + 8 * i) for i in range(self.NDRUMS)]

    def drum_names(self):
        return [self.os[self.NAMES + 10 * i:][:10].decode("ascii") for i in range(self.NDRUMS)]


def build(sounds, pcm, kits=None, progs=None, name="KORG M1 rev19", curves=b""):
    """sounds = (multisounds, drums) as Rom.sounds() gives them, with the sample addresses in pcm"""
    multis, zones, samples = [], [], []
    ms, ds = sounds
    for mname, kind, mz in ms:
        first = len(zones)
        for top, root, cents, smp, (lv, cf) in mz:
            zones.append((top, root, cents, len(samples), lv, cf))
            samples.append(smp)
        multis.append((mname.encode("ascii"), 1 if kind == 2 else 0, len(mz), first))
    drums = []
    for smp in ds:
        drums.append(len(samples))
        samples.append(smp)
    kits = kits if kits is not None else bytes(KITS)
    if len(kits) not in (KITS, KITS64):
        raise ValueError("kits: 840 or 1792 bytes")
    progs = progs if progs is not None else bytes(PROGS)
    if len(progs) != PROGS:
        raise ValueError("programs: 14300 bytes")

    def align(b):
        return b + bytes(-len(b) & 3)

    tables = [b"".join(MULTI.pack(n, k, z, f, 0) for n, k, z, f in multis),
              b"".join(ZONE.pack(t, r, c, 0, s, lv, cf) for t, r, c, s, lv, cf in zones),
              b"".join(SAMPLE.pack(*s) for s in samples),
              b"".join(struct.pack("<H", d) for d in drums),
              kits, progs, curves]
    offsets, body, at = [], b"", HEADER.size
    for t in tables:
        offsets.append(at)
        body += align(t)
        at = HEADER.size + len(body)
    head = HEADER.pack(b"M1R3", len(multis), len(zones), len(samples), len(drums), RATE, len(pcm) // 2,
                       *offsets[:5], at, name.encode("ascii")[:16], offsets[5])
    return head + body + pcm


def plus1_part(plus, m1):
    """the Plus+1 board alone: multisounds 100-145 and drums 45-89 (rev19's 0-99 and 1-44 checked equal), with
    the sample addresses in its own PCM (the second 2M words)"""
    pm, pd = plus.sounds()
    mm, md = m1.sounds()
    if pm[:NMULTI] != mm or pd[:NDRUMS] != md:
        raise ValueError("the Plus+1 OS does not play the M1 sounds as rev19 does")

    def own(smp):
        s, l, e, looped = smp
        if s < PCM_WORDS:
            raise ValueError(f"a Plus+1 sample in the M1 PCM: {s:#x}")
        return s - PCM_WORDS, l - PCM_WORDS, e - PCM_WORDS, looped
    multis = [(n, k, [(t, r, c, own(x), y) for t, r, c, x, y in z]) for n, k, z in pm[NMULTI:]]
    return (multis, [own(x) for x in pd[NDRUMS:]]), plus.pcm[PCM_WORDS * 2:]


# ---------- reading the dumps ----------

def unpack7(b):
    """Korg 7-bit packing: groups of one byte with the top bits, then up to 7 data bytes"""
    out = bytearray()
    for i in range(0, len(b), 8):
        g = b[i:i + 8]
        for j, c in enumerate(g[1:]):
            out.append(c | ((g[0] >> j) & 1) << 7)
    return bytes(out)


def factory_data(syx):
    """the four drum kits and the 100 programs of an ALL DATA dump (function 0x50): global (21 bytes, then the
    kits), 100 combinations of 124 bytes, then the programs"""
    i = syx.find(b"\xF0\x42")
    while i >= 0:
        if syx[i + 2] & 0xF0 == 0x30 and syx[i + 3] == 0x19 and syx[i + 4] == 0x50:
            end = syx.index(0xF7, i)
            data = unpack7(syx[i + 8:end])
            progs_at = 861 + 100 * 124
            return data[21:21 + KITS], data[progs_at:progs_at + PROGS]
        i = syx.find(b"\xF0\x42", i + 1)
    raise ValueError("no ALL DATA dump in the kits file")


def read_any(path, member=None):
    """a file, or a member of a zip archive (path:member)"""
    if member:
        with zipfile.ZipFile(path) as z:
            return z.read(member)
    with open(path, "rb") as f:
        return f.read()


def pack7(data):
    out = bytearray()
    for i in range(0, len(data), 7):
        g = data[i:i + 7]
        out.append(sum(((c >> 7) & 1) << j for j, c in enumerate(g)))
        out += bytes(c & 0x7F for c in g)
    return bytes(out)


CARD_KITS, CARD_COMBIS = 0x29, 1241     # Plus+1 program card: header, 4 x 30 x 10-byte kit keys, combis, programs


def card_syx(card):
    """the Plus+1 program card (plus+1_prog_card.bin, the M1's internal format) as M1 SysEx: all programs (4C),
    all combinations (4D) and a global dump (51) with its four drum kits. Internal kit key, 10 bytes: sound (0-based),
    0x00 = an M1 drum / 0x80 = a Plus+1 drum (sound - 56) / 0xFF = none, key, pan, cents (steps of 10), key + the
    semitones, level, 0, decay, 0 (level and decay as Korg's plugin uses the SysEx kit bytes they become; once
    taken the other way round). Combination timbres name the card's programs as 100-199: here 0-99."""
    progs = card[CARD_COMBIS + 100 * 124:CARD_COMBIS + 100 * 124 + PROGS]
    combis = bytearray(card[CARD_COMBIS:CARD_COMBIS + 100 * 124])
    for c in range(100):
        for t in range(8):
            a = c * 124 + 36 + 11 * t
            if 100 <= combis[a] < 200:
                combis[a] -= 100
    kits = bytearray()
    for i in range(120):
        e = card[CARD_KITS + 10 * i:CARD_KITS + 10 * i + 10]
        s8 = lambda v: v - 256 * (v > 127)      # noqa: E731
        sound = 0 if e[1] == 0xFF else e[0] + 1 if e[1] == 0 else e[0] - 56
        tune = ((e[5] - e[2]) * 100 + s8(e[4])) // 10
        kits += bytes([sound, e[2], e[3], tune & 0xFF, e[6], e[8], 0])
    glob = bytes(21) + bytes(kits)

    def msg(func, data):
        return b"\xF0\x42\x30\x19" + bytes([func, 0]) + pack7(data) + b"\xF7"
    return msg(0x4C, progs) + msg(0x4D, bytes(combis)) + msg(0x51, glob)


def from_originals(folder):
    """the zips of the --originals folder -> (M1 Rom, PlusRom or None, kits, progs, Plus+1 card or None)"""
    plus = os.path.join(folder, "Korg_M1_Plus1.zip")
    firm = os.path.join(folder, "Korg M1 - Rev 19 Firmware.zip")
    pre = os.path.join(folder, "M1_Preload.zip")
    lo = read_any(firm, "rev19-IC32-880319.bin")
    hi = read_any(firm, "rev19-IC23-880219.bin")
    pcm = b"".join(interleave(read_any(plus, f"IC{a}.bin"), read_any(plus, f"IC{a + 4}.bin")) for a in range(36, 40))
    kits, progs = factory_data(read_any(pre, "M1preld.syx")) if os.path.exists(pre) else (None, None)
    m1 = Rom(interleave(lo, hi), pcm)
    if "plus+1_lsb.bin" not in zipfile.ZipFile(plus).namelist():
        return m1, None, kits, progs, None
    pos = interleave(read_any(plus, "plus+1_lsb.bin"), read_any(plus, "plus+1_msb.bin"))
    upcm = b"".join(read_any(plus, f"U20{n}.bin") for n in range(1, 5))
    return m1, PlusRom(pos, pcm + upcm), kits, progs, read_any(plus, "plus+1_prog_card.bin")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("-o", "--out", help="INT M1.bin, the M1")
    ap.add_argument("--originals", help="folder with the zips (README.md)")
    ap.add_argument("--os", nargs=2, metavar=("IC32", "IC23"))
    ap.add_argument("--pcm", help="folder with IC36.bin ... IC43.bin")
    ap.add_argument("--kits", help="an M1 ALL DATA .syx for the factory drum kits and programs")
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--plus1-out", help="INT PLUS1.bin, the Plus+1 board (needs --originals with the Plus+1 dumps)")
    ap.add_argument("--card-out", help="write the Plus+1 program card as an M1 SysEx bank here")
    a = ap.parse_args()
    plus = card = None
    if a.originals:
        rom, plus, kits, progs, card = from_originals(a.originals)
    elif a.os and a.pcm:
        lo, hi = read_any(a.os[0]), read_any(a.os[1])
        pcm = b"".join(interleave(read_any(os.path.join(a.pcm, f"IC{n}.bin")),
                                  read_any(os.path.join(a.pcm, f"IC{n + 4}.bin"))) for n in range(36, 40))
        rom, kits, progs = Rom(interleave(lo, hi), pcm), None, None
    else:
        ap.error("give --originals, or --os and --pcm")
    if a.kits:
        kits, progs = factory_data(read_any(a.kits))
    if a.list:
        for i, (n, k, z) in enumerate((plus or rom).sounds()[0]):
            print(f"{i:3d} {n} {'DWGS' if k == 2 else 'PCM '} {len(z):2d} zones")
        for i, n in enumerate((plus or rom).drum_names()):
            print(f"drum {i + 1:2d} {n}")
    if a.out:
        data = build(rom.sounds(), rom.pcm, kits, progs, curves=rom.curves())
        with open(a.out, "wb") as f:
            f.write(data)
        print(f"{a.out}: {len(data)} bytes, the M1{'' if kits else ' (no drum kits or programs: give --kits)'}")
    if a.plus1_out:
        if not plus:
            ap.error("--plus1-out: no Plus+1 dumps (plus+1_lsb.bin ... in Korg_M1_Plus1.zip)")
        sounds, pcm = plus1_part(plus, rom)
        data = build(sounds, pcm, name="KORG M1 Plus+1")
        with open(a.plus1_out, "wb") as f:
            f.write(data)
        print(f"{a.plus1_out}: {len(data)} bytes, the Plus+1 board ({len(sounds[0])} multisounds, {len(sounds[1])} drums)")
    if a.card_out and card:
        with open(a.card_out, "wb") as f:
            f.write(card_syx(card))
        print(f"{a.card_out}: the Plus+1 program card")


if __name__ == "__main__":
    sys.exit(main())
