# VC-1 card-serial check removal

The VC-1 card (D-50 emulator for VariOS) loads but drops back to VariOS mode on a stock consumer CF card.
The cause is a card-serial compare in the program inside `VPI-01 for VariOS.BIN`.

Corrected on 2026-11-29. The earlier version of this document described two protections and two patches.
The first one, "ATA security handshake (obj+111)", was a misreading of normal ATA driver code (see below).

## Files

| File | md5 | Hardware |
|---|---|---|
| `Originals/VC-1/VPI-01 for VariOS.BIN` (unpatched) | `531bba3d08bea3f9d4029cf7c8ca4867` | drops to VariOS mode |
| `mods/VPI-01 for VariOS.BIN` (serial patch) | `1bc0e9d911659f42cba1167b5dec7a4d` | **works** (2026-11-29) |

An earlier build also changed `0x0078D4` (md5 `405295c6d05ae49b41d01a83baa3dd15`). It worked too, and has been
replaced.

## The patch

Offsets are file offsets in the decompressed payload (= VA - `0x8C000000`). Bytes are in file order.

| Offset | VA | Original | Patch | Purpose |
|---|---|---|---|---|
| `0x008AA30` | `0x8C08AA30` | `16 8b` (`bf.s 0x8C08AA60`) | `09 00` (nop) | Card-serial compare: never take the mismatch exit |

### The card-serial compare

```
0x8C000800  entry: pr save, jsr 0x8C001038 (init), BSS clears
0x8C00086A    jsr 0x8C08DAF0  (run constructors)          [confirmed reached]
0x8C000870    jsr 0x8C08A9C0  (init check / main)
                inside: heap init 0x8C005A80           [confirmed reached, passes]
                        fill 0x8C918860 with 10 words from the disk system object
                        copy 20 bytes 0x8C918860 -> 0x8C918A60 (0x8C008540)
                        compare 20 bytes vs 0x8C0E1EC0  (baked serial)
0x8C0008AC  exit sequence (SR set, P4 writes, app calls 0x8C081230/0x8C07C0D0/0x8C086820)
```

- Baked serial at `0x8C0E1EC0` (20 bytes): ASCII **`08AK2036000000004015`**.
- The 20 bytes come from the card's disk-system object. They match only on the original card.
- On **mismatch**, `bf.s 0x8C08AA60` makes main return 0. The entry code then clears
  `0xADFF0000..0xADFF1000` and calls `0xADD01000`, the P3 alias of the card loader (`0x8DD01000`).
  The loader drops to VariOS mode, so the failure looks like a clean exit and not a crash.
- On **match**, main returns 1 and the app init runs (`0x8C081230`, `0x8C07C0D0`, `0x8C086820`).

With the branch replaced by a nop, the compare loop always runs to completion and main returns 1.

VC-2 uses the same kind of compare (`VC2_FIX.md`).

## The `obj+111` code is not a protection

This section comes from static analysis.

- The parser around `0x8C007850`-`0x8C0078D4` reads ATA **IDENTIFY DEVICE** data: words 60-61 (sector count),
  53, 63, 64, 82 (supported command sets) and 128 (security status).
- It is not a "security request" from the program. Word 128 bit 0 means "the card supports the Security
  feature set", and the driver stores that bit in `obj+111`. The code gets there only if word 82 bit 3
  (power management) is set.
- `0x8C006AC0` sends SECURITY ERASE PREPARE (`0xF3`). `0x8C006B40` sends SECURITY ERASE UNIT (`0xF4`) with a
  512-byte data block: control word 1 (master password, normal erase) and a password of 32 spaces.
- The dispatchers at `0x8C004D10` and `0x8C007C00` call both when `obj+111` is set. At `0x8C004D10` this is one
  case of a command switch, not a step before every command. It is probably the format or erase command; this is
  not verified.
- VC-2 has the same parser and senders (`obj+111` store at `0x8C00F7BA`, `0xF3`/`0xF4` near `0x8C00E89E` and
  `0x8C00E958`). It is unpatched there, and the VC-2 card works.

### The old `obj+111` patch

The earlier build changed `0x0078D4` from `24 09` (`mov.b r2,@(r0,r9)`) to `00 09`, to keep `obj+111` at 0.
The current build works without it. Note that `00 09` was not a nop: in file order a nop is `09 00`.

**Caution:** the current build keeps the secure erase path. On a card that supports ATA Security, that path may
erase the whole card or leave it locked. Do not format or erase from inside VC-1 on a card you care about.

## How the compare was found: hang-probe bisection

LCD-marker tracing (calling the loader's LCD routine `0x8DD036CA` from stubs) failed: the routine's I2C busy-wait
(`0x8DD033CC` retry loop) hangs forever when called after the program starts. A pass-through stub (just `jmp`
back) proved that the hook mechanism itself was fine.

Instead, plant a hang probe, `bra self` (`fe af`, word `0xAFFE`), at a checkpoint and power-cycle:

- machine **stuck forever at `Loading....`**: execution reached the probe;
- machine **drops back to VariOS mode**: execution never got there.

| Probe | VA | Result | Conclusion |
|---|---|---|---|
| 1 | `0x8C08DAF0` (ctors) | stuck | ctors reached |
| 2 | `0x8C0024D0` (disk init) | drop | abort before disk init |
| 3 | `0x8C08A9C0` (main) | stuck | main entered |
| 4 | `0x8C008540` (copy function) | stuck | heap init passed |
| 5 | `0x8C081230` (app init) | drop | app init never called, so the check failed |
| 6 | `0x8C08AA02` (after heap test) | stuck | failure was the serial compare |
| 7 | `0x8C0008A2` (before `jsr 0xADD01000`) | stuck | the drop is the handoff call itself |

## Rebuilding the patched file

Run from the project root. The script refuses to overwrite an existing output file.

```python
import struct, zlib
src = open('Originals/VC-1/VPI-01 for VariOS.BIN', 'rb').read()
H = struct.Struct('>I8sH4sHII')
tag, name, ck, ver, pad, usize, csize = H.unpack_from(src)
img = bytearray(zlib.decompress(src[28:28 + csize]))
assert img[0x8AA30:0x8AA32] == b'\x16\x8b'
img[0x8AA30:0x8AA32] = b'\x09\x00'
z = zlib.compress(bytes(img), 9)
open('mods/VPI-01 for VariOS.BIN', 'xb').write(
    H.pack(tag, name, sum(z) & 0xFFFF, ver, pad, len(img), len(z)) + z)
```

The name (`NPIT1`, space-padded) and version (1.02) are copied from the original header.

## Card notes

- The card must be FAT16 with Roland geometry: 62,592 sectors, OEM `RJA2.00 `, 4 sectors/cluster, 512 root
  entries, 62 sectors per FAT, FAT at sector 1, root at sector 125, data at sector 157, volume label `VC-1`
  (boot-sector bytes 43..53 **and** a root-directory volume entry with attribute 0x08, otherwise udisks invents a
  date-based name).
- Files on card: `VPI-01 for VariOS.BIN` (patched), `SYRB1.BIN`, `VC1.S10`, `VC1_I1..I8.P10`. The original
  program was kept as `VPI-01 for VariOS.OK`.
- Image of the original card (before formatting): `dumps/card/VC-1-card.img`.
- The flash loader (`loader103.bin`, base `0x8DD00000`) does no card checks; it loads any valid container. The
  rejection is inside the VC-1 program.

## Debug toolkit

- `sh4-linux-gnu-objdump -D -b binary -m sh4 -EL --adjust-vma=0x8C000000` disassembles the raw image
  (file offset = VA - `0x8C000000`).
- SH-4 encodings, bytes in file order: nop = `09 00`; `bra self` = `fe af`; `mov.l @(d,pc),rN` = `[d/4, 0xD0|N]`
  (forward only, unsigned displacement x4, target `((pc+4)&~3)+d*4`); `jsr @rN` = `0b 40|N`;
  `jmp @rN` = `2b 40|N`; `mov.l rM,@-r15` = `M*16+6, 2F`; `mov.l @r15+,rM` = `F6, 60|M`; `mov #imm,rN` = `imm, E0|N`.
- When moving stolen instructions into stubs, watch for PC-relative loads: they break when relocated.
- Never feed the card writer's stdin payload through `sudo dd of=/dev/sda` together with the sudo password:
  `dd` consumes the first line as data.
