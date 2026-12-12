#!/usr/bin/env python3
"""txedit.py IN.state OUT.state KEY=V...: the TRITON Extreme plugin state with program settings changed"""
import json, sys
d = open(sys.argv[1], 'rb').read()
o, e = json.JSONDecoder().raw_decode(d.decode('latin1'))
want = dict(a.split('=') for a in sys.argv[3:])
seen = set()
for x in o['dsp_settings']:
    if x['key'] in want: x['value'] = int(want[x['key']]); seen.add(x['key'])
assert seen == set(want), set(want) - seen
open(sys.argv[2], 'wb').write(json.dumps(o).encode('latin1') + d[e:])
