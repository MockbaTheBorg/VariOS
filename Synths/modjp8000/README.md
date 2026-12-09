# Mod-JP8000

A Roland JP-8000 on the VariOS, native SH-4 code written from the original's firmware 1.05 and sound chip programs. Its
tables and preset patches come from your own copy of that firmware; none of Roland's code or data is in this folder.

**Status: version 0.1, unfinished. Tested in Vemu only, not yet run on hardware.**

## What it needs

`B:\ROM\JP8000\JP8000.DAT`, made from Roland's JP-8000 1.05 system update
([Tools/rom/modjp8000](../../Tools/rom/modjp8000/README.md), into `RomCard/`). Then:

    make -C ../../SDK modjp8000             # Mod-JP8000.app into ModCard/
    ../../Tools/newcard                     # into the card image (the real card: Tools/mycard sync)

## What is there

| Part | State |
|---|---|
| Patches | the 128 presets and 128 user patches (below) |
| Oscillators | OSC 1 Super Saw, pulse, saw, triangle, noise, Triangle Mod, Feedback; OSC 2 pulse, saw, triangle; width and shape modulation; sync, cross and ring modulation; balance, range, fine, octave shift |
| Filter | high, band and low pass, -12 and -24 dB, its envelope and key follow |
| Amplifier | envelope and level |
| Tone | bass and treble |
| Pan | auto pan (LFO 1) and manual pan, for the whole patch; the delay stays in the middle |
| Modulation | LFO 1 (four waves, fade) and LFO 2 to pitch, filter and amplifier; pitch envelope to pitch, OSC 2 or cross modulation; mod wheel |
| Effects | the 12 multi-effects (super chorus, flanger, phasing) and delay on the effects chip, with the SDK's effects (see below) |
| Playing | 6 voices, velocity and the patch's velocity assignments, pitch bend, sustain pedal, mono, legato, portamento |
| Performances | the 64 factory performances and the initial one: two parts, each with its own patch (OSC to effects, mono, pan, tone), single, dual and split key mode, split point, part detune (dual), voice assign, part transpose, the arpeggiator settings and its destination (below) |
| Arpeggiator | up, down, up and down, random; the 90 beat patterns; 1 to 4 octaves; hold (below) |
| MIDI | the JP-8000's controller numbers for the patch (CC 4-95), CC 1, 64, 65, 120, 123; bank select and Program Change; SysEx (below) |
| Panel and PC program | the parameters the engine plays (`GUI/looks/modjp8000.json`); a patch is stored to a user slot from the menu (Store) or the PC program |

## What is not there yet

A preset whose name ends in `~` uses something that is not written; no preset does now.

Not there at all: RPS, motion
control, the controller assignments of the ribbon and pedal, the performance's output assign, pedal assign, part MIDI
channels and the trigger section; user performances (a performance is read from the data file and
cannot be stored).

## Patches and SysEx

Program Change 0-127 picks a preset; with CC 32 at 1 a performance (0-64), at 2 a user patch (as the other synths; bank select MSB 80
still picks a user patch, as the original's). The panel's SOUND screen has the three lists, 000 presets, 001 performances, 002 user
patches, and the PC program's list is in that order. A performance's parts are the upper (the patch the panel edits when PERFORM > Part
is Upper) and the lower; every parameter, controller and SysEx edit goes to the part picked there. The keyboard (the synth's
MIDI channel) plays the upper part in single mode, both in dual, and the lower part below the split point and the upper
from it in split. Part MIDI channels are not used: the original's parts listen on their own channels, here the synth's one.

Voices: the original has 8, 2 to 6 of them in the upper part (voice assign) and the rest in the lower in dual and split. Here
there are 6 and the same split scaled to them (upper 2-5, lower 4-1). One multi-effect and one delay serve both parts (the original has one of each per part). The multi-effect is the upper part's,
or the lower's when the upper has none. The delay takes the settings of the part whose echoes repeat more (feedback), else the
upper's, and each part sends by its own delay level: GR-300 Solo's fading echoes come from its lower part. Performances whose
parts have different effects still sound different in them.

Bank files: every other `.syx` file in `B:\SYX\JP8000\` is a bank of up to 128 patches (data sets to the user patch addresses, as
USER.syx has them), read only. Home's right field picks the file, list 003 holds its patches, CC 32 at 3 plus Program Change picks
one (the first CC 32 = 3 Program Change loads the first file if none is loaded). A librarian patch file converts with
`python3 Tools/rom/modjp8000/jp8000pat.py FILE.pat` (to `RomCard/SYX/JP8000/`; the librarian's records lack the byte 0x9F of
firmware 1.05, which is added as 0). The PC program lists them as Mod-M1 does its banks: the entries are "Presets" (factory sounds,
performances, user patches) and the bank files; opening one loads it and lists its patches. The bank chosen is not remembered after a restart.

The user patches are in `B:\SYX\JP8000\USER.syx`, in the JP-8000's own dump format. A dump of your unit's user
patches can be copied there. **When the synth writes the file, only user patches are kept**: keep a copy of a file that
holds performances or system data.

SysEx, as the original's (model `00 06`):

* data set (`12`) to the playing patch (`01 00 40 00`, whole or single parameters), the lower part's patch
  (`01 00 42 00`), the performance's key mode, split point, part detune and voice assign (`01 00 00 10, 11, 13, 16`), the
  arpeggiator, the parts' transposition (`01 00 10 03`, `01 00 11 03`) and to user patches (`02 00 00 00`, then every
  `02 00`); user patches received this way are saved;
* data request (`11`) for the playing patch, the lower part's patch or user patches; the replies go to USB.

The rest of the performance and the system settings are not there: their messages are ignored. Whole dumps and the
replies are byte exact against JE-8086's.

## Compared with the original: performances

Against JE-8086 on the 48 dual and split factory performances (arpeggiator, effects, LFOs, pan and the rest neutral, both parts
played as the keyboard would): level within 2.5 dB on all but Entropy (-4.3), mean third-octave difference 0.3 to 4.7 dB,
median 1.5 dB, Entropy 6.9. The worst are patches with ring modulation, cross modulation or noise, which differ in
single mode too. The detune is exact (+-25 cents, the original's tables as a formula).

## Arpeggiator

In a performance the arpeggiator plays the part its destination names (PERFORM > ArpTo: upper, lower, both). In dual mode every
key feeds it and the other part is silent; in split mode the keys on the destination's side feed it (the left hand, for a lower
destination) and the other side plays as usual, hold keeping only the arpeggiated keys; single mode plays the upper part.
Measured on JE-8086: dual destination 0 plays the upper part, 1 the lower, 2 both; in split JE-8086 receives the keys on one
channel and arpeggiates the lower part, so the free right hand is from the original's manual, not measured.

On the ARPEGGIO page. It takes the notes of the synth's MIDI channel (the original takes its own keyboard, or the
Remote Control channel). The tempo is the framework's (MENU > MIDI > Tempo, or MIDI clock). Its settings belong to the
synth, not to a patch, and are saved with the settings; a data set to the performance's common block (`01 00 00 17` to
`1B`, tempo at `22`) changes them. The beat patterns and their names are in `JP8000.DAT`. Loading a patch ends
a running arpeggio.

Notes and timing match JE-8086 in the cases compared: all four modes, ranges, hold, and patterns of several kinds.

## Effects

These are the SDK's effects, set up to resemble the original's, not its programs.

* Delay: the five types, with the original's times (within 11 ms), echo level and square laws, measured on JE-8086.
* Multi-effect: the SDK's hexa chorus for the four super choruses, its stereo flanger for the flangers and its analog
  phaser for the phasings, set so that the level a held chord gains and its stereo width at levels 64 and 127 are
  within 1 dB and 3 dB (flanger deep, 5 dB) of the original's. The speeds are guesses, and the sound of the effects is
  not the original's: compare by ear. The effect is in front of the pan, and the delay takes the dry sound.

## Compared with the original

Against gearmulator's JE-8086 on the 123 presets without the Feedback oscillator, with effects, pan, portamento and mono switched off
on both sides: level within 1 dB on 101 of them, median third-octave difference 1.0 dB. Pitch over time with
portamento, mono and legato follows JE-8086's.

Largest differences, in dB per third octave: Velo FX Percs 7.1, Fine Wine 4.0, Ozone 3.8, Chimey 3.6, Snowman 3.5,
Rough Day 3.5, Sonar Ping 3.2, Resorelease 3.1. With bass and treble on, Wall Bob (3.4) and Org/Rotary>Ribon (3.9)
belong here too; both differ with them flat as well.

* Resorelease (ring modulation) moves between 1.2 and 3.1 dB with the oscillators' start phase alone.
* Ozone, Chimey, Snowman, Sonar Ping, Rough Day use resonant noise, which alone moves 1 to 2.9 dB from one take to another.
* Velo FX Percs matches within 1 dB on held notes and not on its short percussive ones; cause not found.
* Fine Wine: cause not found.
* Feedback oscillator (OSC 1 waveform 3; 5 presets, 2.1 to 3.9 dB per third octave, +2 dB in level): the oscillator is bit
  exact against the sound chip's program in the interpreter of gearmulator, and its three controls are the chip's
  (control 1 and 2 as measured on the chip, the delay as 2^33 / step, within 0.07 %), but with strong feedback it does not
  settle into one periodic sound, so two takes of the same note differ, in the original as well as here.
* Where oscillators are locked in pitch (ring modulation, sync), their relative phase changes the result. It is as
  arbitrary on the original: Moody Organ is 2 dB quieter here than on JE-8086 at the phase this engine starts with, and
  within 0.4 dB at others.

In Vemu, six plain voices take up to 81 % of a block. Cross modulation or noise cost much more (sync and ring modulation some),
and the engine, which drops a voice at 85 %, then plays about five.

## Files

| File | What |
|---|---|
| `dsp.h` | one voice at 88.2 kHz, 32-bit integer |
| `control.h`, `control_tables.h` | envelopes, cutoff, level and note setup, as the original computes them |
| `engine.c` | voices, MIDI, render |
| `store.c` | the data file and the patch that plays |
| `sysex.c` | user patches and SysEx |
| `arp.c` | arpeggiator |
| `effects.c` | the patch's effects on the effects chip |
| `menu.c` | front panel, settings, remote control |

Settings (channel, voices, knob mode, volume, transpose, current preset) are saved to `B:\MODJP8000.cfg`.
