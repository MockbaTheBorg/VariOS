# MOD-MOOG

Polyphonic Minimoog voice for the VariOS, from the VCV Rack module "Model V" (Mockba Modular). It is MOD-CZ with
Minimoog oscillators: the engine, panel, menu, patches, matrix, voice modes, effects, MIDI map and remote protocol
are `../modcz/` built with `-DMOD_MOOG`, so **read `../modcz/README.md` for everything not listed here**.

**Status: version 0.1, tested on the PC only. Not yet run on hardware; CPU load not measured.**
Card file `Mod-Moog.APP`. Patches in `B:\BNK\MOOG\` (`Factory.bnk`, user banks).

## Differences from MOD-CZ

| | MOD-MOOG |
|---|---|
| Waves, osc 1 and 2 | Tri, Shark, Saw, Squar, Wide, Narrw (pulse widths 48, 29, 17 %) |
| Waves, osc 3 | Tri, InSaw (inverted saw, instead of Shark), Saw, Squar, Wide, Narrw |
| Page 8 | EXTRA (instead of SHAPE): Feedback, Pulse width, Voice boards |
| Matrix `PW1`–`PW3` | pulse width of one oscillator (instead of `Shp1`–`Shp3`) |
| Pages | as MOD-CZ, with EXTRA instead of SHAPE; ANALOG (Voice boards, Spread) is there too |

- **Feedback** (CC 103): the voice's output goes back into its own mixer, as with a Minimoog's output patched to its
  external input. AC coupled; 0 = off.
- **Pulse width** (CC 104, 64 = the Minimoog widths): moves the width of all three pulse waves. With the matrix
  (LFO or an envelope into `PW1`–`PW3`) it gives PWM, which the Minimoog does not have.
- Keyboard tracking Off, 1/3, 2/3, Full = the Minimoog's two keyboard control switches.
- `P_SPLIT` (CC 102) is not used.

## Factory patches

P001 Init, P002 Fat Bass, P003 Solo Lead (legato, glide), P004 Analog Brass, P005 PWM Strings, P006 Growl Bass (mono,
feedback), P007 Noise Wind, P008 Poly Keys.

## Oscillators

`../modcz/maug.h`. The wave shapes are Model V's `_MaugOsc` (checked against its source). Jumps are corrected with
a minimum-phase BLEP as in Model V (table `../modcz/mblep.h`, 32 sub-steps). Slope
corners of the triangle, sharktooth and saw, which Model V leaves as they are, get a two-point polyBLAMP.
Aliasing below 16 kHz relative to the signal at 1047 Hz, uncorrected / MOD-MOOG: saw -17 / -87 dB, square
-19 / -95 dB, sharktooth -28 / -68 dB, triangle -52 / -71 dB.

Not carried over from Model V: external input, overload light, A-440, phones output.

## Build, test, install

```sh
make -C ../../SDK modmoog               # Mod-Moog.app into ModCard/
../../Tools/newcard                     # into the card image (the real card: Tools/mycard sync)
```

## Hardware test

1. Boot from the card, choose Mod-Moog: splash "MOD-MOOG / Ver 0.1", then "PLAY 1/32".
2. Play P001–P008.
3. Hold 8 notes with P005 PWM Strings and with P004 Analog Brass, then MENU > Load: note CPU % and voice limit.
4. Save a user patch, power off and on, load it.
5. PC program: it connects, controls follow both ways.

## Patches and controllers (all Model-* synths, 2026-12-01)

The Factory bank `B:\BNK\MOOG\Factory.bnk` (P001-P128, protected; the card's copy comes from `RomCard/BNK/MOOG/`) and the
open user bank (U001-U128), one of `B:\BNK\MOOG\User0.bnk` .. `User9.bnk`, picked with Disk > User bank, Home's right field
or the PC program (format: `../../SDK/api/patch.h`; names of 16 characters); an older version's bank becomes User0.bnk.
Each patch also keeps 8 sequencer patterns for the PC program. Program change: CC 0 = 0 Factory bank, 100..109 User0..User9. **Controller numbers changed: `../../docs/midi.md` replaces any
numbers above.** PC tests only.
