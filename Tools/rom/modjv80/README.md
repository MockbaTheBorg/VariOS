# Mod-JV80 data

You provide the JV-880 ROM dumps (a folder or zip with `jv880_waverom1.bin`, `jv880_waverom2.bin` and
`jv880_rom2_1.0.0.bin` or `_1.0.1.bin`) and any SR-JV80, SO-PCM1 or SO-JD80 card dumps.

    Tools/rom/modjv80/jvcard.py -o RomCard/ROM/JV Roland-JV-880.zip S[RO]-*.bin

The internal waves become `INT Internal.bin`, each card its own `.bin`. Cards without JV-80 patches are skipped.
Needs 7-Zip for some inputs. `cardextract.py`, `jvjddump.py`, `vst3_*.py` read the card formats.
