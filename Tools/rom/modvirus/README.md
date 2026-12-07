# Mod-Virus data

You provide your own Virus C ROM and the Osirus plugin (The Usual Suspects). The tool expects:

- the plugin at `~/.vst/Osirus.so`;
- the ROM in `~/.local/share/The Usual Suspects/Osirus/roms/`.

    python3 Tools/rom/modvirus/virusrom.py

Takes about 4 minutes: it renders the oscillator waves and saturation curves with the plugin, and copies the factory
patches from the ROM into `RomCard/ROM/VIRUS/VIRUS.DAT`. Needs `numpy` and `g++`.
