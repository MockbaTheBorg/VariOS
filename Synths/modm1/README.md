# Mod-M1

A Korg M1 player for the VariOS: the M1's own wave ROM (multisounds, DWGS waves, drum sounds) plays the M1's
programs and combinations, as an M1 with the Plus+1 upgrade (below), read straight from M1 SysEx files on the card. Effects are the VariOS's own reverb,
chorus and multi-effect, chosen by the M1 effect types.

**Status (2026-12-03): version 0.1. PC tests and Vemu only; not run on the unit. No M1 (or M1 emulator) was
available, so the sound is not compared with one: pitch and sample data are checked against the ROM itself (see
"Checks"), but some levels and the effects are estimates. Envelope and MG times, velocity, the amp level sum and
the VDF come from the M1's own tables and Korg's M1 plugin's code (2026-12-04).**

## Files on the card

    B:\Mod-M1.APP
    B:\ROM\M1\INT M1.bin     the M1's wave ROM (4.2 MB) and the factory programs and kits, made by m1rom.py
    B:\ROM\M1\INT PLUS1.bin  the Plus+1 board (4.2 MB): optional; without it Mod-M1 is a plain M1
    B:\ROM\M1\*.bin      a bank's PCM card: same name as its .syx, loaded with it (m1cards.py)
    B:\SYX\M1\*.syx      M1 SysEx: each file is a bank (the factory banks `MPC-00P M1 Presets.syx` and `INT PLUS1.syx` come first);
                         also *.mid (SysEx in a MIDI file)

    make rom             # build/ROM/M1: INT M1.bin, INT PLUS1.bin; build/SYX/M1: MPC-00P M1 Presets.syx (the factory sounds) and
                         # INT PLUS1.syx (the Plus+1 program card), from ~/Research/Korg/M1 (ORIGINALS=...)
    make -C ../../bare build/modm1.BIN && ../../sdk/install.sh ../../bare/build/modm1.BIN Mod-M1
                         # the bare-runtime build, as for the other synths; copy build/ROM/M1 and build/SYX/M1 to
                         # ModCard/ROM/M1 and ModCard/SYX/M1

`ModCard/Mod-M1.APP` is the bare build (`bare/Makefile`, `SRC_modm1`), like the other Model-* programs; `make
install` here would put the older SDK build (on top of VariOS-8) there instead. The bare runtime gives one large
allocation: both ROM files (their tables merged) and the bank file buffer share it. Tried on the emulated board (Vemu `board`, card image with
`ROM\M1\` and `SYX\M1\`): boots, plays, program changes work.

The `.bin` and SysEx files hold Korg data: keep them private.

**SysEx banks.** Any `.syx` or `.mid` file in `B:\SYX\M1\` with M1 dumps (Korg, model 0x19). The
bank list has `MPC-00P M1 Presets.syx` and `INT PLUS1.syx` first, then the others by name. Read:

| Function | Dump | Gives |
|---|---|---|
| 50 | all data | programs, combinations, drum kits (the sequencer part is skipped) |
| 4C / 40 | all programs / one program | programs |
| 4D / 49 | all combinations / one combination | combinations |
| 51 | global | drum kits |

A file may hold several messages; they add up (100 programs and 100 combinations at most). Combinations are the
M1's performances: up to 8 programs layered, split, by velocity or multitimbral, with their own effects. They play
the programs of the same file. A file with combinations but not all programs (only a 4D dump, single combinations)
plays the missing program numbers with the factory programs stored in `INT M1.bin`: they are right only if the
combinations were made with the factory programs. A bank without drum kits uses the factory kits.
Between the function byte and the data, dumps have 0-3 extra bytes (a memory number in 4C/4D, for example), and
editors write them differently: the loader takes the count that leaves whole, readable records.
A Standard MIDI File (`.MID`) is read when each dump is one SysEx event, as M1 banks are usually saved.
Program byte 11 bits 4 / 6 make OSC1 / OSC2 play a card multisound (100 and up). On the M1 Plus+1 those are the
Plus+1 sounds, and so here: a bank made for an M1 with an MSC sample card plays Plus+1 sounds in those oscillators
(without `INT PLUS1.bin` they stay silent, as on an M1 without a card). The MSC cards themselves are not supported (no dumps). Up to 128 bank files.

## Panel

    P:Universe          P = program, C = combination; "?" while browsing
    MPC-00P M1 Prese    bank (file name, 16 characters)

VALUE browses, ENTER loads. Pages: SOUND, PERFORM (cutoff, attack, release: 64 = as the sound), EFFECTS (reverb and
chorus send, 64 = as the sound; multi-effect on / off), TUNING (volume, transpose, fine tune).
MENU: `Bank`, `Prog/Combi` (jump between the two lists), `MIDI Ch`, `Voices` (4-48, default 32), `Knob mode`,
`Save cfg` (`B:\MODM1.cfg`: channel, voices, knobs, bank and sound), `Panic`, `Load`, `About`.

## MIDI

Notes, velocity, pitch bend (joystick X: pitch and VDF sweep of the program), CC1 (joystick +Y: pitch MG), CC2
(joystick -Y: VDF MG), channel pressure, volume (7), expression (11), sustain (64), all notes / sound off.
Program Change selects the sound: CC0 = bank file (its place in the list, from 0), CC32 = 0 programs, 1
combinations.
CC 74 / 73 / 72 cutoff, attack, release; 91 / 93 reverb and chorus send; 14 / 15 / 16 volume, transpose, tune.
With a MIDI channel set, a Multi combination plays each timbre on the set channel plus the timbre's channel.

## PC program

`gui/looks/modm1.json`. Mod-M1 answers the remote protocol (`sdk/remote.c`) as a file player, like Mod-SF2: the
sidebar lists the banks in `B:\SYX\M1\` and the sounds of the open one (programs, then combinations); double click
loads. Tabs: Panel (PERFORM, TUNING) and Effects (reverb, chorus, multi-effect). "Save on unit" writes `B:\MODM1.cfg`. No patch slots.
Without the unit: `make sim`, then `../sim` in `build/sim.d` (it links `build/ROM` and `build/SYX`) and
`gui/build/varios --port "VariOS MIDI (sim)"`. Screenshot checked (2026-12-03); `bare/vemutest.py synths:modm1`
passes (remote name, LCD, a note at its pitch).

## Cards of Korg's M1 software (found 2026-12-03)

`make cards` (`m1cards.py`) turns the card banks of Korg's own M1 software, decoded in `~/Research/Korg/M1`
(`tools/vst2syx.py`, `data/m1ex_dec.bin`, the engine DLL), into one bank per card in `build/SYX/M1`, its PCM in `build/ROM/M1`:
`MPC-NN Title.syx` with 50 programs and 50 combinations, `TSD-NN Title.syx` (T-series sets, 50 programs),
`MPC-0EX M1EX Presets.syx` (100 programs and combinations), each with a `.bin` of the same name holding the card multisounds its
programs use, the card's four drum kits and the drum sounds they use. Layout and the engine tables: the docstring of `m1cards.py`.

- A plugin bank of 100 holds two cards of 50; their combinations name their own card's programs, 0-49 (0-99 in a card of 100). The file names
  are the plugin's card codes and titles (2026-12-04; each card checked by the combination 00 the plugin shows):
  MPC-00P M1 Presets (`make rom`), MPC-0EX M1EX Presets, MPC-01 Memory Card, MPC-02 Synth 1 to MPC-10 Ethnic 1,
  MPC-011 Brass to MPC-016 Environment (MSC-11 to 16), the program cards MPC-11 Akira, MPC-12 World Omnibus and
  MPC-13 Bunmay, and TSD-00PI T1 Presets, TSD-01 Synth to TSD-10 Voice. The cards of 100 (MPC-01, 11, 12, 13) are
  one file each, 100 programs and 100 combinations (until 2026-12-04 two halves of 50, which broke the combinations
  of the first half that use programs 50-99). `MPC_CARDS` gives each card's first slot; the plugin's card id = MSC
  number + 1. `build/render --all` on ModCard (2026-12-04): 33 banks, 3450 sounds, 0 load errors, 5 quiet (Wait......,
  Body/Vocal, Akira Reverse AP, Occult 2, Willow).
  The plugin's kit groups carry the card codes ("MPC-01".."MPC-016", "MPC-11".."MPC-13", "M1EX", "TSD-00".."TSD-10");
  the drum sounds they use agree (MSC-03 Drums 1 kits play card 4's drums, MSC-15 Drums 2 kits card 16's).
  Not converted yet: KLC Presets (bank 13's second half: 12-character names, another record layout) and the
  T1 cards' 100 combinations each (COMB_400 from byte 1036000, card k at + k * 20600; their timbres name programs
  0-199, the T1's 200).
- The loader loads a bank's `.bin` with the bank. Its multisounds are then the card multisounds (program byte
  11 bit 4 / 6, 100 and up), in place of the Plus+1 ones; a card without multisounds (MPC-03, 15, 17-22) keeps the
  Plus+1's. Room for the largest card is set aside at boot.
- **Drum kits (2026-12-04).** A card's drum programs name kits 0-3 of its kit group in the plugin. `m1cards.py` puts
  the four kits in the card's `.bin` (64 keys each: the T-series kits use up to 60), and the loader uses them for a
  bank file that brings no kits of its own (no 51 / 50 dump). Kit keys name the M1's drums 1-44 or the card's drums
  45 and up, which are in the `.bin` and take the Plus+1 drums' numbers while the bank is loaded. MPC-03 Drums 1
  and MPC-15 Drums 2 now have their drum sounds (27 and 13); the T-series sets 24-57 each. Kept per key: sound,
  key, pan, tune, level, decay; not kept: the exclusive group, the second effect output and the cutoff offset.
  Checked: every sound under ASan (below), and MPC-03 "ElectroKit" renders other drums than with the factory kits.
- The plugin's PCM is the M1's with the DC offset removed and some attacks faded in; keys, cents and loops of the M1's
  own multisounds match rev19 (466 of 469 zones).
- Not done: a note without a kit key plays nothing here; in the plugin it plays the next key up that has a
  sound, pitched down (not known whether the M1 does).

## Plus+1 (found 2026-12-03)

The M1 Plus+1 (InVision Interactive) replaces the rear PCM card slot board with 4 MB more samples (U201-U204) and
the OS ROMs with its own. `~/Research/Korg/M1/Korg_M1_Plus1.zip` holds the dumps (readme by dbtx) and the Plus+1
program card. Found in them (`PlusRom` in `m1rom.py`; the install guide in the zip is for another kit, Korg's EXK-M1
with 190 multisounds, and does not match):

- 146 multisounds: the M1's 100, then 46 (100-145: E. Piano 3 ... Doira, Sync 1-3 = DWGS); 89 drums: the M1's 44,
  then 45 (Kick 4 ... Vocal Hit3). The Plus+1 OS keeps the directory layout but shortens zones to 8 bytes and sample
  records to 8 (length, loop length, end with flags; bit 22 = the Plus+1 ROM). Multisounds 0-99 and drums 1-44
  decode to the same samples as rev19, and the first 4 MB of PCM are the same chips.
- U201-U204: 16-bit little-endian words in that order (loop points join within a median of 68 against 4000+ for
  other orders; the M1's own PCM: 208).
- Program card (32 KB, the M1's internal format): a 41-byte header, the four drum kits (30 keys x 10 bytes), the 100
  combinations and the 100 programs. Programs and combinations are as in SysEx; combination timbres name the card's
  programs 100-199. A kit key is: sound (0-based), 0 M1 / 0x80 Plus+1 (sound - 56) / 0xFF none, key, pan, cents
  (steps of 10), key + semitones, level, 0, decay, 0. The SysEx kit tune is then 10 cents per step, as estimated.
  `m1rom.py --card-out` writes it as `INT PLUS1.syx` (4C + 4D + 51, timbres 0-99).
- Rendered A4 of E. Piano 3, Organ 3, E.Bass 2 (Plus+1 sounds): 440 / 220 / 110 Hz. Vemu board and the SDK build in
  Vemu load the 8.4 MB ROM and play `PLUS1`.
- `INT PLUS1.bin` is the board alone, as Mod-JV80 keeps each wave card in its own file: `m1rom.py` checks that the
  Plus+1 OS plays multisounds 0-99 and drums 1-44 exactly as rev19 (same sample records), then keeps 100-145 and
  45-89 with their samples, all in the Plus+1 PCM. The loader appends them to `INT M1.bin`'s.

## Engine

Each sounding oscillator is one voice: multisound zone by key (linear interpolation; the M1 uses an 8-tap filter
whose coefficients are in IC30, not used yet) -> VDF (24 dB low pass, no resonance) -> VDA -> pan, reverb and chorus
sends. Single, Double (with OSC2 interval, detune, delay) and Drums (kit keys with sound, pan, tune, level, decay).
Pitch EG, VDF EG, VDA EG with their keyboard and velocity time switches, keyboard tracking of cutoff and level, the
two MGs (four waveforms, delay, key sync, oscillator switches), aftertouch and joystick routings, mono and hold.
Combinations: up to 8 timbres with level, transpose, detune, pan, key and velocity windows; types single (1
timbre), layer / split / velocity switch (2), multi (8).

CPU in Vemu: about 2.4 % per voice, 3 % base; 32 voices (16 notes of a Double program) reach the 80 % guard, which
then lowers the voice limit. The M1 itself has 16 voices.

### Estimates (engine.c, top)

Pitch EG range (99 = 1 octave), the velocity amount of the pitch EG, oscillator and timbre levels (linear), OSC2
delay time (0.008 s * 2^(v / 8.5)) and the joystick's pitch and amp amounts. Change them in one place
once a reference exists (Korg's M1 plugin: `~/Research/Korg/M1/data/engine/M1.dll`; A/B renders need a Windows
plugin host, planned in `~/Coding/Music/VSTHost/vstwinhost.md`).

Confirmed from the plugin's drum code (2026-12-04): drum tune is 10 cents a step (the engine adds tune x 128 / 10 to
a pitch of 128 a semitone) and drum level is linear, gain 1 + level x 330 / 32768 (about level / 99, as here).

From the plugin, and with the tables taken from the rev19 OS (`m1rom.py`, block "CRV2" of M1.bin; the plugin holds
the same four, 2026-12-04):

- EGs: a stage's time index is 330 x time x (32768 + modulation) >> 22 (time 99 = 255). A rise adds rise[i] to a
  16-bit phase each tick, linear; a fall takes fall[i] x phase / 65536 off it, exponential. A tick is 660 samples
  of the plugin's 31.25 kHz engine (21.1 ms). Attack 50 = 1.4 s, 99 = 3.3 min; a decay to 0 at 50 = 2.6 s. A stage
  to the level it already has still takes its time. The pitch EG is linear both ways.
- Time modulation: keyboard ((329 x amount >> 7) & ~1) x (key - VDF/VDA key), velocity ((329 x amount >> 6) & ~3)
  x (velocity - 64), each within +-16384, summed, doubled; switch bit n (0-3) picks the stage, bit n + 4 makes it
  longer for higher keys / harder notes. Pitch EG: (1316 x (64 - velocity) x velocity time) >> 8.
- MG rate: the phase (16 bits) gains rate[f] a tick: 1.6384 f^2, so f = 50 is 2.96 Hz, 99 is 11.6 Hz.
- MG delay: a counter gains delay[v] a tick up to 65535 (0: at once); the MG is off for the first half and fades
  in linearly over the second. Full depth after 0.24 s at 1, 1.46 s at 50, 22 s at 99.
- Pitch MG depth: depth[i] (8191 at 99, 0.42 of it at 50) x 12387 / 65536 in pitch units of 128 a semitone:
  intensity 99 swings +-12.1 semitones.
- Zones: the M1's zone bytes 6-7 are a level (scales the amp level, 1 + v x 330 / 32768) and a cutoff offset (in
  cutoff steps); set on 208 of the 469 rev19 zones. M1.bin and the card files carry them ("M1R3", 8-byte zones).
- VDF (used since 2026-12-04, M1.dll sub_180088910 note-on, sub_180082C70 tick, sub_180084D50 per sample, table set-up
  sub_180081D00): a cutoff sum in units of 768 an octave, 0..8191, unit i = 440 x 2^((i - 4416) / 768) Hz (8.2 Hz at
  0, 13.3 kHz at 8191). Cutoff x 82.75 (99 = 8192) + within +-8192 [64 a semitone of the key above C1 (the key with
  the transpose, not the oscillator octave) + zone offset x 82 + floor(329 x kbd / 256) x (key - VDF key)], clamped to
  0..8191; then + EG + aftertouch / joystick + MG, clamped again. EG: level x 330 x ((660 x intensity x (16383 + v))
  >> 16) / 65536, v = (velocity - 127) x a for a = floor(329 x velocity intensity / 256) >= 0, else velocity x a
  (EG 99, intensity 99, full velocity: about 8140 units). Aftertouch / joystick: 21056 x (pressure(0..127) x amount +
  ((bend(+-8192) x (sweep << 8)) >> 14)) >> 16. MG: wave(+-1) x depth, depth = 42112 x (js(0..127) x a(js amount) +
  pressure x a(aftertouch amount)) >> 16 + fade x VDF depth[intensity] (OS 0x10A92, 8068 at 99), a(k) = min(127,
  round(k x 128 / 99)); an MG frequency index of 0 (after the joystick's freq + (js x amount) >> 3) stops the MG. The
  pitch MG has the same depth sum with its own table. The filter: four equal one-pole low passes (24 dB); the plugin
  has a resonance (a 1st-order all-pass in the feedback) behind a byte of its own that is 0xFF (off) on 3550 of its
  3657 programs, as for every M1 SysEx program. Its pole table: see `vdfpoles.py` (made from the formula, not copied;
  `vdf.h`). The plugin moves the pole linearly over one 660-sample tick (faster for big jumps); Mod-M1 over each
  32-frame block. Programs with a slow VDF attack from a low cutoff are now quiet in `make test`'s short notes (MPC-20
  Look Out!!: cutoff 0, EG attack 36, 65 Hz for the first 0.2 s).
- VDA: level x 82.5 + 4 x keyboard track (within +-2048) + aftertouch, a sum within 0..8191 (99 = 8168), times
  the velocity table's gain (48 dB range at sensitivity 99). So programs with level 0 and keyboard or aftertouch
  amp (Sensitive, Sensitouch) sound.
- Drum keys: byte 4 is the level, byte 5 the decay (scales only the decay stage, 1 + v x 330 / 32768).

## Effects

Each of the two M1 effects (33 types) is mapped by its name: reverbs -> VariOS reverb, chorus / flanger /
symphonic -> VariOS chorus, delays, phasers, tremolo, EQ, exciter, drive and rotary -> VariOS multi-effect; the
"Delay/x" types use the multi-effect's delay plus the reverb or chorus. The first effect wins a part that both want.
The wet level follows the effect's balance. The delay times are passed on to the multi-effect's Stereo Delay (and,
for Stereo / Cross Delay, the right time and the feedback): its factory time is a tempo-synced 500 ms, so with an
all-wet balance a program such as Piano 16' (10 ms / 5 ms delay, balance 100) sounded half a second late (heard on
the unit 2026-12-03, fixed the same day; checked in Vemu: full level within 10 ms). The other M1 effect parameters,
placement (serial / parallel) and outputs 3/4 are not passed on. The multi-effect takes the dry sound (bus slots
4/5), as on Mod-JV80.

## ROM layout (found 2026-12-03)

Details in the docstring of `m1rom.py`. In short: the OS (rev 19, NEC V50) holds the multisound directory (100 x 14
bytes at file 0x1DF38), the zone lists (10 bytes per zone: sample record, top key, root key, cents) and the sample
records (start, loop start, end, as word addresses; bit 20 of the end selects the upper 1M words of the 2M-word PCM,
bit 26 of the loop start means looped). Drum sounds are the 44 records at data offset 0x5B9E. The 23 DWGS waves
are 8 single-cycle tables (512 ... 4 words) each, wave k at word k * 0x3FC.

SysEx: program 143 bytes, combination 124 bytes, global 861 bytes (21 + 4 kits of 30 keys x 7 bytes). The program
layout follows the MIT-licensed Patchwork editor (monstrous-media/patchwork, `ParameterMap.swift`), checked on the
factory programs (Universe = Choir + Lore double, Piano 16' = piano an octave down, Drums #1-3 = kits 0-2). The
combination and kit layouts were read from the factory data (not from a document): timbre = program, level,
transpose, detune, pan, key top / bottom, velocity top / bottom, flags, channel (bit 4 = off). The all-data dump
packs from the 3rd byte after the function byte; the loader also tries other offsets.

## Checks

- NT multisounds ("no transpose": Lore NT, Drop NT, ...) have root key + 128 in the zone; they play at their own
  pitch on every key (fixed 2026-12-03: before, far too low).
- Sample rate 31.25 kHz and pitch = root key minus the zone's cents: over 54 looped zones the period measured in
  the data matches with a median of -0.1 cents (interquartile range 7 cents). The other readings (32 kHz, plus the
  cents) were 37-41 cents off or spread by 81 cents.
- Rendered A4 of Guitar 1, Fretless, Pick Bass and Piano 16': within 1.5 cents of 440 Hz (or its octave).
- `make test`: every sound of every bank plays (6 notes each with controllers) under ASan/UBSan; no NaN; only
  `Wait......` (an empty program) is silent. The banks: the factory file, plus six files that `test/mkdumps.py` makes
  from it in the other formats (4C with and without the memory byte, 4D alone, single 40 / 49, 4C + 4D + 51, the
  all-data dump in a .MID): 905 sounds. With the card banks of `make cards` (2026-12-04): 43 banks, 4155 sounds,
  no load errors, 10 quiet with the plugin's EGs and VDA (Wait...... in 5 files; Body/Vocal; MPC-17 Reverse AP,
  Occult 2 and Willow, quiet with or without the card file; MPC-20 Alien Work, peak 0.0017). Sensitive and
  Sensitouch sound now. With the plugin's VDF (2026-12-04): 11 quiet, the new one MPC-20 Look Out!! (peak 0.0007; its
  filter opens slowly from 65 Hz, 0.047 with the filter left out). After the flog2 fix (2026-12-04: it returned
  ln, not log2, so EG fall rates were wrong): 10 quiet again, Look Out!! sounds. Vemu `synths:modm1` passes. A combination of the 4D-only file renders the same as in the factory
  file (factory programs from the ROM). No M1 file from another source was tried.
- Vemu board (2026-12-03): `B:\SYX\M1\COMBIS.syx` (4D only) selected by CC0 / CC32 / Program Change shows and
  plays `C03 Brass 1&2`; a `.MID` bank loads.
- `make check`: unit build, no FPU in panel/loader code, no library helpers.
- Vemu (`make -C ../../Vemu synth-modm1`, `build/vemu run modm1`): boots, loads the ROM and the factory bank,
  plays, panel and program changes work.

## Not done

Editing of the M1 parameters and our own bank (`sdk/patch.h`); the MSC sample cards (no dumps); the M1's effect parameters; the 8-tap interpolation; sequencer data.

## Tools and files

| File | Role |
|---|---|
| `m1rom.py` | M1 / Plus+1 ROM dumps -> `INT M1.bin`, `INT PLUS1.bin` (layout in its docstring), the Plus+1 card -> `INT PLUS1.syx`; `--list` prints the multisounds and drums |
| `m1cards.py` | the cards of Korg's M1 software -> `.syx` + `.bin` per card (`make cards`) |
| `engine.c` | voices, MIDI, render; the estimates at the top |
| `vdfpoles.py` | writes `vdf.h`, the VDF's pole for each cutoff sum (Korg's plugin's formula, at 44.1 kHz) |
| `store.c` | ROM files, bank list, SysEx parser, sound selection (integer) |
| `menu.c` | panel, parameters, effect mapping, settings file |
| `modm1.h` | shared declarations, program / combination / kit byte offsets |
| `test/mkdumps.py` | test banks in the other dump formats, from the factory file |
| `test/render.c` | PC harness: `VA_ROOT=build build/render BANK SOUND out.wav BLOCKS < events`, or `--all` |
