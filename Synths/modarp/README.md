# MOD-ARP

Voice after the ARP Odyssey, polyphonic or duophonic, with the filter of any of the three revisions. It is a
separate engine (`engine.c`, oscillators in `odyosc.h`); panel, menu, bank, effects, remote protocol and the CPU
guard work as in MOD-CZ (`../modcz/README.md`), so only the differences are listed here.

**Status: version 0.1, tested on the PC only. Not yet run on hardware; CPU load not measured.**
Card file `Mod-ARP.APP`. User patches in `B:\BNK\Mod-ARP.bnk` (an older `B:\BNK\Mod-ARP.bnk` still loads and moves there at the next save). PC program: `make -C ../../gui run`.

## Sources

There is no reference implementation. The layout of the controls, the switch positions and the ranges come from:

- the original owner's manual (Korg's reprint, "ARP ODYSSEY Owner's manual (Original)"): the keyboard's two
  control voltages, sync, the S/H mixer and its routing to VCO 2 and the VCF, the repeat switches;
- Korg's ARP Odyssey reissue specifications: envelope times, pulse width and PWM ranges, the frequency shifts of
  the modulation sources, VCF range and slopes (I: 12 dB/oct, II and III: 24 dB/oct), Q up to 30, LF range
  of VCO 1, digital ring modulator on the two square waves, low-note / high-note priority.

The service manual's schematics were not available as text. The filters are therefore modelled by topology and
specification (2-pole state-variable, 4-pole ladder), not part by part. Expect the character to differ from a
real unit, most of all in the 4075; tuning against recordings of real units is still to do.

## Signal path (per voice)

VCO 1, VCO 2 (saw and pulse each, band-limited) and noise → audio mixer (noise or ring modulator, VCO 1 saw or
pulse, VCO 2 saw or pulse) → VCF → HPF → VCA. S/H mixer → sample and hold → lag → modulation. One LFO for all
voices (sine and square).

| Part | MOD-ARP |
|---|---|
| VCO 1 | Coarse ±48 semitones (LF mode: 0.2–20 Hz, keyboard off), Fine ±1 semitone, pulse width 50–5 % |
| VCO 1 FM 1 | LFO sine ±½ octave or LFO square ±1½ octaves |
| VCO 1 FM 2 | S/H ±2 octaves or ADSR +9 octaves |
| VCO 2 | as VCO 1, without LF mode; **Sync**: VCO 2 restarts with every cycle of VCO 1 |
| VCO 2 FM 1 | LFO sine or the **S/H mixer**, ±2 octaves, every sample: audio-rate FM from VCO 1 or noise |
| PWM (each VCO) | LFO sine −15 % or ADSR −45 % of width |
| Ring modulator | XOR of the two pulse waves (as the Odyssey's digital ring modulator) |
| Noise | white or pink |
| S/H mixer | VCO 1 saw or pulse; noise or VCO 2 pulse. Trigger LFO or keyboard; lag 0–1 s |
| VCF | 16 Hz – 16 kHz. FM 1 keyboard (1:1 at full) or S/H mixer (±3 octaves, every sample); FM 2 S/H ±3 or LFO sine ±2 octaves; FM 3 ADSR or AR, +10 octaves |
| Rev | **Rev1** 4023: 2-pole state-variable, 12 dB/oct. **Rev2** 4035: 4-pole ladder, the bass thins as resonance rises. **Rev3** 4075 (default): 4-pole, part of the input added back so it keeps more bass, softer clipping. All self-oscillate at full resonance |
| HPF | 0 = off, else 17 Hz – 16 kHz, one pole |
| VCA | AR or ADSR; Gain adds a constant level (drone) |
| ADSR | A 5 ms–5 s, D 10 ms–8 s, S 0–100 %, R 15 ms–10 s |
| AR | A 5 ms–5 s, R 10 ms–8 s |
| Triggers | AR and ADSR each Keyboard or LFO (repeat: attack on each rise of the LFO square, release on its fall); Gate Keyboard or Auto |
| LFO | 0.2–20 Hz |
| Portamento | 0–1.5 s time constant |
| Transpose | −2, 0, +2 octaves |

Slider amounts are linear, as the Odyssey's attenuators; mixer levels follow an audio taper. The modulation
reaches the VCOs and the VCF every 8 samples, ramped in between; the S/H mixer as a source (VCO 2 FM 1, VCF FM 1)
every sample.

## Voice modes (page VOICE)

- **Poly**: each key a voice, both VCOs on that key.
- **Mono**, **Legato**: as MOD-CZ (newest key; Mono triggers on every key, Legato only on the first).
- **Duo**: the Odyssey's keyboard. VCO 1 plays the lowest key held, VCO 2 the highest; one key = both on it.
  A new key triggers the envelopes; releasing one of two keys moves the pitch without a trigger. The pitches
  stay after the last key is released (the Odyssey's memory), so releases keep their note.

In the mono modes, VCA Gain and the Auto gate keep the voice running once a key was played, as on the Odyssey.
In Poly they act only while a voice plays (no drone of all voices).

## Performance controls

PPC: pitch bend (range in the menu, as MOD-CZ); CC 1 and channel pressure give vibrato, LFO sine up to the
**Vib** depth (page VOICE, at most ±1 semitone). Velocity does nothing at the defaults; **VelA** and **VelF**
(page VELOCITY) send it to the VCA and the VCF (up to +4 octaves). Not carried over: the foot pedal input (the
S/H mixer switches always take the S/H mixer), the portamento foot switch (Portamento 0 = off), external inputs.

## Front panel

Sliders on one page, their switches on the next, in the Odyssey's sections:

| # | Page | C1 | C2 | C3 |
|---|---|---|---|---|
| 1 | VCF | Freq | Reso | Rev |
| 2 | VCF MOD | FM1 | FM2 | FM3 |
| 3 | VCF SRC | FM1 (Kbd / SHMix) | FM2 (S/H / Sine) | FM3 (ADSR / AR) |
| 4 | VCO 1 | Coarse | Fine | PW |
| 5 | VCO1 MOD | FM1 | FM2 | PWM |
| 6 | VCO1 SRC | FM1 (Sine / Square) | FM2 (S/H / ADSR) | PWM (Sine / ADSR) |
| 7–9 | VCO 2, VCO2 MOD, VCO2 SRC | as VCO 1; FM1 source Sine / SHMix | | |
| 10 | VCO SW | VCO 1 Kbd / LF | Sync | Transpose |
| 11 | MIXER | Noise or ring | VCO 1 | VCO 2 |
| 12 | MIX SRC | Noise / Ring | VCO 1 Saw / Pulse | VCO 2 Saw / Pulse |
| 13 | S/H MIX | Input 1 | Input 2 | Lag |
| 14 | S/H SRC | VCO 1 Saw / Pulse | Noise / VCO 2 Pulse | Trigger LFO / Kbd |
| 15 | HPF/VCA | HPF | Gain | VCA envelope AR / ADSR |
| 16 | ADSR | Attack | Decay | Sustain |
| 17 | REL/AR | Release | AR attack | AR release |
| 18 | TRIGGER | AR trigger | ADSR trigger | Gate |
| 19 | LFO/NOISE | LFO rate | Noise White / Pink | Volume |
| 20 | VOICE | Mode | Portamento | Vib |
| 21 | VELOCITY | VelA | VelF | Volume |
| 22 | MASTER | Volume | Reverb send | Chorus send |
| 23–29 | REVERB … MFX MIX | as MOD-CZ | | |

Coarse of VCO 1 shows Hz while VCO 1 is in LF mode.

## MIDI

All channel messages are consumed. Switches split 0–127 into equal zones. Effects, volume (7), reverb send (91),
portamento (5), cutoff (74) and resonance (71) use MOD-CZ's numbers.

| CC | Parameter | CC | Parameter |
|---|---|---|---|
| 14 / 15 / 16 | VCO 1 coarse / fine / width | 49 / 50 / 51 | S/H input 1 / 2 / lag |
| 17 / 18 / 19 | VCO 1 FM 1 / FM 2 / PWM | 52 / 53 / 54 | S/H input 1 / 2 source, trigger |
| 20 / 21 / 22 | their sources | 55 | Rev |
| 23 | VCO 1 Kbd / LF | 56 / 57 / 58 | VCF FM 1 / 2 / 3 |
| 24 / 25 / 26 | VCO 2 coarse / fine / width | 59 / 60 / 61 | their sources |
| 27 / 28 / 29 | VCO 2 FM 1 / FM 2 / PWM | 62 / 63 / 70 | HPF, VCA gain, VCA envelope |
| 30 / 31 / 41 | their sources | 73 / 75 / 76 / 72 | ADSR A / D / S / R |
| 42 | Sync | 77 / 78 | AR A / R |
| 43 / 44 / 45 | mixer levels | 80 / 81 / 82 | AR trigger, ADSR trigger, gate |
| 46 / 47 / 48 | mixer sources | 83 / 84 | LFO rate, noise type |
| 85 / 86 / 87 | transpose, voice mode, vib depth | 88 / 89 | velocity to VCA / VCF |

CC 1 and channel pressure: vibrato. CC 64: sustain pedal. Program change: CC 0 = 0 factory (P001-P016), 1 user (U001-U128).

## Factory patches

P001 Init, P002 Sync Lead (mono; ADSR sweeps the synced VCO 2), P003 Duo Brass (duophonic), P004 Ring Bell (ring
modulator, AR), P005 S/H Bubbles (noise sampled by the LFO into the VCF), P006 PWM Bass (legato, Rev2),
P007 Rev1 Squelch (mono, 2-pole at high resonance), P008 Repeat Pluck (both envelopes on LFO repeat).

## Oscillators

`odyosc.h`: linear saw and pulse, each with its own residual buffer of the minimum-phase BLEP that MOD-MOOG uses
(`../modcz/mblep.h`). Sync records the jump of VCO 2's saw and pulse at the fraction of the sample where VCO 1
wrapped. Aliasing below 16 kHz relative to the signal, naive / MOD-ARP, at 1047 Hz: saw −17 / −93 dB, pulse 5 %
−11 / −90 dB, sync saw −14 / −89 dB. The ring modulator is a pulse of its own: it flips at every pulse edge of either
VCO and gets its own BLEP there, sized by the other pulse at that moment. −16 / −91 dB (VCOs at 1047 and 1675 Hz),
−9 / −83 dB at 4186 and 6698 Hz, −14 / −90 dB with sync (`make test` prints the whole table).

## Build, test, install

```sh
make check      # build + no FPU / library calls in panel code
make test       # PC: aliasing, every switch on every filter and voice mode, each control audible, filter
                # self-oscillation, duophonic pitches, sync period, panel table, bank, preset renders (build/wav/)
make sim        # simulated unit for the PC program
make install    # into ModCard/; then ./mycard sync
```

## Hardware test

1. Boot from the card, choose Mod-ARP: splash "MOD-ARP / Ver 0.1", then "VCF 1/29".
2. Play P001–P008 (`tools/vplay.py demo`). P003: hold two keys, both pitches sound.
3. Hold 8 notes with P001 and with P005, then MENU > Load: note CPU % and voice limit. Repeat with Sync on and
   with VCO 2 FM 1 from the S/H mixer (the per-sample paths).
4. Rev on page VCF: Rev1, Rev2, Rev3 at resonance 100.
5. Save a user patch, power off and on, load it.
6. PC program: it connects, controls follow both ways.

## Patches and controllers (all Model-* synths, 2026-12-01)

16 factory patches (P001-P016) and 128 user slots (U001-U128) in `B:\BNK\Mod-ARP.bnk` (format: `../../sdk/patch.h`);
a bank of an older version is converted when there is no new one. Each patch also keeps 8 sequencer patterns for the PC
program. Program change: CC 0 = 0 factory, 1 user. **Controller numbers changed: `../../docs/midi.md` replaces any
numbers above.** PC tests only.

## Matrix (2026-12-01, PC tests only)

6 slots (source, destination, amount) and 3 envelopes (attack, decay, sustain), pages `ENV A`-`ENV C` and
`SLOT 1`-`SLOT 6`, tab `Matrix` of the PC program. Sources: Off, EnvA, EnvB, EnvC, FEnv, LEnv, LFO, Vel, Wheel, After,
Expr, Key. Destinations: PW1, PW2, Pit1, Pit2, Lvl1, Lvl2, Noise, Cut, Reso, HPF. LFO is the sine of the panel LFO. Controllers: `../../docs/midi.md`. The CPU cost on the unit is not measured.
