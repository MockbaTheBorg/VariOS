# Mod-XV3080 data

You provide the Roland Cloud plugins: XV-5080, JV-1080 and any of the SRX ones. Give the `.vst3` files (the PE file
in `Program Files/Roland/<name>/`); their `Patch/PR-*.bin` banks must be next to them, as the plugins install them.

    Tools/rom/modxv3080/xvcard.py -o RomCard/ROM/XV ".../Roland/XV-5080/XV-5080.vst3" ".../Roland/SRX */*.vst3" ...

Each plugin gives one file, holding the patches and rhythm sets the plugin lists, in its order:

| Plugin | File | Holds |
|---|---|---|
| XV-5080 | `INT Internal.bin` | the XV-3080 internal waves, 896 patches, 16 rhythm sets |
| JV-1080 | `JV-1080.bin` | 512 patches, 8 rhythm sets, for the internal waves |
| SRX ... | `SRX <card>.bin` | the card's waves, its patches and rhythm sets |

All twelve take about 450 MB and about a minute.

- `xvkoa.py` reads the plugins' Koa banks (`Patch/PR-*.bin`): 128 records of 23255 bytes each, a patch or a rhythm
  set, every parameter at its XV-5080 SysEx address. Its first lines describe the record layout.
- `xvplugin.py` finds the field descriptors in the plugin (they give each field's width, range and default); it does
  not depend on the plugin version.
- `xvparams.py` names every patch and rhythm key field (in XV-5080 SysEx order) and writes the synth's layout:
  `xvparams.py --header > Synths/modxv3080/xvpatch.h`.
- `xvcard.py` writes the files; its first lines describe their layout. It uses `../modjv80/cardextract.py` for the
  wave resources inside the plugins.

A rhythm set key becomes four tones of fixed pitch (its wave layers) in the file, so the synth plays it with the
patch voice.
