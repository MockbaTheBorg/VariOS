#!/usr/bin/env python3
"""Static checks of a bare image: entry address, vector placement, container round trip.  check.py ELF RAW BIN"""
import os, subprocess, sys, zlib

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "tools"))
import vbin  # noqa: E402

elf, raw, binary = sys.argv[1:]
nm = subprocess.run(["sh4-linux-gnu-nm", elf], check=True, capture_output=True, text=True).stdout
sym = {p[2]: int(p[0], 16) for p in (l.split() for l in nm.splitlines()) if len(p) == 3}
img = open(raw, "rb").read()
head = vbin.parse(open(binary, "rb").read())

assert sym["_start"] == 0x8C001000, "entry must be image + 0x1000"
for off in (0x100, 0x400, 0x600):
    assert any(img[off:off + 14]), f"no vector code at +{off:#x}"
assert sym["__bss_start"] >= 0x8C000000 + len(img), ".bss overlaps the image"
assert sym["fault_stack_top"] < 0x8C800000
assert zlib.decompress(head["payload"]) == img and head["usize"] == len(img)
assert sym["_start"] - 0x8C000000 < len(img) < 0x100000
print(f"image ok: {len(img)} bytes, entry {sym['_start']:#x}")
