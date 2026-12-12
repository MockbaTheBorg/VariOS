#!/bin/sh
# tbatch.sh FIRST LAST PREFIX: TRITON Extreme plugin (dry state $AB_WORK/tx/dry.state, program change N) against
# Mod-TRex entry 0 sound N. The plugin ignores program changes in an offline render (2026-12): only the program its
# state holds plays, so this is kept for a host that passes them.
V=$(cd "$(dirname "$0")/../.." && pwd); T=$V/Tools/ab; R=${AB_WORK:-$V/.tmp/ab}
mkdir -p "$R/out" "$R/tx"
for i in $(seq $1 $2); do
  printf '0 C0 %d 0\n60 90 60 100\n1440 80 60 0\n' $i > "$R/tx/ev$i.txt"
  printf '60 90 60 100\n1440 80 60 0\n' > "$R/tx/evo.txt"
  name=$(cd "$V/Synths/modtrex" && VA_ROOT=../../RomCard build/render ${BANK:-0} $i "$R/out/o_$3$i.wav" $((4 * 44100 / 32)) < "$R/tx/evo.txt" | sed -n 's/.*sound [0-9]* "\([^"]*\)".*/\1/p')
  if [ ! -f "$R/out/p_$3$i.wav" ]; then cp "$R/tx/dry.state" "$R/tx/run.state"
    timeout 300 "$HOME/Coding/Music/VSTHost/vst3winhost" TRITON_Extreme --render "$R/out/p_$3$i.wav" --events-blocks "$R/tx/ev$i.txt" \
      --dur 4 --state "$R/tx/run.state" --rate 44100 -q >/dev/null 2>&1; fi
  printf '%3d %-18s %s\n' $i "$name" "$(python3 -I "$T/lvl.py" "$R/out/p_$3$i.wav" "$R/out/o_$3$i.wav" 2>&1 | tail -1)"
done
