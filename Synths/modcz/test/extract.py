#!/usr/bin/env python3
"""Copy Model X DSP code (read only) into a header for the reference build, adapted from float_4 to float.
usage: extract.py MM_ModelX/src/MockbaModular.hpp out.h"""
import re, sys

src = open(sys.argv[1]).read()


def block(start):
    """the declaration that starts with `start`, up to its matching closing brace"""
    a = src.index(start)
    i = src.index("{", a)
    depth = 0
    while True:
        depth += {"{": 1, "}": -1}.get(src[i], 0)
        if depth == 0:
            return src[a:i + 1] + (";" if start.startswith("struct") else "") + "\n"
        i += 1


def template(name):
    a = src.index(f"inline T {name}(")
    a = src.rindex("template", 0, a)
    return src[a:block_end(a)] + "\n"


def block_end(a):
    i = src.index("{", a)
    depth = 0
    while True:
        depth += {"{": 1, "}": -1}.get(src[i], 0)
        if depth == 0:
            return i + 1
        i += 1


out = [template("mmCos"), template("mmSin"), "#define LOGPOT_PARAM 6.f\n", template("logPot")]
a = src.rindex("template <typename T>", 0, src.index("struct _CZWave"))
out.append(src[a:block_end(src.index("struct _CZWave"))] + ";\n")
out.append(block("struct _LFO"))
out.append(block("struct _ModelVFilter"))
adsr = block("struct _ADSR")
adsr = adsr.replace("[i]", "").replace("i < 4", "i < 1").replace("int32_4", "int")
out.append(adsr)
open(sys.argv[2], "w").write("".join(out))
