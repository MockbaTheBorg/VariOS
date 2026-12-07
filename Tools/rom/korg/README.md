# Korg data files

Korg's M1, WAVESTATION and TRITON Extreme software keep their sample data in a scrambled file. All three use the same
scheme.

    mkdir -p Tools/rom/korg/build && cc -O2 -o Tools/rom/korg/build/decrypt Tools/rom/korg/decrypt.c
    Tools/rom/korg/build/decrypt wsdatex wsdatex.dec

| Software | File | Used by |
|---|---|---|
| M1 | `m1ex.dat` | [modm1](../modm1/README.md), saved as `data/m1ex_dec.bin` |
| WAVESTATION | `wsdatex` | [modws](../modws/README.md) |
| TRITON Extreme | `TritonExtremePcm.bin` | [modtrex](../modtrex/README.md) |
