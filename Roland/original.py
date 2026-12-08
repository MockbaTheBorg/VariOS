#!/usr/bin/env python3
"""Find one of Roland's unmodified programs by its contents, in Roland/Originals/ (any names, any subfolders) or on the
internal drive Tools/setup-varios extracted from your unit's dump, and copy it to OUT.

usage: original.py vc1|vc2|varios8|varios303|os107 OUT      exit 0 found, 1 not found (nothing written)
"""
import hashlib, os, shutil, sys

HERE = os.path.dirname(os.path.abspath(__file__))
HOME = os.environ.get("VARIOS_HOME") or os.path.expanduser("~/.varios")
# key: (the name it has on Roland's card or drive, md5)
PROGRAMS = {
    "vc1": ("VPI-01 for VariOS.BIN", "531bba3d08bea3f9d4029cf7c8ca4867"),
    "vc2": ("VPI-02 for VariOS.BIN", "36380ce27544cfc520ad0163776aa9e5"),
    "varios8": ("VPD-01 for VariOS.BIN", "15083e94292a5243fe5da0d3ce19a172"),
    "varios303": ("VPD-02 for VariOS.BIN", "84d66d0aafeb4a81a9027c75b654a576"),
    "os107": ("VARIOS_UPDATE.rom", "6121b0bf422c2f80a2de6b13a6e3bc10"),
}


def find(key):
    want = PROGRAMS[key][1]
    for top in (os.path.join(HERE, "Originals"), os.path.join(HOME, "dumps", "flash")):
        for folder, _, files in os.walk(top):
            for name in sorted(files):
                path = os.path.join(folder, name)
                if name.lower().endswith((".bin", ".app", ".rom")) and os.path.getsize(path) < 16 << 20:
                    with open(path, "rb") as f:
                        if hashlib.md5(f.read()).hexdigest() == want:
                            return path
    return None


if __name__ == "__main__":
    if len(sys.argv) != 3 or sys.argv[1] not in PROGRAMS:
        sys.exit(__doc__)
    found = find(sys.argv[1])
    if not found:
        sys.exit(1)
    os.makedirs(os.path.dirname(os.path.abspath(sys.argv[2])), exist_ok=True)
    if not os.path.exists(sys.argv[2]) or os.path.getmtime(sys.argv[2]) < os.path.getmtime(found):
        shutil.copy2(found, sys.argv[2])
