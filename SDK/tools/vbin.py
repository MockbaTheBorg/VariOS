#!/usr/bin/env python3
"""Unpack / repack Roland VariOS program .BIN files (e.g. "VPD-01 for VariOS.BIN").

Container layout (multi-byte fields big-endian):
  0x00  u32   0x00000010          (constant; header tag/version)
  0x04  char8 name                (e.g. "VPD-01 f")
  0x0C  u16   checksum            (16-bit sum of every byte of the zlib payload)
  0x0E  char4 version             (e.g. "1.20")
  0x12  u16   0
  0x14  u32   uncompressed size
  0x18  u32   compressed size
  0x1C  ...   zlib stream (78 DA)  -> SH-4 little-endian image, load/run address 0x8C000000

Usage:
  vbin.py info   FILE.BIN
  vbin.py unpack FILE.BIN image.raw
  vbin.py pack   image.raw OUT.BIN [--name "VPD-01 f"] [--version 1.20] [--level 9]
"""
import struct, sys, zlib, argparse

HDR = struct.Struct(">I8sH4sHII")

def parse(buf):
    tag, name, ck, ver, pad, usize, csize = HDR.unpack_from(buf, 0)
    payload = buf[HDR.size:HDR.size + csize]
    return dict(tag=tag, name=name, checksum=ck, version=ver, pad=pad,
                usize=usize, csize=csize, payload=payload)

def build(image, name=b"VPD-01 f", version=b"1.20", level=9):
    payload = zlib.compress(image, level)
    ck = sum(payload) & 0xFFFF
    return HDR.pack(0x10, name.ljust(8, b"\0")[:8], ck, version.ljust(4, b"\0")[:4], 0,
                    len(image), len(payload)) + payload

def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("info"); p.add_argument("bin")
    p = sub.add_parser("unpack"); p.add_argument("bin"); p.add_argument("raw")
    p = sub.add_parser("pack"); p.add_argument("raw"); p.add_argument("bin")
    p.add_argument("--name", default="VPD-01 f"); p.add_argument("--version", default="1.20")
    p.add_argument("--level", type=int, default=9, help="zlib level (default 9, matches original)")
    a = ap.parse_args()
    if a.cmd == "pack":
        img = open(a.raw, "rb").read()
        open(a.bin, "wb").write(build(img, a.name.encode(), a.version.encode(), a.level))
        print(f"wrote {a.bin}: image {len(img)} bytes")
        return
    h = parse(open(a.bin, "rb").read())
    ok = (sum(h["payload"]) & 0xFFFF) == h["checksum"]
    print(f"name={h['name']!r} version={h['version']!r} usize={h['usize']:#x} "
          f"csize={h['csize']:#x} checksum={h['checksum']:#06x} ({'OK' if ok else 'BAD'})")
    if a.cmd == "unpack":
        img = zlib.decompress(h["payload"])
        assert len(img) == h["usize"], "size mismatch"
        open(a.raw, "wb").write(img)
        print(f"wrote {a.raw}")

if __name__ == "__main__":
    main()
