# Card launcher

One `VPI-01 for VariOS.BIN` on the card that lists the `<name>.app` files (any case) in the card root and starts the chosen
one. An `.app` file is an ordinary program container (`SDK/tools/vbin.py`) under another name.

    make test        # build and PC test (the loader routines and the card are mocked)
    make             # build and put it in ../ModCard/ as VPI-01

**Status (2026-11-29):** works on hardware: menu, all programs on the card, remembering the last program (card write)
and the 5 second auto start.

## Using it

| Control | Action |
|---|---|
| VALUE, `<CURSOR`, `CURSOR>` | move |
| ENTER (push VALUE) | start |

Names are the file names without `.app`, sorted, any case. Names longer than 12 characters scroll when selected. Up
to 40 programs, file names up to 39 characters. Hidden files, folders and names starting with `.` are ignored.

## Last program

After power-on the cursor is on the program started last time, with a stopwatch and the seconds left. It starts
after 5 seconds. VALUE or any button stops the countdown; ENTER starts at once.

The name is kept in `launcher.cfg` (512 bytes, made by `make install`). Without that file nothing is remembered and
there is no countdown. It is written only when the choice changes, after the program has loaded.

The card loader has no file write, so `config.h` writes the one data sector of that file with its own ATA commands
(task file at `0xB4000000`, as the loader's driver uses it). No FAT or folder data changes. Before writing, our own
read of the sector must equal the loader's read, and the sector must start with the magic text.

It must be the only `VPI-NN` file on the card. With more than one, the flash loader shows its own menu first.

| Screen | Meaning |
|---|---|
| `Card error` | the card could not be mounted or its root not opened |
| `No .app programs` | nothing to list |
| `Load failed` | the file is not a valid container, or the card failed |
| `Card removed` | put it back |
| `Not saved: E1` | the card could not be mounted again |
| `Not saved: E2` | `launcher.cfg` lost its magic text |
| `Not saved: E3` | our ATA read differs from the loader's: nothing was written |
| `Not saved: E4`, `E5` | the write failed, or read back differently: check the card on a PC |

## Card files

| Card file | Was |
|---|---|
| `VC-1.APP` | `VPI-01` |
| `VC-2.APP` (patched, `mods/VC-2.APP`) | `VPI-02` |
| `VariOS-8.APP`, `VariOS-303.APP` | `VPI-03`, `VPI-04` (`mods/VARIOS8_303_FIX.md`) |
| `Mod-CZ.app`, `Mod-SF2.app`, `Proxy.app`, `OS-1.07.APP` | `VPI-16`, `17`, `26`, `27` |

VC-2 reloads its second stage by file name, so it must stay `VC-2.APP`. To undo, rename the files back (VC-2: copy
`mods/VPI-02 for VariOS.BIN` instead).

## Copying files over USB

Select `Share` (`mods/Share.APP`): the unit starts OS 1.07 with the card as USB disk. Do not use the unit's disk
functions while the PC has the card, and unmount it on the PC before switching off. A new `.APP` can then be copied
to the card without taking it out.

## How it works

The flash loader inflates the launcher to `0xAC000000` like any card program. A stub copies the code to
`0x8DF80000`. The code then calls the loader's own routines, which are still in RAM at `0x8DD00000`, and starts the
loaded program with the same `r4` / `r5` and return address the loader would give it. No Roland code is part of the
binary.

| Loader routine | Address | Use |
|---|---|---|
| Load file | `0x8DD02BB8(4, name, 0xAC000000)` | mounts, finds `name` in the root (long or short, any case), inflates; 1 = ok |
| Mount, open root, close | `0x8DD030B0(4)`, `0x8DD03156(4)`, `0x8DD032DC()` | |
| Next entry | `0x8DD02F4A(0x8DE00438, 0x8DE00464)` | 32-byte FAT entry, 0 = end; name at `0x8DE004F5` |
| Step past it | add 32 at `0x8DE00490`, then `0x8DD05068(0x8DE00438, 0x8DE00484)` | as the loader's lookup does |
| LCD text, raw | `0x8DD036CA(col, row, len, text)`, `0x8DD033BA(0, packet, size)` | packet `{F7, command, n, data...}` |
| Delay | `0x8DD0224C(ns)` | overflows above about 130 ms |
| Panel | `0x8DD01C56` start, `0x8DD01C8A` stop, `0x8DD02200` clear, object `0x8DE00004` | needs SR = `0x60000000` |
| ENTER, VALUE | `0x8DD01AC4`, `0x8DD021E4` | |

Key bytes at `0x8DE00024 + group` hold the **last key pressed**; releases are ignored. Clear them after use. A stale
ENTER from the flash loader's menu can still arrive after the program has started.

The routines used here hold the same bytes in loader 1.02 and 1.03, except one string pointer inside the load
routine.
