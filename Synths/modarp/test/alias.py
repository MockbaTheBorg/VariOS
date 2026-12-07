#!/usr/bin/env python3
"""Aliasing of odyosc.h against naive waves: energy between the harmonics below 16 kHz, relative to the whole
signal. usage: alias.py dir_of_osctest_files"""
import sys
import numpy as np

d, bad = sys.argv[1], 0


def alias_db(name, cycles, clean, base):
    x = np.fromfile(f"{d}/{name}-{cycles}-{clean}.raw", np.float32)
    p = np.abs(np.fft.rfft(x)) ** 2
    p[0] = 0
    alias = np.arange(len(p)) % base != 0
    alias[int(16000 / 44100 * len(x)):] = False
    return 10 * np.log10(p[alias].sum() / p.sum() + 1e-20)


def row(name, cycle_list, limit, base=None):
    """limit: the band-limited wave must stay below this (dB) at notes up to 2093 Hz, and beat the naive one"""
    global bad
    cells = []
    for c in cycle_list:
        naive, clean = (alias_db(name, c, k, base or c) for k in (0, 1))
        bad += clean > naive - 10 or (c <= 3111 and clean > limit)
        cells.append(f"{naive:6.0f}/{clean:5.0f}")
    print(f"{name:8} " + " ".join(f"{x:>13}" for x in cells))


print(f"{'wave':8} " + " ".join(f"{h:>13}" for h in ("262 Hz", "1047 Hz", "2093 Hz", "4186 Hz")) + "   (naive / band-limited, dB)")
for name in ("saw", "pls50", "pls20", "pls05"):
    row(name, (389, 1555, 3111, 6221), -60)
for name in ("syncsaw", "syncpls"):
    row(name, (389, 1555, 3111), -45)
for name, base in (("ring", 311), ("ringpw", 311), ("ringhi", 311), ("ringsync", 1555)):
    row(name, (base,), -60)
print("ok" if not bad else f"CHECK ({bad})")
sys.exit(int(bad != 0))
