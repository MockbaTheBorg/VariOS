#!/usr/bin/env python3
"""A/B of two renders (plugin float WAV, ours 16-bit): level, envelope, pitch, brightness.
    abcmp.py PLUGIN.wav OURS.wav [--plot out.png]"""
import sys
import wave

import numpy as np


def load(path):
    with open(path, 'rb') as f:
        d = f.read()
    fmt = int.from_bytes(d[20:22], 'little')
    ch = int.from_bytes(d[22:24], 'little')
    rate = int.from_bytes(d[24:28], 'little')
    bits = int.from_bytes(d[34:36], 'little')
    at = 12
    while d[at:at + 4] != b'data':
        at += 8 + int.from_bytes(d[at + 4:at + 8], 'little')
    n = int.from_bytes(d[at + 4:at + 8], 'little')
    raw = d[at + 8:at + 8 + n]
    x = np.frombuffer(raw, '<f4' if fmt == 3 else '<i2').astype(np.float64)
    if fmt != 3:
        x /= 32768.0
    return x.reshape(-1, ch).mean(axis=1), rate


def onset(x):
    return int(np.argmax(np.abs(x) > 1e-3 * np.abs(x).max()))


def env(x, rate, step=0.01):
    n = int(rate * step)
    k = len(x) // n
    return 20 * np.log10(np.sqrt((x[:k * n].reshape(k, n) ** 2).mean(axis=1)) + 1e-9)


def f0(x, rate, at, length=4096):
    seg = x[at:at + length] * np.hanning(length)
    c = np.fft.irfft(np.abs(np.fft.rfft(seg, 2 * length)) ** 2)[:length]
    lo, hi = int(rate / 2000), int(rate / 30)
    i = lo + int(np.argmax(c[lo:hi]))
    if 0 < i < length - 1:
        a, b, g = c[i - 1], c[i], c[i + 1]
        i = i + 0.5 * (a - g) / (a - 2 * b + g)
    return rate / i


def centroid(x, rate, at, length=4096):
    s = np.abs(np.fft.rfft(x[at:at + length] * np.hanning(length)))
    f = np.fft.rfftfreq(length, 1 / rate)
    return float((s * f).sum() / (s.sum() + 1e-12))


def main():
    (a, ra), (b, rb) = load(sys.argv[1]), load(sys.argv[2])
    oa, ob = onset(a), onset(b)
    a, b = a[oa:], b[ob:]
    n = min(len(a), len(b))
    a, b = a[:n], b[:n]
    ea, eb = env(a, ra), env(b, rb)
    peak = ea.max()
    level = peak - eb.max()
    print(f'onset A {oa} B {ob}; peak A {ea.max():.1f} dB B {eb.max():.1f} dB (B {-level:+.1f})')
    print('env dB A ' + ' '.join(f'{v - peak:.0f}' for v in ea[::10]))
    print('env dB B ' + ' '.join(f'{v - eb.max():.0f}' for v in eb[::10]))
    for t in (0.05, 0.3, 1.0):
        at = int(t * ra)
        if at + 4096 < n:
            fa, fb = f0(a, ra, at), f0(b, rb, at)
            print(f't={t:.2f}s f0 A {fa:.2f} B {fb:.2f} ({1200 * np.log2(fb / fa):+.1f} c); '
                  f'centroid A {centroid(a, ra, at):.0f} B {centroid(b, rb, at):.0f} Hz')
    for t in (0.05, 0.3):
        at = int(t * ra)
        for name, x in (('A', a), ('B', b)):
            L = 16384
            sp = np.abs(np.fft.rfft(x[at:at + L] * np.hanning(L)))
            fr = np.fft.rfftfreq(L, 1 / ra)
            pk = [i for i in range(2, len(sp) - 1) if sp[i] > sp[i - 1] and sp[i] >= sp[i + 1] and sp[i] > sp.max() * 0.05]
            pk = sorted(pk, key=lambda i: -sp[i])[:8]
            print(f'peaks t={t} {name} ' + ' '.join(f'{fr[i]:.1f}({20 * np.log10(sp[i] / sp.max()):.0f})' for i in sorted(pk)))
    if '--plot' in sys.argv:
        import matplotlib
        matplotlib.use('Agg')
        import matplotlib.pyplot as plt
        plt.plot(ea - peak, label='plugin')
        plt.plot(eb - eb.max(), label='ours')
        plt.legend()
        plt.savefig(sys.argv[sys.argv.index('--plot') + 1])


if __name__ == '__main__':
    main()
