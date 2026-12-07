#!/usr/bin/env python3
"""The program, combination and drum banks of Korg's M1 software, taken from the resources of its engine, M1.dll.

    m1banks.py M1.dll FOLDER        writes FOLDER/data/cards/PROG_401_all.bin, COMB_400_all.bin, DRUM_402_all.bin
                                    and a copy of M1.dll as FOLDER/data/engine/M1.dll, as m1cards.py reads them

The output holds Korg data: keep it private.
"""
import os
import shutil
import struct
import sys

WANTED = {("PROG", 401), ("COMB", 400), ("DRUM", 402)}


def resources(dll):
    """{(type, id): bytes} of a PE file's named resource types"""
    pe = struct.unpack_from("<I", dll, 0x3C)[0]
    if dll[:2] != b"MZ" or dll[pe:pe + 4] != b"PE\0\0":
        sys.exit("not a PE file")
    count = struct.unpack_from("<H", dll, pe + 6)[0]
    first = pe + 24 + struct.unpack_from("<H", dll, pe + 20)[0]
    sections = [struct.unpack_from("<8s4I", dll, first + 40 * i) for i in range(count)]
    # (virtual size, virtual address, size in the file, offset in the file)
    sections = {name.rstrip(b"\0"): rest for name, *rest in sections}
    if b".rsrc" not in sections:
        sys.exit("no resources in this file")
    _, base, _, root = sections[b".rsrc"]

    def entries(at):
        named, numbered = struct.unpack_from("<HH", dll, root + at + 12)
        for i in range(named + numbered):
            key, value = struct.unpack_from("<II", dll, root + at + 16 + 8 * i)
            if key & 0x80000000:
                n = root + (key & 0x7FFFFFFF)
                key = dll[n + 2:n + 2 + 2 * struct.unpack_from("<H", dll, n)[0]].decode("utf-16-le")
            yield key, value & 0x7FFFFFFF, bool(value & 0x80000000)

    out = {}
    for kind, at, folder in entries(0):
        for number, below, _ in entries(at) if folder else ():
            for _, leaf, _ in entries(below):           # one language
                address, size = struct.unpack_from("<II", dll, root + leaf)
                where = address - base + root
                out[kind, number] = dll[where:where + size]
    return out


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    with open(sys.argv[1], "rb") as f:
        found = resources(f.read())
    missing = WANTED - found.keys()
    if missing:
        sys.exit(f"not Korg's M1 engine: no {', '.join(f'{k} {n}' for k, n in sorted(missing))} resource")
    cards, engine = (os.path.join(sys.argv[2], "data", n) for n in ("cards", "engine"))
    os.makedirs(cards, exist_ok=True)
    os.makedirs(engine, exist_ok=True)
    for kind, number in sorted(WANTED):
        with open(os.path.join(cards, f"{kind}_{number}_all.bin"), "wb") as f:
            f.write(found[kind, number])
    target = os.path.join(engine, "M1.dll")
    if not os.path.exists(target) or not os.path.samefile(sys.argv[1], target):
        shutil.copyfile(sys.argv[1], target)
    print(f"{len(WANTED)} banks in {cards}")


if __name__ == "__main__":
    main()
