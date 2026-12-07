#!/bin/sh
# Computer keys must play: right after start, and after typing in a text field and clicking elsewhere.
# usage: focus.sh app simulator folder-the-unit-sees x-of-text-field y-of-text-field
set -eu
APP=$(realpath "$1"); SIM=$(realpath "$2"); FILES=$(realpath "$3")
DIR=$(mktemp -d)
cp -r "$FILES"/. "$DIR/"
rm -f "$DIR"/*.cfg "$DIR"/*.bnk "$DIR"/sim.log
( cd "$DIR" && SIM_LOG=1 exec "$SIM" > sim.log 2>&1 ) &
SIMPID=$!
trap 'kill $SIMPID 2>/dev/null || true; rm -rf "$DIR"' EXIT
cat > "$DIR/steps.sh" <<'STEPS'
APP=$1; DIR=$2; FX=$3; FY=$4
sleep ${SIMWAIT:-0}
"$APP" --port "VariOS MIDI (sim)" 2> "$DIR/app.log" &
PID=$!
sleep 6
WIN=$(xdotool search --onlyvisible --pid $PID | head -1)
xdotool windowmove --sync "$WIN" 0 0 windowfocus --sync "$WIN"
sleep 0.5
count() { grep -c "^midi 9" "$DIR/sim.log" || true; }
key() { before=$(count); xdotool keydown z; sleep 0.3; xdotool keyup z; sleep 0.5
        if [ "$(count)" -gt "$before" ]; then echo "ok   $1"; else echo "FAIL $1"; fi; }
at() { xdotool mousemove --window "$WIN" "$1" "$2"; sleep 0.2; xdotool click 1; sleep 0.5; }
key "right after start"
at $FX $FY; key_in_field=$(count); xdotool type a; sleep 0.3
at 1200 751; key "after a text field, click on empty panel"
at $FX $FY; at 665 930; key "after a text field, click on the on-screen keyboard"
at $FX $FY; xdotool key Escape; sleep 0.3; key "after a text field, Escape"
at $FX $FY; xdotool key Return; sleep 0.3; key "after a text field, Enter"
kill $PID
STEPS
GDK_BACKEND=x11 GSK_RENDERER=cairo WAYLAND_DISPLAY= timeout 90 \
    xvfb-run -a -s "-screen 0 1600x1000x24" sh "$DIR/steps.sh" "$APP" "$DIR" "$4" "$5"
