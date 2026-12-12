#!/usr/bin/env python3
"""wspart.py IN.state OUT.state PERF K: the dry WS state with performance PERF of RAM1 reduced to its part K"""
import sys
d = bytearray(open(sys.argv[1], 'rb').read())
perf, keep = int(sys.argv[3]), int(sys.argv[4])
P = 16 + perf * 181
for k in range(8):
    if k != keep: d[P + 37 + 18 * k + 1] = 255
open(sys.argv[2], 'wb').write(d)
