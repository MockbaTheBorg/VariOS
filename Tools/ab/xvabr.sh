#!/bin/sh
# xvabr.sh "CARD FILE" KOABANK SLOT OURPATCH TAG: a rhythm set, the XV-5080 plugin (dry) against Mod-XV3080 (as xvab.sh;
# EV default $AB_WORK/xv/evd.txt, DUR 8, BANK: our bank index, 0).
V=$(cd "$(dirname "$0")/../.." && pwd); T=$V/Tools/ab; X=${AB_WORK:-$V/.tmp/ab}/xv
mkdir -p "$X"
ev=${EV:-$X/evd.txt}
c=$1; kb=$2; slot=$3; p=$4; tag=$5
python3 -I "$T/koastate.py" "$X/def.state" "$kb" $slot "$X/s_$tag.state" --dry
timeout 300 "$HOME/Coding/Music/VSTHost/vst3winhost" XV-5080 --render "$X/p_$tag.wav" --events-blocks "$ev" --dur ${DUR:-8} \
  --state "$X/s_$tag.state" --rate 44100 -q
cd "$X/rootab" && VA_ROOT=. "$V/Synths/modxv3080/build/render" ${BANK:-0} $p "$X/o_$tag.wav" $(( ${DUR:-8} * 44100 / 32 )) < "$ev" | grep -i error
python3 -I "$T/abcmp.py" "$X/p_$tag.wav" "$X/o_$tag.wav" 2>/dev/null
