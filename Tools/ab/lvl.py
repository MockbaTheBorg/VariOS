#!/usr/bin/env python3
"""lvl.py PLUGIN.wav OURS.wav: one line, level difference (ours - plugin) of the early part (0-150 ms, little reverb yet),
of the loudest 10 ms, spectral centroid of both at 50-250 ms, f0 cents"""
import os
import sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # abcmp.py beside this file (also under -I)
from abcmp import load, onset, f0, centroid
(a, r), (b, _) = load(sys.argv[1]), load(sys.argv[2])
a, b = a[onset(a):], b[onset(b):]
def rms(x, t0, t1):
    s = x[int(t0 * r):int(t1 * r)]
    return 20 * np.log10(np.sqrt((s ** 2).mean()) + 1e-9)
def pk(x):
    n = int(r * 0.01); k = min(len(x) // n, 200)
    return 20 * np.log10(np.sqrt((x[:k * n].reshape(k, n) ** 2).mean(axis=1)).max() + 1e-9)
la, lb = rms(a, 0, .15), rms(b, 0, .15)
at = int(.05 * r)
try:
    c = 1200 * np.log2(f0(b, r, int(.3 * r)) / f0(a, r, int(.3 * r)))
except Exception:
    c = float('nan')
print(f"early {lb - la:+6.1f} peak {pk(b) - pk(a):+6.1f} plugin {pk(a):6.1f} cent A {centroid(a, r, at, 8192):5.0f} B {centroid(b, r, at, 8192):5.0f} f0 {c:+7.1f}c")
