#!/usr/bin/env python3
"""Make the effect parameter maps (C tables for fxlib/c/fxparam.c) from the Vemu sweeps in ~/.varios/fxsweep/:
multi-effect (mfx-NN files), reverb (rev-NN) and chorus (cho-NN), all three into one file.

usage: gen_params.py --sweep        make every sweep the map is built from (sweep_mfx.py; about an hour on a
                                    many-core PC)
       gen_params.py OUT.c          write the tables (Roland-derived: keep private)
       gen_params.py --needed       list the joint sweeps the map wants that are missing (sweep_mfx.py [--reverb |
                                    --chorus] --joint ...)

Per type, parameters that write common words form a group (a part); each part is one of:
  table   one parameter; per value, the payload of each host transaction Roland's code makes (0x34 word, 0x35
          coefficient pair, 0x36 delay offset), taken from the chip state after that value
  shelf   frequency + gain parameter that fxeq.c's low or high shelf explains at every measured point; per transaction
          the coefficient it takes
  peak    frequency, Q, gain: fxeq.c's peaking EQ
  joint   a small group (at most JOINT_MAX combinations) with a joint sweep: per transaction, payloads per
          combination of the parameters it depends on (slot = bit mask of those, by position in the part)
  code    a group computed by a routine in fxlib/c/fxcode.c (CODE): Roland's code ported
  select  a mode parameter picks which of two parameters drives the transactions (pair sweeps with the mode)
  linear  a pair whose transactions depend on w * value0 + value1 only (from a joint sweep): one column per unit
  none    the rest: not supported yet (fxl_mfx_param returns -2)
"""
import glob, itertools, json, os, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from paths import IMAGE, PARAMS  # noqa: E402
import sweep_mfx  # noqa: E402

JOINT_MAX = 1024
FAMILIES = ('mfx', 'rev', 'cho')    # file prefix; sweep_mfx.KINDS; C table fxl_<family>_types
FAM = 'mfx'                         # the family being built (set by load())
IMAGES = {'mfx': 'roland/mfx', 'rev': 'roland/reverb', 'cho': 'roland/chorus'}
HOST_MODULATED = {8}     # Humanizer: Roland's CPU rewrites its vowel filter all the time (no static map)
CMD = {0: 0x34, 1: 0x35, 2: 0x36}


def payload(mode, a, st):
    """the payload that leaves the chip words st (address -> word) as they are, for one transaction"""
    if mode == 0: return st[a]
    if mode == 3: return st[a] & 0x3FF
    if mode == 1: return (st[a] & 0x3FF) | (st[a + 1] & 0x3FF) << 10
    d = [(st[a + i] >> 23) & 31 for i in range(5)]
    return (d[0] << 3) | (d[1] | (d[2] & 7) << 5) << 8 | ((d[2] >> 3) | d[3] << 2 | (d[4] & 1) << 7) << 16 | (d[4] >> 1) << 24


def unit_words(mode, a): return [a] if mode in (0, 3) else [a, a + 1] if mode == 1 else [a + i for i in range(5)]

FIELD = {0: 'w', 1: 'c', 2: 'd', 3: 'c'}     # the bits a transaction writes: word, 9-0, 27-23 (delay offset), 9-0


def mark_low10(d):
    """0x34 units whose bits 31-10 no measured value of any of their parameters changes: mode 3, a read-modify-write
    of bits 9-0 (Roland's sub_8C029770; another parameter may own the delay offset bits of the same word)"""
    high, delay = {}, set()
    for p in d['params']:
        for m, a in parse_units(p['units']):
            if m == 2: delay.update(unit_words(m, a))
    for p in d['params']:
        if not p['units']: continue
        words = [int(w, 16) for w in p['words']]
        for m, a in parse_units(p['units']):
            if m == 0 and a in words:
                k = words.index(a)
                keep = ~(31 << 23) if a in delay else ~0       # delay offset bits a 0x36 unit writes: not this unit's
                high.setdefault(a, set()).update((int(v[k], 16) & keep) >> 10 for v in p['values'])
    low = {a for a, h in high.items() if len(h) == 1}
    d['low10'] = low
    for p in d['params']:
        p['units'] = ['3:%03X' % a if m == 0 and a in low else '%d:%03X' % (m, a) for m, a in parse_units(p['units'])]
    return d


def parse_units(us): return [(int(u.split(':')[0]), int(u.split(':')[1], 16)) for u in us]


def junits(d, j):
    """a joint sweep's units, with the type's mode-3 units (mark_low10)"""
    return [(3 if m == 0 and a in d.get('low10', ()) else m, a) for m, a in parse_units(j['units'])]


def groups(d):
    par = {}
    def f(x):
        while par.get(x, x) != x: x = par[x]
        return x
    # parameters are coupled when they write the same bits of a word: a coefficient (0x35, bits 9-0) and a delay
    # offset (0x36, bits 27-23) in one word are independent; a full word (0x34) overlaps both
    fields = {}
    for p in d['params']:
        for m, a in parse_units(p['units']):
            for w in unit_words(m, a): fields.setdefault(w, []).append((p['index'], FIELD[m]))
    for w in d['shared']:
        for i, (p, x) in enumerate(fields.get(int(w, 16), [])):
            for q, y in fields[int(w, 16)][:i]:
                if p != q and (x == y or 'w' in (x, y)): par[f(p)] = f(q)
    out = {}
    for p in d['params']: out.setdefault(f(p['index']), []).append(p['index'])
    return sorted(out.values())


def points(d, g):
    """1-D measurements of a group: [(values of g's parameters, chip words)]"""
    P = d['params']
    out = []
    for i in g:
        for v, vals in enumerate(P[i]['values']):
            key = [P[j]['factory'] for j in g]
            key[g.index(i)] = v
            out.append((key, {int(w, 16): int(x, 16) for w, x in zip(P[i]['words'], vals)}))
    return out


_eq = None


def eq():
    global _eq
    if _eq is None:
        import eqcheck
        _eq = eqcheck
    return _eq


def slots(units, pts, coefs):
    """per 0x35 unit, the coefficient index that matches at every point (coefs(key) -> payload list), or None"""
    out = []
    for mode, a in units:
        if mode != 1: return None
        hit = None
        for i in range(len(coefs(pts[0][0]))):
            if all(a not in st or a + 1 not in st or payload(1, a, st) == coefs(k)[i] for k, st in pts):
                hit = i
                break
        if hit is None: return None
        out.append(hit)
    return out


def eq_part(d, g, units):
    P = d['params']
    pts = points(d, g)
    C = eq().C
    if len(g) == 2:
        for kind, nf in ((0, 20), (1, 9)):
            for off in (15, 36):
                for fp, gp in ((0, 1), (1, 0)):
                    if P[g[fp]]['max'] > nf - 1: continue
                    def coefs(k, kind=kind, off=off, fp=fp, gp=gp):
                        f, gain = k[fp], k[gp] - off
                        return C.get((kind, min(f, nf - 1), max(-36, min(36, gain))))
                    if any(coefs(k) is None for k, _ in pts): continue
                    s = slots(units, pts, coefs)
                    if s is not None:
                        return {'kind': ('low', 'high')[kind], 'params': [g[fp], g[gp]], 'offset': off, 'slot': s}
    if len(g) == 3 and [P[i]['max'] for i in g] == [26, 5, 30]:
        s = slots(units, pts, lambda k: C[(2,) + tuple(k)])
        if s is not None: return {'kind': 'peak', 'params': list(g), 'offset': 0, 'slot': s}
    return None


def _stride(radix, k):
    out = 1
    for r in radix[k + 1:]: out *= r
    return out


def combos(d, g): return eval('*'.join(str(d['params'][i]['max'] + 1) for i in g))


def linear_cols(r1, cols):
    """columns over a pair's combinations (value0 * r1 + value1) that are functions of w * value0 + value1 for some
    w < r1 (Roland computes one quantity from both: pitch shifters' coarse + fine, ...): (w, columns by that key)"""
    n = len(cols[0])
    for w in range(1, r1):
        key = [w * (i // r1) + i % r1 for i in range(n)]
        out = []
        for col in cols:
            c = {}
            if any(c.setdefault(k, x) != x for k, x in zip(key, col)): break
            out.append([c[k] for k in range(max(key) + 1)])
        else:
            return w, out
    return None


def linear_part(d, g, path):
    """a pair with a joint sweep, as one linear part"""
    j = json.load(open(path))
    ws = [int(w, 16) for w in j['words']]
    units = junits(d, j)
    cols = [[payload(m, a, dict(zip(ws, [int(x, 16) for x in s['values']]))) for s in j['steps']] for m, a in units]
    lin = linear_cols(d['params'][g[1]]['max'] + 1, cols)
    return lin and {'kind': 'linear', 'params': g, 'units': units, 'columns': lin[1], 'offset': lin[0]}


def pair_files(t):
    """the type's pair sweeps: {(a, b): file}"""
    out = {}
    for f in glob.glob(os.path.join(PARAMS, '%s-%02d-*-*.json' % (FAM, t))):
        ps = [int(x) for x in os.path.basename(f)[:-5].split('-')[2:]]
        if len(ps) == 2: out[tuple(ps)] = f
    return out


_pair_cache = {}


def pair_columns(d, a, b, f):
    """{unit: column over the pair's combinations} of a pair sweep"""
    if f not in _pair_cache:
        j = json.load(open(f))
        ws = [int(x, 16) for x in j['words']]
        _pair_cache[f] = {u: [payload(u[0], u[1], dict(zip(ws, [int(x, 16) for x in st['values']]))) for st in j['steps']]
                          for u in junits(d, j)}
    return _pair_cache[f]


def one_d(p, u):
    """a unit's payloads by the parameter's value, from its 1-D sweep"""
    return [payload(u[0], u[1], {int(x, 16): int(y, 16) for x, y in zip(p['words'], vals)}) for vals in p['values']]


def row_value(p, u, m, pair_value):
    """the payload for value m of a mode-like parameter p when a pair sweep shows a constant row: pair sweeps start
    from the load state, so the 1-D sweep decides. If the 1-D step to m left the unit as the step before and the
    pair row kept another value, Roland writes nothing for m (FXL_NO_WRITE)"""
    col = one_d(p, u)
    prev = col[p['max']] if m == p['factory'] else col[m - 1] if m else None
    return NO_WRITE if col[m] == prev and col[m] != pair_value else col[m]


NO_WRITE = 0xFFFFFFFF


def select_of(P, q, col):
    """a pair column (q[0] * range(q[1]) + q[1]) where q[0] has a few values and each of its rows is constant or
    the same function of q[1]: as a select part (key, column), else None"""
    a, b = q
    if P[a]['max'] >= 16: return None
    rb = P[b]['max'] + 1
    rows = [col[m * rb:(m + 1) * rb] for m in range(P[a]['max'] + 1)]
    per = [0 if len(set(r)) == 1 else 1 for r in rows]
    if not any(per): return None
    seg = sum((r if k else [r[0]] for r, k in zip(rows, per)), [])
    return ('select', a, b, b) + tuple(per), seg


# groups the pair sweeps explain wrongly (none now: Amp Simulator's Volume words, which keep their value above
# volume 16, are fxl_code_amp_volume)
NO_SPLIT = set()


def split_parts(d, g):
    """a group too large for one joint sweep: pair sweeps (sweep_mfx.py --joint T A B) show what each transaction
    really depends on, and the group becomes parts by those dependencies (a parameter may be in several parts):
    one parameter: table; two: joint or linear; a mode parameter that picks which of two parameters drives the
    transaction: select. Returns the parts, or the pair sweeps still missing (a tuple), or None"""
    t, P = d['type'], d['params']
    if t in NO_SPLIT: return None
    writers = {}
    for i in g:
        for u in parse_units(P[i]['units']): writers.setdefault(u, []).append(i)
    us = sorted(writers)
    for x in us:                         # different transactions on the same bits: no
        for y in us:
            if x < y and set(unit_words(*x)) & set(unit_words(*y)) and \
                    (0 in (x[0], y[0]) or FIELD[x[0]] == FIELD[y[0]]): return None
    pairs = set()
    for w in writers.values():
        if len(w) == 2: pairs.add(tuple(w))
        elif len(w) == 3:                # one of them a mode: pairs of it with the other two
            s_ = min(w, key=lambda i: P[i]['max'])
            if P[s_]['max'] >= 16: return None
            pairs |= {tuple(sorted((s_, x))) for x in w if x != s_}
        elif len(w) > 3: return None
    pairs = sorted(pairs)
    missing = [q for q in pairs if not os.path.exists(joint_path(t, list(q))) and not os.path.exists(joint_path(t, list(q[::-1])))]
    if missing: return tuple(missing)
    files = {q: f for q, f in pair_files(t).items() if set(q) & set(g)}
    def varies(col, a, b, k):            # does the column depend on parameter k (0: a, 1: b) of the pair?
        rb = P[b]['max'] + 1
        if k == 0: return any(col[n] != col[n % rb + P[a]['factory'] * rb] for n in range(len(col)))
        return any(col[n] != col[n - n % rb + P[b]['factory']] for n in range(len(col)))
    by = {}                              # (kind key) -> [(unit, column)]
    for u, w in writers.items():
        cover = {q: pair_columns(d, q[0], q[1], f)[u] for q, f in files.items() if u in pair_columns(d, q[0], q[1], f)}
        dep = set()
        for (a, b), col in cover.items():
            if varies(col, a, b, 0): dep.add(a)
            if varies(col, a, b, 1): dep.add(b)
        # a pair sweep starts from the load state, so a mode's first rows can hide a write: a writer whose 1-D
        # column changes counts too
        dep |= {i for i in w if len(set(one_d(P[i], u))) > 1}
        if not dep: dep = {w[0]}
        if len(dep) == 1:
            i = next(iter(dep))
            col = one_d(P[i], u) if i in w else None
            if col is None:              # driven by a parameter outside the 1-D writers: the pair sweep's slice
                (a, b), c = next((q, c) for q, c in cover.items() if i in q)
                rb = P[b]['max'] + 1
                col = c[P[a]['factory'] * rb:(P[a]['factory'] + 1) * rb] if i == b else c[P[b]['factory']::rb]
            by.setdefault(('table', i), []).append((u, col))
        elif len(dep) == 2:
            q = tuple(sorted(dep))
            q = q if q in cover else q[::-1]
            if q not in cover: return None
            col = list(cover[q])
            rb = P[q[1]]['max'] + 1
            for m in range(P[q[0]]['max'] + 1):  # rows that do not change with the second parameter: from the 1-D sweep
                if q[0] in w and len(set(col[m * rb:(m + 1) * rb])) == 1:
                    col[m * rb:(m + 1) * rb] = [row_value(P[q[0]], u, m, col[m * rb])] * rb
            sel = select_of(P, q, col)
            if sel: by.setdefault(sel[0], []).append((u, sel[1]))
            else: by.setdefault(('pair',) + q, []).append((u, col))
        elif len(dep) == 3:              # select: one parameter (a few values) picks the driver
            sel = [s_ for s_ in dep if P[s_]['max'] < 8 and all(tuple(sorted((s_, x))) in cover or (s_, x) in cover
                                                                 for x in dep - {s_})]
            if not sel: return None
            s_ = sel[0]
            drv = sorted(dep - {s_})
            seg, per = [], []
            for m in range(P[s_]['max'] + 1):
                who = []
                for k, x in enumerate(drv):
                    q = (s_, x) if (s_, x) in cover else (x, s_)
                    c, rb = cover[q], P[q[1]]['max'] + 1
                    part = c[m * rb:(m + 1) * rb] if q[0] == s_ else c[m::P[s_]['max'] + 1]
                    if len(set(part)) > 1: who.append((k + 1, part))
                if len(who) > 1: return None
                per.append(who[0][0] if who else 0)
                seg += who[0][1] if who else [row_value(P[s_], u, m, part[0]) if s_ in w else part[0]]
            by.setdefault(('select', s_) + tuple(drv) + tuple(per), []).append((u, seg))
        else:
            return None
    parts = []
    for key, uc in sorted(by.items()):
        units, cols = [u for u, _ in uc], [c for _, c in uc]
        if key[0] == 'table':
            parts.append({'kind': 'table', 'params': [key[1]], 'units': units, 'columns': cols})
        elif key[0] == 'select':
            n = P[key[1]]['max'] + 1
            parts.append({'kind': 'select', 'params': list(key[1:4]), 'units': units, 'columns': cols, 'slot': list(key[4:4 + n])})
        elif combos(d, key[1:]) <= JOINT_MAX:
            parts.append({'kind': 'joint', 'params': list(key[1:]), 'units': units, 'columns': cols, 'dep': [3] * len(units)})
        else:                            # linear, a weight per unit: one part per weight
            byw = {}
            for u, c in zip(units, cols):
                lin = linear_cols(P[key[2]]['max'] + 1, [c])
                if not lin: return None
                byw.setdefault(lin[0], []).append((u, lin[1][0]))
            for w_, uc2 in sorted(byw.items()):
                parts.append({'kind': 'linear', 'params': list(key[1:]), 'units': [u for u, _ in uc2],
                              'columns': [c for _, c in uc2], 'offset': w_})
    return parts


def joint_path(t, g): return os.path.join(PARAMS, '%s-%02d-%s.json' % (FAM, t, '-'.join(map(str, g))))


# Graphic EQ (type 2): Roland's band address table (0x8C1FA924 / 0x8C1FA95C) gives the 500 Hz band (parameter 3) the
# 355 Hz band's words, so its 500 Hz filter is never written (fxlib/README.md). Parameters 2 and 3 are made here
# from Roland's band routine sub_8C02ABE0 (emulated; exact against Roland's writes) with the corrected addresses:
# (parameter, band, left words, right words) in the routine's slot order; slot 4 (the section head) it never writes.
GEQ_BANDS = [(2, 1, [0x606, 0x60A, 0x616, 0x60C, None, 0x608, 0x61C], [0x60E, 0x612, 0x619, 0x614, None, 0x610, 0x61F]),
             (3, 2, [0x622, 0x626, 0x632, 0x628, None, 0x624, 0x638], [0x62A, 0x62E, 0x635, 0x630, None, 0x62C, 0x63B])]


def geq_band(band, gain):
    """sub_8C02ABE0: the band's coefficients (value, shift) per slot, for gain 0-30"""
    import struct
    img = open(IMAGE, 'rb').read()
    rd = lambda a, f, n=1: struct.unpack_from('<%d%s' % (n, f), img, a - 0x8C000000)
    coefs, gains = rd(0x8C02AC98, 'I')[0], rd(0x8C02AC9C, 'I')[0]
    gain = min(gain, 30)
    ps = rd(coefs + min(gain, 15) * 8 + band * 0x80, 'h', 4)
    g = rd(gains + gain * 4, 'i')[0]
    a = abs(g)
    sp = ((0x7FFF if g > 0 else -0x8000), 3) if a > 0x80000 else (int(g / 16), 3) if a >= 0x20000 else \
        (int(g / 4), 2) if a >= 0x10000 else (int(g / 2), 1) if a >= 0x8000 else (g, 0)
    return {3: (ps[2], 2), 5: (ps[3], 0), 2: (ps[1], 0), 0: (ps[0], 0), 1: (ps[0], 0), 6: sp}


def coef_payload(c):
    v, sh = c[0] & 0xFFFF, c[1]
    return ((sh << 8) | (v >> 8)) | (((sh << 8) | ((v & 0xFF) >> 1)) << 10)


def geq_parts(d):
    parts = []
    for param, band, left, right in GEQ_BANDS:
        units, cols = [], []
        for slot in (3, 5, 2, 0, 1, 6):                  # Roland's order of writes
            for words in (left, right):
                units.append((1, words[slot]))
                cols.append([coef_payload(geq_band(band, v)[slot]) for v in range(d['params'][param]['max'] + 1)])
        parts.append({'kind': 'table', 'params': [param], 'units': units, 'columns': cols})
    return parts


# Groups computed by code in fxlib/c/fxcode.c: type -> [(parameters, routine, units the routine writes itself)];
# the part's table holds the other units of param[0], by its value (program words a mode change rewrites)
# or, with a list of units instead of a set: the part's units are those, each column the unit's payload at factory
# values (the routine keeps its bits Roland's routine keeps)
CODE = {11: [([0, 1, 2, 3, 4], 'fxl_code_stereo_delay', {0x5C8, 0x5CB, 0x632, 0x634, 0x640, 0x642})],
        38: [([8, 9, 10, 11], 'fxl_code_phonograph', [(0, 0x631), (0, 0x647), (0, 0x664)])],
        15: [([5, 7], 'fxl_code_bpd_taps', [(2, a) for a in (0x662, 0x675, 0x688, 0x69B, 0x6AE)])],
        20: [([0, 1, 2], 'fxl_code_flanger_depth', [(1, 0x5D4)])],
        6: [([3, 4], 'fxl_code_amp_volume', [(0, a) for a in (0x609, 0x60C, 0x5F2, 0x60B, 0x60A, 0x639)])],
        3: [([0, 1, 2, 5], 'fxl_code_resonant_filter', [(1, 0x5E7), (1, 0x5E9), (1, 0x63D), (1, 0x6BB)])],
        19: [([0, 1], 'fxl_code_hexa_predelay', [(1, a) for a in (0x5E3, 0x5F5, 0x60A, 0x61D, 0x631, 0x645)]),
             ([3, 4], 'fxl_code_hexa_depth', [(1, a) for a in (0x5DF, 0x5F3, 0x607, 0x61B, 0x62F, 0x643)])]}


# reverb: the same, routines in fxlib/c/fxrev.c
TRIPLES = lambda *xs: [(3, a) for x in xs for a in x]      # sub_8C02BCE0: low 10 bits (mode 3)
ROOM2_UNITS = [(1, 0x49D)] + [x for k in range(12) for x in [(1, (0x53B, 0x546, 0x551, 0x55C, 0x567, 0x572, 0x57D, 0x588,
                0x593, 0x59E, 0x5A9, 0x5B5)[k])] + [(3, a) for a in (0x4AA, 0x4F2, 0x4A9, 0x4F1, 0x4B6, 0x4FE, 0x4B5, 0x4FD,
                0x4C2, 0x50A, 0x4C1, 0x509, 0x4CE, 0x516, 0x4CD, 0x515, 0x4DA, 0x522, 0x4D9, 0x521, 0x4E5, 0x52D, 0x4E6,
                0x52E)[2 * k:2 * k + 2]]]
ROOM3_UNITS = ([(1, a) for a in (0x4E7, 0x511, 0x577, 0x5A1, 0x4A1, 0x4A4)] +
               [(3, a) for a in (0x4F0, 0x4FC, 0x51A, 0x526, 0x580, 0x58C, 0x5AA, 0x5B6, 0x4E6, 0x4F9, 0x510, 0x523, 0x576,
                                 0x589, 0x5A0, 0x5B3, 0x540, 0x4DA, 0x546, 0x4E0, 0x4B0, 0x54C, 0x4B6, 0x558, 0x55E, 0x4BC,
                                 0x564, 0x4C8, 0x4CE, 0x56A, 0x4D4, 0x570)])
NL_DELAY = list(range(0x4A6, 0x591, 6)) + [0x596, 0x59C, 0x470, 0x476, 0x488, 0x48E]
NL_UNITS = ([(3, a) for a in (0x5A0, 0x5A6)] + [(2, a) for a in NL_DELAY] + [(3, a) for a in range(0x4B0, 0x59B, 6)] +
            [(3, a + i) for a in range(0x4C3, 0x59C, 0x18) for i in range(4)])
REV_CODE = {1: [([7, 8, 12, 14], 'fxl_code_room1_time', [(1, a) for a in (0x4C8, 0x4C6, 0x4B0, 0x534, 0x4CE, 0x56A, 0x54C)] +
                 TRIPLES((0x4EC, 0x4F4, 0x4F3), (0x4D4, 0x4DC, 0x4DB), (0x570, 0x578, 0x577), (0x552, 0x55A, 0x559),
                         (0x4B6, 0x4BD, 0x4BE), (0x595, 0x598, 0x597)))],
            4: [([7, 8, 12, 14], 'fxl_code_hall1_time', [(1, a) for a in (0x51F, 0x47C, 0x522, 0x47E)] +
                 TRIPLES((0x518, 0x512, 0x513), (0x4E5, 0x4E9, 0x4E8), (0x5AE, 0x5AA, 0x5A9), (0x57D, 0x57F, 0x57E),
                         (0x51D, 0x511, 0x50B), (0x4F5, 0x4F1, 0x4F4), (0x4EF, 0x4EB, 0x4ED), (0x5B3, 0x5A7, 0x5A1),
                         (0x58B, 0x587, 0x58A), (0x585, 0x581, 0x583)))],
            2: [([7, 10], 'fxl_code_room2_time', ROOM2_UNITS)],
            5: [([7, 10], 'fxl_code_hall2_time', ROOM2_UNITS)],
            3: [([7, 10, 12], 'fxl_code_room3', ROOM3_UNITS)],
            6: [([7, 10, 12], 'fxl_code_hall3', ROOM3_UNITS)],
            7: [([7, 10, 12], 'fxl_code_garage', ROOM3_UNITS)],
            9: [(list(range(10, 19)), 'fxl_code_nonlinear', NL_UNITS)],
            10: [([0, 1, 2, 3, 4], 'fxl_code_rev_delay', {0x46F, 0x472, 0x4DD, 0x4DF, 0x4EB, 0x4ED})],
            8: [([7, 8, 12, 14], 'fxl_code_plate_time', [(1, a) for a in (0x59B, 0x59D, 0x4BC, 0x4A4, 0x50A, 0x5A9)] +
                 TRIPLES((0x4AA, 0x4AF, 0x4B1), (0x528, 0x52F, 0x52D), (0x4C2, 0x4C7, 0x4C9), (0x5A0, 0x5A8, 0x5A7),
                         (0x5AC, 0x5B2, 0x5B3)))]}
CODES = {'mfx': CODE, 'rev': REV_CODE, 'cho': {}}


def code_parts(d, parts):
    out = []
    for ps, fn, own in CODES[FAM].get(d['type'], []):
        if not isinstance(own, list): parts = [p for p in parts if not set(p['params']) & set(ps)]
        if isinstance(own, list):        # the type's other parts stay (build_type_measured left these units out)
            st = {}
            for i in ps:
                q = d['params'][i]
                st.update({int(w, 16): int(x, 16) for w, x in zip(q['words'], q['values'][q['factory']])})
            out.append({'kind': 'code', 'params': ps, 'units': own, 'columns': [[payload(m, a, st)] for m, a in own], 'code': fn})
            continue
        p0 = d['params'][ps[0]]
        units = [u for u in parse_units(p0['units']) if not (u[0] == 1 and u[1] in own)]
        cols = [[payload(m, a, {int(w, 16): int(x, 16) for w, x in zip(p0['words'], vals)}) for vals in p0['values']]
                for m, a in units]
        out.append({'kind': 'code', 'params': ps, 'units': units, 'columns': cols, 'code': fn})
    return parts + out


def load_fixes(t, parts):
    """[(unit, payload)]: the transactions of the type's parts whose payload differs between the program image
    (roland/mfx/, recorded at some tempo) and Roland's state after loading the type at tempo 0 (params/load.json)"""
    path = os.path.join(PARAMS, 'load.json' if FAM == 'mfx' else 'load-%s.json' % FAM)
    if not parts or not os.path.exists(path): return []
    import build
    load = {int(a, 16): int(v, 16) for a, v in json.load(open(path)).get(str(t), {}).items()}
    if not load: return []
    img = build.words(build.find('%s/%d' % (IMAGES[FAM], t)))
    out = []
    for u in sorted({u for p in parts for u in p['units']}):
        if all(w in load for w in unit_words(*u)):
            x = payload(u[0], u[1], load)
            if x != payload(u[0], u[1], {w: img.get(w, 0) for w in unit_words(*u)}): out.append((u, x))
    return out


def runtime_tables():
    """Roland's tables the routines in fxcode.c use"""
    import struct
    img = open(IMAGE, 'rb').read()
    rd = lambda a, f, n=1: struct.unpack_from('<%d%s' % (n, f), img, a - 0x8C000000)
    fb = rd(0x8C02BF44, 'I')[0]
    return ['const uint16_t fxl_rt_time[106] = { %s };' % ', '.join(map(str, rd(0x8C1F3F5A, 'H', 106))),
            'const uint16_t fxl_rt_time_max = %d;' % rd(0x8C1F402C, 'H')[0],
            'const int16_t fxl_rt_note[16] = { %s };' % ', '.join(map(str, rd(0x8C1F3614, 'h', 16))),
            'const int16_t fxl_rt_feedback[99] = { %s };' % ', '.join(map(str, rd(fb, 'h', 99))),
            'const int16_t fxl_rt_predelay[101] = { %s };' % ', '.join(map(str, rd(0x8C1F3E90, 'h', 101))),
            'const uint16_t fxl_rt_lfo_depth[112] = { %s };' % ', '.join(map(str, rd(0x8C1F3DB0, 'H', 112))),
            'const int8_t fxl_rt_rf_range[12] = { %s };' % ', '.join(map(str, rd(0x8C1FD2B2, 'b', 12))),
            'const uint16_t fxl_rt_rf_cutoff[53] = { %s };' % ', '.join(map(str, rd(0x8C1FD248, 'H', 53))),
            'const uint16_t fxl_rt_rf_base[6] = { %s };' % ', '.join(map(str, rd(0x8C1FD21C, 'H', 24)[::4])),
            'const uint16_t fxl_rt_rf_q[53] = { %s };' % ', '.join(map(str, rd(0x8C1FD2BE, 'H', 53))),
            'const int8_t fxl_rt_amp_volume[404] = { %s };' % ', '.join(map(str, rd(0x8C1F9CA6, 'b', 404))),
            'const int8_t fxl_rt_amp_case[4][101] = { %s };' % ', '.join('{ %s }' % ', '.join(map(str, rd(a, 'b', 101)))
                                                              for a in (0x8C1F9E3A, 0x8C1F9E9F, 0x8C1F9F04, 0x8C1F9F69)),
            'const int32_t fxl_rt_rev_time[64] = { %s };' % ', '.join(map(str, rd(0x8C1F4510, 'i', 64))),
            'const int32_t fxl_rt_rev_time80[80] = { %s };' % ', '.join(map(str, rd(0x8C1F4610, 'i', 80))),
            'const int16_t fxl_rt_rev3_row[3][160] = { %s };' % ', '.join('{ %s }' % ', '.join(map(str, rd(a, 'h', 160)))
                                                                          for a in (0x8C209564, 0x8C2096A4, 0x8C2097E4)),
            'const uint8_t fxl_rt_rev3_density[100] = { %s };' % ', '.join(map(str, rd(0x8C209924, 'B', 100))),
            'const uint16_t fxl_rt_nl_tap[40] = { %s };' % ', '.join(map(str, rd(0x8C207E3C, 'H', 40))),
            'const uint32_t fxl_rt_nl_base[8] = { %s };' % ', '.join(map(str, rd(0x8C207D2C, 'I', 8))),
            'const int16_t fxl_rt_nl_end[11][4] = { %s };' % ', '.join('{ %s }' % ', '.join(map(str, rd(0x8C207E8C + 8 * i, 'h', 4)))
                                                                     for i in range(11)),
            'const int16_t fxl_rt_rev2_delay[2][120] = { { %s }, { %s } };' % (', '.join(map(str, rd(0x8C208AEC, 'h', 120))),
                                                                              ', '.join(map(str, rd(0x8C208C2C, 'h', 120)))),
            'const uint16_t fxl_rt_lfo[112] = { %s };' % ', '.join(map(str, rd(LFO_RATES, 'H', 112)))]


def _rd(a, f, n=1):
    import struct
    img = open(IMAGE, 'rb').read()
    return struct.unpack_from('<%d%s' % (n, f), img, a - 0x8C000000)


LFO_RATES = 0x8C1F3974      # sub_8C02BEC0: LFO rate values 0-111 (synced 112-127: sub_8C02B2E0)
NOTES = 0x8C1F3614          # note lengths of the synced values, 480 = whole note
TIME_MAX = 0x8C1F402C
SYNC_TEMPO = 12000          # the tempo of the second 1-D sweep (params/tempo-12000), that shows the synced values

# Tempo-synced values: the last 16 values of a rate or time parameter are note lengths 0-15. Form byte of a unit
# (fxl_synced in fxcode.c): bits 0-1 coefficient shift, bits 2-4 kind, bit 5 delay offset (host command 0x36: the
# offset at tempo 0, the cap, moved by (samples - cap) << 5) instead of a coefficient.
SYNC_KINDS = {1: 'LFO rate (sub_8C02B2E0, at most 0x7FFF)', 2: 'samples, at most the time maximum (sub_8C02C030)',
              3: 'samples, at most twice the time maximum (sub_8C02C0C0)', 4: 'samples, at most 22050'}


def _rz(x):
    """round an exact value toward zero to float32 (Roland runs with FPSCR RM = 1)"""
    import struct
    from fractions import Fraction
    f = struct.unpack('<f', struct.pack('<f', float(x)))[0]
    if abs(Fraction(f)) > abs(x):
        bits = struct.unpack('<I', struct.pack('<f', f))[0] - 1
        f = struct.unpack('<f', struct.pack('<I', bits))[0]
    return Fraction(f)


def sync_value(kind, note, tempo):
    from fractions import Fraction as F
    n, t = _rd(NOTES, 'h', 16)[note], tempo * 120
    if kind == 1:
        x = _rz(_rz(F(t) / _rz(F(n) * 264600000)) * 134217728)
        return min(2 if x < 2 else int(x), 0x7FFF)
    cap = {2: _rd(TIME_MAX, 'H')[0], 3: _rd(TIME_MAX, 'H')[0] * 2 & 0xFFFF, 4: 22050}[kind]
    if not t: return cap
    x = _rz(_rz(_rz(F(n) * 6000) / t) * 44100)
    return min(1 if x < 1 else int(x), cap)


def sync_payload(form, note, tempo, base):
    v = sync_value(form >> 2 & 7, note, tempo)
    if form & 32:                   # base is the cap's offset (tempo 0): move it by the difference
        b = [(base >> 8 * i) & 255 for i in range(4)]
        n = sum(x << 5 * i for i, x in enumerate([b[0] >> 3, b[1] & 31, (b[1] >> 5) | ((b[2] & 3) << 3), (b[2] >> 2) & 31,
                                                  (b[2] >> 7) | ((b[3] & 15) << 1)]))
        n += (v - sync_value(form >> 2 & 7, note, 0)) << 5
        dd = [(n >> 5 * i) & 31 for i in range(5)]
        return (dd[0] << 3) | (dd[1] | (dd[2] & 7) << 5) << 8 | ((dd[2] >> 3) | dd[3] << 2 | (dd[4] & 1) << 7) << 16 | (dd[4] >> 1) << 24
    return coef_payload((v, form & 3))


def sync_forms(d, part):
    """tempo-synced values of a single-parameter table part: (first synced value, per unit form byte, 0 = from the
    column), when the sweep at SYNC_TEMPO shows such values and Roland's converters explain them at both tempos"""
    i = part['params'][0]
    p = d['params'][i]
    path = sync_path(d)
    if p['max'] < 16 or not os.path.exists(path): return None
    q = json.load(open(path))['params'][i]
    lo = p['max'] - 15
    base_t, other_t = SWEEP_TEMPO[FAM], SYNC_TEMPO if FAM == 'mfx' else 0
    forms = []
    for (m, a), col in zip(part['units'], part['columns']):
        at = [payload(m, a, {int(w, 16): int(x, 16) for w, x in zip(q['words'], q['values'][v])})
              if a in [int(w, 16) for w in q['words']] else col[v] for v in range(p['max'] + 1)]
        if at == col:
            forms.append(0)
            continue
        if at[:lo] != col[:lo]: return None
        b0 = col[lo] if base_t == 0 else at[lo]            # the payload at tempo 0: a delay form's base
        cand = [k << 2 | sh for k in SYNC_KINDS for sh in range(4)] if m == 1 else \
               [32 | k << 2 for k in SYNC_KINDS] if m == 2 else []
        hit = [f for f in cand if all(sync_payload(f, v - lo, other_t, b0) == at[v] and
                                      sync_payload(f, v - lo, base_t, b0) == col[v] for v in range(lo, p['max'] + 1))]
        if not hit: return None
        forms.append(hit[0])
        col[lo] = b0                                     # fxl_synced takes the tempo-0 payload as the base
    return lo, forms


# the tempo of the main sweeps: Mod-ARP leaves the multi-effect's at 0 and the reverb's at 120.00 BPM; the chorus's
# word (0x8C38703A) holds 54464 there (cause unknown; the only tempo that explains all 16 synced Rate values); the
# second sweep that shows the synced values: params/tempo-12000 (multi-effect), params/tempo-0 (reverb, chorus)
SWEEP_TEMPO = {'mfx': 0, 'rev': 12000, 'cho': 54464}


def sync_path(d):
    return os.path.join(PARAMS, 'tempo-%d' % (SYNC_TEMPO if FAM == 'mfx' else 0), '%s-%02d.json' % (FAM, d['type']))


def build_type(d):
    parts = code_parts(d, build_type_fixed(d))
    for part in parts:
        if part['kind'] == 'select':     # the drivers' synced values (one driver per part)
            drv = sorted({part['params'][k] for k in part['slot'] if k})
            if len(drv) == 1:            # the column segment of the first value of the selector that drives
                P, k = d['params'], 0
                m = next(m for m, x in enumerate(part['slot']) if x)
                for x in part['slot'][:m]: k += P[part['params'][x]]['max'] + 1 if x else 1
                n = P[drv[0]]['max'] + 1
                f = sync_forms(d, {'params': drv, 'units': part['units'], 'columns': [c[k:k + n] for c in part['columns']]})
                if f and any(f[1]): part['sync'], part['form'] = f
        if part['kind'] == 'table':
            f = sync_forms(d, part)
            if f and any(f[1]): part['sync'], part['form'] = f
            elif len(part['params']) == 1 and d['params'][part['params'][0]]['max'] >= 16 and \
                    os.path.exists(sync_path(d)):
                print('type %2d: param %d: tempo-dependent values not explained' % (d['type'], part['params'][0]),
                      file=sys.stderr) if sync_forms(d, part) is None else None
    return parts


def build_type_fixed(d):
    t, P = d['type'], d['params']
    if FAM == 'mfx' and t == 2:
        rest = dict(d, shared={w: ps for w, ps in d['shared'].items() if not set(ps) & {2, 3}})
        parts = [p for p in build_type_measured(rest) if not set(p['params']) & {2, 3}]
        return parts + geq_parts(d)
    return build_type_measured(d)


def build_type_measured(d):
    t, P = d['type'], d['params']
    if FAM == 'mfx' and t in HOST_MODULATED:
        units = sorted(set(sum((parse_units(p['units']) for p in P), [])))
        return [{'kind': 'none', 'params': [p['index'] for p in P], 'units': units, 'combinations': 0}]
    parts = []
    owned = {u for _, _, own in CODES[FAM].get(t, []) if isinstance(own, list) for u in own}
    if owned:                            # units a routine in fxcode.c writes: out of the measured parts
        bits = {(w, FIELD[m]) for m, a in owned for w in unit_words(m, a)}   # the routine writes these bits
        mine = lambda u: any((w, FIELD[u[0]]) in bits or (w, 'w') in bits or (u[0] == 0 and (w, f) in bits)
                             for w in unit_words(*u) for f in 'cd')
        d = dict(d, params=[dict(p, units=[x for x in p['units'] if not mine(parse_units([x])[0])]) for p in P])
        P = d['params']
    for g in groups(d):
        units = sorted(set(sum((parse_units(P[i]['units']) for i in g), [])))
        if not units: continue                       # writes nothing
        if len(g) == 1:
            p = P[g[0]]
            cols = []
            for mode, a in units:
                col = []
                for vals in p['values']:
                    st = {int(w, 16): int(x, 16) for w, x in zip(p['words'], vals)}
                    col.append(payload(mode, a, st))
                cols.append(col)
            parts.append({'kind': 'table', 'params': g, 'units': units, 'columns': cols})
            continue
        e = eq_part(d, g, units)
        if e:
            e['units'] = units
            parts.append(e)
            continue
        jp = joint_path(t, g)
        lin = linear_part(d, g, jp) if len(g) == 2 and combos(d, g) > JOINT_MAX and os.path.exists(jp) else None
        if lin:
            parts.append(lin)
            continue
        if combos(d, g) <= JOINT_MAX and os.path.exists(jp):
            j = json.load(open(jp))
            ju = junits(d, j)
            cols = []
            for mode, a in ju:
                cols.append([payload(mode, a, {int(w, 16): int(x, 16) for w, x in zip(j['words'], s['values'])})
                             for s in j['steps']])
            radix = [P[i]['max'] + 1 for i in g]
            deps, small = [], []
            for col in cols:                         # keep only the parameters this unit depends on
                dep = [k for k in range(len(g)) if any(
                    col[n] != col[n - (n // _stride(radix, k) % radix[k]) * _stride(radix, k)] for n in range(len(col)))]
                keep = [n for n in range(len(col)) if all(n // _stride(radix, k) % radix[k] == 0 for k in range(len(g)) if k not in dep)]
                deps.append(sum(1 << k for k in dep))
                small.append([col[n] for n in keep])
            parts.append({'kind': 'joint', 'params': g, 'units': ju, 'columns': small, 'dep': deps})
            continue
        sp = split_parts(d, g)
        if isinstance(sp, list):
            parts += sp
            continue
        parts.append({'kind': 'none', 'params': g, 'units': units, 'combinations': combos(d, g), 'pairs': sp or []})
    return parts


# parameters whose first commit after a change makes Roland reload the type's program (reverb Delay's mode,
# sub_8C0491A0 returns -1 once): the sweep sees every program word written, most with the same value at each setting
RELOAD = {('rev', 10): [0]}


def drop_reload(d, i):
    """leave out the units of parameter i whose payload is the same at every value (the reload's rewrites)"""
    p = d['params'][i]
    sts = [{int(w, 16): int(x, 16) for w, x in zip(p['words'], vals)} for vals in p['values']]
    keep = [u for u in p['units'] if len({payload(*parse_units([u])[0], st) for st in sts}) > 1]
    d['params'][i] = dict(p, units=keep)
    for w in list(d['shared']):
        if i in d['shared'][w] and not any(int(w, 16) in unit_words(*parse_units([u])[0]) for u in keep):
            d['shared'][w] = [q for q in d['shared'][w] if q != i]


def load(fam='mfx'):
    """{type: (sweep, parts)} of one family (FAM stays set to it)"""
    global FAM
    FAM = fam
    out = {}
    for path in sorted(glob.glob(os.path.join(PARAMS, '%s-??.json' % fam))):
        d = mark_low10(json.load(open(path)))
        for i in RELOAD.get((fam, d['type']), ()):
            drop_reload(d, i)
        out[d['type']] = (d, build_type(d))
    return out


def load_all(): return {f: load(f) for f in FAMILIES}


def write_c(path, fams):
    """fams: {family: {type: (sweep, parts)}} (load_all())"""
    global FAM
    codes = sorted({p['code'] for types in fams.values() for _, parts in types.values() for p in parts if 'code' in p})
    pool, lines, rows = {}, ['/* Generated by fxlib/tools/gen_params.py from ~/.varios/fxsweep/: do not edit. Roland-derived:'
                             ' private. */', '#include "fxlib.h"', ''], []
    lines += ['void %s(const fxl_part *p, const uint8_t *value, int changed);' % c for c in codes]
    def column(col):
        key = tuple(col)
        if key not in pool:
            pool[key] = 'c%d' % len(pool)
            lines.append('static const uint32_t %s[] = { %s };' % (pool[key], ', '.join('0x%X' % x for x in col)))
        return pool[key]
    stats = {}
    lines += runtime_tables() + ['']
    kinds = {'code': 'FXL_P_CODE', 'table': 'FXL_P_TABLE', 'low': 'FXL_P_LOW_SHELF', 'high': 'FXL_P_HIGH_SHELF', 'peak': 'FXL_P_PEAK',
             'joint': 'FXL_P_JOINT', 'none': 'FXL_P_NONE', 'linear': 'FXL_P_LINEAR', 'select': 'FXL_P_SELECT'}
    for FAM in FAMILIES:
        types = fams.get(FAM, {})
        sweep_mfx.K = sweep_mfx.KINDS[FAM]
        count, defs, maxs = sweep_mfx.kind_tables()
        rows = []
        for t in range(len(count)):
            n, x = count[t], '%s%d' % (FAM, t)
            lines.append('static const uint8_t %sf[] = { %s };' % (x, ', '.join(map(str, defs[t][:n]))))
            lines.append('static const uint8_t %sm[] = { %s };' % (x, ', '.join(map(str, maxs[t][:n]))))
            parts = types.get(t, (None, []))[1]
            prow = []
            for k, p in enumerate(parts):
                stats[p['kind']] = stats.get(p['kind'], 0) + 1
                name = '%sp%d' % (x, k)
                lines.append('static const uint16_t %su[] = { %s };' % (name, ', '.join('0x%04X' % (m << 12 | a) for m, a in p['units'])))
                col = slot = '0'
                if 'columns' in p:
                    lines.append('static const uint32_t *const %sc[] = { %s };' % (name, ', '.join(column(c) for c in p['columns'])))
                    col = name + 'c'
                if 'dep' in p:
                    lines.append('static const uint8_t %ss[] = { %s };' % (name, ', '.join(map(str, p['dep']))))
                    slot = name + 's'
                if 'slot' in p:
                    lines.append('static const uint8_t %ss[] = { %s };' % (name, ', '.join(map(str, p['slot']))))
                    slot = name + 's'
                form = '0'
                if 'form' in p:
                    lines.append('static const uint8_t %sf[] = { %s };' % (name, ', '.join(map(str, p['form']))))
                    form = name + 'f'
                ps = (p['params'] + [0] * 3)[:3]
                mask = sum(1 << i for i in set(p['params']))
                prow.append('    { %s, %d, { %d, %d, %d }, 0x%X, %d, %d, %su, %s, %s, %s, %d, %s },' % (
                    kinds[p['kind']], len(p['params']), ps[0], ps[1], ps[2], mask, p.get('offset', 0), len(p['units']), name, col,
                    slot, p.get('code', '0'), p.get('sync', 0), form))
            if prow:
                lines += ['static const fxl_part %sp[] = {' % x] + prow + ['};']
            fix = load_fixes(t, parts)
            if fix:
                lines.append('static const uint16_t %sxu[] = { %s };' % (x, ', '.join('0x%04X' % (m << 12 | a) for (m, a), _ in fix)))
                lines.append('static const uint32_t %sxp[] = { %s };' % (x, ', '.join('0x%X' % v for _, v in fix)))
            rows.append('    { %d, %d, %sf, %sm, %s, %d, %s, %s },' % (n, len(prow), x, x, x + 'p' if prow else '0', len(fix),
                                                                    x + 'xu' if fix else '0', x + 'xp' if fix else '0'))
        lines += ['', 'const fxl_mfx_type fxl_%s_types[] = {' % FAM] + rows + ['};',
                  'const unsigned fxl_%s_type_count = %d;' % (FAM, len(rows)), '']
    FAM = 'mfx'
    open(path, 'w').write('\n'.join(lines) + '\n')
    words = sum(len(c) for c in pool)
    print('%s: parts %s; %d distinct payload columns, %d KB' % (path, stats, len(pool), words * 4 // 1024), file=sys.stderr)


# the parameters that write common words and are swept together, per type: found by looking at the single sweeps
JOINT_MFX = {1: '2 3 4', 2: '2 3', 3: '0 2, 1 2', 4: '3 4, 5 6, 7 11, 9 10', 5: '1 2', 6: '3 10, 3 4, 3 8',
             10: '0 2', 11: '10 11, 7 8', 15: '11 16, 12 16, 13 17, 14 17, 15 17, 5 7', 16: '5 6, 5 7',
             19: '0 1, 3 4', 20: '0 1, 0 2, 0 3, 0 4', 21: '6 4, 6 7', 23: '0 4, 0 7', 24: '0 6', 25: '0 1, 0 5',
             27: '2 3, 4 5', 28: '0 1, 2 3', 29: '0 1, 2 3',
             33: '0 1, 0 10, 0 11, 0 12, 0 13, 0 14, 0 15, 0 16, 0 17, 0 18, 0 19, 0 2, 0 20, 0 21, 0 22, 0 3, 0 4, 0 5, 0 6, 0 7, 0 8, 0 9',
             34: '6 7 8, 9 10', 35: '7 8', 37: '10 11', 38: '8 10, 8 11, 8 9', 40: '2 3, 5 9, 7 8'}
JOINT_REV = {1: '11 12', 4: '11 12', 8: '11 12'}


def sweep():
    """every sweep the map needs, into ~/.varios/fxsweep"""
    def run(*args):
        subprocess.run([sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'sweep_mfx.py')]
                       + [str(x) for x in args], check=True)
    for family in ((), ('--reverb',), ('--chorus',)):
        run(*family)
        run(*family, '--load')
        run(*family, '--tempo', 0 if family else SYNC_TEMPO)
    jobs = [(*family, '--joint', t, *group.split()) for family, table in (((), JOINT_MFX), (('--reverb',), JOINT_REV))
            for t, groups in table.items() for group in groups.split(', ')]
    with ThreadPoolExecutor(max_workers=os.cpu_count()) as pool:
        list(pool.map(lambda job: run(*job), jobs))


def main():
    a = sys.argv[1:]
    if not a: raise SystemExit(__doc__)
    if a[0] == '--sweep':
        sweep()
        return
    fams = load_all()
    flag = {'mfx': '', 'rev': '--reverb ', 'cho': '--chorus '}
    if a[0] == '--needed':
        for fam, types in fams.items():
            for t, (d, parts) in types.items():
                for p in parts:
                    if p['kind'] == 'none' and 0 < p['combinations'] <= JOINT_MAX:
                        print('%s%d %s' % (flag[fam], t, ' '.join(map(str, p['params']))))
                    elif p['kind'] == 'none':
                        for q in p.get('pairs', ()): print('%s%d %s' % (flag[fam], t, ' '.join(map(str, q))))
        return
    write_c(a[0], fams)
    for fam, types in fams.items():
        for t, (d, parts) in sorted(types.items()):
            none = [p['params'] for p in parts if p['kind'] == 'none']
            if none: print('%s type %2d: not supported: %s' % (fam, t, ' '.join('+'.join(map(str, g)) for g in none)),
                           file=sys.stderr)


if __name__ == '__main__':
    main()
