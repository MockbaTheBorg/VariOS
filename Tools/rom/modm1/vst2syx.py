#!/usr/bin/env python3
"""Convert Korg Legacy M1 VST banks (PROG_401_all.bin / COMB_400_all.bin) into
hardware-format M1 SysEx bank files for Mod-M1 (B:\\SYX\\M1\\*.SYX).

Maps reverse-engineered 2026-12-03 by correlating the double-encoded factory
bank (M1PRELD.SYX vs PROG/COMB resource bank 00); programs reconstruct
byte-exact, combis byte-exact modulo name padding and factory revision.
Effects bytes are converted too but the user plays FX on external VariOS MFX.

VST drum kits (13-byte keys, kits 4..142) are NOT converted: hardware programs
can only reference RAM kits 0..3, which already ship in M1PRELD.SYX.
"""
import numpy as np
import os
import sys

PROG = "data/cards/PROG_401_all.bin"       # in the folder it is run from
COMB = "data/cards/COMB_400_all.bin"
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "RomCard", "SYX", "M1")

# ---- program map: hardware offset -> VST offset (both absolute in record) ----
PROG_MAP = {
    10: 13, 12: 16, 13: 17, 14: 19, 15: 20, 16: 21, 17: 22, 18: 23,
    20: 25, 21: 26, 22: 27, 23: 31, 24: 32, 25: 33, 26: 34, 27: 35,
    28: 46, 29: 47, 30: 48, 31: 50, 32: 51, 33: 52, 34: 53, 35: 54,
    36: 55, 37: 56, 38: 59, 39: 60, 40: 61, 41: 61, 42: 63, 43: 64,
    44: 65, 45: 66, 46: 67, 47: 68, 48: 69, 49: 70, 50: 71, 51: 72,
    52: 73, 53: 74, 54: 75, 55: 76, 56: 77, 57: 78, 58: 79, 59: 80,
    60: 81, 61: 82, 62: 83, 63: 84, 64: 85, 65: 86, 66: 87, 67: 88,
    68: 89, 69: 90, 70: 91, 71: 92, 72: 94, 73: 95, 74: 96, 75: 97,
    76: 98, 77: 99, 78: 100, 79: 101, 80: 102, 81: 103, 82: 104,
    83: 105, 84: 106, 85: 107, 86: 108, 87: 109, 88: 110, 89: 111,
    90: 112, 91: 113, 92: 114, 93: 115, 94: 116, 95: 117, 96: 118,
    97: 119, 98: 120, 99: 121, 100: 122, 101: 123, 102: 124, 103: 125,
    104: 126, 105: 127, 106: 128, 107: 129, 108: 130, 109: 131,
    110: 132, 111: 133, 112: 135, 113: 136, 114: 137, 115: 138,
    116: 139, 117: 140, 118: 141, 119: 142, 120: 143, 121: 144,
    122: 145, 123: 146, 124: 147, 125: 148, 126: 149, 127: 150,
    128: 151, 129: 152, 130: 153, 131: 154, 132: 155, 133: 156,
    134: 157, 135: 158, 136: 159, 137: 160, 138: 161, 139: 162,
    140: 163, 141: 164, 142: 165,
}
# specials: 11 = (K14&3)|(flag<<5), 19 = K24+flag*28, 44 = K65&0x7F, flag = K162 bit6

COMB_TREL = [0, 1, 2, 3, None, 7, 8, 9, 10, 11, 12]   # timbre j -> VST base+rel (base 43+19t)
PAN_TAB = {0: 0, 20: 1, 30: 2, 37: 3, 44: 4, 50: 5, 56: 6, 63: 7}

BANKS = {
    0: "00 Universe", 1: "01 One World", 2: "02 Stringsaw", 3: "03 Bell Wave",
    4: "04 Bassoon", 5: "05 Rocklead", 6: "06 Anvil 1", 7: "07 Dumbek Art",
    8: "08 Orient", 9: "09 FoggyRain", 10: "10 ShinjukuC6", 11: "11 Prayer 2",
    12: "12 I Saw Time", 13: "13 Card Bank", 24: "24 Aeroglide", 25: "25 Fantasy",
    26: "26 Natural DR", 27: "27 Synth Pad", 28: "28 BrassHorns", 29: "29 Air Vox",
    30: "30 HeavySteel", 31: "31 Bouzouki", 32: "32 Press", 33: "33 Shinjuku",
    34: "34 Hoodoos", 35: "35 M1EX",
}
SKIP = {14, 15, 16, 17, 18, 19, 20, 21, 22, 23,   # index/aux tables, not banks
        36, 37, 38, 39, 40, 41, 42, 43, 44, 45}   # near-duplicates of bank 01


def pack_msbfirst(data: bytes) -> bytes:
    out = bytearray()
    for i in range(0, len(data), 7):
        g = data[i:i + 7]
        msb = 0
        for k, b in enumerate(g):
            msb |= (b & 0x80) >> (7 - k)
        out.append(msb)
        out.extend(b & 0x7F for b in g)
    return bytes(out)


def prog_is_junk(rec) -> bool:
    """VST junk filler (index tables) hides inside some banks: garbage name,
    no VST-extra high bytes, or an impossible mode byte."""
    return int((rec[10:] > 0x7F).sum()) == 0 or rec[13] not in (0, 1, 2)


def combi_is_junk(rec) -> bool:
    t = bytes(rec[:10]).rstrip(b' ')
    named = bool(t) and all(0x20 <= c <= 0x7F for c in t)
    return (rec[47] not in (1, 2)) or not named


INIT_PROG = bytearray(143)
INIT_PROG[:4] = b"INIT"
INIT_COMBI = bytearray(124)
INIT_COMBI[:4] = b"INIT"
for _t in range(8):                       # all timbres off (T_CHANNEL bit 4)
    INIT_COMBI[36 + 11 * _t + 10] = 0x10


def vst_program(rec):
    """178-byte VST program record -> 143-byte hardware record."""
    rec = bytes(rec)
    out = bytearray(143)
    out[:10] = rec[:10]
    for hw, k in PROG_MAP.items():
        out[hw] = rec[k]
    flag = (rec[162] >> 6) & 1
    out[11] = (rec[14] & 3) | (flag << 5)
    out[19] = (int(rec[24]) + flag * 28) & 0xFF
    out[44] = rec[65] & 0x7F
    return bytes(out)


def vst_combi(rec):
    """206-byte VST combi record -> 124-byte hardware record."""
    rec = bytes(rec)
    out = bytearray(124)
    out[:10] = rec[:10]
    out[11:17] = rec[13:19]                  # FX 0..5
    out[17] = rec[19] & 0x7F                 # FX 6,7 (VST keeps bit7 as a flag)
    out[18] = rec[20] & 0x7F
    out[19:36] = rec[21:38]                  # FX 8..24
    for t in range(8):
        b = 43 + 19 * t
        hw = 36 + 11 * t
        out[hw + 0] = rec[b + 0]             # prog
        out[hw + 1] = rec[b + 1]             # level
        out[hw + 2] = rec[b + 2]             # transpose
        out[hw + 3] = rec[b + 3]             # detune
        a, f, v = rec[b + 4], rec[b + 5], rec[b + 6]
        if a == 2:
            out[hw + 4] = 12 if v == 50 else (13 if v == 100 else 12)
        else:
            out[hw + 4] = PAN_TAB.get(v, 5) + (128 if f == 2 else 0)
        out[hw + 5] = rec[b + 7]             # key top
        out[hw + 6] = rec[b + 8]             # key bottom
        out[hw + 7] = rec[b + 9]             # vel top
        out[hw + 8] = rec[b + 10]            # vel bottom
        out[hw + 9] = rec[b + 11]            # flags
        out[hw + 10] = rec[b + 12]           # channel
    # type: 4 if any timbre >= 2 active, else split/layer
    act = [t for t in range(8)
           if not (rec[43 + 19 * t] == 0 and rec[44 + 19 * t] == 99 and rec[43 + 19 * t + 9] == 0)]
    keysplit = any(rec[43 + 19 * t + 7] != 127 or rec[43 + 19 * t + 8] != 0 for t in act)
    out[10] = 4 if any(t >= 2 for t in act) else (2 if keysplit else 1)
    return bytes(out)


def syx(function, data):
    return bytes([0xF0, 0x42, 0x30, 0x19, function]) + pack_msbfirst(data) + b"\xF7"


def main():
    progs = np.fromfile(PROG, dtype=np.uint8)
    assert progs.size == 4600 * 178, progs.size
    comb = np.fromfile(COMB, dtype=np.uint8)
    assert comb.size == 6129 * 206 + 26, comb.size
    progs = progs.reshape(4600, 178)
    comb = comb[:4600 * 206].reshape(4600, 206)   # banks 0..45; the rest is VST-internal junk
    os.makedirs(OUT, exist_ok=True)
    for bank, title in sorted(BANKS.items()):
        body = bytearray()
        p = bytearray(100 * 143)
        c = bytearray(100 * 124)
        ncombis = 0
        for i in range(100):
            src = progs[bank * 100 + i]
            p[i * 143:(i + 1) * 143] = (INIT_PROG if prog_is_junk(src)
                                        else vst_program(src))
            src = comb[bank * 100 + i]
            if combi_is_junk(src):
                c[i * 124:(i + 1) * 124] = INIT_COMBI
            else:
                c[i * 124:(i + 1) * 124] = vst_combi(src)
                ncombis += 1
        body += syx(0x4C, bytes(p))          # all programs
        if ncombis:
            body += syx(0x4D, bytes(c))      # all combinations (cards 24-45 have none)
        path = os.path.join(OUT, title + ".SYX")
        with open(path, "wb") as f:
            f.write(body)
        print(f"{title}: {len(body)} bytes -> {path}")


if __name__ == "__main__":
    sys.exit(main())
