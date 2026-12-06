# Mod-SF2

A sample player for the VariOS: SoundFont 2 (`.sf2`) and SFZ (`.sfz`) files from the PC card or internal flash.
Only the selected preset is held in memory (up to 40 MB), so the file itself may be larger.

**Status: Mod-SF2 loads .sf2 files from the card and plays on hardware (unit 2, 2026-11-29, with the PB6 card
fix that `sdk/build.py` now applies to every instrument). File functions and the 40 MB allocation were proven
earlier by the FSPROBE test (removed; results in `docs/log.md`).**

Loading runs at about 1 MB per second from the PC card: a 5 MB preset takes about 5 s.

## Running on the hardware

1. Run `instruments/modsf2/card.sh`, put the PC card in the PC, then run `./mycard sync` (project root).
   It installs Mod-SF2 (`Mod-SF2.APP`) and copies a General MIDI soundfont (5.7 MB) into `SF2/`.
   To copy your own files instead: `card.sh file1.sf2 file2.sf2`.
2. Boot the VariOS from the card and choose **MOD-SF2**. About 4 s after the boot screen it loads the first
   soundfont in `\SF2` (by name), or in the card root if `\SF2` has none.
3. Play over USB MIDI (port "VariOS MIDI").

Things to note during the test:

- Do presets load and play in tune? How long does a load take?
- Does the panel respond while a preset loads?
- CPU: MENU > `Load` shows load, sounding voices and the voice limit. Hold many notes and read it.
- Are reverb and chorus audible? (Chorus has never been confirmed on hardware.)

## Panel

The first page is the preset screen:

```
Grand Piano            preset name
000:000     2.3M       bank:program, memory used
```

- VALUE browses presets. ENTER loads the one shown. A load can be replaced by a new request at any time.
- `<CURSOR` / `CURSOR>` change pages. C1-C3 set the three values of a page, ENTER moves the cursor.
- EXIT returns to the preset screen. PREVIEW plays the last note.

| Page | Values (CC) |
|---|---|
| FILTER | cutoff (74), resonance (71), velocity to filter (20) |
| ENVELOPE | attack (73), decay (75), release (72) |
| LEVEL | volume (14), transpose (15), fine tune (16) |
| VIBRATO | rate (76), depth (77), mod wheel depth in cents (78) |
| REVERB | type (12), send (91), time (13) |
| PLAY | bend range, mod wheel depth, velocity to filter |
| CHORUS | type (92), send (93), level (94) |
| CHOR MOD | rate (9), depth (117), feedback (3) |
| FX LEVEL | reverb level (8), chorus to reverb (95), volume |
| MFX | type (33), level (34), to reverb (35) |
| MFX CTRL | three controls of the chosen type (36, 37, 38) |
| MFX MIX | balance (39), to chorus (40), volume |

`0` on cutoff, resonance, envelope, rate and tune means "as the file says".
### Effects

The VariOS's own reverb, chorus and multi-effects (42 types), as in MOD-CZ; they cost the main CPU nothing.

- Reverb starts as `Keep` (the unit's current setting) with send 0: choose a type and raise the send.
- Chorus starts as `Keep`; the send works once a type is chosen here.
- MFX starts `Off`. With a type chosen, the whole sound goes through it.
- CC 38 is also the low byte of RPN data entry: while an RPN is selected it does not move MFX control 3.

## PC program

`make -C gui` then `gui/build/varios` (see `gui/README.md`): files and presets of the unit with search, every
sound and effect setting, load progress, settings files on the PC, "Save on unit", on-screen keyboard.

MENU: `Load patch`, `Name patch`, `Save patch`, `Init patch`, `Load file` (folders and files; VALUE, then ENTER), `Drive` (B: card, A: internal flash), `MIDI Ch`,
`Voices` (4-48, default 32), `Knob mode`, `Save cfg`, `Panic`, `Memory`, `Load`, `About`, after the four patch items.

`Save cfg` writes `B:\MODSF2.cfg`: folder, file, preset and the values above. They come back at the next boot.

## MIDI

Notes, velocity, pitch bend (range also by RPN 0), mod wheel, volume (7), expression (11), pan (10), sustain (64),
all notes / sound off, and the controllers in the table above. All channel messages are consumed.

Program Change selects the preset:

- `.sf2`: the preset with that program number in the bank set by CC0 (or CC32). Bank 0 if that bank has none.
  Channel 10, or bank 120, selects the drum bank (128).
- `.sfz`: the Nth `.sfz` file of the current folder (program 0 = first, by name).

## Patches

Our own patches are on top of the sources: 16 factory patches (P001-P016) and 128 user slots (U001-U128) in
`B:\BNK\Mod-SF2.bnk` (`../../sdk/patch.h`), each with 8 sequencer patterns for the PC program. MENU: `Load patch`,
`Name patch`, `Save patch`, `Init patch`. Program change: CC 0 = 126 factory, 127 user. The PC program lists them under
`Patches`, next to `Files`. PC tests only.

A user patch keeps the file, the preset and the settings; the file must stay on the card. A factory patch other than
Init picks a General MIDI sound of the open soundfont.

## Format support

**SF2:** presets and instruments with key and velocity zones, sample offsets, loops, tuning, scale tuning, pan,
attenuation, exclusive classes, both envelopes, both LFOs, low-pass filter with resonance. Not supported: the
file's own modulators, 24-bit extension (`sm24`: plays as 16-bit), compressed `.sf3`, per-zone effect sends.

**SFZ:** `<control> <global> <master> <group> <region>`, `#include`, `#define`, `default_path`, key names.
WAV samples: 8 / 16 / 24 / 32-bit or float, mono or stereo (24 and 32-bit are reduced to 16).

Opcodes: `sample key lokey hikey lovel hivel pitch_keycenter pitch_keytrack tune transpose note_offset octave_offset
volume pan offset end loop_mode loop_start loop_end trigger amp_veltrack seq_length seq_position lorand hirand
group off_by cutoff resonance fil_type ampeg_* fileg_* pitcheg_* pitchlfo_* fillfo_* amplfo_* sw_default sw_last`.

Skipped regions: release triggers, controller conditions (`locc`, `on_locc`), keyswitches other than the default.
Not supported: FLAC / OGG, built-in oscillators (`*sine`), curves, effects. Other opcodes are ignored.

## Limits

- 1024 regions and 768 sample blocks per preset, 2048 presets per `.sf2`, 256 entries per folder, file names to 63
  characters. One part (no multitimbral). No streaming from disk.
- The current test card holds 237 MB (2026-11-28), the internal flash has about 21 MB free.

## Development

```sh
make check                      # build; panel and loader code must not use the FPU or libc
make test                       # PC: generated SFZ, damaged files under ASan/UBSan
make -C ../../gui test-modsf2   # PC program's library against this firmware code
make sim                        # a simulated unit for the PC program
python3 -I test/compare.py /path/to/font.sf2      # pitch and level against FluidSynth
VA_ROOT=folder build/render font.sf2 3 out.wav 2000 < events
make install                    # card, Mod-SF2.APP
```

PC comparison with FluidSynth 2.4.8 (GeneralUser GS and TimGM6mb, 16 notes each): spectrum similarity 0.86-1.00,
loudness envelope 0.94-1.00. Every preset of five soundfonts loads and renders (largest preset 18.5 MB).

| File | Role |
|---|---|
| `engine.c` | voices, MIDI, render (float) |
| `store.c` | memory, folders, requests, loading |
| `sf2.c`, `sfz.c` | file formats |
| `menu.c`, `params.c` | panel |
| `../../sdk/fs.h` | firmware file functions |

**Controller numbers changed on 2026-12-01: `../../docs/midi.md` replaces any numbers above.**

## Matrix (2026-12-01, PC tests only)

6 slots (source, destination, amount) and 3 envelopes (attack, decay, sustain), pages `ENV A`-`ENV C` and
`SLOT 1`-`SLOT 6`, tab `Matrix` of the PC program. Sources: Off, EnvA, EnvB, EnvC, FEnv, LEnv, LFO, Vel, Wheel, After,
Expr, Key. Destinations: Pitch, Level, Cut, Reso, Pan. The matrix has its own LFO (page `LFO`). FEnv is the modulation envelope of the sound, LEnv its volume envelope. Controllers: `../../docs/midi.md`. The CPU cost on the unit is not measured.
