#!/usr/bin/env python3
"""Real time with the sound card: plays chords with reverb and chorus on and reports audio underruns and load.
usage: tests/live.py [synth] [audio device] (default: modcz default). The volume is 0: nothing is heard."""
import os, subprocess, sys, time

VEMU = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
synth = sys.argv[1] if len(sys.argv) > 1 else "modcz"
audio = sys.argv[2] if len(sys.argv) > 2 else "default"
p = subprocess.Popen([os.path.join(VEMU, "build", "vemu"), "run", synth, "--no-window", "--audio", audio, "--volume", "0",
                      "--port", f"Vemu live test {os.getpid()}", "--state", os.path.join(VEMU, "build", "live-state", synth)],
                     stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)


def say(line, wait=0.0):
    p.stdin.write(line + "\n")
    p.stdin.flush()
    time.sleep(wait)


time.sleep(3)
say("cc 12 64")
say("cc 91 100", 1)
for round in range(5):
    notes = [36 + round, 48, 52, 55, 59, 62, 64, 67]
    for n in notes:
        say(f"note {n}", 0.05)
    time.sleep(2.5)
    say("load")
    for n in notes:
        say(f"off {n}")
    time.sleep(0.5)
out, _ = p.communicate("quit\n", timeout=15)
print("\n".join(l for l in out.splitlines() if l.startswith(("render", "ran", "Vemu"))))
