#!/bin/sh
# xvab.sh BANKINDEX "CARD FILE" PATCH TAG [xvstate.py options]: one Mod-XV3080 patch put into the XV-5080 plugin's state
# (dry), the plugin against our PC renderer. Needs $AB_WORK/xv/def.state (a state the plugin saved) and
# $AB_WORK/xv/rootab (a card folder for VA_ROOT). EV: events file (default $AB_WORK/xv/ev.txt), DUR: seconds (3).
V=$(cd "$(dirname "$0")/../.." && pwd); T=$V/Tools/ab; X=${AB_WORK:-$V/.tmp/ab}/xv
mkdir -p "$X"
ev=${EV:-$X/ev.txt}
b=$1; c=$2; p=$3; tag=$4; shift 4
python3 -I "$T/xvstate.py" "$X/def.state" "$V/RomCard/ROM/XV/$c.bin" $p "$X/s_$tag.state" --dry --root "$X/rootab" "$@" >/dev/null
timeout 300 "$HOME/Coding/Music/VSTHost/vst3winhost" XV-5080 --render "$X/p_$tag.wav" --events-blocks "$ev" --dur ${DUR:-3} \
  --state "$X/s_$tag.state" --rate 44100 -q
cd "$X/rootab" && VA_ROOT=. "$V/Synths/modxv3080/build/render" $b $p "$X/o_$tag.wav" $(( ${DUR:-3} * 44100 / 32 )) < "$ev" | grep -i error
python3 -I "$T/abcmp.py" "$X/p_$tag.wav" "$X/o_$tag.wav" 2>/dev/null
