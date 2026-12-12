#!/usr/bin/env python3
"""drystate.py KIND IN.state OUT.state: a Korg plugin state without its effects, for A/B renders against our synths
(they render dry). KIND:
  ws      WAVESTATION: the 50 RAM1 performances (offset 16, 181 bytes each) get effect type 0 (off) in both effect
          bytes (performance bytes 16 and 17: bits 0-5 type + 2, bits 6-7 kept)
  triton  TRITON Extreme: global IFX, MFX 1 and MFX 2 switched off (global_settings), and with --master also the
          program's ValveForce and master EQ gains (prog_valveforce_onoff, prog_master_eq_*_gain)
The M1 plugin's effects cannot be switched off from its state."""
import json
import sys


def ws(d):
    d = bytearray(d)
    for p in range(50):
        for b in (16, 17):
            at = 16 + 181 * p + b
            d[at] = (d[at] & 0xC0) | 2
    return bytes(d)


def triton(d, master):
    o, end = json.JSONDecoder().raw_decode(d.decode('latin1'))
    off = {'global_enable_ifx', 'global_enable_mfx1', 'global_enable_mfx2'}
    for x in o['global_settings']:
        if x['key'] in off:
            x['value'] = 0
            off.discard(x['key'])
    assert not off, off
    if master:
        for x in o['dsp_settings']:
            if x['key'] == 'prog_valveforce_onoff' or (x['key'].startswith('prog_master_eq_') and x['key'].endswith('_gain')):
                x['value'] = 0
    return json.dumps(o).encode('latin1') + d[end:]


kind, src, dst = sys.argv[1:4]
data = open(src, 'rb').read()
out = ws(data) if kind == 'ws' else triton(data, '--master' in sys.argv) if kind == 'triton' else sys.exit('KIND: ws or triton')
open(dst, 'wb').write(out)
