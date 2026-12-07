#!/usr/bin/env python3
"""Build WS.bin, the Korg Wavestation SR wave ROM that Mod-WS loads from B:\\ROM\\WS\\, from the decrypted PCM blob of
Korg's Wavestation software (Korg Legacy Collection, `wsdatex`, decrypted with
../korg).

The blob (found 2026-12-03)
---------------------------
Each Wavestation PCM bank is a flat space of 16-bit words; the blob holds them one after the other, little-endian:

    WS  (the 365 waves of the Wavestation, 0-364)   words 0..0x17D1FF at byte 0,        tables at 0x2FA400
    EX  (the 119 waves of the EX / A-D / SR, 365-483) words 0..0x17ED9F at byte 0x300000, tables at 0x5FDB40

The first 1M words of each are 8-bit data in the high byte (the low byte is 0), the rest true 16-bit. At the start
of the bank's upper part (byte 0x200000 / 0x500000) is a header:

    "KORG", u32 ?, 0, 0, u32 wave table (word address), u32 (first single-cycle wave << 16 | waves), 0, ?,
    u32 zone table (word address), u32 zones, u32 sample table (word address), u32 samples

(word addresses: the low 20 bits, from the header's own 1M-word half.)

    wave    14 bytes: u24 first zone, u8 zones, 10 characters name
    zone    10 bytes: u16 sample, u8 top key, u8 5, s8 cents, u8 root key, s8 trim? (set on ~30 zones, not used), 0, 0, 0
    sample  14 bytes: s16 pitch (big-endian, 1/128 semitone), u32 start, u32 loop start (bit 26: looped), u32 end
                      (word addresses, 22 bits)

A zone plays its sample at 31.25 kHz with the pitch root key minus the cents minus the sample's pitch word (the
plugin, WAVESTATION.dll sub_1800E3DC0, adds the word to the played pitch; 2026-12-04). Over 65 looped EX zones the
loop's period matches with a median of -0.6 cents (IQR 16), the same rule as the M1; the zones with a pitch word
(Choir, SynthPd2, BellWind: -602, Cello +1536 ...) match only with it. A root key of 128 or more (some card drum
zones) does not follow the key: the sample plays at its own pitch. At a looped sample's end is a copy of its loop
start (the loop is end - loop start long).

Waves with no zones (WS 131-364, VS 35 ... Pulse31; EX 89-118, VS 126-155) are single-cycle waves. They lie at the
start of each bank, one block of 2427 words per wave in wave order (234 x 2427 words and 30 x 2427: exactly the PCM no
sample record uses). A block holds the cycle at several lengths (512, 364, 512, 364, 256, 182, 128, 64, 32 ...): the
first 512 words are the cycle at full resolution. That one is taken here, and band-limited copies (512 ... 4 samples,
an octave apart) are made from it by FFT, each a looped zone for the keys where its top harmonic stays below 20 kHz.

WS.bin
------
    header 64 bytes: "WSR1", u16 waves, u16 zones, u16 samples, u16 0, u32 rate (31250), u32 PCM words,
                     u32 waves at, u32 zones at, u32 samples at, u32 PCM at, u32 first card wave (484),
                     u32 curves at, rest 0
    wave    16 bytes: 10 characters name, u8 kind (0 multisample, 1 single cycle), u8 zones, u16 first zone, u16 0
    zone     8 bytes: u8 top key, u8 fixed (1: plays at the sample's pitch whatever the key), s16 pitch of the
                      sample in cents (root * 100 - cents - pitch word), u16 sample, u16 0
    sample  16 bytes: u32 start, u32 loop start, u32 end (exclusive; the loop is end - loop start), u8 looped, 3 x 0
    curves  "CRV1", f32 envelope ticks[100], f32 fall curve[256], u16 LFO rate[100], u16 LFO ticks[100]
    PCM     int16 little-endian

The curves come from Korg's plugin (WAVESTATION.dll, `--engine`; found 2026-12-04; Mod-WS README "From the
plugin"): an envelope time t lasts ticks[t] ticks of 434 samples at 31.25 kHz (the plugin keeps 1 / ticks); a fall
follows the curve (0..1 over 256 steps, as the pitch ramp), a rise is linear; the LFO phase (16 bits) gains rate[r]
a tick of 1302 samples; LFO delay and fade last LFO ticks[v] of those.

Waves 0-483 are the SR's in the Wavestation's own numbering (Edisyn's list: patch wave number - 32).

The plugin's cards (CARD1-CARD6.bin, `--cards`; found 2026-12-04)
-----------------------------------------------------------------
Korg's plugin has six banks the hardware never had, CARD1 ... CARD6, each with its own waves. Their PCM is in the
blob (word base 0x300000, 0x340000, 0x380000, 0x3C0000, 0x4C0000, 0x5C0000); the wave, zone and sample tables of
cards 1-3 are in the blob too, those of cards 4-6 in the DLL (the loader sub_1800D9CF0 sets them; CARDS below). The
records are the ROM's, the addresses counted from the card's base. Single-cycle waves (CARD3 32-65) lie at the
card's start, 2427 words a wave after 32 words. Their performances, patches and wave sequences are in the DLL's
.rdata with the factory banks, in the SysEx layout: 17 banks (RAM1 ... ROM11, CARD1 ... CARD6) of 50 x 181 bytes
(a bank every 9056), 35 x 426 (every 14912) and 8784 (every 8784).

In a card bank, an oscillator or a wave sequence that names the CARD bank (bank number 3) means that card, and a
wave number of 32 or more there is the card's wave (number - 32; the plugin keeps it below the card's count). A
sequence step whose wave's high byte has bit 6 set (0xC0) plays the card's wave too.

    CARDn.bin: header 64 bytes as WS.bin's, but "WSC1", the card number (1-6) in place of the u16 0 at 10 and
               u32 banks at, at 36 (no curves); then waves, zones, samples, PCM as in WS.bin (indexes and addresses
               the card's own), then the bank: 50 performances, 35 patches, the wave sequences (32744 bytes)

    ./wsrom.py --blob wsdatex.dec --engine WAVESTATION.dll [--list] [--cards]
"""
import argparse
import os
import struct
import sys

import numpy as np

RATE = 31250
ENGINE = "WAVESTATION.dll"
CURVES = ((0x180329D40, "<100f"), (0x1803294E0, "<256f"), (0x180329210, "<100H"), (0x180329FA0, "<100I"))
SC_BLOCK = 2427
SC_LEN = 512
BANKS = (("WS", 0x200000, 0x000000, 365), ("EX", 0x500000, 0x300000, 119))
# the plugin's cards: (tables in the blob "b" or the DLL "d", wave / zone / sample table, waves, first single-cycle
# wave, word base of the PCM) - sub_1800D9CF0's constants
CARDS = (("b", 0x672F7E, 0x672F8C, 0x672FF0, 1, 1, 0x300000),
         ("b", 0x6FF658, 0x6FF8F8, 0x6FFCCC, 48, 48, 0x340000),
         ("b", 0x77AF50, 0x77B2EC, 0x77B72E, 66, 32, 0x380000),
         ("d", 0x180322E90, 0x180323880, 0x180325D30, 16, 16, 0x3C0000),
         ("d", 0x180322F70, 0x180323D10, 0x180326390, 99, 66, 0x4C0000),
         ("d", 0x1803234E0, 0x1803252E0, 0x180328210, 66, 99, 0x5C0000))
CARD_FIRST = ("Piano", "Kit1 +", "Ghostie", "Metal Kids", "Pwm2Strings", "Koto 1")   # patch 0 of each card bank
PERF_AT, PATCH_AT, SEQ_AT = 2699056, 2853008, 3106512   # file offsets of the DLL's banks (RAM1)
PERF_EVERY, PATCH_EVERY, SEQ_EVERY = 9056, 14912, 8784


def le16(d, o):
    return d[o] | d[o + 1] << 8


def rdata(va):
    """file offset of a WAVESTATION.dll .rdata address"""
    return va - 0x180260BA0 + 0x25F3A0


def zone(z, pitch_word):
    """(top key, pitch of the sample in cents, fixed) of a 10-byte zone and its sample's pitch word"""
    pw = struct.unpack(">h", struct.pack("<H", pitch_word))[0]
    off = struct.unpack("b", z[4:5])[0] + int(round(pw * 100 / 128))
    if z[5] >= 128:
        return z[2], -off, 1
    return z[2], z[5] * 100 - off, 0


def read_bank(blob, hdr, base, nwaves):
    if blob[hdr:hdr + 4] != b"KORG":
        sys.exit("no KORG header at 0x%X" % hdr)
    v = struct.unpack_from("<12I", blob, hdr + 4)
    half = hdr - (hdr - base) % 0x200000      # the 1M-word half the header lies in
    addr = lambda w: half + 2 * (w & 0xFFFFF)
    tab, nw, first_sc = addr(v[3]), v[4] & 0xFFFF, v[4] >> 16
    zp, nz, sp = addr(v[7]), v[8], addr(v[9])
    if nw != nwaves:
        sys.exit("bank at 0x%X: %d waves, expected %d" % (hdr, nw, nwaves))
    waves = []
    for i in range(nw):
        t = tab + 14 * i
        waves.append((int.from_bytes(blob[t:t + 3], "little"), blob[t + 3], blob[t + 4:t + 14].decode("latin1")))
    zones = [blob[zp + 10 * i:zp + 10 * i + 10] for i in range(nz)]
    nsamp = max(le16(z, 0) for z in zones) + 1
    samples = []
    for i in range(nsamp):
        _, a, b, c = struct.unpack_from("<HIII", blob, sp + 14 * i)
        samples.append((a & 0x3FFFFF, b & 0x3FFFFF, c & 0x3FFFFF, (b >> 26) & 1, _))
    words = (tab - base) // 2                 # the PCM ends where the tables start
    pcm = np.frombuffer(blob[base:base + 2 * words], dtype="<i2")
    return waves, zones, samples, pcm, first_sc


def read_card(blob, dll, c):
    """card c (1-6) as read_bank returns a bank"""
    src, wt, zt, st, nw, first_sc, base = CARDS[c - 1]
    m, at = (blob, lambda x: x) if src == "b" else (dll, rdata)
    waves = []
    for i in range(nw):
        t = at(wt) + 14 * i
        kind = m[t + 2]
        if kind not in (0, 1) or (kind == 1 and i < first_sc):
            sys.exit("CARD%d wave %d: kind %d" % (c, i, kind))
        waves.append((le16(m, t) if kind == 0 else 0, m[t + 3] if kind == 0 else 0, m[t + 4:t + 14].decode("latin1")))
    nz = max((f + n for f, n, _ in waves), default=0)
    zones = [m[at(zt) + 10 * i:at(zt) + 10 * i + 10] for i in range(nz)]
    nsamp = max(le16(z, 0) for z in zones) + 1
    samples = []
    for i in range(nsamp):
        pw, a, b, e = struct.unpack_from("<HIII", m, at(st) + 14 * i)
        samples.append((a & 0xFFFFFF, b & 0xFFFFFF, e & 0xFFFFFF, (b >> 26) & 1, pw))
    words = max([e + 2 for _, _, e, _, _ in samples] + [32 + (nw - first_sc) * SC_BLOCK if nw > first_sc else 0])
    if 2 * (base + words) > len(blob):
        sys.exit("CARD%d: PCM past the blob" % c)
    pcm = np.frombuffer(blob[2 * base:2 * (base + words)], dtype="<i2")
    return waves, zones, samples, pcm, first_sc


def mip_tables(cycle):
    """band-limited copies of one cycle: lengths 512 ... 4, with the key ranges they serve"""
    spec = np.fft.rfft(cycle.astype(np.float64))
    spec[0] = 0.0                             # no DC
    out = []
    length = SC_LEN
    while length >= 4:
        h = length // 2 - 1                   # harmonics kept (the Nyquist bin is left out)
        s = np.zeros(length // 2 + 1, dtype=complex)
        s[1:h + 1] = spec[1:h + 1] * (length / SC_LEN)
        t = np.fft.irfft(s, length)
        f0 = RATE / length                    # the table plays its cycle once per period at the root
        root = 69.0 + 12.0 * np.log2(f0 / 440.0)
        top = int(np.floor(69.0 + 12.0 * np.log2(20000.0 / max(h, 1) / 440.0)))
        out.append((t, root, top))
        length //= 2
    return out


def curves(dll_path):
    """the "CRV1" block from Korg's WAVESTATION.dll (.rdata: file = VA - 0x180260BA0 + 0x25F3A0)"""
    d = open(dll_path, "rb").read()
    rec, fall, rate, lticks = (struct.unpack_from(f, d, va - 0x180260BA0 + 0x25F3A0) for va, f in CURVES)
    if abs(rec[0] - 1.0) > 1e-3 or abs(rec[2] - 0.5) > 1e-3 or fall[255] != 1.0 or rate[:2] != (25, 50) or lticks[:2] != (1, 2) or lticks[99] != 700:
        sys.exit("%s: the tables are not where they were (another plugin version?)" % dll_path)
    ticks = [1.0 / x for x in rec]
    return (b"CRV1" + struct.pack("<100f", *ticks) + struct.pack("<256f", *fall) + struct.pack("<100H", *rate)
            + struct.pack("<100H", *lticks))


def add_bank(name, bank, W, Z, S, P, words, sc_skip=0):
    """a bank (read_bank / read_card) into the lists of waves, zones, samples and PCM chunks; returns the PCM words"""
    waves, zones, samples, pcm, first_sc = bank
    s0, w0 = len(S), words
    for a, b, c, looped, _ in samples:
        if c >= len(pcm) or a > c or b > c:
            sys.exit("%s: sample outside the PCM" % name)
        S.append((a + w0, b + w0, c + w0, looped))
    P.append(pcm)
    words += len(pcm)
    peak = float(np.abs(pcm).max()) or 1.0
    for i, (fz, nz, wname) in enumerate(waves):
        if nz:
            z0 = len(Z)
            for z in zones[fz:fz + nz]:
                top, pitch, fixed = zone(z, samples[le16(z, 0)][4])
                Z.append((top, pitch, s0 + le16(z, 0), fixed))
            W.append((wname, 0, nz, z0))
            continue
        if i < first_sc:
            sys.exit("%s wave %d (%s): no zones but not single-cycle" % (name, i, wname))
        at = sc_skip + (i - first_sc) * SC_BLOCK
        cyc = pcm[at:at + SC_LEN].astype(np.float64)
        z0 = len(Z)
        tabs = mip_tables(cyc)
        for k, (t, root, top) in enumerate(tabs):
            t = np.clip(np.round(t / max(np.abs(t).max(), 1.0) * min(np.abs(cyc).max(), peak) * 0.999), -32768, 32767)
            start = words
            P.append(np.concatenate([t, t[:1]]).astype("<i2"))   # a copy of the first sample after the end
            words += len(t) + 1
            S.append((start, start, start + len(t), 1))
            Z.append((127 if k == len(tabs) - 1 else max(0, min(127, top)), int(round(root * 100)), len(S) - 1, 0))
        W.append((wname, 1, len(tabs), z0))
    return words


def tables(W, Z, S, extra):
    """header and tables of a WS.bin / CARDn.bin, PCM at the returned offset (extra: bytes before the PCM)"""
    w_at = 64
    z_at = w_at + 16 * len(W)
    s_at = z_at + 8 * len(Z)
    x_at = (s_at + 16 * len(S) + 15) & ~15
    p_at = (x_at + len(extra) + 15) & ~15
    out = bytearray(p_at)
    out[x_at:x_at + len(extra)] = extra
    for i, (n, kind, nz, z0) in enumerate(W):
        struct.pack_into("<10sBBHH", out, w_at + 16 * i, n.encode("latin1")[:10].ljust(10), kind, nz, z0, 0)
    for i, (top, pitch, s, fixed) in enumerate(Z):
        struct.pack_into("<BBhHH", out, z_at + 8 * i, top, fixed, pitch, s, 0)
    for i, (a, b, c, l) in enumerate(S):
        struct.pack_into("<IIIB3x", out, s_at + 16 * i, a, b, c, l)
    return out, (w_at, z_at, s_at, x_at, p_at)


def build_cards(blob_path, out_dir, engine=ENGINE, listing=False):
    blob = open(blob_path, "rb").read()
    dll = open(engine, "rb").read()
    for c in range(1, 7):
        name = PATCH_AT + (10 + c) * PATCH_EVERY
        if dll[name:name + len(CARD_FIRST[c - 1])].decode("latin1").replace("\x7f", " ") != CARD_FIRST[c - 1]:
            sys.exit("%s: CARD%d's bank is not where it was (another plugin version?)" % (engine, c))
        W, Z, S, P = [], [], [], []
        words = add_bank("CARD%d" % c, read_card(blob, dll, c), W, Z, S, P, 0, sc_skip=32)
        i = 10 + c
        bank = (dll[PERF_AT + i * PERF_EVERY:][:50 * 181] + dll[PATCH_AT + i * PATCH_EVERY:][:35 * 426]
                + dll[SEQ_AT + i * SEQ_EVERY:][:8784])
        out, (w_at, z_at, s_at, _, p_at) = tables(W, Z, S, b"")
        pcm = np.concatenate(P).astype("<i2").tobytes()
        b_at = (p_at + len(pcm) + 15) & ~15
        struct.pack_into("<4sHHHHII5I", out, 0, b"WSC1", len(W), len(Z), len(S), c, RATE, words, w_at, z_at, s_at,
                         p_at, b_at)
        path = os.path.join(out_dir, "CARD%d.bin" % c)
        with open(path, "wb") as f:
            f.write(out + pcm + b"\0" * (b_at - p_at - len(pcm)) + bank)
        print("%s: %d waves, %d zones, %d samples, %d PCM words (%.1f MB)" %
              (path, len(W), len(Z), len(S), words, (b_at + len(bank)) / 1e6))
        if listing:
            for k, (n, kind, nz, z0) in enumerate(W):
                print("  %3d %-10s %s %d zones" % (k + 32, n, "cycle" if kind else "multi", nz))


def build(blob_path, out_path, listing=False, engine=ENGINE):
    blob = open(blob_path, "rb").read()
    W, Z, S, P = [], [], [], []               # waves, zones, samples, PCM chunks
    words = 0
    for name, hdr, base, nwaves in BANKS:
        words = add_bank(name, read_bank(blob, hdr, base, nwaves), W, Z, S, P, words)
    if len(W) != 484:
        sys.exit("%d waves" % len(W))
    if listing:
        for i, (n, kind, nz, z0) in enumerate(W):
            print("%3d %-10s %s %d zones" % (i, n, "cycle" if kind else "multi", nz))
    out, (w_at, z_at, s_at, c_at, p_at) = tables(W, Z, S, curves(engine))
    struct.pack_into("<4sHHHHII6I", out, 0, b"WSR1", len(W), len(Z), len(S), 0, RATE, words, w_at, z_at, s_at, p_at, 484,
                     c_at)
    pcm = np.concatenate(P).astype("<i2").tobytes()
    os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)
    with open(out_path, "wb") as f:
        f.write(out + pcm)
    print("%s: %d waves, %d zones, %d samples, %d PCM words (%.1f MB)" %
          (out_path, len(W), len(Z), len(S), words, (len(out) + len(pcm)) / 1e6))


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--blob", required=True, help="wsdatex, decrypted (../korg)")
    ap.add_argument("-o", "--out", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "RomCard", "ROM", "WS", "WS.bin"))
    ap.add_argument("--engine", required=True, help="Korg's WAVESTATION.dll, for the envelope and LFO tables")
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--cards", action="store_true", help="also CARD1.bin ... CARD6.bin, next to the output")
    a = ap.parse_args()
    build(a.blob, a.out, a.list, a.engine)
    if a.cards:
        build_cards(a.blob, os.path.dirname(os.path.abspath(a.out)), a.engine, a.list)
