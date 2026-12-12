#!/usr/bin/env python3
"""The XV-3080 patch parameters: where each one sits in the Roland Cloud plugins' 664-byte patch records, and the
C layout Mod-XV3080 keeps them in (xvpatch.h).

    xvparams.py --header > Synths/modxv3080/xvpatch.h

The plugins describe every record field with a 12-byte descriptor (start byte, bit width, bit position,
subtrahend, default, min, max; see srxpatch.py). The descriptor numbers follow the XV-5080 SysEx address map one
for one, so each parameter here has its XV-5080 name. Values are kept raw, as the XV-5080 SysEx sends them
(coarse tune 64 = 0, pan 64 = centre, ...): the descriptor's subtrahend is not applied.

A record holds one patch: common (descriptors 606..687), MFX (688..833), chorus (834..918), reverb (919..1002),
tone mix table (1003..1044) and four tones (1045..1199, the same descriptors for each tone, at another place).
"""
import struct
import sys

# block bases in the record, in bytes
BASE_COMMON, BASE_MFX, BASE_CHORUS, BASE_REVERB, BASE_TMT = 0, 56, 134, 176, 218
TONE_BASES = (250, 349, 448, 547)
RECORD = 664


def _seq(first, n, step=1):
    return [first + i * step for i in range(n)]


# (C name, descriptor or list of descriptors, 16 bit)
COMMON = [
    ('tempo', 638, True),
    ('category', 618, False),
    ('level', 620, False), ('pan', 621, False), ('priority', 622, False),
    ('coarse', 623, False), ('fine', 624, False), ('octave', 625, False), ('stretch', 626, False),
    ('analog_feel', 627, False), ('mono_poly', 628, False), ('legato_switch', 629, False),
    ('legato_retrigger', 630, False), ('porta_switch', 631, False), ('porta_mode', 632, False),
    ('porta_type', 633, False), ('porta_start', 634, False), ('porta_time', 635, False),
    ('cutoff_offset', 640, False), ('resonance_offset', 641, False), ('attack_offset', 642, False),
    ('release_offset', 643, False), ('velocity_offset', 644, False), ('output_assign', 645, False),
    ('tmt_control_switch', 646, False), ('bend_up', 647, False), ('bend_down', 648, False),
    # matrix control 1..4: source, then four destination / sense pairs
    ('ctrl_source', _seq(649, 4, 9), False),
    ('ctrl_dest', [649 + 9 * k + 1 + 2 * j for k in range(4) for j in range(4)], False),
    ('ctrl_sens', [649 + 9 * k + 2 + 2 * j for k in range(4) for j in range(4)], False),
]

MFX = [
    ('param', _seq(708, 32, 4), True),          # 12768..52768 = -20000..+20000
    ('type', 688, False), ('dry', 689, False), ('chorus_send', 690, False), ('reverb_send', 691, False),
    ('output_assign', 692, False),
    ('ctrl_source', _seq(693, 4, 2), False), ('ctrl_sens', _seq(694, 4, 2), False),
    ('ctrl_assign', _seq(701, 4), False),
]

CHORUS = [
    ('param', _seq(841, 20, 4), True),
    ('type', 834, False), ('level', 835, False), ('output_assign', 836, False), ('output_select', 837, False),
]

REVERB = [
    ('param', _seq(925, 20, 4), True),
    ('type', 919, False), ('level', 920, False), ('output_assign', 921, False),
]

TMT = [
    ('structure12', 1003, False), ('booster12', 1004, False), ('structure34', 1005, False),
    ('booster34', 1006, False), ('velocity_control', 1007, False),
    ('tone_switch', _seq(1008, 4, 9), False),
    ('key_lo', _seq(1009, 4, 9), False), ('key_hi', _seq(1010, 4, 9), False),
    ('key_fade_lo', _seq(1011, 4, 9), False), ('key_fade_hi', _seq(1012, 4, 9), False),
    ('vel_lo', _seq(1013, 4, 9), False), ('vel_hi', _seq(1014, 4, 9), False),
    ('vel_fade_lo', _seq(1015, 4, 9), False), ('vel_fade_hi', _seq(1016, 4, 9), False),
]


def _lfo(first):
    return [('waveform', first), ('rate', first + 2), ('offset', first + 3), ('rate_detune', first + 4),
            ('delay', first + 5), ('delay_keyfollow', first + 6), ('fade_mode', first + 7),
            ('fade_time', first + 8), ('key_trigger', first + 9), ('pitch', first + 10), ('tvf', first + 11),
            ('tva', first + 12), ('pan', first + 13)]


TONE = [
    ('wave_group_id', 1088, True), ('wave_l', 1092, True), ('wave_r', 1096, True),
    ('level', 1045, False), ('coarse', 1046, False), ('fine', 1047, False), ('random_pitch', 1048, False),
    ('pan', 1049, False), ('pan_keyfollow', 1050, False), ('random_pan', 1051, False), ('alt_pan', 1052, False),
    ('env_mode', 1053, False), ('delay_mode', 1054, False), ('delay_time', 1056, False),
    ('dry_send', 1057, False), ('chorus_send_mfx', 1058, False), ('reverb_send_mfx', 1059, False),
    ('chorus_send', 1060, False), ('reverb_send', 1061, False), ('output_assign', 1062, False),
    ('rx_bender', 1063, False), ('rx_expression', 1064, False), ('rx_hold', 1065, False),
    ('rx_pan_mode', 1066, False), ('redamper', 1067, False),
    ('ctrl_switch', _seq(1068, 16), False),     # matrix control k, destination j at [k * 4 + j]
    ('wave_group_type', 1084, False), ('wave_gain', 1097, False), ('fxm_switch', 1098, False),
    ('fxm_color', 1099, False), ('fxm_depth', 1100, False), ('tempo_sync', 1101, False),
    ('pitch_keyfollow', 1102, False),
    ('penv_depth', 1103, False), ('penv_velocity', 1104, False), ('penv_t1_velocity', 1105, False),
    ('penv_t4_velocity', 1106, False), ('penv_time_keyfollow', 1107, False),
    ('penv_time', _seq(1108, 4), False), ('penv_level', _seq(1112, 5), False),
    ('tvf_type', 1117, False), ('cutoff', 1118, False), ('cutoff_keyfollow', 1119, False),
    ('cutoff_vel_curve', 1120, False), ('cutoff_velocity', 1121, False), ('resonance', 1122, False),
    ('resonance_velocity', 1123, False), ('fenv_depth', 1124, False), ('fenv_vel_curve', 1125, False),
    ('fenv_velocity', 1126, False), ('fenv_t1_velocity', 1127, False), ('fenv_t4_velocity', 1128, False),
    ('fenv_time_keyfollow', 1129, False), ('fenv_time', _seq(1130, 4), False),
    ('fenv_level', _seq(1134, 5), False),
    ('bias_level', 1139, False), ('bias_position', 1140, False), ('bias_direction', 1141, False),
    ('tva_vel_curve', 1142, False), ('tva_velocity', 1143, False), ('aenv_t1_velocity', 1144, False),
    ('aenv_t4_velocity', 1145, False), ('aenv_time_keyfollow', 1146, False),
    ('aenv_time', _seq(1147, 4), False), ('aenv_level', _seq(1151, 3), False),
] + [('lfo1_' + n, d, False) for n, d in _lfo(1154)] + [('lfo2_' + n, d, False) for n, d in _lfo(1168)] + [
    ('lfo_step_type', 1182, False), ('lfo_step', _seq(1183, 16), False),
]

# A rhythm set key (XV-5080 rhythm tone, descriptors 1577..1771): the key's own parameters, four wave layers
# (arrays of 4, 29 descriptors apart), envelopes and filter. The key's name (1577..1588) is not kept.
RKEY_FIRST, RKEY_KEYS = 1577, 88


def _layers(first):
    return _seq(first, 4, 29)


RKEY = [
    ('wave_group_id', _layers(1615), True), ('wave_l', _layers(1619), True), ('wave_r', _layers(1623), True),
    ('assign_type', 1589, False), ('mute_group', 1590, False), ('level', 1591, False), ('coarse', 1592, False),
    ('fine', 1593, False), ('random_pitch', 1594, False), ('pan', 1595, False), ('random_pan', 1596, False),
    ('alt_pan', 1597, False), ('env_mode', 1598, False), ('dry_send', 1599, False),
    ('chorus_send_mfx', 1600, False), ('reverb_send_mfx', 1601, False), ('chorus_send', 1602, False),
    ('reverb_send', 1603, False), ('output_assign', 1604, False), ('bend_range', 1605, False),
    ('rx_expression', 1606, False), ('rx_hold', 1607, False), ('rx_pan_mode', 1608, False),
    ('velocity_control', 1609, False),
    ('wave_switch', _layers(1610), False), ('wave_group_type', _layers(1611), False),
    ('wave_gain', _layers(1624), False), ('fxm_switch', _layers(1625), False), ('fxm_color', _layers(1626), False),
    ('fxm_depth', _layers(1627), False), ('tempo_sync', _layers(1628), False), ('wave_coarse', _layers(1629), False),
    ('wave_fine', _layers(1630), False), ('wave_pan', _layers(1631), False),
    ('wave_random_pan', _layers(1632), False), ('wave_alt_pan', _layers(1633), False),
    ('wave_level', _layers(1634), False), ('vel_lo', _layers(1635), False), ('vel_hi', _layers(1636), False),
    ('vel_fade_lo', _layers(1637), False), ('vel_fade_hi', _layers(1638), False),
    ('penv_depth', 1726, False), ('penv_velocity', 1727, False), ('penv_t1_velocity', 1728, False),
    ('penv_t4_velocity', 1729, False), ('penv_time', _seq(1730, 4), False), ('penv_level', _seq(1734, 5), False),
    ('tvf_type', 1739, False), ('cutoff', 1740, False), ('cutoff_vel_curve', 1741, False),
    ('cutoff_velocity', 1742, False), ('resonance', 1743, False), ('resonance_velocity', 1744, False),
    ('fenv_depth', 1745, False), ('fenv_vel_curve', 1746, False), ('fenv_velocity', 1747, False),
    ('fenv_t1_velocity', 1748, False), ('fenv_t4_velocity', 1749, False), ('fenv_time', _seq(1750, 4), False),
    ('fenv_level', _seq(1754, 5), False),
    ('tva_vel_curve', 1759, False), ('tva_velocity', 1760, False), ('aenv_t1_velocity', 1761, False),
    ('aenv_t4_velocity', 1762, False), ('aenv_time', _seq(1763, 4), False), ('aenv_level', _seq(1767, 3), False),
    ('one_shot', 1770, False), ('relative_level', 1771, False),
]

# (struct name, C member, fields, record base(s))
GROUPS = [
    ('xv_common', 'c', COMMON, BASE_COMMON),
    ('xv_mfx', 'mfx', MFX, BASE_MFX),
    ('xv_chorus', 'chorus', CHORUS, BASE_CHORUS),
    ('xv_reverb', 'reverb', REVERB, BASE_REVERB),
    ('xv_tmt', 'tmt', TMT, BASE_TMT),
    ('xv_tone', 't', TONE, TONE_BASES),
]


def _layout(fields):
    """u16 fields first, then the bytes, padded to an even size: [(name, descs, wide)], size"""
    out, size = [], 0
    for wide in (True, False):
        for name, d, w in fields:
            if w != wide:
                continue
            descs = d if isinstance(d, list) else [d]
            out.append((name, descs, w, isinstance(d, list)))
            size += len(descs) * (2 if w else 1)
    return out, size + (size & 1)


LAYOUTS = {g[0]: _layout(g[2]) for g in GROUPS}
LAYOUTS['rkey_raw'] = _layout(RKEY)
# a key as the bank file holds it (struct xv_rkey): what the key decides itself, then its four layers as tones
RKEY_HEAD = ['assign_type', 'mute_group', 'level', 'velocity_control', 'one_shot', 'relative_level',
             ('wave_switch', 4), ('vel_lo', 4), ('vel_hi', 4), ('vel_fade_lo', 4), ('vel_fade_hi', 4)]
RKEY_HEAD_SIZE = sum(f[1] if isinstance(f, tuple) else 1 for f in RKEY_HEAD)
RKEY_SIZE = RKEY_HEAD_SIZE + 4 * LAYOUTS['xv_tone'][1]
PATCH_SIZE = 12 + sum(LAYOUTS[g[0]][1] * (len(g[3]) if isinstance(g[3], tuple) else 1) for g in GROUPS)


class Descriptors:
    """the plugin's record descriptor table (12-byte entries) read from its .rdata"""

    def __init__(self, rdata, offset, count=1818):
        self.t = rdata[offset:offset + 12 * count]

    def entry(self, i):
        return struct.unpack_from('<HbBHHHH', self.t, 12 * i)

    def raw(self, block, i):
        """the parameter's raw value (no subtrahend), the default when it lies outside its range"""
        st, w, bp, sub, df, mn, mx = self.entry(i)
        aw = -w if w < 0 else w
        if aw == 0 or aw > 16:
            return 0
        total, v, pos = aw + bp, 0, st
        while total > 0:
            v = v << 8 | block[pos]
            pos += 1
            total -= 8
        v = v >> ((pos - st) * 8 - aw - bp) & ((1 << aw) - 1)
        if mn != mx and not mn <= v <= mx:
            v = df
        return v


def decode(rec, desc):
    """664-byte record -> {'name': str, 'c': {...}, 'mfx': {...}, ..., 't': [{...} x4]}"""
    p = {'name': ''.join(chr(desc.raw(rec, d)) for d in range(606, 618)).rstrip()}
    for sname, member, fields, base in GROUPS:
        def one(b):
            block = rec[b:]
            return {n: [desc.raw(block, d) for d in ds] if arr else desc.raw(block, ds[0])
                    for n, ds, w, arr in LAYOUTS[sname][0]}
        p[member] = [one(b) for b in base] if isinstance(base, tuple) else one(base)
    return p


def _pack_group(sname, vals):
    out = bytearray()
    for n, ds, w, arr in LAYOUTS[sname][0]:
        vs = vals[n] if arr else [vals[n]]
        out += struct.pack(f'<{len(vs)}{"H" if w else "B"}', *[v & (0xFFFF if w else 0xFF) for v in vs])
    if len(out) & 1:
        out.append(0)
    return bytes(out)


def pack(p):
    """patch dict -> struct xv_patch bytes"""
    out = p['name'].encode('ascii', 'replace')[:12].ljust(12, b' ')
    for sname, member, fields, base in GROUPS:
        if isinstance(base, tuple):
            out += b''.join(_pack_group(sname, t) for t in p[member])
        else:
            out += _pack_group(sname, p[member])
    assert len(out) == PATCH_SIZE
    return out


def header():
    lines = ['/* Generated by Tools/rom/modxv3080/xvparams.py --header: do not edit. One member per XV-3080 patch',
             ' * parameter, raw as the XV-5080 SysEx sends it (64 = centre of the signed ones). */',
             '#ifndef XVPATCH_H', '#define XVPATCH_H', '#include <stdint.h>', '']
    for sname, member, fields, base in GROUPS:
        layout, size = LAYOUTS[sname]
        lines.append(f'struct {sname} {{')
        used = 0
        for n, ds, w, arr in layout:
            typ = 'uint16_t' if w else 'uint8_t'
            lines.append(f'    {typ} {n}{f"[{len(ds)}]" if arr else ""};')
            used += len(ds) * (2 if w else 1)
        if used < size:
            lines.append('    uint8_t spare;')
        lines += ['};', f'#define XV_{sname[3:].upper()}_SIZE {size}', '']
    lines += ['struct xv_patch {', '    char name[12];']
    for sname, member, fields, base in GROUPS:
        lines.append(f'    struct {sname} {member}{"[4]" if isinstance(base, tuple) else ""};')
    lines += ['};', f'#define XV_PATCH_SIZE {PATCH_SIZE}', '']
    lines += ['/* one key of a rhythm set (an XV-5080 rhythm tone): its own parameters, then its four wave layers, each as',
              ' * a tone of fixed pitch (the extractor fills in what a rhythm tone does not have) */', 'struct xv_rkey {']
    for f in RKEY_HEAD:
        lines.append(f'    uint8_t {f[0]}[{f[1]}];' if isinstance(f, tuple) else f'    uint8_t {f};')
    assert RKEY_HEAD_SIZE % 2 == 0
    lines += ['    struct xv_tone t[4];', '};', f'#define XV_RKEY_SIZE {RKEY_SIZE}',
              f'#define XV_RKEYS {RKEY_KEYS}            /* keys of a rhythm set: notes 21..108 */', '', '#endif']
    return '\n'.join(lines) + '\n'


if __name__ == '__main__':
    if sys.argv[1:] == ['--header']:
        sys.stdout.write(header())
    else:
        sys.exit(__doc__)
