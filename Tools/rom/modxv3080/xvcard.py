#!/usr/bin/env python3
"""Make the bank files Mod-XV3080 loads from B:\\ROM\\XV\\, from the Roland Cloud plugins.

    xvcard.py -o RomCard/ROM/XV PLUGIN.vst3 [PLUGIN.vst3 ...]

Give the XV-5080, JV-1080 or SRX plugins (the .vst3 in "Program Files/Roland/<name>/"). Each gives one file, with
the patches and rhythm sets the plugin lists: its Koa banks, Patch/PR-*.bin next to the .vst3, in their order
(empty slots left out):
    XV-5080   "XV-5080.bin": the XV-3080 internal waves with the plugin's patches and rhythm sets (its PR-A to PR-D are
              the JV-1080's patches, as on the XV-5080)
    JV-1080   "JV-1080.bin", no waves of its own: patches and rhythm sets for the internal waves
    SRX       "SRX <card>.bin": the card's waves (resource SRX, and SRX2 on Dance Trax), its patches and rhythm sets
Every plugin carries the XV-3080 internal waves (resource INTERNALA, the same image in all of them): without the
XV-5080 plugin among the inputs, and no "XV-5080.bin" in the output yet, it is made from the first plugin, with
the waves only (the synth then leaves it out of its bank list).

File layout, little endian:
    header   60 bytes: "XVC1", u16 multisamples, samples, patches, sample rate / 100, patch size, rhythm sets,
             wave group type, wave group id, name[16], u32 offset of multisample table, sample table, patch table,
             audio; u8 second wave group type, id (0 = none), u16 multisample its wave 1 is; u32 offset of the
             rhythm table (0 = none)
    multi    name[12], u16 zones, then per zone u8 high key, u8 0, u16 sample (0xFFFF = none); zones by high key
    sample   24 bytes: u32 start, loop start, end (inclusive), as file audio addresses; u8 loop type, root key,
             volume, 0; u16 fine tune, loop fine tune (1024 = in tune), sample rate / 100 (each sample has its own), 0
    patch    struct xv_patch (xvpatch.h, made by xvparams.py), patches and rhythm sets in the plugin's order. A
             rhythm set's entry has its name, level and effects, and no tones on.
    audio    the plain (descrambled) images, one after the other: 1 MB blocks with their exponent tables and DPCM,
             as for Mod-JV80. A file without waves has no multisamples, samples or audio.
    rhythm   per rhythm set: u16 its number in the patch table, u16 key size, then 88 struct xv_rkey (keys 21..108):
             the key's own parameters and its four wave layers as tones (xvkoa.py makes them)

A tone names its wave as the XV-5080 does, by wave group (type, id) and number: type 0 = the XV-3080 internal waves
(multisample number - 1 of XV-5080.bin), type 1 or 2 = an SRX card with the plugin's id (31 Orchestra .. 41
Electric Piano; Dance Trax: 1/33 its SRX resource, 2/34 its SRX2), multisample number - 1 of that group in the
card's file. The output holds Roland data: keep it private.
"""
import argparse
import collections
import glob
import os
import struct
import sys

import xvkoa
import xvparams
import xvplugin

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'modjv80'))
import cardextract  # noqa: E402

HEADER = struct.Struct('<4s8H16s4IBBHI')
SAMPLE = struct.Struct('<3I4B4H')
BLOCK = 1 << 20
NAMES = {'SRX ELECTRIC PIANO': 'SRX Electric Pno'}
INTERNAL = 'XV-5080'                    # the file with the internal waves, first in the synth's bank list


def check_sample(s, size):
    start, loop, end = s['sample_start'], s['loop_start'], s['sample_end']
    low = min(start, loop)
    if not (low <= end < size and start <= end and low // BLOCK == end // BLOCK and low % BLOCK >= 0x8000):
        raise ValueError(f'bad sample addresses {start:#x} {loop:#x} {end:#x}')
    return start, loop, end


def build(groups, patches, rhythm, name, rate):
    """groups: up to two (type, id, plain image, samples, multisamples); none for a file of patches only"""
    multi, table, audio = bytearray(), bytearray(), bytearray()
    first, nsample, nmulti = [], 0, 0
    for gtype, gid, plain, samples, multis in groups:
        first.append(nmulti)
        for m in multis:
            zones = sorted((k, s) for k, s in zip(m['high_key'], m['sample_id']) if s != 0xFFFF)
            if any(s >= len(samples) for _, s in zones):
                raise ValueError(f"multisample {m['multisample_name']!r}: sample number beyond the table")
            multi += m['multisample_name'].encode('ascii', 'replace')[:12].ljust(12, b' ')
            multi += struct.pack('<H', len(zones))
            for k, s in zones:
                multi += struct.pack('<BBH', k, 0, s + nsample)
        for s in samples:
            addr = [a + len(audio) for a in check_sample(s, len(plain))]
            table += SAMPLE.pack(*addr, s['loop_type'], s['root_key'], s['volume'], 0, s['fine_tune'],
                                 s['loop_fine_tune'], (s.get('sample_rate') or rate) // 100, 0)
        nsample += len(samples)
        nmulti += len(multis)
        audio += plain
    multi_at = HEADER.size
    sample_at = multi_at + len(multi)
    patch_at = sample_at + len(table)
    packed = b''.join(patches)
    audio_at = (patch_at + len(packed) + 3) & ~3
    g = [(t, i) for t, i, *_ in groups] + [(0, 0)] * 2
    rhythm_at = (audio_at + len(audio) + 3) & ~3 if rhythm else 0
    head = HEADER.pack(b'XVC1', nmulti, nsample, len(patches), rate // 100, xvparams.PATCH_SIZE, len(rhythm),
                       g[0][0], g[0][1], name.encode('ascii', 'replace')[:16], multi_at, sample_at, patch_at, audio_at,
                       g[1][0], g[1][1], first[1] if len(first) > 1 else 0, rhythm_at)
    body = head + bytes(multi) + bytes(table) + packed
    body += bytes(audio_at - len(body)) + bytes(audio)
    if rhythm:
        body += bytes(rhythm_at - len(body))
        for n, keys in rhythm:
            assert len(keys) == xvparams.RKEY_KEYS * xvparams.RKEY_SIZE
            body += struct.pack('<HH', n, xvparams.RKEY_SIZE) + keys
    return body


def tables(label, plain, width):
    """(samples, multisamples, rate) of a wave resource"""
    if label in cardextract.EXTERNAL_TABLES:
        h, samples, multis = cardextract.EXTERNAL_TABLES[label]
    else:
        f = cardextract.io.BytesIO(plain)
        h = cardextract.read_header(0, f, width)
        samples = cardextract.read_sample_table(f, h['sample_table_position'], h, width)
        multis = cardextract.read_multisamples_table(f, h['multisample_table_position'], h, width)
    return samples, multis, h.get('sample_rate') or 44100


def koa_patches(plugin, dec):
    """(model, patches as struct xv_patch, rhythm sets as (patch number, 88 struct xv_rkey)) of the plugin's Koa
    banks, in the order the plugin lists them"""
    files = sorted(glob.glob(os.path.join(os.path.dirname(plugin), 'Patch', '*.bin')))
    if not files:
        raise SystemExit(f'{plugin}: no Patch/*.bin banks next to it')
    model, patches, rhythm = None, [], []
    for f in files:
        m, recs = xvkoa.records(f)
        model = model or m
        for r in recs:
            if xvkoa.is_empty(r):
                continue
            if xvkoa.is_rhythm(r):
                patch, keys = dec.rhythm(r)
                rhythm.append((len(patches), keys))
                patches.append(patch)
            else:
                patches.append(dec.patch(r))
    return model, patches, rhythm


def card_groups(patches, rhythm):
    """the (type, id) of the card waves the patches and rhythm sets use, by type: {1: id, 2: id}"""
    count = collections.Counter()
    tones = [p[TONE_AT + TONE_SIZE * t:] for p in patches for t in range(4)]
    tones += [keys[k * xvparams.RKEY_SIZE + xvparams.RKEY_HEAD_SIZE + TONE_SIZE * t:]
              for n, keys in rhythm for k in range(xvparams.RKEY_KEYS) for t in range(4)
              if keys[k * xvparams.RKEY_SIZE + RK_SWITCH + t]]
    for tone in tones:
        gt, gid = tone[WG_TYPE], tone[WG_ID]
        if gt:
            count[(gt, gid)] += 1
    out = {}
    for (gt, gid), n in count.most_common():
        out.setdefault(gt, gid)
    return out


def field_offsets():
    """offsets in struct xv_patch: first tone, tone size, and in a tone: wave group type and id"""
    at = 12
    for sname, member, fields, base in xvparams.GROUPS:
        layout, size = xvparams.LAYOUTS[sname]
        if sname == 'xv_tone':
            pos, off = 0, {}
            for n, ds, wide, arr in layout:
                off[n] = pos
                pos += len(ds) * (2 if wide else 1)
            return at, size, off['wave_group_type'], off['wave_group_id']
        at += size * (len(base) if isinstance(base, tuple) else 1)


TONE_AT, TONE_SIZE, WG_TYPE, WG_ID = field_offsets()
RK_SWITCH = xvparams.RKEY_HEAD.index(('wave_switch', 4))          # the head fields before it have one byte


def write(outdir, name, data, what):
    with open(os.path.join(outdir, name + '.bin'), 'wb') as f:
        f.write(data)
    print(f'{name}.bin: {len(data) / BLOCK:.1f} MB, {what}')


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('plugins', nargs='+', help='XV-5080, JV-1080 or SRX Roland Cloud plugins (.vst3)')
    ap.add_argument('-o', '--output', required=True)
    a = ap.parse_args()
    os.makedirs(a.output, exist_ok=True)
    have_xv = any(xvkoa.records(f)[0] == 'XV5080'
                  for p in a.plugins for f in glob.glob(os.path.join(os.path.dirname(p), 'Patch', '*.bin'))[:1])
    for plugin in a.plugins:
        rdata, _ = xvplugin.pe_rdata(plugin)
        doff = xvplugin.scan(rdata)[1]
        if doff is None:
            raise SystemExit(f'{plugin}: no descriptor table')
        dec = xvkoa.Decoder(xvparams.Descriptors(rdata, doff))
        model, patches, rhythm = koa_patches(plugin, dec)
        what = f'{len(patches) - len(rhythm)} patches' + (f', {len(rhythm)} rhythm sets' if rhythm else '')
        srcs = {label: (plain, width) for label, plain, width, kind in cardextract.load_sources(plugin)}
        int_file = os.path.join(a.output, INTERNAL + '.bin')
        if model == 'XV5080' or (not have_xv and not os.path.exists(int_file)):
            plain, width = srcs['INTERNALA']
            samples, multis, rate = tables('INTERNALA', plain, width)
            own = model == 'XV5080'
            write(a.output, INTERNAL, build([(0, 0, plain, samples, multis)], patches if own else [],
                                            rhythm if own else [], INTERNAL, rate),
                  (what if own else 'waves only') + f', {len(multis)} multisamples')
            if own:
                continue
        if model == 'JV1080':
            write(a.output, 'JV-1080', build([], patches, rhythm, 'JV-1080', 44100), what + ', internal waves')
            continue
        ids = card_groups(patches, rhythm)
        groups = []
        for label, gt in (('SRX', 1), ('SRX2', 2)):
            if label in srcs:
                if gt not in ids:
                    raise SystemExit(f'{plugin}: no patch uses the waves of its {label} resource')
                samples, multis, rate = tables(label, *srcs[label])
                groups.append((gt, ids[gt], srcs[label][0], samples, multis))
        if not groups:
            raise SystemExit(f'{plugin}: no SRX wave resource')
        folder = os.path.basename(os.path.dirname(os.path.abspath(plugin)))
        name = NAMES.get(folder, folder.title().replace('Srx ', 'SRX '))[:16]
        write(a.output, name, build(groups, patches, rhythm, name, rate),
              what + ', ' + ' + '.join(f'{len(g[4])} multisamples (group {g[0]}/{g[1]})' for g in groups))
    return 0


if __name__ == '__main__':
    sys.exit(main())
