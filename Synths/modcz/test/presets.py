#!/usr/bin/env python3
"""Render every factory patch on the PC (build/render) to build/wav/, check level, DC and bad samples.
Per patch: scale, a four-note chord, an 8-note chord, bass notes."""
import array, math, os, subprocess, sys, wave

BPS = 1378          # blocks per second
NAMES = ["init", "reso-bass", "sine-bell", "pulse-brass", "square-lead", "osc3-lfo", "noise-sweep", "spread-pad",
         "soft-strings", "glass-keys", "acid-line", "unison-saws", "wobble-bass", "reso-sweep", "square-organ", "echo-pluck"]


def events():
    ev, t = [], 10

    def note(notes, dur, gap):
        nonlocal t
        for n in notes: ev.append((t, 0x90, n, 100))
        t += int(dur * BPS)
        for n in notes: ev.append((t, 0x80, n, 0))
        t += int(gap * BPS) + 1

    for s in (0, 4, 7, 12): note([48 + s], 0.3, 0.05)
    note([48, 55, 60, 64], 1.2, 0.3)
    note([36, 43, 48, 52, 55, 60, 64, 67], 1.2, 0.5)
    for n in (36, 36, 48, 43): note([n], 0.2, 0.05)
    return ev, t + 2 * BPS


bad = 0
for p, name in enumerate(NAMES):
    ev, n = events()
    text = f"0 C0 {p} 0\n" + "".join(f"{b} {s:02X} {a} {c}\n" for b, s, a, c in ev)
    path = f"build/wav/{p + 1}-{name}.wav"
    r = subprocess.run(["build/render", path, str(n)], input=text, capture_output=True, text=True)
    w = wave.open(path)
    x = array.array("h", w.readframes(w.getnframes()))[0::2]
    dc = sum(x) / len(x) / 32768
    peak = max(map(abs, x)) / 32768
    rms = math.sqrt(sum(v * v for v in x) / len(x)) / 32768
    ok = r.returncode == 0 and 0.02 < peak <= 0.5001 and abs(dc) < 0.02
    bad += not ok
    print(f"{p + 1} {name:12} peak {20 * math.log10(peak + 1e-9):6.1f} dBFS  rms {20 * math.log10(rms + 1e-9):6.1f}  "
          f"dc {dc:+.4f}  {'ok' if ok else 'CHECK'}  {r.stdout.strip().split(', ')[-1]}")
sys.exit(bad != 0)
