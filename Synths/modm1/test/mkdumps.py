#!/usr/bin/env python3
"""Test banks in the other M1 dump formats, made from the factory all-data file (no other M1 files are at hand).

    test/mkdumps.py "build/SYX/M1/MPC-00P M1 Presets.syx" build/SYX/M1

Writes, each a file the loader must read (README "SysEx banks"); the expected programs / combinations in brackets:
  PROGS.syx    all programs (4C) with a memory byte                        [100 / 0]
  PROGSNB.syx  all programs (4C) without it, as some programs write them    [100 / 0]
  COMBIS.syx   all combinations (4D) only: they play the factory programs   [0 / 100]
  SINGLES.syx  programs 1-3 (40) and combinations 0-1 (49), one by one       [3 / 2]
  SPLIT.syx    all programs, all combinations and the global (51), apart    [100 / 100]
  PRELOAD.mid  the all-data dump in a Standard MIDI File                    [100 / 100]
The output holds Korg data: keep it private."""
import os
import struct
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "Tools", "rom", "modm1"))
from m1rom import unpack7       # noqa: E402

GLOBAL, COMBI, PROG = 861, 124, 143


def pack7(data):
    out = bytearray()
    for i in range(0, len(data), 7):
        g = data[i:i + 7]
        out.append(sum(((c >> 7) & 1) << j for j, c in enumerate(g)))
        out += bytes(c & 0x7F for c in g)
    return bytes(out)


def msg(func, data, head=b""):
    return b"\xF0\x42\x30\x19" + bytes([func]) + head + pack7(data) + b"\xF7"


def varlen(n):
    out = [n & 0x7F]
    while n > 0x7F:
        n >>= 7
        out.insert(0, (n & 0x7F) | 0x80)
    return bytes(out)


def main():
    src, out = sys.argv[1], sys.argv[2]
    syx = open(src, "rb").read()
    end = syx.index(0xF7)
    data = unpack7(syx[8:end])
    glob = data[:GLOBAL]
    combis = data[GLOBAL:GLOBAL + 100 * COMBI]
    progs = data[GLOBAL + 100 * COMBI:GLOBAL + 100 * COMBI + 100 * PROG]
    files = {
        "PROGS.syx": msg(0x4C, progs, b"\x00"),
        "PROGSNB.syx": msg(0x4C, progs),
        "COMBIS.syx": msg(0x4D, combis, b"\x00"),
        "SINGLES.syx": b"".join(msg(0x40, progs[i * PROG:(i + 1) * PROG]) for i in (1, 2, 3))
                       + b"".join(msg(0x49, combis[i * COMBI:(i + 1) * COMBI]) for i in (0, 1)),
        "SPLIT.syx": msg(0x4C, progs, b"\x00") + msg(0x4D, combis, b"\x00") + msg(0x51, glob, b"\x00"),
    }
    ev = b"\x00\xF0" + varlen(len(syx) - 1) + syx[1:] + b"\x00\xFF\x2F\x00"
    files["PRELOAD.mid"] = b"MThd" + struct.pack(">IHHH", 6, 0, 1, 96) + b"MTrk" + struct.pack(">I", len(ev)) + ev
    os.makedirs(out, exist_ok=True)
    for n, b in files.items():
        with open(os.path.join(out, n), "wb") as f:
            f.write(b)
    print(f"{out}: {', '.join(files)}")


if __name__ == "__main__":
    sys.exit(main())
