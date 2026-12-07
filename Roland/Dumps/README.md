# Dumps of unit 1

**Private, not tracked by git** (only this file is). Roland's firmware and the unit's own data.

| File | What | md5 | Used by |
|---|---|---|---|
| `FLASH.BIN` | the 4 MB boot flash (NOR) | `e0e68736cc69dafc0fd01bb0ffbf064a` | `make -C Vemu state` -> `Vemu/state/roland/nor.bin` |
| `DEV2.BIN` | the 32 MB internal drive (NAND) | `56faab3c85721fe6a358c2b0b8d57b35` | `make -C Vemu state` -> `Vemu/state/roland/nand.img` |

Both come from the SYSDUMP of unit 1 (2026-11-26, VariOS-8 running). Copy them here by hand on a new machine.
