# VC-1: card-serial check removal

The unpatched VC-1 program (`VPI-01 for VariOS.BIN`) starts loading from a card other than its own and then drops
back to VariOS mode. The patched build, `VC-1.APP`, works on hardware.

## The patch

Offsets are in the decompressed image (= address - `0x8C000000`). Bytes are in file order.

| Offset | Original | Patched | Purpose |
|---|---|---|---|
| `0x08AA30` | `16 8b` (`bf.s 0x8C08AA60`) | `09 00` (nop) | Card-serial compare: never take the mismatch exit |

Main (`0x8C08A9C0`) compares 20 bytes from the card's disk-system object with a serial stored at `0x8C0E1EC0`. On a
mismatch it returns 0, and the entry code hands control back to the card loader, so the failure looks like a clean
exit. The compare was located by planting `bra self` (`fe af`) at checkpoints and seeing whether the unit hung.

## Caution

The program still contains an ATA secure erase path (SECURITY ERASE PREPARE and ERASE UNIT, `0x8C006AC0` and
`0x8C006B40`), used when the card reports the Security feature set. It is probably the format or erase command; this
is not verified. It may erase the whole card or leave it locked. Do not format or erase from inside VC-1 on a card
you care about.

## Card files

The program uses `SYRB1.BIN`, `VC1.S10` and `VC1_I1..I8.P10`. VC-2 also has a `SYRB1.BIN`, of a different size.
Whether either program needs it to boot from the card is not verified.
