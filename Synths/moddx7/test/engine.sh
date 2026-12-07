#!/bin/sh
# usage: engine.sh DEXED     DEXED: a folder with Dexed's engine sources, msfa/ and engine/
# builds Dexed's engine and our port, and compares them
set -e
D=$(cd "$1" && pwd)
shift
cd "$(dirname "$0")/.."
B=build/ref
mkdir -p $B
for f in $D/msfa/dx7note.cc $D/msfa/env.cc $D/msfa/exp2.cc $D/msfa/fm_core.cc $D/msfa/fm_op_kernel.cc \
         $D/msfa/freqlut.cc $D/msfa/lfo.cc $D/msfa/pitchenv.cc $D/msfa/sin.cc $D/msfa/porta.cpp \
         $D/engine/EngineMkI.cpp test/ref.cpp; do
    o=$B/$(basename "${f%.*}").o
    [ "$o" -nt "$f" ] || g++ -std=c++17 -O2 -w -include cstdint -I"$D" -I"$D/msfa" -Itest/stub -Itest -c "$f" -o "$o"
done
cc -O2 -fwrapv -g -Wall -Wextra -fsingle-precision-constant -I. -Itest -c dx_core.c -o $B/dx_core.o
cc -O2 -Wall -I. -Itest -c dx_tables.c -o $B/dx_tables.o
cc -O2 -Wall -Wextra -I. -Itest -c test/engine_test.c -o $B/engine_test.o
g++ $B/*.o -o build/engine_test -lm
build/engine_test "$@"
# again with Dexed's own exp() for amplitude modulation: then every voice must be exact
cc -O2 -fwrapv -fsingle-precision-constant -DDX_LIBM_EXP -I. -Itest -c dx_core.c -o $B/dx_core.o
cc -O2 -DDX_LIBM_EXP -I. -Itest -c test/engine_test.c -o $B/engine_test.o
g++ $B/*.o -o build/engine_test_exact -lm
build/engine_test_exact "$@"
