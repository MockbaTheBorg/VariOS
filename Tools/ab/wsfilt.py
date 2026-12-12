#!/usr/bin/env python3
"""wsfilt.py IN.state OUT.state CUTOFF [WAVE]: the WS plugin state with performance 0 = one part, RAM1 patch 0 =
one oscillator (ROM wave WAVE, default 222 'saw'), no modulation, cutoff CUTOFF"""
import sys
d = bytearray(open(sys.argv[1], 'rb').read())
cut = int(sys.argv[3]); wave = int(sys.argv[4]) if len(sys.argv) > 4 else 222
P = 16
for k in range(1, 8):
    d[P + 37 + 18 * k + 1] = 255                # parts 1-7 off

for k in (0, 1):
    d[P + 16 + k] = (d[P + 16 + k] & 0xC0) | 2   # effects off
B = 27166                                        # RAM1 patch 0
d[B + 86] = 0                                    # one wave
o = B + 90
w = 32 + wave
d[o + 0] = 0; d[o + 1] = 0                       # coarse, fine
d[o + 3] = w >> 8; d[o + 4] = w & 255
for off in (7, 12, 14, 16, 21, 23):              # LFO amounts and their modulation amounts
    d[o + off] = 0
for off in (49, 51, 52, 54, 56, 61, 63, 64, 65, 70):   # pitch/filter/amp mod amounts, key filter, key/vel pan, PEG
    d[o + off] = 0
d[o + 66] = cut                                  # O_CUTOFF
d[o + 67] = 0                                    # exciter
d[o + 73] = 99                                   # level
open(sys.argv[2], 'wb').write(d)
