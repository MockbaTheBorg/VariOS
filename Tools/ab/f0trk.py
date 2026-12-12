#!/usr/bin/env python3
"""f0trk.py A.wav B.wav [step_s]: pitch (semitones from C4) every step of both renders, from their onsets"""
import os
import sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # abcmp.py beside this file (also under -I)
from abcmp import load, onset
def trk(p, step):
    x, r = load(p); x = x[onset(x):]
    out = []
    for k in range(int(1.2 / step)):
        a = int(k * step * r); s = x[a:a + 2048] * np.hanning(2048)
        if len(s) < 2048: break
        c = np.fft.irfft(np.abs(np.fft.rfft(s, 4096)) ** 2)[:2048]
        lo, hi = int(r / 2500), int(r / 40)
        i = lo + int(np.argmax(c[lo:hi]))
        out.append(round(12 * np.log2(r / i / 261.63)))
    return out
st = float(sys.argv[3]) if len(sys.argv) > 3 else 0.03
print('A', trk(sys.argv[1], st)); print('B', trk(sys.argv[2], st))
