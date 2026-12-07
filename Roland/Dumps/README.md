# Dumps of your unit

**Not tracked by git** (only this file is): Roland's firmware and your unit's own data.

| File | What | Where it comes from |
|---|---|---|
| `FLASH.BIN` | the 4 MB boot flash (NOR) | [Tools/dumper](../../Tools/dumper/README.md) |
| `DEV2.BIN` | the 32 MB internal drive (NAND) | [Tools/dumper](../../Tools/dumper/README.md) |
| `RAM.BIN` | optional: 64 MB of memory while VariOS-8 runs, for effects in `vemu run SYNTH` | `Tools/setup-varios` makes it if there is none |

Copy them here, then run `Tools/setup-varios`.
