#!/usr/bin/env python3
"""The Nord Lead 2x factory sounds, as the NodalRed2x plugin's patch manager cache holds them.

singles() -> {(bank, program): 66 bytes}. Clavia data: keep what comes out of here private.
SysEx: F0 33 dev 04 type spec (nibbles, low first) F7; a single is 66 bytes = 139 on the wire.
"""
import os
import re

CACHE = os.path.expanduser('~/.local/share/The Usual Suspects/NodalRed2x/patchmanager/patchmanagerdb.cache')
SINGLE = 66


def messages(path=CACHE):
    data = open(path, 'rb').read()
    for m in re.finditer(rb'\xf0\x33[\x00-\x7f]\x04[\x00-\x7f]*\xf7', data):
        yield m.start(), m.group()


def decode(body):
    return bytes((body[i] & 15) | (body[i + 1] & 15) << 4 for i in range(0, len(body) - 1, 2))


def singles(path=CACHE):
    """{(bank 0..3, program 0..98): 66 bytes}. The bank is the library file (ProgBankN.mid) the cache read the sound
    from; the message type in the cache does not tell the banks apart."""
    data = open(path, 'rb').read()
    starts = [(m.start(), int(m.group(1))) for m in re.finditer(rb'ProgBank([0-9])\.mid', data)]
    out = {}
    for o, m in messages(path):
        if len(m) == 7 + 2 * SINGLE:
            before = [bank for at, bank in starts if at < o]
            if before:
                out[(before[-1], m[5])] = decode(m[6:-1])
    return out


if __name__ == '__main__':
    data = open(CACHE, 'rb').read()
    kinds = {}
    for o, m in messages():
        kinds.setdefault((len(m), m[4]), []).append((o, m[5]))
    for k, v in sorted(kinds.items()):
        print('len %d type %d: %d messages, programs %d..%d' % (k[0], k[1], len(v), min(p for _, p in v),
                                                              max(p for _, p in v)))
    o, m = next(messages())
    print(data[o - 200:o])
    print(data[o + len(m):o + len(m) + 200])
    s = singles()
    print(len(s), 'singles')
    for i in range(SINGLE):
        vals = [p[i] for p in s.values()]
        print('%2d min %3d max %3d distinct %3d  first %s' % (i, min(vals), max(vals), len(set(vals)), vals[:8]))
