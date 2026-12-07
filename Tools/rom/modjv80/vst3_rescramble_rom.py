#!/usr/bin/env python3
# Extracts a Roland wave-ROM resource from a Roland Cloud VST3 (see vst3_extract_rom.py) and
# re-scrambles it into a synthetic "raw hardware dump" .bin - i.e. the exact format JDOscah.cpp
# (and jvjddump.py) expect from a real ROM chip/cartridge read with a programmer.
#
# The VST3 stores each card's wave ROM already *descrambled* (no "Roland" magic, no bit/address
# scrambling - see vst3_extract_rom.py's docstring for why). JDOscah.cpp's loader only knows how
# to read the real hardware layout: a "Roland"-prefixed header, then bit/address-scrambled sample
# data that determineRomType()+descrambleRom() undo. Rather than teach JDOscah a second, VST-only
# input format, this script does the opposite: apply the *inverse* of the scramble transform to
# the plain VST data, so the result is a valid raw dump that JDOscah's existing, unmodified loader
# decodes back to the exact same content. Verified byte-for-byte round-trip-clean through the
# unmodified jvjddump.py pipeline before this script was written.
#
# The scramble is a pure bit permutation of the address and of each data unit, restricted to a
# handful of low bits (higher bits pass through unchanged) - see descramble_addr/descramble_data8/16
# in jvjddump.py. That makes it a true bijection, safely invertible by brute-force table-building
# with numpy (build the forward mapping over the full range once, then scatter to get the inverse).
#
# Real dumps carry a plaintext "Roland...<width marker>" header (bytes 0-5 and 0xC-0xE) that exists
# only for determineRomType()'s own auto-detection - read_header() never looks at it again once the
# width is known. So after inverting the rest of the buffer, this script forces those exact bytes
# directly into the raw output. That does overwrite whatever the pure inverse would have produced
# at those same few raw positions, but only at output addresses 0,1,4,5,12,13,16,17,28 (all inside
# the padding before the real header starts at +0x20) - confirmed dead space, never read by anything.
#
# Usage:
#   python3 vst3_rescramble_rom.py SOME_SRX.vst3 -o JDOscah_SRXBrass.bin
#   python3 vst3_rescramble_rom.py SOME_SRX.vst3 --card SRX2 -o out.bin   # pick one resource by name
import argparse
import os
import subprocess
import sys
import tempfile

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from jvjddump import determine_rom_type, descramble, read_header, sanitize_name
from vst3_extract_rom import list_wrom_resources, extract_resource, try_parse_header, require_7z


def vec_descramble_addr8(addr):
    addr = addr.astype(np.uint32)
    return (((addr & 0x01) << 1) | ((addr & 0x02) << 3) | ((addr & 0x04) >> 2) |
            ((addr & 0x08) >> 1) | ((addr & 0x10) >> 1) | ((addr & 0x20) << 10) |
            ((addr & 0x40) << 4) | ((addr & 0x80) << 10) | ((addr & 0x100) << 6) |
            ((addr & 0x200) >> 4) | ((addr & 0x400) >> 3) | ((addr & 0x800) << 1) |
            ((addr & 0x1000) << 4) | ((addr & 0x2000) >> 7) | ((addr & 0x4000) << 4) |
            ((addr & 0x8000) >> 4) | ((addr & 0x10000) >> 3) | ((addr & 0x20000) >> 8) |
            ((addr & 0x40000) >> 10) | (addr & 0xFFF80000))


def vec_descramble_addr16(addr):
    addr = addr.astype(np.uint32)
    return (((addr & 0x02) << 3) | ((addr & 0x10) >> 3) | ((addr & 0x20) << 3) |
            ((addr & 0x40) << 6) | ((addr & 0x80) >> 1) | ((addr & 0x100) << 5) |
            ((addr & 0x200) << 2) | ((addr & 0x400) >> 1) | ((addr & 0x800) << 5) |
            ((addr & 0x1000) >> 5) | ((addr & 0x2000) >> 8) | ((addr & 0x8000) << 2) |
            ((addr & 0x10000) >> 6) | ((addr & 0x20000) >> 2) | (addr & 0xFFFC400D))


def vec_descramble_data8(word):
    word = word.astype(np.uint32)
    return (((word & 0x02) << 6) | ((word & 0x08) << 3) | ((word & 0x40) >> 1) |
            ((word & 0x80) >> 3) | ((word & 0x20) >> 2) | ((word & 0x10) >> 2) |
            ((word & 0x01) << 1) | ((word & 0x04) >> 2))


def vec_descramble_data16(word):
    word = word.astype(np.uint32)
    return (((word & 0x0002) << 6) | ((word & 0x0008) << 3) | ((word & 0x0040) >> 1) |
            ((word & 0x0080) >> 3) | ((word & 0x0020) >> 2) | ((word & 0x0010) >> 2) |
            ((word & 0x0001) << 1) | ((word & 0x0004) >> 2) | ((word & 0x0200) << 6) |
            ((word & 0x0800) << 3) | ((word & 0x4000) >> 1) | ((word & 0x8000) >> 3) |
            ((word & 0x2000) >> 2) | ((word & 0x1000) >> 2) | ((word & 0x0100) << 1) |
            ((word & 0x0400) >> 2))


def rescramble16(plain_bytes):
    plain_words = np.frombuffer(plain_bytes, dtype="<u2").copy()
    n = len(plain_words)
    byte_off = (2 * np.arange(n, dtype=np.uint64)).astype(np.uint32)
    fwd_word_addr = (vec_descramble_addr16(byte_off) // 2).astype(np.uint32)

    data_idx = np.arange(65536, dtype=np.uint32)
    inv_data = np.empty(65536, dtype=np.uint16)
    inv_data[vec_descramble_data16(data_idx)] = data_idx.astype(np.uint16)

    raw_words = inv_data[plain_words[fwd_word_addr]]
    raw = bytearray(raw_words.astype("<u2").tobytes())
    raw[0:6] = b"Roland"
    raw[0xC:0xF] = b"O\xb0X"
    return bytes(raw)


def rescramble8(plain_bytes):
    plain = np.frombuffer(plain_bytes, dtype=np.uint8).copy()
    n = len(plain)
    idx = np.arange(n, dtype=np.uint32)
    fwd_addr = vec_descramble_addr8(idx)

    data_idx = np.arange(256, dtype=np.uint32)
    inv_data = np.empty(256, dtype=np.uint8)
    inv_data[vec_descramble_data8(data_idx)] = data_idx.astype(np.uint8)

    raw = inv_data[plain[fwd_addr]]
    raw = bytearray(raw.tobytes())
    raw[0:6] = b"Roland"
    raw[0xC:0xF] = b"O\xb0S"
    return bytes(raw)


def verify_roundtrip(raw_bytes, plain_bytes, width):
    """Write raw_bytes to a temp file and run it through the REAL, unmodified jvjddump.py
    descramble() to confirm it reproduces plain_bytes exactly (aside from the forced header
    positions, which are expected to differ and are never read by anything downstream)."""
    with tempfile.NamedTemporaryFile(suffix=".bin", delete=False) as tf:
        tf.write(raw_bytes)
        tmp_path = tf.name
    try:
        detected_width, _ = determine_rom_type(raw_bytes)
        if detected_width != width:
            return False, f"determine_rom_type saw width {detected_width}, expected {width}"
        descrambled, _ = descramble([tmp_path])
        db = np.frombuffer(descrambled, dtype=np.uint8)
        pb = np.frombuffer(plain_bytes, dtype=np.uint8)
        diff = np.where(db != pb)[0]
        # only the small header padding zone (< 0x20) is allowed to differ
        bad = diff[diff >= 0x20]
        if len(bad):
            return False, f"{len(bad)} byte(s) differ outside the header padding zone (first: {bad[:5]})"
        return True, f"{len(diff)} byte(s) differ, all inside header padding (<0x20) - safe"
    finally:
        os.unlink(tmp_path)


def main():
    parser = argparse.ArgumentParser(
        description="Re-scramble a VST3-embedded Roland wave-ROM resource back into a synthetic "
                    "raw hardware-dump .bin that JDOscah.cpp's existing loader can read directly.")
    parser.add_argument("vst3", help="path to the .vst3 (a plain PE DLL)")
    parser.add_argument("--card", default=None,
                         help="resource name to process (default: first non-INTERNALA WROM resource found)")
    parser.add_argument("-o", "--output", default=None, help="output .bin path (default: <card>.bin)")
    parser.add_argument("--skip-verify", action="store_true",
                         help="skip the round-trip safety check (verification is fast; no reason to skip normally)")
    args = parser.parse_args()

    require_7z()
    resources = list_wrom_resources(args.vst3)
    resources = [(l, n) for l, n in resources if n.upper() != "INTERNALA"]
    if args.card:
        resources = [(l, n) for l, n in resources if n == args.card]
    if not resources:
        sys.exit("no card-specific WROM resource found (use vst3_extract_rom.py --list to check names).")
    lang, name = resources[0]

    with tempfile.TemporaryDirectory() as tmp_dir:
        plain_bytes = extract_resource(args.vst3, lang, name, tmp_dir)

    header = try_parse_header(plain_bytes, 16)
    width = 16
    if not header:
        header = try_parse_header(plain_bytes, 8)
        width = 8
    if not header:
        sys.exit(f"could not parse a valid header for resource {name!r} at width 8 or 16.")

    print(f"card_name={header['card_name']!r} width={width} samples={header['number_of_samples']} "
          f"multisamples={header['number_of_multisamples']}")

    raw_bytes = rescramble16(plain_bytes) if width == 16 else rescramble8(plain_bytes)

    if not args.skip_verify:
        ok, msg = verify_roundtrip(raw_bytes, plain_bytes, width)
        print(f"round-trip check: {msg}")
        if not ok:
            sys.exit("round-trip verification FAILED - refusing to write an unverified .bin.")

    out_path = args.output or (sanitize_name(header["card_name"]) + ".bin")
    with open(out_path, "wb") as f:
        f.write(raw_bytes)
    print(f"wrote {len(raw_bytes)} bytes -> {out_path}")


if __name__ == "__main__":
    main()
