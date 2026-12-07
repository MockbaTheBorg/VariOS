#!/usr/bin/env python3
"""Copy Model V's naive wave functions (read only) into a header, float_4 as float, for test/osctest.cpp.
usage: extract.py MM_ModelV/src/MockbaModular.hpp out.h"""
import sys

src = open(sys.argv[1]).read()


def function(start, frm=0):
    a = src.index(start, frm)
    i = src.index("{", a)
    depth = 0
    while True:
        depth += {"{": 1, "}": -1}.get(src[i], 0)
        if depth == 0:
            return src[a:i + 1] + "\n"
        i += 1


osc = src.index("struct _MaugOsc")
out = ["template <typename T>\n", function("T expCurve(T x, float f)"), "#define EXP_FACTOR -4.f\n"]
out += [function(f"float_4 {name}(float_4 phase)", osc) for name in ("tri", "shark", "saw")]
open(sys.argv[2], "w").write("".join(out))
