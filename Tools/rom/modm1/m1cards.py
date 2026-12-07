#!/usr/bin/env python3
"""The card banks of Korg's M1 software (Korg Legacy Collection M1) as Mod-M1 banks with their PCM cards.

    m1cards.py -o OUTDIR [--rom-out ROMDIR] --research FOLDER

For each card (card_list(): the MPC cards, the T-series sets, M1EX) writes OUTDIR/<card>.syx, its programs and
combinations converted by vst2syx.py, and, if they use card or EX multisounds,
ROMDIR/<card>.bin (default OUTDIR): the multisounds they use, in the M1R3
layout of m1rom.py (no drums, no kits or programs). The programs name them as card multisounds 0, 1, ... in
the order of first use (program byte 11 bit 4 / 6). Mod-M1 loads a bank's .bin (B:\\ROM\\M1\\) with the bank (B:\\SYX\\M1\\); its multisounds
are then the bank's card multisounds (100 and up), in place of the Plus+1 ones. The output holds Korg data: keep
it private.

Inputs, all in the research folder: data/m1ex_dec.bin (the plugin's PCM, decoded), data/engine/M1.dll (the
plugin's engine, cf64/KORG/Collection/M1.dll of the installer; once .tmp/engine_M1.dll), data/cards/PROG_401_all.bin,
COMB_400_all.bin and DRUM_402_all.bin (its banks, through vst2syx.py).

What the engine holds (found 2026-12-03, engine_M1.dll of M1 v2.4.1):
  At VA 0x180087F80 a switch on the card id (1-36; table of offsets at image + 0x88838) picks the multisound table,
  the zone table and the highest multisound number of a card. Id 1 is the internal EX set: multisounds 100-189 of
  the first table (the M1's 100, then the 90 EX ones), the number clamped to 89 and 100 added. Ids without a table
  play nothing.
  multisound 20 bytes: u32 first zone, u8 kind (2 DWGS), u8 zones, name[12], u16 0
  zone       24 bytes: u8 top key, 5, s8 cents, u8 root key, 8 bytes (zone bytes, not used), u32 start, u32 loop
             start (bit 26 looped), u32 end; word addresses in m1ex_dec.bin. The sample starts 8 words after
             "start", except in DWGS waves: their start lies inside the cycle, the loop is the cycle (as in rev19)
             (the M1's own 100 multisounds checked: keys, cents and loops as rev19, 466 of 469 zones; the
             PCM is the M1's with the DC offset taken out and some attacks faded in).
  program    (178 bytes, see vst2syx.py) byte 15 / 18: the card id of OSC1 / OSC2 (0 = the M1's own multisounds),
             byte 16 / 19 the multisound number. A drum program (mode 2) names a kit 0-3 in byte 16: one of the
             four kits of its card's kit group (kit_group()).

Drum kits and drum sounds (found 2026-12-04, M1.dll of the same build; the function at VA 0x180087700):
  kit        (data/cards/DRUM_402_all.bin, 143 kits of 1689 bytes, 4 per card: "MPC-03 Kit1" ...) name[12], then
             128 keys of 13 bytes, by note: u8 exclusive group, u8 card id, u16 BE sound + 1 (0 = none), u8 key,
             u8 2, u8 output (1 = the second effect path), u8 pan (0-100, 50 centre), s8 tune (in tenths of a
             semitone: the engine adds tune * 128 / 10 to a pitch of 128 a semitone), s8 decay, s8 level (gain
             1 + level * 330 / 32768, about 1 % a step), s8 cutoff (82 units a step), u8 0. A note without a sound
             plays the next key up that has one, pitched down by the difference.
  drum sound 28 bytes: name[12], u32 0, u32 start, u32 loop start (bit 26 looped), u32 end, word addresses in
             m1ex_dec.bin. The card id picks the table (DRUM_TABLES); a number past the table's end is clamped to
             its last sound. Card 0 is the M1's 44 drums in rev19's order, card 1 the M1EX's 41 after them.
  Each card gets its kit group's four kits (64 keys at most) and the drum sounds they use: card drums are drums
  45 and up, in place of the Plus+1's (the M1's own 1-44 stay). Not kept: the exclusive group, the output and
  the cutoff offset of a key.
"""
import argparse
import importlib.util
import os
import struct
import sys

import numpy as np

import m1rom

IMAGE = 0x180000000
DATA_DELTA = 0x2000                     # .data: file offset = VA - image - 0x2000
SWITCH = 0x87FBC                        # file offset of case "card 1"; the jump table follows from the image
JUMPS, NCARDS = 0x88838 - 0x1000 + 0x400, 36
CASE_END = 0x180088318
PRE = 8                                 # words before a sample's audio

# card id -> (drum table VA, first, count) from the switch at VA 0x180087700; other ids play card 0's table
DRUM_TABLES = {
    0: (0x18029C040, 0, 44), 1: (0x18029C040, 44, 41), 4: (0x18029C990, 0, 28), 9: (0x18029CCA0, 0, 12),
    0x0B: (0x18029CDF0, 0, 8), 0x0E: (0x18029CED0, 0, 14), 0x0F: (0x18029D060, 0, 20), 0x10: (0x18029D290, 0, 13),
    0x11: (0x18029D400, 0, 9), 0x15: (0x18029D500, 0, 411), 0x1A: (0x1802A0200, 0, 19), 0x1B: (0x1802A0420, 0, 57),
    0x1C: (0x1802A0A60, 0, 13), 0x1D: (0x1802A0BD0, 0, 50), 0x1E: (0x1802A1150, 0, 40), 0x1F: (0x1802A15B0, 0, 51),
    0x20: (0x1802A1B50, 0, 99), 0x21: (0x1802A2630, 0, 99), 0x22: (0x1802A3110, 0, 36), 0x23: (0x1802A3500, 0, 14),
    0x24: (0x1802A3690, 0, 48),
}
M1_DRUMS = 44
KIT, KIT_KEYS, KEY, CARD_KEYS = 1689, 128, 13, 64


def load_vst2syx(research):
    spec = importlib.util.spec_from_file_location("vst2syx", os.path.join(os.path.dirname(os.path.abspath(__file__)), "vst2syx.py"))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


class Engine:
    def __init__(self, dll, pcm):
        self.d, self.pcm = dll, pcm
        self.cards = self.read_switch()

    def file(self, va):
        return va - IMAGE - DATA_DELTA

    def read_switch(self):
        """card id -> (multis table VA, zones table VA, multisound count, first number): from the case code"""
        d, cards = self.d, {}
        text = lambda va: va - IMAGE - 0x1000 + 0x400      # noqa: E731
        for i in range(NCARDS):
            case = IMAGE + struct.unpack_from("<I", d, JUMPS + 4 * i)[0]
            a, end, multis, zones, top = text(case), text(case) + 0x40, None, None, 0
            while a < end:
                # lea r8 / rdx, [rip + x]: 4C 8D 05 / 48 8D 15; mov r10d, imm: 41 BA; jmp CASE_END: E9 / EB
                if d[a:a + 3] in (b"\x4c\x8d\x05", b"\x48\x8d\x15"):
                    va = case + (a - text(case)) + 7 + struct.unpack_from("<i", d, a + 3)[0]
                    if d[a + 1] == 0x8D and d[a] == 0x4C:
                        multis = va
                    else:
                        zones = va
                    a += 7
                elif d[a:a + 2] == b"\x41\xba":
                    top = struct.unpack_from("<I", d, a + 2)[0]
                    a += 6
                elif d[a] in (0xE9, 0xEB):
                    break
                else:
                    a += 1
            if multis and zones:
                cards[i + 1] = (multis, zones, (90, 100) if i == 0 else (top + 1, 0))
        return cards

    def multis(self, card):
        """[(name, kind, [(top, root, cents, (start, loop, end, looped), (level, cutoff))])], addresses in
        m1ex_dec.bin words"""
        mva, zva, (count, first) = self.cards[card]
        out = []
        for i in range(first, first + count):
            a = self.file(mva) + 20 * i
            z0, kind, nz = struct.unpack_from("<IBB", self.d, a)
            name = self.d[a + 6:a + 16].decode("ascii")
            zones = []
            for z in range(nz):
                b = self.file(zva) + 24 * (z0 + z)
                top, _, cents, root, lv, cf = struct.unpack_from("<BBbBbb", self.d, b)
                s, l, e = struct.unpack_from("<3I", self.d, b + 12)
                looped = (l >> 26) & 1
                s, l = min(s + (0 if kind == 2 else PRE), e), (l & 0xFFFFFF) if looped else e   # a few are shorter
                if not (l <= e and s <= e and min(s, l) >= PRE and (e + PRE) * 2 <= len(self.pcm)):
                    raise ValueError(f"card {card} multisound {i} {name!r} zone {z}: {s:#x} {l:#x} {e:#x}")
                zones.append((top, root, cents, (s, l, e, looped), (lv, cf)))
            out.append((name, kind, zones))
        return out

    def drum(self, card, n):
        """drum sound n of a card id's table: (start, loop, end, looped), words in m1ex_dec.bin"""
        va, first, _ = DRUM_TABLES[card]
        a = self.file(va) + 28 * (first + n)
        s, l, e = struct.unpack_from("<3I", self.d, a + 16)
        looped = (l >> 26) & 1
        s, l = min(s + PRE, e), (l & 0x3FFFFFF) if looped else e
        if not (l <= e and s <= e and min(s, l) >= PRE and (e + PRE) * 2 <= len(self.pcm)):
            raise ValueError(f"card {card} drum {n} {self.d[a:a + 12]!r}: {s:#x} {l:#x} {e:#x}")
        return s, l, e, looped


def drum_ref(card, sound):
    """a kit key's (card id, sound 0-based) as the engine resolves it: (card id of the table, sound)"""
    card = card if card in DRUM_TABLES else 0
    return card, min(sound, DRUM_TABLES[card][2] - 1)


def kit_group(title, kits):
    """the plugin kits (indices into DRUM_402) of a card file: its group of four by name, or None. The groups are
    named by the card code ("MPC-01" .. "MPC-016", "MPC-11" .. "MPC-13", "M1EX", "TSD-00" ..), the first word of the
    file name (MPC-0EX is "M1EX", TSD-00PI "TSD-00")."""
    n = {"MPC-0EX": "M1EX", "TSD-00PI": "TSD-00"}.get(title.split()[0], title.split()[0])
    names = [kits[i * KIT:i * KIT + 12].decode("latin1").split(" Kit")[0] for i in range(len(kits) // KIT)]
    return list(range(names.index(n), names.index(n) + 4)) if n in names else None    # a 4th may be "Init Drumkit"


def convert_kit(rec, drums):
    """a plugin kit -> 64 keys of 7 bytes (Mod-M1: sound, key, pan 0-10, tune, level, decay, 0); drums: the
    {(card, sound): number from 45} of the card, filled as keys need them"""
    keys = []
    for n in range(KIT_KEYS):
        k = rec[12 + n * KEY:12 + (n + 1) * KEY]
        snd = k[2] << 8 | k[3]
        if not snd:
            continue
        card, sound = drum_ref(k[1], snd - 1)
        if card == 0:
            number = sound + 1
        else:
            number = drums.setdefault((card, sound), M1_DRUMS + 1 + len(drums))
        pan = min(10, (k[7] & 0x7F) * 10 // 100 + (1 if (k[7] & 0x7F) * 10 % 100 >= 50 else 0))
        keys.append(bytes([number, k[4], pan, k[8], k[9], k[10], 0]))
    if len(keys) > CARD_KEYS:
        raise ValueError(f"kit {rec[:12]!r}: {len(keys)} keys, at most {CARD_KEYS}")
    return b"".join(keys) + bytes((CARD_KEYS - len(keys)) * 7)


def card_rom(engine, used, title, drums=(), kits=None):
    """the multisounds used, [(card, number)] in order, and the drum sounds, [(card, sound)] in order, with only
    their samples in the PCM: rom bytes"""
    multis, pcm, at, placed, tables = [], bytearray(), 0, {}, {}
    for c, n in used:
        if c not in tables:
            tables[c] = engine.multis(c)
        name, kind, zones = tables[c][n]
        out = []
        for top, root, cents, (s, l, e, looped), tone in zones:
            lo = min(s, l) - PRE            # a loop may start before the sample (DWGS, some PCM loops)
            if (lo, e) not in placed:       # each sample once, with 8 words around it for the reader
                placed[(lo, e)] = at - lo
                pcm += engine.pcm[lo * 2:(e + PRE) * 2]
                at += e + PRE - lo
            d = placed[(lo, e)]
            out.append((top, root, cents, (s + d, l + d, e + d, looped), tone))
        multis.append((name, kind, out))
    if len(multis) > 255 - 100:
        raise ValueError(f"{title}: {len(multis)} card multisounds, at most 155")
    ds = []
    for c, n in drums:
        s, l, e, looped = engine.drum(c, n)
        lo = min(s, l) - PRE
        if (lo, e) not in placed:
            placed[(lo, e)] = at - lo
            pcm += engine.pcm[lo * 2:(e + PRE) * 2]
            at += e + PRE - lo
        d = placed[(lo, e)]
        ds.append((s + d, l + d, e + d, looped))
    if len(ds) > 255 - M1_DRUMS:
        raise ValueError(f"{title}: {len(ds)} card drums, at most {255 - M1_DRUMS}")
    return m1rom.build((multis, ds), bytes(pcm), kits=kits, name=title[:16])


# the cards of Korg's M1 software, in its order, as (name, first program slot in PROG_401 / COMB_400, count): plugin
# bank b holds slots 100 b to 100 b + 99. Cards of 50 fill half a bank; the cards of 100 (MPC-01, the program cards
# MPC-11 to 13) are one file each, the program cards running over a bank's end. Their combinations name the card's
# programs 0-99 (checked 2026-12-04: Akira's first 50 combinations use programs 50-99).
MPC_CARDS = [("MPC-01 Memory Card", 200, 100), ("MPC-02 Synth 1", 300, 50), ("MPC-03 Drums 1", 350, 50),
             ("MPC-04 Orchestra 1", 400, 50), ("MPC-05 Piano", 450, 50), ("MPC-06 Fretted Insts 1", 500, 50),
             ("MPC-07 Synth 2", 550, 50), ("MPC-08 Percussion", 600, 50), ("MPC-09 Organ", 650, 50),
             ("MPC-10 Ethnic 1", 700, 50), ("MPC-011 Brass", 750, 50), ("MPC-012 Synth 3", 800, 50),
             ("MPC-013 Ethnic 2", 850, 50), ("MPC-014 Sound Effects", 900, 50), ("MPC-015 Drums 2", 950, 50),
             ("MPC-016 Environment", 1000, 50), ("MPC-11 Akira", 1050, 100), ("MPC-12 World Omnibus", 1150, 100),
             ("MPC-13 Bunmay", 1250, 100)]
TSD_CARDS = ["TSD-00PI T1 Presets", "TSD-01 Synth", "TSD-02 Drums", "TSD-03 Combination 1", "TSD-04 Combination 2",
             "TSD-05 Combination 3", "TSD-06 Fretted Insts", "TSD-07 Ethnic", "TSD-08 Sound Effects",
             "TSD-09 Environment", "TSD-10 Voice"]


def card_list():
    """(file name, first slot, count), the names checked 2026-12-04 by the combination 00 of each card as the plugin
    shows it. Slots 100-199 are MPC-0EX, the M1EX set; 2400-3499 the T-series sets (TSD_CARDS), 50 programs each
    (the rest repeats the M1's). Left out: bank 0 (MPC-00P, the M1's own, made by `make rom`), slots 1350-1399 (KLC
    Presets, another record layout) and bank 35 (bank 1 again)."""
    return ([("MPC-0EX M1EX Presets", 100, 100)] + MPC_CARDS
            + [(name, 2400 + 100 * k, 50) for k, name in enumerate(TSD_CARDS)])


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("-o", "--out", required=True)
    ap.add_argument("--rom-out", help="folder for the cards' .bin files (default: the -o folder)")
    ap.add_argument("--research", required=True, help="folder with the plugin's files (README.md)")
    a = ap.parse_args()
    r = a.research
    v = load_vst2syx(r)
    for name in ("data/engine/M1.dll", ".tmp/setup/cf64/KORG/Collection/M1.dll", ".tmp/engine_M1.dll"):
        if os.path.exists(os.path.join(r, name)):
            break
    with open(os.path.join(r, name), "rb") as f:
        dll = f.read()
    with open(os.path.join(r, "data", "m1ex_dec.bin"), "rb") as f:
        engine = Engine(dll, f.read())
    with open(os.path.join(r, "data", "cards", "PROG_401_all.bin"), "rb") as f:
        progs = f.read()
    with open(os.path.join(r, "data", "cards", "COMB_400_all.bin"), "rb") as f:
        combs = f.read()
    with open(os.path.join(r, "data", "cards", "DRUM_402_all.bin"), "rb") as f:
        kits = f.read()
    rom_dir = a.rom_out or a.out
    os.makedirs(a.out, exist_ok=True)
    os.makedirs(rom_dir, exist_ok=True)
    for title, at, count in card_list():
        recs = [np.frombuffer(progs[(at + i) * 178:][:178], dtype=np.uint8) for i in range(count)]
        junk = [v.prog_is_junk(x) for x in recs]
        if count - sum(junk) < 10:                          # bank 13's second half: leftovers, no card
            print(f"{title}: {count - sum(junk)} programs, left out")
            continue
        oscs = []                                           # (program, card at, multi at, hw multi, bit)
        for i, (x, j) in enumerate(zip(recs, junk)):
            if j or x[13] == 2:                             # drums: a kit, no multisound
                continue
            oscs.append((i, 15, 16, 12, 0x10))
            if x[13] == 1:
                oscs.append((i, 18, 19, 14, 0x40))
        unknown, used = set(), {}                           # (card, multisound) -> number on the bank's card
        for i, ca, ma, _, _ in oscs:
            c = int(recs[i][ca])
            if c and c not in engine.cards:
                unknown.add(c)
            elif c:
                used.setdefault((c, min(int(recs[i][ma]), engine.cards[c][2][0] - 1)), len(used))
        group, drums, kit_bytes = kit_group(title, kits), {}, None
        if group:                                           # the card's four kits, and the drum sounds they use
            kit_bytes = b"".join(convert_kit(kits[k * KIT:(k + 1) * KIT], drums) for k in group)
        rom_path = os.path.join(rom_dir, title + ".bin")
        if used or group:
            with open(rom_path, "wb") as f:
                f.write(card_rom(engine, sorted(used, key=used.get), title, sorted(drums, key=drums.get), kit_bytes))
        elif os.path.exists(rom_path):
            os.remove(rom_path)
        p = [bytearray(v.INIT_PROG if j else v.vst_program(x)) for x, j in zip(recs, junk)]
        for i, ca, ma, hm, bit in oscs:
            c = int(recs[i][ca])
            if c in engine.cards:
                p[i][hm] = used[(c, min(int(recs[i][ma]), engine.cards[c][2][0] - 1))]
                p[i][11] |= bit
        body = v.syx(0x4C, b"".join(p))
        c, ncombis = bytearray(), 0
        for i in range(count):                              # timbres name the card's own programs, 0-99
            x = np.frombuffer(combs[(at + i) * 206:][:206], dtype=np.uint8)
            if v.combi_is_junk(x):
                c += v.INIT_COMBI
            else:
                c += v.vst_combi(x)
                ncombis += 1
        if ncombis:
            body += v.syx(0x4D, bytes(c))
        with open(os.path.join(a.out, title + ".syx"), "wb") as f:
            f.write(body)
        size = os.path.getsize(rom_path) if used or group else 0
        cards = sorted(set(c for c, _ in used))
        print(f"{title}: {count - sum(junk)} programs, {ncombis} combinations, card ids {cards or '-'}"
              f"{f' (no table: {sorted(unknown)})' if unknown else ''}"
              f"{f', {len(used)} multisounds' if used else ''}"
              f"{f', kits {group[0]}-{group[-1]} with {len(drums)} card drums' if group else ''}"
              f"{f', {size / 1048576:.1f} MB' if size else ''}")


if __name__ == "__main__":
    sys.exit(main())
