#!/usr/bin/env python3
"""Batch A/B of Mod-XV3080 against the XV-5080 plugin, one note per patch.
    xvbatch.py BANKINDEX "CARD FILE" FIRST COUNT [--ev FILE] [--tag T] [--keep]
Prints one line per patch: level (ours - plugin, dB), stereo balance difference, envelope distance (mean |dB|),
spectral distance at 0.1 s and 1.0 s (mean |dB| over third-octave bands, levels normalised), time to -40 dB after
the note-off for both."""
import os
import subprocess
import sys

import numpy as np

X = os.path.dirname(os.path.abspath(__file__))
V = os.path.abspath(os.path.join(X, '..', '..'))
W = os.environ.get('AB_WORK', os.path.join(V, '.tmp', 'ab'))  # states, events and renders
HOST = os.path.expanduser('~/Coding/Music/VSTHost/vst3winhost')
RATE = 44100


def load(path):
    with open(path, 'rb') as f:
        d = f.read()
    fmt = int.from_bytes(d[20:22], 'little')
    ch = int.from_bytes(d[22:24], 'little')
    at = 12
    while d[at:at + 4] != b'data':
        at += 8 + int.from_bytes(d[at + 4:at + 8], 'little')
    n = int.from_bytes(d[at + 4:at + 8], 'little')
    x = np.frombuffer(d[at + 8:at + 8 + n], '<f4' if fmt == 3 else '<i2').astype(np.float64)
    if fmt != 3:
        x /= 32768.0
    return x.reshape(-1, ch)


def onset(x):
    m = np.abs(x).max(axis=1)
    return int(np.argmax(m > 1e-3 * m.max())) if m.max() > 0 else 0


def db(v):
    return 20 * np.log10(v + 1e-9)


def env(x, step=0.02):
    n = int(RATE * step)
    k = len(x) // n
    return db(np.sqrt((x[:k * n].reshape(k, n, -1) ** 2).mean(axis=(1, 2))))


BANDS = 1000 * 2.0 ** (np.arange(-17, 15) / 3)


def bands(x, at, length=8192):
    seg = x[at:at + length].mean(axis=1)
    if len(seg) < length:
        return None
    sp = np.abs(np.fft.rfft(seg * np.hanning(length))) ** 2
    fr = np.fft.rfftfreq(length, 1 / RATE)
    out = []
    for f in BANDS:
        sel = (fr >= f / 2 ** (1 / 6)) & (fr < f * 2 ** (1 / 6))
        out.append(sp[sel].sum())
    return 10 * np.log10(np.array(out) + 1e-18)


def specdist(a, b, at):
    sa, sb = bands(a, at), bands(b, at)
    if sa is None or sb is None:
        return float('nan')
    sa -= sa.max()
    sb -= sb.max()
    keep = (sa > -50) | (sb > -50)
    return float(np.abs(np.maximum(sa, -60) - np.maximum(sb, -60))[keep].mean())


def release(e, off, step=0.02):
    """seconds from the note-off until the envelope is 40 dB under its level at the note-off"""
    i = int(off / step)
    if i >= len(e):
        return float('nan')
    ref = e[i]
    for j in range(i, len(e)):
        if e[j] < ref - 40:
            return (j - i) * step
    return float('inf')


def compare(pa, pb, off):
    a, b = load(pa), load(pb)
    oa, ob = onset(a), onset(b)
    a, b = a[oa:], b[ob:]
    n = min(len(a), len(b))
    a, b = a[:n], b[:n]
    if np.abs(a).max() == 0 or np.abs(b).max() == 0:
        return {'silent': ('plugin ' if np.abs(a).max() == 0 else '') + ('ours' if np.abs(b).max() == 0 else '')}
    w = int(min(off, 1.0) * RATE)
    lev = db(np.sqrt((b[:w] ** 2).mean())) - db(np.sqrt((a[:w] ** 2).mean()))
    bal = lambda x: db(np.sqrt((x[:w, 0] ** 2).mean())) - db(np.sqrt((x[:w, -1] ** 2).mean()))
    ea, eb = env(a), env(b)
    top = max(ea.max(), eb.max())
    keep = (ea > top - 50) | (eb > top - 50)
    ed = np.abs(np.maximum(ea - ea.max(), -60) - np.maximum(eb - eb.max(), -60))[keep].mean()
    return {'lev': lev, 'bal': bal(b) - bal(a), 'env': ed, 's01': specdist(a, b, int(0.1 * RATE)),
            's10': specdist(a, b, int(1.0 * RATE)), 'rel': (release(ea, off), release(eb, off))}


def main():
    args = sys.argv[1:]
    ev = args[args.index('--ev') + 1] if '--ev' in args else os.path.join(W, 'xv', 'ev.txt')
    tag = args[args.index('--tag') + 1] if '--tag' in args else 'b'
    bank, card, first, count = int(args[0]), args[1], int(args[2]), int(args[3])
    lines = [l.split() for l in open(ev) if l.strip()]
    off = max(int(l[0]) for l in lines if l[1].startswith('8') or l[3] == '0') * 32 / RATE
    dur = off + 2.5
    out = os.path.join(W, 'xv', 'ab_' + tag)
    os.makedirs(out, exist_ok=True)
    for n in range(first, first + count):
        st, pa, pb = (os.path.join(out, f'{n}.{e}') for e in ('state', 'p.wav', 'o.wav'))
        r = subprocess.run([sys.executable, '-I', os.path.join(X, 'xvstate.py'), os.path.join(W, 'xv', 'def.state'),
                            os.path.join(V, 'RomCard', 'ROM', 'XV', card + '.bin'), str(n), st, '--dry'],
                           capture_output=True, text=True)
        name = r.stdout.split(':')[0]
        subprocess.run(['timeout', '300', HOST, 'XV-5080', '--render', pa, '--events-blocks', ev, '--dur', str(dur),
                        '--state', st, '--rate', str(RATE), '-q'], capture_output=True)
        with open(ev) as f:
            subprocess.run([os.environ.get('XVRENDER', os.path.join(V, 'Synths', 'modxv3080', 'build', 'render')), str(bank), str(n), pb,
                            str(int(dur * RATE / 32))], stdin=f, capture_output=True,
                           cwd=os.path.join(W, 'xv', 'root'), env=dict(os.environ, VA_ROOT='.'))
        try:
            c = compare(pa, pb, off)
        except Exception as e:
            c = {'error': str(e)}
        if 'lev' in c:
            print(f"{n:4d} {name:12s} lev {c['lev']:+5.1f} bal {c['bal']:+5.1f} env {c['env']:4.1f} "
                  f"spec {c['s01']:4.1f} {c['s10']:4.1f} rel {c['rel'][0]:.2f}/{c['rel'][1]:.2f}", flush=True)
        else:
            print(f'{n:4d} {name:12s} {c}', flush=True)
        if '--keep' not in args:
            for p in (st, pa, pb, pa + '.json'):
                if os.path.exists(p):
                    os.unlink(p)


if __name__ == '__main__':
    main()
