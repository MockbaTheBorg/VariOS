# USBAudio

The unit as a USB sound card: 44.1 kHz stereo 16-bit playback and capture on the unit's second USB chip (M66291),
while USB MIDI (M38K2) carries the PC program as for every synth. The PC's stream plays through the standard effects
block, so the multi-effect, reverb and chorus all work on it.

Build: `make -C bare build/usbaudio.BIN` (copy to `ModCard/USBAudio.app`). PC test: `make test`. Simulator for the PC
program: `make sim`. Vemu: `python3 bare/vemutest.py usbaudio`.

| File | What |
|---|---|
| `engine.c` | render: polls the chip (`bare/uac.c`), routes the stream to the multi-effect or the main out and to the sends |
| `menu.c` | parameters, pages, the USB screen, settings file, remote protocol |
| `usbaudio.h` | parameter numbers |
| `test/` | PC test and a stand-in for the driver |
| `usbaudio.c`, `live.ld`, the Makefile's top rules | the old OS 1.07 build, kept until it is deleted |

Every start: parametric EQ on and flat, reverb and chorus off, Bypass off. The effects are not saved; the stream level
and the knob mode are (`B:\USBAUDIO.cfg`).

Front panel:

- EQ page (first): C1, C2, C3 = low, mid, high gain, in dB.
- USB page: the host's state (No host, Enumerating, Ready, Playing, Recording, Play+Rec, Suspended), frames buffered,
  underruns, BYP while bypassed. ENTER switches Bypass.
- STREAM page: level (100 = int16 full scale at -6 dBFS; the value is squared), Bypass, multi-effect type.
- The seven effects pages of every synth.
- Menu: Knob mode, Reset settings, Factory reset, Reset unit, Load (CPU of the render; voices are always 0), About.

PC program: look `gui/looks/usbaudio.json` (Panel: equaliser and stream; Effects: reverb, chorus, multi-effect).

Not in this build: the OS 1.07 build's monitor and file service on USB bulk (use Proxy for files). Capture records
silence: nothing else plays, and the rear input is not in the bus.
