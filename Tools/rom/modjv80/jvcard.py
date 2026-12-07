#!/usr/bin/env python3
"""Convert JV-80 wave cards to the .bin files that Mod-JV80 loads from B:\\ROM\\JV\\.

    jvcard.py -o OUTDIR CARD...          SR-JV80 / SO-PCM1 / SO-JD80 dumps, each becomes OUTDIR/<name>.bin
    jvcard.py -o OUTDIR JV-880.zip       the internal waves and patches, becomes "OUTDIR/INT Internal.bin"

Cards without JV-80 patches are skipped. The output holds Roland data: keep it private.

File layout, little endian:
    header   48 bytes: "MJC1", u16 multisamples, samples, patches, sample rate / 100, patch size, rhythm sets, name[16],
             u32 offset of multisample table, sample table, patch table, audio
    multi    60 bytes: name[12], u8 high key[16], u16 sample[16] (0xFFFF = unused)
    sample   20 bytes: u32 start, loop start, end (inclusive), as card addresses; u8 loop type, root key, volume, 0;
             u16 fine tune, loop fine tune
    patch    struct mj_patch (mjpatch.h)
    rhythm   struct mj_rset, directly behind the patches
    audio    the card's plain (descrambled) image, unchanged: 1 MB blocks with their exponent tables and DPCM
             (FORMATS.md of roland-rom-tools). Card address 0 is the first audio byte.
"""
import argparse
import io
import os
import struct
import sys
import zipfile

import jv80
import jvint
import jvrhythm

sys.path.insert(0, jv80.ROMTOOLS)
import cardextract  # noqa: E402

HEADER = struct.Struct("<4s6H16s4I")
MULTI = struct.Struct("<12s16B16H")
SAMPLE = struct.Struct("<3I4B2H")
BLOCK = 1 << 20


def check_sample(sample, size):
    """a sample must lie in the audio part of one block; the loop may start before the sample"""
    start, loop, end = sample["sample_start"], sample["loop_start"], sample["sample_end"]
    low = min(start, loop)
    if not (low <= end < size and start <= end and low // BLOCK == end // BLOCK and low % BLOCK >= 0x8000):
        raise ValueError(f"bad sample addresses {start:#x} {loop:#x} {end:#x}")
    return start, loop, end


def convert(plain, name):
    """plain 8-bit card image -> card file contents, or None if it has no JV-80 patches"""
    f = io.BytesIO(plain)
    h = cardextract.read_header(0, f, 8)
    if h["supported_model_id"] != 2 or not h["number_of_patches"]:
        return None
    samples = cardextract.read_sample_table(f, h["sample_table_position"], h, 8)
    multis = cardextract.read_multisamples_table(f, h["multisample_table_position"], h, 8)
    table, = struct.unpack_from(">I", plain, 0x8C)
    patches = [jv80.parse_patch(plain[table + jv80.PATCH_SIZE * i:][:jv80.PATCH_SIZE])
               for i in range(h["number_of_patches"])]
    packed = b"".join(jv80.pack_patch(p) for p in patches)
    patch_size = len(packed) // len(patches)
    names = ("Int Rhythm", "PreA Rhythm", "PreB Rhythm") if name == "Internal" else None
    sets = jvrhythm.card_sets(plain)
    rhythm = b"".join(jvrhythm.pack_set(names[i] if names else f"Rhythm {i + 1}", keys) for i, keys in enumerate(sets))

    multi_at = HEADER.size
    sample_at = multi_at + MULTI.size * len(multis)
    patch_at = sample_at + SAMPLE.size * len(samples)
    audio_at = (patch_at + len(packed) + len(rhythm) + 3) & ~3
    multi_table = bytearray()
    for m in multis:
        zones = [(k, s) for k, s in zip(m["high_key"], m["sample_id"]) if s != 0xFFFF]
        if any(s >= len(samples) for _, s in zones):
            raise ValueError(f"multisample {m['multisample_name']!r}: sample number beyond the table")
        zones += [(127, 0xFFFF)] * (16 - len(zones))
        multi_table += MULTI.pack(m["multisample_name"].encode("ascii", "replace")[:12],
                                  *[k for k, _ in zones], *[s for _, s in zones])
    audio = plain
    if name == "Internal":                                  # jvint.py appends a block of tables
        audio = plain[:len(plain) - jvint.BLOCK]
    sample_table = b"".join(
        SAMPLE.pack(*check_sample(s, len(audio)), s["loop_type"], s["root_key"], s["volume"], 0,
                    s["fine_tune"], s["loop_fine_tune"]) for s in samples)
    head = HEADER.pack(b"MJC1", len(multis), len(samples), len(patches), h["sample_rate"] // 100, patch_size, len(sets),
                       name.encode("ascii", "replace")[:16], multi_at, sample_at, patch_at, audio_at)
    body = head + multi_table + sample_table + packed + rhythm
    return bytes(body + bytes(audio_at - len(body)) + audio)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("cards", nargs="+", help="card dumps, or the JV-880 ROM zip / folder")
    ap.add_argument("-o", "--output", required=True, help="output folder")
    args = ap.parse_args()
    os.makedirs(args.output, exist_ok=True)
    total = 0
    for path in args.cards:
        if os.path.isdir(path) or zipfile.is_zipfile(path):
            stem, plain = "INT Internal", jvint.build(path)
        else:
            stem, plain = os.path.splitext(os.path.basename(path))[0], cardextract.load_sources(path)[0][1]
        card = plain[0x20:0x30].decode("ascii", "replace").rstrip("\0 ")
        out = convert(plain, "Internal" if stem == "INT Internal" else card)
        if out is None:
            print(f"{stem}: no JV-80 patches, skipped")
            continue
        with open(os.path.join(args.output, stem + ".bin"), "wb") as f:
            f.write(out)
        total += len(out)
        _, multis, samples, patches, _, _, sets = HEADER.unpack_from(out)[:7]
        print(f"{stem}.bin: {len(out) / BLOCK:.2f} MB, {patches} patches, {sets} rhythm sets, {multis} multisamples, "
              f"{samples} samples")
    print(f"total {total / BLOCK:.1f} MB")


if __name__ == "__main__":
    main()
