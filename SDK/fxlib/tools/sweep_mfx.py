#!/usr/bin/env python3
"""Measure what Roland's routines write to the effects chip for every value of every multi-effect parameter
(or, with --reverb / --chorus as the first argument, of every reverb / chorus parameter: the same modes, results in
rev-NN / cho-NN files and load-rev.json / load-cho.json).

usage: sweep_mfx.py [--tempo T] [TYPE...]   (default: types 1-41; results in ~/.varios/fxsweep/mfx-NN.json;
                                            with a tempo (0.01 BPM) in ~/.varios/fxsweep/tempo-T/)
       sweep_mfx.py --random TYPE N SEED [P...] [--tempo T]  N steps setting the parameters P (default all) to random values
       sweep_mfx.py --load [TYPE...]   Roland's slot words after loading each type (~/.varios/fxsweep/load.json)
       sweep_mfx.py --joint TYPE P...  every combination of the parameters (mfx-NN-P-Q....json): for coupled words

The routines are driven by probe.c, run in Vemu's HLE machine with VEMU_ESPLOG, once per type, in parallel. It
selects the type (CC 33; reverb 12, chorus 92); then for each parameter and value, a poke into the table of
parameter values (va_mfx_def of api/fx_data.c) and a level change (CC 34; 8, 94; alternately 0 and 127) make the
effects task load the parameter, as a parameter change in VariOS mode does (same type: no mute, changed parameters
only). The level write (ESP word 0x0BE; reverb 0x14C, chorus 0x146) after each commit marks the end of a step.

Result per type: for each parameter, the words it writes (all values; the switch, level and send words left out)
and their contents after each value, with the other parameters at factory values; "skip": per value, the indices
of the units (transactions) Roland did not write when the parameter changed to that value. Interactions between
parameters are not measured; "shared" lists words more than one parameter writes.
"""
import itertools, json, os, re, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from paths import IMAGE, PARAMS as OUT, PROBE, ROOT, SDK, VEMU, WORK, ready  # noqa: E402
STEP, START = 800, 1500
TEMPO_FIELD = '0x8c386c14'      # +0xDC of the static effect object 0x8C386B38 (the types that read a tempo)
# the reverb's and the chorus's own tempo words (0.01 BPM, 16 bits; the probe sets 12000): sub_8C04B690, sub_8C04E450
TEMPO_WORD = {'rev': '0x8c386e38', 'cho': '0x8c38703a'}


def tempo_poke(tempo):
    if K['prefix'] in TEMPO_WORD:
        return '%d poke %s %02x %02x' % (START - 100, TEMPO_WORD[K['prefix']], tempo & 255, tempo >> 8 & 255)
    return '%d poke %s %s' % (START - 100, TEMPO_FIELD, ' '.join('%02x' % (tempo >> (8 * i) & 255) for i in range(4)))
CONTROL = {0x0A7, 0x0A8, 0x0D1, 0x0D2, 0x0BE, 0x0BF, 0x0C6, 0x0C7, 0x0E9, 0x0EA, 0x0EB, 0x0EC, 0x0F7, 0x0F8, 0x115,
           0x116, 0x118, 0x119, 0x144, 0x146, 0x147, 0x148, 0x149, 0x14A, 0x14B, 0x14C, 0x14D, 0x10E, 0x10F}


# per effect family: the probe's type CC and its number of choices (keep, then type 0 ...), level CC, the parameter
# table the probe passes, its row length, the level word written at the end of a commit, the types, file prefix, and
# the probe's default level
KINDS = {'mfx': dict(type_cc=33, choices=47, level_cc=34, table='va_mfx', row=32, marker=0x0BE, types=range(1, 42), prefix='mfx', level0=100),
         'rev': dict(type_cc=12, choices=12, level_cc=8, table='va_reverb', row=24, marker=0x14C, types=range(1, 11), prefix='rev', level0=127),
         'cho': dict(type_cc=92, choices=10, level_cc=94, table='va_chorus', row=10, marker=0x146, types=range(1, 9), prefix='cho', level0=127)}
K = KINDS['mfx']


def kind_tables():
    """(count, defaults, maxima) of the current family"""
    if K['prefix'] == 'mfx': return table('va_mfx_count'), table('va_mfx_def'), table('va_mfx_max')
    import struct                               # the parameter id range per type (as tools/fxtables.py reads it)
    img = open(IMAGE, 'rb').read()
    ids, types = {'rev': (0x8C1F037C, 11), 'cho': (0x8C1F0350, 9)}[K['prefix']]
    count = [struct.unpack_from('<h', img, ids + 4 * t + 2 - 0x8C000000)[0] -
             struct.unpack_from('<h', img, ids + 4 * t - 0x8C000000)[0] + 1 for t in range(types)]
    return count, table(K['table'] + '_def'), table(K['table'] + '_max')


def type_cc(t): return ((t + 1) * 128 + K['choices'] - 1) // K['choices']


def table(name):
    text = open(os.path.join(SDK, 'api', 'fx_data.c')).read()
    body = re.search(r'%s\[[^=]*=\s*\{(.*?)\};' % name, text, re.S).group(1)
    rows = re.findall(r'\{([^{}]*)\}', body)
    if not rows: return [int(x) for x in body.replace('\n', ' ').split(',') if x.strip()]
    return [[int(x) for x in r.split(',') if x.strip()] for r in rows]


def apply(prog, cmd, addr, v):
    """host transaction into a word dict (Vemu's esp_base.h)"""
    mode = cmd & 3
    if mode == 3: return []
    def at(o):
        pc = addr & 0x3FF
        return (addr & 0x400) | min(pc + o, 767) if pc < 768 else addr + o
    b = [(v >> (8 * i)) & 255 for i in range(4)]
    if mode == 0:
        prog[addr] = v; return [addr]
    if mode == 1:
        prog[at(0)] = (prog.get(at(0), 0) & ~0x3FF) | b[0] | ((b[1] & 3) << 8)
        prog[at(1)] = (prog.get(at(1), 0) & ~0x3FF) | (b[1] >> 2) | ((b[2] & 15) << 6)
        return [at(0), at(1)]
    f = [b[0] >> 3, b[1] & 31, (b[1] >> 5) | ((b[2] & 3) << 3), (b[2] >> 2) & 31, (b[2] >> 7) | ((b[3] & 15) << 1)]
    for i in range(5): prog[at(i)] = (prog.get(at(i), 0) & ~(31 << 23)) | (f[i] << 23)
    return [at(i) for i in range(5)]


def plan(t, count, defs, maxs):
    """one step per parameter value, every parameter: [(pokes [(param, value)], key (param, value))]; reverb and
    chorus: a first step that changes nothing (key None, dropped): Roland's first commit after a load rewrites
    the whole program"""
    warm = [([], None)] if K['prefix'] != 'mfx' else []
    return warm + [([(i, v)], (i, v)) for i in range(count) for v in list(range(maxs[i] + 1)) + [defs[i]]]


def run(t, count, defs, maxs, steps_of=plan, extra=()):
    steps = []
    ev = ['1000 b0 %d %d' % (K['type_cc'], type_cc(t))] + list(extra)
    b, lv = START, 127 if K['level0'] == 127 else 0     # steps alternate the level: the first away from the probe's
    for pokes, key in steps_of(t, count, defs, maxs):
        lv = 127 - lv
        ev += ['%d poke %s_def+%d %02x' % (b, K['table'], t * K['row'] + i, v) for i, v in pokes]
        ev += ['%d b0 %d %d' % (b + 1, K['level_cc'], lv)]
        steps.append(key)
        b += STEP
    if steps_of is not plan: return t, raw(t, ev, b, steps)
    states, written, units = record(t, ev, b)
    if len(states) != len(steps):
        return t, {'error': '%d commits for %d steps' % (len(states), len(steps))}
    keep = [k for k, key in enumerate(steps) if key is not None]
    steps, states, written, units = ([x[k] for k in keep] for x in (steps, states, written, units))
    params, punits, wrote = {}, {}, {}
    prev = list(defs[:count])
    for (i, v), w, u in zip(steps, written, units):
        params.setdefault(i, set()).update(w)
        punits.setdefault(i, set()).update(u)
        if prev[i] != v: wrote.setdefault((i, v), set()).update(u)     # a step that changed the value
        prev[i] = v
    out = {'type': t, 'step_blocks': STEP, 'params': []}
    owner = {}
    for i in range(count):
        ws = sorted(params.get(i, set()))
        vals = {}
        for (j, v), st in zip(steps, states):
            if j == i: vals[v] = ['%08X' % st.get(a, 0) for a in ws]
        us = sorted(punits.get(i, set()))
        skip = {str(v): [k for k, u in enumerate(us) if u not in wrote.get((i, v), set())] for v in range(maxs[i] + 1)}
        out['params'].append({'index': i, 'factory': defs[i], 'max': maxs[i], 'words': ['%03X' % a for a in ws],
                              'units': ['%d:%03X' % u for u in us],
                              'values': [vals[v] for v in range(maxs[i] + 1)],
                              'skip': {v: k for v, k in skip.items() if k}})
        for a in ws: owner.setdefault(a, []).append(i)
    out['shared'] = {'%03X' % a: o for a, o in sorted(owner.items()) if len(o) > 1}
    return t, out


def raw(t, ev, blocks, steps):
    """joint sweeps: every word written, and its contents after each step"""
    states, written, units = record(t, ev, blocks)
    if len(states) != len(steps):
        return {'error': '%d commits for %d steps' % (len(states), len(steps))}
    keep = [k for k, key in enumerate(steps) if key is not None]
    steps, states, written, units = ([x[k] for k in keep] for x in (steps, states, written, units))
    ws = sorted(set().union(*written)) if written else []
    us = sorted(set().union(*units)) if units else []
    return {'type': t, 'step_blocks': STEP, 'words': ['%03X' % a for a in ws], 'units': ['%d:%03X' % u for u in us],
            'steps': [{'set': key, 'values': ['%08X' % st.get(a, 0) for a in ws]} for key, st in zip(steps, states)]}


def record(t, ev, b):
    """run the events; per commit (level write), the chip words after it and the words written before it"""
    os.makedirs(WORK, exist_ok=True)
    tag = '%s%02d-%d' % (K['prefix'], t, os.getpid())                  # runs of one type may go in parallel
    evf = os.path.join(WORK, 'ev-%s.txt' % tag)
    open(evf, 'w').write('\n'.join(ev) + '\n')
    state = os.path.join(WORK, 'state-%s' % tag)
    shutil.rmtree(state, ignore_errors=True)            # a saved the probe setting would add commits
    r = subprocess.run([VEMU, 'render', PROBE, os.path.join(WORK, 'a-%s.wav' % tag), '--blocks', str(b + STEP),
                        '--state', state], stdin=open(evf), capture_output=True,
                       text=True, env={**os.environ, 'VEMU_ESPLOG': '1'})
    prog, seg, segs = {}, None, []
    for line in r.stderr.splitlines():
        p = line.split()
        if len(p) != 4 or p[0] != 'esp': continue
        cmd, addr, v = int(p[1], 16), int(p[2], 16), int(p[3], 16)
        if cmd & 3 == 3: continue
        touched = apply(prog, cmd, addr, v)
        if addr == K['marker'] and cmd == 0x35:  # a commit ended (level write): close the step that led to it
            if seg is not None:
                seg['state'] = dict(prog)
                segs.append(seg)
            seg = {'state': None, 'words': set(), 'units': set()}
            continue
        if seg is not None and addr not in CONTROL:
            seg['words'] |= {a for a in touched if a not in CONTROL}
            seg['units'].add((cmd & 3, addr))
    return [x['state'] for x in segs], [x['words'] for x in segs], [x['units'] for x in segs]


def load_state(t):
    """the chip words of the slot after Roland loads the type (its first commit), at tempo 0"""
    os.makedirs(WORK, exist_ok=True)
    tag = 'load-%s%02d-%d' % (K['prefix'], t, os.getpid())
    ev = ['1000 b0 %d %d' % (K['type_cc'], type_cc(t)), '%d b0 %d %d' % (START, K['level_cc'], 0 if K['level0'] == 127 else 127)]
    evf = os.path.join(WORK, 'ev-%s.txt' % tag)
    open(evf, 'w').write('\n'.join(ev) + '\n')
    state = os.path.join(WORK, 'state-%s' % tag)
    shutil.rmtree(state, ignore_errors=True)
    r = subprocess.run([VEMU, 'render', PROBE, os.path.join(WORK, 'a-%s.wav' % tag), '--blocks', str(START + STEP),
                        '--state', state], stdin=open(evf), capture_output=True, text=True, env={**os.environ, 'VEMU_ESPLOG': '1'})
    prog = {}
    for line in r.stderr.splitlines():
        p = line.split()
        if len(p) != 4 or p[0] != 'esp': continue
        cmd, addr, v = int(p[1], 16), int(p[2], 16), int(p[3], 16)
        if cmd & 3 == 3: continue
        if K['prefix'] == 'mfx':
            if addr == 0x0BE and cmd == 0x35 and any(0x5C2 <= a < 0x6F5 for a in prog): break
        # reverb, chorus: the state at the end (the probe's start-up writes the level before the type is loaded)
        apply(prog, cmd, addr, v)
    lo, hi = (0x5C2, 0x6F5) if K['prefix'] == 'mfx' else (0, 0x800)      # reverb, chorus: every word (base words too)
    return t, {'%03X' % a: '%08X' % v for a, v in sorted(prog.items()) if lo <= a < hi and a not in CONTROL}


def main():
    ready()
    global K
    if sys.argv[1:2] in (['--reverb'], ['--chorus']):
        K = KINDS['rev' if sys.argv[1] == '--reverb' else 'cho']
        del sys.argv[1]
    count, defs, maxs = kind_tables()
    pre = K['prefix']
    if sys.argv[1:2] == ['--load']:              # Roland's state after loading each type: ~/.varios/fxsweep/load.json
        types = [int(x) for x in sys.argv[2:]] or list(K['types'])
        path = os.path.join(OUT, 'load.json' if pre == 'mfx' else 'load-%s.json' % pre)
        res = json.load(open(path)) if os.path.exists(path) else {}
        with ThreadPoolExecutor(max_workers=os.cpu_count()) as ex:
            for t, st in ex.map(load_state, types):
                res[str(t)] = st
                print('type %2d: %d words' % (t, len(st)), flush=True)
        json.dump(res, open(path, 'w'), indent=0, sort_keys=True)
        return
    if sys.argv[1:2] == ['--random']:
        import random
        extra = []
        if '--tempo' in sys.argv:                # effect object's tempo (0.01 BPM; the probe leaves 0), before step 1
            k = sys.argv.index('--tempo')
            tempo = int(sys.argv[k + 1])
            del sys.argv[k:k + 2]
            extra = [tempo_poke(tempo)]
        t, n, seed = map(int, sys.argv[2:5])
        ps = [int(x) for x in sys.argv[5:]] or list(range(count[t]))
        rnd = random.Random(seed)
        def draw(t, nn, d, m):
            out = [([], None)] if pre != 'mfx' else []
            for _ in range(n):
                v = list(d[:nn])
                for p in ps: v[p] = rnd.randint(0, m[p])
                out.append((list(enumerate(v)), v))
            return out
        _, res = run(t, count[t], defs[t], maxs[t], draw, extra)
        if 'error' in res: raise SystemExit(res['error'])
        res['params'] = ps
        os.makedirs(WORK, exist_ok=True)
        path = os.path.join(WORK, 'random-%s%02d.json' % ('' if pre == 'mfx' else pre + '-', t))
        json.dump(res, open(path, 'w'))
        print('%s: %d steps, %d words' % (os.path.relpath(path, ROOT), len(res['steps']), len(res['words'])))
        return
    if sys.argv[1:2] == ['--joint']:
        t, ps = int(sys.argv[2]), [int(x) for x in sys.argv[3:]]
        def every(t, n, d, m):
            combos = itertools.product(*[range(m[p] + 1) for p in ps])
            return ([([], None)] if pre != 'mfx' else []) + [(list(zip(ps, c)), list(c)) for c in combos]
        _, res = run(t, count[t], defs[t], maxs[t], every)
        if 'error' in res: raise SystemExit(res['error'])
        res['params'] = ps
        path = os.path.join(OUT, '%s-%02d-%s.json' % (pre, t, '-'.join(map(str, ps))))
        json.dump(res, open(path, 'w'), indent=0)
        print('%s: %d steps, %d words' % (os.path.relpath(path, ROOT), len(res['steps']), len(res['words'])))
        return
    out_dir, extra = OUT, []
    if sys.argv[1:2] == ['--tempo']:              # 1-D sweep at a tempo: results in ~/.varios/fxsweep/tempo-T/
        tempo = int(sys.argv[2])
        del sys.argv[1:3]
        out_dir = os.path.join(OUT, 'tempo-%d' % tempo)
        extra = [tempo_poke(tempo)]
    types = [int(x) for x in sys.argv[1:]] or list(K['types'])
    os.makedirs(out_dir, exist_ok=True)
    with ThreadPoolExecutor(max_workers=os.cpu_count()) as ex:
        for t, res in ex.map(lambda t: run(t, count[t], defs[t], maxs[t], plan, extra), types):
            if 'error' in res:
                print('type %d: %s' % (t, res['error']))
                continue
            json.dump(res, open(os.path.join(out_dir, '%s-%02d.json' % (pre, t)), 'w'), indent=0)
            n = sum(len(p['words']) for p in res['params'])
            print('type %2d: %2d parameters, %3d words written, %d shared' % (t, len(res['params']), n,
                                                                              len(res['shared'])), flush=True)


if __name__ == '__main__':
    main()
