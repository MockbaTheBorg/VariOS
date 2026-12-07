# VC-2 card-serial check removal (working, hardware-verified 2026-11-29)

The VC-2 card program starts loading on a non-Roland card and then drops back to VariOS mode.
It uses the same kind of card-serial compare as VC-1 (`VC1_FIX.md`), but places it in a
separate first stage. The patched file is `mods/VPI-02 for VariOS.BIN`, and it works on hardware. The explanation below comes
from static analysis. Both patches were tested together, so it is not known whether patch 2 is needed.

## Summary of the two patches (offsets in each **decompressed** image)

| Container | Image offset | VA | Original | Patch | Purpose |
|---|---|---|---|---|---|
| 1 (`SYRB1` 0.27) | `0x0021A6` | `0x8DD010A6` | `00 e0` (`mov #0,r0`) | `01 e0` (`mov #1,r0`) | First-stage serial compare: a mismatch returns "pass" |
| 2 (`NPIT1` 1.03) | `0x15E03C` | `0x8C15E03C` | `00 e0` (`mov #0,r0`) | `01 e0` (`mov #1,r0`) | Second copy of the compare in the program |

Both instructions sit in the delay slot of the `bra` that leaves the compare loop on a mismatch.
The separate "card read failed" exits are unchanged.

- Original md5: `36380ce27544cfc520ad0163776aa9e5` (`VC-2/` and `Originals/VC-2/`, 1,130,873 bytes)
- Patched md5: `5a701a3818a0def1c05117fe53eb5c10` (1,130,876 bytes)

## File structure

Unlike `VPI-01`, the file holds two containers back to back (format: `tools/vbin.py`):

| File offset | Name | Version | Uncompressed | Compressed | Content |
|---|---|---|---|---|---|
| `0x0000` | `SYRB1` | 0.27 | `0xA5AD` | `0x51D3` | Replacement card loader (first stage) |
| `0x51EF` | `NPIT1` | 1.03 | `0x27CCC9` | `0x10EF6E` | VC-2 program |

`vbin.py` handles only the first container.

## How the first stage works

1. The flash loader (1.03) inflates only the first container to `0xAC000000` and jumps to `0xAC001000`.
2. The code there copies itself from `0x8C001100` to `0x8DD00000` (end address `0x8DD094AC`) and jumps to
   `0x8DD015F4`. For the copied part: image offset = VA - `0x8DD00000` + `0x1100`.
3. `0x8DD015F4` (stage main) calls the check at `0x8DD01018`.
4. The check:
   - reads the card identity into `0x8DE00000` (`0x8DD02904`, probably ATA IDENTIFY);
   - extracts 20 bytes to `0x8DE00200` (`0x8DD02E70`);
   - compares them with the baked serial at `0x8DD076E0`: ASCII **`08AK2037000000040726`**.
5. Result:
   - **pass**: `0x8DD0119C` loads the second container from `VPI-02 for VariOS.BIN`, then jumps to `0xAC001000`;
   - **fail**: the path at `0x8DD0168C` loads something else (`0x8DD013B0`, `0x8DD013D0`) and jumps to
     `0xAC001000`. This is presumably the OS from flash, which matches the observed drop to VariOS mode.

The compare loop, with the patched instruction:

```
8dd0109c  mov.b  @r1,r5          ; baked serial
8dd0109e  mov.b  @r7,r2          ; card serial
8dd010a0  cmp/eq r2,r5
8dd010a2  bt     0x8dd010a8      ; bytes match: continue
8dd010a4  bra    0x8dd010b4      ; mismatch: leave
8dd010a6  mov    #0,r0           ; patched to mov #1,r0
```

## Second copy in the program

The program has the same compare at `0x8C15DF60`, with the serial at `0x8C1F4C90` (one literal reference, at
`0x8C15E064`). It reads the card through `0x8C00D7D0` and `0x8C010190`. All three mismatch branches
(`0x8C15E012`, `0x8C15E01C`, `0x8C15E038`) reach the `bra` at `0x8C15E03A`.

No caller was found (literal pointers, `bsr` and `bsrf` searched), so it may be dead code. It is patched
anyway to avoid a second card round trip if it is reached in a way the search missed.

## Rebuilding the patched file

Run from the project root. The script refuses to overwrite an existing output file.

```python
import struct, zlib
src = open('VC-2/VPI-02 for VariOS.BIN', 'rb').read()
H = struct.Struct('>I8sH4sHII')
out, o = b'', 0
for off in (0x21A6, 0x15E03C):
    tag, name, ck, ver, pad, usize, csize = H.unpack_from(src, o)
    img = bytearray(zlib.decompress(src[o + 28:o + 28 + csize]))
    assert img[off:off + 2] == b'\x00\xe0'
    img[off:off + 2] = b'\x01\xe0'
    z = zlib.compress(bytes(img), 9)
    out += H.pack(tag, name, sum(z) & 0xFFFF, ver, pad, len(img), len(z)) + z
    o += 28 + csize
assert o == len(src)
open('mods/VPI-02 for VariOS.BIN', 'xb').write(out)
```

The names and versions are copied from the original headers, and both checksums are recomputed.
The first stage appears to verify the checksum when it loads the second container, so keep it correct.

## Card contents

Copy to the card: the patched `VPI-02 for VariOS.BIN`, and from `VC-2/`: `VC-2 Patch.bin`,
`VC-2 Preset.bin`, `VC-2 Wave.bin`, `VC-2 Project.ini` and `Internal.vc2/`.

`Originals/VC-2/` also holds `SYRB1.BIN`, which `VC-2/` does not. Whether card boot needs it is not verified.

## Open points

- Whether patch 2 is needed (not tested separately).
- ATA SECURITY commands (VC-1 protection 1) were not traced in VC-2. The card works without a patch for them.
- If another card or unit fails, use the hang-probe bisection from `VC1_FIX.md` (`bra self` = `fe af`). Probe the first
  stage at its image offsets (VA - `0x8DD00000` + `0x1100`).
