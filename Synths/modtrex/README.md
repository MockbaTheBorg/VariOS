# Mod-TRex

A Korg TRITON Extreme player for the VariOS: the TRITON Extreme's own PCM (internal 32 MB and the eight built-in
EXB-PCM expansions) plays its programs, drum kits, combinations and arpeggio patterns, read from TRITON `.PCG` files
on the card. Effects are the VariOS's own reverb, chorus and multi-effect, chosen by the TRITON effect types.

**Status (2026-12-04): version 1.00. PC tests and Vemu only; not run on the unit. No TRITON was available, so the
sound is not compared with one: pitch and sample data are checked against the ROM itself (see "Checks"). The filter
and the filter EG are Korg's TRITON Extreme plugin's (see "Filter"); pitch and amp EG times, levels, LFOs, amp
keyboard tracking and the effects are estimates (see "Estimates").**

## Files on the card

    B:\Mod-TRex.app
    B:\ROM\TRITON\INT.bin      internal PCM (42.9 MB, with the GM bank and GM drum kits): needed
    B:\ROM\TRITON\PIANO.bin    EXB-PCM regions, 13.5-21.3 MB each: optional; a sound that uses a missing one
    B:\ROM\TRITON\NEW1.bin     plays without those oscillators, and the LCD shows "Needs PIANO.bin" (for example)
    B:\ROM\TRITON\NEW2.bin
    B:\ROM\TRITON\BEST.bin
    B:\ROM\TRITON\ORCHS.bin
    B:\ROM\TRITON\ORCHB.bin
    B:\ROM\TRITON\VINT.bin
    B:\ROM\TRITON\SYNTH.bin
    B:\PCG\TRITON\FACTORY.PCG  the factory programs, combinations, kits and patterns (from the TRITON Extreme editor)
    B:\PCG\TRITON\*.PCG        user files: each one is a list entry, loaded over the factory data

    make -C ../../SDK modtrex               # Mod-TRex.app into ModCard/
    ../../Tools/newcard                     # into the card image (the real card: Tools/mycard sync)

The card data it needs is not in this repository: [Tools/rom/modtrex](../../Tools/rom/modtrex/README.md) makes it
from files you own, into `RomCard/`. It holds other companies' data: keep it private.

Installed in `ModCard/` on 2026-12-04 (all nine ROM files, 213 MB, and FACTORY.PCG); the card itself was not synced.
`ModCard` is then 863 MB: on a FAT16 card (2 GB at most) it still fits.

The `.bin` and `.PCG` files hold Korg data: keep them private.

## Sample memory

The bare runtime gives one allocation of about 54 MB. The banks (programs, combinations, kits, patterns, twice: the
factory copy and the current file) take 4.5 MB, the ROM tables about 1 MB; the rest (about 49 MB) is a sample cache.
A sound loads only the samples its multisamples and drum keys use (the TRITON's ROM is 213 MB in all): on a sound
change the loader reads the missing ones from the card, dropping the samples of the oldest sounds when room is
needed. A factory piano program needs about 22 MB (a few seconds at the card's 1 MB/s; the LCD shows
"Loading NN%"), sounds sharing samples with the last ones load at once. A combination that needs more than the cache
shows "Cache full" and plays what fitted. MENU `Cache` shows MB used.

## Banks and PCG files

The list: the factory banks `BankA`..`BankD`, `BankG (GM)`, `Bankg(d)` (the GM drum programs), `BankH`..`BankN`
(the TRITON's EXB banks A-G), then the user `.PCG` files by name. Factory bank E (init programs only, as in the
plugin, which lists no bank E) is not an entry; a user file that holds bank E shows it. Each entry has 128 programs then 128 combinations
(GM: programs only). A user file replaces whatever banks it holds (programs, combinations, drum kits, patterns) over
the factory data and its entry shows the first program bank it holds. PCG chunks read: `PBK1`, `CBK1`, `DBK1`,
`ABK1`; MOSS banks (`MBK1`, bank F) and global / sequencer data are skipped. A combination timbre set to a MOSS
program (bank F) is silent. GM variation programs (bank g(1)..g(9)) fall back to the capital G program when there is
no variation.

## Panel

    P:Noisy Stabber        P = program, C = combination; "?" while browsing
    BankA                  entry; "Loading 40%", "Needs BEST.bin" or an error while it applies

VALUE browses, ENTER loads. Pages: SOUND, FILTER (cutoff, resonance, filter EG intensity: 64 = as the sound),
ENVELOPE (attack, decay, release: 64 = as the sound), ARP (Sound / Off / On; gate, 64 = as the
pattern), TUNING (volume, transpose, fine tune), then the effect pages. The tempo is the framework's (MENU > MIDI >
Tempo, Tempo source): loading a sound writes its tempo there, user patches save it. The arpeggiator and tempo-synced
LFOs follow it, or the incoming MIDI clock.
MENU: `User bank`, `Load patch`, `Save patch`, `Rename`, `Revert`, `Delete`, `Init patch` (our user banks), `Bank/PCG`, `Prog/Combi` (jump between the two lists), `MIDI Ch`, `Voices` (4-64, default 40), `Knob mode`,
`Cache`, `Save cfg` (`B:\MODTREX.cfg`: channel, voices, knobs, the panel values, entry and sound), `Panic`.

## MIDI

Notes, velocity, poly and channel pressure, pitch bend (the program's joystick X range, or the combination timbre's
bend range), volume (7), expression (11), sustain (64), all sound / notes off, reset controllers.
The AMS sources read their controllers: CC1 (JS+Y), CC2 (JS-Y), CC4 (pedal), CC16 (ribbon), CC17/19/20/21 (knobs
1-4), CC18 (slider), CC64-67, CC80-83, tempo.
Program Change selects the sound: CC0 = list entry (from 0), CC32 = 0 programs, 1 combinations.
CC 74 / 71 / 79 cutoff, resonance, EG intensity; 73 / 75 / 72 attack, decay, release; 22 / 24 arp mode,
gate; 14 / 15 / 25 volume, transpose, tune; the effect CCs as the other synths (`SDK/api/fx.h`).
With a MIDI channel set, a combination plays each timbre on its own channel, and timbres set to the global channel on
the set channel; omni plays all timbres from every channel.

## Engine

Each oscillator of a note is a voice: multisample zone (velocity switch between the high and low multisample,
velocity zone, start offset, reverse) -> filter (24 dB low pass with resonance, or 12 dB low pass then 12 dB high
pass; see "Filter") -> amplifier -> pan and the two effect sends. Pitch, filter and amp EGs,
two LFOs per oscillator (all 21 waveforms, key sync, delay, fade, tempo sync, offset) and the AMS sources (TABLE 1
**1-4, all 43) are updated per 32-frame block. Programs: single, double, drums (kit keys with their own pitch, level,
pan, sends, attack / decay / cutoff / resonance offsets, exclusive groups, note-off receive); poly / mono, legato,
portamento, hold, key-on delay including Key Off. Combinations: up to 8 timbres with key and velocity zones (and
crossed zones), transpose, detune, volume, pan, sends, delay, OSC select, mode override, portamento.
The arpeggiator runs A and B (combinations assign timbres to either): the five preset patterns (up, down, alt 1,
alt 2, random) and the 507 user patterns (as played, fill, running up, up & down; octave motion up / down / both /
parallel; fixed notes, per-step pitch, gate, velocity, flam), resolution, octaves, gate, velocity, swing, sort, latch,
keyboard (the keys also play), top / bottom key and velocity.
CPU guard: when a block takes over 80% the voice limit drops and the quietest voice fades.

## Filter

From Korg's TRITON Extreme plugin (TRITON_Extreme.dll, decompiled 2026-12-04). The tables it uses are copied from the
user's TRITON Extreme software into INT.bin's FLT1 block by `trexrom.py` (`filter_block`); none is in our source.

- Cutoff sum, in frequency steps (frequency 0..99 = steps): the frequency; 0.3384 steps a semitone of the note above
  25 (always on; the note with octave and transpose); keyboard track ramp (ramp low x (key low - note) below key low,
  ramp high x (note - key high) above key high) x intensity x 330 x 258 / 16384 / 32767; filter EG level x (63 x EG
  intensity + velocity x velocity intensity / 2 + AMS) x 330 / 64 / 32767; AMS 1 and 2, intensity 99 at a full source
  = 99 steps; a drum key's cutoff offset. Ramps +43 / -43 at intensity 50 cancel the note's follow. LFO amounts are
  still estimates (`LFO_UNITS`).
- Index = sum x 41.37 into the 514-entry pole table (48 kHz, steps of 8); above 4095 the filter is open. The pole is
  taken to 44.1 kHz with the same time constant. Pole, gain and feedback move linearly over each block.
- 24 dB low pass: input x gain, u = in - k x y4, four one-pole stages y = u - (u - y) p, the first two outputs
  doubled, every stage clipped at full scale. Resonance 332 a step (+ AMS), k limited by the pole (reso_max table),
  gain = trim x reso_gain(resonance) x (k / 2 + 2048) (trim 99 = full; at resonance 0 the DC gain is 0.8).
- 12 dB low pass + 12 dB high pass: two such low pass stages, then two one-pole high passes with filter B's pole;
  gain trim 99 = 0.2.
- Filter EG: levels x 330, a tick every 768 samples at 48 kHz. A rising segment adds a step a tick (eg_rise by time,
  x eg_mod by time modulation), a falling one multiplies its distance by a factor a tick (eg_fall by time and 8
  modulation columns). Level modulation adds intensity x source x 667 >> 14 (a full source 12288: intensity 42 at
  velocity 100 adds 50 levels); time modulation switch "+" slows, "-" (2 or 3) speeds. Knobs as the plugin's: attack
  only shortens; decay (decay and slope times) and release towards 99 / 90.
- The amp EG's level modulation is also additive, as the plugin's; its times are still estimates.
- Compared with the plugin (Bank A P002 Jazz/Rock Piano, C4 velocity 100): spectral centroid 429 / 425 / 358 Hz at
  0-0.1 / 0.1-0.4 / 0.4-1 s, the plugin 445 / 443 / 380.
- Level (2026-12-12): Bank A P000 BD Grand Concert, the plugin with its effects, master EQ and ValveForce switched off
  in its state (the only program its offline render plays), keys 36-84 at velocity 40, 100 and 127: ours was 4.4 dB
  low on average (the earlier 12 dB included the EQ and ValveForce). The output gain is now 0.58: within ±3 dB at
  every key and velocity. Below the velocity switch (the mf multisample) ours stays brighter than the plugin at
  velocity 40 even with every filter modulation off (centroid 734 / 501 Hz at C4); not found yet.

## Estimates

No TRITON was measured; these come from the parameter ranges, Korg's Parameter Guide and the factory sounds
(constants at the top of `engine.c`):

| What | Estimate |
|---|---|
| pitch and amp EG time 0-99 | 0.01 s x 2^(v/10): 50 -> 0.32 s, 90 -> 5 s, 99 -> 9.4 s |
| LFO frequency 0-99 | 0.0586 Hz x 2^(v/11): 68 -> 4.3 Hz, 99 -> 30 Hz |
| filter LFO intensity 99 | 40 frequency steps |
| amp keyboard ramp 99 | 12 dB an octave away from key low / key high |
| amp velocity intensity 99 | 36 dB range |
| zone level byte (signed, 0 on most zones) | 0.25 dB a step |
| LFO intensity bytes, pitch EG intensity | TABLE 1 **1-7 (exact, from the MIDI implementation) |
| portamento 127 | 3 s (square law) |
| drum level / attack / decay offsets | 2^(v/33) gain, 2^(v/32) time |

## Effects

The TRITON has 5 insert effects and 2 master effects (102 types, MIDIFX.TXT); the VariOS has one reverb, one chorus
and one multi-effect. Master effect 1 and 2 go to the VariOS reverb or chorus by type (reverbs and delays to the
reverb, choruses / flangers / short delays to the chorus) with the program's send 1 / 2 levels and the effect's
return as wet level. The first insert effect on the sound's bus picks the VariOS multi-effect type (amp sim,
EQ, wah, phaser, rotary, tremolo, distortion, pitch shifter, delays, ...); other insert effects are left out.
Effect parameters are the VariOS's defaults, not the TRITON's.

## ROM layout (found 2026-12-04)

`trexrom.py` reads the decrypted PCM of Korg's TRITON Extreme editor/plug-in (222.8 MB) and the tables in its
executable. Sample records are 28 bytes; addresses are word addresses packed into bank bits (see its docstring);
pitch is a signed word in 1/128 semitone against 48 kHz (-187 = 44.1 kHz, -898 = 32 kHz). The multisample sample
number in the program is 10 bits: TABLE 1 says bits 0-6 of byte 230, but bit 6 is the reverse switch (fixed
2026-12-04: "Wormhole Piano" was silent).

## Checks

- Rendered A4 (440 Hz) of 11 programs across banks A, B, C, D, E, G, J: within 3 cents (pianos stretched up to +9).
- The sample rate read from the pitch word matches the period measured by autocorrelation on 400 samples.
- PC test: every sound of the 13 factory entries and of a user PCG (bank A renamed): 3328
  sounds, 4 notes each with controllers, under ASan/UBSan; no NaN, no load errors. 8 are quiet (with the plugin's
  filter, 2026-12-04): 7 slow-attack choirs and pads (the test notes are 116 ms) and Reverse Cymbal. The other 6
  quiet sounds of the earlier runs were in factory bank E, no longer listed.
- The arpeggiator: programs with the arpeggiator on step at the set tempo (16ths at 132 and 181 BPM, 8ths of the
  drum pattern at 89), the UP preset plays C-E-G-C.
- The sample cache: the full test cycles the 49 MB cache many times (dropping the oldest sounds, compacting).
- Vemu (2026-12-04): boots from ModCard's INT.bin and FACTORY.PCG, the remote names
  it, CC0/CC32/Program Change select A008 "70's E. Grand", a C4 is heard at its pitch. Loader state over the remote
  BROWSE request: 50,411 KB cache.

## Not done

MOSS (bank F programs, the EXB-MOSS board); the TRITON's own effects and their parameters (one insert effect is
mapped, as a type); the drum kit's per-key filter / EG offsets beyond attack, decay, cutoff, resonance; the
sequencer and the global data of PCG files; editing and saving PCG data; the vector-type random LFO waves (they play
as sample-and-hold).

## Tools and files

| File | Role |
|---|---|
| `trexrom.py` | the TRITON Extreme editor's PCM and executable -> `ROM/TRITON/*.bin` (TRX1 format in its docstring; INT.bin carries the filter and EG tables), `PCG/TRITON/FACTORY.PCG` |
| `engine.c` | voices, AMS, filters, drums, combinations, arpeggiator, MIDI, render; the estimates at the top |
| `store.c` | ROM tables, sample cache, PCG parser, entry list, sound selection, effect mapping (integer) |
| `menu.c` | panel, parameters, remote browser, settings file |
| `modtrex.h` | shared declarations, program / combination / kit / pattern byte offsets (TABLE 1, 3, 7, 8) |
| `test/render.c` | PC harness: `VA_ROOT=build build/render ENTRY SOUND out.wav BLOCKS < events`, or `--all` |
| `test/pitch.py` | f0 of a rendered note against its MIDI note |
| `test/mkpcg.py` | a user PCG for the tests |

PC program: `GUI/looks/modtrex.json` (tabs Panel and Effects; file-player sidebar). 
