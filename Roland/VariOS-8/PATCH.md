# VariOS-8 and VariOS-303 from the PC card, patches on the card

`VPI-03 for VariOS.BIN` (VariOS-8 1.20) and `VPI-04 for VariOS.BIN` (VariOS-303 1.20) keep their patch project on
the PC card (`B:\VA.prj\`, `B:\VB.prj\`) instead of the internal flash.

**Status (2026-11-29): `VPI-03` works on hardware** (user test: with `011 JUNO PWM.p00` removed from the card, slot 11
showed empty, so patches load from the card). Later the same day `VPI-04` also started (as `VariOS-303.APP` from the card launcher). Writing a patch, and that
VariOS-303 reads its patches from the card, are not yet reported. The explanation below
comes from static analysis.

## Files

| File | md5 | Built from (md5) |
|---|---|---|
| `mods/VPI-03 for VariOS.BIN` | `d490d856063239ed2b10357f7cb4625a` | `VPD-01 for VariOS.BIN` (`15083e94292a5243fe5da0d3ce19a172`) |
| `mods/VPI-04 for VariOS.BIN` | `ad35ecb5953a7e6a6be60b4a5960e32d` | `VPD-02 for VariOS.BIN` (`84d66d0aafeb4a81a9027c75b654a576`) |

## Why the project had to be on the internal flash

The project path is a hard-coded default, not a hardware limit.

- The project object constructor (`0x8C0502F0` in VariOS-8) fills both path buffers from `0x8C1EA560`, which
  returns the string `A:\VA.prj\`. `A:` is the internal flash, `B:` is the PC card.
- At boot (`0x8C1E8560`), `0x8C050340` reads `B:\V-Synth Project.ini`. Then `0x8C04F890` loads every patch from
  `<current project>Patch\`. Save and write functions use the same current path (`0x8C0508F0`).
- The ini file is inherited from the V-Synth code base. It can point the project at the card:

      [current project]
      drive="PC Card"
      path="VA.prj\"

  (CRLF line ends.) `drive="Internal"`, or no file, selects the `A:` default. VC-2 ships the same format as
  `VC-2 Project.ini`.

So an ini file alone might work with the unpatched program. This is not tested. It is not enough for this setup,
because VariOS-8 and VariOS-303 read the **same** ini file name and would share one project path.

## The patch

Offsets are in the decompressed payload (= VA - `0x8C000000`).

| VariOS-8 | VariOS-303 | Original | Patched | Purpose |
|---|---|---|---|---|
| `0x2CE7AC` | `0x2CCE24` | `A:\VA.prj\` / `A:\VB.prj\` | `B:\...` | Default project path |
| `0x2CE7B8` | `0x2CCE30` | same | `B:\...` | Path set by `CDiskProc` (`0x8C1EA580`) |
| `0x20CAE8` | `0x20ADF8` | `B:\V-Synth Project.ini` | `B:\VA Project.ini` / `B:\VB Project.ini` | Each program has its own ini file |
| `0x0011D8` | `0x0011D8` | `0C 0C` | `4C 0C` | Boot PDTRA: PB6 = 1 |
| `0x0011F4` | `0x0011F4` | `55 41` | `55 51` | Boot PCTRA: PB6 = output |

The last two are the SD-to-PC-card adapter fix from `sdk/build.py` (`FIXES`, see `docs/hardware.md`). It was
confirmed on unit 2 with a VariOS-8 based program, and has not been run on unit 1.

No ini file is needed. With none on the card, the patched default applies.

## Card contents

| On the card | Source |
|---|---|
| `VPI-03 for VariOS.BIN` | `mods/` |
| `VPI-04 for VariOS.BIN` | `mods/` |
| `VA.prj/Patch/*.p00` | `dumps/varioflash/files/VA.prj` (unit 1) or `dumps/varioflash-unit2/files/VA.prj` (unit 2) |
| `VB.prj/Patch/*.p00` | the matching `VB.prj` |

Pick the folder of the unit whose patches you want. The internal flash is not read or written for patches by
these two programs, so the originals there stay as they are.

With `VPI-01` (VC-1) and `VPI-02` (VC-2) on the same card, the loader shows all of them in "Select Program".
Two things to check on a combined card:

- No `NPIT1.BIN` in the card root. The loader would start it instead of showing the menu.
- VC-1 and VC-2 each come with a file named `SYRB1.BIN`, and the two differ in size. Only one can be in the
  root. Whether either program needs it for card boot is not verified.

## Merged VariOS-8 patches on the card

The card's `VA.prj` is the unit 1 set plus the unit 2 patches that differ. Only blank slots of unit 1 were replaced.
`VB.prj` is identical on both units, so nothing was merged.

| Slot | Patch from unit 2 | Unit 2 slot |
|---|---|---|
| 034 | MovieStrings | 034 |
| 035 | PowerStrings | 035 |
| 036 | INIT PATCH (edited, not renamed) | 036 |
| 037 | JP-8 Str 1 (variant, one parameter byte differs) | 001 |
| 128 | FirmBeliever | 128 |

Unit 1 has two files for slot 001 (`JP-8 Str 1` and `Patch1`). Both were left as they were.

## Test

1. Copy the files, but leave out one factory patch, for example `VA.prj/Patch/011 JUNO PWM.p00`.
2. Boot and select `VPI-03`. Patch names must appear, and slot 11 must not be `JUNO PWM`. That shows the card is
   the source.
3. Write a patch to a free slot, power off, and check the new file in `VA.prj/Patch/` on a PC.
4. Repeat with `VPI-04` and `VB.prj`.

If the patch names are blank, the card was probably not ready when the program loaded the project. That is the
main open risk.

## Caution

Do not use Format or project initialise functions inside these two programs until they are understood. The code
at `0x8C1E9120` behaves differently when the project is not on `A:`: it appears to delete the contents of the
current project folder, which is now on the card. Keep a PC copy of the card.

## Rebuilding

Run from the project root. The script refuses to overwrite an existing output file.

```python
import struct, zlib
H = struct.Struct('>I8sH4sHII')
def build(src, dst, a1, a2, ini, name):
    s = open(src, 'rb').read()
    tag, n, ck, ver, pad, usize, csize = H.unpack_from(s)
    img = bytearray(zlib.decompress(s[28:28 + csize]))
    def patch(off, old, new):
        assert len(old) == len(new) and img[off:off + len(old)] == old, hex(off)
        img[off:off + len(old)] = new
    for off in (a1, a2):                                   # default project drive
        patch(off, b'A:\\' + name + b'\\\0', b'B:\\' + name + b'\\\0')
    old = b'B:\\V-Synth Project.ini\0'                     # per-program "current project" file
    patch(ini, old, (b'B:\\' + name[:2] + b' Project.ini').ljust(len(old), b'\0'))
    patch(0x11D8, b'\x0c\x0c', b'\x4c\x0c')                # PDTRA: PB6 = 1
    patch(0x11F4, b'\x55\x41', b'\x55\x51')                # PCTRA: PB6 = output
    z = zlib.compress(bytes(img), 9)
    open(dst, 'xb').write(H.pack(tag, n, sum(z) & 0xFFFF, ver, pad, len(img), len(z)) + z)

D = 'dumps/varioflash/files/'
build(D + 'VPD-01 for VariOS.BIN', 'mods/VPI-03 for VariOS.BIN', 0x2CE7AC, 0x2CE7B8, 0x20CAE8, b'VA.prj')
build(D + 'VPD-02 for VariOS.BIN', 'mods/VPI-04 for VariOS.BIN', 0x2CCE24, 0x2CCE30, 0x20ADF8, b'VB.prj')
```
