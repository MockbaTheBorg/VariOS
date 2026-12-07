#!/bin/sh
# Mouse input on the emulator's front panel and the PC program side by side, in a virtual X server (nothing
# appears on the real screen). Writes build/shots/panel.png and build/shots/gui.png; both must show the same LCD
# and value (look at them). Needs xvfb-run and xdotool.
set -eu
VEMU=$(cd "$(dirname "$0")/.." && pwd)
GUI="$VEMU/../GUI"
SYNTH=${1:-modcz}
SHOTS="$VEMU/build/shots"
mkdir -p "$SHOTS" "$VEMU/build/gui"

make -s -C "$GUI" build/varios

cat > "$SHOTS/inside.sh" <<'EOF'
set -eu
VEMU=$1 SYNTH=$2 SHOTS=$3
PORT="Vemu window $$"
rm -rf "$VEMU/build/window-state"
(sleep 25) | VEMU_PRINT_LCD=1 "$VEMU/build/vemu" run "$SYNTH" --audio none --port "$PORT" --state "$VEMU/build/window-state" \
    --screenshot "$SHOTS/panel.png" --after 16 > "$SHOTS/vemu.log" 2>&1 &
UNIT=$!
sleep 4
# drag knob C1 (panel units 250,50 in the 1336 x 218 window): up past the value, then down
drag() {
    xdotool mousemove "$1" "$2" mousedown 1
    i=0
    while [ $i -lt 10 ]; do xdotool mousemove_relative -- 0 "$3"; sleep 0.05; i=$((i + 1)); done
    xdotool mouseup 1
    sleep 0.5
}
drag 320 83 -7
drag 320 83 9
# the PC program connects now and has to show what the mouse did
VARIOS_HOME="$VEMU/build/gui-home" timeout 30 "$VEMU/../GUI/build/varios" --port "$PORT" --looks "$VEMU/../GUI/looks" --screenshot "$SHOTS/gui.png" \
    > "$SHOTS/gui.log" 2>&1
wait $UNIT
EOF
GDK_BACKEND=x11 GSK_RENDERER=cairo WAYLAND_DISPLAY= timeout 90 \
    xvfb-run -a -s "-screen 0 1600x1000x24" sh "$SHOTS/inside.sh" "$VEMU" "$SYNTH" "$SHOTS"
grep -A1 '^LCD' "$SHOTS/vemu.log" | tail -2
grep screenshot "$SHOTS/vemu.log" "$SHOTS/gui.log"
# the patch is untouched until the drags change C1: then the unit marks it as edited
if grep -q '^LCD |000:000\*' "$SHOTS/vemu.log"; then
    echo "ok  mouse drag on C1: the patch is marked as edited"
else
    echo "FAIL: the mouse did not move C1"
    exit 1
fi
