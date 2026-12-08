#!/usr/bin/env python3
"""Build OS 1.07 with the remote front panel (remote.c): compile, patch the OS 1.07 image, pack.

usage: build.py OUT.APP
Base image: the OS inside build/original.rom (Roland's VARIOS_UPDATE.rom, copied there by ../original.py), a zlib stream of
1,055,489 bytes unpacked. The code lives at 0x8CFB1000, above the RAM the OS clears at boot,
but is carried right after the image with a copier (copier.S) that the boot jump runs first: the image stays 1 MB (padded up
to the code it would be 16 MB, which the card loader takes 14 s more to inflate). The heap starts above the code (0x8CFB9000
instead of 0x8CFA5E2C): 0x13000 bytes less heap, the 44 MB wave memory stays.
"""
import os, struct, subprocess, sys, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "SDK", "tools"))
import vbin  # noqa: E402

BASE, CODE, CODE_END, HEAP = 0x8C000000, 0x8CFB1000, 0x8CFB9000, 0x8CFB9000
CROSS = os.environ.get("CROSS", "sh4-linux-gnu-")
CFLAGS = ["-m4-nofpu", "-ml", "-Os", "-ffreestanding", "-fno-pic", "-fno-pie", "-fno-builtin", "-fno-asynchronous-unwind-tables",
          "-Wall", "-Wextra", "-nostdlib", "-no-pie", "-Wl,--build-id=none", "-Wl,--no-warn-rwx-segments"]
POOL = [                                            # (literal, the OS's value, ours)
    (0x8C0311CC, 0x8C098700, "remote_usb0"),        # USB driver task: handler of cable 0 packets
    (0x8C0C49FC, 0x8C0406E6, "remote_wait"),        # panel task: wait for events
    (0x8C030420, 0x8C02FE80, "remote_h8tx"),        # H8 packet senders (LEDs and the others)
    (0x8C030530, 0x8C02FE80, "remote_h8tx"),
    (0x8C030618, 0x8C02FE80, "remote_h8tx"),
    (0x8C03075C, 0x8C02FE80, "remote_h8tx"),
    (0x8C030810, 0x8C02FE80, "remote_h8tx"),
    (0x8C0F7BFC, 0x8CFA5E2C, "=%X" % HEAP),          # heap start (initial data)
]
BOOT_JUMP, BOOT_TARGET = 0x8C00102C, 0x8C001050                 # literal of the jump at the end of the reset code
ROM_OS = 0x2449C                                                # the OS in VARIOS_UPDATE.rom, zlib
LCD_ENTRY, LCD_HEAD = 0x8C0281D0, bytes.fromhex("e62fd62f536dc62f224fd184")   # replayed by entry.S

def main():
    out = sys.argv[1]
    build = os.path.join(HERE, "build", "obj")
    os.makedirs(build, exist_ok=True)
    elf = os.path.join(build, "remote.elf")
    subprocess.run([CROSS + "gcc", *CFLAGS, "-T", os.path.join(HERE, "link.ld"), "-Wl,-Map," + elf + ".map", "-o", elf,
                    os.path.join(HERE, "remote.c"), os.path.join(HERE, "entry.S"), "-lgcc"], check=True)
    raw = elf + ".blob"
    subprocess.run([CROSS + "objcopy", "-O", "binary", "-j", ".blob", elf, raw], check=True)
    blob = open(raw, "rb").read()
    if CODE + len(blob) > CODE_END:
        sys.exit(f"code is {len(blob)} bytes, only {CODE_END - CODE} reserved")
    nm = subprocess.run([CROSS + "nm", elf], check=True, capture_output=True, text=True).stdout
    sym = {p[2]: int(p[0], 16) for p in (l.split() for l in nm.splitlines()) if len(p) == 3}
    rom = open(os.path.join(HERE, "build", "original.rom"), "rb").read()
    img = bytearray(zlib.decompressobj().decompress(rom[ROM_OS:]))
    assert len(img) == 0x101B01, "unexpected OS 1.07 image size"
    for slot, orig, name in POOL:
        cur = struct.unpack_from("<I", img, slot - BASE)[0]
        assert cur == orig, f"{slot:#x}: expected {orig:#x}, found {cur:#x}"
        struct.pack_into("<I", img, slot - BASE, int(name[1:], 16) if name.startswith("=") else sym[name])
    assert bytes(img[LCD_ENTRY - BASE:LCD_ENTRY - BASE + 12]) == LCD_HEAD, "LCD packet sender: unexpected code"
    img[LCD_ENTRY - BASE:LCD_ENTRY - BASE + 12] = bytes.fromhex("01d02b4009000900") + struct.pack("<I", sym["remote_lcd"])
    obj = os.path.join(build, "copier.o")
    subprocess.run([CROSS + "gcc", "-m4-nofpu", "-ml", "-c", "-o", obj, os.path.join(HERE, "copier.S")], check=True)
    subprocess.run([CROSS + "objcopy", "-O", "binary", "-j", ".text", obj, obj + ".bin"], check=True)
    copier = bytearray(open(obj + ".bin", "rb").read())
    blob += bytes(-len(blob) % 4)
    img += bytes(-len(img) % 4)
    at = BASE + len(img)                                # the copier, then the code it copies
    struct.pack_into("<III", copier, len(copier) - 16, at + len(copier), CODE | 0x20000000, len(blob) // 4)
    assert struct.unpack_from("<I", img, BOOT_JUMP - BASE)[0] == BOOT_TARGET, "boot jump: unexpected literal"
    struct.pack_into("<I", img, BOOT_JUMP - BASE, at)
    img += copier + blob
    open(out, "wb").write(vbin.build(bytes(img), name=b"VPD-01 f", version=b"1.07"))
    print(f"{out}: code {len(blob)} bytes at {CODE:#x}, image {len(img)} bytes")

if __name__ == "__main__":
    main()
