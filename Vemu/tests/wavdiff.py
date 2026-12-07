#!/usr/bin/env python3
"""wavdiff.py a.wav b.wav: peak and RMS of two 16-bit WAVs and of their difference."""
import array, math, sys, wave

def load(path):
    with wave.open(path) as w:
        assert w.getsampwidth() == 2, path
        return array.array("h", w.readframes(w.getnframes()))

def db(x):
    return 20 * math.log10(x / 32768 + 1e-12)

def compare(a, b):
    assert len(a) == len(b), f"lengths differ: {len(a)} {len(b)}"
    d = [x - y for x, y in zip(a, b)]
    rms = lambda v: math.sqrt(sum(x * x for x in v) / len(v))
    first = next((i for i, x in enumerate(d) if x), None)
    return {"peak": max(map(abs, a)), "rms": rms(a), "diff_peak": max(map(abs, d)), "diff_rms": rms(d),
            "differing": sum(1 for x in d if x), "first": first}

if __name__ == "__main__":
    r = compare(load(sys.argv[1]), load(sys.argv[2]))
    print(f"signal peak {db(r['peak']):.1f} dBFS rms {db(r['rms']):.1f} dBFS; difference peak {r['diff_peak']} LSB, "
          f"rms {db(r['diff_rms']):.1f} dBFS, {r['differing']} samples differ, first {r['first']}")
