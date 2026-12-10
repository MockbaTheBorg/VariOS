#!/usr/bin/env python3
"""PC tests of Mod-Phys: every factory patch (finite, audible, in tune, ends), voice limit, MIDI program change,
the bank file (damaged files under the sanitizers)."""
import os, random, shutil, subprocess, sys, tempfile, wave
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
PROJ = os.path.dirname(HERE)
ROOT = os.path.dirname(os.path.dirname(PROJ))
CARD = os.path.join(PROJ, "build", "card")          # with BNK/PHYS/Factory.bnk (test.mk)
FACTORY = os.path.join(CARD, "BNK", "PHYS", "Factory.bnk")
RENDER, SAN = os.path.join(PROJ, "build/render"), os.path.join(PROJ, "build/render_san")
failures = 0


def check(ok, what):
    global failures
    if not ok:
        failures += 1
        print("FAIL", what)


def render(card, patch, events, blocks, *args, exe=RENDER, folder=None):
    with tempfile.TemporaryDirectory() as tmp:
        out = os.path.join(tmp, "out.wav")
        r = subprocess.run([exe, str(patch), out, str(blocks), *args], input=events, text=True,
                           capture_output=True, env=dict(os.environ, VA_ROOT=card),
                           cwd=folder or tmp)
        # (the bank is opened by name in the working folder: SDK/api/host/hostfw.c)
        if r.returncode:
            return None, r.stdout + r.stderr
        with wave.open(out) as w:
            x = np.frombuffer(w.readframes(w.getnframes()), "<i2").reshape(-1, 2) / 32767
    return x.mean(axis=1), r.stdout


def cents(x, f):
    """error of the component nearest f"""
    size = 1 << 18
    X = np.abs(np.fft.rfft(x * np.hanning(len(x)), size))
    a, b = int(f * 0.94 * size / 44100), int(f * 1.06 * size / 44100) + 2
    k = a + int(np.argmax(X[a:b]))
    y0, y1, y2 = np.log(X[k - 1:k + 2] + 1e-12)
    k += 0.5 * (y0 - y2) / (y0 - 2 * y1 + y2)
    return 1200 * np.log2(k * 44100 / size / f), X[a:b].max() / X.max()


def field(log, name):
    words = log.strip().split("\n")[-1].split()
    return float(words[words.index(name) + 1])


def hz(key):
    return 440 * 2 ** ((key - 69) / 12)


NAMES = ["Init", "Nylon Guitar", "Steel Guitar", "Harp", "Finger Bass", "Clavi", "Hammer Str", "Bowed Cello",
         "Solo Violin", "Clarinet", "Flute", "Marimba", "Vibraphone", "Church Bell", "Organ Plenum", "Skin Drums"]
PLENUM = NAMES.index("Organ Plenum")


def patches():
    for i, name in enumerate(NAMES):
        keys = (36, 48, 60, 72, 84)
        if name == "Flute":
            keys = tuple(range(55, 92, 4))
        for key in keys:
            x, log = render(CARD, i, f"0 90 {key} 100\n1100 80 {key} 0\n", 9000, "vibrato_depth=0", "detune=0")
            check(x is not None, f"{name} {key}: render {log}")
            if x is None:
                continue
            check(f'"{name}' in log, f"{name}: {log}")
            check(np.abs(x).max() > 0.03, f"{name} {key}: silent")
            check(np.abs(x).max() < 0.99, f"{name} {key}: clips")
            c, share = cents(x[2000:34000], hz(key))
            check(abs(c) < 15 and share > 0.01, f"{name} {key}: {c:.1f} cents, share {share:.3f}")
            if key >= 60:
                check(np.sqrt(np.mean(x[-4410:] ** 2)) < 0.004, f"{name} {key}: still sounding 5 s after note off")
        # many keys with the pedal: the voice limit holds, nothing blows up
        ev = "0 b0 64 127\n" + "".join(f"{4 * k} 90 {30 + k * 2} 127\n{4 * k + 2} 80 {30 + k * 2} 0\n" for k in range(32))
        ev += "200 b0 1 127\n250 e0 0 127\n300 e0 0 0\n400 b0 64 0\n"
        for voices in (1, 24):
            x, log = render(CARD, i, ev, 700, f"voices={voices}", exe=SAN)
            check(x is not None, f"{name} chords: {log}")
            if x is not None:
                check(field(log, "most") <= voices + 1, f"{name}: {field(log, 'most')} voices, limit {voices}")
    return len(NAMES)


def knobs(n):
    """random settings, every exciter, under the sanitizers"""
    random.seed(1)
    keys = ["exciter", "position", "hardness", "force", "noise", "velocity", "attack", "decay", "release",
            "brightness", "stiffness", "detune", "shape", "modes", "body", "body_size", "body_mix", "glide", "mode",
            "pipe", "stop_16", "stop_8", "stop_4", "stop_2_2/3", "stop_2", "mixture", "vibrato_depth",
            "wind_sag"]
    top = {"exciter": 6, "shape": 6, "body": 4, "mode": 1, "pipe": 4}
    for run in range(90):
        args = []
        for k in keys:
            v = random.choice((0, top.get(k, 127), random.randint(0, top.get(k, 127))))
            if k == "modes":
                v = random.choice((1, 32))
            args.append(f"{k}={v}")
        ev = ""
        for b in range(0, 300, 10):
            key = random.choice((0, 12, 21, 60, 96, 108, 127))
            ev += f"{b} 90 {key} {random.randint(1, 127)}\n{b + 25} b0 {random.randint(14, 31)} {random.randint(0, 127)}\n"
        x, log = render(CARD, run % n, ev, 400, *args, exe=SAN)
        check(x is not None, f"random run {run} {' '.join(args)}: {log[-600:]}")


def stops():
    """each organ stop alone sounds at its footage; a long note keeps its level"""
    i = PLENUM
    names = ("stop_16", "stop_8", "stop_4", "stop_2_2/3", "stop_2", "mixture")
    for name, ratio in zip(names, (0.5, 1, 2, 3, 4, 6)):
        args = [f"{n}={127 if n == name else 0}" for n in names]
        x, log = render(CARD, i, "0 90 60 100\n", 1500, "pipe=2", "noise=0", "detune=0", "reverb=1", *args)
        check(x is not None, f"{name}: {log}")
        if x is not None:
            c, share = cents(x[8000:40000], hz(60) * ratio)
            check(abs(c) < 3 and share > 0.9, f"{name}: {c:.1f} cents, share {share:.3f}")
    for key in (24, 60, 96):
        x, log = render(CARD, i, f"0 90 {key} 100\n", 41000, "noise=0", "detune=0")     # 30 s
        a, b = (np.sqrt(np.mean(x[s:s + 44100] ** 2)) for s in (44100, len(x) - 44100))
        check(0.97 < b / a < 1.03, f"organ key {key}: level moved from {a:.4f} to {b:.4f} in 30 s")


def wind():
    """pressure sets level, tone and pitch; sag pulls a held note down under a chord; CC 2; tremulant"""
    i = PLENUM
    plain = ("noise=0", "hardness=0", "reverb=1", "vibrato_depth=0")
    one = ("stop_16=0", "stop_4=0", "stop_2_2/3=0", "stop_2=0", "mixture=0", "stop_8=127")

    def measure(events, *args, part=slice(22050, 44100), key=60):
        x, log = render(CARD, i, events, 2800, *plain, *args)
        check(x is not None, "wind: " + log)
        s = x[part]
        X = np.abs(np.fft.rfft(s * np.hanning(len(s)), 1 << 18))
        peak = [X[int(hz(key) * n * 0.97 * (1 << 18) / 44100):int(hz(key) * n * 1.03 * (1 << 18) / 44100)].max()
                for n in (1, 3)]
        return np.sqrt(np.mean(s ** 2)), cents(s, hz(key))[0], peak[1] / peak[0]

    note = "0 90 60 100\n"
    low, mid, high = (measure(note, f"force={f}", "wind_sag=0", *one) for f in (0, 64, 127))
    check(low[0] < 0.75 * mid[0] and high[0] > 1.3 * mid[0], f"pressure and level: {low[0]} {mid[0]} {high[0]}")
    check(low[1] < -7 and abs(mid[1]) < 1.5 and high[1] > 7, f"pressure and pitch: {low[1]} {mid[1]} {high[1]}")
    check(low[2] < mid[2] < high[2], f"pressure and tone: {low[2]} {mid[2]} {high[2]}")
    blown = measure("0 b0 2 127\n" + note, "wind_sag=0", *one)
    check(blown[0] > 1.3 * mid[0] and blown[1] > 7, f"breath controller: {blown}")
    # C4 alone, then a low chord under it: the pressure drops, and the C4 with it
    chord = note + "".join(f"1500 90 {k} 100\n" for k in (25, 32, 37, 41, 44))
    for sag, lo, hi in ((0, -1.1, 1.1), (127, -12, -3)):
        a = measure(chord, f"wind_sag={sag}", part=slice(22050, 44100))
        b = measure(chord, f"wind_sag={sag}", part=slice(66150, 88200))
        check(lo < b[1] - a[1] < hi, f"sag {sag}: the held note moved {b[1] - a[1]:.1f} cents")
    for depth, lo, hi in ((0, 0.0, 0.03), (100, 0.15, 0.8)):
        x, log = render(CARD, i, note, 2800, *plain[:3], f"vibrato_depth={depth}", "wind_sag=0", *one)
        env = [np.sqrt(np.mean(x[s:s + 1024] ** 2)) for s in range(22050, 80000, 1024)]
        swing = (max(env) - min(env)) / np.mean(env)
        check(lo <= swing <= hi, f"tremulant {depth}: level swing {swing:.2f}")


def files():
    """the banks on the card: user patches load, an older version's bank becomes User0.bnk; damaged and random files do
    no harm (sanitizers)"""
    random.seed(2)
    with tempfile.TemporaryDirectory() as card:
        x, log = render(card, 0, "1 90 60 100\n", 100, exe=SAN)
        check(x is not None and 'patch 0 "Init' in log, "no Factory bank: Init: " + log)
        os.makedirs(os.path.join(card, "BNK", "PHYS"))
        shutil.copy(FACTORY, os.path.join(card, "BNK", "PHYS"))
        x, log = render(card, 1, "0 b0 0 0\n0 c0 13 0\n1 90 60 100\n", 100, exe=SAN)
        check(x is not None and np.abs(x).max() > 0.03, "program change: " + log)
        ids = 40
        head = b"VBNK\x01\x00" + ids.to_bytes(2, "little") + (128).to_bytes(2, "little") + b"\0\0\x08\x20"
        table = b"".join(i.to_bytes(2, "little") for i in (7, 20, 74) + tuple(range(200, 237)))
        slot = bytes([1, 0, 0, 0]) + b"From a file " + bytes([100, 0, 55]) + bytes(37) + bytes(8 * 136)
        good = head + table + slot
        old = os.path.join(card, "Mod-Phys.bnk")                         # of an older version: becomes User0.bnk
        path = os.path.join(card, "BNK", "PHYS", "User0.bnk")
        open(old, "wb").write(good)
        x, log = render(card, 128, "0 90 60 100\n", 100, exe=SAN, folder=card)
        check(x is not None and "From a file" in log, "bank file: " + log)
        check(os.path.exists(path) and not os.path.exists(old), "older bank file moved to BNK/PHYS/User0.bnk")
        x, log = render(card, 128, "0 90 60 100\n", 100, exe=SAN, folder=card)
        check(x is not None and "From a file" in log, "User0.bnk: " + log)
        for case in range(200):
            d = bytearray(good)
            for _ in range(random.randint(1, 30)):
                at = random.randrange(len(d) if case % 2 else 120)
                d[at:at + 1] = bytes([random.randrange(256)])
            open(path, "wb").write(bytes(d[:random.randint(0, len(d))]))
            x, log = render(card, 128, "0 90 60 100\n", 20, exe=SAN, folder=card)
            check(x is not None, f"damaged bank {case}: {log[-600:]}")


def matrix():
    """every destination and the controller sources change the sound"""
    def one(patch, *args, events="0 90 48 100\n1100 80 48 0\n"):
        x, log = render(CARD, patch, events, 4000, "vibrato_depth=0", *args)
        check(x is not None, f"matrix {args}: render {log}")
        check(x is None or np.abs(x).max() < 0.99, f"matrix {args}: clips")
        return x

    def differs(a, b):
        return a is not None and b is not None and np.sqrt(np.mean((a - b) ** 2)) > 0.002

    nylon, cello = NAMES.index("Nylon Guitar"), NAMES.index("Bowed Cello")
    for dst, name in enumerate(("pitch", "level", "brightness", "force", "position", "noise")):
        patch = cello if name in ("force", "noise") else nylon
        slot = (f"slot1_src={7}", f"slot1_dst={dst}", "slot1_amt=127")     # velocity
        check(differs(one(patch), one(patch, *slot)), f"matrix velocity to {name}: no change")
    lfo = ("lfo_rate=90", "slot1_src=6", "slot1_dst=0", "slot1_amt=90")
    check(differs(one(cello), one(cello, *lfo)), "matrix LFO to pitch: no change")
    env = ("slot1_src=1", "slot1_dst=0", "slot1_amt=100", "env_a_attack=60")
    check(differs(one(cello), one(cello, *env)), "matrix envelope A to pitch: no change")
    for src, event in ((8, "0 b0 1 127"), (9, "0 d0 127 0"), (10, "0 b0 11 127")):
        slot = (f"slot1_src={src}", "slot1_dst=1", "slot1_amt=1")      # level down
        events = event + "\n0 90 48 100\n"
        check(differs(one(cello, events=events), one(cello, *slot, events=events)), f"matrix source {src}: no change")


if __name__ == "__main__":
    n = patches()
    knobs(n)
    stops()
    wind()
    matrix()
    files()
    r = subprocess.run([os.path.join(PROJ, "build/uitest")], capture_output=True, text=True,
                       cwd=os.path.join(PROJ, "build"))
    check(r.returncode == 0, "panel:\n" + r.stdout + r.stderr)
    print(f"{n} patches; {failures} failures" if failures else f"{n} patches: all tests passed")
    sys.exit(1 if failures else 0)
