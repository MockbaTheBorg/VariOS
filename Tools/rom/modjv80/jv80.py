#!/usr/bin/env python3
"""JV-80 patch records (362 bytes: 26 common + 4 tones of 84) on SR-JV80 / SO cards.

Parameter names and ranges: JV-80 / JV-880 SysEx order, as listed by the Edisyn editor. Bit positions: the
packing in PythonBlue/SRJV Import80.py. Signed parameters are stored as two's complement (SysEx value - 64).

Corrected from the bits actually used on the cards (inferred, not yet compared with a JV-80):
FXM depth and switch are in tone byte 2 (not byte 0); chorus output is bit 7 of the chorus level byte;
LFO fade polarity is bit 7 of the LFO form byte; tone delay mode is bits 4-5 of tone byte 71.
LFO pitch depths reach +-63 on the cards (Edisyn limits them to +-60).

    jv80.py CARD...                  check every patch on the cards against the ranges
    jv80.py CARD --dump N            print patch N
    jv80.py --header mjpatch.h       write the C patch structures that jvcard.py files hold
"""
import argparse
import collections
import os
import struct
import sys

ROMTOOLS = os.environ.get("ROMTOOLS", os.path.dirname(os.path.abspath(__file__)))

PATCH_SIZE, COMMON_SIZE, TONE_SIZE, NAME_SIZE = 362, 26, 84, 12
RHYTHM_KEYS = 61                # keys 36 to 96 of a rhythm set (jvrhythm.py)
INTERNAL_WAVES = 129


def _fields(spec):
    """'name width lo hi' in record order, LSB first; '- width' is padding; lo < 0 means signed."""
    out, pos = [], 0
    for item in spec.split(","):
        part = item.split()
        width = int(part[1])
        if part[0] != "-":
            out.append((part[0], pos, width, int(part[2]), int(part[3])))
        pos += width
    return out, pos


def _mods(prefix):
    dests = ",".join(f"{prefix}_dest{i} 4 0 12" for i in range(1, 5))
    senses = ",".join(f"{prefix}_sense{i} 8 -63 63" for i in range(1, 5))
    return f"{dests},{senses}"


def _lfo(n):
    return (f"lfo{n}_form 3 0 5,lfo{n}_offset 3 0 4,lfo{n}_sync 1 0 1,lfo{n}_fade_out 1 0 1,lfo{n}_rate 7 0 127,- 1,"
            f"lfo{n}_delay 8 0 128,lfo{n}_fade_time 7 0 127,- 1")


def _env(prefix, levels):
    return ",".join(f"{prefix}_time{i} 8 0 127,{prefix}_level{i} 8 {levels}" for i in range(1, 5))


COMMON, _common_bits = _fields(
    "reverb_type 3 0 7,chorus_type 2 0 2,- 2,velocity_switch 1 0 1,reverb_level 8 0 127,reverb_time 8 0 127,"
    "reverb_feedback 8 0 127,chorus_level 7 0 127,chorus_output 1 0 1,chorus_depth 8 0 127,"
    "chorus_rate 8 0 127,chorus_feedback 8 0 127,analog_feel 8 0 127,patch_level 8 0 127,patch_pan 8 0 127,"
    "bend_down 8 -48 0,bend_up 4 0 12,porta_type 1 0 1,porta_mode 1 0 1,porta_switch 1 0 1,key_assign 1 0 1,"
    "porta_time 7 0 127,solo_legato 1 0 1")

TONE, _tone_bits = _fields(",".join((
    "wave_group 2 0 2,- 5,tone_switch 1 0 1,wave_number 8 0 254,fxm_depth 4 0 15,- 3,fxm_switch 1 0 1",
    "velocity_low 8 0 127,velocity_high 8 0 127",
    _mods("mod"), _mods("aftertouch"), _mods("expression"),
    _lfo(1), _lfo(2),
    "lfo1_pitch 8 -63 63,lfo1_tvf 8 -63 63,lfo1_tva 8 -63 63",
    "lfo2_pitch 8 -63 63,lfo2_tvf 8 -63 63,lfo2_tva 8 -63 63",
    "coarse 8 -48 48,fine 8 -50 50,random_pitch 4 0 15,pan_keyfollow 4 0 14,pitch_keyfollow 4 0 15",
    "penv_time_keyfollow 4 0 14,penv_velocity_level 8 -63 63,penv_velocity_on 4 0 14,penv_velocity_off 4 0 14",
    "penv_depth 8 -12 12", _env("penv", "-63 63"),
    "cutoff 8 0 127,resonance 7 0 127,resonance_hard 1 0 1,cutoff_keyfollow 4 0 15,tvf_time_keyfollow 4 0 14",
    "tvf_curve 3 0 6,filter_mode 2 0 2,- 3,tvf_velocity_level 8 -63 63,tvf_velocity_on 4 0 14",
    "tvf_velocity_off 4 0 14,tvf_depth 7 -63 63,- 1", _env("tvf", "0 127"),
    "level 8 0 127,pan 8 0 128,delay_time 8 0 128,level_keyfollow 4 0 14,tva_time_keyfollow 4 0 14",
    "tva_curve 3 0 6,- 1,delay_mode 2 0 2,volume_switch 1 0 1,hold_switch 1 0 1,tva_velocity_level 8 -63 63",
    "tva_velocity_on 4 0 14,tva_velocity_off 4 0 14",
    "tva_time1 8 0 127,tva_level1 8 0 127,tva_time2 8 0 127,tva_level2 8 0 127,tva_time3 8 0 127",
    "tva_level3 8 0 127,tva_time4 8 0 127,dry_level 8 0 127,reverb_send 8 0 127,chorus_send 8 0 127")))

assert NAME_SIZE * 8 + _common_bits == COMMON_SIZE * 8 and _tone_bits == TONE_SIZE * 8


def _unpack(data, fields):
    bits = int.from_bytes(data, "little")
    out = {}
    for name, pos, width, lo, _ in fields:
        v = bits >> pos & ((1 << width) - 1)
        out[name] = v - (1 << width) if lo < 0 and v >> (width - 1) else v
    return out


def parse_patch(record):
    """-> {'name', common parameters..., 'tones': [4 x {parameters}]}"""
    assert len(record) == PATCH_SIZE
    patch = {"name": record[:NAME_SIZE].decode("ascii", "replace").rstrip()}
    patch.update(_unpack(record[NAME_SIZE:COMMON_SIZE], COMMON))
    patch["tones"] = [_unpack(record[COMMON_SIZE + TONE_SIZE * t:][:TONE_SIZE], TONE) for t in range(4)]
    return patch


def pack_patch(patch):
    """-> the patch as stored in a .mj file: name, then one byte per parameter in the order of mjpatch.h"""
    out = bytearray(patch["name"].encode("ascii", "replace").ljust(NAME_SIZE)[:NAME_SIZE])
    for fields, values in [(COMMON, patch)] + [(TONE, t) for t in patch["tones"]]:
        for name, _, _, lo, hi in fields:
            out.append(max(lo, min(hi, values[name])) & 0xFF)
    return bytes(out)


def c_header():
    def struct_of(name, fields):
        body = "".join(f"    {'int8_t' if lo < 0 else 'uint8_t'} {n};\n" for n, _, _, lo, _ in fields)
        return f"struct {name} {{\n{body}}};\n"
    rkey = len(TONE) + 4
    return ("/* Generated by jv80.py --header: do not edit. One byte per JV-80 patch parameter. */\n"
            "#ifndef MJPATCH_H\n#define MJPATCH_H\n#include <stdint.h>\n\n"
            + struct_of("mj_common", COMMON) + "\n" + struct_of("mj_tone", TONE) +
            f"\nstruct mj_patch {{\n    char name[{NAME_SIZE}];\n    struct mj_common c;\n    struct mj_tone t[4];\n}};\n"
            f"#define MJ_PATCH_SIZE {NAME_SIZE + len(COMMON) + 4 * len(TONE)}\n\n"
            "/* a rhythm set: what each key plays, as a tone, and what only a rhythm key has */\n"
            "struct mj_rkey {\n    struct mj_tone t;\n    uint8_t source_key;\n    uint8_t mute_group;\n"
            "    uint8_t sustain;\n    uint8_t bend_range;\n};\n"
            f"#define MJ_RHYTHM_KEYS {RHYTHM_KEYS}\n"
            f"struct mj_rset {{\n    char name[{NAME_SIZE}];\n    struct mj_rkey key[MJ_RHYTHM_KEYS];\n}};\n"
            f"#define MJ_RSET_SIZE {NAME_SIZE + RHYTHM_KEYS * rkey}\n#endif\n")


def load_card(path):
    """-> (patch records, number of multisamples) of an 8-bit card; no records unless its model is JV-80."""
    sys.path.insert(0, ROMTOOLS)
    import cardextract

    plain = cardextract.load_sources(path)[0][1]
    count, = struct.unpack(">H", plain[0x66:0x68])
    table, = struct.unpack(">I", plain[0x8C:0x90])
    multis, = struct.unpack(">H", plain[0x62:0x64])
    if plain[0x53] != 2:
        return [], multis
    return [bytes(plain[table + PATCH_SIZE * i:][:PATCH_SIZE]) for i in range(count)], multis


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("cards", nargs="*")
    ap.add_argument("--header", help="write the C header and exit")
    ap.add_argument("--dump", type=int, help="print this patch of the first card")
    args = ap.parse_args()
    if args.header:
        with open(args.header, "w") as f:
            f.write(c_header())
        return 0
    if not args.cards:
        ap.error("no card given")
    if args.dump is not None:
        patch = parse_patch(load_card(args.cards[0])[0][args.dump])
        for key, value in patch.items():
            if key != "tones":
                print(f"{key} = {value}")
        for key in patch["tones"][0]:
            print(f"{key:22s}" + "".join(f"{t[key]:6d}" for t in patch["tones"]))
        return 0
    bad = collections.defaultdict(list)
    total, tones, groups, seen = 0, 0, collections.Counter(), collections.defaultdict(set)
    for path in args.cards:
        records, multis = load_card(path)
        for i, record in enumerate(records):
            patch = parse_patch(record)
            total += 1
            where = f"{os.path.basename(path)[:14]} #{i} {patch['name']}"
            used = set()
            for fields, values in [(COMMON, patch)] + [(TONE, t) for t in patch["tones"] if t["tone_switch"]]:
                for name, _, _, lo, hi in fields:
                    seen[name].add(values[name])
                    if not lo <= values[name] <= hi:
                        bad[name].append((values[name], where))
                if fields is TONE:
                    tones += 1
                    used.add(values["wave_group"])
                    groups[values["wave_group"]] += 1
                    if values["wave_group"] == 0 and values["wave_number"] >= INTERNAL_WAVES:
                        bad["internal wave beyond table"].append((values["wave_number"], where))
                    if values["wave_group"] == 1 and values["wave_number"] >= multis:
                        bad["expansion wave beyond table"].append((values["wave_number"], where))
            groups["patches using internal waves"] += 0 in used
            groups["patches without internal waves"] += 0 not in used
    print(f"{total} patches, {tones} tones switched on")
    print("tones by wave group (0 internal, 1 expansion, 2 PCM):", {k: groups[k] for k in (0, 1, 2)})
    for k in ("patches using internal waves", "patches without internal waves"):
        print(f"{k}: {groups[k]}")
    for name, hits in bad.items():
        print(f"OUT OF RANGE {name}: {len(hits)}, e.g. {hits[:3]}")
    print("parameters with one value only:", {n: min(v) for n, v in seen.items() if len(v) == 1 and n != "tone_switch"})
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
