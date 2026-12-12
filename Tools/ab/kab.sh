#!/bin/sh
# kab.sh PLUGIN SYNTH BANK SOUND PROGRAM TAG [plugin options]: one plugin program against our PC renderer, same events.
# EV: events file (default $AB_WORK/ev1.txt), DUR: seconds (3), ROOT: VA_ROOT of our renderer (build).
V=$(cd "$(dirname "$0")/../.." && pwd); T=$V/Tools/ab; R=${AB_WORK:-$V/.tmp/ab}
mkdir -p "$R/out"
ev=${EV:-$R/ev1.txt}
plug=$1; syn=$2; bank=$3; snd=$4; prog=$5; tag=$6; shift 6
D=${DUR:-3}
timeout 300 "$HOME/Coding/Music/VSTHost/vst3winhost" "$plug" --render "$R/out/p_$tag.wav" --events-blocks "$ev" --dur $D \
  --program $prog --rate 44100 -q "$@" >/dev/null 2>&1
(cd "$V/Synths/$syn" && VA_ROOT=${ROOT:-build} build/render $bank $snd "$R/out/o_$tag.wav" $(( D * 44100 / 32 )) < "$ev" | grep -E '^load|error')
python3 -I "$T/abcmp.py" "$R/out/p_$tag.wav" "$R/out/o_$tag.wav"
