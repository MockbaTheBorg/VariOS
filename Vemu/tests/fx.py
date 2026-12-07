#!/usr/bin/env python3
"""Each of the VariOS's effects through the emulated chip: MOD-CZ plays a short note with one effect chosen by MIDI,
and the sound after the note is compared with the dry one. Needs the SDRAM dump. usage: tests/fx.py [--all-mfx]"""
import array, math, os, struct, subprocess, sys, wave

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import images  # noqa: E402

VEMU = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RATE, BLOCK = 44100, 32
CHOOSE, NOTE_ON, NOTE_OFF, END = 3000, 9000, 9300, 14000    # blocks


def render(name, ccs):
    wav = os.path.join(VEMU, "build", "fx", name + ".wav")
    os.makedirs(os.path.dirname(wav), exist_ok=True)
    events = [f"{CHOOSE + i} b0 {cc} {value}" for i, (cc, value) in enumerate(ccs)]
    events += [f"{NOTE_ON} 90 60 100", f"{NOTE_OFF} 80 60 0", f"{END - 1} peek va_fx_mfx_active 1"]
    r = subprocess.run([os.path.join(VEMU, "build", "vemu"), "render", "modcz", wav, "--blocks", str(END),
                        "--state", os.path.join(VEMU, "build", "fx", "state")],
                       input="\n".join(events) + "\n", capture_output=True, text=True, check=True,
                       env={**os.environ, "VEMU_ESPLOG": "1"})
    assert "effects off" not in r.stderr, r.stderr
    with wave.open(wav) as w:
        samples = array.array("h", w.readframes(w.getnframes()))
    loaded = int(next(l for l in r.stdout.splitlines() if l.startswith("peek")).split()[-1], 16)
    program = {}                                    # what the chip holds at the end, from the program writes
    for line in r.stderr.splitlines():
        p = line.split()
        if len(p) == 4 and p[0] == "esp" and not int(p[1], 16) & 3:
            program[int(p[2], 16)] = int(p[3], 16)
    return samples[0::2], samples[1::2], loaded, program


# the firmware's images by slot; instruction fields without the coefficient, which the routines rewrite
FIRMWARE = open(images.IMAGE, "rb").read()


def loaded_image(program, slot):
    """(address, share of matching words) of the image of the reverb or multi-effect slot nearest to the program"""
    first, words = int(slot, 16), images.SLOTS[slot]
    best = (0, 0.0)
    for s, address in images.images():
        if s != slot:
            continue
        image = struct.unpack_from(f"<{words}I", FIRMWARE, address - 0x8C000000)
        share = sum(program.get(first + i, 0) & 0x007FFC00 == w & 0x007FFC00 for i, w in enumerate(image)) / words
        if share > best[1]:
            best = (address, share)
    return best


def rms(side, first, last):
    part = side[first * BLOCK:last * BLOCK]
    return 20 * math.log10(math.sqrt(sum(x * x for x in part) / len(part)) / 32768 + 1e-9)


def measure(name, ccs):
    left, right, loaded, program = render(name, ccs)
    during = rms(left, NOTE_ON, NOTE_OFF)
    # from 0.2 s after the note: the dry voice (release 105 ms ... 1.9 s) is far down in the dry render
    tail = rms(left, NOTE_OFF + 1400, NOTE_OFF + 2800)
    side = [a - b for a, b in zip(left, right)]
    stereo = rms(side, NOTE_ON, NOTE_OFF + 1400)
    slot = "5C2" if name.startswith("mfx") else "464" if name.startswith("reverb") else None
    return during, tail, stereo, loaded, loaded_image(program, slot) if slot else None


if __name__ == "__main__":
    short = [(72, 0), (75, 0)]                      # release switched to a short loud decay
    def nrpn(msb, i, n):                            # choose a type (SDK/api/fxstd.h): choice i of n
        return [(99, msb), (98, 0), (6, (i * 128 + n - 1) // n)]
    def reverb(i):                                  # 12 choices: Keep, Off, Room 1-3, Hall 1-3, Garage, ...
        return nrpn(1, i, 12) + [(91, 127)]
    def chorus(i):                                  # 10 choices: Keep, Off, Chorus 1-4, Feedback, Flanger, ...
        return nrpn(2, i, 10) + [(93, 127)]
    cases = [("dry", []), ("reverb-room1", reverb(2)), ("reverb-hall2", reverb(6)), ("reverb-plate", reverb(9)),
             ("reverb-delay", reverb(11)), ("chorus-1", chorus(2)), ("chorus-flanger", chorus(7))]
    mfx = range(1, 42) if "--all-mfx" in sys.argv else (1, 2, 10, 20)
    cases += [(f"mfx-{t:02d}", nrpn(3, t + 1, 47)) for t in mfx]       # Off, then types 0 (Thru) ... 41
    print(f"{'effect':18}{'note':>9}{'tail':>9}{'L-R':>9}   (dBFS rms)   program in the chip: nearest image, match")
    failed, dry = 0, None
    for name, ccs in cases:
        during, tail, stereo, loaded, image = measure(name, ccs)
        ok = True
        if name.startswith("mfx"):                  # the firmware accepted the type and it is not silent
            ok = loaded == int(name[4:]) and during > -80
        elif name != "dry":                         # it changed the sound
            ok = (abs(during - dry[0]) > 0.5 or abs(tail - dry[1]) > 3 or stereo > -80)
        if name == "dry":
            dry = (during, tail)
        if image:                                   # the type's own program arrived in its slot
            ok = ok and image[1] > 0.95
        failed += not ok
        program = f"   {image[0]:08X} {100 * image[1]:5.1f} %" if image else ""
        print(f"{name:18}{during:9.1f}{tail:9.1f}{stereo:9.1f}{program}{'' if ok else '   FAILED'}", flush=True)
    sys.exit(f"{failed} effects failed" if failed else 0)
