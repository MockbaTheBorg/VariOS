#!/usr/bin/env python3
"""Reference renders from the Osirus plugin, for measuring the original.

Needs your own Virus C ROM (used by the plugin and for the factory patches) and numpy. Everything this writes
holds Access data: it goes to build/ here and stays out of the repository.
"""
import os
import subprocess
import sys
import tempfile

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
WORK = os.path.join(HERE, 'build', 'work')
PLUGIN = os.path.expanduser('~/.vst/Osirus.so')
ROMDIR = os.path.expanduser('~/.local/share/The Usual Suspects/Osirus/roms')
RATE = 44100
BIN = os.path.join(WORK, 'refrender')

A, B = 0, 128                       # a patch is 256 bytes: page A, then page B


def build():
    os.makedirs(WORK, exist_ok=True)
    src = os.path.join(HERE, 'refrender.cpp')
    if not os.path.exists(BIN) or os.path.getmtime(BIN) < os.path.getmtime(src):
        subprocess.check_call(['g++', '-O2', '-I', HERE, '-o', BIN, src, '-ldl'])


def rom():
    names = [n for n in os.listdir(ROMDIR) if n.lower().endswith('.bin')]
    with open(os.path.join(ROMDIR, sorted(names)[0]), 'rb') as f:
        return f.read()


def factory(bank, prog, data=None):
    data = data or rom()
    o = 0x50000 + bank * 0x8000 + prog * 256
    return bytearray(data[o:o + 256])


def name(patch):
    return bytes(patch[B + 112:B + 122]).decode('latin1')


def init_patch():
    """One saw, filters open, organ envelope, no modulation, no effects."""
    p = factory(0, 0)
    for i in range(1, 256):
        p[i] = 0
    a = {5: 0, 7: 127, 10: 64, 11: 127, 17: 64, 18: 0, 19: 1, 20: 64, 21: 96, 22: 64, 23: 0, 24: 1, 25: 64,
         26: 0, 29: 64, 30: 64, 31: 96, 33: 0, 36: 64, 39: 64, 40: 127, 41: 127, 42: 0, 43: 0, 44: 0, 45: 0,
         46: 64, 47: 64, 48: 64, 49: 0, 51: 0, 52: 0, 53: 0, 56: 127, 57: 64, 58: 0, 61: 127, 62: 64, 63: 0,
         67: 64, 71: 64, 72: 0, 74: 64, 75: 64, 76: 64, 77: 64, 78: 64, 79: 64, 83: 64, 86: 64, 87: 64, 88: 64,
         89: 64, 90: 64, 91: 100, 93: 64, 94: 0, 98: 32, 99: 96, 105: 0, 112: 0, 113: 0}
    b = {12: 0, 33: 60, 45: 64, 46: 64, 26: 66, 27: 62, 30: 1, 31: 1, 32: 0, 36: 0, 42: 0, 43: 64, 47: 64, 48: 64, 49: 64,
         50: 64, 54: 64, 55: 64, 56: 64, 57: 64, 58: 64, 60: 64, 61: 64, 66: 64, 69: 64, 71: 64, 74: 64, 76: 64,
         78: 64, 80: 64, 82: 64, 92: 64, 95: 64, 96: 64, 97: 0, 101: 0, 105: 64, 108: 64, 111: 64, 122: 0}
    for k, v in a.items():
        p[A + k] = v
    for k, v in b.items():
        p[B + k] = v
    for i, c in enumerate(b'MEASURE   '):
        p[B + 112 + i] = c
    return p


def patched(base=None, **kw):
    """patched(a40=64, b101=0)"""
    p = bytearray(base if base is not None else init_patch())
    for k, v in kw.items():
        p[(A if k[0] == 'a' else B) + int(k[1:])] = v
    return p


def single_dump(patch):
    body = [0x10, 0x10, 0x00, 0x40] + list(patch)   # dev, DUMP_SINGLE, edit buffer, single mode
    body[0] = 0x10                                  # device id: omni
    return [0xF0, 0x00, 0x20, 0x33, 0x01] + body + [sum(body) & 0x7F, 0xF7]


def script(patch, notes=((48, 100, 0, 1000),), dur=1500, extra=()):
    """notes: (key, velocity, on ms, off ms) after the patch has been taken; extra: (ms, bytes)"""
    lead = 150
    ev = [(0, [0xB0, 120, 0]), (60, single_dump(patch))]
    for key, vel, on, off in notes:
        ev.append((lead + on, [0x90, key, vel]))
        if off is not None:
            ev.append((lead + off, [0x80, key, 0]))
    ev += [(lead + t, b) for t, b in extra]
    for key, *_ in notes:                           # leave nothing sounding for the next job
        ev.append((lead + dur, [0x80, key, 0]))
    lines = ['%g %s' % (t, ' '.join('%02x' % x for x in b)) for t, b in sorted(ev, key=lambda e: e[0])]
    lines.append('%g end' % (lead + dur + 400))
    return '\n'.join(lines) + '\n', lead, dur


def render_many(jobs):
    """jobs: list of dicts for script(). Returns a list of (n, 2) float arrays, time 0 = first note-on."""
    build()
    out = []
    with tempfile.TemporaryDirectory(dir=WORK) as d:
        for i0 in range(0, len(jobs), 40):
            args, meta = [], []
            for i, job in enumerate(jobs[i0:i0 + 40]):
                text, lead, dur = script(**job)
                s, o = os.path.join(d, '%d.txt' % (i0 + i)), os.path.join(d, '%d.f32' % (i0 + i))
                with open(s, 'w') as f:
                    f.write(text)
                args += [s, o]
                meta.append((o, lead, dur))
            subprocess.run([BIN, PLUGIN] + args, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            for o, lead, dur in meta:
                x = np.fromfile(o, 'float32').reshape(-1, 2).astype(np.float64)
                a = int(lead * RATE / 1000)
                out.append(x[a:a + int(dur * RATE / 1000)])
                os.unlink(o)
    return out


def render(patch, **kw):
    return render_many([dict(patch=patch, **kw)])[0]


def f0_of(key):
    return 440.0 * 2 ** ((key - 69) / 12)


def harmonics(x, f0, count, search=0.01):
    """Complex amplitudes of the harmonics of a steady signal, and the refined f0."""
    n = len(x)
    w = np.hanning(n)
    t = np.arange(n) / RATE

    def amp(f):
        return 2 * np.sum(x * w * np.exp(-2j * np.pi * f * t)) / np.sum(w)

    fs = f0 * np.linspace(1 - search, 1 + search, 81)
    f = fs[np.argmax([abs(amp(v)) for v in fs])]
    fs = f + f0 * np.linspace(-search / 40, search / 40, 41)
    f = fs[np.argmax([abs(amp(v)) for v in fs])]
    return np.array([amp(f * k) if f * k < RATE / 2 else 0 for k in range(1, count + 1)]), f


def spectrum(x):
    w = np.hanning(len(x))
    return np.fft.rfftfreq(len(x), 1 / RATE), np.abs(np.fft.rfft(x * w)) * 2 / np.sum(w)


if __name__ == '__main__':
    build()
    x = render(init_patch())
    print('peak', np.abs(x).max(), 'rms', np.sqrt((x ** 2).mean()))
