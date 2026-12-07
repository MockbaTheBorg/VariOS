#!/usr/bin/env python3
"""Aliasing of maug.h against the uncorrected waves: energy between the harmonics below 16 kHz, relative to the
whole signal. usage: alias.py dir_of_osctest_files"""
import sys
import numpy as np

d, bad = sys.argv[1], 0
NAMES = ["tri", "shark", "saw", "square", "wide", "narrow", "invsaw"]
print(f"{'wave':7} " + " ".join(f"{h:>13}" for h in ("262 Hz", "1047 Hz", "2093 Hz", "4186 Hz")) + "   (naive / maug, dB)")
for w, name in enumerate(NAMES):
    row = []
    for cycles in (389, 1555, 3111, 6221):
        v = []
        for clean in (0, 1):
            x = np.fromfile(f"{d}/w{w}-{cycles}-{clean}.raw", np.float32)
            p = np.abs(np.fft.rfft(x)) ** 2
            p[0] = 0
            alias = np.arange(len(p)) % cycles != 0
            alias[int(16000 / 44100 * len(x)):] = False
            v.append(10 * np.log10(p[alias].sum() / p.sum() + 1e-20))
        bad += v[1] > v[0] + 0.5 or (w and v[1] > -35)
        row.append(f"{v[0]:6.0f}/{v[1]:5.0f}")
    print(f"{name:7} " + " ".join(f"{r:>13}" for r in row))
print("ok" if not bad else f"CHECK ({bad})")
sys.exit(int(bad != 0))
