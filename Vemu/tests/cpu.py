#!/usr/bin/env python3
"""The emulated SH-4 against the PC: tests/cpu/cases.c compiled for both, same seeds, same results required.
The SH-4 build uses the synths' compiler flags at several optimisation levels."""
import os, re, subprocess, sys

VEMU = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(VEMU, "build", "cputest")
SRC = os.path.join(VEMU, "tests", "cpu", "cases.c")
LOAD = 0x8CC82680
SEEDS = (1, 0xDEADBEEF, 0x1234567)
NAMES = re.findall(r"^CASE\((\w+)\)", open(SRC).read(), re.M)
# no fused multiply-add unless asked for, so that both sides round the same way
COMMON = ["-fsingle-precision-constant", "-ffp-contract=off", "-fno-math-errno", "-fno-builtin-memcpy",
          "-fno-tree-loop-distribute-patterns"]


def run(*cmd):
    return subprocess.run(cmd, check=True, capture_output=True, text=True).stdout


def native():
    main = os.path.join(OUT, "native.c")
    with open(main, "w") as f:
        f.write('#include <stdint.h>\n#include <stdio.h>\n#include <stdlib.h>\n#include <xmmintrin.h>\n')
        f.write("".join(f"uint32_t {n}(uint32_t);\n" for n in NAMES))
        f.write("int main(int c, char **v) { _mm_setcsr(_mm_getcsr() | 0x8040); uint32_t s = strtoul(v[1], 0, 16);\n")
        f.write("".join(f'printf("%08X\\n", {n}(s));\n' for n in NAMES) + "return 0; }\n")
    exe = os.path.join(OUT, "native")
    run("cc", "-O2", "-march=native", *COMMON, "-o", exe, main, SRC, "-lm")
    return {seed: run(exe, hex(seed)).split() for seed in SEEDS}


def sh4(level):
    elf, flat = os.path.join(OUT, f"cases{level}.elf"), os.path.join(OUT, f"cases{level}.bin")
    run("sh4-linux-gnu-gcc", "-m4", "-ml", level, *COMMON, "-ffreestanding", "-fno-pic", "-fno-pie", "-nostdlib",
        "-no-pie", f"-Wl,-Ttext={LOAD:#x}", "-Wl,-e,int_addsub", "-Wl,--build-id=none", "-o", elf, SRC, "-lgcc")
    run("sh4-linux-gnu-objcopy", "-O", "binary", "-R", ".comment", elf, flat)
    symbols = {p[2]: p[0] for p in (l.split() for l in run("sh4-linux-gnu-nm", elf).splitlines()) if len(p) == 3}
    runner = os.path.join(VEMU, "build", "cputest", "run")
    return {seed: run(runner, flat, hex(LOAD), hex(seed), *[symbols[n] for n in NAMES]).split() for seed in SEEDS}


if __name__ == "__main__":
    want = native()
    failed = 0
    for level in ("-O0", "-O1", "-O2", "-O3", "-Os"):
        got = sh4(level)
        bad = [f"{n} (seed {s:#x}: {a} native, {b} emulated)" for s in SEEDS
               for n, a, b in zip(NAMES, want[s], got[s]) if a != b]
        failed += len(bad)
        print(f"{'ok  ' if not bad else 'FAIL'} {level}: {len(NAMES)} cases x {len(SEEDS)} seeds" +
              "".join(f"\n     {b}" for b in bad))
    sys.exit(1 if failed else 0)
