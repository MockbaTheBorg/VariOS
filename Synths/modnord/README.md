# Mod-Nord

A Clavia Nord Lead 2x on the VariOS: its 396 factory sounds, its controllers and its single-sound SysEx, on our own
SH-4 engine, fitted to renders of the original (the NodalRed2x plugin). No Clavia code and no emulator code is in the
program.

**Status: version 0.1, tested in Vemu only. Not yet run on hardware.**

## What it needs

`B:\ROM\NORD\NORD.DAT`: your own factory sounds ([Tools/rom/modnord](../../Tools/rom/modnord/README.md) makes it,
into `RomCard/`). The engine needs no wave or ROM data. Then:

    make -C ../../SDK modnord               # Mod-Nord.app into ModCard/
    ../../Tools/newcard                     # into the card image (the real card: Tools/mycard sync)

The file holds Clavia's factory sounds: **keep it private, never commit it**.

## Using it

| Control | Action |
|---|---|
| VALUE on the sound screen | browse the sounds, ENTER loads |
| C1-C3 on the sound screen | cutoff, resonance, filter envelope amount |
| `<CURSOR` / `CURSOR>` | knob pages |
| MENU > Edit | every byte of a sound: OSC, MIXER, FILTER, the three envelopes, LFO 1, LFO2/ARP, VOICE, four MORPH pages, TUNING |
| MENU > Edit > REVERB, CHORUS, MFX | the SDK's effects on the effects chip (see `../../SDK/api/fxstd.h`); the sound goes to the chip as it leaves the synth, so the sends are global, not per sound. Kept in the settings file, not in the sound |
| MENU > Disk | User bank, Load patch, Save patch, Rename, Revert, Delete, Init patch (the standard flow, `../../SDK/api/patch.h`), Arp hold |
| MENU > MIDI, System | channel, knob mode, voices, save settings |

Our user patches: the open user bank (U001-U128), one of `B:\BNK\NORD\User0.bnk` .. `User9.bnk`, each patch the
whole sound with volume, transpose, bend range and the effects; the factory sounds are the sources (no Factory bank).
Program change with CC 0 = 100..109 plays user bank User0..User9.

`NORD.DAT` may hold more banks of 99 after the four factory ones (up to 8): `Tools/rom/jmj/jmjbanks.py` adds the
Jarrelook banks E and F from `RomCard/SYX/NORD`. Nord Lead sounds have no names. Sound 11 of bank 2 shows as `002:010 Nord C11`: banks A to D of 99 sounds each.

Settings (channel, voices, knob mode, volume, transpose, bend range, current sound) are saved to `B:\MODNORD.cfg`.

The PC program shows the same parameters with `GUI/looks/modnord.json` (tabs: Sound, Modulation, Morph). Edits change
the playing sound only: they are not stored, and loading a sound discards them.

MIDI follows the Nord Lead: CC 32 (bank 0-3) + Program Change (0-98) select a sound; the Nord's controllers write the
sound; CC 1 is the mod wheel, CC 64 sustain; a single-sound dump (`F0 33 dd 04 tt ss <132 bytes> F7`) is played, not
stored. Pitch bend range is a setting, 2 semitones by default.

**Morph** works as on the original: each continuous parameter has an amount that is added as velocity rises, or as the
mod wheel moves when the wheel is set to Morph.

## What is and is not there

| Part | State |
|---|---|
| Oscillators: pulse, saw, triangle, sine, noise; mix, FM, sync, ring | there |
| Filters: low pass 12 and 24, high pass, band pass, notch + low pass; keyboard tracking, velocity | there |
| Distortion | there, approximate |
| Filter, amplifier and modulation envelopes; LFO 1; LFO 2 modes; morph | there |
| Arpeggiator: up, down, up and down, random; range; hold | there; it runs at LFO 2's rate, not at the MIDI clock |
| Mono, legato, poly; portamento; unison | there |
| Four-slot performances (layers, splits), percussion kits | missing |
| Storing sounds | missing |
| Reverb, chorus and multi-effect (SDK effects chip; CC 91 / 93 sends, NRPN for the rest) | there; the original has none |

## How close it is

Measured in Vemu against the original on 2026-12-07: the same sound by SysEx, the same notes. "Spectrum" is the
difference between the two sounds in third-octave bands over time, "envelope" the difference between their loudness
curves. Lower is better. Level and spectrum are medians over the sounds, envelope is the mean. The "against itself"
rows compare two renders of the original: its LFOs run free, so a copy cannot be expected to score better.

| Test | Level | Spectrum | Envelope |
|---|---|---|---|
| 96 factory sounds, arpeggiator off | 1.0 dB | 5.7 dB | 2.3 dB |
| another 96, arpeggiator off | 0.9 dB | 5.3 dB | 2.1 dB |
| the original against itself (first 96) | 0.4 dB | 4.9 dB | 1.9 dB |
| 44 arpeggiated sounds | 1.1 dB | 6.7 dB | 3.2 dB |
| the original against itself (those 44) | 0.2 dB | 4.6 dB | 1.5 dB |

Read this as: most sounds are very near, and some are clearly different (10 dB or more off in some band). Known weak
spots: distortion, very high resonance, and frequency modulation by an oscillator tuned far down.

The output has the same small high shelf as Mod-Virus, against the VariOS's output path as Vemu
models it; whether the unit loses the same is not yet known.

## CPU and voices

Load as Vemu counts it (an estimate; hardware may differ), about 5 % a voice. The synth lowers its own voice limit to
stay under 85 %. The default limit is 16 voices, the most is 20, as many as the original has.

Unison uses 2 voices a note in poly mode and 4 in mono and legato, as the original does. Most factory sounds have
unison on, so expect 8 keys with them.

## Hardware test

1. Boot from the card, choose Mod-Nord: sound screen `000:000 Nord A01`.
2. Play a few sounds. Note MENU > Load: CPU %, voices and voice limit with 8 held keys.
3. An arpeggiator sound, with one key and with a chord; Arp hold.
4. Mod wheel on a sound that morphs.
5. Save cfg, power off and on: same sound, channel, voice count.
