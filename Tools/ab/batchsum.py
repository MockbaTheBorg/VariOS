#!/usr/bin/env python3
"""batchsum.py FILE [FILE2]: summary of an xvbatch.py output (and the patches that changed by more than 1 dB)"""
import re
import sys

import numpy as np


def load(p):
    d = {}
    for l in open(p):
        m = re.match(r'\s*(\d+) (.{12}) lev\s+([-+\d.]+) bal\s+([-+\d.]+) env\s+([\d.]+)', l)
        if m:
            d[int(m[1])] = (m[2], float(m[3]), float(m[5]))
        elif re.match(r'\s*\d+ ', l):
            d[int(l.split()[0])] = (l[5:17], None, None)
    return d


def summary(d):
    lev = np.array([v[1] for v in d.values() if v[1] is not None])
    env = np.array([v[2] for v in d.values() if v[2] is not None])
    bad = [k for k, v in d.items() if v[1] is None]
    print(f'{len(lev)} compared, median {np.median(lev):+.1f} dB, |lev| > 3: {(abs(lev) > 3).sum()}, > 6: '
          f'{(abs(lev) > 6).sum()}, within 3 dB: {100 * (abs(lev) <= 3).mean():.0f} %, env > 3: {(env > 3).sum()}, '
          f'not compared: {bad}')


a = load(sys.argv[1])
summary(a)
if len(sys.argv) > 2:
    b = load(sys.argv[2])
    summary(b)
    for k in sorted(b):
        if k in a and a[k][1] is not None and b[k][1] is not None and (abs(a[k][1] - b[k][1]) > 1 or abs(a[k][2] - b[k][2]) > 1.5):
            print(f'{k:4d} {b[k][0]} lev {a[k][1]:+5.1f} -> {b[k][1]:+5.1f}  env {a[k][2]:4.1f} -> {b[k][2]:4.1f}')
