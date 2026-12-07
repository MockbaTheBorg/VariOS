#!/usr/bin/env python3
"""Writes a small SFZ test instrument (band-limited saw, one sample per octave) into <folder>.
usage: python3 -I make.py <folder>"""
import os, struct, sys
import numpy as np

out = sys.argv[1]
os.makedirs(os.path.join(out, "samples"), exist_ok=True)
regions = []
for octave, root in enumerate([36, 48, 60, 72, 84]):
    period = round(44100 / (440 * 2 ** ((root - 69) / 12)))
    tune = round(1200 * np.log2(period * 440 * 2 ** ((root - 69) / 12) / 44100))     # cents
    t = np.arange(period) / period
    saw = sum(np.sin(2 * np.pi * k * t) / k for k in range(1, min(40, period // 2)))
    data = np.round(saw / np.max(np.abs(saw)) * 20000).astype("<i2")
    data = np.tile(data, max(1, 2000 // period))
    name = f"saw{root}.wav"
    chunks = b"fmt " + struct.pack("<IHHIIHH", 16, 1, 1, 44100, 88200, 2, 16)
    chunks += b"data" + struct.pack("<I", data.nbytes) + data.tobytes()
    open(os.path.join(out, "samples", name), "wb").write(b"RIFF" + struct.pack("<I", 4 + len(chunks)) + b"WAVE" + chunks)
    lo = 0 if octave == 0 else root - 6
    hi = 127 if octave == 4 else root + 5
    regions.append(f"<region> sample={name} lokey={lo} hikey={hi} pitch_keycenter={root} tune={tune} "
                   f"loop_start=0 loop_end={len(data) - 1}")
head = "<control> default_path=samples/\n<global> loop_mode=loop_continuous volume=-6 "
open(os.path.join(out, "Soft Saw.sfz"), "w").write(
    head + "ampeg_attack=0.08 ampeg_release=0.4 cutoff=2500 resonance=3\n" + "\n".join(regions) + "\n")
open(os.path.join(out, "Pluck Saw.sfz"), "w").write(
    head + "ampeg_decay=1.2 ampeg_sustain=0 ampeg_release=0.2 cutoff=400 fileg_depth=4800 fileg_decay=0.5 "
    "fileg_sustain=0\n" + "\n".join(regions) + "\n")
