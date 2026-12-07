#!/usr/bin/env python3
# Extracts multisamples ("instruments") from a Roland wave-card image to WAV files. Inputs:
#   - SR-JV80 / SO-PCM1 / SO-JD80 (8-bit) and SRX (16-bit) raw dumps, as read from the chip or as
#     made by vst3_rescramble_rom.py (bit/address-scrambled, "Roland" magic)
#   - plain (already descrambled) images without the magic
#   - Roland Cloud VST3 plugins (JV-1080, SRX cards, XV-5080...): the wave ROMs are read straight
#     from the PE resources (.rsrc/<lang>/WROM/<NAME>, unscrambled) with 7z. A plugin can hold
#     several (e.g. INTERNALA, SRX, SRX2): --list shows them all, pick one with --resource.
#
# Each sample is written as a 24-bit mono WAV with a "smpl" chunk holding the root key, the fine
# tune and the loop (forward or ping-pong; none for one-shots). Samples the card plays in reverse
# (loop type 4/5/6) are written reversed, as they sound. A multisamples.json next to the WAVs keeps
# each multisample's zone map (high key -> file) and the raw sample-table values.
#
# Usage:
#   python3 cardextract.py CARD.bin --list
#   python3 cardextract.py CARD.bin --ms "808*" --ms "909 Dry SD1" -o OUTDIR
#   python3 cardextract.py CARD.bin --all -o OUTDIR [--first-zone]
#   python3 cardextract.py PLUGIN.vst3 --list
#   python3 cardextract.py PLUGIN.vst3 --resource SRX2 --ms "Kick*" -o OUTDIR
# --ms takes a name (case-insensitive, shell wildcards allowed) or a multisample number.
#
# Header/table parsing comes from jvjddump.py; descrambling and DPCM decoding are vectorised
# with numpy here so whole 32 MB SRX images take seconds.
import argparse
import fnmatch
import io
import json
import os
import re
import struct
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from jvjddump import (determine_rom_type, read_header, read_sample_table, read_multisamples_table,
                      BLOCK_SIZE)
from vst3_rescramble_rom import (vec_descramble_addr8, vec_descramble_addr16,
                                 vec_descramble_data8, vec_descramble_data16)

REVERSE_TYPES = (4, 5, 6)
NOTE_NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]


def note_name(n):
    return f"{NOTE_NAMES[n % 12]}{n // 12 - 1}"


# Tables for wave ROMs that carry none themselves (the XV-3080 internal ROM "INTERNALA" in Roland
# Cloud plugins): label -> (header, samples, multisamples), filled by find_xv_tables().
EXTERNAL_TABLES = {}
XV_LOOP_TYPES = {0: 0, 1: 1, 2: 2, 3: 6}   # bits 5-6 of the flags byte -> card loop type


def pe_sections(pe):
    off = struct.unpack("<I", pe[0x3C:0x40])[0]
    n = struct.unpack("<H", pe[off + 6:off + 8])[0]
    opt = struct.unpack("<H", pe[off + 20:off + 22])[0]
    base = struct.unpack("<Q", pe[off + 24 + 24:off + 24 + 32])[0]
    secs = {}
    for i in range(n):
        o = off + 24 + opt + 40 * i
        name = pe[o:o + 8].rstrip(b"\0").decode("ascii", "replace")
        vsize, va, rsize, raw = struct.unpack("<IIII", pe[o + 8:o + 24])
        secs[name] = (va, raw, rsize)
    return base, secs


def find_xv_tables(pe, rom_size):
    """Find the XV-3080 internal wave tables compiled into a Roland Cloud plugin's .rdata
    (identical in every SRX plugin, JV-1080 and XV-5080 plugins):
      - sample table: array of 24-byte little-endian structs
        {u8 volume, u8 flags (bits 5-6 loop type), u8 root key, u8 ?, u8 2, u8 ?,
         u16 fine tune, u16 loop fine tune, u16 rate/100, u32 start, u32 loop, u32 end}
      - multisample index: runs of {u64 pointer, u32 record length, u32 0}; each record is a
        12-char name, 4 bytes, then (u8 high key, u8 0, u16 sample id) zones.
    Returns (header, samples, multisamples) in jvjddump's dict layout, or None."""
    base, secs = pe_sections(pe)
    if ".rdata" not in secs:
        return None
    va_r, raw_r, size_r = secs[".rdata"]
    R = pe[raw_r:raw_r + size_r]

    def sample_ok(o):                    # o = offset of the rate field (record start + 10)
        if o < 10 or o + 14 > len(R):
            return False
        r, s, l, e = struct.unpack_from("<HIII", R, o)
        return 0 < r < 1000 and max(s, l, e) < rom_size and R[o - 6] == 2 and s <= e

    best = (0, 0)
    o = 0
    while o < len(R) - 24:
        if sample_ok(o) and sample_ok(o + 24) and sample_ok(o + 48):
            st = o
            while sample_ok(o):
                o += 24
            if (o - st) // 24 > best[0]:
                best = ((o - st) // 24, st)
        else:
            o += 2
    n_samples, st = best
    if n_samples < 100:
        return None
    samples = []
    for i in range(n_samples):
        vol, flags, root, _, _, _, fine, lfine, r, s, l, e = \
            struct.unpack_from("<BBBBBBHHHIII", R, st - 10 + 24 * i)
        lt = XV_LOOP_TYPES[(flags >> 5) & 3]
        samples.append({"id": i, "volume": vol, "loop_type": lt,
                        "loop_type_str": {0: "forward", 1: "pingpong", 2: "noloop",
                                          6: "reverse"}[lt],
                        "root_key": root, "fine_tune": fine, "loop_fine_tune": lfine,
                        "sample_rate": r * 100, "sample_start": s, "loop_start": l,
                        "sample_end": e})

    def v2f(va):
        return va - base - va_r          # offset inside R

    def name_at(f):
        b = R[f:f + 12] if 0 <= f < len(R) - 12 else b""
        return len(b) == 12 and all(32 <= c < 127 for c in b) and chr(b[0]).isalnum()

    def entry_ok(o):
        va, ln, z = struct.unpack_from("<QII", R, o)
        return base <= va < base + 0x10000000 and 16 < ln <= 600 and z == 0 and name_at(v2f(va))

    multis = []
    o = 0
    while o < len(R) - 16:
        if entry_ok(o):
            st = o
            while o < len(R) - 16 and entry_ok(o):
                o += 16
            if (o - st) // 16 > 20:
                for k in range(st, o, 16):
                    va, ln, _ = struct.unpack_from("<QII", R, k)
                    f = v2f(va)
                    zs = []
                    for z in range((ln - 16) // 4):     # zones end at high key 127; rest is padding
                        zs.append(struct.unpack_from("<BBH", R, f + 16 + 4 * z))
                        if zs[-1][0] == 127:
                            break
                    multis.append({"multisample_id": len(multis),
                                   "multisample_name": R[f:f + 12].decode("ascii"),
                                   "high_key": [z[0] for z in zs],
                                   "sample_id": [z[2] if z[2] < n_samples else 0xFFFF for z in zs]})
        else:
            o += 8
    if not multis:
        return None
    header = {"card_name": "XV-3080 internal", "number_of_samples": n_samples,
              "number_of_multisamples": len(multis)}
    return header, samples, multis


def load_sources(path):
    """-> list of (label, plain bytes, width, kind) for a card dump, plain image or VST3."""
    with open(path, "rb") as f:
        magic = f.read(6)
    if magic[:2] == b"MZ":                       # PE DLL: Roland Cloud VST3
        import tempfile
        from vst3_extract_rom import require_7z, list_wrom_resources, extract_resource, \
            try_parse_header
        require_7z()
        out = []
        with tempfile.TemporaryDirectory() as tmp:
            for lang, name in list_wrom_resources(path):
                data = extract_resource(path, lang, name, tmp)
                for width in (16, 8):
                    if try_parse_header(data, width):
                        out.append((name, data, width, f"VST3 resource {name} ({width}-bit)"))
                        break
                else:
                    tabs = find_xv_tables(open(path, "rb").read(), len(data))
                    if tabs:
                        EXTERNAL_TABLES[name] = tabs
                        out.append((name, data, 16, f"VST3 resource {name} (XV internal waves, "
                                                    f"tables from the plugin code)"))
                    else:
                        print(f"skip resource {name}: no sample table found")
        if not out:
            sys.exit(f"{path}: no wave ROM resources found")
        return out
    if magic.startswith((b"Roland", b"JP-800", b"RK-10E")):
        plain, width, kind = load_card(path)
        return [(os.path.basename(path), plain, width, kind)]
    from vst3_extract_rom import try_parse_header
    data = open(path, "rb").read()
    for width in (16, 8):
        if try_parse_header(data, width):
            return [(os.path.basename(path), data, width, f"plain {width}-bit image")]
    sys.exit(f"{path}: unknown image format")


def load_card(path):
    """Read and descramble a raw card dump. Returns (plain bytes, width, kind)."""
    raw = open(path, "rb").read()
    width, kind = determine_rom_type(raw)
    if width == 16:
        words = np.frombuffer(raw, dtype="<u2")
        idx = np.arange(len(words), dtype=np.uint32) * 2
        out = np.empty_like(words)
        out[vec_descramble_addr16(idx) // 2] = \
            vec_descramble_data16(words.astype(np.uint32)).astype(np.uint16)
    else:
        b = np.frombuffer(raw, dtype=np.uint8)
        out = np.empty_like(b)
        out[vec_descramble_addr8(np.arange(len(b), dtype=np.uint32))] = \
            vec_descramble_data8(b.astype(np.uint32)).astype(np.uint8)
    return out.tobytes(), width, kind


def decode(plain, sample):
    """DPCM-decode one sample to int32 values in 24-bit range (same maths as jvjddump.decode_dpcm,
    vectorised: the accumulator is never clipped, only its output)."""
    start = sample["sample_start"]
    aligned = start - start % 16
    end = sample["sample_end"]
    n = end - aligned + 1
    frames = -(-n // 16)
    block = aligned // BLOCK_SIZE
    deltas = np.frombuffer(plain, dtype=np.int8, count=frames * 16, offset=aligned).astype(np.int64)
    nib0 = (aligned - block * BLOCK_SIZE - 0x8000) // 16
    nibs = nib0 + np.arange(frames)
    exp_bytes = np.frombuffer(plain, dtype=np.uint8, count=frames // 2 + 2,
                              offset=block * BLOCK_SIZE + 0x400 + nib0 // 2).astype(np.int64)
    eb = exp_bytes[nibs // 2 - nib0 // 2]
    exps = np.where(nibs & 1, eb >> 4, eb & 0x0F)
    acc = np.cumsum(deltas << np.repeat(exps, 16))
    out = np.clip(acc << 7, -8388608, 8388607)
    return out[start - aligned:n].astype(np.int32)


def write_wav(path, pcm24, rate, root, cents, loop=None, loop_mode=0):
    """24-bit mono WAV with a smpl chunk. loop = (start, end) sample indexes, inclusive."""
    data = (pcm24.astype("<i4").view(np.uint8).reshape(-1, 4)[:, :3]).tobytes()
    unity = root + int(np.floor(cents / 100))
    frac = int(round(((cents / 100) - np.floor(cents / 100)) * 2 ** 32)) & 0xFFFFFFFF
    loops = [] if loop is None else [struct.pack("<IIIIII", 0, loop_mode, loop[0], loop[1], 0, 0)]
    smpl = struct.pack("<IIIIIIIII", 0, 0, round(1e9 / rate), unity, frac, 0, 0, len(loops), 0)
    smpl += b"".join(loops)
    fmt = struct.pack("<HHIIHH", 1, 1, rate, rate * 3, 3, 24)
    body = (b"WAVE" + b"fmt " + struct.pack("<I", len(fmt)) + fmt +
            b"smpl" + struct.pack("<I", len(smpl)) + smpl +
            b"data" + struct.pack("<I", len(data)) + data + (b"\0" if len(data) & 1 else b""))
    with open(path, "wb") as f:
        f.write(b"RIFF" + struct.pack("<I", len(body)) + body)


def safe(name):
    return re.sub(r"[^A-Za-z0-9 _.&+#-]+", "_", name).strip() or "unnamed"


def main():
    ap = argparse.ArgumentParser(description="Extract multisamples from a Roland wave-card image.")
    ap.add_argument("card", help="card dump, plain image or Roland Cloud .vst3")
    ap.add_argument("--resource", default=None,
                    help="VST3 only: which wave ROM resource to use (see --list)")
    ap.add_argument("--list", action="store_true", help="list multisamples and exit")
    ap.add_argument("--ms", action="append", default=[],
                    help="multisample name/wildcard or number (repeatable)")
    ap.add_argument("--all", action="store_true", help="extract every multisample")
    ap.add_argument("--first-zone", action="store_true",
                    help="only the first zone of each multisample")
    ap.add_argument("-o", "--output", default=None, help="output folder")
    args = ap.parse_args()

    sources = load_sources(args.card)
    if args.resource:
        sources = [x for x in sources if x[0].lower() == args.resource.lower()]
        if not sources:
            sys.exit(f"no resource {args.resource!r} (try --list)")

    def zones(m):
        return [(k, s) for k, s in zip(m["high_key"], m["sample_id"]) if s != 0xFFFF]

    def tables(plain, width, label=None):
        if label in EXTERNAL_TABLES:
            return EXTERNAL_TABLES[label]
        f = io.BytesIO(plain)
        h = read_header(0, f, width)
        return (h, read_sample_table(f, h["sample_table_position"], h, width),
                read_multisamples_table(f, h["multisample_table_position"], h, width))

    if args.list:
        for label, plain, width, kind in sources:
            h, samples, multis = tables(plain, width, label)
            card_rate = h.get("sample_rate")
            print(f"== {kind}: card {h.get('card_name')!r}, {len(samples)} samples, "
                  f"{len(multis)} multisamples")
            for i, m in enumerate(multis):
                z = zones(m)
                s = samples[z[0][1]]
                rate = s.get("sample_rate", card_rate)
                secs = (s["sample_end"] - s["sample_start"] + 1) / rate
                print(f"{i:4d} {m['multisample_name']:12s} {len(z):2d} zone(s)  "
                      f"first: {secs:5.2f}s {s['loop_type_str']}")
        return
    if len(sources) > 1:
        sys.exit("several wave ROMs in this file: pick one with --resource "
                 + "/".join(x[0] for x in sources))
    label, plain, width, kind = sources[0]
    h, samples, multis = tables(plain, width, label)
    card_rate = h.get("sample_rate")

    if args.all:
        chosen = list(range(len(multis)))
    else:
        chosen = []
        for pat in args.ms:
            if pat.isdigit():
                chosen.append(int(pat))
                continue
            hits = [i for i, m in enumerate(multis)
                    if fnmatch.fnmatch(m["multisample_name"].strip().lower(), pat.lower())]
            if not hits:
                sys.exit(f"no multisample matches {pat!r} (try --list)")
            chosen += hits
    if not chosen:
        sys.exit("nothing to do: use --list, --ms or --all")
    chosen = list(dict.fromkeys(chosen))

    out = args.output or os.path.splitext(os.path.basename(args.card))[0] + "_ms"
    os.makedirs(out, exist_ok=True)
    meta_path = os.path.join(out, "multisamples.json")
    meta = json.load(open(meta_path)) if os.path.exists(meta_path) else {}
    written = 0
    for i in chosen:
        m = multis[i]
        name = m["multisample_name"].strip()
        z = zones(m)
        if args.first_zone:
            z = z[:1]
        entry = {"index": i, "card": os.path.basename(args.card), "source": label, "zones": []}
        low = 0
        for zi, (hk, sid) in enumerate(z):
            s = samples[sid]
            rate = s.get("sample_rate", card_rate)
            pcm = decode(plain, s)
            rev = s["loop_type"] in REVERSE_TYPES
            loop = None
            mode = 0
            if s["loop_type"] in (0, 1) and s["loop_start"] < s["sample_end"]:
                loop = (s["loop_start"] - s["sample_start"], s["sample_end"] - s["sample_start"])
                mode = 1 if s["loop_type"] == 1 else 0
            if rev:
                pcm = pcm[::-1].copy()
            cents = (1024 - s["fine_tune"]) / 10
            fn = f"{safe(name)}.wav" if len(z) == 1 else \
                f"{safe(name)}_{zi + 1:02d}_{note_name(low)}-{note_name(hk)}.wav"
            write_wav(os.path.join(out, fn), pcm, rate, s["root_key"], cents, loop, mode)
            written += 1
            entry["zones"].append({"low_key": low, "high_key": hk, "file": fn, "sample_id": sid,
                                   "rate": rate, "root_key": s["root_key"],
                                   "fine_tune": s["fine_tune"], "loop_type": s["loop_type"],
                                   "reversed": rev, "volume": s["volume"]})
            low = hk + 1
        meta[name] = entry
        print(f"{i:4d} {name}: {len(z)} zone(s)")
    json.dump(meta, open(meta_path, "w"), indent=1)
    print(f"wrote {written} WAV file(s) to {out}")


if __name__ == "__main__":
    main()
