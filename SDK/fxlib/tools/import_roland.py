#!/usr/bin/env python3
"""Write VariOS-8's effects, from your own unit, as espasm source into fxlib/roland/ (Roland's code).

usage: import_roland.py [--force | --out FOLDER]     (it does not overwrite fxlib/roland/ without --force)

It needs ~/.varios/vpd01.bin and dumps/RAM.BIN (Tools/setup-varios) and a built Vemu. VariOS-8's own effect routines
are run in Vemu (probe.c): what they write to the chip is recorded, for the chip's bring-up and for one load of every
reverb, chorus and multi-effect type at its factory settings. Each entry is the chip state those writes leave, in the
words of the type's region. A program image that no type loads goes to roland/unused/, as stored.
Checks: every entry assembles back to exactly the words it came from, and the instruction fields of every slot match
the stored image the type loads (the routines change only coefficients, delay offsets and a few control words).
"""
import os, re, shutil, struct, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from paths import IMAGE, LIB, PROBE, VEMU, WORK, ready  # noqa: E402
import esp2src, espasm  # noqa: E402

OUT = os.path.join(LIB, 'roland')
IMG = None
BASE = 0x8C000000

# regions (ESP word addresses): the base program is everything outside the two slots
REVERB, MFX = (0x464, 0x5C2), (0x5C2, 0x6F5)
REVERB_NAMES = ['Off', 'Room 1', 'Room 2', 'Room 3', 'Hall 1', 'Hall 2', 'Hall 3', 'Garage', 'Plate', 'Non-linear',
                'Delay']
CHORUS_NAMES = ['Off', 'Chorus 1', 'Chorus 2', 'Chorus 3', 'Chorus 4', 'Feedback Chorus', 'Flanger', 'Short Delay',
                'Feedback Short Delay']
MFX_NAMES = ['Thru', 'Parametric EQ', 'Graphic EQ', 'Resonant Filter', 'Isolator and Filter', 'Distortion / OD',
             'Amp Simulator', 'Auto Wah', 'Humanizer', 'Dynamic Processor', 'Tape Echo Simulator', 'Stereo Delay',
             'Multi Tap Delay', 'Reverse Delay', 'Vocal Echo', 'Band Pass Delay', 'AnalogDelay->Chorus',
             'Digital Chorus', 'Space Chorus', 'Hexa Chorus', 'Analog Flanger', 'BOSS Flanger', 'Step Flanger',
             'Analog Phaser', 'Digital Phaser', 'Rotary', 'Tremolo/Auto Pan', 'Stereo Pitch Shifter',
             'OD/DS->Cho/Flg', 'OD/DS->Delay', 'Cho/Flg->Delay', 'Enh->Cho/Flg', 'Enh->Delay', 'Vocal Multi',
             'Guitar Multi', 'Bass Multi', 'Rhodes Multi', 'Keyboard Multi', 'Phonograph', 'Radio Tuning',
             'Bit Rate Converter', 'Pseudo Stereo']
# base words of switches, levels and sends (two words each for 15-bit gains): set by the
# loaders and level setters, not part of any type
SWITCH_WORDS = {0x0A7, 0x0A8, 0x0D1, 0x0D2, 0x10E, 0x10F,                 # MFX switch, bypass; reverb mute
                0x0BE, 0x0BF, 0x0C6, 0x0C7, 0x0E9, 0x0EA, 0x0EB, 0x0EC,   # MFX level
                0x0F7, 0x0F8, 0x115, 0x116, 0x118, 0x119,                 # MFX sends, chorus -> reverb
                0x146, 0x147, 0x148, 0x149, 0x14A, 0x14B, 0x14C, 0x14D,   # chorus and reverb levels
                0x144}                                                    # output mode
# images in the VariOS-8 image by slot
IMAGES = {
    0x000: [0x8C1F05B8, 0x8C209A5C, 0x8C20B25C], 0x400: [0x8C1F11B8, 0x8C20A65C, 0x8C20BE5C],
    0x464: [0x8C205764, 0x8C205D60, 0x8C206334, 0x8C206C20, 0x8C2071E0, 0x8C2077A4, 0x8C207F04, 0x8C20848C,
            0x8C208EEC],
    0x5C2: [0x8C1F574C, 0x8C1F5E78, 0x8C1F6414, 0x8C1F697C, 0x8C1F6F94, 0x8C1F76CC, 0x8C1F7C28, 0x8C1F81B8,
            0x8C1F873C, 0x8C1F8C8C, 0x8C1F91DC, 0x8C1FA42C, 0x8C1FAA50, 0x8C1FAFE4, 0x8C1FB54C, 0x8C1FBB20,
            0x8C1FC1B0, 0x8C1FC718, 0x8C1FCC80, 0x8C1FD378, 0x8C1FD920, 0x8C1FDEC8, 0x8C1FE4B8, 0x8C1FEA30,
            0x8C1FEF78, 0x8C1FF4A8, 0x8C1FFA0C, 0x8C1FFF54, 0x8C20047C, 0x8C2009F4, 0x8C200F4C, 0x8C201498,
            0x8C201AE8, 0x8C202010, 0x8C2025A8, 0x8C202BD0, 0x8C203140, 0x8C20369C, 0x8C203BF8, 0x8C20413C,
            0x8C204788, 0x8C204CB0, 0x8C205214]}
SIZE = {0x000: 0x300, 0x400: 0x300, 0x464: 0x15E, 0x5C2: 0x133}


def image(address, slot): return list(struct.unpack_from('<%dI' % SIZE[slot], IMG, address - BASE))


def record(label, events, blocks=6000):
    """one run of the probe: the chip writes, [(command << 24 | address, word)]"""
    state = os.path.join(WORK, 'state-' + label)
    shutil.rmtree(state, ignore_errors=True)
    run = subprocess.run([VEMU, 'render', PROBE, os.path.join(WORK, label + '.wav'), '--blocks', str(blocks),
                          '--state', state], input=events, capture_output=True, text=True,
                         env={**os.environ, 'VEMU_ESPLOG': '1'})
    ops = []
    for line in run.stderr.splitlines():
        p = line.split()
        if len(p) == 4 and p[0] == 'esp':
            cmd, addr, v = (int(x, 16) for x in p[1:])
            if cmd & 3 != 3:
                ops.append((cmd << 24 | addr, v))
    if not ops:
        raise SystemExit('%s: nothing recorded\n%s' % (label, run.stderr[-2000:]))
    return ops


def recordings():
    """{'fx_boot': the chip's bring-up, 'fx_<kind>_<type>': what the load of the type writes, the types of a family
    loaded one after another}. The log carries no time: a type's writes are what the run that ends with it adds."""
    os.makedirs(WORK, exist_ok=True)
    jobs = [('boot', '', 3000)]
    for kind, cc, count, choices in (('reverb', 12, 11, 12), ('chorus', 92, 9, 10), ('mfx', 33, 42, 47)):
        events = ''
        for t in range(count):
            events += '%d b0 %d %d\n' % (3000 + 2100 * t, cc, ((t + 1) * 128 + choices - 1) // choices)
            jobs.append(('fx_%s_%d' % (kind, t), events, 3000 + 2100 * (t + 1)))
    with ThreadPoolExecutor(max_workers=os.cpu_count()) as pool:
        runs = dict(zip((j[0] for j in jobs), pool.map(lambda j: record(*j), jobs)))
    out = {'fx_boot': runs['boot']}
    for label, ops in runs.items():
        if label == 'boot':
            continue
        kind, t = label.rsplit('_', 1)
        before = runs['%s_%d' % (kind, int(t) - 1)] if int(t) else runs['boot']
        if ops[:len(before)] != before:
            raise SystemExit('%s: the runs do not agree' % label)
        out[label] = ops[len(before):]
    return out


def host(ops, prog=None):
    """Apply host transactions as Vemu's chip does (third_party/esp/esp_base.h). -> (program words, written)"""
    prog = dict(prog or {})
    written = set()
    for head, v in ops:
        cmd, addr = head >> 24, head & 0xFFFFFF
        if cmd == 0xFF: continue                      # configuration register
        b = [(v >> (8 * i)) & 255 for i in range(4)]
        mode = cmd & 3

        def at(o):
            pc = addr & 0x3FF
            return (addr & 0x400) | min(pc + o, 767) if pc < 768 else addr + o
        if mode == 0:
            prog[addr] = v & (0xFFFFFF if addr < 0x400 else 0xFFFFFFF); written.add(addr)
        elif mode == 1:
            w0, w1 = prog.get(at(0), 0), prog.get(at(1), 0)
            prog[at(0)] = (w0 & ~0x3FF) | b[0] | ((b[1] & 3) << 8)
            prog[at(1)] = (w1 & ~0x3FF) | (b[1] >> 2) | ((b[2] & 15) << 6)
            written |= {at(0), at(1)}
        elif mode == 2:
            f = [b[0] >> 3, b[1] & 31, (b[1] >> 5) | ((b[2] & 3) << 3), (b[2] >> 2) & 31,
                 (b[2] >> 7) | ((b[3] & 15) << 1)]
            for i in range(5): prog[at(i)] = (prog.get(at(i), 0) & ~(31 << 23)) | (f[i] << 23)
            written |= {at(i) for i in range(5)}
        else: raise SystemExit('read transaction in a recording')
    return prog, written


def slug(n, name): return '%02d-%s' % (n, re.sub(r'[^a-z0-9]+', '-', name.lower()).strip('-'))


def runs(addresses):
    """sorted addresses -> [(first, count)] of consecutive runs"""
    out = []
    for a in sorted(addresses):
        if out and out[-1][0] + out[-1][1] == a: out[-1][1] += 1
        else: out.append([a, 1])
    return out


def write_entry(path, header, prog, addresses):
    lines = ['; ' + h if h else ';' for h in header]
    for first, n in runs(addresses):
        # a run never crosses a core; the delay RAM fields of a command must stay with their words
        src, _ = esp2src.source([prog.get(first + i, 0) for i in range(n)], first)
        lines += [''] + src
    text = '\n'.join(lines) + '\n'
    os.makedirs(os.path.dirname(path), exist_ok=True)
    open(path, 'w').write(text)
    asm = espasm.assemble(path)
    want = {a: prog.get(a, 0) for a in addresses}
    if asm.words != want:
        bad = [a for a in set(asm.words) | set(want) if asm.words.get(a) != want.get(a)]
        raise SystemExit('%s: %d words do not assemble back, first %03X' % (path, len(bad), min(bad)))
    return path


def nearest(prog, slot):
    """(image, share of instruction fields equal) of the stored image closest to the slot's words"""
    best = (0, -1.0)
    for a in IMAGES[slot]:
        ws = image(a, slot)
        share = sum((prog.get(slot + i, 0) & 0x7FFC00) == (w & 0x7FFC00) for i, w in enumerate(ws)) / len(ws)
        if share > best[1]: best = (a, share)
    return best


def main():
    global OUT, IMG
    ready()
    IMG = open(IMAGE, 'rb').read()
    if '--out' in sys.argv:
        OUT = os.path.abspath(sys.argv[sys.argv.index('--out') + 1])
    elif os.path.exists(OUT) and '--force' not in sys.argv:
        raise SystemExit('%s exists; its sources are the masters now. --force overwrites them.' % OUT)
    rec = recordings()
    boot, _ = host(rec['fx_boot'])
    used = set()
    made = []
    note = 'Roland VariOS-8 1.20 (private). Made by fxlib/tools/import_roland.py; this file is the master now.'

    # base program: everything outside the slots, as the bring-up leaves it
    base = [a for a in range(0x000, 0x300)] + [a for a in range(0x400, 0x464)] + [a for a in range(0x6F5, 0x700)]
    made.append(write_entry(os.path.join(OUT, 'base', 'base.esp'), [
        '@kind base', '@name VariOS-8 base program',
        '@image 0x8C1F05B8 (core 0), 0x8C1F11B8 (core 1, outside the slots), with the bring-up patches', note,
        'Routing, dry mix (x8), sends, chorus, the reverb input filter and the switch and level words.',
        'The reverb slot (0x464-0x5C1) and the multi-effect slot (0x5C2-0x6F4) are filled by their entries.'],
        boot, base))
    used |= {0x8C1F05B8, 0x8C1F11B8}

    for kind, names, (lo, hi), count in (('reverb', REVERB_NAMES, REVERB, 11), ('mfx', MFX_NAMES, MFX, 42)):
        for t in range(count):
            prog, written = host(rec['fx_%s_%d' % (kind, t)], boot)
            img, share = nearest(prog, lo)
            if share < 1.0: raise SystemExit('%s %d: slot matches no image (best %08X %.3f)' % (kind, t, img, share))
            used.add(img)
            extra = sorted(a for a in written if not lo <= a < hi and a not in SWITCH_WORDS)
            header = ['@kind ' + kind, '@type %d' % t, '@name ' + names[t],
                      '@image 0x%08X at ESP 0x%03X, factory settings as Roland\'s routines leave them' % (img, lo), note]
            if extra:
                header.append('Words outside the slot that the type sets: %s.' % ', '.join(
                    '%03X-%03X' % (f, f + n - 1) if n > 1 else '%03X' % f for f, n in runs(extra)))
            if kind == 'reverb' and t == 0: header.append('Roland loads this program and keeps the reverb output muted.')
            made.append(write_entry(os.path.join(OUT, kind, slug(t, names[t]) + '.esp'), header, prog,
                                    list(range(lo, hi)) + extra))

    # chorus: coefficient sets in the base program, recorded one after another (each load writes what changes)
    state = boot
    for t in range(9):
        state, _ = host(rec['fx_chorus_%d' % t], state)
    chorus_words = set()
    for t in range(9):
        chorus_words |= host(rec['fx_chorus_%d' % t], boot)[1]
    chorus_words -= SWITCH_WORDS
    state = boot
    for t in range(9):
        state, _ = host(rec['fx_chorus_%d' % t], state)
        made.append(write_entry(os.path.join(OUT, 'chorus', slug(t, CHORUS_NAMES[t]) + '.esp'), [
            '@kind chorus', '@type %d' % t, '@name ' + CHORUS_NAMES[t],
            '@image words of the base program, factory settings as Roland\'s routines leave them', note,
            'The chorus types are coefficient sets of the chorus in the base program.'], state, chorus_words))

    for slot, addresses in IMAGES.items():
        for a in addresses:
            if a in used: continue
            ws = image(a, slot)
            made.append(write_entry(os.path.join(OUT, 'unused', '%03X-%08X.esp' % (slot, a)), [
                '@kind unused', '@image 0x%08X at ESP 0x%03X, as stored (no type loads it)' % (a, slot), note],
                {slot + i: w for i, w in enumerate(ws)}, range(slot, slot + len(ws))))
    print('%d entries in %s' % (len(made), OUT))


if __name__ == '__main__':
    main()
