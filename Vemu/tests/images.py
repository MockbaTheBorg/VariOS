#!/usr/bin/env python3
"""Every effects-chip image of VariOS-8 against the rules of the ESP instruction set
that arbitrary data does not keep: opcode 0x34 operands lie in A0-AF or C0-FF, core 0 words are 24 bit, core 1
words at most 28. A control reads other data of the same program."""
import os, re, struct, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "SDK", "fxlib", "tools"))
import import_roland  # noqa: E402
from paths import IMAGE  # noqa: E402

SLOTS = {"%03X" % slot: size for slot, size in import_roland.SIZE.items()}


def images():
    for slot, addresses in import_roland.IMAGES.items():
        for a in addresses:
            yield "%03X" % slot, a


def check(words):
    special = [(w >> 10) & 255 for w in words if (w >> 16) & 0x7C == 0x34]
    return len(special), sum(1 for m in special if m >= 0xC0 or 0xA0 <= m <= 0xAF)


if __name__ == "__main__":
    program = open(IMAGE, "rb").read()
    read = lambda a, n: struct.unpack_from(f"<{n}I", program, a - 0x8C000000)
    total = good = count = wide = 0
    for slot, address in images():
        words = read(address, SLOTS[slot])
        n, ok = check(words)
        total, good, count = total + n, good + ok, count + 1
        wide += sum(1 for w in words if w >> (24 if slot == "000" else 28))
    control = [check(read(0x8C000000 + a, 0x300)) for a in range(0x20000, 0xA0000, 0x4000)]
    cn, cok = sum(c[0] for c in control), sum(c[1] for c in control)
    print(f"{count} images: opcode 0x34 operand in range {good} of {total}; words wider than the core allows: {wide}")
    print(f"control (other data of the program): {cok} of {cn}")
    sys.exit(0 if count == 58 and good == total and not wide else 1)
