# Mod-VS

A Roland V-Synth 2.0 player for the VariOS (bare runtime). It plays the V-Synth's 512 factory patches and its 224
preset waves through our own engine: two oscillators (14 analog waveforms, or PCM with VariPhrase), the modulator,
two COSM processors in the patch's structure, 13 envelopes, 5 LFOs, the 8-slot matrix, zones, the arpeggiator,
portamento and mono / legato, and the Time Trip pad. The effects are the VariOS's own MFX, chorus and reverb: these
are the V-Synth's sets, so the patch's effects map 1:1 by type with their own parameters.

Since 2026-12-04 it follows Roland's engine where that has been transcribed (internal use only, `TRANSCRIBE.md`). The waves and the factory patches are Roland data: they are made into card files
from the V-Synth 2.00 update (`make rom`), kept private and not in this folder.

The V-Synth's VC-1 and VC-2 cards are not supported: the VariOS already plays those.

**Status (2026-12-04): version 1.00, transcription in progress.** Tested on the PC (every factory patch under ASan)
and on the emulated board (Vemu), with the GUI against both. It has not run on the unit. No V-Synth was measured.
Levels, envelope times, velocity curves, the analog waveforms' shapes and levels, pitch depths, LFOs and the TVF are taken from Roland's
engine (VariOS-8 run in Vemu as a measuring device, and the V-Synth OS's own tables; internal use only, see
`TRANSCRIBE.md`). COMP and the RING scaling come from the V-Synth OS code. Other modulation amounts and the other COSM types are still
estimates.

**Never run this firmware on a V-Synth.** It is for the VariOS only.

## Files on the card

    B:\Mod-VS.app
    B:\ROM\VS\VS.bin        the 224 preset waves, 16-bit (18.3 MB), made by vsrom.py
    B:\ROM\VS\PATCH.bin     the 512 factory patches (V-Synth Patch.bin from the update, 2.6 MB)
    B:\VS\*.p00             user patches, V-Synth .p00 files (Save patch writes VSnnn.p00 here)
    B:\MODVS.cfg            settings (Save cfg)

`make rom ORIGINALS=~/Research/V-Synth` writes `build/ROM/VS/`; copy it to `ModCard/ROM/VS/`. The RDAC wave decoder
is ours (`tools/rdac.c`), checked bit for bit against Roland's on all 224 waves.

## Playing

- The sidebar lists two entries: Preset (the 512 factory patches, program change with CC32 0..3 as the group of
  128) and User (the `.p00` files in `B:\VS\`, from 512 on).
- Panel knobs: C1 (CC18) and C2 (CC19) as the V-Synth's two assignable knobs; Pad X / Pad Y (CC16 / CC17) as the
  Time Trip pad; Cutoff, Resonance, Attack, Release (offsets on the patch's COSM TVF and TVA envelope); Volume,
  Transpose, Fine tune; Arpeggio (patch / off / on).
- The pad: in a patch with the pad in TIME TRIP mode, moving round the pad moves the waves (a turn = a beat); in
  X-Y mode the pad drives the matrix like the V-Synth's pad. Pad at 64/64 = not touched.
- Menu: Save patch (name, then `B:\VS\VSnnn.p00`), MIDI channel, Voices (1..24, default 8), Knob mode, Save cfg,
  Panic. MENU > MIDI also has the framework's Tempo and Tempo source: loading a patch writes its tempo there, saving a
  patch stores it. The arpeggiator, note-value times and tempo sync follow it, or the incoming MIDI clock. The effects pages are the
  standard ones (`bare/sdk/fx.c`).

## Voices and CPU

The voice count is a setting (default 8, at most 24 as on the V-Synth). The CPU guard (as in the other synths) drops
the oldest voices when a block runs over 80 %. Heavy patches do not reach 8 voices on the VariOS's SH-4. Measured in
Vemu with 8 notes held (cycle counts are the emulator's, not the unit's):

| Patch (list index) | Peak CPU | Voices kept |
|---|---|---|
| 1 | 80 % | 6 |
| 40 | 86 % | 5 |
| 6 | 89 % | 6 |
| 301 | 83 % | 6 |
| 401 | 66 % | 8 |
| 201 (one voice) | 9 % | 1 |

Costs per voice, per mille of a block: analog SAW 3, SQUARE 6, SINE 6, LA-SQUARE 15, SUPER-SAW 27, FBACK 12, X-MOD
13; PCM plain 5, VariPhrase 24; COSM TVF 10, SBF 18, TB 17, F-SHIFT 33; envelopes, LFOs and matrix 10..13.
`make -C ../../bare build/modvs.BIN` with `-DVS_PROFILE` and `bench.c` added (see `.tmp/vsbuild_prof.sh`) shows
the per-stage ticks on the LCD and writes `B:\VSBENCH.TXT`. The release build has none of it.

## Estimates

Not measured on a V-Synth (the constants are at the top of `engine.c` and in `dsp.c`):

- Portamento, envelope time key follow and velocity time sens, LFO rates below 24, modulation depths other than
  pitch and TVF cutoff. (Envelope times, levels, velocity curves, pitch curve, LFO rates / delay / fade and the TVF
  are measured: `vsmeasured.h`.)
- VariPhrase: our own pitch-synchronous grains (two periods of the wave's analysed pitch, Hann window, at most 3
  overlapping); Time, Formant and Robot follow the manual's description. Waves without a pitch use fixed grains.
- COSM: every processor is ours, from the manual's descriptions; frequency values cover 10 octaves from 20 Hz.
  SPEAKER, RESONATOR, SBF1/2, DUAL, F-SHIFT (up to 1 kHz) and LO-FI are the roughest.
- PCM Playback Mode: RETRIGGER and LEGATO as the manual describes (LEGATO: a new note joins the newest held
  voice's playback point on the same wave). STEP and EVENT play as RETRIGGER (the wave events are not read yet).
- The modulator's amounts, analog IMPACT, the matrix units, the PHRASE arpeggio motif (moved by the last key from
  C4), AUTO, the Time Trip rate.

Known: 26 patches are quiet on the PC stress test (Filter Bank 1-4 use EXT IN, which the VariOS does not have; the
others are slow pads or estimate levels). On one C4 note at velocity 100, 8 patches reach the soft clip (hot patches:
COMP level above 100, wave gains up to +12 dB; see `TRANSCRIBE.md`). Some patches with long releases keep
a voice 30 s after release in the stress test (284 Sci-fi Sweep and others).

## Checks

- `make test`: every factory patch renders under ASan (`build/render_san --all`), no load errors.
- `build/render --pitch W`: plain-voice pitch by autocorrelation, within ±1 cent for analog and VariPhrase.
- `python3 ../../bare/vemutest.py synths:modvs`: the board image in Vemu answers INFO, shows the patch on the LCD,
  plays a note at the right pitch.
- `make -C ../../gui test-modvs` (after `make rom`): the PC library against this code (lists, select, program
  change, the large display, the pad controls, the arpeggio switch). `make -C ../../gui shot-modvs`: screenshots
  against `make sim`.
- `vsfields.h` is generated from the OS's own descriptor table (`make fields`); all 561 fields of all 512 patches
  decode within their limits.

## GUI

`gui/looks/modvs.json`: Panel (the large display, the Time Trip pad, C1/C2, tone, tuning) and Effects. The large
display is `gui/ui/vs_screen.c`, drawn like the V-Synth's PATCH PLAY screen from the protocol's SHOW reply
(`bare/sdk/remote_proto.h`): twelve `key=value` lines (`name`, `bank`, `struct`, `osc1`, `osc2`, `mod`, `cosm1`,
`cosm2`, `tempo`, `arp`, `pad`, `zones`) made by `r_show()` in `menu.c`. The pad is the Mod-WS vector pad in its
square X-Y form (`"vector": {"x": 16, "y": 17, "square": true}`).

## Files

| File | What |
|---|---|
| `engine.c` | voices, envelopes, LFOs, matrix, zones, arpeggiator, Time Trip, MIDI, CPU guard (float) |
| `dsp.c`, `vsdsp.h` | analog waveforms, PCM and VariPhrase, the 16 COSM processors |
| `store.c` | VS.bin / PATCH.bin / .p00 loading and saving, patch decoding (integer) |
| `vsmeasured.h` | tables measured from Roland's engine / taken from the OS (generated, internal use only) |
| `TRANSCRIBE.md` | the transcription: method, results, what is still estimated |
| `menu.c` | parameters, pages, menu, settings, remote browser and SHOW, effects 1:1 |
| `vsfields.py` / `vsfields.h` | field table from the OS's descriptors |
| `vslib.py`, `vsrom.py` | update unpacking, patch decoding (Python), `make rom` |
| `tools/rdac.c` | RDAC wave decoder |
| `test/render.c` | PC render harness |
| `bench.c` | profile build only (`-DVS_PROFILE`) |
| `HANDOFF.md` | the reverse engineering notes (formats, descriptor table, layouts) |
