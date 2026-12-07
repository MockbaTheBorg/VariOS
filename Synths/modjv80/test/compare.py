#!/usr/bin/env python3
"""Mod-JV80 against the emulated JV-880 (jvref.py), patch by patch: the same notes, effects sends off.

    test/compare.py [-n 200] [--seed 1] [--worst 15] [--patch BANK NUMBER]
    test/compare.py --rhythm [-n 200]          single keys of the rhythm sets, one strike held for a second

Needs make cards build/render and the emulator. Per patch: how far the loudness envelope (20 ms steps, dB) and
the third-octave spectrum (dB) are apart, both after removing the overall level difference, which is listed too.
Random elements (free LFOs, random pitch and pan) differ by nature.
"""
import argparse
import concurrent.futures as cf
import glob
import os
import random
import subprocess
import sys
import tempfile
import wave

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, ROOT)
import jv80      # noqa: E402
import jvint     # noqa: E402
import jvrhythm  # noqa: E402
import jvref     # noqa: E402

# (seconds, status, data1, data2): a medium, a soft low and a loud high note
NOTES = [(0.0, 0x90, 60, 100), (1.5, 0x80, 60, 64), (2.5, 0x90, 48, 50), (3.5, 0x80, 48, 64),
         (4.5, 0x90, 72, 120), (5.0, 0x80, 72, 64)]
END = 6.5


def banks():
    """-> [(file name in build/ROM/JV, card dump or None)] in the unit's order"""
    files = sorted(os.listdir(os.path.join(ROOT, "build/ROM/JV")), key=lambda f: (f != "INT Internal.bin", f.lower()))
    out = []
    for f in files:
        dump = os.path.join(jv80.ROMTOOLS, "roms", f[:-3] + ".bin")
        out.append((f, None if f == "INT Internal.bin" else dump))
    return out


def ours(bank, number):
    with tempfile.NamedTemporaryFile(suffix=".wav") as out:
        blocks = int(END * 44100 / 32)
        events = "".join(f"{int(t * 44100 / 32)} {s:x} {a} {b}\n" for t, s, a, b in NOTES)
        subprocess.run([os.path.join(ROOT, "build/render"), str(bank), str(number - 1), out.name, str(blocks)],
                       input=events, text=True, check=True, capture_output=True,
                       env=dict(os.environ, VA_ROOT=os.path.join(ROOT, "build")))
        w = wave.open(out.name)
        return np.frombuffer(w.readframes(w.getnframes()), np.int16).reshape(-1, 2) / 32768.0, 44100


def theirs(dump, number):
    patch, card = jvref.card_patch(dump or "internal", number)
    for tone in patch["tones"]:
        tone["reverb_send"] = tone["chorus_send"] = 0
    events = [(t, bytes((s, a, b))) for t, s, a, b in NOTES] + [(END, bytes((0xB0, 123, 0)))]
    audio, rate = jvref.render(events, card, jvref.patch_sysex(patch))
    return audio.astype(np.float64), rate


# a rhythm key: one strike
STRIKE, STRIKE_OFF = 100, 1.0


def ours_key(bank, index, key):
    with tempfile.NamedTemporaryFile(suffix=".wav") as out:
        events = f"0 90 {key} {STRIKE}\n{int(STRIKE_OFF * 44100 / 32)} 80 {key} 64\n"
        subprocess.run([os.path.join(ROOT, "build/render"), str(bank), str(index), out.name,
                        str(int(END * 44100 / 32))], input=events, text=True, check=True, capture_output=True,
                       env=dict(os.environ, VA_ROOT=os.path.join(ROOT, "build")))
        w = wave.open(out.name)
        return np.frombuffer(w.readframes(w.getnframes()), np.int16).reshape(-1, 2) / 32768.0, 44100


def theirs_key(dump, data, key):
    data = dict(data, reverb_send=0, chorus_send=0)
    events = [(-0.5, jvref.rhythm_sysex(key, data)), (0.0, bytes((0x99, key, STRIKE))),
              (STRIKE_OFF, bytes((0x89, key, 64))), (END, bytes((0xB9, 123, 0)))]
    card = None if dump is None else dump
    audio, rate = jvref.render(events, card, [jvref.PERFORMANCE])
    return audio.astype(np.float64), rate


def rhythm_jobs(all_banks):
    """-> (bank, patch index, card dump or None, key, its parameters) of every sounding key"""
    sys.path.insert(1, jv80.ROMTOOLS)
    import cardextract
    jobs = []
    for i, (_, dump) in enumerate(all_banks):
        if dump is None:
            plain, count = jvint.build(jvref.ZIP), 192
        else:
            plain = cardextract.load_sources(dump)[0][1]
            count = len(jv80.load_card(dump)[0])
        for s, keys in enumerate(jvrhythm.card_sets(plain)):
            jobs += [(i, count + s, dump, jvrhythm.FIRST_KEY + k, d) for k, d in enumerate(keys) if d["tone_switch"]]
    return jobs


def envelope(x, rate):
    n = int(rate * 0.02)
    m = int(END * rate) // n
    x = x[:m * n]
    x = np.pad(x, ((0, m * n - len(x)), (0, 0)))
    return np.sqrt((x.reshape(m, n, 2) ** 2).mean(axis=(1, 2)))


BANDS = 50 * 2 ** (np.arange(0, 25) / 3)          # 50 Hz to 12.8 kHz


def spectrum(x, rate):
    mono = x[:int(END * rate)].mean(axis=1)
    n = 8192 if rate < 50000 else 12288
    frames = [mono[i:i + n] * np.hanning(n) for i in range(0, len(mono) - n, n // 2)]
    power = sum(np.abs(np.fft.rfft(f)) ** 2 for f in frames) / (rate * rate)
    f = np.fft.rfftfreq(n, 1 / rate)
    return np.array([power[(f >= lo) & (f < lo * 2 ** (1 / 3))].sum() for lo in BANDS])


def measure(job):
    if len(job) == 5:
        bank, index, dump, key, data = job
        a, ra = ours_key(bank, index, key)
        b, rb = theirs_key(dump, data, key)
    else:
        bank, number, dump = job
        a, ra = ours(bank, number)
        b, rb = theirs(dump, number)
    ea, eb = envelope(a, ra), envelope(b, rb)
    if eb.max() < 1e-4 or ea.max() < 1e-5:
        return job, None, (ea.max(), eb.max())
    gain = 20 * np.log10(np.sqrt((ea ** 2).sum() / (eb ** 2).sum()))

    def apart(x, y, floor):
        """mean dB difference where either is within `floor` dB of its peak, after removing the level"""
        lx, ly = (10 * np.log10(v / v.max() + 1e-12) for v in (x, y))
        use = (lx > -floor) | (ly > -floor)
        d = np.clip(lx, -floor, 0)[use] - np.clip(ly, -floor, 0)[use]
        return float(np.mean(np.abs(d - np.median(d))))
    return job, (apart(ea ** 2, eb ** 2, 40), apart(spectrum(a, ra), spectrum(b, rb), 40), gain), None


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("-n", type=int, default=200)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--worst", type=int, default=15)
    ap.add_argument("--patch", type=int, nargs=2, action="append", help="bank and patch number (from 1)")
    ap.add_argument("--rhythm", action="store_true", help="keys of the rhythm sets instead of patches")
    args = ap.parse_args()
    all_banks = banks()
    jobs = []
    for i, (_, dump) in enumerate([] if args.rhythm else all_banks):
        count = 192 if dump is None else len(jv80.load_card(dump)[0])
        jobs += [(i, n + 1, dump) for n in range(count)]
    if args.rhythm:
        jobs = rhythm_jobs(all_banks)
    if args.patch:
        jobs = [(b, n, all_banks[b][1]) for b, n in args.patch]
    else:
        jobs = random.Random(args.seed).sample(jobs, min(args.n, len(jobs)))
    jvref.factory()
    with cf.ThreadPoolExecutor(os.cpu_count()) as pool:
        results = list(pool.map(measure, jobs))
    good = [(j, m) for j, m, _ in results if m]
    silent = [((j[0], j[1], j[3]) if args.rhythm else j[:2], s) for j, m, s in results if not m]
    m = np.array([m for _, m in good])
    what = "rhythm keys" if args.rhythm else "patches"
    print(f"{len(good)} {what} compared, {len(silent)} silent on one side")
    for k, name in enumerate(("envelope difference dB", "spectrum difference dB", "level Mod-JV80 / JV-880 dB")):
        print(f"{name:28s} median {np.median(m[:, k]):6.2f}   10 % {np.percentile(m[:, k], 10):6.2f}"
              f"   90 % {np.percentile(m[:, k], 90):6.2f}")
    if silent:
        print("silent (ours, theirs):", [(j, f"{a:.4f}", f"{b:.4f}") for j, (a, b) in silent[:8]])
    for job, v in sorted(good, key=lambda g: -(g[1][0] + g[1][1]))[:args.worst]:
        bank, number = job[:2]
        number = f"{number + 1:3d} key {job[3]}" if args.rhythm else f"{number:3d}"
        print(f"  bank {bank:2d} {all_banks[bank][0][:-3][:24]:24s} {number}  envelope {v[0]:5.1f}  spectrum {v[1]:5.1f}"
              f"  level {v[2]:+6.1f}")


if __name__ == "__main__":
    main()
