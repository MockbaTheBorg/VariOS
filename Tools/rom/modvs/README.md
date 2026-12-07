# Mod-VS data

You provide `V-SynthDiskImage.bin` from Roland's V-Synth 2.00 system update.

    Tools/rom/modvs/vsrom.py --disk "Update Files/V-SynthDiskImage.bin"

Writes `RomCard/ROM/VS/VS.bin` (the preset waves) and `PATCH.bin` (the factory patches). The wave decoder `rdac.c` is
compiled on the first run (needs `cc`).

`vsfields.py` is for development: it regenerates `Synths/modvs/vsfields.h` from the unpacked V-Synth OS image.
