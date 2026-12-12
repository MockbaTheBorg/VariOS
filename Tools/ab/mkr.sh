#!/bin/sh
# mkr.sh SYNTH: rebuild Synths/SYNTH/build/render, the PC renderer of a sample player (Mod-M1, Mod-WS, Mod-TRex,
# Mod-XV3080, Mod-JV80) without running its tests. Prints only errors and warnings.
cd "$(dirname "$0")/../../Synths/$1" || exit 1
A=../../SDK/api
mkdir -p build
cc -O2 -g -Wall -fsingle-precision-constant -DVA_HOST "-DINSTRUMENT_VERSION=\"$(cat VERSION)\"" -Itest -I$A/host -I. -idirafter $A \
  -o build/render test/render.c engine.c store.c $( [ -f params.c ] && echo params.c ) menu.c $A/panel.c $A/ui.c $A/bank.c \
  $A/patch.c $A/remote.c $A/fx.c $A/fx_data.c $A/fxstd.c $A/settings.c $A/tempo.c $A/host/hostfw.c $A/host/hostfs.c -lm \
  2>&1 | grep -E "error|warning"
exit 0
