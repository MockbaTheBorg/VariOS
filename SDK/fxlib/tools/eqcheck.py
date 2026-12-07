#!/usr/bin/env python3
"""Check fxlib/c/fxeq.c (Roland's shelving and peaking EQ) against the chip writes Roland's own code makes (Vemu sweeps,
sweep_mfx.py): every joint sweep file mfx-NN-P-Q.json, and every two-parameter group of the 1-D sweeps
that one shelf explains (its frequency line at factory gain and its gain line at factory frequency).

Peaking bands (frequency 0-26, Q 0-5, gain 0-30, three parameters in a row): seven coefficients; the check finds
for each the word pairs that hold it at every measured point.

A shelf band's three coefficients go to three word pairs (L, and R if stereo) in an order the type fixes; the check
finds the order per band and requires it for every value. Gain parameter = dB + offset (15 or 36 in Roland's types).
"""
import glob, itertools, json, os, subprocess, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from paths import PARAMS, SDK, WORK  # noqa: E402
os.makedirs(WORK, exist_ok=True)
EXE = os.path.join(WORK, 'eqprint')
subprocess.run(['gcc', '-O2', '-Wall', '-ffp-contract=off', '-frounding-math', '-o', EXE, os.path.join(SDK, 'fxlib', 'tools', 'eqprint.c'),
                os.path.join(SDK, 'fxlib', 'c', 'fxeq.c'), '-lm'], check=True)
C = {}
for line in subprocess.run([EXE], capture_output=True, text=True, check=True).stdout.splitlines():
    p = line.split()
    n = 4 if p[0] == '2' else 3                 # kind 2 (peaking): f, q, g
    C[tuple(int(x) for x in p[:n])] = [int(x.split(',')[2], 16) for x in p[n:]]
KINDS = {0: ('low', 20), 1: ('high', 9)}
EQ_JOINT = ['mfx-01-2-3-4.json', 'mfx-11-10-11.json', 'mfx-11-7-8.json']   # the joint sweeps of EQ bands


def fields(payload): return [payload & 0x3FF, payload >> 10]


def matches(obs, kind, f, g, order):
    """obs: 10-bit fields of the band's words; True if they hold the coefficients in this order (L, R ...)"""
    want = sum((fields(C[kind, f, g][i]) for i in order), [])
    return len(obs) % 6 == 0 and all(obs[b:b + 6] == want for b in range(0, len(obs), 6))


def explain(points):
    """points: [(f, gain_param_value, obs)]; the (kind, offset, order) that explains all, or None"""
    for kind, (_, nf) in KINDS.items():
        for off in (15, 36):
            for order in itertools.permutations(range(3)):
                if all(f < nf and -36 <= g - off <= 36 and matches(obs, kind, f, g - off, order) for f, g, obs in points):
                    return kind, off, order
    return None


def peak_slots(points):
    """points: [((f, q, g), {word: contents})]; per coefficient, the word pairs holding it at every point"""
    words = set().union(*(st for _, st in points))
    pairs = [(w, '%03X' % (int(w, 16) + 1)) for w in sorted(words) if '%03X' % (int(w, 16) + 1) in words]
    out = []
    for i in range(7):
        out.append([a for a, b in pairs if all(a in st and b in st and
                    [int(st[a], 16) & 0x3FF, int(st[b], 16) & 0x3FF] == fields(C[(2,) + tuple(k)][i]) for k, st in points)])
    covered = {w for i, ws in enumerate(out) for a in ws for w in (a, '%03X' % (int(a, 16) + 1))}
    return out if all(out) else None, len(words - covered)


def low10(vals): return [int(x, 16) & 0x3FF for x in vals]


def main():
    total = bad = 0
    for path in [os.path.join(PARAMS, f) for f in EQ_JOINT]:
        d = json.load(open(path))
        if len(d['params']) == 3:
            slots, extra = peak_slots([(st['set'], dict(zip(d['words'], st['values']))) for st in d['steps']])
            total += 1; bad += slots is None
            print('%s: %d combinations, %s' % (os.path.basename(path), len(d['steps']), 'all exact (peaking; %d words not explained)'
                                               % extra if slots else 'NOT explained'))
            continue
        pts = [(s['set'][0], s['set'][1], low10(s['values'])) for s in d['steps']]
        hit = explain(pts)
        total += 1; bad += hit is None
        print('%s: %d combinations, %s' % (os.path.basename(path), len(pts),
                                           'all exact (%s shelf, gain offset %d, order %s)' % (KINDS[hit[0]][0], hit[1], hit[2]) if hit else 'NOT explained'))
    bands = 0
    for path in sorted(glob.glob(os.path.join(PARAMS, 'mfx-??.json'))):
        d = json.load(open(path)); P = d['params']
        for a, b in itertools.permutations(range(len(P)), 2):
            fp, gp = P[a], P[b]
            if not fp['words'] or sorted(fp['words']) != sorted(gp['words']) or len(gp['words']) % 6: continue
            ws = gp['words']
            pts = [(fp['factory'], g, low10(v)) for g, v in enumerate(gp['values'])]
            pts += [(f, gp['factory'], low10([v[fp['words'].index(w)] for w in ws])) for f, v in enumerate(fp['values'])]
            if explain(pts): bands += 1
    print('1-D sweeps: %d bands are shelves, every value exact' % bands)
    peaks = 0
    for path in sorted(glob.glob(os.path.join(PARAMS, 'mfx-??.json'))):
        P = json.load(open(path))['params']
        for a in range(len(P) - 2):
            band = P[a:a + 3]
            if [x['max'] for x in band] != [26, 5, 30]: continue
            pts = []
            for which, prm in enumerate(band):
                for v, vals in enumerate(prm['values']):
                    key = [x['factory'] for x in band]
                    key[which] = v
                    pts.append((key, dict(zip(prm['words'], vals))))
            slots, extra = peak_slots(pts)
            total += 1; bad += slots is None
            peaks += slots is not None
    print('1-D sweeps: %d peaking bands, every value exact' % peaks)
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
