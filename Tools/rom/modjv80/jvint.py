#!/usr/bin/env python3
"""Build a plain card image of the JV-80 internal waves and patches from the JV-880 ROM dumps.

    jvint.py ROM_FOLDER_OR_ZIP -o internal.img

Needs jv880_waverom1.bin, jv880_waverom2.bin (scrambled like card dumps) and jv880_rom2_1.0.1.bin or _1.0.0.bin.
The program ROM holds the multisample table, the sample table, 192 patches and 3 rhythm sets in the card formats. The output is
the 4 MB of descrambled audio followed by one 1 MB block with those tables, so cardextract.py and jv80.py read it
like a card. It holds Roland data: keep it private.
"""
import argparse
import os
import struct
import sys
import zipfile

import jv80

MS_COUNT, MS_SIZE, MS_AT = 129, 60, 4
SAMPLE_SIZE, SAMPLE_AT = 18, MS_AT + MS_COUNT * MS_SIZE
PATCH_BANKS = (0x08CE0, 0x10CE0, 0x18CE0)       # internal, preset A, preset B: 64 patches each
BLOCK = 1 << 20


def reader(source):
    if zipfile.is_zipfile(source):
        z = zipfile.ZipFile(source)
        return lambda name: z.read(name) if name in z.namelist() else None

    def read(name):
        path = os.path.join(source, name)
        return open(path, "rb").read() if os.path.exists(path) else None
    return read


def descramble(raw):
    sys.path.insert(0, jv80.ROMTOOLS)
    import numpy as np
    import cardextract

    data = np.frombuffer(raw, dtype=np.uint8)
    out = np.empty_like(data)
    address = cardextract.vec_descramble_addr8(np.arange(len(data), dtype=np.uint32))
    out[address] = cardextract.vec_descramble_data8(data.astype(np.uint32)).astype(np.uint8)
    return out.tobytes()


def build(source):
    read = reader(source)
    waves = [read(f"jv880_waverom{n}.bin") for n in (1, 2)]
    program = read("jv880_rom2_1.0.1.bin") or read("jv880_rom2_1.0.0.bin")
    if not all(waves) or not program:
        sys.exit(f"{source}: JV-880 ROM files missing")
    audio = descramble(waves[0] + waves[1])
    if audio[0x20:0x26] != b"INT100":
        sys.exit("wave ROMs: unexpected header")

    multis = program[MS_AT:SAMPLE_AT]
    ids = [i for m in range(MS_COUNT)
           for i in struct.unpack_from(">16H", multis, m * MS_SIZE + 28) if i != 0xFFFF]
    count = max(ids) + 1
    samples = program[SAMPLE_AT:SAMPLE_AT + count * SAMPLE_SIZE]
    for i in range(count):
        record = samples[i * SAMPLE_SIZE:][:SAMPLE_SIZE]
        start, loop, end = (int.from_bytes(record[o:o + 3], "big") for o in (1, 4, 7))
        if not start <= loop <= end < len(audio):
            sys.exit(f"sample {i}: bad addresses (unknown program ROM version?)")
    patches = b"".join(program[a:a + 64 * jv80.PATCH_SIZE] for a in PATCH_BANKS)

    # behind each bank of patches lies its rhythm set: internal, preset A, preset B
    set_size = jv80.RHYTHM_KEYS * 44
    rhythm = b"".join(program[a + 64 * jv80.PATCH_SIZE:][:set_size] for a in PATCH_BANKS)

    image = bytearray(audio) + bytearray(BLOCK)
    at = len(audio)
    addresses = []
    for table in (samples, multis, patches, rhythm):
        addresses.append(at)
        image[at:at + len(table)] = table
        at += len(table)
    image[0x50:0x54] = bytes((2, 1, 0, 2))                  # model 2: JV-80 patches
    struct.pack_into(">5H", image, 0x60, count, MS_COUNT, 0, len(patches) // jv80.PATCH_SIZE, len(PATCH_BANKS))
    sample_at, multi_at, patch_at, rhythm_at = addresses
    struct.pack_into(">5I", image, 0x80, sample_at, multi_at, 0, patch_at, rhythm_at)
    return bytes(image)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("source", help="folder or zip with the JV-880 ROM files")
    ap.add_argument("-o", "--output", required=True)
    args = ap.parse_args()
    image = build(args.source)
    with open(args.output, "wb") as f:
        f.write(image)
    samples, multis, _, patches = struct.unpack_from(">4H", image, 0x60)
    print(f"{args.output}: {len(image)} bytes, {multis} multisamples, {samples} samples, {patches} patches")


if __name__ == "__main__":
    main()
