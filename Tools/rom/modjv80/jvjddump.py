#!/usr/bin/env python3
# Dumps PCM waveforms from a Roland SR-JV80/JD-990/JV-80/SRX card ROM into LA<###><S|L>_<Name>.wav
# files for use with LAOscah (Mockba Modular / MM_Oscah plugin for VCV Rack) - same naming
# convention as the D-50 pipeline (d50dump.py), just a different source format.
#
# The descramble/DPCM-decode/table-parsing logic below (descramble_data8/16, descramble_addr,
# determine_rom_type, descramble, read_header, read_sample_table, read_multisamples_table,
# read_all_exponents, decode_dpcm, get_block_number, loop_type_to_str, number_to_note) is
# adapted from PythonBlue/SRJV (https://github.com/PythonBlue/SRJV), GPLv3 licensed - see
# LICENSE in this folder. This script only adds the LA-naming/WAV-writing step on top.
#
# Usage: python3 jvjddump.py ROM.bin [-o OUTPUT_DIR]
import argparse
import io
import math
import os
import re
import struct

BLOCK_SIZE = 1024 * 1024
SANITIZE_RE = re.compile(r'[^A-Za-z0-9_]+')


# --- descrambling (PythonBlue/SRJV: Extract/descramble.py) ---

def descramble_data8(word):
    return ((word & 0x02) << 6) | ((word & 0x08) << 3) | ((word & 0x40) >> 1) | \
        ((word & 0x80) >> 3) | ((word & 0x20) >> 2) | ((word & 0x10) >> 2) | \
        ((word & 0x01) << 1) | ((word & 0x04) >> 2)


def descramble_data16(word):
    return ((word & 0x0002) << 6) | ((word & 0x0008) << 3) | ((word & 0x0040) >> 1) | \
        ((word & 0x0080) >> 3) | ((word & 0x0020) >> 2) | ((word & 0x0010) >> 2) | \
        ((word & 0x0001) << 1) | ((word & 0x0004) >> 2) | ((word & 0x0200) << 6) | \
        ((word & 0x0800) << 3) | ((word & 0x4000) >> 1) | ((word & 0x8000) >> 3) | \
        ((word & 0x2000) >> 2) | ((word & 0x1000) >> 2) | ((word & 0x0100) << 1) | \
        ((word & 0x0400) >> 2)


def descramble_addr(addr, width):
    if width == 8:
        return ((addr & 0x01) << 1) | ((addr & 0x02) << 3) | ((addr & 0x04) >> 2) | \
            ((addr & 0x08) >> 1) | ((addr & 0x10) >> 1) | ((addr & 0x20) << 10) | \
            ((addr & 0x40) << 4) | ((addr & 0x80) << 10) | ((addr & 0x100) << 6) | \
            ((addr & 0x200) >> 4) | ((addr & 0x400) >> 3) | ((addr & 0x800) << 1) | \
            ((addr & 0x1000) << 4) | ((addr & 0x2000) >> 7) | ((addr & 0x4000) << 4) | \
            ((addr & 0x8000) >> 4) | ((addr & 0x10000) >> 3) | ((addr & 0x20000) >> 8) | \
            ((addr & 0x40000) >> 10) | (addr & 0xFFF80000)
    else:
        return ((addr & 0x02) << 3) | ((addr & 0x10) >> 3) | ((addr & 0x20) << 3) | \
            ((addr & 0x40) << 6) | ((addr & 0x80) >> 1) | ((addr & 0x100) << 5) | \
            ((addr & 0x200) << 2) | ((addr & 0x400) >> 1) | ((addr & 0x800) << 5) | \
            ((addr & 0x1000) >> 5) | ((addr & 0x2000) >> 8) | ((addr & 0x8000) << 2) | \
            ((addr & 0x10000) >> 6) | ((addr & 0x20000) >> 2) | (addr & 0xFFFC400D)


def determine_rom_type(buf):
    if buf.startswith(b'JP-800'):
        return 8, "JP-800"
    elif buf.startswith(b'RK-10E'):
        return 8, "RK-10E internal wave"
    elif buf.startswith(b'Roland'):
        if buf[0xC:0xF] == b'O\xB0S':
            return 8, "SR-JV80"
        elif buf[0xC:0xF] == b'O\xB0X':
            return 16, "SRX"
        else:
            raise ValueError(f"Unknown ROM type: {buf[0xC:0xF]}")
    else:
        raise ValueError(f"Invalid ROM: {buf[:6]}")


def descramble(filenames):
    # Some internal wave ROMs (e.g. RK-10E) are split across multiple same-size chips that
    # concatenate into one linear address space before descrambling - same idea as the D-50's
    # two-chip ROM_A+ROM_B. Plug-in cards are normally a single file; just pass one.
    buf = b""
    for filename in filenames:
        with open(filename, 'rb') as f:
            buf += f.read()

    outbuf = bytearray(len(buf))
    width, rom_type = determine_rom_type(buf)
    print(f"{rom_type} ROM detected.")

    if width == 16:
        for i in range(0, len(buf), 2):
            addr = descramble_addr(i, width)
            tmp = descramble_data16(int.from_bytes(buf[i:i + 2], 'little'))
            outbuf[addr:addr + 2] = tmp.to_bytes(2, 'little')
    else:
        for i in range(len(buf)):
            addr = descramble_addr(i, width)
            outbuf[addr] = descramble_data8(buf[i])

    return bytes(outbuf), width


# --- header/table parsing + DPCM decode (PythonBlue/SRJV: Extract/extract_samples.py) ---

def loop_type_to_str(loop_type_value):
    return {0x00: "forward", 0x01: "pingpong", 0x02: "noloop", 0x04: "reverse", 0x06: "reverse"} \
        .get(loop_type_value, "unknown")


def modelid_to_str(model_id):
    return {0x02: "JV80", 0x03: "JD990", 0x05: "JV1080"}.get(model_id, "unknown: " + hex(model_id))


def number_to_note(note_number):
    note_names = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
    note = note_names[(note_number - 36) % 12]
    octave = (note_number // 12) - 1
    return note + str(octave)


def read_header(block_num, file, width):
    offset = block_num * BLOCK_SIZE
    header = {}
    file.seek(offset + 0x20)
    header["card_name"] = file.read(16).decode('ascii').strip().replace("\x00", "")
    if width == 8:
        file.seek(offset + 0x53)
        header["supported_model_id"] = struct.unpack(">B", file.read(1))[0]
        header["supported_model_id_str"] = modelid_to_str(header["supported_model_id"])
        file.seek(offset + 0x40)
        header["sample_rate"] = struct.unpack(">H", file.read(2))[0] * 100
        file.seek(offset + 0x60)
        header["number_of_samples"] = struct.unpack(">H", file.read(2))[0]
        header["number_of_multisamples"] = struct.unpack(">H", file.read(2))[0]
        header["number_of_drumkits"] = struct.unpack(">H", file.read(2))[0]
        header["number_of_patches"] = struct.unpack(">H", file.read(2))[0]
        file.seek(offset + 0x80)
        header["sample_table_position"] = struct.unpack(">I", file.read(4))[0]
        header["multisample_table_position"] = struct.unpack(">I", file.read(4))[0]
        header["drumkit_table_position"] = struct.unpack(">I", file.read(4))[0]
        header["patch_table_position"] = struct.unpack(">I", file.read(4))[0]
    else:
        table_type, table_address, table_length = [], [], []
        file.seek(offset + 0x42)
        header["number_of_tables"] = struct.unpack(">H", file.read(2))[0]
        file.seek(offset + 0x80)
        for i in range(header["number_of_tables"]):
            table_type.append(struct.unpack(">H", file.read(2))[0])
            file.read(2)  # dummy
            table_address.append(struct.unpack(">I", file.read(4))[0])
            table_length.append(struct.unpack(">I", file.read(4))[0])
            file.read(4)  # dummy
        for i in range(header["number_of_tables"]):
            file.seek(table_address[i])
            if table_type[i] == 1:
                header["sample_table_position"] = table_address[i]
                header["number_of_samples"] = struct.unpack(">H", file.read(2))[0]
            elif table_type[i] == 2:
                header["multisample_table_position"] = table_address[i]
                header["number_of_multisamples"] = struct.unpack(">H", file.read(2))[0]
            elif table_type[i] == 4:
                header["patch_table_position"] = table_address[i]
                header["number_of_patches"] = struct.unpack(">H", file.read(2))[0]
            elif table_type[i] == 5:
                header["drumkit_table_position"] = table_address[i]
                header["number_of_drumkits"] = struct.unpack(">H", file.read(2))[0]
    return header


def read_multisamples_table(file, multisamples_table_pos, header, width):
    multisamples = []
    if width == 8:
        file.seek(multisamples_table_pos)
        for i in range(header["number_of_multisamples"]):
            ms = {"multisample_id": i, "multisample_name": file.read(12).decode('ascii').strip(),
                  "high_key": [], "sample_id": []}
            for _ in range(16):
                ms["high_key"].append(struct.unpack(">B", file.read(1))[0])
            for _ in range(16):
                ms["sample_id"].append(struct.unpack(">H", file.read(2))[0])
            multisamples.append(ms)
    else:
        file.seek(multisamples_table_pos + 0x0C)
        offsets, lengths, ranges = [], [], []
        for i in range(header["number_of_multisamples"]):
            offsets.append(struct.unpack(">I", file.read(4))[0])
            lengths.append(struct.unpack(">I", file.read(4))[0])
            ranges.append((lengths[i] - 16) // 4)
        for i in range(header["number_of_multisamples"]):
            file.seek(multisamples_table_pos + offsets[i])
            ms = {"multisample_id": i, "multisample_name": file.read(12).decode('ascii').strip(),
                  "high_key": [], "sample_id": []}
            file.read(4)  # dummy
            for _ in range(ranges[i]):
                ms["high_key"].append(struct.unpack(">B", file.read(1))[0])
                file.read(1)  # dummy
                ms["sample_id"].append(struct.unpack(">H", file.read(2))[0])
            multisamples.append(ms)
    return multisamples


def read_sample_table(file, sample_table_pos, header, width):
    samples = []
    if width == 8:
        file.seek(sample_table_pos)
        for i in range(header["number_of_samples"]):
            sample = {"id": i, "volume": struct.unpack(">B", file.read(1))[0],
                      "sample_start": struct.unpack(">I", b'\x00' + file.read(3))[0],
                      "loop_start": struct.unpack(">I", b'\x00' + file.read(3))[0],
                      "sample_end": struct.unpack(">I", b'\x00' + file.read(3))[0]}
            file.read(2)  # unknown
            sample["loop_type"] = struct.unpack(">B", file.read(1))[0]
            sample["loop_type_str"] = loop_type_to_str(sample["loop_type"])
            sample["root_key"] = struct.unpack(">B", file.read(1))[0]
            sample["root_key_str"] = number_to_note(sample["root_key"])
            sample["fine_tune"] = struct.unpack(">H", file.read(2))[0]
            sample["loop_fine_tune"] = struct.unpack(">H", file.read(2))[0]
            samples.append(sample)
    else:
        file.seek(sample_table_pos + 0x0C)
        for i in range(header["number_of_samples"]):
            sample = {"id": i, "volume": struct.unpack(">B", file.read(1))[0]}
            sample["loop_type"] = struct.unpack(">B", file.read(1))[0]
            sample["loop_type_str"] = loop_type_to_str(sample["loop_type"])
            sample["root_key"] = struct.unpack(">B", file.read(1))[0]
            sample["root_key_str"] = number_to_note(sample["root_key"])
            file.read(1)  # unknown1
            file.read(2)  # unknown2
            sample["fine_tune"] = struct.unpack(">H", file.read(2))[0]
            sample["loop_fine_tune"] = struct.unpack(">H", file.read(2))[0]
            sample["sample_rate"] = struct.unpack(">H", file.read(2))[0] * 100
            sample["sample_start"] = struct.unpack(">I", file.read(4))[0]
            sample["loop_start"] = struct.unpack(">I", file.read(4))[0]
            sample["sample_end"] = struct.unpack(">I", file.read(4))[0]
            samples.append(sample)
    return samples


def read_all_exponents(block_count, block_size, file):
    all_exponents = []
    for block_number in range(block_count):
        file.seek(block_number * block_size + 1024)
        all_exponents.append(file.read(31 * 1024))
    return all_exponents


def get_block_number(sample_start, block_size):
    return sample_start // block_size


def decode_dpcm(deltas, exponents, sample_start, block_of_sample):
    decoded_samples_24bit = []
    decoded_sample = 0
    num_frames = max(1, math.ceil(len(deltas) / 16))
    sample_start_offset_in_block = (sample_start - 31 * 1024 - 1024) - (block_of_sample * BLOCK_SIZE)
    # One exponent nibble per 16-byte frame. The old "offset//32 + frame//2" form silently assumed
    # the sample always starts on the LOW nibble of its first exponent byte (offset a multiple of
    # 32) - when a sample instead starts 16 bytes into that byte's pair (offset%32==16), frame 0
    # read the wrong nibble, and since decoded_sample never resets - only its clamped output does -
    # a wrong exponent early on permanently rails the rest of the sample to +-1.0. Confirmed on a
    # real ROM: every sample at offset%32==16 railed this way; every one at offset%32==0 was clean.
    start_nibble_index = sample_start_offset_in_block // 16

    for frame in range(num_frames):
        nibble_index = start_nibble_index + frame
        exp_byte = exponents[nibble_index // 2]
        exp = (exp_byte & 0x0F) if (nibble_index & 1) == 0 else ((exp_byte >> 4) & 0x0F)

        for i in range(16):
            index = frame * 16 + i
            if index >= len(deltas):
                break
            delta_byte = deltas[index]
            if delta_byte >= 128:
                delta_byte -= 256
            decoded_sample += delta_byte << exp
            clipped = max(-8388608, min(8388607, decoded_sample << 7))
            decoded_samples_24bit.append(clipped)

    return decoded_samples_24bit


# --- LA-naming glue (this script's own code, not from SRJV) ---

def sanitize_name(name):
    name = SANITIZE_RE.sub('_', name.strip())
    return name.strip('_') or "Sample"


def write_wav_24(path, pcm_data_24bit, rate):
    bytes_list = [(s % 16777216).to_bytes(3, "little") for s in pcm_data_24bit]
    data = b''.join(bytes_list)
    with open(path, "wb") as f:
        f.write(b"RIFF")
        f.write((36 + len(data)).to_bytes(4, "little"))
        f.write(b"WAVEfmt ")
        f.write((16).to_bytes(4, "little"))
        f.write((1).to_bytes(2, "little"))       # PCM
        f.write((1).to_bytes(2, "little"))       # mono
        f.write(rate.to_bytes(4, "little"))
        f.write((rate * 3).to_bytes(4, "little"))  # byte rate
        f.write((3).to_bytes(2, "little"))       # block align
        f.write((24).to_bytes(2, "little"))      # bits per sample
        f.write(b"data")
        f.write(len(data).to_bytes(4, "little"))
        f.write(data)


def loop_flag_for(loop_type):
    # forward(0x00)/pingpong(0x01) sustain via looping; noloop(0x02)/reverse(0x04/0x06) don't
    return "L" if loop_type in (0x00, 0x01) else "S"


def build_name_lookup(multisamples):
    # Raw samples have no name of their own - only multisamples do. A sample referenced by
    # more than one multisample slot keeps the first name found.
    names = {}
    for ms in multisamples:
        for sid in ms["sample_id"]:
            if sid == 65535 or sid in names:
                continue
            names[sid] = sanitize_name(ms["multisample_name"])
    return names


def main():
    parser = argparse.ArgumentParser(
        description="Extract PCM waveforms from a Roland SR-JV80/JD-990/JV-80/SRX card ROM "
                    "into LA<###><S|L>_<Name>.wav files for LAOscah.")
    parser.add_argument("rom", nargs="+",
                         help="SR-JV80/JD-990/JV-80/SRX/internal-wave ROM dump(s). Pass one file "
                              "for a plug-in card; pass multiple (in address order) if the ROM "
                              "is split across same-size chips, e.g. wa_/wb_/wc_ internal wave ROMs.")
    parser.add_argument("-o", "--output", default=None,
                         help="output directory (default: ./<card>_out next to this script)")
    args = parser.parse_args()

    descrambled, width = descramble(args.rom)
    file = io.BytesIO(descrambled)

    header = read_header(0, file, width)
    card_name = sanitize_name(header.get("card_name", "card"))
    out_dir = args.output or os.path.join(os.path.dirname(os.path.abspath(__file__)), f"{card_name}_out")
    os.makedirs(out_dir, exist_ok=True)

    block_count = len(descrambled) // BLOCK_SIZE
    all_exponents = read_all_exponents(block_count, BLOCK_SIZE, file)
    samples = read_sample_table(file, header["sample_table_position"], header, width)
    multisamples = read_multisamples_table(file, header["multisample_table_position"], header, width)
    names = build_name_lookup(multisamples)

    print(f"Card: {header.get('card_name')!r}  model={header.get('supported_model_id_str', '?')}  "
          f"samples={len(samples)}")

    for sample in samples:
        sid = sample["id"]
        name = names.get(sid, f"Sample_{sid}")
        loop_flag = loop_flag_for(sample["loop_type"])

        start = sample["sample_start"]
        aligned_start = start - (start % 16)
        true_length = sample["sample_end"] - aligned_start + 1  # real audio length, no padding
        length = true_length
        if length % 16:
            length += 16 - (length % 16)  # DPCM decode needs whole 16-byte frames
        if length <= 0:
            print(f"  skip {name} (id {sid}): bad length")
            continue

        block_of_sample = get_block_number(aligned_start, BLOCK_SIZE)
        file.seek(aligned_start)
        deltas = file.read(length)
        pcm_24bit = decode_dpcm(deltas, all_exponents[block_of_sample], aligned_start, block_of_sample)
        # Drop the padding tail (up to 15 samples) decode_dpcm had to produce to fill the last
        # 16-byte frame - not real audio (a frozen/flatlined decoder value), and including it in
        # a loop region causes an audible "dash" every cycle. See JDOscah.cpp's decodeSample().
        pcm_24bit = pcm_24bit[:true_length]

        rate = header["sample_rate"] if width == 8 else sample["sample_rate"]
        out_path = os.path.join(out_dir, f"LA{sid:03d}{loop_flag}_{name}.wav")
        write_wav_24(out_path, pcm_24bit, rate)
        print(f"  {os.path.basename(out_path)}: {len(pcm_24bit)} samples "
              f"({len(pcm_24bit)/rate*1000:.0f}ms, {rate}Hz, root={sample['root_key_str']})")

    print(f"\nWrote {len(samples)} waveforms to {out_dir}")


if __name__ == "__main__":
    main()
