# MOD-CZ

Polyphonic Minimoog-style voice with Casio CZ phase-distortion oscillators, ported from the VCV Rack module
"Model X" (Mockba Modular). The phase-distortion amount (CZ "DCW") follows the filter cutoff and filter contour,
so the oscillators open and close together with the ladder filter.

Independent instrument: no VariOS-8 sound or screens, own front panel, own presets. VariOS-8 stays underneath as
the operating system and gets no notes and no panel events.

Version 0.11 (0.11 adds Voice boards; **not yet run on hardware**), card file `Mod-CZ.APP`, big layout. 0.1 booted and played all factory patches on
hardware (2026-11-27); 0.2 boots and its CPU load is measured (below); 0.3 boots, load measured (below). 0.5 boots, keeps 8 voices and
answers the PC protocol; Split and the app's changes are not yet reported.
0.6 (modulation matrix) passed a full hardware test with the PC app
(2026-11-28). 0.9's reverb sounded right on the unit; **its chorus got no signal (bug, fixed in 0.10)**.
**0.10 (multi-effects) is not yet run on hardware.**
Panel and preset file: not yet reported.

MOD-MOOG (`../modmoog/`) is built from this folder's sources with `-DMOD_MOOG`: after a change here, test both.

## Features

- 8 voices (4–12, menu "Voices"). A CPU guard cuts voices if a block takes over 80 % of its time.
  Measured on hardware: no audio overruns up to 90 % (0.3, up to 10 modulated voices). Per voice, of 12,096 ticks
  per block, measured on 0.5: 476 (1 oscillator) to 1,117 (3 oscillators, noise, oscillator 3 modulating). With
  8 notes held the peak is 32-74 % and all 8 voices are kept.
- The CPU figure (menu Load, PC program header) is the busiest block of the last half second. Panic also
  restores a voice limit the guard has lowered.
- PC program with all controls and a patch librarian: `../../gui/` (protocol `../../sdk/remote_proto.h`).
- Per voice: 3 CZ oscillators (Saw, Square, Pulse, DblSine, SawPulse, Reso1, Reso2, Reso3), pink or white noise,
  mixer, Model X ladder filter (LP / HP / BP), filter and loudness contours (A, D, S; release = decay or instant).
- **Split** (page SHAPE): off = wave shape follows cutoff and filter contour, as in Model X. On = the shape has
  its own knob and contour amount: shape = Shape + (filter contour + filter modulation) x Cont. Cutoff, Contour,
  keyboard tracking and velocity to cutoff then move only the filter. For pure CZ, open the filter (Cutoff 127).
- **Poly, Mono or Legato** (page VOICE), with up to 8 voices of detuned unison in the mono modes. Newest key wins;
  releasing it returns to the key still held. Mono restarts the envelopes on every change of note, Legato only when
  no key was down. Unison uses at most the "Voices" setting and plays each voice at 1/√n level. Detune is the
  outermost voices' offset either side (0–50 cents). Changing mode or unison releases the playing notes.
- **Modulation matrix**: 3 extra envelopes and 6 slots (see below).
- Global LFO (0.05–200 Hz, triangle or square), modulation from oscillator 3 or filter contour, and noise or LFO,
  into pitch and/or filter. Glide, pitch bend, sustain pedal.
- The VariOS's own reverb and chorus (see "Effects").

## Voice boards

Page ANALOG, CC 41, default 0. Imitates the differences between the voice boards of an analog polysynth: each voice
gets a fixed error of its own in filter cutoff (up to ±6 % of the range at 127) and in the speed of the filter and
loudness contours (up to ±30 %). Pitch differences are **Spread**, as before. At 0 the sound is exactly as without
it.

## Front panel

Pages of three parameters; **C1, C2, C3** edit them left to right. The blinking cursor marks the focused one.

| Control | Page view |
|---|---|
| <CURSOR / CURSOR> | previous / next page (the page name shows on the top line for 1–1.5 s) |
| C1 C2 C3 | set the page's parameter; moves the focus |
| VALUE | fine edit of the focused parameter |
| ENTER | focus next parameter |
| PREVIEW | play the last MIDI note (C4 at first) while held |
| EXIT | back to page 1 |
| MENU | utility menu (MENU or EXIT closes it) |

Knob mode **Catch** (default): after a page or patch change a knob does nothing until it passes the stored value;
meanwhile `<` or `>` after the value shows which way to turn. **Jump**: the value follows at once.
`*` at the top right: patch edited.

| # | Page | C1 | C2 | C3 |
|---|---|---|---|---|
| 1 | PLAY | Cutoff | Emphasis | Contour |
| 2 | OSC 1 | Wave | Range | Level |
| 3 | OSC 2 | Wave | Range | Tune ±7 st |
| 4 | OSC 3 | Wave | Range | Tune ±7 st |
| 5 | MIXER | Osc 2 level | Osc 3 level | Noise level |
| 6 | NOISE/OSC | Noise type | Osc 3 keyboard | Spread |
| 7 | FILTER | Mode | Keyboard tracking | Filter modulation |
| 8 | SHAPE | Split | Shape | Shape contour amount |
| 9 | FILTER ENV | Attack | Decay | Sustain |
| 10 | LOUD ENV | Attack | Decay | Sustain |
| 11 | RELEASE | Filter decay switch | Loud decay switch | Velocity to loudness |
| 12 | MOD | Mod mix | Mod depth | Osc modulation |
| 13 | MOD SRC | Left (Osc3 / FEnv) | Right (Noise / LFO) | LFO wave |
| 14 | LFO/GLIDE | LFO rate | Glide | Velocity to cutoff |
| 15 | MASTER | Tune ±2.5 oct | Volume | Reverb send |
| 16 | REVERB | Type | Reverb send | Time (the type's main time parameter) |
| 17 | CHORUS | Type | Chorus send | Chorus level |
| 18 | CHOR MOD | Rate | Depth | Feedback |
| 19 | FX LEVEL | Reverb level | Chorus to reverb | Volume |
| 20 | MFX | Type | Level | To reverb |
| 21 | MFX CTRL | C1 | C2 | C3 (the parameters MFX ASGN chose) |
| 22 | MFX ASGN | C1 is | C2 is | C3 is (one of the type's parameters, per patch) |
| 23 | MFX MIX | Balance | To chorus | Volume |
| 24 | VOICE | Mode (Poly / Mono / Legato) | Unison (1–8) | Detune |
| 25–27 | ENV A, ENV B, ENV C | Attack | Decay | Sustain |
| 28–33 | SLOT 1–6 | Source | Destination | Amount (−64…+63) |
| 34 | ANALOG | Voice boards | Spread | Volume |

Menu: Load patch, Name patch (see below), Save patch (U001–U016, with the current patch's name), Init patch, MIDI Ch (Omni, 1–16),
Voices, Bend range (0–12), Knob mode, Panic (all off, resets the CPU guard and peak), Load (bar graphs: CPU %, voices
sounding / voice limit), About (name and version, what it is).
Scrolling shows `X/Y: Title` on the top line for 2 s (all Model-* synths). Inside a menu item, VALUE or the CURSOR keys change it.
Settings are not saved; they reset at power-on.

Name patch: `<CURSOR` / `CURSOR>` move the underline cursor, VALUE changes the character under it (space, A–Z,
a–z, 0–9, `-_.,'!?#&+/()*:=@`, wrapping around), ENTER keeps the name, EXIT drops the changes. Then Save patch
stores the patch with it.

## Effects

The reverb and chorus are the VariOS's own, on its effects chip (ESP4): MOD-CZ only sends its signal to them (bus
slot 2 = reverb, slot 3 = chorus) and chooses their settings with the firmware's effect functions (`sdk/fx.c`).
No effect audio is computed by MOD-CZ.

| Setting | Values |
|---|---|
| Reverb type | Keep, Off, Room 1–3, Hall 1–3, Garage, Plate, Non-linear, Delay |
| Chorus type | Keep, Off, Chorus 1–4, Feedback chorus, Flanger, Short delay, Feedback short delay |
| Time (reverb; delay time for Delay), Rate, Depth, Feedback (chorus) | 64 = the type's factory setting; 0 and 127 = the parameter's ends |
| Reverb level, Chorus level, Chorus to reverb | 0–127 |

- **Keep** (default) leaves that effect as it is: at power-on, whatever VariOS-8's boot patch set. The level and
  time / rate settings then do nothing. A patch with a type chosen sets it when loaded.
- The chorus send works only with a chorus type chosen. Reverb send is also on page MASTER.
- Changing a type reloads the effect: expect a short gap or click. Changes made from the PC or by MIDI take up to
  half a second; panel changes are immediate.
- Multi-effects: see below.
- `../../tools/fxstate.py` reads what the effect modules were given and compares it with
  the factory tables (`sdk/fx_data.c`, generated by `tools/fxtables.py`).

### Multi-effect (MFX)

The VariOS's multi-effects, 41 types plus Thru, also on the effects chip (research: `../../docs/re/re_mfx.md`).
**Not yet heard on hardware.**

| Setting | Meaning |
|---|---|
| Type | Off (default), Thru, then the types (5-character names on the LCD, full names in the PC program) |
| Level | multi-effect output level (default 100) |
| C1–C3 | the type's parameters chosen on MFX ASGN (a new type brings its main three); `-` = nothing |
| Balance | the type's balance, if it has one |
| the type's parameters | every one, in their own units; the PC program shows them all by name, the unit through C1–C3 |
| To reverb, To chorus | the processed sound into those effects |

With a type chosen, the whole sound goes into the multi-effect (bus slots 4/5) instead of the main outputs, once
the effects task reports it loaded; if the firmware refuses a load, the sound stays dry. Reverb and chorus sends
work as before (taken before the multi-effect). Off switches the effect off and returns to the main outputs. All
other parameters of a type are at their factory values.

Test, in this order:

1. Play, then set Type to **Thru**. It must sound like Off. If it is silent, set Off and report: the routing is wrong,
   do not go on.
2. Level 0 and 127; compare the loudness with Off.
3. Stereo Delay (StDly), Digital Chorus (DgCho), Distortion (Dist); turn Controls 1–3. Start distortion at a low level.
4. `test/mfxsweep.py` loads every type over USB and reports failures and audio overruns; listen while it runs.
5. A delay together with a Hall reverb; To reverb and To chorus.

A wrong assumption could hang the effects or the unit: a power cycle recovers.

## Modulation matrix

Each slot adds *source × amount* to a destination. A slot does nothing while its source is Off or its amount 0;
with all slots like that the instrument sounds and loads the CPU exactly as without the matrix. The Model X
modulation (pages MOD and MOD SRC) works alongside it.

| Sources | Range |
|---|---|
| EnvA, EnvB, EnvC (own envelopes; release = decay), FEnv (filter contour), LEnv (loudness contour) | 0…1 |
| LFO (the global LFO, triangle or square) | −1…1 |
| Vel (note velocity), Wheel (CC 1; CC 1 also still sets the mod depth) | 0…1 |

| Destinations | Full amount |
|---|---|
| Shp1–3: wave shape of one oscillator, added to the shared shape | the whole shape range |
| Pit1–3: pitch of one oscillator (fine near 0) | ±2 octaves |
| Lvl1–3: level of one oscillator (works from level 0) | the whole level range |
| Cut: filter cutoff only (the wave shapes stay) | the whole cutoff range |
| Emph: filter emphasis | the whole range |

Slots with the same destination add up. The matrix is computed every 8 samples and ramped in between.

## Presets

Program change selects a patch: CC 0 = 0 for the factory patches (P001-P016), 1 for the user patches (U001-U128).

P001 Init, P002 CZ Reso Bass, P003 Sine Bell, P004 Pulse Brass, P005 Square Lead (glide), P006 Osc3 LFO (oscillator 3 Low
into pitch), P007 Noise Sweep, P008 Spread Pad.

User patches: `B:\BNK\Mod-CZ.bnk` on the card (`MDLX`, version, parameter count, 16 × 12-character name + 94 values; files from older versions, with 42, 45, 72, 75, 85 or 93 values, load).
Loaded at boot, written on "Save patch".

## MIDI (USB port "VariOS MIDI")

All channel messages are consumed. Switches and choices split 0–127 into equal zones.

| CC | Parameter | CC | Parameter |
|---|---|---|---|
| 1 | Mod depth (mod wheel) | 74 | Cutoff |
| 5 | Glide | 71 | Emphasis |
| 7 | Volume | 27 | Contour amount |
| 14 / 15 / 16 | Osc 1/2/3 wave (8 zones) | 28 | Keyboard tracking (off, 1/3, 2/3, full) |
| 17 / 18 / 19 | Osc 1/2/3 range (Low, 32', 16', 8', 4', 2') | 29 | Filter mode (LP, HP, BP) |
| 20 / 21 | Osc 2/3 tune (64 = 0) | 76 | LFO rate |
| 22 / 23 / 24 | Osc 1/2/3 level | 77 | Mod mix |
| 25 | Noise level | 78 / 79 | Mod left source, mod right source |
| 26 | Noise type | 85 | LFO wave |
| 80 / 81 / 82 | Filter attack / decay / sustain | 86 / 87 | Osc / filter modulation |
| 73 / 75 / 70 | Loud attack / decay / sustain | 88 | Osc 3 keyboard control |
| 83 / 84 | Filter / loud decay switch | 89 | Master tune (64 = 0) |
| 30 / 31 | Velocity to cutoff / loudness | 90 / 91 | Spread / reverb send |
| 102 / 103 / 104 | Split, shape, shape contour amount | | |
| 105–107 / 108–110 / 111–113 | Env A / B / C attack, decay, sustain | 46–63 | Slots 1–6: source, destination, amount (3 CCs each) |
| 114 / 115 / 116 | Voice mode, unison, unison detune | | |
| 91 / 93 | Reverb send / chorus send | 36 / 37 / 39 | C1 / C2 / C3 (over the parameter's range) |
| NRPN 1, 2, 3 | Reverb, chorus, multi-effect: every setting and parameter (`docs/bare/framework.md`) | | |
| 41 | Voice boards | | |
| 64 | Sustain pedal | 120 / 123 / 121 | All sound off / all notes off / reset bend and pedal |

## Differences from Model X

- Reso2 and Reso3 are selectable (Model X stops at Reso1).
- Sustain follows the knob while a note is held.
- Shape is limited by pitch against aliasing: high notes at high shape sound darker than in Model X. Low notes
  keep the whole range; the Reso waves are limited from about C5 up. Aliasing below 16 kHz at full shape, Model X /
  MOD-CZ: Saw at 1047 Hz -20 / -53 dB, Pulse -3 / -46 dB, Reso1 at 2093 Hz -2 / -49 dB (`make test`).
- While only slow sources modulate (LFO, filter contour), pitch, shape and filter cutoff are computed every
  8 samples and ramped in between. Otherwise (also with noise or oscillator 3 as a source) every sample.
  The phase-distortion warp factors and the filter's resonance gain, which need a divide, are also computed
  every 8 samples and ramped (factory presets differ from every-sample rendering by -77 dB or less).
  PC comparison with every-sample rendering: third-octave spectrum within 0.4 dB on average (`make test`;
  listen to `build/ratecmp/*-full.wav` against `*-new.wav`).
- Output has a 5 Hz DC blocker (several CZ waves are asymmetric) and a soft clip at -6 dBFS.
- `2^x` is approximated (relative error 2e-6, about 0.003 cent).
- White noise is a sum of four uniform values.
- No EXT input, overload light, A-440 tone or phones output.

## Build and test

```sh
make check                              # build + no FPU / library calls in panel code
make test                               # PC: CZ waves and voices against the Model X source, aliasing, panel, preset renders
make install                           # into ModCard/; then ./mycard sync
```

`make test` reads `~/Coding/VCV/MM_ModelX/src/MockbaModular.hpp` (read only) and writes `build/wav/*.wav`.
CPU on the unit: `test/cpuprof.py` (per-voice cost of several settings and an 8-note check, over USB).
`test/regress.py` compares two PC renderer builds sample by sample, for changes that must not alter the sound.

## Hardware test

Untested parts: the consuming panel hook, panel code in the KYBD task, the blink cursor, the new call from the
status hook, and reading files (`B:\BNK\Mod-CZ.bnk`).

1. Boot from the card. Splash "MOD-CZ / Ver 0.11"; after about 2 s "PLAY 1/34", then "Cut Emph Cont" / "124 0 0".
2. Press MENU, EXIT, cursor keys; turn VALUE and C1–C3. Only MOD-CZ screens appear and the MENU LED never toggles.
   Check that the blinking cursor sits on the value being edited.
3. Hold PREVIEW: a note sounds. C1 on page 1 (after it passes 124) closes filter and wave shape together.
4. Play over USB: `tools/vplay.py demo` plays P001–P008. No VariOS-8 sound.
5. `tools/vplay.py chord 8`, then MENU > Load: note CPU % and voice limit.
6. Edit a patch, Save patch > U001 > ENTER > ENTER: "Saved". Power off and on, Load patch U001: same sound.
7. PC program (`make -C ../../gui run`): it connects within a few seconds. Turn knobs on both sides, load
   and store patches, back up the bank.

If it does not boot or the panel is dead, `../proxy` (`Proxy.APP`) lets the PC read memory and registers over USB MIDI.
If it hangs only when a `MODCZ.bnk` is on the card, delete that file (file reading is the untested part).

## Patches and controllers (all Model-* synths, 2026-12-01)

16 factory patches (P001-P016) and 128 user slots (U001-U128) in `B:\BNK\Mod-CZ.bnk` (format: `../../sdk/patch.h`);
a bank of an older version is converted when there is no new one. Each patch also keeps 8 sequencer patterns for the PC
program. Program change: CC 0 = 0 factory, 1 user. **Controller numbers changed: `../../docs/midi.md` replaces any
numbers above.** PC tests only.
