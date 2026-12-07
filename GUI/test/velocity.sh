#!/bin/sh
# The "Key velocity" and "Z key" buttons of the Settings tab (and Page Up / Down) change what computer keys send; both are remembered.
# x y of the buttons: Settings tab, window at 0 0.
# usage: velocity.sh app simulator folder-the-unit-sees   (uses its own settings folder)
set -eu
APP=$(realpath "$1"); SIM=$(realpath "$2"); FILES=$(realpath "$3")
DIR=$(mktemp -d)
cp -r "$FILES"/. "$DIR/"
rm -f "$DIR"/*.cfg "$DIR"/sim.log
export XDG_CONFIG_HOME="$DIR/config"
mkdir -p "$XDG_CONFIG_HOME"
( cd "$DIR" && SIM_LOG=1 exec "$SIM" > sim.log 2>&1 ) &
SIMPID=$!
trap 'kill $SIMPID 2>/dev/null || true; rm -rf "$DIR"' EXIT
cat > "$DIR/steps.sh" <<'STEPS'
APP=$1; DIR=$2
sleep 6
start() {
    "$APP" --port "VariOS MIDI (sim)" --tab -1 2>> "$DIR/app.log" & PID=$!
    sleep 6
    WIN=$(xdotool search --onlyvisible --pid $PID | head -1)
    xdotool windowmove --sync "$WIN" 0 0 windowfocus --sync "$WIN"
    sleep 0.5
}
expect() {
    xdotool keydown z; sleep 0.3; xdotool keyup z; sleep 0.5
    got=$(grep '^midi 9' "$DIR/sim.log" | tail -1 | awk '{print $4}')
    if [ "$got" = "$2" ]; then echo "ok   $1: $got"; else echo "FAIL $1: $got, wanted $2"; fi
}
note() {
    xdotool keydown z; sleep 0.3; xdotool keyup z; sleep 0.5
    got=$(grep '^midi 9' "$DIR/sim.log" | tail -1 | awk '{print $3}')
    if [ "$got" = "$2" ]; then echo "ok   $1: note $got"; else echo "FAIL $1: note $got, wanted $2"; fi
}
press() { for i in 1 2 3 4 5; do xdotool mousemove --window "$WIN" "$1" "$2" click 1; sleep 0.15; done; sleep 0.3; }
start; expect default 100; note "Z by default (C3)" 48
press 391 344; note "Z key 5 x minus (C-1)" 0
xdotool key Page_Up; sleep 0.3; note "Page Up (C0)" 12
press 426 344; note "Z key 5 x plus (C5)" 72
press 391 386; expect "5 x minus" 95
press 426 386; press 426 386; expect "10 x plus" 105
kill $PID; sleep 1
start; expect "after restart" 105; note "after restart" 72
kill $PID
STEPS
GDK_BACKEND=x11 GSK_RENDERER=cairo WAYLAND_DISPLAY= timeout 90 \
    xvfb-run -a -s "-screen 0 1600x1000x24" sh "$DIR/steps.sh" "$APP" "$DIR"
