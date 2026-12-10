# Mod-Virus

An Access Virus C on the VariOS: its 768 factory patches and its single-mode SysEx and controllers, on our own SH-4
engine, fitted to renders of the original (the Osirus plugin). No Access code and no emulator code is in the program.

**Status: version 0.1, tested in Vemu only. Not yet run on hardware.**

## What it needs

`B:\ROM\VIRUS\VIRUS.DAT`, made from your own Virus C ROM ([Tools/rom/modvirus](../../Tools/rom/modvirus/README.md),
into `RomCard/`). Then:

    make -C ../../SDK modvirus              # Mod-Virus.app into ModCard/
    ../../Tools/newcard                     # into the card image (the real card: Tools/mycard sync)

The file holds the factory patches and data measured from the original: **keep it private, never commit it**.

## Using it

| Control | Action |
|---|---|
| VALUE on the patch screen | browse the patches (banks of 128: the 768 factory ones, plus any banks `VIRUS.DAT` adds, up to 1024; `Tools/rom/jmj/jmjbanks.py` adds the Jarrelook banks G and H from `RomCard/SYX/VIRUS`), ENTER loads |
| C1-C3 on the patch screen | cutoff, resonance, filter envelope amount |
| `<CURSOR` / `CURSOR>` | knob pages |
| MENU > Edit | all parameter pages: every patch byte the engine reads (174), grouped as FILTER, OSC 1-3, LFO 1-3, VELOCITY, DELAY, CHORUS, PHASER, DIST, EQ, ARP and the six matrix SLOTs |
| MENU > Disk | User bank, Load patch, Save patch, Rename, Revert, Delete, Init patch (the standard flow, `../../SDK/api/patch.h`) |
| MENU > MIDI, System | channel, knob mode, voices, save settings |

Our user patches: the open user bank (U001-U128), one of `B:\BNK\VIRUS\User0.bnk` .. `User9.bnk`, each patch the
whole patch with volume and transpose; the factory patches are the sources (no Factory bank). Program change with
CC 0 = 100..109 plays user bank User0..User9.

Settings (channel, voices, knob mode, volume, transpose, current patch) are saved to `B:\MODVIRUS.cfg`.

The PC program shows the same parameters with `GUI/looks/modvirus.json` (tabs: Oscillators, Filters,
Modulation, Matrix, Effects, Arp). Each parameter's id is its patch byte (page A 0..127, page B 128..255). Modulation destinations show as short
names on the unit and in the program; the engine's numbers are the Virus's. Edits change the playing sound; Save patch
keeps them in a user patch, loading another patch discards them. Saturation curves marked `*` are not in the engine.

Tempo is the framework's (MENU > MIDI > Tempo, or Tempo in the PC program's header): loading a patch writes its tempo
there. Arpeggiator, clocked LFOs and delay follow it, or the incoming MIDI clock (Tempo source).

MIDI follows the Virus: CC 32 + Program Change select bank 0-5 and patch; controllers 5-119 write page A of the
patch; polyphonic pressure writes page B; SysEx single dumps (to the edit buffer) and parameter changes
(`F0 00 20 33 01 dd 70|71 pp nn vv F7`) are taken. One part only (no multi mode).

## What is and is not there

| Part | State |
|---|---|
| Oscillators 1 and 2: spectral waves, saw, pulse, sync, FM; sub, osc 3, noise, ring | there |
| Filters: both 2-pole multimode, serial 4 / 6, parallel, split; balance, keyboard follow, envelopes | there |
| Saturation curves 1-9, distortion curves 1-11 | there; saturation 7-9 and distortion 6-11 approximate |
| Saturation curves 10-14 (filters), 23 factory patches | missing |
| Envelopes (with sustain time), 3 LFOs including the wave shapes, modulation matrix, velocity, punch | there |
| Arpeggiator: 64 patterns, modes, octaves, hold, length, swing | there; it runs at the tempo, but is not locked to the MIDI clock's beat |
| Unison | the original has up to 16 voices a note; here up to 6, from the same pool, at the same level |
| Chorus, delay, phaser, analog boost | ours, approximate |
| Reverb | the VariOS's own hall on the effects chip; the room types differ in level only |
| Three-band EQ | there |
| Vocoder, input processing, filter 1 "analog" modes | missing |
| Multi mode (16 parts) | missing |

In split mode filter 1 (oscillator 1 and the sub) plays on the left and filter 2 (oscillator 2, oscillator 3 and the
noise) on the right.

## How close it is

Measured in Vemu against the original on 2026-12-07: the same patch by SysEx, the same notes, arpeggiator off.
"Spectrum" is the difference between the two sounds in third-octave bands over time, "envelope" the difference between
their loudness curves. Lower is better. Level and spectrum are medians over the patches, envelope is the mean.

| Test | Level | Spectrum | Envelope |
|---|---|---|---|
| 96 factory patches, effects off | 0.9 dB | 5.1 dB | 2.0 dB |
| 96 factory patches, effects on | 1.0 dB | 5.9 dB | 3.0 dB |

The output has a small high shelf that makes up for about 2 dB lost at the top in the VariOS's output path as Vemu
models it; whether the unit loses the same is not yet known. Duller than the original still: 096 Rezzer2, 177 HissPad,
327 Plead, 435 HarmonixJS, 450 MajorityJS, 615 Stratus.

Read this as: many patches sound very near, most are recognisably the same sound, and some are clearly different.
Single patches can be 10 dB or more off in level or in some band (096 Rezzer2 is one). Repeated runs move by a few
tenths of a dB, because free-running oscillator and LFO phases are random on both sides.

## CPU and voices

Load as Vemu counts it (an estimate; hardware may differ). The synth lowers its own voice limit to stay under 85 %.

| Patch, 8 keys held | Load | Voices |
|---|---|---|
| Init (one oscillator) | 41 % | 8 |
| 000 AutoBendBC | 74 % | 7 |
| 259 AmbientFXJ | 77 % | 9 |

Expect about 7 to 11 voices on heavy patches, far fewer than the original has.

## Hardware test

1. Boot from the card, choose Mod-Virus: patch screen `000:000 AutoBendBC`.
2. Play a few patches. Note MENU > Load: CPU %, voices and voice limit with 8 held notes.
3. Reverb patches: audible, level sensible, no dropout on patch changes.
4. An arpeggiator patch, with one key and with a chord.
5. Save cfg, power off and on: same patch, channel, voice count.
