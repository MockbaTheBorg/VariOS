# VariOS

New software for the Roland VariOS: our own synths, a card launcher, a PC program, an emulator of the unit and the
tools around them.

**Not affiliated with Roland or any other company named here. Most of the synths have only run in the emulator; check
each one's README before relying on it. Use at your own risk.**

This repository holds no ROMs, no sample data, no factory sounds and none of Roland's programs. Where a part needs
them, you provide your own.

Vemu running Mod-Moog:

![Vemu: the front panel of the emulated VariOS](docs/images/vemu.png)

The PC program connected to it:

![The PC program: front panel, patch list and Mod-Moog's controls](docs/images/gui.png)

| Folder | What | |
|---|---|---|
| `Synths/` | the synths, on our own bare-metal runtime | one README each |
| `Launcher/` | the card's boot program: lists and starts the programs | [README](Launcher/README.md) |
| `Roland/` | patches Roland's programs to run beside the synths | [README](Roland/README.md) |
| `SDK/` | the runtime, drivers and effects library the synths are built with | [effect tools](SDK/fxlib/tools/README.md) |
| `GUI/` | PC program: panel, patch librarian, card file manager | [looks](GUI/looks/README.md) |
| `Vemu/` | the VariOS emulated on the PC | [README](Vemu/README.md) |
| `Tools/` | card tools, [ROM converters](Tools/rom/README.md) | |
| `docs/` | [MIDI controller map](docs/midi.md), screenshots | |

## Tests

| Command | Tests | Needs |
|---|---|---|
| `make -C Synths test` | engines, loaders and panels on the PC | `RomCard/` data, for the synths that play it |
| `make -C GUI test` | the PC program's protocol code against simulated units | `RomCard/` data, for three of them |
| `make -C Vemu test` | the emulated CPU, effects chip, panel and synths | `Tools/setup-varios`; Xvfb and xdotool for the window test |
| `make -C SDK check` | the built programs | |

A test whose files are missing says so and is skipped. Research notes are not part of the repository: where a README
reports a measurement, it was made with tools of the research tree.

## What you need

A Linux PC (developed on Ubuntu, x86-64). On Debian or Ubuntu:

    sudo apt install build-essential gcc-sh4-linux-gnu python3 python3-numpy git curl unzip dosfstools udisks2 \
        libgtk-4-dev libasound2-dev libjson-glib-dev libusb-1.0-0-dev zlib1g-dev

## Third-party code

Not included. `Tools/fetch-deps` downloads pinned versions into `third_party/`; the builds run it when something is
missing.

| What | Used by | Source | License |
|---|---|---|---|
| FatFs R0.15a | card tools, Vemu, PC program | [elm-chan.org](http://elm-chan.org/fsw/ff/) | BSD-style |
| ESP effects chip emulator | Vemu | [gearmulator](https://github.com/dsp56300/gearmulator) | GPL-3.0 |
| AsmJit | Vemu | [dsp56300/asmjit](https://github.com/dsp56300/asmjit) | zlib |

## Getting started

1. **Build.** `make` builds the PC program, Vemu, the synths and the launcher into `ModCard/`.
2. **Roland's programs** (optional; Vemu needs OS 1.07): see [Roland/](Roland/README.md), then `make Roland`.
3. **The emulated unit** (for Vemu): `make flash` makes its flash chips, as they leave the factory.
4. **ROMs and sounds** (optional, per synth): see [Tools/rom/](Tools/rom/README.md). They go into `RomCard/`.
5. **The card.** `make card` puts `ModCard/` and `RomCard/` into the card image, `~/.varios/card.img`.
   `make varios` does steps 3 and 5.
6. **Try it:** `Vemu/build/vemu run`, and `GUI/build/varios` beside it.
7. **The real card:** `Tools/mycard format /dev/sdX` once (erases it), then `Tools/mycard sync`.

## The card

    ModCard/  (built)  ─┐
                        ├─>  ~/.varios/card.img  <─>  the real card
    RomCard/  (yours)  ─┘

The image is the card: Vemu runs from it, the PC program reads it and the real card is a copy of it. A file in both
folders is taken from `ModCard/`. Updates never overwrite a file the unit changed on a card.

| Command | Does |
|---|---|
| `Tools/newcard` | update the image from the two folders (`-f`: make it anew; what was saved only in it is lost) |
| `Tools/mycard status` | show what `sync` would do |
| `Tools/mycard sync` | folders, image, real card |
| `Tools/mycard pull` | patches and banks saved on the unit, from the real card into the image |
| `Tools/mycard format /dev/sdX` | **erase** a card and fill it |

The real card is the volume labelled `VARIOS`. Its image is 2 GB. `VARIOS_HOME` replaces `~/.varios`.

## Acknowledgments

Thank you to [The Usual Suspects](https://github.com/dsp56300/gearmulator). Vemu's effects chip is their ESP emulator,
and without their research on this DSP, Vemu would have been much harder to develop.

## License and credits

GPL-3.0 ([LICENSE](LICENSE)), unless a file says otherwise.

- Mod-DX7 is a C port of [Dexed](https://github.com/asb2m10/dexed) and its msfa engine (Google, Pascal Gauthier and
  others; Apache-2.0 and GPL-3.0). See `Synths/moddx7/dx.h`.
- Parameter tables in some converters follow the [Edisyn](https://github.com/eclab/edisyn) editor (Apache-2.0); the
  JV-80 bit packing follows PythonBlue's SRJV importer.
- `SDK/fxlib/roland/`, `SDK/fxlib/c/fxparams.c`, `GUI/lib/vpenc/` and some tables of the synths are derived from
  Roland's software for these discontinued products. They remain Roland's; the GPL does not cover them.
- Product and company names belong to their owners.
