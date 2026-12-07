#!/bin/sh
# End to end with real input events: a simulated unit, the app in a virtual X server, mouse and keys by
# xdotool, then the unit is asked what changed. usage: interact.sh app simulator probe   (MOD-CZ layout)
set -eu
APP=$(realpath "$1"); SIM=$(realpath "$2"); PROBE=$(realpath "$3")
DIR=$(mktemp -d)
( cd "$DIR" && SIM_LOG=1 exec "$SIM" > sim.log 2>&1 ) &
SIMPID=$!
trap 'kill $SIMPID 2>/dev/null || true; rm -rf "$DIR"' EXIT
cat > "$DIR/steps.sh" <<'STEPS'
APP=$1; PROBE=$2; DIR=$3
"$APP" --port "VariOS MIDI (sim)" 2> "$DIR/app.log" &
PID=$!
sleep 4
WIN=$(xdotool search --onlyvisible --pid $PID | head -1)
xdotool windowmove --sync "$WIN" 0 0 windowfocus --sync "$WIN"
sleep 0.5
at() { xdotool mousemove --window "$WIN" "$1" "$2"; sleep 0.2; }
check() { echo "== $1"; "$PROBE" "VariOS MIDI (sim)" 74 71 14 102; }
# double click patch F2 in the list
at 80 272; xdotool click --repeat 2 --delay 80 1; sleep 0.8; check "load F2"
# drag the Cutoff knob up
at 787 431; xdotool mousedown 1; for i in 1 2 3 4 5 6; do xdotool mousemove_relative -- 0 -10; sleep 0.05; done; xdotool mouseup 1; sleep 0.8; check "drag cutoff up"
# wheel on the Emphasis knob
at 862 431; xdotool click --repeat 3 --delay 100 4; sleep 0.8; check "wheel emphasis"
# the Split switch
at 787 632; xdotool click 1; sleep 0.8; check "split switch"
# the front panel: CURSOR right, VALUE pushed (ENTER: next control), VALUE scrolled, MENU, EXIT, knob C1
lcd() { echo "== $1"; "$PROBE" "VariOS MIDI (sim)" | grep "^lcd"; }
lcd "front panel at start"
at 973 150; xdotool click 1; sleep 0.5; lcd "CURSOR right: next page"
at 1046 122; xdotool click 1; sleep 0.5; lcd "VALUE pushed: second control"
xdotool click --repeat 2 --delay 100 4; sleep 0.5; lcd "VALUE scrolled up twice"
at 924 99; xdotool click 1; sleep 0.5; lcd "MENU"
at 973 99; xdotool click 1; sleep 0.5; lcd "EXIT"
at 328 122; xdotool mousedown 1; for i in 1 2 3 4 5 6 7 8; do xdotool mousemove_relative -- 0 -10; sleep 0.05; done; xdotool mouseup 1; sleep 0.5; lcd "C1 dragged up"
# computer keyboard: a note on and off
at 600 751; xdotool click 1; xdotool keydown z; sleep 0.3; xdotool keyup z
# on-screen keyboard
at 700 945; xdotool mousedown 1; sleep 0.3; xdotool mouseup 1; sleep 0.5
echo "== notes the unit received"; grep "^midi" "$DIR/sim.log" || echo "(none)"
kill $PID
echo "== app messages"; grep -vE "DRI3" "$DIR/app.log" || echo "(none)"
STEPS
GDK_BACKEND=x11 GSK_RENDERER=cairo WAYLAND_DISPLAY= timeout 90 \
    xvfb-run -a -s "-screen 0 1600x1000x24" sh "$DIR/steps.sh" "$APP" "$PROBE" "$DIR"
