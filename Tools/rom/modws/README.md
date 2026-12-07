# Mod-WS data

**Waves.** You provide `WAVESTATION.dll` (the engine) and `wsdatex` from Korg's WAVESTATION software. Decrypt
`wsdatex` first ([korg](../korg/README.md)).

    Tools/rom/modws/wsrom.py --blob wsdatex.dec --engine WAVESTATION.dll --cards

**Factory sounds.** `FOLDER` holds the factory SysEx dumps: `factory/fact_ram1.syx`, `factory/fact_ram2.syx`,
`srallram/sr_ram3.syx`, `bb/ROM/-SYSEX-/ROM.SYX` and `sr_rom/sr_00.syx` to `sr_18.syx`. The docstring of
`wsfactory.py` says what each is.

    Tools/rom/modws/wsfactory.py --syx FOLDER

Both write into `RomCard/ROM/WS/`.
