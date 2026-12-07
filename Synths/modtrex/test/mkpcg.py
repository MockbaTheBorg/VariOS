#!/usr/bin/env python3
"""A user PCG for the tests: the factory file's program bank A alone, renamed USER 000..127.
usage: mkpcg.py FACTORY.PCG out.PCG"""
import sys


def chunks(buf, at, end):
    while at + 8 <= end:
        n = int.from_bytes(buf[at + 4:at + 8], 'big')
        yield buf[at:at + 4], at, n
        at += 8 + n


d = open(sys.argv[1], 'rb').read()
_, at, n = next(chunks(d, 16, len(d)))                                  # PCG1
prg = next(c for c in chunks(d, at + 8, at + 8 + n) if c[0] == b'PRG1')
_, a, n = next(chunks(d, prg[1] + 8, prg[1] + 8 + prg[2]))              # the first PBK1: bank A
body = bytearray(d[a + 8:a + 8 + n])
for k in range(int.from_bytes(body[0:4], 'big')):
    body[12 + k * 540:12 + k * 540 + 16] = b'USER %03d        ' % k


def chunk(cid, data):
    return cid + len(data).to_bytes(4, 'big') + data


open(sys.argv[2], 'wb').write(d[:16] + chunk(b'PCG1', chunk(b'PRG1', chunk(b'PBK1', bytes(body)))))
