# Mod-TRex data

You provide `TRITON_Extreme.exe` and `TritonExtremePcm.bin` from Korg's TRITON Extreme software. Decrypt the second
one first ([korg](../korg/README.md)).

    Tools/rom/modtrex/trexrom.py --exe TRITON_Extreme.exe --blob TritonExtremePcm.dec \
        --rom-out RomCard/ROM/TRITON --pcg-out RomCard/PCG/TRITON

About 213 MB of ROM files and the factory `FACTORY.PCG`.
