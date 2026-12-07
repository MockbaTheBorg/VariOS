# Mod-M1 data

**The M1 itself.** Put these three archives in one folder: `Korg M1 - Rev 19 Firmware.zip`, `M1_Preload.zip` and
`Korg_M1_Plus1.zip` (the M1's ROM dumps).

    mkdir -p RomCard/ROM/M1 RomCard/SYX/M1
    Tools/rom/modm1/m1rom.py --originals FOLDER -o "RomCard/ROM/M1/INT M1.bin" \
        --plus1-out "RomCard/ROM/M1/INT PLUS1.bin" --card-out "RomCard/SYX/M1/INT PLUS1.syx"
    unzip -p FOLDER/M1_Preload.zip M1preld.syx > "RomCard/SYX/M1/MPC-00P M1 Presets.syx"

**The card libraries of Korg's M1 software** (optional). It needs two files of the software: its engine, `M1.dll`
(`cf64/KORG/Collection/M1.dll` in the installer), and its `m1ex.dat`.

    Tools/rom/modm1/m1banks.py /path/to/M1.dll FOLDER     # takes the banks out of the engine

Decrypt `m1ex.dat` to `FOLDER/data/m1ex_dec.bin` ([korg](../korg/README.md)), then:

    cd FOLDER && python3 PROJECT/Tools/rom/modm1/m1cards.py --research . \
        -o PROJECT/RomCard/SYX/M1 --rom-out PROJECT/RomCard/ROM/M1
