#!/usr/bin/env python3
"""Makes B:\\ROM\\VIRUS\\VIRUS.DAT for Mod-Virus from your own Virus C ROM and the Osirus plugin.

    python3 virusrom.py [OUT]           default: RomCard/ROM/VIRUS/VIRUS.DAT

The factory patches are copied from the ROM. The oscillator waves and the saturation curves are measured from
renders of the plugin (ref.py). The file holds Access data: keep it private, never commit it.

File, little endian:
    "VIR1", u32 patches, u32 waves, u32 levels, u32 table size, u32 shapers, u32 shaper size, u32 0
    patches * 256 bytes
    waves * levels * size int16     level k holds harmonics 1 .. min(size/2-1, 512 >> k); +-32767 = +-2.0
    shapers * shaper_size int16     transfer curve over x = -2 .. +2; +-32767 = +-2.0
                                saturation 1..5 at three drives, then distortion 1..5 at five
    patterns * (u8 period, u8 0, 32 * (u8 velocity, u8 length in 1/32 steps))     the arpeggiator
"""
import os
import struct
import sys

import numpy as np

import ref
from ref import RATE, patched, render_many, rom

SIZE, LEVELS = 1024, 10
NWAVES = 65                     # 0 sine, 1 triangle, 2..63 spectral, 64 saw
SHAPE_SIZE = 513
DIST_DRIVES = (0, 32, 64, 96, 127)
NPATTERNS = 64
DRIVES = (64, 96, 127)          # main volume above 64 drives the saturation
CLIPPERS = (1, 2, 3, 4, 5)      # saturation curves that are monotonic: taken from the plugin
SINE_AMP = 0.0851               # the plugin's output for a full-scale sine with the init patch
KEY, F0 = 21, 27.5


def projections(m, f, count):
    """Complex amplitudes of harmonics 1..count of f."""
    n = len(m)
    w = np.hanning(n)
    xw = m * w
    step = np.exp(-2j * np.pi * f * np.arange(n) / RATE)
    z = np.ones(n, complex)
    out = np.zeros(count, complex)
    for k in range(count):
        z *= step
        if f * (k + 1) < RATE * 0.47:
            out[k] = 2 * np.dot(xw, z) / w.sum()
    return out


def waves():
    jobs = []
    for w in range(NWAVES):
        kw = dict(a17=0, a19=w) if w < 64 else dict(a17=64)
        jobs.append(dict(patch=patched(b35=1, **kw), notes=((KEY, 127, 0, 1900),), dur=1900))
    rendered = render_many(jobs)
    s = slice(int(0.3 * RATE), int(1.9 * RATE))
    _, f0 = ref.harmonics(rendered[0][s, 0], F0, 1)
    out = []
    for w, x in enumerate(rendered):
        h = projections(x[s, 0], f0, SIZE // 2 - 1)
        k = np.arange(1, len(h) + 1)
        # time origin: put the fundamental (or the strongest harmonic) where a sine starts
        ref_h = 0 if abs(h[0]) > 0.15 * np.abs(h).max() else int(np.argmax(np.abs(h)))
        phi = (np.angle(h[ref_h]) + np.pi / 2) / (ref_h + 1)
        h = h * np.exp(-1j * phi * k) / SINE_AMP
        out.append(h)
        if w % 16 == 0:
            print('wave', w, 'peak harmonic %.3f' % np.abs(h).max())
    return out


def table(h, level):
    limit = min(SIZE // 2 - 1, 512 >> level)
    spec = np.zeros(SIZE // 2 + 1, complex)
    spec[1:limit + 1] = h[:limit] * SIZE / 2
    return np.fft.irfft(spec, SIZE)


def shapers():
    """y(x) of the monotonic saturators, by matching the distributions of a clean and a saturated low sine."""
    jobs = [dict(patch=patched(a17=0, a19=0), notes=((KEY + 12, 127, 0, 1500),), dur=1500)]
    for c in CLIPPERS:
        for d in DRIVES:
            jobs.append(dict(patch=patched(a17=0, a19=0, a49=c, a36=d), notes=((KEY + 12, 127, 0, 1500),), dur=1500))
    out = render_many(jobs)
    s = slice(int(0.3 * RATE), int(1.4 * RATE))
    clean = np.sort(out[0][s, 0]) / SINE_AMP
    xs = np.linspace(-2, 2, SHAPE_SIZE)
    result = []
    for y in out[1:]:
        y = np.sort(y[s, 0]) / SINE_AMP
        curve = np.interp(xs, clean, y)                    # known for |x| <= 1, held outside
        result.append(curve)
    return result + distortions()


def distortions():
    """The same for the part's distortion curves, which come before the patch volume. Fed with both oscillators as
    sines in phase (peak 1.6)."""
    def job(**kw):
        return dict(patch=patched(a17=0, a19=0, a22=0, a24=0, a33=64, b35=1, **kw), notes=((KEY + 12, 127, 0, 1500),),
                    dur=1500)
    out = render_many([job()] + [job(b100=c, b101=d) for c in CLIPPERS for d in DIST_DRIVES])
    s = slice(int(0.3 * RATE), int(1.4 * RATE))
    clean = np.sort(out[0][s, 0]) / SINE_AMP
    xs = np.linspace(-2, 2, SHAPE_SIZE)
    return [np.interp(xs, clean, np.sort(y[s, 0]) / SINE_AMP) for y in out[1:]]


def patterns():
    """The arpeggiator's rhythm patterns, from one held note on a sine at one step a sixteenth, 120 bpm: for each of
    up to 32 steps a velocity (0 = rest) and a length in 1/32 steps, at note length 64. A step's velocity is that of
    a key played at 127; some are above 127 (they clip), which a second render with velocity 64 shows."""
    def job(n, vel):
        return dict(patch=patched(a17=0, a19=0, a59=0, a61=127, a63=0, b1=1, b2=n, b3=0, b4=0, b5=64, b6=0, b16=57,
                                  b17=4, b60=127), notes=((81, vel, 0, 8200),), dur=8200)
    out = render_many([job(n, vel) for n in range(NPATTERNS) for vel in (127, 64)])
    result = []
    for n in range(NPATTERNS):
        full, half = steps_of(out[2 * n]), steps_of(out[2 * n + 1])
        steps = [(0, 0) if not f[0] else (h[0] + 63 if h[0] else f[0], f[1]) for f, h in zip(full, half)]
        # the shortest period that the measured steps repeat with
        period = 32
        for p in (1, 2, 4, 8, 16):
            if all((steps[k][0] > 0) == (steps[k % p][0] > 0) and abs(steps[k][0] - steps[k % p][0]) < 6
                   and abs(steps[k][1] - steps[k % p][1]) < 8 for k in range(48)):
                period = p
                break
        result.append((period, steps[:32]))
    return result


def steps_of(x, step=0.125, nsteps=64):
    # amplitude by velocity at full velocity sensitivity (curves.h c_square), to turn a level back into a velocity
    vx, vy = (0, 16, 32, 64, 96, 127), (0, .033, .087, .245, .494, 1.0)
    h = int(0.002 * RATE)
    a = np.abs(x[:, 0])
    e = np.array([a[i:i + h].max() for i in range(0, len(a) - h, h)]) / SINE_AMP
    on = e > 0.003
    first = 6                       # the first step starts 12 ms in (the plugin's delay)
    steps = [(0, 0)] * nsteps
    i = 0
    while i < len(on):
        if on[i]:
            j = i
            while j < len(on) and on[j]:
                j += 1
            k = int(round((i - first) * 0.002 / step))
            if 0 <= k < nsteps:
                seg = e[i:j]
                level = np.percentile(seg[2:-1] if len(seg) > 5 else seg, 60)
                vel = int(round(float(np.interp(level, vy, vx))))
                length = int(round(((j - i) * 0.002 / step - 0.05) * 32))
                steps[k] = (max(1, min(127, vel)), max(1, min(255, length)))
            i = j
        else:
            i += 1
    return steps


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ref.HERE, '..', '..', '..', 'RomCard', 'ROM', 'VIRUS', 'VIRUS.DAT')
    data = rom()
    patches = data[0x50000:0x50000 + 6 * 0x8000]
    h = waves()
    sh = shapers()
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    with open(path, 'wb') as f:
        f.write(struct.pack('<4s7I', b'VIR1', len(patches) // 256, NWAVES, LEVELS, SIZE, len(sh), SHAPE_SIZE, NPATTERNS))
        f.write(patches)
        clipped = 0
        for w in h:
            for level in range(LEVELS):
                q = np.round(table(w, level) * 16383)
                clipped += int((np.abs(q) > 32767).sum())
                f.write(np.clip(q, -32767, 32767).astype('<i2').tobytes())
        for c in sh:
            f.write(np.clip(np.round(c * 16383), -32767, 32767).astype('<i2').tobytes())
        for period, steps in patterns():
            f.write(bytes([period, 0]) + bytes(v for st in steps for v in st))
    print('wrote', os.path.abspath(path), os.path.getsize(path), 'bytes;', clipped, 'samples clipped')


if __name__ == '__main__':
    main()
