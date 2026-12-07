#!/usr/bin/env python3
"""The front-panel LEDs on the board come from the program's own H8 packets "97 row column value"
. OS 1.07 from the internal flash (no card, no USB host): TEMPO blinks by its own packets (on about 80 ms every
0.5 s), MIDI, MENU and USB stay off. PC is what OS 1.07 sends at start-up (97 00 00 01): on. USB lights while a
host is on the bus and goes off when the cable is pulled, as on the unit."""
import os, shutil, subprocess, sys

VEMU = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FAIL = []
HOME = os.environ.get("VARIOS_HOME") or os.path.expanduser("~/.varios")


def board():
    """the unit with chips of its own, made from your dumps, so that a test writes nothing of yours"""
    work = os.path.join(VEMU, "build", "leds")
    os.makedirs(work, exist_ok=True)
    shutil.copyfile(os.path.join(HOME, "dumps", "FLASH.BIN"), os.path.join(work, "nor.bin"))
    shutil.copyfile(os.path.join(HOME, "dumps", "DEV2.BIN"), os.path.join(work, "nand.img"))
    return [VEMU + "/build/vemu", "board", "--no-card", "--no-host", "--seconds", "8.5", "--events",
            "--nor", os.path.join(work, "nor.bin"), "--nand", os.path.join(work, "nand.img"), "--blank-eeprom"]


def check(cond, msg):
    print(("ok   " if cond else "FAIL ") + msg)
    if not cond:
        FAIL.append(msg)


def main():
    times = range(4000, 8000, 20)
    out = subprocess.run(board(),
                         input="".join("leds %d\n" % t for t in times), capture_output=True, text=True, timeout=600)
    samples = []
    for l in out.stdout.splitlines():
        if l.startswith("leds ") and " ms: " in l:
            samples.append({k: int(v) for k, v in (x.split("=") for x in l.split(" ms: ")[1].split())})
    check(len(samples) == len(times), "OS 1.07: %d LED samples" % len(samples))
    if not samples:
        return 1
    tempo = [s["TEMPO"] for s in samples]
    lit = sum(1 for v in tempo if v)
    edges = sum(1 for a, b in zip(tempo, tempo[1:]) if a == 0 and b)
    check(6 <= edges <= 10, "OS 1.07: TEMPO blinks, %d times in 4 s" % edges)
    check(0.08 < lit / len(tempo) < 0.3, "OS 1.07: TEMPO lit %.0f %% of the time" % (100 * lit / len(tempo)))
    for name in ("MIDI", "MENU", "USB"):
        check(all(s[name] == 0 for s in samples), "OS 1.07: %s off" % name)
    check(all(s["PC"] == 1 for s in samples), "OS 1.07: PC on (as its packets say)")
    # USB: the cable plugged in, pulled, plugged in again (OS 1.07 reads the chip's bus state at 0x0058)
    ev = "leds 2500\nhost 3000 on\nleds 4000\nhost 5000 off\nleds 6000\nhost 7000 on\nleds 8000\n"
    out = subprocess.run(board(),
                         input=ev, capture_output=True, text=True, timeout=600)
    usb = {}
    for l in out.stdout.splitlines():
        if l.startswith("leds ") and " ms: " in l:
            ms, states = l[5:].split(" ms: ")
            usb[int(float(ms))] = dict(x.split("=") for x in states.split())["USB"]
    check([usb.get(t) for t in (2500, 4000, 6000, 8000)] == ["0", "1", "0", "1"],
          "OS 1.07: USB follows the cable: no host, plugged, pulled, plugged (%s)" % usb)
    print("%d failed" % len(FAIL))
    return 1 if FAIL else 0


sys.exit(main())
