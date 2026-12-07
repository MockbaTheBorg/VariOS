#!/usr/bin/env python3
"""JV-80 rhythm sets: 61 key records of 44 bytes, for keys 36 (C2) to 96 (C7). A set has no name and no common part.

Parameters and ranges: JV-880 MIDI implementation ("Rhythm Note", 52 SysEx bytes). Bit positions: found on the
emulated JV-880 by writing one parameter at a time to the temporary rhythm set and reading it back from its memory
(2026-11-29). Signed parameters are two's complement (SysEx value - 64).

On a card the table is at the address in header word 0x90, the number of sets at 0x68. The JV-880 program ROM holds
one internal and two preset sets, each behind its bank of 64 patches.

    jvrhythm.py CARD...              check every set on the cards against the ranges ("internal" = the ROM sets)
    jvrhythm.py CARD --dump N        print set N (from 1)
"""
import argparse
import collections
import os
import struct
import sys

import jv80
import jvint

KEYS, KEY_SIZE = jv80.RHYTHM_KEYS, 44
SET_SIZE = KEYS * KEY_SIZE
FIRST_KEY = 36


def _build():
    """(name, bit, width, lowest, highest) in the order of the SysEx parameters"""
    out = [("wave_group", 0, 2, 0, 2), ("wave_number", 8, 8, 0, 254), ("tone_switch", 7, 1, 0, 1),
           ("source_key", 24, 7, 0, 127), ("mute_group", 16, 5, 0, 31), ("sustain", 23, 1, 0, 1),
           ("fine", 32, 8, -50, 50), ("random_pitch", 44, 4, 0, 15), ("bend_range", 48, 4, 0, 12),
           ("penv_velocity_level", 56, 8, -63, 63), ("penv_velocity_time", 40, 4, 0, 14),
           ("penv_depth", 64, 8, -12, 12)]

    def envelope(prefix, byte, signed):
        for i in range(1, 5):
            out.append((f"{prefix}_time{i}", byte * 8, 7, 0, 127))
            byte += 1
            out.append((f"{prefix}_level{i}", byte * 8, 8 if signed else 7, -63 if signed else 0,
                        63 if signed else 127))
            byte += 1

    envelope("penv", 9, True)
    out.extend([("filter_mode", 164, 2, 0, 2), ("cutoff", 136, 7, 0, 127), ("resonance", 144, 7, 0, 127),
                ("resonance_hard", 151, 1, 0, 1), ("tvf_velocity_level", 152, 8, -63, 63),
                ("tvf_velocity_time", 160, 4, 0, 14), ("tvf_depth", 168, 8, -63, 63)])
    envelope("tvf", 22, False)
    out.extend([("level", 240, 7, 0, 127), ("pan", 248, 8, 0, 128), ("tva_velocity_level", 256, 8, -63, 63),
                ("tva_velocity_time", 264, 4, 0, 14)])
    for i, byte in zip((1, 2, 3), (34, 36, 38)):
        out.append((f"tva_time{i}", byte * 8, 7, 0, 127))
        out.append((f"tva_level{i}", byte * 8 + 8, 7, 0, 127))
    out.extend([("tva_time4", 320, 7, 0, 127), ("dry_level", 328, 7, 0, 127), ("reverb_send", 336, 7, 0, 127),
                ("chorus_send", 344, 7, 0, 127), ("output", 4, 1, 0, 1)])
    return out


FIELDS = _build()


def parse_key(record):
    assert len(record) == KEY_SIZE
    bits = int.from_bytes(record, "little")
    out = {}
    for name, pos, width, lo, _ in FIELDS:
        v = bits >> pos & ((1 << width) - 1)
        out[name] = v - (1 << width) if lo < 0 and v >> (width - 1) else v
    return out


def card_sets(plain):
    """plain 8-bit card image with JV-80 patches -> [[61 key dicts]]"""
    count, = struct.unpack_from(">H", plain, 0x68)
    table, = struct.unpack_from(">I", plain, 0x90)
    if plain[0x53] != 2 or not count:
        return []
    if table + count * SET_SIZE > len(plain):
        raise ValueError("rhythm table beyond the card")
    return [[parse_key(plain[table + s * SET_SIZE + k * KEY_SIZE:][:KEY_SIZE]) for k in range(KEYS)]
            for s in range(count)]


def as_tone(key):
    """the tone that plays a key: what a rhythm key does not have is neutral"""
    tone = {name: max(lo, 0) for name, _, _, lo, _ in jv80.TONE}
    for name in tone:
        if name in key:
            tone[name] = key[name]
    for env in ("penv", "tvf", "tva"):                  # one time sense: for attack and release, by the strike
        tone[f"{env}_velocity_on"] = tone[f"{env}_velocity_off"] = key[f"{env}_velocity_time"]
    tone.update(velocity_high=127, pitch_keyfollow=12, cutoff_keyfollow=5, level_keyfollow=7, pan_keyfollow=7,
                penv_time_keyfollow=7, tvf_time_keyfollow=7, tva_time_keyfollow=7, lfo1_offset=2, lfo2_offset=2,
                volume_switch=1, hold_switch=1)
    return tone


def pack_set(name, keys):
    """-> struct mj_rset of mjpatch.h"""
    out = bytearray(name.encode("ascii", "replace").ljust(jv80.NAME_SIZE)[:jv80.NAME_SIZE])
    for key in keys:
        tone = as_tone(key)
        out += bytes(max(lo, min(hi, tone[n])) & 0xFF for n, _, _, lo, hi in jv80.TONE)
        out += bytes((key["source_key"], key["mute_group"], key["sustain"], min(key["bend_range"], 12)))
    return bytes(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("cards", nargs="+")
    ap.add_argument("--dump", type=int)
    args = ap.parse_args()
    sys.path.insert(0, jv80.ROMTOOLS)
    import cardextract

    bad = collections.defaultdict(list)
    total = on = 0
    seen = collections.defaultdict(collections.Counter)
    for path in args.cards:
        if path == "internal":
            plain = jvint.build(os.path.join(jv80.ROMTOOLS, "research/Roland-JV-880.zip"))
        else:
            plain = cardextract.load_sources(path)[0][1]
        sets = card_sets(plain)
        multis, = struct.unpack_from(">H", plain, 0x62)
        if args.dump is not None:
            for k, key in enumerate(sets[args.dump - 1]):
                if key["tone_switch"]:
                    print(FIRST_KEY + k, key)
            return 0
        for s, keys in enumerate(sets):
            total += 1
            for k, key in enumerate(keys):
                if not key["tone_switch"]:
                    continue
                on += 1
                where = f"{os.path.basename(path)[:14]} set {s + 1} key {FIRST_KEY + k}"
                for name, _, _, lo, hi in FIELDS:
                    seen[name][key[name]] += 1
                    if not lo <= key[name] <= hi:
                        bad[name].append((key[name], where))
                group = key["wave_group"]
                limit = jv80.INTERNAL_WAVES if group == 0 else multis
                if key["wave_number"] >= limit:
                    bad[f"wave beyond table, group {group}"].append((key["wave_number"], where))
    print(f"{total} rhythm sets, {on} keys switched on")
    for name in ("wave_group", "mute_group", "sustain", "bend_range", "filter_mode", "output"):
        print(f"{name}: {dict(sorted(seen[name].items()))}")
    for name, hits in bad.items():
        print(f"OUT OF RANGE {name}: {len(hits)}, e.g. {hits[:3]}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
