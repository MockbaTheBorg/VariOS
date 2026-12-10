# Proxy

The unit as a target for the PC: the file service (the PC program's file manager and card sync, `vsput`) on USB MIDI
and on the unit's own USB device "VariOS Proxy" (bulk, about 240 KB/s), and the monitor for a monitor on the PC.

Build: `make -C ../../SDK proxy`.

| File | What |
|---|---|
| `main.c` | Proxy 4 on the bare framework |
| `proxy.c`, `Makefile` | the old OS 1.07 build (Proxy 3), kept until it is deleted |

Drive A: (the internal flash) is reachable through the runtime's own flash driver (`SDK/nand.c`: the SmartMedia-type
chip and the block translation Roland's code uses), read-only until the PC unlocks it (`VSF_INTERNAL`). Tested in Vemu
only so far.
