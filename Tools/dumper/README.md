# Dumping your VariOS

Vemu and parts of the build need data from your own unit. This program copies it to a PC card.

1. `make -C Tools/dumper`
2. Format a card (FAT16 or FAT32) with at least 40 MB free. Copy only `Tools/dumper/build/VPI-01 for VariOS.BIN` to it.
3. Put the card in the unit and switch it on. The display shows the progress, then `Done. Switch off now.`
4. Back on the computer, copy `DUMP/FLASH.BIN` and `DUMP/DEV2.BIN` from the card to `Roland/Dumps/`.
5. `Tools/setup-varios`

The program only reads the unit's flash chips.

| File | What | Size |
|---|---|---|
| `FLASH.BIN` | the boot flash (NOR) | 4,194,304 bytes |
| `DEV2.BIN` | the internal drive (NAND), with VariOS-8 and VariOS-303 | 32,768,000 bytes |

If the display shows `Done, but check` with a number of bad pages, run it again. Compare the two `DEV2.BIN` files.

**Tested in Vemu only, not yet on a real unit.**

**Effects.** `vemu run SYNTH` also wants `RAM.BIN`, the unit's memory while VariOS-8 runs. This program replaces
VariOS-8 in memory, so it cannot take that dump. Without it `vemu run SYNTH` plays without effects. The emulated unit
itself (`vemu run`) needs no `RAM.BIN`.
