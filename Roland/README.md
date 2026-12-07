# Roland programs

**Private.** These folders hold Roland's code: `original.BIN` in each is Roland's unmodified program. Keep this repository private.

Each program is patched at build time (a few bytes, checked against the original first) so that it runs from the PC card
together with our synths. `make` builds all of them into `../ModCard/`:

| Folder | Program on the card | Patch |
|---|---|---|
| `VC-1/` | `VC-1.APP` | card-serial check removed (`PATCH.md`) |
| `VC-2/` | `VC-2.APP` | card-serial checks removed, second stage named for the launcher (`PATCH.md`) |
| `VariOS-8/` | `VariOS-8.APP` | patch project on the card (`B:\VA.prj\`), PC card adapter fix (`PATCH.md`) |
| `VariOS-303/` | `VariOS-303.APP` | the same with `B:\VB.prj\` (`VariOS-8/PATCH.md`) |
| `OS-1.07/` | `OS-1.07.APP` | OS 1.07 with the remote front panel for the PC program (`README.md`; our code) |

`patch.py` holds the byte patches of the first four. The OS 1.07 build compiles our code (`remote.c`) into the image.
The files these programs use on the card (`VA.prj`, `VB.prj`, VC-1 and VC-2 data) are not here: they belong in `ModCard/`.
