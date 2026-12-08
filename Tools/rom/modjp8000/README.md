# Mod-JP8000 data

You provide Roland's JP-8000 system update 1.05 (the zip or its eight `.mid` files), or a 512 KB image of that firmware.

    python3 Tools/rom/modjp8000/jp8000rom.py JP800015.zip

Writes `RomCard/ROM/JP8000/JP8000.DAT`: control tables, the 128 preset patches and the
arpeggiator's beat patterns. It holds Roland's data: keep it
private, never commit it.
