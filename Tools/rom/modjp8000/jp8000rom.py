#!/usr/bin/env python3
"""Mod-JP8000's data from your JP-8000 firmware: the control tables, the 128 preset patches and the 65 performances.

    python3 Tools/rom/modjp8000/jp8000rom.py JP800015.zip       Roland's 1.05 system update (zip or its .mid files)
    python3 Tools/rom/modjp8000/jp8000rom.py jp8000_v1.05.bin   or a 512 KB image of the same version

Writes RomCard/ROM/JP8000/JP8000.DAT. The file holds Roland's data: keep it private.
"""
import os
import struct
import sys
import zipfile

ROM_SIZE = 0x80000
PRESETS, PRESET_SIZE, PRESET_NAME = 128, 0xA0, b"Spit'n Slide Bs "
PRESET_AT = 0x562B6
PERFORMANCES, PERFORMANCE_SIZE, PERFORMANCE_AT = 65, 0x180, 0x5B2B6     # name, 48 bytes, upper and lower patch
# (address, words) of each table, in the order of struct jp_tables (Synths/modjp8000/control.h)
TABLES = (
    (0x69796, 129),     # envelope time -> rate
    (0x6B0F4, 129),     # level
    (0x6B4F4, 129),     # amplifier LFO depth
    (0x6B6F4, 129),     # level by oscillator balance
    (0x6B7F4, 129),     # level by resonance
    (0x6BB66, 129),     # filter key follow
    (0x6B966, 129),     # cutoff, cents
    (0x69596, 129),     # resonance
    (0x6BD66, 129),     # filter LFO depth
    (0x6BC66, 129),     # filter envelope depth
    (0x6BE66, 129),     # filter sustain
    (0x6B8F6, 14),      # amplifier glide rates
    (0x6B94E, 14),      # cutoff glide rates
    (0x6B93E, 8),       # filter switch addresses
    (0x69896, 8),       # exponent, high part
    (0x698A0, 256),     # exponent, low part
    (0x6A3B4, 128),     # Super Saw detune
    (0x6ACCC, 51),      # OSC 2 range, cents
    (0x6AD30, 101),     # OSC 2 fine, cents
    (0x6ADFA, 128),     # OSC 2 wide, cents
    (0x6B5F4, 128),     # oscillator balance
    (0x0666E, 128),     # velocity
    (0x69AAA, 128),     # LFO 1 rate
    (0x69BAA, 128),     # LFO 2 rate
    (0x69DAA, 128),     # LFO 1 fade rate
    (0x69EAA, 65),      # LFO fade curve
    (0x6A504, 128),     # pitch envelope depth
    (0x6A604, 128),     # pitch LFO depth
    (0x6B1F4, 128),     # cross modulation depth
    (0x6AEC4, 128),     # portamento rate
    (0x6A060, 129),     # pan: left gain
    (0x6A162, 129),     # pan: right gain
)


ARP_PATTERNS = 90
ARP_LENGTHS = 0x6D45A       # events in each beat pattern, a byte each
ARP_POINTERS = 0x77638      # where each starts: 32-bit ROM addresses; an event: ticks, gate, velocity, flags
ARP_NAMES = 0x74174         # 13 characters each


def arpeggio(rom):
    """first event of each pattern (and the end), the events, the names"""
    lengths = rom[ARP_LENGTHS:ARP_LENGTHS + ARP_PATTERNS]
    first, events = [0], b''
    for i, n in enumerate(lengths):
        at = struct.unpack('>I', rom[ARP_POINTERS + 4 * i:ARP_POINTERS + 4 * i + 4])[0]
        events += rom[at:at + 4 * n]
        first.append(first[-1] + n)
    names = b''.join(rom[ARP_NAMES + 13 * i:ARP_NAMES + 13 * i + 13].decode('ascii').strip().ljust(13).encode()
                     for i in range(ARP_PATTERNS))
    return struct.pack('<%dH' % len(first), *first) + events + names


def midi_sysex(data):
    """the SysEx events of a Standard MIDI File: F0, a variable length, the rest up to F7"""
    i = data.find(b'\xf0')
    while i >= 0:
        j, length = i + 1, 0
        while True:
            b = data[j]
            length = length << 7 | b & 127
            j += 1
            if b < 128:
                break
        yield data[j:j + length]
        i = data.find(b'\xf0', j + length)


def from_update(files):
    """the 512 KB image from the update's SMFs: DT1 messages to a 4-byte address, 8 -> 7 packing, high bits first"""
    blocks = {}
    for data in files:
        for m in midi_sysex(data):
            if len(m) < 12 or m[0] != 0x41 or m[2:5] != b'\x00\x06\x12' or m[-1] != 0xF7:
                sys.exit('not a JP-8000 update file')
            if (sum(m[5:-2]) + m[-2]) & 127:
                sys.exit('checksum error in the update')
            at = m[5] << 21 | m[6] << 14 | m[7] << 7 | m[8]
            packed, out = m[9:-2], bytearray()
            for i in range(0, len(packed), 8):
                top, chunk = packed[i], packed[i + 1:i + 8]
                out += bytes(b | (0x80 if top >> k & 1 else 0) for k, b in enumerate(chunk))
            blocks[at] = bytes(out)
    if not blocks:
        sys.exit('no update data found')
    base = min(blocks)
    rom = bytearray(b'\xff' * ROM_SIZE)
    for at, b in blocks.items():
        rom[at - base:at - base + len(b)] = b[:ROM_SIZE - (at - base)]
    return bytes(rom)


def read_rom(paths):
    mids = []
    for p in paths:
        if p.lower().endswith('.zip'):
            with zipfile.ZipFile(p) as z:
                mids += [z.read(n) for n in sorted(z.namelist()) if n.lower().endswith('.mid')]
        elif p.lower().endswith(('.mid', '.smf')):
            with open(p, 'rb') as f:
                mids.append(f.read())
        else:
            with open(p, 'rb') as f:
                rom = f.read()
            if len(rom) != ROM_SIZE:
                sys.exit('%s: not a 512 KB JP-8000 image' % p)
            return rom
    return from_update(mids)


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    rom = read_rom(sys.argv[1:])
    if rom[PRESET_AT:PRESET_AT + 16] != PRESET_NAME:
        sys.exit('not JP-8000 firmware 1.05: its preset patches are not where they should be')
    words = []
    for at, n in TABLES:
        words += struct.unpack('>%dH' % n, rom[at:at + 2 * n])
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
    out = os.path.join(root, 'RomCard', 'ROM', 'JP8000', 'JP8000.DAT')
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, 'wb') as f:
        f.write(struct.pack('<4sIII', b'JPD3', len(words), PRESETS, PRESET_SIZE))
        f.write(struct.pack('<%dH' % len(words), *words))
        f.write(rom[PRESET_AT:PRESET_AT + PRESETS * PRESET_SIZE])
        f.write(arpeggio(rom))
        f.write(rom[PERFORMANCE_AT:PERFORMANCE_AT + PERFORMANCES * PERFORMANCE_SIZE])
    print('%s: %d tables, %d presets, %d performances, %d bytes' % (out, len(TABLES), PRESETS, PERFORMANCES, os.path.getsize(out)))


if __name__ == '__main__':
    main()
