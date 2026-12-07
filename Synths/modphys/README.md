# Mod-Phys

A physical modelling synth for the VariOS: plucked, hammered and bowed strings, reed, flute, struck bars, bells
and drums, and pipe organ. Patches are in `B:\BNK\Mod-Phys.bnk`, as in every Model-* synth.

**Status: version 0.1, tested on the PC only. Not yet run on hardware; CPU load not measured.**

## Running on the hardware

1. `make -C instruments/modphys install`, put the PC card in the PC, then `./mycard sync` (project root).
2. Boot the VariOS from the card and choose **Mod-Phys**. About 4 s after the boot screen it loads the patch of the
   last saved settings, else the first one.
3. Play over USB MIDI (port "VariOS MIDI").

Things to note during the first test:

- Do the patches load, play in tune and ring as expected?
- How many voices does each exciter manage before crackling? The patch screen shows voices and CPU load.
- Does `Save patch` work, over a factory file and over a long file name? Does `Save new` work?
- Are reverb and chorus audible?

## Voices and crackles

Every patch has its own number of voices (`voices`, 1-24, page VOICES). If a patch crackles, lower it and use
MENU `Save patch`. The factory values are guesses until measured on the unit.

A CPU guard also drops a voice when two blocks in a row take more than 80 % of their time. The limit stays lowered
until a patch is loaded, `voices` changes or Panic. The patch screen shows the effective limit.

## Panel

```
Nylon Guitar              patch name, * = changed
1   V 3/8      41%        patch number, sounding voices / limit, CPU
```

VALUE browses the patch files, ENTER loads the one shown. `<CURSOR` / `CURSOR>` change pages, C1-C3 set the three
values of a page, EXIT returns to the patch screen, PREVIEW plays the last note. `Check line N` after a load means
that line of the file was not understood or out of range (ENTER hides the message).

| Page | Values (CC) |
|---|---|
| VOICES | voices (86), poly / mono (87), glide (5) |
| EXCITER | type (70), position (20), hardness (21) |
| PLAYER | force (22), noise (23), velocity sensitivity (24) |
| ENVELOPE | attack (73), decay (75), release (72) |
| STRING | brightness (74), stiffness (25), detune (26) |
| MODAL | shape (27), modes (28), hardness |
| ORGAN | pipe (102), 16' (103), 8' (104) |
| STOPS | 4' (105), 2-2/3' (106), 2' (107) |
| MIXTURE | mixture (108), partials (`modes`), chiff (`hardness`) |
| WIND | pressure (`force`, 22), sag (109), tremulant (`vibrato_depth`, 77) |
| BODY | type (29), mix (30), size (31) |
| VIBRATO | rate (76), depth (77), delay (78) |
| LEVEL | volume (14), stereo spread by key (9), transpose (15) |
| TUNING | fine (16), bend range (85) |
| REVERB | type (12), send (91), time (13) |
| CHORUS | type (92), send (93), level (94) |

## PC program

`gui/build/varios` finds Mod-Phys over USB; its layout is `gui/looks/modphys.json` (see `gui/README.md`). A new
parameter needs a place in that file's pages, labels and, if its meaning depends on the exciter, live labels.

## MIDI

Notes, velocity, pitch bend (range also by RPN 0), mod wheel (vibrato), breath (CC 2) and channel pressure (more
force on bow, reed and flute), volume (7), expression (11), sustain (64), all notes / sound off, Program Change
(position in the sorted patch list, from 0), and the controllers above. All channel messages are consumed.

## What the settings do

| Setting | pluck, hammer | bow | reed | flute | mallet |
|---|---|---|---|---|---|
| position | pick / strike point | bowing point | - | jet length | strike point |
| hardness | pick / hammer | - | reed stiffness | - | mallet |
| force | - | bow pressure | breath | breath | - |
| noise | pick / felt noise | bow roughness | breath noise | breath noise | - |
| attack | - | yes | yes | yes | - |
| decay | ring time | string loss | - | - | ring time |
| release | ring after key up | bow lift | breath off | breath off | ring after key up |
| brightness | yes | yes | yes | yes | upper mode decay |
| stiffness | stretched partials | - | - | - | - |
| detune | second string (new notes) | - | - | - | - |

The body (guitar, violin, wood, metal) is one resonator on the whole output, so it costs the same for any number
of voices. `modes` sets the cost of a mallet voice.

## Organ

`exciter = organ`. Every key sounds all drawn stops: `stop_16`, `stop_8`, `stop_4`, `stop_2_2/3`, `stop_2` and
`mixture` (1-1/3', 1', 2/3'). This is not a waveguide pipe model: it adds up the steady partials of the pipes, with
noise for the chiff (`hardness`) and the wind (`noise`).

- `pipe`: principal, flute, stopped (mostly odd harmonics), string or reed. One kind for all stops of a patch.
- `modes` (1-32) is the number of partials, shared by the stops, and sets the CPU cost. The weakest are left out
  first, so a full registration needs more.
- `brightness` tilts the harmonics. `detune` adds a sharp 8' rank (celeste). `attack` is the pipe's speech time.
- **Wind:** one pressure for all pipes. `force` sets it (64 = as voiced); breath (CC 2) and channel pressure add to
  it. More pressure is louder, brighter, sharper (about 3 cents per 10 %), speaks sooner and chiffs more.
- `wind_sag` (default 25): sounding pipes pull the pressure down, low keys and full registrations most, at most
  35 %. It dips and recovers like a bellows (about 4 Hz).
- `vibrato_depth` and the mod wheel are the tremulant: it shakes the pressure at `vibrato_rate`.
- Set `velocity = 0`, as an organ has no touch response.
- Partials above the audio range are left out: the mixture does not break back, so the top notes thin out.

## Patches

16 factory patches (P001 Init, then strings, winds, bars, bells, organ and drums) and 128 user slots in
`B:\BNK\Mod-Phys.bnk` (`../../sdk/patch.h`), each with 8 sequencer patterns for the PC program. VALUE on the patch screen
browses, ENTER loads. MENU: `Load patch`, `Name patch`, `Save patch`, `Init patch`, `MIDI Ch`, `Knob mode`,
`Save cfg` (`B:\MODPHYS.cfg`: channel, knob mode, patch), `Panic`, `Load`, `About`. Program change: CC 0 = 0 factory,
1 user. The text patch files and the `PHY` folder of earlier versions are gone; four of them that are not factory
patches are in user slots U001-U004 of the card copy's bank. Controllers: `../../docs/midi.md`.

## Development

```sh
make check      # build; panel and loader code must not use the FPU or libc
make test       # PC: pitch, tails, voice limits, random settings, damaged files, panel (needs numpy)
make install    # card, Mod-Phys.APP
make sim        # simulated unit for the PC program: cd build/sim.d && ../sim (no sound)
VA_ROOT=../../ModCard build/render 0 out.wav 2000 [key=value] < events     # events: block status data1 data2
```

| File | Role |
|---|---|
| `engine.c` | voices, MIDI, render (float) |
| `menu.c`, `params.c`, `factory.h` | panel, settings, remote control, patches |

Not done: multi-effects.

The controller numbers in the tables above are the old ones: `../../docs/midi.md` has the present map.

## Matrix (2026-12-01, PC tests only)

6 slots (source, destination, amount) and 3 envelopes (attack, decay, sustain), pages `ENV A`-`ENV C` and
`SLOT 1`-`SLOT 6`, tab `Matrix` of the PC program. Sources: Off, EnvA, EnvB, EnvC, FEnv, LEnv, LFO, Vel, Wheel, After,
Expr, Key. Destinations: Pitch, Level, Brite, Force, Pos, Noise. The matrix has its own LFO (page `LFO`). FEnv does nothing here; for plucked and struck sounds LEnv follows the key. Controllers: `../../docs/midi.md`. The CPU cost on the unit is not measured.
