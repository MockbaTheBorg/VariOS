#!/usr/bin/env python3
"""wsedit.py IN.state OUT.state [part:FIELD=V] [osc:FIELD=V]...: wsfilt.py's test sound (cutoff 99) with extra edits of
part 0 (byte of the 18-byte part) or oscillator A (byte of the 84-byte oscillator); prints the matching --set list
for Mod-WS's renderer (part fields: 2 level, 3 output only; they are not patch bytes)"""
import subprocess, sys
src, dst = sys.argv[1], sys.argv[2]
subprocess.run([sys.executable, '-I', __file__.replace('wsedit.py', 'wsfilt.py'), src, dst, '99'], check=True)
d = bytearray(open(dst, 'rb').read())
sets = []
for a in sys.argv[3:]:
    k, v = a.split('='); kind, f = k.split(':'); f, v = int(f), int(v)
    if kind == 'part': d[16 + 37 + f] = v
    else:
        d[27166 + 90 + f] = v; sets.append(f'--set 0 {90 + f} {v}')
open(dst, 'wb').write(d)
print(' '.join(sets))
