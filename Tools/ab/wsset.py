#!/usr/bin/env python3
"""wsset.py CUTOFF [WAVE]: the --set arguments for Mod-WS's renderer that mirror wsfilt.py (part 0 only)"""
import sys
cut = int(sys.argv[1]); wave = int(sys.argv[2]) if len(sys.argv) > 2 else 222
o = 90; w = 32 + wave
s = [(-1, 1, 0), (0, 86, 0), (0, o, 0), (0, o + 1, 0), (0, o + 3, w >> 8), (0, o + 4, w & 255)]
s += [(0, o + k, 0) for k in (7, 12, 14, 16, 21, 23, 49, 51, 52, 54, 56, 61, 63, 64, 65, 70)]
s += [(0, o + 66, cut), (0, o + 67, 0), (0, o + 73, 99)]
print(' '.join(f'--set {a} {b} {c}' for a, b, c in s))
