#!/usr/bin/env python3
"""Write MOD-WAVE's wave set to RomCard/WAV/{waveforms,loops,oneshots} from the Vostok3 factory files (default ~/.vostok3/factory).
Single cycles are copied as they are. The multi-cycle loops and the one-shots carry no root note, so a "smpl"
chunk with it (measured by autocorrelation) is added. usage: card.py [factory folder] [output folder]"""
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
C, L, S = "waveforms", "loops", "oneshots"     # the folders of WAV
# list order = wave number: factory.h has the same list
SET = [
    ("Saw", "waveforms/akwf_saw", C), ("Squar", "waveforms/akwf_square", C), ("Tri", "waveforms/akwf_triangle", C),
    ("SawBr", "waveforms/saw_bright", C), ("Drawb", "waveforms/organ_drawbar", C), ("Voice", "waveforms/voice_ah", C),
    ("Bell", "waveforms/fm_bell", C), ("Tine", "waveforms/epiano_tine", C), ("Clav", "waveforms/clavinet", C),
    ("Chip", "waveforms/chip_pulse", C), ("Cello", "waveforms/cello", C), ("Flute", "waveforms/flute", C),
    ("SineH", "waveforms/sine_harm", C),
    ("OrgLp", "loops/LA047L_Drawbr_lp", L, 35.94), ("EPLp", "loops/LA050L_EP_lp1", L, 59.94),
    ("GtrLp", "loops/LA058L_EG_lp", L, 47.94), ("VioLp", "loops/LA060L_VIOL_lp", L, 59.94),
    ("SaxLp", "loops/LA062L_SAX_lp1", L, 47.94), ("AahLp", "loops/LA064L_Aah_lp", L, 59.94),
    ("Spect", "loops/LA068L_Spect2_lp", L, 59.94), ("NoiLp", "loops/LA075L_Noise_lp", L, 60.0),
    ("Marim", "oneshots/LA000S_Marmba", S, 48.87), ("Vibes", "oneshots/LA001S_Vibes", S, 72.43),
    ("LPno", "oneshots/LA015S_Lpiano", S, 35.83), ("MPno", "oneshots/LA016S_Mpiano", S, 60.10),
    ("Nylon", "oneshots/LA022S_Nylon", S, 59.95), ("PBass", "oneshots/LA026S_P_Bass", S, 36.02),
    ("Clrnt", "oneshots/LA030S_Clarnt", S, 71.98), ("Pizz", "oneshots/LA046S_Pizz", S, 72.0),
    ("Mallt", "oneshots/VK1_Mallet", S, 72.0), ("VTine", "oneshots/VK3_Tine", S, 60.0),
    ("Thump", "oneshots/VK5_Thump", S, 35.02),
]


def chunk(tag, body):
    return tag + struct.pack("<I", len(body)) + body + b"\0" * (len(body) & 1)


def with_root(data, note, loop):
    chunks, at = {}, 12
    while at + 8 <= len(data):
        tag, n = data[at:at + 4], struct.unpack("<I", data[at + 4:at + 8])[0]
        chunks[tag] = data[at + 8:at + 8 + n]
        at += 8 + n + (n & 1)
    fmt, pcm = chunks[b"fmt "], chunks[b"data"]
    frames = len(pcm) // struct.unpack("<H", fmt[12:14])[0]
    rate = struct.unpack("<I", fmt[4:8])[0]
    whole = int(note)
    smpl = struct.pack("<9I", 0, 0, 1000000000 // rate, whole, int((note - whole) * 2**32), 0, 0, int(loop), 0)
    if loop:
        smpl += struct.pack("<6I", 0, 0, 0, frames - 1, 0, 0)
    body = b"WAVE" + chunk(b"fmt ", fmt) + chunk(b"data", pcm) + chunk(b"smpl", smpl)
    return chunk(b"RIFF", body)


def main():
    src = sys.argv[1] if len(sys.argv) > 1 else os.path.expanduser("~/.vostok3/factory")
    out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(HERE, "../../../RomCard/WAV")
    total, count = 0, {C: 0, L: 0, S: 0}
    for name, path, kind, *note in SET:
        with open(os.path.join(src, path + ".wav"), "rb") as f:
            data = f.read()
        if kind != C:
            data = with_root(data, note[0], kind == L)
        os.makedirs(os.path.join(out, kind), exist_ok=True)
        with open(os.path.join(out, kind, f"{count[kind]:02d}_{name}.wav"), "wb") as f:
            f.write(data)
        total += len(data)
        count[kind] += 1
    print(f"{len(SET)} waves, {total // 1024} KB in {os.path.normpath(out)}    (update the card: Tools/mycard sync)")


if __name__ == "__main__":
    main()
