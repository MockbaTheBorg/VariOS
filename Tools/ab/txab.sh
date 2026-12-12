#!/bin/sh
# txab.sh TAG VELOCITY [KEY=V ...] [--set BYTE VALUE ...]: C4 at VELOCITY, the TRITON Extreme plugin (its dry state
# $AB_WORK/tx/dry.state with the plugin settings KEY=V, see txedit.py) against Mod-TRex entry 0 sound 0 with the same
# edits of its program record (--set, byte offsets of modtrex.h: PR_OSC1 230 + O_ / F_ offsets).
V=$(cd "$(dirname "$0")/../.." && pwd); T=$V/Tools/ab; R=${AB_WORK:-$V/.tmp/ab}
mkdir -p "$R/out" "$R/tx"
tag=$1; vel=$2; shift 2
ed=""; set=""
for a in "$@"; do case $a in *=*) ed="$ed $a";; *) set="$set $a";; esac; done
printf '60 90 60 %d\n1000 80 60 0\n' $vel > "$R/tx/evv.txt"
python3 -I "$T/txedit.py" "$R/tx/dry.state" "$R/tx/run.state" $ed
timeout 300 "$HOME/Coding/Music/VSTHost/vst3winhost" TRITON_Extreme --render "$R/out/tx_$tag.wav" --events-blocks "$R/tx/evv.txt" \
  --dur 3 --state "$R/tx/run.state" --rate 44100 -q >/dev/null 2>&1
(cd "$V/Synths/modtrex" && VA_ROOT=../../RomCard build/render 0 0 "$R/out/otx_$tag.wav" 4134 $set < "$R/tx/evv.txt" >/dev/null)
echo "$tag vel $vel: $(python3 -I "$T/lvl.py" "$R/out/tx_$tag.wav" "$R/out/otx_$tag.wav" 2>/dev/null)"
