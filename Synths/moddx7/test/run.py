#!/usr/bin/env python3
"""The instrument on the PC (build/app): the banks that come with Dexed, DX7 SysEx, storing, odd files, panel."""
import os, random, re, shutil, subprocess, sys

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CARD = os.path.join(HERE, "build", "card")
APP = os.path.join(HERE, "build", "app")
failed = 0


def check(what, ok, detail=""):
    global failed
    print("%s %s%s" % ("ok  " if ok else "FAIL", what, "" if ok else "\n" + detail))
    failed += not ok


def run(script):
    env = dict(os.environ, VA_ROOT=CARD, ASAN_OPTIONS="detect_leaks=0")
    # the patch bank is opened in the working folder (SDK/api/host/hostfw.c): run in the card folder
    p = subprocess.run([os.path.abspath(APP)], input=script, env=dict(env, VA_ROOT="."), cwd=CARD, capture_output=True,
                       text=True, timeout=600)
    if p.returncode:
        print(p.stdout[-3000:], p.stderr[-3000:])
        check("run", False, "exit %d" % p.returncode)
    return p.stdout


def dump(voices):
    data = b"".join(voices)
    return b"\xf0\x43\x00\x09\x20\x00" + data + bytes([-sum(data) & 127, 0xf7])


def packed(name, alg):
    """one packed voice: the init voice with a name and algorithm"""
    op = bytes([99, 99, 99, 99, 99, 99, 99, 0, 39, 0, 0, 0, 7 << 3, 0, 0, 1 << 1, 0])
    loud = op[:14] + bytes([99]) + op[15:]
    return (op * 5 + loud + bytes([99, 99, 99, 99, 50, 50, 50, 50, alg, 8, 35, 0, 0, 0, 1 | 3 << 4, 24]) +
            name.ljust(10).encode())


shutil.rmtree(CARD, ignore_errors=True)
os.makedirs(os.path.join(CARD, "SYX"))
BUILTIN = os.path.join(HERE, "..", "..", "RomCard", "SYX", "DX7")   # the banks that come with Dexed
for n in os.listdir(BUILTIN):
    if n.startswith(("Dexed_", "SynprezFM_")):
        shutil.copy(os.path.join(BUILTIN, n), os.path.join(CARD, "SYX"))
banks = sorted(n for n in os.listdir(os.path.join(CARD, "SYX")) if n.lower().endswith(".syx"))
os.makedirs(os.path.join(CARD, "BNK", "DX7"))                       # our Factory bank (SDK/api/patch.h)
shutil.copy(os.path.join(HERE, "..", "..", "RomCard", "BNK", "DX7", "Factory.bnk"), os.path.join(CARD, "BNK", "DX7"))

# every voice of every bank sounds and stays finite
out = run("boot\n" + "".join("load %s\nsweep\n" % b for b in banks))
rows = re.findall(r"sweep .*: (\d+) voices, (\d+) silent", out)
total, silent = sum(int(a) for a, _ in rows), sum(int(b) for _, b in rows)
check("%d banks, %d voices play (%d silent)" % (len(rows), total, silent),
      len(rows) == len(banks) and total >= 32 * len(banks) and silent < total / 50, out[-2000:])

# notes end: no voice left sounding
out = run("boot\nvoice 3\nplay 60 100 300\nplay 36 127 300\nmidi b0 64 127\nplay 60 100 100\nmidi b0 64 0\nwait 8000\n"
          "play 64 90 100\n")
check("notes play", all(float(v) > 0.01 for v in re.findall(r"peak ([\d.]+)", out)), out)

# a note right behind a program change (same block) must sound
out = run("boot\nmidi c0 5\nplay 60 100 300\n")
check("note right after a program change", all(float(v) > 0.01 for v in re.findall(r"peak ([\d.]+)", out)), out)

# two parts: voices counted after each note. ids 160 mode, 161 edit part, 162 split, 163 B channel, 165 / 168 pan
def holds(script):
    return [(float(a), float(b), int(c)) for a, b, c in
            re.findall(r"(?:hold|release) \d+ \d+: left ([\d.]+) right ([\d.]+) voices (\d+)", run(script))]


r = holds("boot\nvoice 10\nhold 0 60\n")
check("single: one voice, same level left and right", r[0][2] == 1 and r[0][0] == r[0][1] > 0.01, str(r))
r = holds("boot\nset 160 1\nset 161 1\nvoice 2\nhold 0 60\nhold 1 62\nrelease 0 60\n")
check("dual: every note starts both parts (omni: any channel)", [x[2] for x in r] == [2, 4, 2], str(r))
r = holds("boot\nset 160 2\nset 162 60\nset 165 0\nset 168 127\nhold 0 48\nrelease 0 48\nhold 0 72\nrelease 0 72\n")
check("split: low keys play A (left), high keys B (right)",
      r[0][0] > 0.01 and r[0][1] < 1e-4 and r[2][1] > 0.01 and r[2][0] < 1e-4 and [x[2] for x in r] == [1, 0, 1, 0], str(r))
r = holds("boot\nset 160 3\nset 163 4\nset 165 0\nset 168 127\nhold 0 60\nrelease 0 60\nhold 4 60\nrelease 4 60\nhold 2 60\n")
check("multi: channel 5 plays B, the others (omni) A",
      r[0][0] > 0.01 and r[0][1] < 1e-4 and r[2][1] > 0.01 and r[2][0] < 1e-4 and r[4][0] > 0.01 and r[4][1] < 1e-4,
      str(r))
out = run("boot\nset 160 3\nvoice 3\nmidi c1 7\ninfo\nset 161 1\ninfo\nset 161 0\ninfo\n")
info = [l for l in out.splitlines() if l.startswith("info")]
check("multi: program change on B's channel changes B only",
      "voice 4/32" in info[0] and "voice 8/32" in info[1] and "voice 4/32" in info[2], out)
# menu (docs/ui.md): Menu1-8 Edit, Source, Controller, Effect, Tune, MIDI, System, Disk; System > Voices, Save cfg
# (ENTER opens the item, asks, saves)
SAVE_CFG = "menu\nturn 6\nenter\nturn 1\nenter\nenter\nenter\n"
run("boot\nset 160 2\nvoice 4\nset 161 1\nvoice 9\nset 167 80\n" + SAVE_CFG)
out = run("boot\ninfo\nset 161 0\ninfo\n")
info = [l for l in out.splitlines() if l.startswith("info")]
check("both parts' voices restored from the settings", "voice 10/32" in info[0] and "voice 5/32" in info[1], out)
# the settings file is the common format (SDK/api/settings.h); one of the old format is not read: defaults
cfg = open(os.path.join(CARD, "MODDX7.cfg"), "rb").read()
check("settings file in the common format", cfg[:4] == b"VSET", cfg[:16])
open(os.path.join(CARD, "MODDX7.cfg"), "wb").write(b"MDLY" + bytes([2, 0, 12, 0, 0]) + bytes(400))
out = run("boot\ninfo\n")
check("settings of the old format: defaults", "info" in out and "voice 10/32" not in out, out)
os.remove(os.path.join(CARD, "MODDX7.cfg"))

# one file with two banks, a single-voice dump, bare packed voices, rubbish
DX7 = os.path.join(CARD, "SYX", "DX7")       # the folder Mod-DX7 opens first
os.makedirs(DX7, exist_ok=True)
two = dump([packed("A%02d" % i, i) for i in range(32)]) + dump([packed("B%02d" % i, i) for i in range(32)])
open(os.path.join(DX7, "two.syx"), "wb").write(two)
single = bytearray(155)
single[105 + 16] = 99
single[134] = 4
single[145:155] = b"SINGLE ONE"
single = b"\xf0\x43\x00\x00\x01\x1b" + bytes(single) + b"\x00\xf7"
open(os.path.join(DX7, "one.syx"), "wb").write(single)
open(os.path.join(DX7, "raw.syx"), "wb").write(b"".join(packed("R%02d" % i, i) for i in range(32)))
open(os.path.join(DX7, "bad.syx"), "wb").write(b"not a dump" * 7)
random.seed(1)
junk = b"".join(dump([bytes(random.randrange(256) for _ in range(128)) for _ in range(32)]) for _ in range(40))
open(os.path.join(DX7, "junk.syx"), "wb").write(junk)
out = run("boot\nload two.syx\nvoice 33\ninfo\nload one.syx\ninfo\nload raw.syx\nvoice 5\ninfo\nload bad.syx\ninfo\n"
          "load junk.syx\ninfo\nsweep\n")
info = [l for l in out.splitlines() if l.startswith("info")]
check("two banks in a file", len(info) > 0 and 'voice 34/64 "B01       " alg 2' in info[0], out)
check("single voice dump", len(info) > 1 and '1/1 "SINGLE ONE" alg 5' in info[1], out)
check("bare packed voices", len(info) > 2 and '6/32 "R05       " alg 6' in info[2], out)
check("not a dump: old bank stays", len(info) > 3 and "state 3" in info[3] and "6/32" in info[3], out)
check("random data: limited to 1024 voices, no faults", len(info) > 4 and "/1024" in info[4], out)

# MIDI SysEx: single voice, bank, parameter change
msg = os.path.join(CARD, "msg.bin")
open(msg, "wb").write(single)
p = os.path.join(CARD, "param.bin")
open(p, "wb").write(bytes([0xf0, 0x43, 0x10, 0x01, 134 - 128, 17, 0xf7]))
out = run("boot\nsysex %s\ninfo\nsysex %s\ninfo\nsysex %s\ninfo\nplay 60 100 200\n" %
          (msg, p, os.path.join(CARD, "SYX", "Dexed_01.syx")))
info = [l for l in out.splitlines() if l.startswith("info")]
check("SysEx: single voice", '"SINGLE ONE" alg 5' in info[0], out)
check("SysEx: parameter change (algorithm 18)", '"SINGLE ONE" alg 18' in info[1], out)
check("SysEx: 32 voices", "file MIDI voice 1/32" in info[2], out)

# store to SYX/DX7/USER.syx and read it back; a foreign USER.syx is left alone
user = os.path.join(CARD, "SYX", "DX7", "USER.syx")
out = run("boot\nload two.syx\nvoice 40\nstore 2\ninfo\n")
data = open(user, "rb").read() if os.path.exists(user) else b""
check("store: a valid 32-voice dump",
      len(data) == 4104 and data[6 + 256:6 + 384] == two[4104 + 6 + 8 * 128:4104 + 6 + 9 * 128] and
      sum(data[6:4103]) & 127 == 0 and data[-1] == 0xf7, out)
open(user, "wb").write(b"mine")
out = run("boot\nstore 2\ninfo\n")
check("store: other USER.syx untouched", open(user, "rb").read() == b"mine" and "store 3" in out, out)
os.remove(user)

# our patches: 16 factory voices (CC 0 = 126), user patches (127) keep both voices and the settings
names = ["Init", "Tine Piano", "Glass Bell", "FM Bass", "Drawbars", "Soft Brass", "Strings", "Warm Pad", "Marimba",
         "Pluck Clav", "Flute", "Reed Lead", "Harpsi", "Tube Chime", "Solid Bass", "Log Drum"]
out = run("boot\n" + "".join(f"midi b0 0 126\nmidi c0 {i}\ninfo\nplay 60 100 300\n" for i in range(16)))
peaks = [float(v) for v in re.findall(r"peak ([\d.]+)", out)]
info = [l for l in out.splitlines() if l.startswith("info")]
check("factory patches load by name", len(info) == 16 and all(f'"{n[:10].ljust(10)}"' in l for n, l in zip(names, info)), out)
check("factory patches all sound and none clips", len(peaks) == 16 and all(0.02 < v < 1.0 for v in peaks), str(peaks))

# a user patch holds the voices: store one, change the voice, come back through MIDI
out = run("boot\nload two.syx\nvoice 33\nmenu\nturn -1\nenter\nturn 2\nenter\nenter\nenter\nwait 1000\nexit\nexit\nvoice 2\ninfo\n"
          "midi b0 0 127\nmidi c0 0\ninfo\n")
info = [l for l in out.splitlines() if l.startswith("info")]
check("user patch: its voice comes back", len(info) == 2 and '"A02' in info[0] and '"B01' in info[1], out)
check("user patch: the bank is written", os.path.exists(os.path.join(CARD, "BNK", "DX7", "User.bnk")), out)

# panel: the voice screen, VALUE, an operator page, the file menu, settings saved and restored
for n in ("two.syx", "one.syx", "raw.syx", "bad.syx", "junk.syx"):
    os.remove(os.path.join(DX7, n))
# Home: VALUE browses, ENTER loads (aaa:bbb as CC32 and Program Change pick it); Edit's fifth page is OPERATOR
out = run("boot\nturn 2\nenter\nmenu\nenter\nturn 4\nexit\nexit\n" + SAVE_CFG + "exit\n")
check("panel: VALUE picks voices", "|000:002" in out, out)
check("panel: operator page", "|Menu1-5         |OPERATOR" in out, out)
check("settings saved", os.path.exists(os.path.join(CARD, "MODDX7.cfg")), out)
out = run("boot\ninfo\n")
check("settings restored (same voice)", "voice 3/" in out, out)

# naming the voice: CURSOR moves, VALUE picks the character, ENTER accepts (EXIT cancels)
out = run("boot\nmenu\nturn -1\nenter\nturn 3\nenter\nenter\nturn -1\nright\nright\nright\nturn 1\nexit\ninfo\n"
          "enter\nenter\nturn -1\nright\nright\nright\nturn 1\nenter\nexit\ninfo\nexit\n")
info = [l for l in out.splitlines() if l.startswith("info")]
names = [re.search(r'"(.*)"', l).group(1) for l in info]
want = chr(ord(names[0][0]) - 1) + names[0][1:3] + chr(ord(names[0][3]) + 1) + names[0][4:]     # EXIT kept the name
check("voice named on the panel", len(names) == 2 and names[1] == want and "|000:002*" in out, out)
if "-v" in sys.argv:
    print(out)
sys.exit(1 if failed else 0)
