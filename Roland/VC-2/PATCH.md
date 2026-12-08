# VC-2: card-serial check removal

The unpatched VC-2 program (`VPI-02 for VariOS.BIN`) starts loading from a card other than its own and then drops
back to VariOS mode. The build is `VC-2.APP`. The serial patches work on hardware. The explanation below comes from static analysis.

## File structure

The file holds two containers back to back (header format: `../../SDK/tools/vbin.py`):

| Container | Name | Version | Content |
|---|---|---|---|
| 1 | `SYRB1` | 0.27 | First stage: replacement card loader |
| 2 | `NPIT1` | 1.03 | VC-2 program |

## The patches

Offsets are in each container's decompressed image.

| Container | Offset | Original | Patched | Purpose |
|---|---|---|---|---|
| 1 | `0x0021A6` | `00 e0` (`mov #0,r0`) | `01 e0` (`mov #1,r0`) | First-stage serial compare: a mismatch returns "pass" |
| 2 | `0x15E03C` | `00 e0` (`mov #0,r0`) | `01 e0` (`mov #1,r0`) | Second copy of the compare |
| 1 | `0x008800` | `VPI-02 for VariOS.BIN` | `VC-2.APP` | File the first stage loads the second container from |

The first stage copies itself to `0x8DD00000` (image offset = address - `0x8DD00000` + `0x1100`). Its check at
`0x8DD01018` compares 20 bytes of the card identity with a serial stored at `0x8DD076E0`. The patched instruction is
in the delay slot of the `bra` that leaves the compare loop on a mismatch.

No caller was found for the second copy (`0x8C15DF60`), so it may be dead code. Whether its patch is needed has not
been tested.

The first stage appears to verify the second container's checksum, so `patch.py` recomputes it.

## Card files

The program uses `VC-2 Patch.bin`, `VC-2 Preset.bin`, `VC-2 Wave.bin`, `VC-2 Project.ini` and `Internal.vc2/`.
VC-1 also has a `SYRB1.BIN`, of a different size. Whether either program needs it to boot from the card is not
verified.
