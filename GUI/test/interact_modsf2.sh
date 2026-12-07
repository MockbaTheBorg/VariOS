#!/bin/sh
# Mod-SF2 with real input events: a simulated unit, the app in a virtual X server, mouse and keys by xdotool.
# What arrived is read from the settings file the unit writes on "Save on unit".
# usage: interact_modsf2.sh app simulator folder-the-unit-sees   (the folder: 00-TimGM6mb.sf2 and SFZ/)
set -eu
APP=$(realpath "$1"); SIM=$(realpath "$2"); FILES=$(realpath "$3")
DIR=$(mktemp -d)
cp -r "$FILES"/00-TimGM6mb.sf2 "$FILES"/SFZ "$DIR/"
( cd "$DIR" && SIM_LOG=1 exec "$SIM" > sim.log 2>&1 ) &
SIMPID=$!
trap 'kill $SIMPID 2>/dev/null || true; rm -rf "$DIR"' EXIT
cat > "$DIR/show.py" <<'PY'
import sys
d = open(sys.argv[1], "rb").read()
n = len(d) - 10 - 400
values, preset = d[8:8 + n], d[8 + n] | d[9 + n] << 8
cstr = lambda b: b.split(b"\0")[0].decode()
print("file", cstr(d[-200:]), "preset", preset, "cutoff", values[0], "reverb send", values[13])
PY
cat > "$DIR/steps.sh" <<'STEPS'
APP=$1; DIR=$2
sleep 6
"$APP" --port "VariOS MIDI (sim)" 2> "$DIR/app.log" &
PID=$!
sleep 5
WIN=$(xdotool search --onlyvisible --pid $PID | head -1)
xdotool windowmove --sync "$WIN" 0 0 windowfocus --sync "$WIN"
sleep 0.5
at() { xdotool mousemove --window "$WIN" "$1" "$2"; sleep 0.2; }
double() { at "$1" "$2"; xdotool click --repeat 2 --delay 80 1; sleep 2; }
save() { at 117 837; xdotool click 1; sleep 2; python3 -I "$DIR/show.py" "$DIR/MODSF2.cfg"; }
drag_up() { at "$1" "$2"; xdotool mousedown 1; for i in 1 2 3 4; do xdotool mousemove_relative -- 0 -10; sleep 0.05; done; xdotool mouseup 1; sleep 0.8; }
echo "== preset: sixth row"; double 70 566; save
echo "== drag cutoff"; drag_up 286 282; save
echo "== folder SFZ, then Soft Saw"; double 40 303; double 70 351; save
echo "== effects tab, reverb send"; at 675 26; xdotool click 1; sleep 0.5; drag_up 362 282; save
echo "== mouse on a white key: near the back, the middle, the front edge"
for y in 900 926 958; do at 665 $y; xdotool mousedown 1; sleep 0.2; xdotool mouseup 1; sleep 0.3; done
echo "== a note"; at 600 751; xdotool click 1; xdotool keydown z; sleep 0.3; xdotool keyup z; sleep 0.5
grep "^midi" "$DIR/sim.log" || echo "(none)"
kill $PID
echo "== app messages"; grep -vE "DRI3" "$DIR/app.log" || echo "(none)"
STEPS
GDK_BACKEND=x11 GSK_RENDERER=cairo WAYLAND_DISPLAY= timeout 90 \
    xvfb-run -a -s "-screen 0 1600x1000x24" sh "$DIR/steps.sh" "$APP" "$DIR"
