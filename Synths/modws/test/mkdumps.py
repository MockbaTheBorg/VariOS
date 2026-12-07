#!/usr/bin/env python3
"""Test files for Mod-WS in the other dump formats, from FACTORY.syx: single performances / patches (49 / 40) to
RAM1, an all-data dump (50) and a file that loads into RAM3 only.
    test/mkdumps.py build/ROM/WS/FACTORY.syx build/SYX/WS"""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "Tools", "rom", "modws"))
from wslib import BANK2WIRE, PATCH, PERF, SEQ, message, read_syx, write_syx  # noqa: E402

src, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)
b = read_syx(src)
# singles: RAM1's first 4 performances and their RAM1 patches as 49 / 40 messages
single = bytearray()
for i in range(4):
    single += message(0x49, [BANK2WIRE[0], i], b[0].perf[i * PERF:(i + 1) * PERF])
for i in range(35):
    single += message(0x40, [BANK2WIRE[0], i], b[0].patch[i * PATCH:(i + 1) * PATCH])
open(os.path.join(out, "TSINGLE.syx"), "wb").write(single)
# all data: unknown front part (zeros), then RAM1 / RAM2 performances, patches, wave sequences
front = bytes(75 + 16 * 81 + 2 * 12 + 128)
data = front + b[0].perf + b[1].perf + b[0].patch + b[1].patch + b[0].seq + b[1].seq
open(os.path.join(out, "TALLDATA.syx"), "wb").write(message(0x50, [], data))
# RAM3 only
open(os.path.join(out, "TRAM3.syx"), "wb").write(write_syx({2: b[2]}))
print("test files in", out)
