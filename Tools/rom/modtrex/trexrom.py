#!/usr/bin/env python3
"""Mod-TRex ROM files from Korg's TRITON Extreme software (Korg Collection 3).

Inputs:
  --exe   TRITON_Extreme.exe   the standalone program: the engine's tables and the factory PCG are in its .rdata
  --blob  TritonExtremePcm.dec the PCM blob, decrypted (42.5 MB internal + 8 x 21.25 MB EXB-PCM regions)

Outputs:
  <rom>/INT.bin                the internal ROM (code 0): multisamples, zones, samples, drum samples, PCM, and the
                               GM bank: 256 GM programs (G and its variations), a (bank, program) map, 9 GM kits
  <rom>/<NAME>.bin             one file per EXB-PCM region, named by the PCG bank code (TABLE 1 **1-11 of the
                               MIDI Implementation): 6 VINT, 7 ORCHS, 8 ORCHB, 9 PIANO, 10 SYNTH, 11 BEST, 12 NEW2,
                               13 NEW1
  <pcg>/FACTORY.PCG            the factory preload: Korg's own PCG file (banks A-E, MOSS F, EXB A-G; combis,
                               drum kits, arpeggio patterns)

File layout (little-endian), shared with store.c:
  header 64 B: "TRX1", u16 code, u16 nms, u16 nzones, u16 nsamples, u16 ndrums, u16 pad, u32 pcm_words,
               u32 ms_at, u32 zone_at, u32 sample_at, u32 drum_at, u32 pcm_at, u32 gm_at (0: none),
               char label[16], u32 flt_at (INT.bin: the filter block; 0 in the other files)
  multisample 20 B: name[16], u16 first zone, u8 nzones, u8 flags (bit 0: no start offset)
  zone 8 B: u16 sample (bit 15: a sample of the internal ROM), u8 top key, u8 root key, i8 tune (cents),
            u8 level, u8 exclusive group, u8 pad
  sample 28 B: u32 start, offset start, loop start, end, reverse start, reverse end (words into this file's PCM),
               i16 pitch (1/128 semitone against 48 kHz), u8 flags (bit 7: one-shot, 0x20 reverse loop,
               0x04 no start offset), u8 pad
  drum sample 2 B: u16 sample
  filter block (INT.bin only): "FLT1", u16 cutoff[514], u16 reso_max[33], u16 reso_gain[33], u16 eg_rise[100],
               u16 eg_fall[800], u16 eg_mod[256] (see filter_block)
  GM block (INT.bin only): 256 x 540 B programs (G, then the variations), 128 x 540 B g(d) drum programs, u16 map[10][128] (bank G = 0, g(1)..g(9) = 1..9; record or 0xFFFF),
               9 x 4112 B kits (144-152)

How the engine reads the records (TRITON_Extreme.dll sub_180137A40, decompile in the research's .tmp/w/samptab.c):
  sample d0: low u16 = pitch word, byte 3 = flags; d1 = start (+ bank bits), d2 = start with "start offset",
  d3 = loop start, d4 = end, d5 / d6 = the reverse range. Addresses are 16-bit word addresses inside the region;
  d1 carries the high bits: bit 24 adds 0xAA0000; when the low 24 bits are >= 0x800000, bits 21-22 pick a window
  (0: & 0x1FFFFF + 0x800000, 1: & 0x7FFFF + 0xA00000, 2: & 0x1FFFF + 0xA80000), else & 0x7FFFFF.
  zone (10 B): i16 sample, u8 flags (bit 7: internal sample), u8 top key, u8 root, i8 tune, u8 level, u8 ?,
  u8 exclusive group, u8 ?.
  The pitch word: measured on 400 looped samples (autocorrelation), -187 = 44.1 kHz, -898 = 32 kHz, -951 = 31.25 kHz,
  -1723 = 22.05 kHz: units of 1/128 semitone against 48 kHz.
"""
import argparse
import os
import struct
import sys

V2E = lambda va: va - 0x180000000 - 0x7490          # dll VA -> exe file offset (.rdata)

# code, label, file, blob base (bytes), sample table, zone table, index table, multisamples, samples, drum list, drums
REGIONS = [
    (0, "Internal", "INT", 0, 0x1807482E0, 0x1807627C0, 0x18076ADF0, 425, 3848, 0x18076CF30, 413),
    (9, "EXB-PCM01 Piano", "PIANO", 44564480, 0x18076EF80, 0x18076FA00, 0x18076FE10, 4, 96, 0, 0),
    (13, "EXB-PCM02 New1", "NEW1", 66846720, 0x18076FE60, 0x180770B80, 0x180771080, 8, 120, 0, 0),
    (12, "EXB-PCM03 New2", "NEW2", 89128960, 0x180771120, 0x1807742F0, 0x180775810, 49, 455, 0, 0),
    (11, "EXB-PCM04 Best", "BEST", 111411200, 0x180775BF0, 0x18077C080, 0x18077D790, 47, 919, 0x18077DB40, 390),
    (7, "EXB-PCM05 OrchS", "ORCHS", 133693440, 0x18077F9C0, 0x1807851D0, 0x180788EE0, 113, 805, 0x1807897C0, 37),
    (8, "EXB-PCM06 OrchB", "ORCHB", 155975680, 0x180789AB0, 0x18078DFA0, 0x18078FBF0, 80, 630, 0x180790230, 35),
    (6, "EXB-PCM07 Vint", "VINT", 178257920, 0x1807904F0, 0x1807998D0, 0x18079D510, 158, 1352, 0x18079E170, 56),
    (10, "EXB-PCM08 Synth", "SYNTH", 200540160, 0x18079E5D0, 0x1807A43D0, 0x1807A63F0, 78, 859, 0x1807A6A10, 240),
]
REGION_BYTES = 22282240
PCG_AT = 0x7A0850                                   # PCG1 chunk of the factory preload; "KORG" header 16 B before
GM_PROGS_AT, GM_KITS_AT = 0x708E10, 0x72AA10
CATALOG = (0x6E0000, 0x700000)


def addr(x, d1):
    b = 0xAA0000 if d1 & 0x1000000 else 0
    if (x & 0xFFFFFF) >= 0x800000:
        k = (d1 >> 21) & 3
        if k == 0: return b + (x & 0x1FFFFF) + 0x800000
        if k == 1: return b + (x & 0x7FFFF) + 0xA00000
        if k == 2: return b + (x & 0x1FFFF) + 0xA80000
    return b + (x & 0x7FFFFF)


def region_tables(exe, r):
    code, label, fname, base, st, zn, ix, nms, ns, dl, nd = r
    st, zn, ix = V2E(st), V2E(zn), V2E(ix)
    ms, zones = [], []
    for i in range(nms):
        zo, cnt, fl = struct.unpack_from("<HBB", exe, ix + 20 * i)
        name = exe[ix + 20 * i + 4: ix + 20 * i + 20]
        assert all(32 <= c < 127 for c in name), (label, i, name)
        ms.append((name, zo, cnt, fl))
    nz = max(zo + cnt for _, zo, cnt, _ in ms)
    assert zn + 10 * nz <= ix, label
    for k in range(nz):
        z = exe[zn + 10 * k: zn + 10 * k + 10]
        sn = struct.unpack_from("<h", z, 0)[0]
        zones.append((sn, z[2], z[3], z[4], struct.unpack("b", z[5:6])[0], z[6], z[8]))
    samples = []
    for k in range(ns):
        d0, d1, d2, d3, d4, d5, d6 = struct.unpack_from("<7I", exe, st + 28 * k)
        a = [addr(x, d1) for x in (d1, d2, d3, d4, d5, d6)]
        pw = struct.unpack("<h", struct.pack("<H", d0 & 0xFFFF))[0]
        samples.append((a, pw, d0 >> 24))
    drums = []
    if dl:
        dl = V2E(dl)
        for k in range(nd):
            sn = struct.unpack_from("<H", exe, dl + 20 * k)[0]
            assert sn < ns, (label, k, sn)
            drums.append(sn)
    return ms, zones, samples, drums


def gm_block(exe):
    progs = exe[GM_PROGS_AT: GM_PROGS_AT + 256 * 540]
    import re
    ents = []
    lo, hi = CATALOG
    for m in re.finditer(rb"[ -~]{16}\x00\x00[\x78\x79][\x00-\x09][\x00-\x7f][\x00-\x0f]", exe[lo:hi]):
        p = m.start() + lo
        ents.append((exe[p:p + 16], exe[p + 18], exe[p + 19], exe[p + 20]))
    gmap = [[0xFFFF] * 128 for _ in range(10)]
    g = [e for e in ents if e[1] == 0x79 and e[2] == 0]
    assert len(g) == 128
    for i, e in enumerate(g):
        assert progs[i * 540: i * 540 + 16] == e[0], (i, e)
        gmap[0][e[3]] = i
    var = sorted([e for e in ents if e[1] == 0x79 and e[2] >= 1 and not e[0].startswith(b"*")], key=lambda e: (e[3], e[2]))
    assert len(var) == 128
    for k, e in enumerate(var):
        assert progs[(128 + k) * 540: (128 + k) * 540 + 16] == e[0], (k, e)
        gmap[e[2]][e[3]] = 128 + k
    kits = exe[GM_KITS_AT: GM_KITS_AT + 9 * 4112]
    names = [kits[i * 4112: i * 4112 + 16] for i in range(9)]
    assert names[0].startswith(b"STANDARD") and names[8].startswith(b"SFX"), names
    # g(d): the GM drum programs. The software builds them in code; here they are the first drum program of the
    # factory banks, renamed, with OSC1 on the GM kit (TABLE 1 **1-9: 0x40 + kit), the arpeggiator and the insert
    # effects off and the output on L/R.
    tpl = None
    for rec in factory_programs(exe):
        if rec[204] & 3 == 2:
            tpl = bytearray(rec)
            break
    assert tpl
    tpl[193] = 0
    for k in range(5):
        tpl[16 + 24 * k + 16] = 0
        tpl[16 + 24 * k + 17] &= 0x3F
    tpl[205] &= 0x80
    gd = []
    drum = [e for e in ents if e[1] == 0x78]
    assert len(drum) == 128
    for e in sorted(drum, key=lambda e: e[3]):
        k = names.index(e[0])
        r = bytearray(tpl)
        r[0:16] = e[0]
        r[230] &= 0xC0; r[231] = 0x40 + k; r[232] = 0
        r[234] &= 0xC0; r[235] = 0x40 + k; r[236] = 0
        gd.append(bytes(r))
    return progs + b"".join(gd) + b"".join(struct.pack("<128H", *row) for row in gmap) + kits


CUTOFF_AT = 0x180746810         # the filter's cutoff -> pole table (dll VA; the engine's sub_18013C290)
EG_RISE_AT = 0x180745F00        # EG rates (sub_18013B980, sub_18013A110): a rising segment's step a tick by time,
EG_FALL_AT = 0x180745FD0        # a falling segment's factor a tick by time and 8 time modulations,
EG_MOD_AT = 0x180746EF0         # the rising step's factor by time modulation
FILTER_CODE = 0x136272          # exe file offset of the code in sub_18013C880 (dll 0x18013CB02) that builds two tables


def filter_block(exe):
    """The TRITON engine's filter and EG tables, as Korg's plugin uses them (TRITON_Extreme.dll, 2026-12-04):
    cutoff[514]: the one-pole pole x 32768 (at 48 kHz) for a cutoff index 0..4096 in steps of 8 (sub_18013C290);
    reso_max[33] / reso_gain[33]: two tables sub_18013C880 builds on its stack with mov instructions: the most
    resonance a pole allows (by pole >> 10) and the input gain for a resonance (by resonance >> 10). Read here
    from those instructions: mov eax, imm32 / mov [rbp+d8], ax; mov [rsp+d8], imm32; mov [rbp+d8], imm32.
    eg_rise[100], eg_fall[800], eg_mod[256]: the EG's rates (see EG_RISE_AT)."""
    cut = struct.unpack("<514H", exe[V2E(CUTOFF_AT): V2E(CUTOFF_AT) + 1028])
    if cut[0] != 32700 or cut[512] != 0 or any(cut[i] < cut[i + 1] for i in range(512)):
        raise ValueError("filter cutoff table not where the TRITON Extreme 1.0.1 exe has it")
    frame, eax, o = {}, None, FILTER_CODE
    while True:
        b = exe[o:o + 8]
        if b[0] == 0xB8:                                            # mov eax, imm32
            eax = struct.unpack("<I", b[1:5])[0]; o += 5
        elif b[:3] == b"\x66\x89\x45":                              # mov [rbp+d8], ax
            frame[struct.unpack("<b", b[3:4])[0] + 0x100] = eax & 0xFFFF; o += 4
        elif b[:2] == b"\x41\xBD":                                  # mov r13d, imm32
            o += 6
        elif b[:3] == b"\xC7\x44\x24":                              # mov dword [rsp+d8], imm32
            v = struct.unpack("<I", b[4:8])[0]; d = b[3]
            frame[d], frame[d + 2] = v & 0xFFFF, v >> 16; o += 8
        elif b[:2] == b"\xC7\x45":                                  # mov dword [rbp+d8], imm32
            v = struct.unpack("<I", b[3:7])[0]; d = struct.unpack("<b", b[2:3])[0] + 0x100
            frame[d], frame[d + 2] = v & 0xFFFF, v >> 16; o += 7
        else:
            break
    try:
        rmax = [frame[0x60 + 2 * i] for i in range(33)]
        rgain = [frame[0xB0 + 2 * i] for i in range(33)]
    except KeyError:
        raise ValueError("filter resonance tables not where the TRITON Extreme 1.0.1 exe builds them")
    if o - FILTER_CODE != 0x100 or rmax[0] != 0 or max(rmax) != 0x7FFF or rgain[0] < rgain[32]:
        raise ValueError("filter resonance tables not where the TRITON Extreme 1.0.1 exe builds them")
    def words(va, n):
        return struct.unpack("<%dH" % n, exe[V2E(va): V2E(va) + 2 * n])
    rise, fall, mod = words(EG_RISE_AT, 100), words(EG_FALL_AT, 800), words(EG_MOD_AT, 256)
    if (rise[0] != 65535 or rise[99] != 12 or any(rise[i] < rise[i + 1] for i in range(99)) or mod[128] != 256
            or any(mod[i] > mod[i + 1] for i in range(255)) or fall[0:4] != (38968, 23170, 8192, 1024)
            or any(fall[8 * t + c] < fall[8 * t + c + 1] for t in range(100) for c in range(7))):
        raise ValueError("EG tables not where the TRITON Extreme 1.0.1 exe has them")
    return b"FLT1" + struct.pack("<514H33H33H100H800H256H", *cut, *rmax, *rgain, *rise, *fall, *mod)


def factory_programs(exe):
    """the 540-byte program records of the factory PCG's PBK1 banks"""
    o = PCG_AT + 8
    end = o + struct.unpack(">I", exe[PCG_AT + 4: PCG_AT + 8])[0]
    while o < end:
        tag, ln = exe[o:o + 4], struct.unpack(">I", exe[o + 4:o + 8])[0]
        if tag == b"PRG1":
            p, e = o + 8, o + 8 + ln
            while p < e:
                bl, cnt, sz, bid = struct.unpack(">IIII", exe[p + 4:p + 20])
                if exe[p:p + 4] == b"PBK1" and sz == 540:
                    for i in range(cnt):
                        yield exe[p + 20 + i * 540: p + 20 + (i + 1) * 540]
                p += 8 + bl
        o += 8 + ln


def build(exe, blob, r, out):
    code, label, fname, base = r[0], r[1], r[2], r[3]
    ms, zones, samples, drums = region_tables(exe, r)
    hi = 0
    for a, pw, fl in samples:
        assert a[0] <= a[3] and a[2] <= a[3], (label, a)
        hi = max(hi, max(a) + 2)
    assert hi * 2 <= (2 * REGION_BYTES if code == 0 else REGION_BYTES), label
    words = (hi + 1) & ~1
    pcm = blob[base: base + words * 2]
    msb = b"".join(n + struct.pack("<HBB", zo, cnt, fl) for n, zo, cnt, fl in ms)
    internal_refs = 0
    zb = b""
    for sn, f2, top, root, tune, level, group in zones:
        if sn < 0:
            sn = 0x7FFF                                # an empty zone: the loader skips it
        elif f2 & 0x80:
            internal_refs += 1
            sn |= 0x8000
        else:
            assert sn < len(samples), (label, sn)
        zb += struct.pack("<HBBbBBB", sn, top, root, tune, level, group, 0)
    sb = b"".join(struct.pack("<6IhBB", *a, pw, fl, 0) for a, pw, fl in samples)
    db = struct.pack("<%dH" % len(drums), *drums)
    gm = gm_block(exe) if code == 0 else b""
    at = 64
    ms_at = at; at += len(msb)
    zone_at = at; at += len(zb)
    sample_at = at; at += len(sb)
    drum_at = at; at += (len(db) + 3) & ~3
    gm_at = at if gm else 0; at += len(gm)
    flt = filter_block(exe) if code == 0 else b""
    flt_at = at if flt else 0; at += len(flt)
    pcm_at = (at + 15) & ~15
    assert len(label) <= 16, label
    head = struct.pack("<4sHHHHHHIIIIIII16sI", b"TRX1", code, len(ms), len(zones), len(samples), len(drums), 0, words,
                       ms_at, zone_at, sample_at, drum_at, pcm_at, gm_at, label.encode(), flt_at)
    assert len(head) == 64
    body = head + msb + zb + sb + db + b"\0" * (((len(db) + 3) & ~3) - len(db)) + gm + flt
    body += b"\0" * (pcm_at - len(body))
    with open(os.path.join(out, fname + ".bin"), "wb") as f:
        f.write(body)
        f.write(pcm)
    print("%-6s %-17s code %2d: %3d multisamples, %4d zones (%d internal), %4d samples, %3d drums, %5.1f MB" %
          (fname, label, code, len(ms), len(zones), internal_refs, len(samples), len(drums), (len(body) + len(pcm)) / 1e6))


def factory_pcg(exe, out):
    assert exe[PCG_AT - 16: PCG_AT - 11] == b"KORGP" and exe[PCG_AT: PCG_AT + 4] == b"PCG1"
    n = struct.unpack(">I", exe[PCG_AT + 4: PCG_AT + 8])[0]
    with open(os.path.join(out, "FACTORY.PCG"), "wb") as f:
        f.write(exe[PCG_AT - 16: PCG_AT + 8 + n])
    print("FACTORY.PCG %d bytes" % (n + 24))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--exe", required=True)
    ap.add_argument("--blob", required=True)
    ap.add_argument("--rom-out", required=True)
    ap.add_argument("--pcg-out", required=True)
    ap.add_argument("--only", help="comma list of file names (INT,PIANO,...)")
    a = ap.parse_args()
    exe = open(a.exe, "rb").read()
    blob = open(a.blob, "rb").read()
    os.makedirs(a.rom_out, exist_ok=True)
    os.makedirs(a.pcg_out, exist_ok=True)
    only = set(a.only.split(",")) if a.only else None
    for r in REGIONS:
        if not only or r[2] in only:
            build(exe, blob, r, a.rom_out)
    factory_pcg(exe, a.pcg_out)


if __name__ == "__main__":
    sys.exit(main())
