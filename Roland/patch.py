#!/usr/bin/env python3
"""Patch a Roland program container so it runs from our PC card next to our synths.

usage: patch.py vc1|vc2|varios8|varios303 ORIGINAL.BIN OUT.APP

A program file is one or more containers back to back (header, zlib stream; format in ../SDK/tools/vbin.py). Every
patch is a byte change in a container's decompressed image (offset = address - 0x8C000000), checked against the
original bytes first. What each patch does: VC-1/PATCH.md,
VC-2/PATCH.md, VariOS-8/PATCH.md (also covers VariOS-303).
"""
import struct, sys, zlib

HEAD = struct.Struct(">I8sH4sHII")          # tag, name, checksum, version, pad, size, compressed size


def read(path):
    data = open(path, "rb").read()
    out, off = [], 0
    while off < len(data):
        tag, name, _, version, pad, size, csize = HEAD.unpack_from(data, off)
        image = bytearray(zlib.decompress(data[off + HEAD.size:off + HEAD.size + csize]))
        assert len(image) == size, "container %d: size mismatch" % len(out)
        out.append([tag, name, version, pad, image])
        off += HEAD.size + csize
    return out


def write(path, containers):
    with open(path, "wb") as f:
        for tag, name, version, pad, image in containers:
            z = zlib.compress(bytes(image), 9)
            f.write(HEAD.pack(tag, name, sum(z) & 0xFFFF, version, pad, len(image), len(z)) + z)


def patch(image, offset, old, new):
    assert len(old) == len(new), hex(offset)
    assert image[offset:offset + len(old)] == old, "offset %#x: not the expected original bytes" % offset
    image[offset:offset + len(new)] = new


def vc1(c):
    # card-serial compare: bf.s (take the mismatch exit) -> nop
    patch(c[0][4], 0x8AA30, bytes.fromhex("168b"), bytes.fromhex("0900"))


def vc2(c):
    # the two card-serial compares: mov #0,r0 -> mov #1,r0 (a mismatch returns "pass")
    patch(c[0][4], 0x21A6, bytes.fromhex("00e0"), bytes.fromhex("01e0"))
    patch(c[1][4], 0x15E03C, bytes.fromhex("00e0"), bytes.fromhex("01e0"))
    # the first stage reloads the second by file name: the launcher's name for this program
    old = b"VPI-02 for VariOS.BIN".ljust(26, b"\0")
    patch(c[0][4], 0x8800, old, b"VC-2.APP".ljust(26, b"\0"))


def varios(c, project, a1, a2, ini):
    img = c[0][4]
    for off in (a1, a2):                                    # default project drive A: (internal flash) -> B: (PC card)
        patch(img, off, b"A:\\" + project + b"\\\0", b"B:\\" + project + b"\\\0")
    old = b"B:\\V-Synth Project.ini\0"                      # each program has its own "current project" file
    patch(img, ini, old, (b"B:\\" + project[:2] + b" Project.ini").ljust(len(old), b"\0"))
    patch(img, 0x11D8, b"\x0c\x0c", b"\x4c\x0c")            # boot PDTRA: PB6 = 1  (SD-to-PC-card adapter)
    patch(img, 0x11F4, b"\x55\x41", b"\x55\x51")            # boot PCTRA: PB6 = output


RECIPES = {
    "vc1": vc1,
    "vc2": vc2,
    "varios8": lambda c: varios(c, b"VA.prj", 0x2CE7AC, 0x2CE7B8, 0x20CAE8),
    "varios303": lambda c: varios(c, b"VB.prj", 0x2CCE24, 0x2CCE30, 0x20ADF8),
}

if __name__ == "__main__":
    if len(sys.argv) != 4 or sys.argv[1] not in RECIPES:
        sys.exit(__doc__)
    containers = read(sys.argv[2])
    RECIPES[sys.argv[1]](containers)
    write(sys.argv[3], containers)
    print("wrote", sys.argv[3])
