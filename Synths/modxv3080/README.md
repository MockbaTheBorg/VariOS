# Mod-XV3080

A player for Roland XV-3080 patches on the VariOS: the XV-3080 internal waves, the patches and rhythm sets of the
XV-5080 and JV-1080, and the SRX expansion cards. Effects are the VariOS's own reverb, chorus and MFX.

**Status (2026-12-11): version 1.00, first version. It builds for the unit and plays every patch of every bank on
the PC (`render --all`, also under the address and undefined-behaviour sanitizers); it has not run on the unit. No
real XV was compared. Filter, envelope times, LFO and level curves are measured on the Roland Cloud XV-5080 plugin;
levels are within 3 dB of it on 95 % of the patches, and the envelopes follow it on about 90 % (the first 200
XV-5080 presets compared).**

## Putting it on the unit

    make -C ../../SDK modxv3080             # Mod-XV3080.app into ModCard/
    ../../Tools/newcard                     # into the card image (the real card: Tools/mycard sync)

The card data it needs is not in this repository: [Tools/rom/modxv3080](../../Tools/rom/modxv3080/README.md) makes
it from the Roland Cloud plugins, into `RomCard/ROM/XV/`. It holds Roland data: keep it private. It takes about
450 MB.

Boot the VariOS from the card and choose **Mod-XV3080**. About 4 s after the boot screen it loads the first patch.
Play over USB MIDI (port "VariOS MIDI").

## Banks

`XV-5080` comes first: the XV-5080 plugin's list, PR-A to PR-H (896 patches, then 16 rhythm sets). Its PR-A to PR-D
are the JV-1080's patches, as on the XV-5080; the XV-3080 has the same presets. Its file also holds the internal waves
every bank plays. Then by file name: `JV-1080` (the JV-1080 plugin's 512 patches and 8 rhythm sets, on the internal waves) and the SRX cards, each
with the patches and rhythm sets its plugin lists, in the same order. A patch loads only the waves it
plays: most need 1 to 4 MB; the largest pianos need more than the sample memory (40 MB) and then play their left
waves only, or, if that is still too much, their first tones only.

A tone's wave is found by its wave group, as on the XV-5080: the internal waves are always there, and the waves of
an SRX card when that card's file is the chosen bank. A user patch whose tones use a card plays them when that card
is chosen.

A rhythm set plays a drum sound on each key from 21 to 108, with the key's own pitch, envelopes, filter, pan and up to
four velocity-switched (or random) wave layers; mute groups and single / multi assignment as on the XV. Its keys are
not edited on the panel; a user patch made from one keeps where it came from.

## Panel

As Mod-JV80. The pages:

| Pages | What they set |
|---|---|
| PERFORM, TUNING | knobs on top of the patch (cutoff, resonance, attack, release; 64 = as the patch), volume, transpose, fine tune |
| COMMON, MONO/PORTA | the patch's common part |
| REVERB, CHORUS, MFX | the VariOS effects; reverb and chorus type, level and reverb time come from the patch |
| CONTROL | the four matrix controls: source, four targets and amounts (`Ctrl` chooses) |
| TONE | which tone is edited (1-4 or all), on / off, wave group, left and right wave, gain, FXM |
| KEY/VEL | the tone's key and velocity ranges with their fades |
| PITCH, PITCH ENV | coarse, fine, random pitch, key follow, the pitch envelope |
| FILTER, FILTER ENV | filter type (LPF, BPF, HPF, PKG, LPF2, LPF3), cutoff, resonance, their velocity, the filter envelope |
| AMP, AMP ENV | level, pan, random and alternate pan, bias, tone delay, the amplitude envelope |
| OUTPUT | sends, bend / expression / hold on, and which matrix controls the tone listens to |
| LFO | the two LFOs (`LFO` chooses) |

Wave numbers are split in a range (`SetL`, 128 waves each) and a wave in it, as the XV-5080 numbers them from 1.
A tone's delay time and an LFO's rate are each two parameters, so that the PC program can set them (its values go to
127): the time 0-127 (`Delay`, `Rate`) and a note length (`DNote`, `Note`; Off = the time). Choosing a note length
replaces the time, turning the time back replaces the note length.

MENU `Voices`: 4-48, default 32 (one voice per wave; on the emulated unit a voice takes about 2 % of the CPU).

User patches: `B:\BNK\XV\User0.bnk` .. `User9.bnk`, as in the other synths. A user patch keeps the whole XV patch
and the bank file it came from. Settings: `B:\MODXV.CFG`.

## MIDI

Notes, velocity, pitch bend (range from the patch), channel pressure, expression (11), volume (7), pan (10), sustain
(64), all notes / sound off. Every controller can be a matrix control source; system controls 1-4 are CC 1, 2, 4
and 11. Program Change selects the patch of the bank, CC0 the bank (`XV-5080` = 0, then the cards by file
name; 100..109 our user banks), CC32 = 1, 2, ... patches 129, 257 and up (by 128).

## PC program

`make -C ../../GUI run`: the banks of `B:\ROM\XV\` and their patches with search, all patch parameters, writing user
patches, the unit's front panel, on-screen keyboard (look: `../../GUI/looks/modxv3080.json`). Checked against this
code on the PC (`make -C ../../GUI test-modxv3080`), not on the hardware.

## Engine

One voice per wave: a stereo tone takes two. Wave (multisample zone by key, read through a cubic B-spline, which
softens the top octave as the plugin does) -> TVF (the XV's 12 dB state variable filter: low, band, high pass,
peaking) -> TVA -> pan and effect sends. Key follows (pitch, cutoff, pan, envelope times, LFO delays) turn around
key 60 of the keyboard as the patch's octave shift moves it. Pitch, TVF and TVA envelopes with the XV's five pitch and filter levels,
two LFOs with the XV's waveforms (step included), delay, fade modes and key trigger, the matrix control (pitch,
filter, level, pan, sends, LFO depths and rates), velocity curves 1-7, key follow, bias, the tone mix table's
key and velocity fades, tone delay modes (key off ones too), FXM, mono, legato, portamento, random and alternate
pan, wave gain, resonance by velocity, the ten tone structures (tone pairs mixed, stacked through both filters,
ring modulated, boosted), as measured on the plugin.

Not played yet: the patch's multi-effect
(the VariOS MFX is the player's), the matrix control's envelope time, TMT and effect targets, the stretch tuning,
a rhythm key's pitch bend range and relative level.
