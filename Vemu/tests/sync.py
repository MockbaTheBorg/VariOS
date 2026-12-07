#!/usr/bin/env python3
"""Front panel and PC program against the same emulated unit, in both directions:
  1. the PC program's client sets a parameter -> the unit marks the patch as edited
  2. a knob on the unit's panel is turned      -> the PC program's client reads the new value
usage: tests/sync.py [synth ...]    (default: modcz modmoog modarp)"""
import os, re, subprocess, sys, threading, time

VEMU = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GUI = os.path.join(os.path.dirname(VEMU), "GUI")
SDK = os.path.join(os.path.dirname(VEMU), "SDK", "api")
PROBE = os.path.join(VEMU, "build", "gui", "probe")


def build_probe():
    os.makedirs(os.path.dirname(PROBE), exist_ok=True)
    subprocess.run(["cc", "-O2", f"-I{GUI}/lib", f"-I{SDK}", "-o", PROBE, f"{GUI}/test/probe.c", f"{GUI}/lib/vs_alsa.c",
                    f"{GUI}/lib/vs_client.c", "-lasound"], check=True, capture_output=True)


class Unit:
    def __init__(self, synth):
        self.port = f"Vemu sync {os.getpid()} {synth}"
        self.lines = []
        self.p = subprocess.Popen([os.path.join(VEMU, "build", "vemu"), "run", synth, "--no-window", "--audio", "none",
                                   "--port", self.port, "--state", os.path.join(VEMU, "build", "sync-state", synth)],
                                  stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        threading.Thread(target=lambda: self.lines.extend(self.p.stdout), daemon=True).start()
        time.sleep(3.5)                             # past the splash screen

    def type(self, line, wait=0.4):
        self.p.stdin.write(line + "\n")
        self.p.stdin.flush()
        time.sleep(wait)

    def lcd(self):
        n = len(self.lines)
        self.type("lcd")
        shown = [re.search(r"\|(.*)\|", l).group(1) for l in self.lines[n:] if "|" in l]
        return shown[-2], shown[-1]

    def probe(self, *args):
        r = subprocess.run([PROBE, self.port, *args], capture_output=True, text=True, timeout=15, check=True)
        return {int(m[1]): int(m[2]) for m in re.finditer(r"^cc(\d+)\S* (\d+)$", r.stdout, re.M)}

    def close(self):
        self.type("quit", 0.1)
        self.p.wait(timeout=10)


def test(synth, cc):
    u = Unit(synth)
    try:
        before = u.lcd()
        # 1. PC -> unit: the unit marks the patch as edited
        u.probe(f"{cc}=33")
        time.sleep(0.8)
        after = u.lcd()
        assert "*" in after[0] and "*" not in before[0], f"LCD after PC change: {after} (before: {before})"
        assert u.probe(str(cc))[cc] == 33, "PC does not read back what it set"
        # 2. unit -> PC: knob 1. On Home it offsets the stored value, 64 = none: turned past
        # the middle it catches, then 88 stands for 33 + 24.
        for position in (0, 127, 88):
            u.type(f"knob 1 {position}", 0.2)
        time.sleep(0.6)
        value = u.probe(str(cc))[cc]
        shown = u.lcd()
        assert value == 57, f"PC reads {value} after the knob was turned to 88; LCD {shown}"
        print(f"ok  {synth}: PC set 33 -> LCD {after[0]!r}; knob to 88 (+24) -> PC reads {value}, LCD {shown[0]!r}")
    finally:
        u.close()


if __name__ == "__main__":
    # controller number of knob C1 on each synth's first page
    CC = {"modcz": 74, "modmoog": 74, "modwave": 74, "modarp": 74}
    build_probe()
    for s in sys.argv[1:] or ["modcz", "modmoog", "modarp"]:
        test(s, CC.get(s, 74))
