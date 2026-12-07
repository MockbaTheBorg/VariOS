#!/usr/bin/env python3
"""Compare Mod-SF2 (PC build) with FluidSynth: pitch and loudness over time, preset by preset.

usage (from instruments/modsf2): python3 -I test/compare.py <file.sf2> [bank:program:key ...]
"""
import os, struct, subprocess, sys, wave
import numpy as np

SF2 = sys.argv[1]
CASES = sys.argv[2:] or ["0:0:60", "0:0:84", "0:4:48", "0:19:60", "0:24:52", "0:33:36", "0:40:67", "0:48:60", "0:56:65",
                         "0:61:55", "0:73:76", "0:80:60", "0:89:48", "0:11:72", "0:46:60", "128:0:38"]
BLOCKS = 2756                   # 2 s
OFF_BLOCK = 1378


def presets(path):
    d = open(path, "rb").read()
    i = d.find(b"phdr")
    n = struct.unpack_from("<I", d, i + 4)[0] // 38
    keys = [struct.unpack_from("<HH", d, i + 8 + k * 38 + 20)[::-1] for k in range(n - 1)]
    return sorted(keys)


def midi_file(path, bank, program, key):
    ch = 9 if bank == 128 else 0
    ev = bytearray()
    if bank != 128:
        ev += bytes([0, 0xB0 | ch, 0, bank])
    ev += bytes([0, 0xC0 | ch, program, 0, 0x90 | ch, key, 100])
    ev += bytes([0x87, 0x40, 0x80 | ch, key, 0])           # 960 ticks = 1 s at 480 tpq, 120 bpm
    ev += bytes([0x87, 0x40, 0xFF, 0x2F, 0])
    open(path, "wb").write(b"MThd" + struct.pack(">IHHH", 6, 0, 1, 480) + b"MTrk" + struct.pack(">I", len(ev)) + ev)


def load(path):
    w = wave.open(path)
    a = np.frombuffer(w.readframes(w.getnframes()), np.int16).reshape(-1, 2).astype(float) / 32768
    return a


def spectrum(x):
    x = x.mean(axis=1)[2205:2205 + 32768]
    s = np.abs(np.fft.rfft(x * np.hanning(len(x))))
    return np.fft.rfftfreq(len(x), 1 / 44100), s


def envelope(x, n=90):
    hop = 882               # 20 ms
    return np.array([np.sqrt(np.mean(x[i * hop:(i + 1) * hop] ** 2)) for i in range(n)])


order = presets(SF2)
os.makedirs("build/cmp", exist_ok=True)
print("bank:prog:key   spectrum  envelope  level dB   (similarity 1 = same)")
for case in CASES:
    bank, prog, key = map(int, case.split(":"))
    if (bank, prog) not in order:
        print(f"{case:14} not in file")
        continue
    ours, ref, mid = "build/cmp/ours.wav", "build/cmp/ref.wav", "build/cmp/ref.mid"
    r = subprocess.run(["build/render", os.path.basename(SF2), str(order.index((bank, prog))), ours, str(BLOCKS)],
                       input=f"0 90 {key} 100\n{OFF_BLOCK} 80 {key} 0\n", text=True, capture_output=True,
                       env=dict(os.environ, VA_ROOT=os.path.dirname(SF2)))
    if r.returncode:
        print(case, r.stdout)
        continue
    midi_file(mid, bank, prog, key)
    subprocess.run(["fluidsynth", "-ni", "-q", "-F", ref, "-r", "44100", "-g", "0.5", "-R", "0", "-C", "0",
                    "-o", "synth.reverb.active=0", "-o", "synth.chorus.active=0", SF2, mid],
                   check=True, capture_output=True)
    a, b = load(ours), load(ref)
    n = min(len(a), len(b))
    a, b = a[:n], b[:n]
    _, sa = spectrum(a)
    _, sb = spectrum(b)
    spec = float(np.dot(sa, sb) / (np.linalg.norm(sa) * np.linalg.norm(sb) + 1e-12))
    ea, eb = envelope(a), envelope(b)
    env = float(np.dot(ea, eb) / (np.linalg.norm(ea) * np.linalg.norm(eb) + 1e-12))
    level = 20 * np.log10((np.sqrt(np.mean(a ** 2)) + 1e-9) / (np.sqrt(np.mean(b ** 2)) + 1e-9))
    print(f"{case:14}  {spec:7.3f}  {env:8.3f}  {level:+7.1f}")
