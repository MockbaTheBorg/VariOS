# Vemu: the VariOS on the PC

Runs the VariOS on the PC: the emulated hardware boots from its flash chips, as they leave the factory, and a card image, and runs the
**SH-4 binaries that go onto the card**, with the front panel, a MIDI port for the PC program (`../GUI/`) and the
effects chip running Roland's own effect programs.

Nothing here has been compared with the unit side by side yet. What is checked, and how, is in "Accuracy".

## Quick start

Needs: `g++`, `make`, and the development packages of ALSA, GTK 4 and zlib. The first build fetches the third-party
code (`../Tools/fetch-deps`).

    make -j8                 # build/vemu
    ../Tools/setup-varios    # once: the unit's flash chips into ~/.varios (../Roland/README.md)
    ../Tools/newcard         # the card image, from ../ModCard and ../RomCard
    build/vemu run           # the unit, switched off: click keys to hold at power-on, then POWER
    build/vemu run --on      # the same, already on (scripts)
    make -C ../GUI run       # the PC program, in another terminal

`run` is the unit itself: the emulated hardware (`src/board/`) resets at 0xA0000000 and boots from its NOR chip. It
starts off, as a unit with its power switch off: the window marks the keys you click, POWER switches on with them held
(special start-up modes); terminal: `power [keys]`. `render OUT.wav` and `board` always start on; use `--hold KEYS` for
the key combination.

`run SYNTH` starts one synth directly, without the real boot code (the HLE machine, `src/machine.cpp`): quick to try a
change, with the synth's files read from your card image.

    make synths              # build/synths/<name>/instrument.elf, from the sources the unit's programs are built from
    build/vemu run modcz

It needs VariOS-8 1.20 and, for effects, an image of its memory; `Tools/setup-varios` makes both from Roland's update.

## Your files: `~/.varios`

`VARIOS_HOME` replaces the folder. The PC program and the card tools use it too.

| File | What | Made by |
|---|---|---|
| `card.img` | the PC card | `Tools/newcard`; Vemu writes into it as the unit writes its card |
| `nor.bin`, `nand.img` | the unit's flash chips | `Tools/setup-varios`; Vemu writes into them |
| | `run SYNTH` uses `nand.img` as `A:`, the internal flash, written in place as the card is (empty and formatted as it leaves the factory) | |
| `eeprom.bin` | the unit's settings memory | Vemu |
| `ram.bin` | memory of a running VariOS-8 (`run SYNTH`, effects) | `Tools/setup-varios` |
| `vpd01.bin` | VariOS-8 1.20, unpacked (`run SYNTH`) | `Tools/setup-varios` |
| `vemu.ini` | Vemu's settings | Vemu |
| `state/<name>/` | what a `run SYNTH --state` or protected-card run changed | Vemu |

## The card

What the emulated unit saves stays in `card.img`; `Tools/newcard` keeps it when it updates the image. A program holds
the image locked while it runs, so quit Vemu before using the card tools on it.

With `run SYNTH`, "Keep card unchanged" (Settings tab, or `--protect-card`) drops the changes at the end, and
`--card DIR` uses a folder instead of an image. Renders never change the card.

## The window

The unit's front panel: LCD, C1-C3, VALUE (scroll to turn, press = ENTER), MENU, EXIT, CURSOR, VOLUME (push =
PREVIEW) and the LEDs; USB is lit while a program is connected to the MIDI port. The controls send the raw packets of
the unit's panel processor, so a synth handles them in its KYBD task as on hardware. The PC program uses the SysEx
remote protocol instead; each side shows what the other changes.

Below: the Panel / Settings pages, power cycle, output volume, and the CPU load the synth would have on the unit.

**Settings**: card image, keep card unchanged, card read speed, audio output, audio buffer, effects, MIDI port name,
cycles per instruction. "Apply and power cycle" saves them to `~/.varios/vemu.ini`. Command line options override
them. With `--state DIR` the saved settings are ignored and the card is protected.

The MIDI port exists while a synth runs, as the unit's USB does: the boot code has none, and after a power cycle it is
back after 1.5 seconds, long enough for the PC program to notice and reconnect.

Several units can run at once; the second port is named `VariOS MIDI (sim) 2`. Point the PC program at one with
`--port "VariOS MIDI (sim) 2"`.

The terminal also takes commands (`--no-window` for the terminal alone): `menu exit enter left right preview`,
`enc <steps>`, `knob <1-3> <0-127>`, `note <n> [vel]`, `off <n>`, `cc <n> <v>`, `pc <n>`, `lcd`, `load`, `power`,
`quit`.

## Offline rendering

    printf '10 90 60 100\n1378 80 60 0\n' | build/vemu render program.elf out.wav

Events are `<block> <MIDI / sx / panel / key / poke / peek>` lines (1378 blocks = 1 s); `build/vemu --help` lists
them and the options. Renders are reproducible, so two builds can be compared sample by sample.

## How it works

| Part | File |
|---|---|
| SH-4 CPU (interpreter, FPU rounding and flush-to-zero as `FPSCR` says; plus a translator to x86-64) | `src/sh4.cpp`, `src/sh4jit.cpp` |
| Memory map, firmware services, the unit's tasks and their scheduling | `src/machine.cpp` |
| Unit start (board or synth) | `src/unit.cpp` |
| Drives | `src/vfs.cpp` |
| Effects chip host port | `src/esp4.cpp`, `../third_party/esp` |
| Real-time audio and MIDI | `src/runner.cpp` |
| Window, terminal, settings | `src/window.cpp`, `src/live.cpp`, `src/settings.cpp`, `panel/` |

- Memory starts as `ram.bin` (or the firmware image), the synth's ELF is laid over it, and the hooks of
  `SDK/hle/hook.S` are called as the firmware calls them. The synth's code runs unmodified, hooks included.
- Firmware functions the synths use (files, LCD, MIDI queues, panel decoder, `malloc`, event posting, timers) are
  replaced by PC code at their addresses. Roland's effect routines and effects task are **not** replaced: they run
  as they are and program the emulated chip.
- Time advances in blocks of 32 frames (145,124 CPU cycles). MIDI is handled first, then render; the panel, effects
  and splash tasks get the cycles left, so render preempts them as on the unit.
- Live mode runs the effects chip on a second thread, one block (0.7 ms) behind.

## Accuracy

`make test` repeats the checks whose programs are in `tests/`; the measurements against the unit were made with tools of
the research tree.

| Subject | State |
|---|---|
| CPU: integer, single and double FPU | same results as the PC for 10 test programs at 5 optimisation levels |
| Synth sound, dry (`run SYNTH`) | within 1 LSB of the native PC build |
| CPU load | 0.9 cycles per instruction; per-voice costs within 15 % of the figures measured on the unit |
| Effects: reverb, chorus, 41 multi-effects | load their own firmware program and change the sound; **never compared with the unit** |
| Effects chip memories: Roland's factory ESP4 check and two variants | same results on the unit and in Vemu (2026-12-02); delay RAM 128 K words |

## Known differences from the unit

- `FSCA`, `FSRRA`, `FIPR`, `FTRV` are computed exactly; the chip approximates them.
- No cache or pipeline model: the load is instructions times a constant (`--cpi`). A synth's voice limiter therefore
  cuts voices at about, not exactly, the same point.
- The card is instant. `--card-speed 1` gives the unit's 1 MB/s.
- The Roland engine is silent and there is no Roland patch loaded, so an effect set to "Keep" stays off.
- Not emulated: audio input, DIRECT and digital outputs, the DIN and "External" MIDI ports, USB drive mode, the
  flash loader, `A:` formatting.
- The effects chip is emulated from its predecessor.
- `run SYNTH` runs only instruments built for the HLE machine (`make synths`). The unit's own firmware runs on the board
  (next section).

## Roland's programs on the board

`src/board/` emulates the unit's hardware (CPU peripherals, scheduler, LCD, panel processor, USB MIDI chip, PC card with
ATA, effects chip, audio) so that Roland's own programs run unchanged.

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
CPU (assumed layout). With it VC-2's vocoders speak. `VEMU_ESPLOG=1` logs the chip's
host transactions and register writes (`espreg`); 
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
the time.

Requests from the PC program are answered when they arrive, between two blocks (`Machine::midiNow()`), not at the next
block: reading a synth takes about 0.05 s instead of 0.8 s. The run loop waits with `poll()` on the sound card and the
sequencer port together.

## License

`../third_party/esp` is GPL-3.0 (from gearmulator), so a distributed Vemu build is GPL-3.0. `../third_party/asmjit` is
zlib. Both are fetched, not part of this repository. `panel/` is copied from `../GUI/ui`.
