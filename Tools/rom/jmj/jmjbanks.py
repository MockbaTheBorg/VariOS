#!/usr/bin/env python3
"""Adds the Jarrelook (JMJ tribute band) Nord Lead II and Access Virus banks to NORD.DAT and VIRUS.DAT.

    python3 jmjbanks.py [SYXDIR]        default: RomCard/SYX

Reads RomCard/SYX/NORD/JMJ_*.syx and RomCard/SYX/VIRUS/JMJ_*.syx (the packs from jarrelook.co.uk) and appends the
single dumps in them as banks after the factory ones, in RomCard/ROM/NORD/NORD.DAT and RomCard/ROM/VIRUS/VIRUS.DAT.
Safe to run again: the factory part is kept, what was added before is replaced.

Nord: bank E = JMJ_Internal (40 sounds, the rest of the bank repeats the last), bank F = JMJ_Card (99 sounds).
Virus: bank G = JMJ_Bank_A, bank H = JMJ_Bank_B (128 patches each; parameter changes in the files are skipped).
"""
import os
import struct
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..')


def messages(path):
    d = open(path, 'rb').read()
    i = 0
    while i < len(d):
        if d[i] != 0xF0:
            i += 1
            continue
        j = d.index(0xF7, i)
        yield d[i:j + 1]
        i = j + 1


def nord_bank(path, kind):
    """The 66-byte sounds of a dump file, by program number: F0 33 dev 04 type program <nibbles, low first> F7."""
    s = {}
    for m in messages(path):
        if len(m) == 139 and m[1] == 0x33 and m[3] == 0x04 and m[4] == kind:
            s[m[5]] = bytes((m[6 + 2 * i] & 15) | (m[7 + 2 * i] & 15) << 4 for i in range(66))
    out = [s[k] for k in sorted(s)]
    if sorted(s) != list(range(len(s))):
        sys.exit('%s: program numbers are not 0..%d' % (path, len(s) - 1))
    while len(out) < 99:
        out.append(out[-1])
    return out


def virus_bank(path):
    """The 256-byte patches: F0 00 20 33 01 dev 10 bank program <256 bytes> checksum F7."""
    out = [m[9:9 + 256] for m in messages(path) if len(m) == 267 and m[1:5] == b'\x00\x20\x33\x01' and m[6] == 0x10]
    if len(out) != 128:
        sys.exit('%s: %d patches, 128 expected' % (path, len(out)))
    return out


def rewrite(path, magic, head, base, extra):
    d = open(path, 'rb').read()
    size = struct.unpack_from('<I', d, 8)[0] if magic == b'NRD1' else 256
    if d[:4] != magic:
        sys.exit('%s: not a %s file' % (path, magic.decode()))
    cut = head + base * size
    new = b''.join(extra)
    out = bytearray(d[:head] + d[head:cut] + new + d[head + struct.unpack_from('<I', d, 4)[0] * size:])
    struct.pack_into('<I', out, 4, base + len(extra))
    open(path, 'wb').write(out)
    print('wrote %s: %d + %d sounds' % (os.path.abspath(path), base, len(extra)))


def main():
    syx = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, 'RomCard', 'SYX')
    rom = os.path.join(ROOT, 'RomCard', 'ROM')
    nord = nord_bank(os.path.join(syx, 'NORD', 'JMJ_Internal.syx'), 1) + nord_bank(os.path.join(syx, 'NORD', 'JMJ_Card.syx'), 2)
    rewrite(os.path.join(rom, 'NORD', 'NORD.DAT'), b'NRD1', 16, 396, nord)
    virus = virus_bank(os.path.join(syx, 'VIRUS', 'JMJ_Bank_A.syx')) + virus_bank(os.path.join(syx, 'VIRUS', 'JMJ_Bank_B.syx'))
    rewrite(os.path.join(rom, 'VIRUS', 'VIRUS.DAT'), b'VIR1', 32, 768, virus)


if __name__ == '__main__':
    main()
