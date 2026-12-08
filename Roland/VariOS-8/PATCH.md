# VariOS-8 and VariOS-303: patches on the PC card

| Program | Original you provide | Built as |
|---|---|---|
| VariOS-8 | `VPD-01 for VariOS.BIN` | `VariOS-8.APP` |
| VariOS-303 | `VPD-02 for VariOS.BIN` | `VariOS-303.APP` |

Both programs keep their patch project on the internal flash. The patched builds keep it on the PC card:
`B:\VA.prj\` for VariOS-8, `B:\VB.prj\` for VariOS-303. Both get the same patch at different offsets.

VariOS-8 has been seen loading its patches from the card on hardware, and VariOS-303 has been seen starting.
Writing a patch, and VariOS-303 reading its patches from the card, are not confirmed. The explanation below comes
from static analysis.

## Why the project was on the internal flash

The project path is a hard-coded default, not a hardware limit.

- The project object constructor (`0x8C0502F0` in VariOS-8) fills both path buffers from `0x8C1EA560`, which
  returns `A:\VA.prj\`. `A:` is the internal flash, `B:` is the PC card.
- At boot (`0x8C1E8560`), `0x8C050340` reads `B:\V-Synth Project.ini`. Then `0x8C04F890` loads every patch from
  `<current project>Patch\`. Save and write functions use the same path (`0x8C0508F0`).

The ini file can also point the project at the card (untested with the unpatched program), but both programs read
the same file name and would share one project. So the default is patched, and each program gets its own ini name.
No ini file is needed.

## The patch

Offsets are in the decompressed image (= address - `0x8C000000`).

| VariOS-8 | VariOS-303 | Original | Patched | Purpose |
|---|---|---|---|---|
| `0x2CE7AC` | `0x2CCE24` | `A:\VA.prj\` / `A:\VB.prj\` | `B:\...` | Default project path |
| `0x2CE7B8` | `0x2CCE30` | same | `B:\...` | Path set by `CDiskProc` (`0x8C1EA580`) |
| `0x20CAE8` | `0x20ADF8` | `B:\V-Synth Project.ini` | `B:\VA Project.ini` / `B:\VB Project.ini` | Own ini file per program |
| `0x0011D8` | `0x0011D8` | `0C 0C` | `4C 0C` | Boot PDTRA: PB6 = 1 (SD-to-PC-card adapter) |
| `0x0011F4` | `0x0011F4` | `55 41` | `55 51` | Boot PCTRA: PB6 = output |

## Caution

Do not use the Format or project initialise functions inside these two programs. The code at `0x8C1E9120` behaves
differently when the project is not on `A:`: it appears to delete the contents of the current project folder, which
is now on the card. Keep a PC copy of the card.
