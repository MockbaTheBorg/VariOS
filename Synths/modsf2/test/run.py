#!/usr/bin/env python3
"""Mod-SF2 PC tests (make test): generated SFZ instruments, SoundFont robustness, damaged files.
Everything runs the real loader and engine under ASan/UBSan (build/render_san)."""
import os, random, shutil, struct, subprocess, sys, wave
import numpy as np

ROOT = "build/t"                # the card: Mod-SF2 browses SF2/ and SFZ/ only
CARD = f"{ROOT}/SFZ"
SF2DIR = f"{ROOT}/SF2"
SF2 = "/usr/share/sounds/sf2/TimGM6mb.sf2"
FAILED = []


def check(name, ok, detail=""):
    print(("ok   " if ok else "FAIL ") + name + ("" if ok else "  " + detail))
    if not ok:
        FAILED.append(name)


def wav(path, data, bits=16, fmt=1, rate=44100, loop=None, root=None):
    """data: (frames,) or (frames, 2) floats in -1..1"""
    d = np.atleast_2d(data.T).T
    ch = d.shape[1]
    if fmt == 3:
        raw = d.astype("<f4").tobytes()
    elif bits == 8:
        raw = (np.round(d * 127) + 128).astype(np.uint8).tobytes()
    elif bits == 16:
        raw = np.round(d * 32767).astype("<i2").tobytes()
    elif bits == 24:
        v = np.round(d * 8388607).astype("<i4").reshape(-1)
        raw = v.view(np.uint8).reshape(-1, 4)[:, :3].tobytes()
    else:
        raw = np.round(d * 2147483647).astype("<i4").tobytes()
    chunks = b"fmt " + struct.pack("<IHHIIHH", 16, fmt, ch, rate, rate * ch * bits // 8, ch * bits // 8, bits)
    chunks += b"data" + struct.pack("<I", len(raw)) + raw + b"\0" * (len(raw) & 1)
    if loop:
        chunks += b"smpl" + struct.pack("<I9I6I", 60, 0, 0, 22675, root or 60, 0, 0, 0, 1, 0,
                                        0, 0, loop[0], loop[1] - 1, 0, 0)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    open(path, "wb").write(b"RIFF" + struct.pack("<I", 4 + len(chunks)) + b"WAVE" + chunks)


def render(name, events, blocks=700, root=ROOT, preset=-1, extra=()):
    out = "build/t.wav"
    if os.path.exists(out):
        os.remove(out)
    r = subprocess.run(["build/render_san", name, str(preset), out, str(blocks), *extra], text=True,
                       input="".join(e + "\n" for e in events), capture_output=True, timeout=300,
                       env=dict(os.environ, VA_ROOT=root))
    audio = None
    if os.path.exists(out) and os.path.getsize(out) > 44:
        w = wave.open(out)
        audio = np.frombuffer(w.readframes(w.getnframes()), np.int16).reshape(-1, 2) / 32768.0
    return r, audio


def freq(x, at=4000, n=16384):
    s = np.abs(np.fft.rfft(x[at:at + n] * np.hanning(n)))
    k = int(np.argmax(s))
    if not 0 < k < len(s) - 1:
        return 0.0
    a, b, c = np.log(s[k - 1:k + 2] + 1e-12)
    return (k + 0.5 * (a - c) / (a - 2 * b + c)) * 44100 / n


def rms(x, a, b):
    return float(np.sqrt(np.mean(x[a:b] ** 2)))


def sine(period, frames, amp=0.5):
    return amp * np.sin(2 * np.pi * np.arange(frames) / period)


def sfz(name, text):
    open(os.path.join(CARD, name), "w").write(text)


def make_files():
    shutil.rmtree(ROOT, ignore_errors=True)
    os.makedirs(CARD)
    os.makedirs(SF2DIR)
    s = sine(100, 4000)                 # 441 Hz, 40 periods: loops cleanly
    wav(f"{CARD}/s/m16.wav", s)
    wav(f"{CARD}/s/m8.wav", s, bits=8)
    wav(f"{CARD}/s/m24.wav", s, bits=24)
    wav(f"{CARD}/s/m32.wav", s, bits=32)
    wav(f"{CARD}/s/mf.wav", s, bits=32, fmt=3)
    wav(f"{CARD}/s/st.wav", np.stack([sine(100, 4000), sine(50, 4000)], axis=1))
    wav(f"{CARD}/s/loop.wav", s, loop=(1000, 2000))
    wav(f"{CARD}/s/with space.wav", s)
    wav(f"{CARD}/s/defined.wav", s)
    wav(f"{CARD}/s/low.wav", sine(200, 4000))
    for f in ["m16", "m8", "m24", "m32", "mf"]:
        sfz(f"{f}.sfz", f"<region> sample=s/{f}.wav pitch_keycenter=60 loop_mode=loop_continuous loop_start=0 loop_end=3999\n")
    sfz("stereo.sfz", "<region> sample=s\\st.wav pitch_keycenter=60 loop_mode=loop_continuous loop_start=0 loop_end=3999\n")
    sfz("once.sfz", "<region> sample=s/m16.wav key=60\n")
    sfz("smpl.sfz", "<region> sample=s/loop.wav ampeg_release=0.05 // loop from the file\n")
    os.makedirs(f"{CARD}/inc", exist_ok=True)
    sfz("inc/part.sfz", "<region> sample=$NAME.wav lokey=c3 hikey=b4 pitch_keycenter=c4\n")
    sfz("include.sfz", "/* a comment\n over lines */\n<control> default_path=s/\n#define $NAME defined\n"
                       "<global> loop_mode=loop_continuous loop_start=0 loop_end=3999\n#include \"inc/part.sfz\"\n")
    sfz("space.sfz", "<region> sample=s/with space.wav key=60 volume=-6 // spaces in the name\n")
    sfz("layers.sfz", "<global> loop_mode=loop_continuous loop_start=0 loop_end=3999 pitch_keycenter=60\n"
                      "<group> seq_length=2\n<region> sample=s/m16.wav seq_position=1\n"
                      "<region> sample=s/low.wav seq_position=2\n")
    sfz("switch.sfz", "<global> sw_default=24 loop_mode=loop_continuous loop_start=0 loop_end=3999 pitch_keycenter=60\n"
                      "<region> sample=s/m16.wav sw_last=24\n<region> sample=s/low.wav sw_last=25\n"
                      "<region> sample=s/low.wav trigger=release\n<region> sample=s/low.wav locc64=64\n")
    sfz("choke.sfz", "<global> loop_mode=loop_continuous loop_start=0 loop_end=3999\n"
                     "<region> sample=s/m16.wav key=60 group=1 off_by=1\n<region> sample=s/low.wav key=62 group=1 off_by=1\n")
    sfz("up.sfz", "<region> sample=s/m16.wav key=60 transpose=12 loop_mode=loop_continuous loop_start=0 loop_end=3999\n")
    sfz("missing.sfz", "<region> sample=s/none.wav\n")
    sfz("empty.sfz", "// nothing\n")


def sfz_tests():
    on = ["0 90 60 100"]
    for f in ["m16", "m8", "m24", "m32", "mf"]:
        r, a = render(f"{f}.sfz", on)
        ok = r.returncode == 0 and abs(freq(a[:, 0]) - 441) < 1 and rms(a[:, 0], 15000, 20000) > 0.02
        check(f"wav {f}: 441 Hz, loop sustains", ok, r.stdout + r.stderr[-800:])
    r, a = render("m16.sfz", ["0 90 72 100"])
    check("one octave up", abs(freq(a[:, 0]) - 882) < 2, r.stdout)
    r, a = render("up.sfz", on)
    check("transpose=12", abs(freq(a[:, 0]) - 882) < 2, r.stdout)
    r, a = render("stereo.sfz", on)
    check("stereo sample keeps its channels", abs(freq(a[:, 0]) - 441) < 1 and abs(freq(a[:, 1]) - 882) < 2, r.stdout)
    r, a = render("once.sfz", on)
    check("no loop: stops at the end", rms(a[:, 0], 100, 3900) > 0.02 and rms(a[:, 0], 4200, 20000) < 1e-4, r.stdout)
    r, a = render("smpl.sfz", ["0 90 60 100", "400 80 60 0"])
    check("smpl loop and release", rms(a[:, 0], 8000, 12000) > 0.02 and rms(a[:, 0], 18000, 22000) < 1e-4, r.stdout)
    r, a = render("include.sfz", on)
    check("#include, #define, default_path", abs(freq(a[:, 0]) - 441) < 1, r.stdout + r.stderr[-800:])
    r, a = render("space.sfz", on)
    check("sample name with a space, opcodes after it", r.returncode == 0 and abs(freq(a[:, 0], 100, 2048) - 441) < 3,
          r.stdout)
    r, a = render("include.sfz", ["0 90 84 100"])
    check("key outside the range is silent", rms(a[:, 0], 0, 22000) < 1e-5, r.stdout)
    r, a = render("layers.sfz", ["0 90 60 100", "300 80 60 0", "350 90 60 100"], blocks=900)
    check("round robin", abs(freq(a[:, 0], 1000, 8192) - 441) < 3 and abs(freq(a[:, 0], 13000, 8192) - 220.5) < 3,
          f"{freq(a[:, 0], 1000, 8192)} {freq(a[:, 0], 13000, 8192)}")
    r, a = render("switch.sfz", ["0 90 60 100", "400 80 60 0"], blocks=900)
    check("default keyswitch only; release and CC layers skipped",
          "regions 1," in r.stdout and abs(freq(a[:, 0]) - 441) < 1 and rms(a[:, 0], 20000, 25000) < 1e-4, r.stdout)
    r, a = render("choke.sfz", ["0 90 60 100", "200 90 62 100"])
    check("off_by cuts the other region", abs(freq(a[:, 0], 8000, 8192) - freq(a[:, 0], 12000, 8192)) < 3
          and freq(a[:, 0], 8000, 8192) < 300, str(freq(a[:, 0], 8000, 8192)))
    r, a = render("m16.sfz", ["0 90 60 127", "1 b0 7 50"])
    r2, b = render("m16.sfz", ["0 90 60 127"])
    check("CC7 lowers the level", rms(a[:, 0], 5000, 9000) < 0.5 * rms(b[:, 0], 5000, 9000))
    r, a = render("m16.sfz", ["0 90 60 100", "1 e0 127 127"])
    check("pitch bend +2", abs(freq(a[:, 0]) - 441 * 2 ** (2 / 12)) < 2, str(freq(a[:, 0])))
    r, a = render("m16.sfz", ["0 b0 64 127", "1 90 60 100", "100 80 60 0", "400 b0 64 0"], blocks=900)
    check("sustain pedal", rms(a[:, 0], 8000, 12000) > 0.02 and rms(a[:, 0], 22000, 26000) < 1e-3)
    r, _ = render("missing.sfz", on)
    check("missing sample is an error", r.returncode == 1 and "Sample missing" in r.stdout, r.stdout + r.stderr[-800:])
    r, _ = render("empty.sfz", on)
    check("empty file is an error", r.returncode == 1 and "No regions" in r.stdout, r.stdout + r.stderr[-800:])
    r, a = render("m16.sfz", ["0 c0 3 0"], blocks=50)
    check("program change loads the 4th .sfz", '"layers"' in r.stdout.split("midi:")[-1], r.stdout)


def sf2_tests():
    shutil.copy(SF2, f"{SF2DIR}/gm.sf2")
    ev = ["0 90 60 100", "200 80 60 0"]
    r, a = render("gm.sf2", ev, preset=0)
    r2, b = render("gm.sf2", ev, preset=0, extra=["--noseek"])
    check("same sound when seek fails (read forward)", r.returncode == 0 and r2.returncode == 0
          and np.array_equal(a, b), r2.stdout)
    r2, b = render("gm.sf2", ev, preset=0, extra=["--interrupt"])
    check("a load cancelled by a request that loads nothing is repeated", "state 2" in r2.stdout
          and np.array_equal(a, b), r2.stdout)
    r, a = render("gm.sf2", ["0 c0 40 0", "10 90 69 100"], preset=0)
    check("program change by number", '000:040' in r.stdout and rms(a[:, 0], 3000, 12000) > 0.005, r.stdout)
    r, a = render("gm.sf2", ["%d 90 %d 100" % (i, 30 + i) for i in range(70)], preset=0, blocks=300)
    check("70 notes: voices stay within 48", r.returncode == 0 and int(r.stdout.split("most voices ")[1].split(",")[0]) <= 48,
          r.stdout + r.stderr[-800:])


def damaged(rounds):
    good = open(SF2, "rb").read()
    at = good.find(b"pdta") - 8
    random.seed(1)
    bad = []
    for n in range(rounds):
        d = bytearray(good)
        kind = n % 4
        if kind == 0:                   # random bytes in the headers list
            for _ in range(random.choice([1, 5, 50, 500])):
                d[random.randrange(at, len(d))] = random.randrange(256)
        elif kind == 1:                 # huge values
            for _ in range(20):
                i = random.randrange(at + 12, len(d) - 4)
                d[i:i + 4] = random.choice([b"\xff\xff\xff\xff", b"\x00\x00\x00\x80", b"\xff\xff\x00\x00"])
        elif kind == 2:                 # truncated
            d = d[:random.randrange(1, len(d))]
        else:                           # chunk headers at the start
            for _ in range(3):
                d[random.randrange(0, 200)] = random.randrange(256)
        open(f"{SF2DIR}/bad.sf2", "wb").write(d)
        r, _ = render("bad.sf2", ["0 90 60 100", "1 90 36 127", "2 90 90 1"], preset=random.randrange(0, 30), blocks=80)
        if r.returncode not in (0, 1) or "ERROR" in r.stderr or "runtime error" in r.stderr:
            bad.append((n, kind, r.returncode, r.stderr[-1500:]))
            shutil.copy(f"{SF2DIR}/bad.sf2", f"build/bad{n}.sf2")
    check(f"{rounds} damaged SoundFonts: no crash", not bad, str(bad[:2]))

    texts = [open(os.path.join(CARD, f)).read() for f in ["include.sfz", "switch.sfz", "layers.sfz"]]
    w = open(f"{CARD}/s/loop.wav", "rb").read()
    bad = []
    for n in range(rounds):
        t = list(random.choice(texts))
        for _ in range(random.choice([1, 3, 10])):
            i = random.randrange(len(t))
            t[i:i + random.choice([0, 1, 4])] = random.choice(["<", ">", "=", "$", "#", "/*", " ", "\n", "-99999999999",
                                                               "#include \"bad.sfz\"\n", "#define $ $$$$\n", "x" * 300])
        open(f"{CARD}/bad.sfz", "w").write("".join(t))
        d = bytearray(w)
        for _ in range(random.choice([1, 4])):
            d[random.randrange(0, 60) if random.random() < .5 else random.randrange(len(d) - 70, len(d))] = random.randrange(256)
        if n % 5 == 0:
            d = d[:random.randrange(1, len(d))]
        open(f"{CARD}/s/badw.wav", "wb").write(d)
        if n % 2:
            open(f"{CARD}/bad.sfz", "w").write("<region> sample=s/badw.wav offset=100000000 end=7 loop_end=999999 loop_start=5\n"
                                               "<region> sample=s/badw.wav\n")
        r, _ = render("bad.sfz", ["0 90 60 100", "1 90 36 127"], blocks=80)
        if r.returncode not in (0, 1) or "ERROR" in r.stderr or "runtime error" in r.stderr:
            bad.append((n, r.returncode, r.stderr[-1500:]))
            shutil.copy(f"{CARD}/bad.sfz", f"build/bad{n}.sfz")
    check(f"{rounds} damaged SFZ / WAV: no crash", not bad, str(bad[:2]))


def matrix_tests():
    """the matrix by NRPN: every destination and the controller sources change the sound"""
    def nrpn(n, v):
        return ["0 b0 99 0", f"0 b0 98 {n}", f"0 b0 6 {v}"]

    def slot(src, dst, amt):                     # NRPN 0..2; choices arrive scaled to 0..127
        return nrpn(0, (src * 128 + 11) // 12) + nrpn(1, (dst * 128 + 4) // 5) + nrpn(2, amt)

    on = ["0 90 60 100"]
    _, base = render("m16.sfz", on)

    def differs(events, other=None):
        r, a = render("m16.sfz", events)
        other = base if other is None else other
        return r.returncode == 0 and rms(a[:, 0] - other[:, 0], 0, 20000) + rms(a[:, 1] - other[:, 1], 0, 20000) > 0.002

    for dst, name in enumerate(("pitch", "level", "cutoff", "resonance", "pan")):
        amount = 1 if dst in (1, 2) else 127
        extra = slot(7, 2, 1) if name == "resonance" else []
        if extra:                                   # a closed filter in slot 2, so the resonance is heard
            extra = nrpn(3, (7 * 128 + 11) // 12) + nrpn(4, (2 * 128 + 4) // 5) + nrpn(5, 1)
        _, ref = render("m16.sfz", extra + on)
        check(f"matrix velocity to {name}", differs(extra + slot(7, dst, amount) + on, ref))
    check("matrix LFO to pitch", differs(slot(6, 0, 100) + on))
    check("matrix envelope A to pitch", differs(slot(1, 0, 100) + on))
    for src, event, name in ((8, "0 b0 1 127", "wheel"), (9, "0 d0 127 0", "aftertouch"), (10, "0 b0 11 127", "expression")):
        _, ref = render("m16.sfz", [event] + on)
        check(f"matrix {name} to level", differs(slot(src, 1, 1) + [event] + on, ref))


os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
make_files()
sfz_tests()
matrix_tests()
sf2_tests()
damaged(int(sys.argv[1]) if len(sys.argv) > 1 else 300)
print("FAILED: " + ", ".join(FAILED) if FAILED else "all tests passed")
sys.exit(bool(FAILED))
