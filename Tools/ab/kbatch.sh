#!/bin/sh
# kbatch.sh PLUGIN SYNTH BANK FIRST LAST PREFIX [OFFSET]: plugin program N against our BANK sound N+OFFSET, one lvl.py
# line each. STATE: a plugin state to start from (copied first: the host writes the state back), EV, DUR, ROOT as kab.sh.
V=$(cd "$(dirname "$0")/../.." && pwd); T=$V/Tools/ab; R=${AB_WORK:-$V/.tmp/ab}
mkdir -p "$R/out"
ev=${EV:-$R/ev1.txt}
plug=$1; syn=$2; bank=$3; a=$4; b=$5; pre=$6; off=${7:-0}
for i in $(seq $a $b); do
  s=$((i + off))
  name=$(cd "$V/Synths/$syn" && VA_ROOT=${ROOT:-build} build/render $bank $s "$R/out/o_$pre$i.wav" $(( ${DUR:-3} * 44100 / 32 )) < "$ev" | sed -n 's/.*sound [0-9]* "\(.*\)".*/\1/p')
  st=""; if [ -n "$STATE" ]; then cp "$STATE" "$R/out/run.state"; st="--state $R/out/run.state"; fi
  [ -f "$R/out/p_$pre$i.wav" ] || timeout 300 "$HOME/Coding/Music/VSTHost/vst3winhost" "$plug" --render "$R/out/p_$pre$i.wav" \
    --events-blocks "$ev" --dur ${DUR:-3} --program $i $st --rate 44100 -q >/dev/null 2>&1
  printf '%3d %-14s %s\n' $i "$name" "$(python3 -I "$T/lvl.py" "$R/out/p_$pre$i.wav" "$R/out/o_$pre$i.wav" 2>&1 | tail -1)"
done
