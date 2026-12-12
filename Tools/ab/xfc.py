#!/usr/bin/env python3
"""xfc.py WAV...: share of the root (C4 region) against the octave (C5 region) every 40 ms from the onset"""
import os
import sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # abcmp.py beside this file (also under -I)
from abcmp import load, onset
for p in sys.argv[1:]:
    x, r = load(p); x = x[onset(x):]
    f = np.fft.rfftfreq(4096, 1 / r); out = []
    for k in range(60):
        a = int(k * .04 * r); s = x[a:a + 4096]
        if len(s) < 4096: break
        S = np.abs(np.fft.rfft(s * np.hanning(4096))) ** 2
        lo = S[(f > 240) & (f < 285)].sum(); hi = S[(f > 500) & (f < 545)].sum()
        out.append(int(round(100 * lo / (lo + hi + 1e-20))))
    print(p.split('/')[-1], out)
