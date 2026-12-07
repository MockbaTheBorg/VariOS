# Proxy

The unit as a target for the PC: the file service (the PC program's file manager and card sync, `vsput`) on USB MIDI
and on the unit's own USB device "VariOS Proxy" (bulk, about 240 KB/s), and the monitor for `tools/vmon.py`.

Build (framework): `make -C bare build/proxy.BIN`, copy to `ModCard/Proxy.app`. Vemu:
`python3 bare/vemutest.py proxy`. Details: `docs/bare/framework.md`, "Proxy".

| File | What |
|---|---|
| `main.c` | Proxy 4 on the bare framework |
| `proxy.c`, `Makefile` | the old OS 1.07 build (Proxy 3), kept until it is deleted |

Drive A: (the internal flash) is not reachable from Proxy 4: it needs Roland's code.
