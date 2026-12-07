#!/usr/bin/env python3
"""Aliasing of the CZ waves at full shape, uncapped / limited by cz_shape_max(): energy between the harmonics
below 16 kHz, relative to the whole signal. usage: czalias.py dir_of_czalias_files"""
import sys
import numpy as np

d, bad = sys.argv[1], 0
NAMES = ["Saw", "Square", "Pulse", "DblSine", "SawPulse", "Reso1", "Reso2", "Reso3"]
CYCLES = (195, 389, 777, 1555, 3111, 6221)


def alias_db(w, cycles, capped):
    x = np.fromfile(f"{d}/w{w}-{cycles}-{capped}.raw", np.float32)
    p = np.abs(np.fft.rfft(x)) ** 2
    p[0] = 0
    alias = np.arange(len(p)) % cycles != 0
    alias[int(16000 / 44100 * len(x)):] = False
    return 10 * np.log10(p[alias].sum() / p.sum() + 1e-20)


print(f"{'wave':8} " + " ".join(f"{h:>10}" for h in ("131 Hz", "262", "523", "1047", "2093", "4186")) + "   (shape 0.99 / limited, dB)")
for w, name in enumerate(NAMES):
    cells = []
    for c in CYCLES:
        full, capped = alias_db(w, c, 0), alias_db(w, c, 1)
        # limited: under -44 dB up to 2093 Hz (the waves alias near there even at shape 0.01), never worse
        bad += capped > full + 0.5 or (c <= 3111 and w not in (3, 6) and capped > -44)
        cells.append(f"{full:4.0f}/{capped:4.0f}")
    print(f"{name:8} " + " ".join(f"{x:>10}" for x in cells))
print("ok" if not bad else f"CHECK ({bad})")
sys.exit(int(bad != 0))
