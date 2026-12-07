# Mod-JV80

A player for Roland JV-80 patches on the VariOS: the JV-80 internal waves and patches, SR-JV80 expansion cards and
the SO PCM cards. Effects are the VariOS's own reverb, chorus and MFX.

**Status (2026-11-29): version 0.3 added patch editing and user patches, 0.4 FXM, 0.5 rhythm sets. They build for the
unit and pass the PC tests; no hardware result is recorded for them. Versions 0.1 and 0.2 ran there and played. The sound is calibrated against an
emulated JV-880 (see "Reference"), with the effects off; no real JV-80 was compared.**

## Putting it on the unit

    make cards      # converts the ROMs of roland-rom-tools into build/ROM/JV (28 files, about 170 MB)
    make install    # the program, into ModCard/ as Mod-JV80.APP

Copy `build/ROM/JV` into `ModCard/` as `ROM/JV/`, then `./mycard sync`. A 237 MB card is too small for it next to the other
files. On 2026-11-29 it was put on a 969 MB card (FAT16), not yet tried on the unit.
`make cards ROMTOOLS=folder` takes the ROMs from elsewhere. The card files (`.bin`) hold Roland data: keep them private.

Boot the VariOS from the card and choose **Mod-JV80**. About 4 s after the boot screen it loads the first patch.
Play over USB MIDI (port "VariOS MIDI").

Things to note during the first test:

- Do patches load and play in tune? How long do the first load and a patch change take?
- Does seeking in an 8 MB file work, or is loading very slow (read-forward fallback)?
- CPU: MENU > `Load` shows load, sounding voices and the voice limit. Hold many notes and read it.
- Reverb and chorus: audible, and set by the patch? (Chorus has never been confirmed on hardware.)

## Panel

    Prologue            patch name
    001 SYN100          patch number, card

VALUE browses the patches of the bank, ENTER loads the one shown. `*` marks unsaved changes. `<CURSOR` / `CURSOR>`
change pages; C1-C3 set the three values of a page. MENU > `Go to page` jumps to a group.

| Pages | What they set |
|---|---|
| PERFORM, PERF ENV, PERF FX | knobs on top of the patch: cutoff, resonance, attack, release, reverb and chorus send (0 = as the patch), volume |
| TUNING | volume, transpose, fine tune |
| COMMON, BEND, SOLO, PORTA | the patch's common part |
| REVERB, CHORUS, CHOR MOD | the patch's effects |
| TONE, WAVE, VELOCITY | which tone is edited (1-4 or all), on / off, level, wave, velocity range |
| FXM | frequency cross modulation: on / off, depth 1-16 |
| PITCH ... P KEYF | pitch, pitch envelope |
| FILTER ... F VEL TIM | filter, its envelope and velocity |
| AMP ... DELAY, OUTPUT | level, pan, amplitude envelope, tone delay, sends |
| LFO ... LFO DEPTH | the two LFOs (`LFO` chooses) |
| MOD 1-4 | four targets of mod wheel, aftertouch or expression (`Src` chooses) |
| MFX, MFX CTRL, MFX MIX | the VariOS multi-effect (no part of a JV-80 patch) |

**Editing.** Every parameter of a JV-80 patch that the engine uses can be changed, on the playing patch: values are
the patch's own. A note already sounding takes new levels, filter and LFO settings at once, new envelope times and
pitch settings from the next note. Changing a wave or switching a tone on or off cuts the notes and loads the waves.
With tone `All`, a change goes into all four tones; the values shown are tone 1's. Waves are numbers: `Int` for the
internal ones, `Card` for those of the patch's own card, in two ranges (1-128, 129+).

Another patch drops the changes, and puts the PERFORM knobs back to 0. Volume, transpose, fine tune and MFX stay.
Controllers sent after a program change apply to the new patch.

Our own patches are on top of the sources: 16 factory patches (P001-P016) and 128 user slots (U001-U128) in
`B:\BNK\Mod-JV80.bnk` (`../../sdk/patch.h`), each with 8 sequencer patterns for the PC program. MENU: `Load patch`,
`Name patch`, `Save patch`, `Init patch`. Program change: CC 0 = 126 factory, 127 user. The PC program lists them under
`Patches`, next to `Files`. PC tests only.

A user patch keeps the whole JV patch and the card file of its waves, which must stay on the card under the same name.
The factory patches are references to every fourth patch of `Internal`. `Revert` loads the chosen patch again.

MENU: `Load patch`, `Name patch`, `Save patch`, `Init patch`, `Go to page`, `Bank` (VALUE, then ENTER), `Revert`,
`MIDI Ch`, `Voices` (4-48, default 32; one voice per tone), `Knob mode`, `Save cfg` (`B:\MODJV80.cfg`: bank, patch,
channel, volume, tuning, PERFORM and MFX), `Panic`, `Memory`, `Load`, `About`.

## Rhythm sets

The sets of a card follow its patches, as patches of the bank: `SR-JV80-10` has 197 patches, so 198-201 are
`Rhythm 1` to `Rhythm 4`. `Internal` ends with `Int Rhythm`, `PreA Rhythm` and `PreB Rhythm` (193-195). 53 sets in
all: one on SR-JV80-05 and SO-PCM1-08, four on SR-JV80-06, 07, 09-12 and 14-19.

Keys 36 (C2) to 96 (C7) play on any channel Mod-JV80 listens to. Each key has its own wave, pitch ("source key"),
envelopes, filter, level, pan, sends, bend range, **mute group** (a strike cuts the sounding notes of its group in
4 ms, its own included; without a group, strikes pile up) and envelope mode ("no sustain" ignores the key release).

A set has no common part (the JV-80 takes the effects from the performance). Mod-JV80 starts every set with Room 1
reverb at level and time 64 and no chorus: a choice of its own. The REVERB, CHORUS and COMMON pages change that
until another sound is loaded. The keys cannot be edited (tone pages stay at zero), and a set cannot be stored as a
user patch.

## MIDI

Notes, velocity, pitch bend (range from the patch), mod wheel, channel pressure, expression (11), volume (7), pan
(10), sustain (64), all notes / sound off. All channel messages are consumed.

| Controller | Sets |
|---|---|
| 74, 71, 73, 72 | cutoff, resonance, attack, release knobs (64 = as the patch) |
| 91, 93 | reverb and chorus send knobs |
| 14, 15, 16 | volume, transpose, fine tune |
| 33-40 | multi-effect: type, level, to reverb, three controls, balance, to chorus |

Program Change selects the patch of the bank. CC0 chooses the bank: its place in the list, `Internal` = 0, then the
cards by file name. CC0 = 126 / 127 selects our patches. CC32 = 1, 2, 3 reach patches 129, 257 and 385 and up (rhythm sets of the
full cards need 2). Patch parameters have no controller numbers.

## PC program

`make -C ../../gui run` (see `gui/README.md`): banks and patches with search, all patch parameters, writing
user patches, the unit's front panel, on-screen keyboard. It talks to the unit over USB MIDI (`sdk/remote.c`; the "folder" of
the protocol is `B:\ROM\JV\`). Checked against this code on the PC (`make -C ../../gui test-modjv80`) and with the
simulated unit (`make sim`), not against the hardware.

## Engine

Each sounding tone is one voice: wave (multisample zone by key) -> TVF (12 dB low or high pass) -> TVA -> pan and
effect sends. Pitch, TVF and TVA envelopes, two LFOs, the modulation matrix, velocity curves and switch, key follow,
tone delay modes, FXM, solo, legato, portamento.

Measured on the emulated JV-880 (`mjcurves.h` says which values): level, envelope level, velocity and pan laws,
velocity curves, envelope, delay, fade and portamento times, velocity time sense, key follow, cutoff, resonance,
filter envelope, LFO rate and depths, modulation depths, tone delay modes, controllers resting at 0, the zone
following the key after coarse tune, loop types 4 and 5 as reversed one-shots.

Still estimates: random pitch, analog feel (only a fixed random detune per voice), the shape of the filter beyond
its corner and peak, the knob offsets, and the map from the reverb types to the VariOS types. The chorus rate, depth and feedback of a
patch are scaled around the VariOS factory settings by feel: a first version passed them on unchanged and every patch
without feedback sounded as a strong flanger on the unit (2026-11-29).

Not implemented: reverb feedback (it cannot be edited), editing of rhythm keys.

## Rhythm set records

61 records of 44 bytes per set (`jvrhythm.py`). The bit positions come from the emulated JV-880: each of the 52 SysEx
parameters of a key (JV-880 MIDI implementation) was set alone and the record read back from the emulator's memory.
All 53 sets (3214 keys switched on) decode inside the ranges, with every wave inside its table.

Measured on the emulator and built in: the source key sets the pitch, the played key does not; velocity time sense
changes attack and release only, both by the strike; a "no sustain" key waits about 16 ms at the end of its third
stage; the chip reads at most 128000 samples a second (this cap also applies to patches played far up).

`test/compare.py --rhythm -n 400`, single keys, effect sends off (median / 90 %): loudness envelope 0.50 / 1.38 dB,
third-octave spectrum 1.11 / 2.37 dB; a second set (`--seed 2`) 0.48 / 1.28 and 1.10 / 2.32 dB. Level -18.4 dB, as for
patches. Some very short one-shot keys still differ by 5 to 10 dB in the envelope measure.

## FXM

On the emulated JV-880, frequency cross modulation is a square wave on the sample step: 125 Hz at every key, the step
times `1 +- (depth + 1) * 0.0216` (depth 0-15, shown as 1-16), edges on a 4 ms clock all voices share, each note
starting on the low half. Mod-JV80 does the same and moves the edge inside its 32-frame block (added 2026-11-29, not
yet heard on the unit). On 150 of the 186 patches that use it, the third-octave difference to the emulator fell from
1.77 to 1.59 dB (median) and from 3.10 to 2.52 dB (90 %); 46 patches improved by more than 0.2 dB, 2 got worse by
that much.

## Reference

`jvref.py` renders a patch on [Nuked-SC55](https://github.com/jcmoyer/Nuked-SC55) (commit 66d1272, renderer
frontend), which emulates the JV-880. The patch goes in as SysEx, a card as the expansion or PCM board. The set-up
is in the docstring of `jvref.py`; the emulator lives in `.tmp/nuked`.

    ./jvref.py ~/Coding/VCV/roland-rom-tools/roms/"SR-JV80-01 Pop.bin" 1 out.wav
    test/compare.py -n 300             # Mod-JV80 against the emulator: needs make cards build/render

`compare.py`, 300 patches drawn from all banks, three notes each, effect sends off. Differences are mean dB after
removing the overall level. The second set was not used while tuning.

| | Estimated curves | Measured curves | Second set |
|---|---|---|---|
| Loudness envelope, median / 90 % | 6.8 / 11.6 | 1.0 / 2.0 | 1.0 / 2.1 |
| Third-octave spectrum, median / 90 % | 3.7 / 8.9 | 1.5 / 2.5 | 1.4 / 2.5 |

Mod-JV80 plays about 18 dB below the emulator's output scale, within about 1.5 dB from patch to patch (80 % of them).

Decoder check: all 192 internal patches, selected on the emulator by program change (the firmware reads its own
records) against the same patches sent as SysEx from `jv80.py`: median 0.3 / 0.2 dB. The larger differences looked
at were about as large as between two runs of the same patch (analog feel, random LFOs), except Internal 22
"SAW Lead" (spectrum 4.3 against 1.7). The card patches have no such check, and `compare.py` cannot see a decoding
error: it feeds the emulator from the same decoder.

## Ping-pong loops

The sound chip does not play a ping-pong loop as a mirror image: it reads the deltas backwards and keeps adding
them, each end of the loop twice. The way back is therefore the audio mirrored in time and in level, and it closes
because the deltas of every ping-pong loop sum to zero (all 1918 on the cards and the internal image). A mirror
image, as played up to 2026-11-29, made noise in many strings and pads. After the fix five held notes of the string
patches came within 1.2 to 1.8 dB of the emulator (third octaves), from 1.7 to 9.2 dB before.

## Pitch

Established on the card data: fine tune and loop fine tune are in 0.1 cent steps around 1024, larger meaning the
sample is flat. The attack takes the fine tune; inside the loop the two add up (1268 short loops: median error
0.05 cents).

## Tools and files

| File | Role |
|---|---|
| `jv80.py` | JV-80 patch records: `./jv80.py CARD...` checks them, `--dump N` prints one, `--header` writes `mjpatch.h` |
| `jvint.py` | image of the internal waves, patches and rhythm sets from the JV-880 ROMs |
| `jvrhythm.py` | rhythm set records: `./jvrhythm.py CARD...` checks them (`internal` = the ROM sets), `--dump N` |
| `jvcard.py` | cards and JV-880 ROMs to card files, `.bin` (layout in its docstring) |
| `engine.c`, `mjcurves.h` | voices, MIDI, render; parameter curves |
| `jvref.py`, `test/jvfactory.cpp` | reference renders on the emulator; its factory-preset RAM |
| `test/compare.py` | Mod-JV80 against the emulator |
| `store.c` | memory, banks, patch loading |
| `params.c` | the parameter table: pages, values, edits into the patch |
| `menu.c` | panel menu, effects, settings, remote control |
| `test/` | PC harness and tests |

    make check      # build; panel and loader code must not use the FPU or libc
    make test       # PC: synthetic card under ASan/UBSan, damaged files, then every patch in build/ROM/JV
    make sim        # a simulated unit for the PC program
    VA_ROOT=build build/render BANK PATCH out.wav BLOCKS < events      # events: block status-hex data1 data2

PC result: 28 banks, 4333 patches and 53 rhythm sets, no load error, also under ASan/UBSan (`build/render_san --all`). 48 patches stay
near silent on the test's three keys (an earlier version's cases were empty zones in drum maps, slow attacks,
narrow velocity ranges and very short envelopes; not re-examined since the calibration). Largest patch 7 MB of
sample memory, median 0.5 MB, so at the 1 MB/s measured with Mod-SF2 most loads should take under a second.

## Patch decoder

The cards are read through `cardextract.py` from `roland-rom-tools` (`ROMTOOLS` overrides the folder). Checked on
SR-JV80-01..19, SO-PCM1-01..08 and SO-JD80-08: 4141 patches, 10386 tones switched on, every parameter inside its
range; the 192 internal patches likewise. A range check does not prove that each field is in the right place. The
bit positions of chorus output, LFO fade polarity, tone delay mode, and of key assign and the portamento
switches are inferred from the data. The FXM bits were inferred too; the internal patches that use FXM,
read by the firmware, match the decoded switch and depth on the emulator better than FXM off or another depth
(median 0.28 against 0.35 and 0.37 dB).

| Tones on the cards by wave group | Count |
|---|---|
| Internal (JV-80 wave ROM) | 1278 |
| Expansion (the patch's own SR-JV80 card) | 8630 |
| PCM card (SO cards only: the card itself) | 478 |

No JV-80 patch lacks its wave. 820 patches use at least one internal wave.

## Internal waves

The JV-880 program ROM (`jv880_rom2`) holds the tables of the internal wave ROMs in the card formats: 129
multisamples at 0x0004, 577 samples at 0x1E40, and 3 x 64 patches at 0x8CE0, 0x10CE0 and 0x18CE0. All 448 forward
loops close exactly. The sample and multisample tables are the same in program ROM 1.0.0 and 1.0.1.

The RK-10E (JD-990) ROM is not needed. Its waves 108-155 (`Ac Piano 1` to `Spectrum 1`) largely hold the same
audio as the JV-80 ROMs, which is how the tables were found: 248 samples match byte for byte.

## Sources

- SysEx parameter order and ranges: Edisyn, `edisyn/synth/rolandjv880/RolandJV880.java` (github.com/eclab/edisyn).
- Record packing: `Import80.py` in github.com/PythonBlue/SRJV (GPLv3).
- Reference: github.com/jcmoyer/Nuked-SC55 (its licence file is in the clone).

**Controller numbers changed on 2026-12-01: `../../docs/midi.md` replaces any numbers above.**
