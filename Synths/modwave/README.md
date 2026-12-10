# MOD-WAVE

MOD-CZ's voice (filter, envelopes, modulation matrix, unison, effects) with three oscillators that play `.wav`
files: single cycles, looped samples and one-shots. The engine and panel are `../modcz`, built with `-DMOD_WAVE`.

**Status: version 0.1, tested on the PC only. Not yet run on the unit: file loading, CPU load and sound are
unconfirmed.**

## Install

    make -C ../../SDK modwave               # Mod-Wave.app into ModCard/
    ../../Tools/newcard                     # into the card image (the real card: Tools/mycard sync)

The card data it needs is not in this repository: [Tools/rom/modwave](../../Tools/rom/modwave/README.md) makes it
from files you own, into `RomCard/`. It holds other companies' data: keep it private.

Boot from the card and choose **Mod-Wave**. The files load right after the start; the LCD then shows
`Waves loaded`, or `No B:\WAV`. Notes are silent and the PC program gets no answer until then.

## Wave files

The folder says what a file is:

| Folder in `B:\WAV` | Plays as |
|---|---|
| `waveforms` | one cycle (the `smpl` loop, else the whole file; at most 4096 frames), with octave tables against aliasing. Its root note is ignored. With a loop after an attack: attack once, then the loop |
| `loops` | attack once, then the `smpl` loop; without one the whole file repeats. Root note from `smpl`, else C4 |
| `oneshots` | once. Root note from `smpl`, else C4 |

At most 64 files: `waveforms` first, then `loops`, then `oneshots`, by name inside each. A leading number is for
ordering only; the first 5 characters after it are the name shown. Patches store the wave by its position in that
whole list, so a file added to `waveforms` or `loops` shifts the waves after it. PCM of 8, 16, 24 or 32 bits (no
float); of a stereo file only the left channel is used. Sustain loops only: there is no release part after the loop.

`card.py` writes the card set from `~/.vostok3/factory` and adds the root notes the factory loops and one-shots
lack (measured by autocorrelation; `Spect` and `NoiLp` have no clear pitch).

## Differences from MOD-CZ

- `Wave` picks a file (CC 14, 15, 16: value / 2 = wave number).
- Page `START` (CC 102-104) replaces `SHAPE`: where each oscillator's sample starts. Single cycles ignore it.
- Matrix destinations `St1`-`St3` move the start point. Only the sources `Vel` and `Wheel` act on them, once,
  when the note starts.
- Samples start again when the envelopes do (not on a legato change); single cycles run free.
- Loops and one-shots played above their root read from octave copies made when the waves load (half-band
  filtered, 5 octaves down; they take about as much memory again as the samples). What folds back above half
  the rate stays under -60 dB. Between one and one and a half times the root pitch the sound crossfades to the
  next octave, so the top octave (above about 15 kHz) is softer there than without the copies.
- Pitch is limited to 32 frames per output sample (five octaves above the root of a 44.1 kHz sample).
- Patches: `B:\BNK\WAVE\` (`Factory.bnk`, user banks).

## PC

Universal editor: `GUI/looks/modwave.json`. The oscillators' waves show as pictures the synth sends (WAVE in
`SDK/api/remote_proto.h`, made by `waves.c` when the waves load).

## Patches and controllers (all Model-* synths, 2026-12-01)

The Factory bank `B:\BNK\WAVE\Factory.bnk` (P001-P128, protected; the card's copy comes from `RomCard/BNK/WAVE/`) and the
open user bank (U001-U128), one of `B:\BNK\WAVE\User0.bnk` .. `User9.bnk`, picked with Disk > User bank, Home's right field
or the PC program (format: `../../SDK/api/patch.h`; names of 16 characters); an older version's bank becomes User0.bnk.
Each patch also keeps 8 sequencer patterns for the PC program. Program change: CC 0 = 0 Factory bank, 100..109 User0..User9. **Controller numbers changed: `../../docs/midi.md` replaces any
numbers above.** PC tests only.
