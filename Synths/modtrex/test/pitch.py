#!/usr/bin/env python3
"""f0 of a rendered WAV (autocorrelation over 0.2-0.6 s) against a MIDI note: cents off."""
import sys, struct, numpy as np
f, note = sys.argv[1], int(sys.argv[2])
d = open(f, 'rb').read()[44:]
x = np.frombuffer(d, '<i2').reshape(-1, 2).astype(float).sum(1)
x = x[int(0.2 * 44100):int(0.6 * 44100)]
x -= x.mean()
n = len(x)
F = np.fft.rfft(x, 2 * n)
ac = np.fft.irfft(F * np.conj(F))[:n]
ac /= ac[0]
want = 44100 / (440 * 2 ** ((note - 69) / 12))
lo, hi = int(want * 0.7), int(want * 1.4)
p = lo + np.argmax(ac[lo:hi])
a, b, c = ac[p - 1], ac[p], ac[p + 1]
p = p + 0.5 * (a - c) / (a - 2 * b + c)
print("%s: %.2f Hz, %+.1f cents (ac %.2f)" % (f, 44100 / p, 1200 * np.log2(want / p), b))
