# Mod-M1 data

**The M1 itself.** Put these three archives in one folder: `Korg M1 - Rev 19 Firmware.zip`, `M1_Preload.zip` and
`Korg_M1_Plus1.zip` (the M1's ROM dumps).

    mkdir -p RomCard/ROM/M1 RomCard/SYX/M1
    Tools/rom/modm1/m1rom.py --originals FOLDER -o "RomCard/ROM/M1/INT M1.bin" \
        --plus1-out "RomCard/ROM/M1/INT PLUS1.bin" --card-out "RomCard/SYX/M1/INT PLUS1.syx"
    unzip -p FOLDER/M1_Preload.zip M1preld.syx > "RomCard/SYX/M1/MPC-00P M1 Presets.syx"

**The card libraries of Korg's M1 software** (optional). `FOLDER` holds:

- `data/m1ex_dec.bin`: the software's `m1ex.dat`, decrypted ([korg](../korg/README.md));
- `data/engine/M1.dll`: the software's engine;
- `data/cards/PROG_401_all.bin`, `COMB_400_all.bin`, `DRUM_402_all.bin`: its program, combination and drum banks,
  taken from the engine's resources. No tool here extracts them yet.

    cd FOLDER && python3 PROJECT/Tools/rom/modm1/m1cards.py --research . \
        -o PROJECT/RomCard/SYX/M1 --rom-out PROJECT/RomCard/ROM/M1
