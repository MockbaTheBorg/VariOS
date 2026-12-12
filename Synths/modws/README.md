# Mod-WS

A Korg Wavestation player for the VariOS. It uses the Wavestation SR's own wave ROM: 484 waves, the original
Wavestation's 365 plus the EX / A/D / SR set's 119. These play its performances, patches and wave sequences: vector
synthesis (the mix envelope, the joystick and the mix modulations) and wave sequencing, read from Wavestation SysEx
files. The effects are the VariOS's own reverb, chorus and multi-effect, chosen by the Wavestation effect types.

**Status (2026-12-03): version 1.00, first build.** Tested on the PC (every sound of every bank under ASan) and on
the emulated board (Vemu). It has not run on the unit. No Wavestation or Wavestation emulator was available, so
the sound has not been compared with one. Pitch, sample data and the record layouts are checked against the ROM and
the factory data (see "Checks"). Envelope and LFO times, the filter, the modulation amounts and the pitch ramp
follow Korg's Wavestation plugin (its code, 2026-12-04: "From the plugin"); the effects and some levels are
estimates.

## Files on the card

    B:\Mod-WS.app
    B:\ROM\WS\WS.bin        the SR wave ROM (6.9 MB), made by wsrom.py
    B:\ROM\WS\FACTORY.syx   the SR's factory banks RAM1, RAM2, RAM3, ROM4 ... ROM11 (720 KB), made by wsfactory.py
    B:\ROM\WS\CARD1.bin ... CARD6.bin   optional: the plugin's cards, waves and one bank each (0.5-2 MB, 8 MB in
                            all), made by wsrom.py --cards
    B:\SYX\WS\*.syx         Wavestation SysEx files (also *.mid with the dumps in it)
    B:\MODWS.cfg            settings (Save cfg)

    make -C ../../SDK modws                 # Mod-WS.app into ModCard/
    ../../Tools/newcard                     # into the card image (the real card: Tools/mycard sync)

The card data it needs is not in this repository: [Tools/rom/modws](../../Tools/rom/modws/README.md) makes it
from files you own, into `RomCard/`. It holds other companies' data: keep it private.

`ModCard/Mod-WS.app`, `ModCard/ROM/WS/WS.bin` and `FACTORY.syx` are in place (2026-12-03), the card files too
(2026-12-04). The card has not been synced. The ROM, the factory file and every `.syx` hold Korg data: keep them private.

## Banks and sounds

Like the unit, Mod-WS holds twelve banks: RAM1, RAM2, RAM3, ROM4 ... ROM11 and CARD. After them come the six
banks of Korg's plugin, CARD1 ... CARD6 (the hardware never had them; from CARDn.bin). Each bank has 50
performances, 35 patches and 32 wave sequences (a pool of 501 steps). At start the factory file fills RAM1 ... ROM11
and each card file there its card.
A performance's parts name their patches by bank and number, and a patch's oscillators name their wave sequences
the same way, so a sound can use any bank, as on the unit.

The list (Bank menu, the PC program's sidebar) holds RAM1 ... ROM11, CARD1 ... CARD6 (those whose file is there),
then the files of `B:\SYX\WS\`.

**The plugin's cards** (2026-12-04, from WAVESTATION.dll, as the plugin reads them; wsrom.py's notes): each card has
its own waves (CARD1 1 piano, CARD2 48 drums and loops, CARD3 66, CARD4 16, CARD5 99, CARD6 66; 296 in all). In a
card bank, a part, an oscillator or a wave sequence that names the CARD bank means that card. Such an oscillator's
wave number 32 and up is the card's wave, and so is a sequence step whose wave's high byte is 0xC0; everything else
plays the ROM, as in the other banks. A SysEx file reaches the hardware banks only (CARD1-6 have no wire number).
The plugin's `KLC` bank holds no data in the plugin's files and is not here.

- **Choosing a bank** restores the factory data and lists that bank's patches (`P:...`), then its performances
  (`C:...`), the order of all our synths: single sounds first (bank 0), multi-part sounds after (bank 1). A patch alone plays as a one-part performance over the whole keyboard, with the patch's own bus
  routing and a crossover chorus into a small hall.
- **Choosing a file** loads it over the factory data into the banks its dumps name, as sending the file to a
  Wavestation would. A RAM3 bank file therefore leaves RAM1 alone, and its performances still find the ROM banks'
  patches. The list shows the sounds of the first bank the file wrote.

Read: 4D (50 performances), 4C (35 patches), 54 (wave sequences), 49 / 40 (one performance / patch, into its
place) and 50 (all data: the RAM1 and RAM2 banks, found from the end of the dump). The CARD bank (wire number 3)
loads like any other.

**MIDI.** Program Change picks a sound. CC0 selects the list entry (0-10 = RAM1 ... ROM11, then the cards, then the
files), CC32 selects the kind (0 patches, 1 performances). The entries
after ROM11 are the cards there, so the file numbers move up when card files are added. Other controllers:

| CC | |
|---|---|
| 1 | mod wheel (Wavestation source ModWheel, also AT+MW) |
| 4 | the mod pedal source |
| 16 / 17 | the joystick: X (A to C), Y (D to B), 64 = centre; added to the mix envelope |
| 18 / 19 | sources MIDI 1 / MIDI 2 (on the unit their controllers are set in Global: estimate) |
| 7, 11, 64 | volume, expression, sustain (parts with sustain disabled ignore it) |
| 74 / 73 / 72 | Cutoff, Attack, Release knobs (offsets on top of the sound) |
| 14 / 15 / 20 | Volume, Transpose, Fine tune |
| 120, 121, 123 | as usual |

Channel pressure is the aftertouch source; pitch bend uses each oscillator's bend range (−1, "global" = 2
semitones). The effects knobs have the standard CCs (`SDK/api/fxstd.h`).

**Panel.** Pages: SOUND (the sound screen), VECTOR (joystick X, Y, volume), PERFORM, TUNING, then the standard
effects pages. Menu: User bank, Load patch, Save patch, Rename, Revert, Delete, Init patch (our user banks), Bank, Perf/Patch, MIDI Ch, Voices, Knob mode, Save cfg, Panic.

**PC program.** `GUI/looks/modws.json`. Like Mod-M1, the instrument is a file player, with a new **vector pad**: a
diamond with A, B, C and D at its corners. Drag it to move the joystick (CC16 / 17); double click to centre it.
`GUI/ui/vs_vector.c` draws the pad, and any look can use it (option `vector`, `GUI/looks/README.md`).

## Engine

Every sounding oscillator of a note is one voice: 1, 2 or 4 per patch and part, up to 48 voices, 32 by default. The
CPU guard lowers the limit when a block runs long, as in Mod-M1.

- **Oscillators.** A one-wave patch uses A. A two-wave patch uses A and C: the factory data has its second wave in
  slot C, with B and D left at defaults. A four-wave patch uses A, B, C and D. The tuning is coarse, fine and the
  key slope (50 = 1.0 a key; 0 = the same pitch on every key, as for drums), plus the part's transpose and detune.
- **Waves.** ROM waves 0-483 (patch wave numbers 32 and up). The zone is picked by the played pitch. Single-cycle
  waves are band-limited tables, one an octave (see wsrom.py).
- **Wave sequences** (wave numbers 0-31: a sequence of the bank the oscillator names). The steps follow their
  links from the header. Each step plays its ROM wave at its coarse / fine pitch and level for its duration, and
  fades in from the previous step over its crossfade, with two players per voice. Supported: loops (count,
  infinite, back and forth), the start step and its modulation (the source moves the start over the steps), and
  gated steps (duration 500: until the key is released). Ignored: the header's "dyno" field.
- **Vector.** The mix envelope runs points 0 to 3 with its four times. Loops follow the patch (0 / 1 / 2 to 3,
  forwards or back and forth, with a repeat count) and use the backwards times. On key release it moves to point 4.
  The joystick and the two AC and two BD modulations add to it. The four oscillators get A = (1−u)(1−v), B =
  u(1−v), C = uv, D = (1−u)v, with u = (1+x+y)/2 and v = (1+x−y)/2: one corner gives one wave, the centre a
  quarter each, and the sum is always 1. A two-wave patch uses the AC axis only.
- **Modulation.** Two LFOs per oscillator (triangle, square, saw, ramp, random; delay, fade-in, key sync, rate and
  depth modulation), envelope 1 (5 levels, 4 times), the amp envelope (4 levels, 4 times), a pitch ramp (amount,
  time, velocity; time 100 = held), and two modulations each for pitch, filter and amplitude. The 13 Wavestation
  sources are: linear and centred keyboard, linear and exponential velocity, LFO 1 and 2, envelope 1, aftertouch,
  AT+MW, mod wheel, MIDI 1 and 2, mod pedal.
- **Filter.** Four one-pole low passes in a row (24 dB an octave, no resonance), as the plugin without the
  exciter (cutoff, key tracking, two modulations). The exciter is ignored.
- **Pan** (measured on the plugin, 2026-12-12). A part output of 0-100 pans between buses A and B: left
  sqrt(1 - p), right sqrt(p) (-3 dB in the centre). 101 (C) plays left only, 102 (D) both sides, 103 (C+D) right
  only, all at the level of a hard pan. 104 (the patch's own buses) plays both sides at 1.707 times that level,
  whatever the oscillator's bus bits. Key and velocity pan modulation move the 0-100 outputs only.
- **Parts.** Key and velocity ranges, transpose, detune, level, delay (ms), sustain enable. Unison (retrigger or
  legato) plays mono: a new note cuts the part's old voices. Parts set to MIDI-only play nothing.

Not done: hard sync, the exciter, micro-tuning tables (equal temperament only), key priority, and legato without
retrigger.

## From the plugin

Korg's WAVESTATION.dll shows its
voice engine. It runs at 31.25 kHz. `wsrom.py` copies five of its tables into WS.bin ("CRV1"); the rest are rules.

- **Envelopes.** Every 434 samples (13.9 ms) a stage's phase gains 1 / ticks[t]. ticks[t] = t for 1..36, then
  rising to 2730 at 99: time 50 is 0.75 s, 99 is 38 s. A rise is linear; a fall follows a curve (fast, then
  slower; about (1 - e^(-4.2 p)) / (1 - e^(-4.2))). An attack time of 0 starts at level 1. Velocity takes
  (velocity x amount) / 128 off time 1, the key ((2 key - 128) x amount) / 128 off times 2 and 4.
- **LFOs.** Every 1302 samples (41.7 ms) the 16-bit phase gains rate[r]: rate 50 is 1.58 Hz, 99 is 6.0 Hz. Rate
  modulation adds (source x amount) / 128 to r. Delay and fade last ticks of the same clock (1 ... 700: 99 is
  29 s); the fade raises the amount, its modulation adds (source x amount) / 128.
- **Pitch.** 128 units a semitone; a modulation adds (source x amount) >> 3: 127 at full source is 15.75 semitones.
  The pitch ramp starts at amount x 63 / 4 units (12.3 cents a step, scaled by velocity) and goes to 0 along the
  fall curve over its time (envelope ticks; 100 = held).
- **Filter.** c = cutoff / 99 + (2 key - 128) x key tracking / 16384 + (source x amount) / 16384, within 0..1;
  each pole a = 1 - c at 31.25 kHz (converted here to the output rate). With the exciter the plugin uses a
  resonant filter with 768 units an octave around 440 Hz; not done here.
- **Amplitude.** Level and velocity amount are linear factors. The two amp modulations make 127 - |amounts| +
  (sources x amounts) / 128, out of 127, squared: amount 127 can take the sound to silence.
- **Sequence and mix clocks.** Step durations, crossfades and mix envelope counts are ticks of a tempo clock, 24 a
  beat, at the framework's tempo (menu MIDI > Tempo, default 120) or the incoming MIDI clock (Tempo source). 120 is the
  plugin at its host's usual tempo with Wave Sequence Sync on. Its own fixed clock (sub_1800D9410: 2500 ticks a minute,
  104.17 BPM) plays when sync is off and is 13% slower: set 104 for that. User patches save the tempo.

## Estimates

Effects (below), the exciter and the mix point update rate.

## Compared with Korg's plugin (2026-12-12)

The plugin's 50 RAM1 performances against ours, C4 at velocity 100, with the effects of the plugin's state switched
off: the level gap has a median of -0.2 dB (quartiles -0.9 / +1.3), after the pan law above and the output gain
(0.29). Measured with a test patch on both sides: the filter (cutoff 8-99) is the plugin's to the dB, the part level and
oscillator level are linear, and ROM waves and coarse tuning play at the same pitch.

Open: wave sequences step and crossfade sooner in the plugin. RAM1 "Will I Dream?" moves from its first step (60
ticks) to the second at about 0.7 s at 120 BPM in the plugin, 2.2 s here. The plugin's sequence clock follows the
host tempo, but not as 24 ticks a beat with the crossfade of the step that starts.

## Effects

The performance's FX1 and FX2 types are `(byte & 63) − 2` of bytes 16 and 17 of the record (0 = off, then
Edisyn's list of 55 types). Each maps onto a VariOS reverb, chorus or multi-effect type (`fx_map` in `menu.c`): halls
→ Hall 1-3, rooms → Room 1-3, plates and spring → Plate, early reflections and gates → Non-linear, delays → Stereo /
Multi Tap Delay, choruses → Chorus 1-4, flangers → Flanger, phasers, rotary, mod-pan → their MFX, the combined
types → both. Vocoders have no input here and are off. The Wavestation's own effect parameters, wet/dry mix
included, are bit-packed per type and not decoded. The wet levels are a fixed default per type. The block can be
edited on the Effects pages, and Save cfg keeps it.

## ROM layout

`wsrom.py` documents it: the blob layout of Korg's software (`wsdatex`), the zone and sample records, the
31.25 kHz pitch rule, the single-cycle blocks, and WS.bin's own tables.

## Checks

- 2026-12-04, the plugin's cards: the PC test plays every sound of the 20 entries (11 factory banks, 6 cards, 3 test
  files): 1700 sounds, no load errors, no NaN, one silent (ROM7 Air Choir, as before). Patch 0 of each card sounds;
  C4 on CARD1 Piano measures 262.5 Hz and on CARD3 Ghostie 260.9 Hz (CARD6 Koto 1: 131.2 Hz, its coarse is -12).
  Card zones against their loop periods: within 50 cents for most tonal zones of cards 1, 3, 5 and 6. In CARD4,
  Analog 4 and PulseWave read an octave above their loop; that is what the plugin's own code gives (root key, no
  pitch word), so it is kept. Vemu test passes.
- 2026-12-04, the sample pitch word: the plugin adds each sample's first word (big-endian, 1/128 semitone) to the
  pitch; WS.bin left it out until then. 85 ROM zones have one (Choir and SynthPd2 -602, Cello and BrassEns +1536,
  Agogo +933 ...). With it, the loop period of Choir gives 7108 cents against the zone's 7109 (6639 before), and
  SynthPd2 6471 against 6471 (6001 before). Those waves now play at the plugin's pitch, some an octave from before.

- 2026-12-04, with the plugin's envelopes, LFOs, filter and amp modulation: the same result (1190 sounds, one
  silent), and the Vemu test passes.
- PC test: every sound of every bank and the test files (single 49 / 40 messages, an
  all-data 50 dump, a RAM3-only file) play under ASan. Result: 14 entries, 1190 sounds, no load errors, no NaN.
  One sound is silent: ROM7 patch 2 (Air Choir), which is in none of the repacked files, so its slot is empty.
- Pitch (render, autocorrelation, A4): Soft EP +1.0, Mr.Alto −0.5, Clarinet −0.9, SynOrch +1.7, SlowSaw (single
  cycle) +0.3 cents.
- Wave names match Edisyn's list for all 484 waves, apart from 3 spelling differences in that list.
- wsfactory.py: every part and oscillator reference in all 11 banks resolves.
- Vemu: on the emulated board it boots, the remote protocol names it, the LCD shows
  "P27 Mr.Alto / RAM2" after a program change, and a note plays at its pitch.

## Factory banks (wsfactory.py)

RAM1 and RAM2 are Korg's factory RAM. RAM3 is the SR's (the same as the EX RAM3 card). ROM11 (the original
Wavestation's ROM bank) comes from a dump sent as RAM1. ROM4-ROM10 come from Ben Hall's repacks of the SR ROM
into RAM banks (sr_01 ... sr_18). Each performance, patch and wave sequence goes back to its ROM slot by name
(Edisyn's per-bank lists). Its references are then rewritten, and the sequences' steps are renumbered into each
bank's pool.

## Not done

- The zone byte 6 ("trim", set on some ROM and card zones; the plugin reads it through a table) is not used.
- The factory banks from the DLL: its RAM1 ... ROM11 match ours by name except RAM1 perf 47 ("End Of Voltaire",
  ours "Voltare") and ROM7 patch 2 (Air Choir, empty here). ROM4-ROM11 differ byte-wise because wsfactory.py renumbers
  their references; not compared further.
- A display of the moving mix point (the pad shows the joystick, not the envelope).
- Running on the unit.

## Tools

    wsrom.py        WS.bin from the decrypted blob and the plugin's curve tables (--list: the waves); --cards:
                    CARD1.bin ... CARD6.bin, the plugin's cards (waves from the blob and the DLL, banks from the DLL)
    wsfactory.py    FACTORY.syx from the downloaded banks
    wslib.py        Wavestation SysEx and records in Python (bank numbering, references, sequence copying)
    test/render.c   PC harness: render one sound to WAV, or --all
    test/mkdumps.py test files in the other dump formats
