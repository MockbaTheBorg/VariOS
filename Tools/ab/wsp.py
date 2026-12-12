#!/usr/bin/env python3
"""wsp.py IN.state OUT.state PERF PART [BYTE=V]...: dry WS state, RAM1 performance PERF reduced to part PART, the
part's patch (RAM1 only) edited at patch byte BYTE; prints the matching --set list for Mod-WS's renderer"""
import sys
d = bytearray(open(sys.argv[1], 'rb').read())
perf, keep = int(sys.argv[3]), int(sys.argv[4])
P = 16 + perf * 181
for k in range(8):
    if k != keep: d[P + 37 + 18 * k + 1] = 255
t = d[P + 37 + 18 * keep:P + 37 + 18 * keep + 18]
assert t[0] == 0 and (t[4] >> 6) == 0, 'patch not in RAM1'
B = 27166 + t[1] * 426
sets = [f'--set -4 {keep} 0']
for a in sys.argv[5:]:
    k, v = map(int, a.split('='))
    d[B + k] = v; sets.append(f'--set 0 {k} {v}')
open(sys.argv[2], 'wb').write(d)
print(' '.join(sets))
