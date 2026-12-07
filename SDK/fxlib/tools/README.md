# Effect library tools

`build.py` and `espasm.py` are part of the build: they turn the effect sources (`../roland/`, `../ours/`) into tables.

The other tools make the Roland-derived files of the library again from your own unit, by running VariOS-8's effect
routines in Vemu and recording what they write to the effects chip. The files they make are already in the repository;
you need these tools only to check them or to work on the library. All need a built Vemu and `Tools/setup-varios`.

| Tool | Makes |
|---|---|
| `import_roland.py` | `../roland/`: each effect type as espasm source (`--out FOLDER` writes elsewhere) |
| `gen_params.py --sweep` | `~/.varios/fxsweep/`: what every value of every effect parameter writes (about an hour on a many-core PC) |
| `gen_params.py OUT.c` | `../c/fxparams.c` from those sweeps |
| `sweep_mfx.py` | single sweeps (its docstring) |
| `eqcheck.py` | checks `../c/fxeq.c` against the sweeps |

`probe.c` is the program the sweeps run in Vemu.

A new run is close to the files in the repository but not byte for byte:

- `import_roland.py` gives 23 of the 69 entries other values in a few words (the base program's switch and level
  words, chorus Off, and some modulation and delay coefficients of multi-effects). The files in `../roland/` were
  recorded in one long session.
- `gen_params.py` makes the same multi-effect and reverb tables. The chorus rate and the Thru entry follow
  `../../api/fx_data.c` as it is now, which has changed since `../c/fxparams.c` was made.
