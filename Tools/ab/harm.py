#!/usr/bin/env python3
"""harm.py F0 REF.wav X.wav [CUTOFF]: harmonic amplitudes of X relative to REF (dB), plus the 4-pole model of Mod-WS"""
import os
import sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # abcmp.py beside this file (also under -I)
from abcmp import load, onset
f0 = float(sys.argv[1])
def harm(p):
    x, r = load(p); x = x[onset(x) + int(.2 * r):][:16384]
    S = np.abs(np.fft.rfft(x * np.hanning(len(x)))); f = np.fft.rfftfreq(len(x), 1 / r)
    out = []
    for h in range(1, 41):
        k = int(round(h * f0 * len(x) / r)); out.append(S[max(k - 3, 0):k + 4].max())
    return np.array(out)
a, b = harm(sys.argv[2]), harm(sys.argv[3])
d = 20 * np.log10(b / a)
line = 'plugin ' + ' '.join(f'{v:+.0f}' for v in d[[0, 1, 3, 7, 15, 23, 31, 39]])
if len(sys.argv) > 4:
    c = float(sys.argv[4]) / 99; a1 = 1 - c
    w = 2 * np.pi * f0 * np.arange(1, 41) / 31250
    H = (1 - a1) / np.abs(1 - a1 * np.exp(-1j * w)); m = 20 * np.log10(H ** 4)
    line += '   model ' + ' '.join(f'{v:+.0f}' for v in m[[0, 1, 3, 7, 15, 23, 31, 39]])
print(line + '   (harmonics 1 2 4 8 16 24 32 40)')
