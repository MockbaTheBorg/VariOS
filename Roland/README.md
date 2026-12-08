# Roland programs

Roland's own programs, patched at build time (a few bytes, checked against the original first) so that they run from
the PC card together with our synths. **Roland's programs are not part of this repository: you provide them.** Without
an original, `make` skips that program.

## Where the originals go

Copy them into `Roland/Originals/` (git ignores it). Names and subfolders do not matter: each file is recognised by its
contents. VariOS-8 and VariOS-303 are also found on your unit's internal drive once
[Tools/setup-varios](../Tools/dumper/README.md) has unpacked your dump, so you need not copy those two.

| Program | Roland's file name | From | md5 |
|---|---|---|---|
| VariOS-8 1.20 | `VPD-01 for VariOS.BIN` | the unit's internal drive, or Roland's update | `15083e94292a5243fe5da0d3ce19a172` |
| VariOS-303 | `VPD-02 for VariOS.BIN` | the unit's internal drive, or Roland's update | `84d66d0aafeb4a81a9027c75b654a576` |
| OS 1.07 | `VARIOS_UPDATE.rom` | Roland's OS 1.07 update (`VariOSv107.zip`) | `6121b0bf422c2f80a2de6b13a6e3bc10` |
| VC-1 | `VPI-01 for VariOS.BIN` | the VC-1 card | `531bba3d08bea3f9d4029cf7c8ca4867` |
| VC-2 | `VPI-02 for VariOS.BIN` | the VC-2 card | `36380ce27544cfc520ad0163776aa9e5` |

## What `make` builds into `ModCard/`

| Folder | Program on the card | Patch |
|---|---|---|
| `VC-1/` | `VC-1.APP` | card-serial check removed (`PATCH.md`) |
| `VC-2/` | `VC-2.APP` | card-serial checks removed, second stage named for the launcher (`PATCH.md`) |
| `VariOS-8/` | `VariOS-8.APP` | patch project on the card (`B:\VA.prj\`), PC card adapter fix (`PATCH.md`) |
| `VariOS-303/` | `VariOS-303.APP` | the same with `B:\VB.prj\` (`VariOS-8/PATCH.md`) |
| `OS-1.07/` | `OS-1.07.APP` | OS 1.07 with the remote front panel for the PC program (`README.md`; our code) |

`patch.py` holds the byte patches of the first four. The OS 1.07 build compiles our code (`remote.c`) into the image.

The files these programs use on the card (`VA.prj`, `VB.prj`, VC-1 and VC-2 data) are yours too: put them in
`RomCard/`.

The `PATCH.md` files record how each patch was found. File names such as `mods/` or `Originals/` in them refer to the
research folder where that work was done.
