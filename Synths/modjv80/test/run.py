#!/usr/bin/env python3
"""Mod-JV80 PC tests (make test): a synthetic card with known samples goes through jvcard.py, the real loader
and the engine under ASan/UBSan (build/render_san); then damaged files. If build/ROM/JV holds converted cards
(make cards), every patch in them is loaded and played too."""
import os
import random
import re
import shutil
import struct
import subprocess
import sys
import wave

import numpy as np

sys.path.insert(0, os.path.join("..", "..", "Tools", "rom", "modjv80"))
import jv80          # noqa: E402
import jvcard        # noqa: E402
import jvrhythm      # noqa: E402

CARD = "build/t"
FAILED = []
BLOCK_HZ = 44100 / 32


def fx_block():
    """names of the effects block's entries in order (FX_RVTYPE, FX_RV+0 ...), from SDK/api/fxstd.h and fx.h"""
    known = {k: int(v) for k, v in re.findall(r"#define (VA_\w+_SLOTS)\s+(\d+)", open("../../SDK/api/fx.h").read())}
    fx = open("../../SDK/api/fxstd.h").read()
    fx = fx[fx.index("    VA_FXP_RVTYPE,"):fx.index("};", fx.index("    VA_FXP_RVTYPE,"))]
    fx = re.sub(r"/\*.*?\*/", "", fx, flags=re.S)
    names, at = {}, 0
    for item in [x.strip() for x in fx.split(",") if x.strip()]:
        name, _, expr = item.partition("=")
        name = name.strip()
        if expr:
            at = eval(expr, {}, {**known, **names})
        names[name] = at
        at += 1
    out = [None] * names["VA_FXP_COUNT"]
    starts = sorted((v, k) for k, v in names.items() if k != "VA_FXP_COUNT")
    for i, (v, k) in enumerate(starts):
        end = starts[i + 1][0] if i + 1 < len(starts) else names["VA_FXP_COUNT"]
        for j in range(v, end):
            out[j] = "FX_" + k[7:] + ("" if j == v else "+%d" % (j - v))
    return out


def parameters():
    """{id of params.c / modjv80.h: number as text}"""
    header = open("modjv80.h").read()
    block = header[header.index("P_CUTOFF"):header.index("P_PATCH\n")]
    ids, seen = [], set()
    for name in re.findall(r"\bP_\w+", block):
        if name in seen:                    # "P_TONE = P_FX + VA_FXP_COUNT" names P_FX again
            continue
        seen.add(name)
        if name == "P_FX":                  # the standard effects block: VA_FXP_COUNT entries (SDK/api/fxstd.h)
            ids += fx_block()
        else:
            ids.append(name)
    ids += re.findall(r"^    X\((\w+),", open("params.c").read(), re.M)
    return {name: str(i) for i, name in enumerate(ids)}


P = parameters()


def check(name, ok, detail=""):
    print(("ok   " if ok else "FAIL ") + name + ("" if ok else "  " + str(detail)))
    if not ok:
        FAILED.append(name)


# ---------- synthetic card ----------

def encode(x, exponent=4):
    """16-bit values -> DPCM deltas: the unit decodes acc += delta << exponent; out = acc >> 1"""
    acc, out = 0, bytearray()
    for v in x:
        d = int(np.clip(round((2 * v - acc) / (1 << exponent)), -128, 127))
        acc += d << exponent
        out.append(d & 255)
    return bytes(out)


def patch(name="T", tones=None, **common):
    """-> 362-byte card record; tones = list of parameter overrides"""
    neutral = {"pitch_keyfollow": 12, "cutoff_keyfollow": 5, "level_keyfollow": 7, "pan_keyfollow": 7,
               "tva_time_keyfollow": 7, "tvf_time_keyfollow": 7, "penv_time_keyfollow": 7,
               "tva_velocity_on": 7, "tva_velocity_off": 7, "tvf_velocity_on": 7, "tvf_velocity_off": 7,
               "penv_velocity_on": 7, "penv_velocity_off": 7, "level": 127, "pan": 64, "dry_level": 127,
               "velocity_high": 127, "tva_level1": 127, "tva_level2": 127, "tva_level3": 127, "cutoff": 127,
               "lfo1_offset": 2, "lfo2_offset": 2, "wave_group": 1, "volume_switch": 1, "hold_switch": 1}

    def pack(fields, values):
        bits = 0
        for field, pos, width, lo, hi in fields:
            v = values.get(field, max(lo, 0))
            assert lo <= v <= hi, (field, v)
            bits |= (v & ((1 << width) - 1)) << pos
        return bits
    c = {"patch_level": 127, "patch_pan": 64, "bend_up": 2, "bend_down": -2, **common}
    out = name.encode().ljust(12) + pack(jv80.COMMON, c).to_bytes(14, "little")
    tones = tones or [{}]
    for t in range(4):
        values = {**neutral, "tone_switch": 1, **tones[t]} if t < len(tones) else {}
        out += pack(jv80.TONE, values).to_bytes(84, "little")
    return out


def rhythm(keys):
    """-> a 2684-byte rhythm set; keys: {key number: overrides}"""
    neutral = {"tone_switch": 1, "wave_group": 1, "source_key": 60, "sustain": 1, "level": 127, "pan": 64,
               "dry_level": 127, "cutoff": 127, "tva_level1": 127, "tva_level2": 127, "tva_level3": 127,
               "penv_velocity_time": 7, "tvf_velocity_time": 7, "tva_velocity_time": 7}
    out = b""
    for k in range(36, 97):
        values = {**neutral, **keys[k]} if k in keys else {}
        bits = 0
        for field, pos, width, lo, hi in jvrhythm.FIELDS:
            v = values.get(field, max(lo, 0))
            assert lo <= v <= hi, (field, v)
            bits |= (v & ((1 << width) - 1)) << pos
        out += bits.to_bytes(44, "little")
    return out


RHYTHM = {
    36: {}, 38: {"source_key": 72},
    40: {"sustain": 0, "tva_time3": 32, "tva_level3": 0},                       # one-shot with its own end
    42: {"mute_group": 1, "pan": 0}, 46: {"mute_group": 1, "pan": 127}, 48: {"pan": 127},
    50: {"bend_range": 12}, 52: {"tone_switch": 0}, 54: {"mute_group": 2, "pan": 0},
}


def card(patches, sets=()):
    """-> plain 1 MB card image; samples 0..5, one multisample each"""
    img = bytearray(1 << 20)
    img[0x20:0x24] = b"TEST"
    img[0x40:0x42] = struct.pack(">H", 320)
    img[0x53] = 2
    t = np.arange(4000)
    sine = np.round(10000 * np.sin(2 * np.pi * t / 100))
    ramp = np.round(sine * t / 4000)                    # grows: shows the playing direction
    #           audio, loop start, end, type, root, fine, loop fine
    specs = [(sine[:2000], 1000, 1999, 0, 60, 1024, 1024),     # 0 forward loop, 320 Hz
             (sine[:3200], 3199, 3199, 2, 60, 1024, 1024),     # 1 one-shot, 100 ms
             (sine[:2001], 1001, 2000, 1, 60, 1024, 1024),     # 2 ping-pong; its deltas sum to zero
             (ramp[:3200], 3199, 3199, 6, 60, 1024, 1024),     # 3 reversed one-shot
             (sine[:2000], 1000, 1999, 0, 60, 1124, 524),      # 4 +10 cents, loop another -50
             (sine[:2000], 400, 1999, 0, 60, 1024, 1024)]      # 5 loop begins before the start (below)
    at = 0x8000
    rows = []
    for i, (x, loop, end, kind, root, fine, lfine) in enumerate(specs):
        data = encode(x)
        data += bytes(-len(data) % 16)
        img[at:at + len(data)] = data
        first = (at - 0x8000) // 16
        for f in range(first, first + len(data) // 16):
            img[0x400 + f // 2] |= 4 << (4 * (f & 1))
        start = at + 1200 if i == 5 else at
        rows.append(struct.pack(">B", 127) + start.to_bytes(3, "big") + (at + loop).to_bytes(3, "big") +
                    (at + end).to_bytes(3, "big") + b"\0\0" + bytes((kind, root)) + struct.pack(">HH", fine, lfine))
        at += len(data) + 16
    multis = []
    for i in range(len(specs)):
        multis.append(f"W{i}".encode().ljust(12) + bytes([127] * 16) + struct.pack(">16H", i, *[0xFFFF] * 15))
    multis.append(b"SPLIT".ljust(12) + bytes([59, 127] + [127] * 14) + struct.pack(">16H", 0, 1, *[0xFFFF] * 14))
    where = []
    pos = 0x90000
    for table in (b"".join(rows), b"".join(multis), b"".join(patches)):
        where.append(pos)
        img[pos:pos + len(table)] = table
        pos += len(table) + 64
    struct.pack_into(">4H", img, 0x60, len(rows), len(multis), 0, len(patches))
    struct.pack_into(">4I", img, 0x80, where[0], where[1], 0, where[2])
    if sets:
        img[pos:pos + 2684 * len(sets)] = b"".join(sets)
        struct.pack_into(">H", img, 0x68, len(sets))
        struct.pack_into(">I", img, 0x90, pos)
    return bytes(img)


def render(index, events=(), blocks=700, root=CARD, bank=0, extra=()):
    out = "build/t.wav"
    if os.path.exists(out):
        os.remove(out)
    here = os.getcwd()          # the render runs in the card folder: the patch bank is opened there
    r = subprocess.run([here + "/build/render_san", str(bank), str(index), os.path.abspath(out), str(blocks), *extra], text=True, errors="replace", cwd=root,
                       input="".join(e + "\n" for e in events), capture_output=True, timeout=300,
                       env=dict(os.environ, VA_ROOT="."))
    audio = None
    if os.path.exists(out) and os.path.getsize(out) > 44:
        w = wave.open(out)
        audio = np.frombuffer(w.readframes(w.getnframes()), np.int16).reshape(-1, 2) / 32768.0
    return r, audio


def freq(x, at=2000, n=16384):
    s = np.abs(np.fft.rfft(x[at:at + n] * np.hanning(n)))
    k = int(np.argmax(s))
    if not 0 < k < len(s) - 1 or s[k] < 1e-3:
        return 0.0
    a, b, c = np.log(s[k - 1:k + 2] + 1e-12)
    return (k + 0.5 * (a - c) / (a - 2 * b + c)) * 44100 / n


def rms(x, a=0, b=None):
    """x between blocks a and b"""
    part = x[a * 32:None if b is None else b * 32]
    return float(np.sqrt(np.mean(part ** 2)))


def cents(got, want):
    return 1200 * np.log2(got / want) if got > 0 else 1e9


ON, OFF = "0 90 60 100", "600 80 60 0"

CASES = [
    ("basic", {}, {}),
    ("coarse", {"coarse": -12}, {}),
    ("fixed pitch", {"pitch_keyfollow": 5}, {}),
    ("fine", {"wave_number": 4}, {}),
    ("oneshot", {"wave_number": 1}, {}),
    ("pingpong", {"wave_number": 2}, {}),
    ("reverse", {"wave_number": 3}, {}),
    ("early loop", {"wave_number": 5}, {}),
    ("release", {"tva_time4": 32}, {}),
    ("attack", {"tva_time1": 80}, {}),
    ("lowpass", {"filter_mode": 1, "cutoff": 0}, {}),
    ("highpass", {"filter_mode": 2, "cutoff": 100}, {}),
    ("velocity", {"tva_velocity_level": 63}, {}),
    ("delay", {"delay_time": 16}, {}),
    ("key off", {"delay_time": 128, "wave_number": 1}, {}),
    ("left", {"pan": 0}, {}),
    ("sends", {"dry_level": 0, "reverb_send": 127, "chorus_send": 0}, {}),
    ("split", {"wave_number": 6}, {}),
    ("decay", {"tva_time1": 0, "tva_time2": 24, "tva_level2": 0, "tva_level3": 0}, {}),
    ("solo", {}, {"key_assign": 1}),
    ("effects", {}, {"reverb_type": 4, "reverb_level": 90, "chorus_type": 2, "chorus_level": 70, "chorus_output": 1}),
    ("portamento", {}, {"porta_switch": 1, "porta_mode": 1, "porta_time": 64}),
    ("fade in", {"level": 0, "mod_dest1": 4, "mod_sense1": 63}, {}),
    ("playmate", {"delay_time": 64, "delay_mode": 2}, {}),
    ("fxm", {"fxm_switch": 1, "fxm_depth": 7}, {}),
]


def main():
    shutil.rmtree(CARD, ignore_errors=True)
    os.makedirs(CARD + "/ROM/JV")
    patches = [patch(name, [tone], **common) for name, tone, common in CASES]
    patches.append(patch("layers", [{"velocity_high": 63}, {"velocity_low": 64, "coarse": 12}], velocity_switch=1))
    names = [c[0] for c in CASES] + ["layers"]
    image = jvcard.convert(card(patches, [rhythm(RHYTHM)]), "TEST")
    open(CARD + "/ROM/JV/Test.bin", "wb").write(image)
    n = {name: i for i, name in enumerate(names)}

    r, a = render(n["basic"], [ON, OFF])
    check("loads and renders", r.returncode == 0 and "state 2" in r.stdout, r.stdout + r.stderr[-2000:])
    if a is None:
        sys.exit("nothing rendered")
    base = a[:, 0]
    check("root key pitch", abs(cents(freq(base), 320)) < 1, freq(base))
    check("level", 0.05 < np.abs(base).max() < 0.5, np.abs(base).max())
    check("stops after release", rms(base, 620) == 0, rms(base, 620))
    _, a = render(n["basic"], ["0 90 72 100"])
    check("octave up", abs(cents(freq(a[:, 0]), 640)) < 1, freq(a[:, 0]))
    _, a = render(n["basic"], ["0 e0 127 127", ON])
    check("bend up 2", abs(cents(freq(a[:, 0]), 320 * 2 ** (2 / 12))) < 3, freq(a[:, 0]))
    _, a = render(n["coarse"], [ON])
    check("coarse tune", abs(cents(freq(a[:, 0]), 160)) < 1, freq(a[:, 0]))
    _, a = render(n["fixed pitch"], ["0 90 84 100"])
    check("key follow 0", abs(cents(freq(a[:, 0]), 320)) < 1, freq(a[:, 0]))
    _, a = render(n["fine"], [ON])
    check("fine and loop fine tune", abs(cents(freq(a[:, 0]), 320) - (10 - 50)) < 1, cents(freq(a[:, 0]), 320))
    r, a = render(n["oneshot"], [ON])
    check("one-shot ends", rms(a[:, 0], 0, 100) > 0.02 and rms(a[:, 0], 150) == 0 and "active at end 0" in r.stdout,
          r.stdout)
    _, a = render(n["pingpong"], [ON])
    # the deltas read backwards continue this sine: no kink, no other partials, the exact pitch
    x = a[2000:18384, 0]
    s = np.abs(np.fft.rfft(x * np.blackman(len(x)))) ** 2
    k = int(np.argmax(s))
    rest = 1 - s[k - 6:k + 7].sum() / s.sum()
    check("ping-pong turns as the chip does", abs(cents(freq(a[:, 0]), 320)) < 1 and rest < 1e-4, (freq(a[:, 0]), rest))
    _, a = render(n["reverse"], [ON])
    check("reverse", rms(a[:, 0], 0, 30) > 2 * rms(a[:, 0], 100, 130), (rms(a[:, 0], 0, 30), rms(a[:, 0], 100, 130)))
    _, a = render(n["early loop"], [ON])
    check("loop before the start", abs(cents(freq(a[:, 0]), 320)) < 1 and rms(a[:, 0], 400, 600) > 0.02, freq(a[:, 0]))
    _, a = render(n["release"], [ON, "200 80 60 0"], 900)
    check("release tail", rms(a[:, 0], 220, 300) > 0.01 and rms(a[:, 0], 880) < rms(a[:, 0], 220, 300) / 5,
          (rms(a[:, 0], 220, 300), rms(a[:, 0], 880)))
    _, a = render(n["attack"], [ON])
    check("attack", rms(a[:, 0], 0, 50) < rms(a[:, 0], 200, 250) / 2, (rms(a[:, 0], 0, 50), rms(a[:, 0], 200, 250)))
    _, a = render(n["lowpass"], ["0 90 84 100"])
    _, b = render(n["basic"], ["0 90 84 100"])
    check("low pass", rms(a[:, 0], 100, 600) < rms(b[:, 0], 100, 600) / 10, rms(a[:, 0], 100, 600))
    _, a = render(n["highpass"], [ON])
    check("high pass", rms(a[:, 0], 100, 600) < rms(base, 100, 600) / 10, rms(a[:, 0], 100, 600))
    _, a = render(n["velocity"], ["0 90 60 32"])
    check("velocity", rms(a[:, 0], 100, 600) < rms(base, 100, 600) / 2, rms(a[:, 0], 100, 600))
    _, a = render(n["delay"], [ON])
    check("tone delay", rms(a[:, 0], 0, 100) == 0 and rms(a[:, 0], 600) > 0.02, (rms(a[:, 0], 0, 100), rms(a[:, 0], 600)))
    _, a = render(n["key off"], [ON, "300 80 60 0"])
    _, b = render(n["delay"], [ON, "100 80 60 0"], 900)
    check("delayed release", rms(b[:, 0], 380, 440) > 0.02 and rms(b[:, 0], 500) == 0, (rms(b[:, 0], 380, 440), rms(b[:, 0], 500)))
    check("key-off tone", rms(a[:, 0], 0, 300) == 0 and rms(a[:, 0], 300, 400) > 0.02, rms(a[:, 0], 300, 400))
    _, a = render(n["left"], [ON])
    check("pan", rms(a[:, 1]) == 0 and rms(a[:, 0]) > 0.02, (rms(a[:, 0]), rms(a[:, 1])))
    _, a = render(n["sends"], [ON])
    _, b = render(n["sends"], [ON], extra=["--sends"])
    check("effect sends", rms(a) == 0 and rms(b[:, 0]) > 0.01 and rms(b[:, 1]) == 0, (rms(a), rms(b[:, 0]), rms(b[:, 1])))
    _, a = render(n["split"], ["0 90 48 100"])
    r, b = render(n["split"], ["0 90 72 100"])
    check("multisample zones", rms(a[:, 0], 400, 600) > 0.02 and rms(b[:, 0], 400, 600) == 0, r.stdout)
    r, a = render(n["decay"], [ON])
    check("decayed voice is freed", "active at end 0" in r.stdout, r.stdout)
    r, a = render(n["basic"], ["0 b0 64 127", ON, "100 80 60 0", "400 b0 64 0"])
    check("sustain pedal", rms(a[:, 0], 200, 400) > 0.02 and rms(a[:, 0], 420) == 0, rms(a[:, 0], 200, 400))
    r, a = render(n["solo"], ["0 90 60 100", "100 90 72 100"])
    check("solo", abs(cents(freq(a[:, 0]), 640)) < 1 and "active at end 1" in r.stdout, (freq(a[:, 0]), r.stdout))
    r, a = render(n["solo"], ["0 90 60 100", "100 90 72 100", "200 80 72 0"])
    check("solo returns to the held key", abs(cents(freq(a[:, 0], 8000, 8192), 320)) < 3, freq(a[:, 0], 8000, 8192))
    r, _ = render(n["effects"], [ON])
    check("patch effects", "fx: reverb 4 level 90, chorus 3 level 0 to reverb 70" in r.stdout, r.stdout)
    check("no chorus feedback unless the patch asks", "feedback 49\n" in r.stdout, r.stdout)     # 49 = none
    _, a = render(n["portamento"], ["0 90 48 100", "10 80 48 0", "20 90 72 100"], 900)
    early, late = freq(a[:, 0], 1000, 2048), freq(a[:, 0], 24000, 4096)
    check("portamento", early < 560 and abs(cents(late, 640)) < 5, (early, late))
    _, a = render(n["layers"], ["0 90 60 40"])
    _, b = render(n["layers"], ["0 90 60 100"])
    check("velocity switch", abs(cents(freq(a[:, 0]), 320)) < 1 and abs(cents(freq(b[:, 0]), 640)) < 1,
          (freq(a[:, 0]), freq(b[:, 0])))
    _, a = render(n["fade in"], [ON, "300 b0 1 127"])
    check("level modulation", rms(a[:, 0], 0, 300) == 0 and rms(a[:, 0], 320, 600) > 0.02,
          (rms(a[:, 0], 0, 300), rms(a[:, 0], 320, 600)))
    _, a = render(n["playmate"], ["0 90 60 100", "300 90 72 100"], 900)
    check("playmate", rms(a[:, 0], 0, 590) == 0 and rms(a[:, 0], 620, 800) > 0.02, (rms(a[:, 0], 0, 590), rms(a[:, 0], 620, 800)))
    # a 125 Hz square wave on the pitch: partials 125 Hz either side of the note, as strong as on the emulator
    def partial(x, f):
        s = np.abs(np.fft.rfft(x[2000:18384] * np.hanning(16384)))
        k = round(f * 16384 / 44100)
        return s[k - 3:k + 4].max()
    _, a = render(n["fxm"], [ON])
    x = a[:, 0]
    side = [partial(x, f) / partial(x, 320) for f in (195, 445)]
    clean = [partial(base, f) / partial(base, 320) for f in (195, 445)]
    check("FXM sidebands", min(side) > 0.15 and max(side) < 0.5 and max(clean) < 0.01, (side, clean))
    # events: block, status in hex, data in decimal; CC74 = cutoff down to 0, then two program changes
    _, b = render(n["basic"], ["1 b0 74 0", "100 c0 1 0", "200 c0 0 0", "210 90 60 100"])
    check("cutoff knob ends with its patch", abs(cents(freq(b[:, 0], 8000, 8192), 320)) < 3 and
          rms(b[:, 0], 300, 600) > 0.9 * rms(base, 100, 400), (freq(b[:, 0], 8000, 8192), rms(b[:, 0], 300, 600), rms(base, 100, 400)))
    r, a = render(n["basic"], [ON, "100 c0 1 0", "110 90 60 100"])
    check("program change", f"midi: bank 0 patch 1 state 2" in r.stdout and abs(cents(freq(a[:, 0]), 160)) < 1, r.stdout)
    r, a = render(n["basic"], [ON], extra=["--noseek"])
    check("loads without seek", r.returncode == 0 and abs(cents(freq(a[:, 0]), 320)) < 1, r.stdout + r.stderr[-2000:])
    _, a = render(n["basic"], [ON], extra=["--set", P["P_TRANSPOSE"], "36"])
    check("panel transpose", abs(cents(freq(a[:, 0]), 640)) < 1, freq(a[:, 0]))
    r, a = render(n["basic"], [f"{i} 90 {20 + i % 100} 100" for i in range(300)])
    check("voice stealing", r.returncode == 0 and "most voices 3" in r.stdout, r.stdout + r.stderr[-2000:])

    # editing the patch: values are the parameter's number minus its lowest value
    def at(block, name, value):
        return f"{block} ff {P[name]} {value}"
    def run(events, blocks=900):
        r, a = render(n["basic"], events, blocks)
        if r.returncode or "Sanitizer" in r.stderr:
            check("render", False, r.stdout + r.stderr[-1500:])
        return r, a[:, 0]
    _, a = run([ON, at(300, "T_COARSE", 48 + 12)])
    check("edit: pitch of a playing note stays, the next note has it", abs(cents(freq(a, 12000, 8192), 320)) < 3, freq(a, 12000, 8192))
    _, a = run([at(0, "T_COARSE", 48 - 12), ON])
    check("edit: coarse tune", abs(cents(freq(a), 160)) < 1, freq(a))
    _, a = run([ON, at(300, "T_LEVEL", 64)])
    check("edit: level changes while the note sounds", 0.05 < rms(a, 320, 590) / rms(a, 100, 290) < 0.4, rms(a, 320, 590) / rms(a, 100, 290))
    _, a = run([ON, at(300, "T_FMODE", 1), at(300, "T_CUTOFF", 0)])
    check("edit: filter", rms(a, 320, 590) < rms(a, 100, 290) / 5, rms(a, 320, 590))
    r, a = run([ON, at(100, "T_WAVE", 1), "200 80 60 0", "210 90 60 100"])
    check("edit: another wave is loaded (a one-shot)", rms(a, 220, 300) > 0.02 and rms(a, 400, 600) == 0 and "state 2" in r.stdout, r.stdout)
    r, a = run([ON, at(100, "T_ON", 0), "200 90 62 100"])
    check("edit: tone off", rms(a, 220, 600) == 0, (rms(a, 220, 600), r.stdout))
    r, a = run([at(0, "P_TONE", 1), at(0, "T_ON", 1), at(1, "T_COARSE", 60), "5 90 60 100"])
    check("edit: second tone on, with its own tuning", "set " + P["T_ON"] + " 1: value 1" in r.stdout and rms(a, 100, 500) > rms(base, 100, 500) * 0.9,
          (r.stdout, rms(a, 100, 500)))
    r, a = run([at(0, "P_TONE", 4), at(0, "T_COARSE", 48 - 12), at(0, "P_TONE", 2), "1 ff " + P["P_LFO"] + " 0", ON])
    check("edit: all tones at once", abs(cents(freq(a), 160)) < 1 and f"set {P['P_TONE']} 2: value 2" in r.stdout, (freq(a), r.stdout))
    r, a = run([at(0, "FX_RVTYPE", 6), at(0, "FX_RVLEV", 33), ON])      # stored 6 = reverb type 5 (0 keep, 1 off)
    check("edit: reverb of the patch", "fx: reverb 5 level 33" in r.stdout, r.stdout)
    r, a = run([at(0, "T_COARSE", 36), "5 fc 0 0", "10 90 60 100"])
    check("revert", abs(cents(freq(a), 320)) < 1, (freq(a), r.stdout))
    r, a = run([at(0, "T_COARSE", 36), "5 fd 0 1", "10 fd 0 0", "20 90 60 100"])
    check("another patch drops the changes", abs(cents(freq(a), 320)) < 1, (freq(a), r.stdout))
    # user patches: our bank, on top of the files
    bnk = CARD + "/BNK/JV/User0.bnk"
    def forget():
        for f in (bnk, CARD + "/Mod-JV80.bnk", CARD + "/BNK/Mod-JV80.bnk", CARD + "/BNK/JV/User.bnk"):     # older banks become User0.bnk
            if os.path.exists(f):
                os.remove(f)
    forget()
    r, a = run([at(0, "T_COARSE", 36), "5 fe 7 0", "10 fd 0 1", "20 fd 100 7", "30 90 60 100"])
    check("write and load a user patch", 'user 1 write 2' in r.stdout and 'name "WRITTEN' in r.stdout and
          abs(cents(freq(a), 160)) < 1, (freq(a), r.stdout))
    check("only the slots up to the used one are written", 0 < os.path.getsize(bnk) < 8000,
          os.path.getsize(bnk))
    r, a = render(7, ["0 90 60 100"], 700, bank=100)
    check("user patch after a restart", r.returncode == 0 and abs(cents(freq(a[:, 0]), 160)) < 1, r.stdout + r.stderr[-1500:])
    forget()
    # any value of any parameter, with notes playing
    random.seed(2)
    values = [f"{b} ff {random.randrange(int(P['P_TONE']), len(P))} {random.choice((0, 1, 2, 63, 64, 126, 127, random.randrange(128)))}"
              for b in range(0, 3000, 3)]
    notes = [f"{b} 90 {36 + b % 48} {1 + b % 127}" for b in range(1, 3000, 37)]
    r, _ = render(n["basic"], sorted(values + notes, key=lambda e: int(e.split()[0])), 3000)
    check("random edits", r.returncode == 0 and "Sanitizer" not in r.stderr and "runtime error" not in r.stderr, r.stdout[-500:] + r.stderr[-1500:])
    forget()

    # the rhythm set follows the patches
    kit = len(names)
    def drum(events, blocks=900):
        r, a = render(kit, events, blocks)
        if r.returncode or "Sanitizer" in r.stderr or "runtime error" in r.stderr:
            check("rhythm render", False, r.stdout + r.stderr[-1500:])
        return r, a
    r, a = drum(["0 90 36 100"])
    check("rhythm key", "state 2" in r.stdout and abs(cents(freq(a[:, 0]), 320)) < 1, (r.stdout, freq(a[:, 0])))
    _, a = drum(["0 90 38 100"])
    check("source key sets the pitch", abs(cents(freq(a[:, 0]), 640)) < 1, freq(a[:, 0]))
    r, a = drum(["0 90 52 100", "5 90 35 100", "10 90 97 100"])
    check("keys without a sound", rms(a) == 0 and "active at end 0" in r.stdout, r.stdout)
    _, a = drum(["0 90 36 100", "100 80 36 0"])
    check("sustain key ends at key off", rms(a[:, 0], 0, 90) > 0.02 and rms(a[:, 0], 120) == 0, rms(a[:, 0], 120))
    r, a = drum(["0 90 40 100", "20 80 40 0"])
    check("one-shot key ignores key off, then ends", rms(a[:, 0], 40, 150) > 0.02 and rms(a[:, 0], 800) == 0 and
          "active at end 0" in r.stdout, (rms(a[:, 0], 40, 150), r.stdout))
    _, a = drum(["0 90 46 100", "300 90 42 100"])
    check("mute group", rms(a[:, 1], 100, 290) > 0.02 and rms(a[:, 1], 310) == 0 and rms(a[:, 0], 320) > 0.02,
          (rms(a[:, 1], 310), rms(a[:, 0], 320)))
    _, ref = drum(["0 90 46 100"])                   # the same note, left alone: the ratio is the fade
    fade = [rms(a[:, 1], b, b + 1) / rms(ref[:, 1], b, b + 1) for b in range(299, 308)]
    check("a muted note fades over a few ms", fade[0] > 0.99 and 0.2 < fade[3] < 0.8 and fade[-1] == 0 and
          all(x >= y - 0.01 for x, y in zip(fade, fade[1:])), fade)
    for other in (48, 54):
        _, a = drum([f"0 90 {other} 100", "300 90 42 100"])
        x = a[:, 1] if other == 48 else a[:, 0]
        check(f"key {other} is not in the group", rms(x, 310) > 0.9 * rms(x, 100, 290), (rms(x, 100, 290), rms(x, 310)))
    r, _ = drum(["0 90 36 100", "100 90 36 100"])
    check("strikes without a group pile up", "active at end 2" in r.stdout, r.stdout)
    r, _ = drum(["0 90 42 100", "100 90 42 100"])
    check("a key in a group mutes itself", "active at end 1" in r.stdout, r.stdout)
    r, _ = drum(["0 90 36 100", "100 90 36 100", "200 80 36 0"])
    check("key off releases every strike", "active at end 0" in r.stdout, r.stdout)
    _, a = drum(["0 e0 127 127", "1 90 50 100"])
    check("bend range of the key", abs(cents(freq(a[:, 0]), 640)) < 3, freq(a[:, 0]))
    _, a = drum(["0 e0 127 127", "1 90 36 100"])
    check("no bend without a range", abs(cents(freq(a[:, 0]), 320)) < 1, freq(a[:, 0]))
    r, a = drum([f"0 ff {P['T_ON']} 0", f"1 ff {P['T_WAVE']} 3", f"2 ff {P['C_LEVEL']} 0", "20 90 36 100"])
    check("tones are not edited, the common part is", f"set {P['T_ON']} 0: value 0" in r.stdout and rms(a, 100) == 0,
          (r.stdout, rms(a, 100)))
    r, _ = drum(["5 fe 0 0", "50 90 36 100"])
    check("a rhythm set is not stored as a user patch", "write 2" not in r.stdout and
          not os.path.exists(bnk), r.stdout)
    r, a = render(n["basic"], [f"0 c0 {kit} 0", "20 90 38 100"])
    check("program change to a rhythm set and its pitch", f"midi: bank 0 patch {kit} state 2" in r.stdout and
          abs(cents(freq(a[:, 0]), 640)) < 1, r.stdout)
    r, a = render(kit, ["0 c0 0 0", "20 90 60 100"])
    check("and back to a patch", "patch 0 state 2" in r.stdout and abs(cents(freq(a[:, 0]), 320)) < 1, r.stdout)
    random.seed(3)
    notes = [f"{b} {random.choice(('90', '90', '80'))} {random.randrange(30, 102)} {random.randrange(128)}" for b in range(0, 2000, 2)]
    r, _ = drum(notes, 2000)
    check("many strikes", r.returncode == 0, r.stdout[-500:])

    # damaged files: an error or silence, never a crash or a sanitizer report
    random.seed(1)
    crashes = []
    patch_end = struct.unpack_from("<I", image, 44)[0]
    for i in range(150):
        bad = bytearray(image)
        if i % 5 == 0:
            del bad[random.randrange(1, len(bad)):]
        else:
            for _ in range(random.choice((1, 4, 40))):
                bad[random.randrange(4, patch_end)] = random.randrange(256)
        os.makedirs("build/bad/ROM/JV", exist_ok=True)
        open("build/bad/ROM/JV/Bad.bin", "wb").write(bad)
        r, _ = render(random.randrange(len(names) + 1), [ON, "20 90 42 100", "50 90 72 127", "100 80 60 0"], 200, "build/bad")
        if "Sanitizer" in r.stderr or "runtime error" in r.stderr or r.returncode not in (0, 1):
            crashes.append((i, r.returncode, r.stderr[-1500:]))
    check("damaged files", not crashes, crashes[:1])

    if os.path.isdir("build/ROM/JV"):
        r = subprocess.run(["build/render", "--all"], capture_output=True, text=True, errors="replace", env=dict(os.environ, VA_ROOT="build"))
        sys.stdout.write(r.stdout[-3000:])
        check("every patch of the converted cards", r.returncode == 0 and " 0 load errors" in r.stdout, r.stderr[-1500:])

    print(f"{len(FAILED)} failed" if FAILED else "all passed")
    return 1 if FAILED else 0


if __name__ == "__main__":
    sys.exit(main())
