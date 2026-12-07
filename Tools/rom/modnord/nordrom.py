#!/usr/bin/env python3
"""Makes B:\\ROM\\NORD\\NORD.DAT for Mod-Nord from your own Nord Lead 2x factory sounds.

    python3 nordrom.py [OUT]            default: RomCard/ROM/NORD/NORD.DAT

The sounds are read from the NodalRed2x plugin's patch manager cache (nordsounds.py), which holds them after the
factory program library has been added to the plugin. The file holds Clavia data: keep it private, never commit it.

File, little endian: "NRD1", u32 sounds, u32 bytes a sound, u32 0, then sounds * 66 bytes (4 banks of 99).
"""
import os
import struct
import sys

from nordsounds import SINGLE, singles

BANKS, PROGRAMS = 4, 99


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, '..', '..', '..', 'RomCard', 'ROM', 'NORD', 'NORD.DAT')
    s = singles()
    missing = [(b, p) for b in range(BANKS) for p in range(PROGRAMS) if (b, p) not in s]
    if missing:
        sys.exit('%d sounds missing, first: bank %d program %d' % (len(missing), *missing[0]))
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    with open(path, 'wb') as f:
        f.write(struct.pack('<4s3I', b'NRD1', BANKS * PROGRAMS, SINGLE, 0))
        for b in range(BANKS):
            for p in range(PROGRAMS):
                f.write(s[(b, p)])
    print('wrote', os.path.abspath(path), os.path.getsize(path), 'bytes')


if __name__ == '__main__':
    main()
