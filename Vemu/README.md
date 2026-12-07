# Vemu: the VariOS on the PC

Runs our synths on the PC as they run on the unit: the **SH-4 binary that goes onto the card**, built from the
unchanged sources, on an emulated CPU, with the VariOS front panel, a MIDI port for the PC program (`../gui/`),
the PC card as a folder, and the effects chip running Roland's own effect programs.

Nothing here has been compared with the unit side by side yet. What is checked, and how, is in "Accuracy".

## Quick start

Needs: `g++`, `make`, `gcc-sh4-linux-gnu`, and the development packages of ALSA, GTK 4 and zlib.

    make -j8                 # build/vemu (make pgo: a somewhat faster build)
    build/vemu run           # the unit, switched off: click keys to hold at power-on, then POWER
    build/vemu run --on      # the same, already on (scripts)
    make -C ../gui run       # the PC program, in another terminal

`run` without a synth is the unit itself: the emulated hardware (`src/board/`) resets at 0xA0000000 and boots from its
NOR chip, `state/roland/nor.bin`, with the card image `state/roland/card.img`, `nand.img` and `eeprom.bin` beside it
(`python3 tools/mkcard.py ../ModCard state/roland/card.img` makes a card image). It starts off, as a unit with its power
switch off: the window marks the keys you click, POWER switches on with them held (special start-up modes); terminal:
`power [keys]`. `render OUT.wav` and `board` always start on; use `--hold KEYS` for the key combination.

To run one of our own synths directly, without the real boot code (the HLE machine, `src/machine.cpp`):

    make synths              # build/synths/<name>/instrument.elf for every synth
    build/vemu run modcz

## The card

**A synth's `run` writes into the card folder, as the unit writes its card**: saved patches and banks land in `../ModCard`. `./mycard sync` then treats them like files edited on the PC. Switch on "Keep card
unchanged" (Settings tab, or `--protect-card`) to send changes to `state/<name>/card` instead. Renders and tests
never write to the card.

| Unit | PC | Written to |
|---|---|---|
| `B:` PC card | `../ModCard` (Settings, or `--card DIR`) | the same folder; protected: `state/<name>/card` |
| `A:` internal flash | `../dumps/varioflash/files`, never modified | `state/<name>/flash` |

`<name>` is `unit` for a card boot, the synth's name for a direct start. Renders use `build/render-state/`.

## The window

The unit's front panel: LCD, C1-C3, VALUE (scroll to turn, press = ENTER), MENU, EXIT, CURSOR, VOLUME (push =
PREVIEW) and the LEDs; USB is lit while a program is connected to the MIDI port. The controls send the raw packets of
the unit's panel processor, so a synth handles them in its KYBD task as on hardware. The PC program uses the SysEx
remote protocol instead; each side shows what the other changes.

Below: the Panel / Settings pages, power cycle, output volume, and the CPU load the synth would have on the unit.

**Settings**: card folder, keep card unchanged, card read speed, audio output, audio buffer, effects, MIDI port name,
cycles per instruction. "Apply and power cycle" saves them to `state/settings.ini`. Command line options override
them. With `--state DIR` the saved settings are ignored and the card is protected (the tests run so).

The MIDI port exists while a synth runs, as the unit's USB does: the boot code has none, and after a power cycle it is
back after 1.5 seconds, long enough for the PC program to notice and reconnect.

Several units can run at once; the second port is named `VariOS MIDI (sim) 2`. Point the PC program at one with
`--port "VariOS MIDI (sim) 2"`.

The terminal also takes commands (`--no-window` for the terminal alone): `menu exit enter left right preview`,
`enc <steps>`, `knob <1-3> <0-127>`, `note <n> [vel]`, `off <n>`, `cc <n> <v>`, `pc <n>`, `lcd`, `load`, `power`,
`quit`.

## Offline rendering

    printf '10 90 60 100\n1378 80 60 0\n' | build/vemu render modcz out.wav

Events are `<block> <MIDI / sx / panel / key / poke / peek>` lines (1378 blocks = 1 s); `build/vemu --help` lists
them and the options. Renders are reproducible, so two builds of a synth can be compared sample by sample.
`poke` and `peek` take symbol names of the synth.

## What it needs from the research folder

Vemu's own code is all in this folder. From outside it reads (and writes only the card, above):

| Path | For |
|---|---|
| `../instruments/`, `../sdk/` | the synths (built from here, output in `build/`); `sdk/remote_proto.h` |
| `../re/vpd01.bin` | VariOS-8 1.20, required |
| `../dumps/sysdump/RAM.BIN` | effects: state of a running VariOS-8. Without it the sound is dry |
| `../ModCard`, `../dumps/varioflash/files` | card and flash contents |
| `../gui/` | tests only |

These hold Roland code and unit data. Keep them private; `state/` and `build/` may hold copies.
`../ModCard` is the card folder of the synths; the unit uses a card image.

## How it works

| Part | File |
|---|---|
| SH-4 CPU (interpreter, FPU rounding and flush-to-zero as `FPSCR` says; plus a translator to x86-64) | `src/sh4.cpp`, `src/sh4jit.cpp` |
| Memory map, firmware services, the unit's tasks and their scheduling | `src/machine.cpp` |
| Unit start (board or synth) | `src/unit.cpp` |
| Drives | `src/vfs.cpp` |
| Effects chip host port | `src/esp4.cpp`, `third_party/esp`; `tools/espdis.py` disassembles chip programs, `tools/espasm.py` assembles ours (`docs/esp-programming.md`), `build/esp_lab` measures them |
| Real-time audio and MIDI | `src/runner.cpp` |
| Window, terminal, settings | `src/window.cpp`, `src/live.cpp`, `src/settings.cpp`, `panel/` |

- Memory starts as the SDRAM dump (or the firmware image), the synth's ELF is laid over it, and the hooks of
  `sdk/hook.S` are called as the firmware calls them. The synth's code runs unmodified, hooks included.
- Firmware functions the synths use (files, LCD, MIDI queues, panel decoder, `malloc`, event posting, timers) are
  replaced by PC code at their addresses. Roland's effect routines and effects task are **not** replaced: they run
  as they are and program the emulated chip.
- Time advances in blocks of 32 frames (145,124 CPU cycles). MIDI is handled first, then render; the panel, effects
  and splash tasks get the cycles left, so render preempts them as on the unit.
- Live mode runs the effects chip on a second thread, one block (0.7 ms) behind.

## Accuracy

| Subject | State | Check |
|---|---|---|
| CPU: integer, single and double FPU | same results as the PC for 10 test programs at 5 optimisation levels | `make test-cpu` |
| Synth sound, dry | Mod-CZ, -D, -O within 1 LSB of the native PC build, -P too, -Y bit-exact (16-bit) | `make test-render` |
| Panel, LCD, remote protocol | both directions agree | `make test-sync`, `make test-window` |
| CPU load | 0.9 cycles per instruction; per-voice costs within 15 % of the figures measured on the unit (older Mod-CZ 0.5) | `make calibrate` |
| Effects: reverb, chorus, 41 multi-effects | load their own firmware program and change the sound; **never compared with the unit** | `make test-fx` |
| Effects chip memories: Roland's factory ESP4 check (PRAM, IRAM, GRAM, ERAM) and two variants | same results on the unit and in Vemu (2026-12-02); delay RAM 128 K words | `make esp-selftest`, `bare/espcheck.c` |
| Effect programs fit the emulated instruction set | all 58 VariOS-8 images | `make test-images` |
| Dry sound through the effects chip | within 1 LSB of the bypassed signal; the chip's absolute level is assumed | `docs/effects.md` |

## Known differences from the unit

- `FSCA`, `FSRRA`, `FIPR`, `FTRV` are computed exactly; the chip approximates them.
- No cache or pipeline model: the load is instructions times a constant (`--cpi`). A synth's voice limiter therefore
  cuts voices at about, not exactly, the same point.
- The card is instant. `--card-speed 1` gives the unit's 1 MB/s.
- The Roland engine is silent and there is no Roland patch loaded, so an effect set to "Keep" stays off.
- Not emulated: audio input, DIRECT and digital outputs, the DIN and "External" MIDI ports, USB drive mode, the
  flash loader, `A:` formatting.
- The effects chip is emulated from its predecessor (see `docs/effects.md`).
- `run SYNTH` runs only instruments built with `../sdk`. The unit's own firmware runs on the board (next section).

## Roland's programs on the board

`src/board/` emulates the unit's hardware (CPU peripherals, scheduler, LCD, panel processor, USB MIDI chip, PC card with
ATA, effects chip, audio) so that Roland's own programs run unchanged. Details and findings: `docs/roland-emulation.md`;
state and open items: `docs/HANDOFF-roland-board.md`.

    python3 tools/mkcard.py ../ModCard state/roland/card.img   # a FAT16 card image from the card folder
    build/vemu run [--card IMG.img] [--hold menu+exit]        # the unit, in the window (starts off; --on starts on)
    build/vemu render out.wav --hold menu+exit < events.txt   # headless, 1 s after the last event (--blocks N)
    build/vemu board --seconds 10 --fast --wav out.wav --events < events.txt    # the same, the diagnostic front end

`--events` reads stdin lines: `ms status d1 d2` (MIDI, status in hex), `sx ms F0 .. F7`, `key ms enter|left|menu|enc N`
(panel key; press and release 120 ms apart), `pk ms CMD A B C` (raw panel packet). `--no-host` runs without a USB host.
`host ms on|off` plugs or pulls the USB cable. The front panel POWER rocker is the power cycle. `leds ms` prints the five front-panel LEDs at that time; the end report
has a `LEDs` line (values as sent: 0 off, 1 on, 2 / 3 blinking) and how often each one changed.
The board's LEDs (window, `leds` terminal command, `VEMU_PRINT_LEDS=1`, the `LEDs` line after `--screenshot`) are exactly
the program's own H8 packets `97 row column value`; values 2 and 3 blink at about 2 Hz. `run SYNTH` (the HLE machine) has
no H8: there MIDI flashes on traffic, PC on SysEx, and USB is lit while a program reads the port. The board's sound level is not
calibrated (a fixed gain of 8 makes the programs audible; `VEMU_BOARD_GAIN`), and nothing here has been compared with the unit by ear or by recording.


USB disk on this PC (board mode, `run` only): whenever the program enables the unit's USB disk (OS 1.07's `VARIOS_DRV`
RAM disk, the MENU+<CURSOR+VOLUME / +ENTER boots that serve the flash or the card), the PC sees it as the real unit's
drive (0582:0032, through the kernel's vhci-hcd, no network), and the desktop mounts it; when the program lets it go or Vemu
ends, it is unplugged. `--nousbip` turns this off; `board` never plugs it in (its tests drive the disk themselves). On
start, if `/sys/devices/platform/vhci_hcd.0/attach` is not writable, Vemu runs `tools/usbip-host.sh`: it loads vhci-hcd
and gives the user's group write access, with sudo and `SUDO_PASS` from `~/.env` (until the next restart). Linux needs the
same `usb-storage` quirk `0582:0032:c` as for the unit. The serial number (EEPROM 0x20-0x26, the drive's
`VariOS-<serial>` file) is 7 random digits, made once when the EEPROM file has none. Tested 2026-12-05 with OS 1.07: mounted 5 s after start, 3 MB
copied in 2.2 s and read back identical.

Audio input (board mode): `VEMU_INPUT_WAV=FILE` plays a 16-bit 44.1 kHz WAV, looped, into the analog input (chip slots
0x11 / 0x13; `VEMU_INPUT_GAIN` scales it), and the input DMA channel then delivers the chip's slots 0x91 + 2k to the
CPU (assumed layout). With it VC-2's vocoders speak (`../docs/re/re_dsp_usage.md`). `VEMU_ESPLOG=1` logs the chip's
host transactions and register writes (`espreg`); `build/esp_lab log:FILE ...` replays such a transcript.
## Speed

The SH-4 code is translated to x86-64 blocks (`src/sh4jit.cpp`) and chained; the interpreter stays as the reference
and runs whatever the translator does not know (`VEMU_JIT=0` turns the translator off, `VEMU_JIT_STATS=1` lists
what still goes through the interpreter). On an i9-12900H the CPU runs about 1.6 billion instructions per second
against 0.2 billion for the interpreter (the unit executes at most about 220 million), so even a patch at the unit's
CPU limit runs in real time. Eight held notes of Mod-ARP: 71 % of a block on the unit's clock, 0 audio underruns in
20 s live (240 with the interpreter). With effects on, the effects chip is now the largest single cost (about 5 % of
a core). The status line counts "PC too slow" blocks and audio underruns. Use `--latency 2048` if the sound path
itself drops out.

Board mode (the unit itself): bare synths execute `pref` to two magic addresses when idle or waiting, and Vemu skips
the time (`docs/HANDOFF-optimization.md`); `tests/bench.py` runs the bare synths at about 20x real time with
`--fast` and is the exactness gate for speed work (`--save/--check`).

Requests from the PC program are answered when they arrive, between two blocks (`Machine::midiNow()`), not at the next
block: reading a synth takes about 0.05 s instead of 0.8 s. The run loop waits with `poll()` on the sound card and the
sequencer port together.

## Tests

    make test        # CPU, effect images, renders, panel/PC sync, effects, window and reboot (need xvfb, xdotool)
    make test-live   # real time with the sound card, silent
    make calibrate   # load model
    make esp-probe   # effects chip after start-up
    make esp-route   # which chip input reaches which output

## License

`third_party/esp` is GPL-3.0 (from gearmulator), so a distributed Vemu build is GPL-3.0. `third_party/asmjit` is
zlib. `panel/` is copied from `../gui/ui`.
