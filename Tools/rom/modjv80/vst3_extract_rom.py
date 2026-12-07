#!/usr/bin/env python3
# Extracts embedded Roland wave-ROM resources from Roland Cloud VST3 plugins (JV-1080,
# SRX expansion card plugins, XV-5080, etc.) and decodes them into LA<###><S|L>_<Name>.wav
# files, same naming convention as jvjddump.py/d50dump.py.
#
# These VST3s are plain PE DLLs that carry each card's wave-ROM as a Windows resource
# under .rsrc/<lang>/WROM/<NAME>. Unlike a real cartridge dump (which jvjddump.py reads
# via descramble() + determine_rom_type()), the embedded copy has no "Roland" magic and
# is NOT bit/address-scrambled - Roland's software has no reason to replicate a hardware
# ROM chip's physical wiring quirk. It's the same header/sample-table/multisample-table/
# DPCM-audio layout, just already in the form descramble() would have produced from a
# real dump. So this script skips descrambling and calls jvjddump's table/DPCM decode
# functions directly on the raw resource bytes.
#
# Requires the `7z` command (p7zip-full) to read the PE resource section - a plain single-
# file VST3 is a PE DLL and 7z's PE handler lists/extracts its resources without needing to
# link against Windows PE libraries ourselves.
#
# Usage:
#   python3 vst3_extract_rom.py --list SOME.vst3
#   python3 vst3_extract_rom.py SOME.vst3 -o out_dir
#   python3 vst3_extract_rom.py SOME.vst3 --card SRX -o out_dir   # pick one resource by name
#   python3 vst3_extract_rom.py SOME.vst3 --keep-bin -o out_dir  # also save the raw extracted .bin
import argparse
import io
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from jvjddump import (
    read_header, read_sample_table, read_multisamples_table, read_all_exponents,
    decode_dpcm, get_block_number, build_name_lookup, loop_flag_for, write_wav_24,
    sanitize_name, BLOCK_SIZE,
)

WROM_RE = re.compile(r'^Path = \.rsrc/(\d+)/WROM/(.+)$')


def require_7z():
    if not shutil.which("7z"):
        sys.exit("error: this script needs the `7z` command (p7zip-full) to read VST3 PE resources.")


def list_wrom_resources(vst3_path):
    out = subprocess.run(["7z", "l", "-slt", vst3_path], capture_output=True, text=True, check=True).stdout
    resources = []
    for line in out.splitlines():
        m = WROM_RE.match(line.strip())
        if m:
            resources.append((m.group(1), m.group(2)))
    return resources


def extract_resource(vst3_path, lang, name, tmp_dir):
    rel = f".rsrc/{lang}/WROM/{name}"
    subprocess.run(["7z", "x", "-y", f"-o{tmp_dir}", vst3_path, rel],
                    capture_output=True, text=True, check=True)
    path = os.path.join(tmp_dir, ".rsrc", lang, "WROM", name)
    with open(path, "rb") as f:
        return f.read()


def try_parse_header(data, width):
    """Attempt to read a header at width 8 or 16 directly on plain (non-scrambled) bytes,
    and sanity-check the result before trusting it - garbage offsets/counts mean this width
    (or this resource) isn't a real sample-table ROM in this layout."""
    f = io.BytesIO(data)
    try:
        header = read_header(0, f, width)
    except Exception:
        return None
    name = header.get("card_name", "")
    if not name or not all(32 <= ord(c) < 127 for c in name):
        return None
    n_samples = header.get("number_of_samples", 0)
    if not (0 < n_samples < 100000):
        return None
    pos_fields = [v for k, v in header.items() if k.endswith("_position")]
    if not pos_fields or any(not (0 <= p < len(data)) for p in pos_fields):
        return None
    return header


def decode_card(data, header, width, out_dir, card_label):
    f = io.BytesIO(data)
    samples = read_sample_table(f, header["sample_table_position"], header, width)
    multis = read_multisamples_table(f, header["multisample_table_position"], header, width)
    names = build_name_lookup(multis)

    block_count = len(data) // BLOCK_SIZE
    all_exponents = read_all_exponents(block_count, BLOCK_SIZE, f)

    os.makedirs(out_dir, exist_ok=True)
    ok, skipped = 0, 0
    for sample in samples:
        sid = sample["id"]
        name = names.get(sid, f"Sample_{sid}")
        loop_flag = loop_flag_for(sample["loop_type"])
        start = sample["sample_start"]
        aligned_start = start - (start % 16)
        true_length = sample["sample_end"] - aligned_start + 1
        if true_length <= 0:
            skipped += 1
            continue
        length = true_length + (16 - true_length % 16 if true_length % 16 else 0)
        block_of_sample = get_block_number(aligned_start, BLOCK_SIZE)
        if block_of_sample >= len(all_exponents) or aligned_start + length > len(data):
            skipped += 1
            continue
        f.seek(aligned_start)
        deltas = f.read(length)
        pcm = decode_dpcm(deltas, all_exponents[block_of_sample], aligned_start, block_of_sample)
        pcm = pcm[:true_length]
        rate = header["sample_rate"] if width == 8 else sample["sample_rate"]
        outp = os.path.join(out_dir, f"{card_label}{sid:04d}{loop_flag}_{name}.wav")
        write_wav_24(outp, pcm, rate)
        ok += 1
    return ok, skipped, len(multis)


def main():
    parser = argparse.ArgumentParser(
        description="Extract and decode Roland wave-ROM resources embedded in Roland Cloud "
                    "VST3 plugins (JV-1080/SRX-card/XV-5080-family) into LA-style WAV files.")
    parser.add_argument("vst3", help="path to the .vst3 (a plain PE DLL)")
    parser.add_argument("--list", action="store_true", help="list embedded WROM/<name> resources and exit")
    parser.add_argument("--card", default=None,
                         help="only process the resource with this exact name (e.g. SRX); "
                              "default: process all found (skipping the shared INTERNALA engine "
                              "resource, which has no card-specific content and no ground truth "
                              "to verify against)")
    parser.add_argument("--include-internal", action="store_true",
                         help="also process INTERNALA-named resources (shared base engine, not "
                              "card-specific - normally skipped)")
    parser.add_argument("-o", "--output", default=None, help="output directory (default: ./<card>_out)")
    parser.add_argument("--keep-bin", action="store_true",
                         help="also save the raw extracted resource as <card>.bin next to the WAVs")
    args = parser.parse_args()

    require_7z()
    resources = list_wrom_resources(args.vst3)
    if not resources:
        sys.exit("no WROM/* resources found in this VST3.")

    if args.list:
        for lang, name in resources:
            print(f"{lang}/WROM/{name}")
        return

    if args.card:
        resources = [(lang, name) for lang, name in resources if name == args.card]
        if not resources:
            sys.exit(f"no resource named {args.card!r} found (use --list to see available names).")
    elif not args.include_internal:
        resources = [(lang, name) for lang, name in resources if name.upper() != "INTERNALA"]
        if not resources:
            sys.exit("only INTERNALA (shared base engine) found - pass --include-internal to process it anyway.")

    with tempfile.TemporaryDirectory() as tmp_dir:
        for lang, name in resources:
            print(f"=== {name} ===")
            data = extract_resource(args.vst3, lang, name, tmp_dir)
            header = try_parse_header(data, 16) or try_parse_header(data, 8)
            if not header:
                print(f"  could not parse a valid header at width 8 or 16 - skipping "
                      f"(not a recognized sample-table ROM layout).")
                continue
            width = 16 if "number_of_tables" in header else 8
            card_name = sanitize_name(header.get("card_name", name))
            print(f"  card_name={header['card_name']!r} samples={header['number_of_samples']} "
                  f"multisamples={header['number_of_multisamples']} patches={header.get('number_of_patches', 0)}")

            out_dir = args.output or os.path.join(os.path.dirname(os.path.abspath(args.vst3)), f"{card_name}_out")
            if args.keep_bin:
                os.makedirs(out_dir, exist_ok=True)
                bin_path = os.path.join(out_dir, f"{card_name}.bin")
                with open(bin_path, "wb") as bf:
                    bf.write(data)
                print(f"  saved raw resource -> {bin_path}")

            ok, skipped, n_multi = decode_card(data, header, width, out_dir, card_name[:3].upper() or "ROM")
            print(f"  wrote {ok} wavs ({skipped} skipped) to {out_dir}/  ({n_multi} multisample names)")


if __name__ == "__main__":
    main()
