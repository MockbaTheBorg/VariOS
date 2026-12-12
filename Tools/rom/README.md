# ROM and sound converters

The synths that play another instrument's sounds need data that is not part of this repository. These tools make it
from files you own. Everything they write goes into `RomCard/`, which git ignores; `Tools/newcard` then puts it on the
card image. The output holds other companies' data: keep it private.

Run the commands from the project folder. Most tools need Python 3 and `numpy`.

| Synth | Folder | You provide | Result in `RomCard/` |
|---|---|---|---|
| Mod-JV80 | [modjv80](modjv80/README.md) | JV-880 ROM dumps, SR-JV80 / SO card dumps | `ROM/JV/` |
| Mod-XV3080 | [modxv3080](modxv3080/README.md) | Roland Cloud's XV-5080 plugin, SRX card images | `ROM/XV/` |
| Mod-M1 | [modm1](modm1/README.md) | M1 ROM dumps; optionally Korg's M1 software | `ROM/M1/`, `SYX/M1/` |
| Mod-TRex | [modtrex](modtrex/README.md) | Korg's TRITON Extreme software | `ROM/TRITON/`, `PCG/TRITON/` |
| Mod-VS | [modvs](modvs/README.md) | the V-Synth 2.00 system update | `ROM/VS/` |
| Mod-WS | [modws](modws/README.md) | Korg's WAVESTATION software, factory SysEx | `ROM/WS/` |
| Mod-Virus | [modvirus](modvirus/README.md) | a Virus C ROM and the Osirus plugin | `ROM/VIRUS/` |
| Mod-Nord | [modnord](modnord/README.md) | the NodalRed2x plugin with the factory library | `ROM/NORD/` |
| Mod-JP8000 | [modjp8000](modjp8000/README.md) | the JP-8000 1.05 system update | `ROM/JP8000/` |
| Mod-Wave | [modwave](modwave/README.md) | the Vostok3 factory waves | `WAV/` |

[korg](korg/README.md) decrypts the data files of Korg's software, for Mod-M1, Mod-TRex and Mod-WS.

Two synths need no converter:

- **Mod-DX7**: copy DX7 SysEx banks (`.syx`) into `RomCard/SYX/DX7/`.
- **Mod-SF2**: copy SoundFonts (`.sf2`, `.sfz`) into `RomCard/SF2/` or `RomCard/SFZ/`.

## Jarrelook banks (`jmj/jmjbanks.py`)

Appends the Jarrelook Nord Lead II and Access Virus SysEx banks (RomCard/SYX/NORD and VIRUS, from jarrelook.co.uk) to
`NORD.DAT` and `VIRUS.DAT` as extra selectable banks. Run it after `nordrom.py` / `virusrom.py`; running it again is safe.
