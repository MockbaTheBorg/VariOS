#!/usr/bin/env python3
"""The emulated SH-4 build of a synth against the same sources compiled for the PC (SDK/api/host/render.c), dry.
The two builds round differently here and there, so a few last bits may differ. Synths whose native renderer is
silent (they wait for files only the service task loads) cannot be compared this way and are listed as skipped."""
import math, os, shlex, shutil, subprocess, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import wavdiff  # noqa: E402

VEMU = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SDK = os.path.join(os.path.dirname(VEMU), "SDK")
SYNTHS = ["modcz", "modmoog", "modwave", "modarp", "moddx7", "modphys", "modjv80", "modxv3080", "modsf2"]


def sdk_var(name):
    return shlex.split(subprocess.run(["make", "-s", "--no-print-directory", "-C", SDK, "print-" + name], check=True,
                                      capture_output=True, text=True).stdout)


def native_build(synth, exe):
    """the synth's sources with SDK/api/host in place of the runtime"""
    api = lambda *names: [os.path.join(SDK, "api", n) for n in names]
    runtime = set(sdk_var("RT"))
    sources = [os.path.join(SDK, f) for f in sdk_var("SRC_" + synth) if f not in runtime and f.endswith(".c")]
    flags = [f for f in sdk_var("CFLAGS_" + synth) if f.startswith(("-D", "-I")) and f not in ("-DVA_BARE", "-DVA_HOST")]
    shim = os.path.join(os.path.dirname(exe), "shim.c")
    with open(shim, "w") as f:
        f.write("#include <stdint.h>\n__attribute__((weak)) volatile uint32_t va_service_wake;\n")
    return subprocess.run(["cc", "-std=gnu11", "-O2", "-fwrapv", "-fsingle-precision-constant", "-DVA_HOST",
                           "-I" + os.path.join(SDK, "api", "host"),
                           "-I" + os.path.join(os.path.dirname(VEMU), "Synths", synth), *flags,
                           "-idirafter", os.path.join(SDK, "api"), "-o", exe, shim,
                           *api("host/render.c", "host/hostfw.c", "host/hostfs.c"), *sources, "-lm"],
                          cwd=SDK, capture_output=True, text=True)


# the notes start after the emulated unit has booted (a synth reads its card then, and silences what plays)
START = 3000
BLOCKS = START + 2756
EVENTS = "".join(f"{START + at} {m}\n" for at, m in ((10, "90 48 100"), (300, "90 60 80"), (600, "90 64 127"), (900, "b0 74 40"),
         (1378, "80 48 0"), (1378, "80 60 0"), (1500, "80 64 0")))
# the difference must stay this far below the signal
LIMIT_DB = -60


def main(synths):
    out = os.path.join(VEMU, "build", "ref")
    failed = 0
    for synth in synths:
        folder = os.path.join(out, synth + ".d")
        os.makedirs(folder, exist_ok=True)
        exe = os.path.join(out, synth)
        made = native_build(synth, exe)
        if made.returncode:
            print(f"skip {synth}: no native render build")
            continue
        native, emulated = os.path.join(folder, "native.wav"), os.path.join(folder, "emulated.wav")
        r = subprocess.run([exe, native, str(BLOCKS)], input=EVENTS, cwd=folder, capture_output=True, text=True)
        if r.returncode or max(map(abs, wavdiff.load(native))) == 0:
            print(f"skip {synth}: the native renderer makes no sound")
            continue
        card = os.path.join(folder, "card")             # empty, as the native renderer's: factory settings
        shutil.rmtree(card, ignore_errors=True)
        os.makedirs(card)
        subprocess.run([os.path.join(VEMU, "build", "vemu"), "render", synth, emulated, "--blocks", str(BLOCKS),
                        "--ram", "none", "--card", card, "--state", os.path.join(folder, "state")],
                       input=EVENTS, capture_output=True, text=True, check=True)
        d = wavdiff.compare(wavdiff.load(native), wavdiff.load(emulated))
        below = 20 * math.log10((d["diff_rms"] + 1e-9) / d["rms"])
        ok = below <= LIMIT_DB
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {synth}: difference peak {d['diff_peak']} LSB, rms {below:.0f} dB below the signal")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:] or SYNTHS))
