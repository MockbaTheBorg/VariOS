#!/bin/sh
# usage: screenshot.sh program simulator out.png [extra program options]
# Starts a simulated unit and the program in a virtual X server (nothing appears on the real screen).
# SIMDIR: folder the simulated unit runs in (the files it can see); default: an empty temporary one.
set -eu
PROG=$(realpath "$1"); SIM=$(realpath "$2"); OUT=$(realpath -m "$3"); shift 3
TMP=$(mktemp -d)
( cd "${SIMDIR:-$TMP}" && exec "$SIM" > "$TMP/sim.log" 2>&1 ) &
SIMPID=$!
trap 'kill $SIMPID 2>/dev/null || true; rm -rf "$TMP"' EXIT
sleep "${SIMWAIT:-0}"
GDK_BACKEND=x11 GSK_RENDERER=cairo WAYLAND_DISPLAY= timeout 60 \
    xvfb-run -a -s "-screen 0 1600x1000x24" "$PROG" --port "VariOS MIDI (sim)" --screenshot "$OUT" "$@"
test -s "$OUT"
