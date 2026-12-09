#!/usr/bin/env python3
"""A JP-8000 librarian patch file (.pat, 128 patches) as a SysEx bank for Mod-JP8000.

    python3 Tools/rom/modjp8000/jp8000pat.py MJF24.pat [OUT.syx]

Writes RomCard/SYX/JP8000/<name>.syx unless OUT is given: the patches as data set messages to the user patch addresses, the
JP-8000's own dump format. Put the file in B:\\SYX\\JP8000\\ of the card: the synth lists every .syx there but USER.syx as a
bank (Home's right field, list 003). The librarian's records are 239 bytes (the original's firmware before 1.05, which has
one more parameter byte at 0x9F, 0 in all its patches): that byte is added.
"""
import os
import sys

HEAD, RECORD, COUNT = 0x80, 239, 128


def message(address, data):
    body = [(address >> 21) & 127, (address >> 14) & 127, (address >> 7) & 127, address & 127] + list(data)
    return bytes([0xF0, 0x41, 0x10, 0x00, 0x06, 0x12] + body + [(-sum(body)) & 127, 0xF7])


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    d = open(sys.argv[1], 'rb').read()
    if not d.startswith(b'JP-8000 USER PATCH') or len(d) != HEAD + RECORD * COUNT:
        sys.exit('%s: not a JP-8000 librarian patch file of 128 patches' % sys.argv[1])
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
    stem = os.path.splitext(os.path.basename(sys.argv[1]))[0].replace(' ', '_')
    out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(root, 'RomCard', 'SYX', 'JP8000', stem + '.syx')
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, 'wb') as f:
        for i in range(COUNT):
            r = d[HEAD + RECORD * i:HEAD + RECORD * (i + 1)]
            if any(b > 127 for b in r):
                sys.exit('patch %d: a byte above 127' % (i + 1))
            f.write(message((2 << 21) | (i * 2 << 7), r + b"\x00"))
    print('%s: %d patches' % (out, COUNT))


if __name__ == '__main__':
    main()
