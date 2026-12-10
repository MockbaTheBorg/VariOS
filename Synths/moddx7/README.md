# Mod-DX7

A DX7-compatible six-operator FM synth for the VariOS, with the engine of [Dexed](https://github.com/asb2m10/dexed).

**Status: 0.1 runs on hardware (2026-11-29): the ROM1A factory voices sound right, a 9-note chord of E.PIANO 1 or
E.ORGAN 1 takes about 45 % CPU. 0.2 (two parts) is built and tested on the PC only.**

## What is Dexed and what is not

`dx_core.c` is a C port of Dexed's `msfa` engine and its Mark I engine (Dexed's default). `test/engine.sh` runs
both over 20,000 random voices: the output is the same, sample for sample. One difference on the unit: amplitude
modulation uses a float `exp()`. Typical voices then differ by less than -60 dB; voices with deep feedback behave
like noise and differ more. With Dexed's `exp()` the test is exact for those too.

Left out: the OPL engine, microtuning, MPE, Dexed's filter and its effects, 16-bit rounding of each voice.
Added: the VariOS's reverb, chorus and multi-effects.

The engine source is in `dexed/` (commit in `dexed/COMMIT`). `msfa` is Apache 2.0, the Mark I engine GPL v3, so
the port is GPL v3. Private use only: the built image contains Roland code and must never be shared.

## Install

    make -C ../../SDK moddx7                # Mod-DX7.app into ModCard/
    ../../Tools/newcard                     # into the card image (the real card: Tools/mycard sync)

Copy your DX7 SysEx banks into `RomCard/SYX/DX7/` first.

Boot from the card and choose **MOD-DX7**.

## Voices and banks

- `.syx` files: 32-voice dumps (several per file are fine, up to 1024 voices), single voice dumps, bare 4096-byte
  banks.
- At boot: the saved file, else the first `.syx` in `\SYX\DX7`, else in `\SYX`, else in the card root. The card
  keeps each synth's SysEx files in its own folder under `\SYX` (`DX7`, `M1`).
- DX7 SysEx over MIDI (single voice, 32 voices, parameter change) is implemented. **Whether the VariOS passes
  long SysEx to us is unknown**; this is the first thing to learn on hardware.
- MENU > Store syx writes the edit buffer into `B:\SYX\DX7\USER.syx` (a normal 32-voice dump).
- MENU > Store syx writes the voice with its present name.

## Patches

Our own patches are on top of the sources, which are the factory sounds (no Factory bank): the open user bank
(U001-U128), one of `B:\BNK\DX7\User0.bnk` .. `User9.bnk`, picked with Disk > User bank or the PC program
(`../../SDK/api/patch.h`; names of 16 characters), each patch with 8 sequencer patterns for the PC program; an older
version's bank becomes User0.bnk. MENU: `User bank`, `Load patch`, `Save patch`, `Rename`, `Revert`, `Delete`, `Init patch`. Program change: CC 0 =
100..109 User0..User9. The PC program lists them under `Patches`, next to `Sources`. PC tests only.

A patch keeps both parts' voices and the play and effect settings. Our factory voices are a SysEx file,
`B:\SYX\DX7\Factory.syx` (16 voices, the rest INIT VOICE; our own, not Yamaha's), written by
`make -C Synths factory-moddx7` from `test/factory.c` into `RomCard/SYX/DX7/`.

## Two parts

Page PARTS, "Mode":

| Mode | What plays |
|---|---|
| Singl | part A only (as 0.1) |
| Dual | every note on both parts (layer) |
| Split | A below the split point, B from the split point up |
| Multi | A on the MIDI channel of the menu, B on "B Ch" (with Omni, A takes all other channels) |

"Edit" chooses the part that VALUE, the voice list, the editing pages, SysEx, PREVIEW and Store work on; on
the voice screen ENTER switches between A and B. Pages PART A / PART B set level, pan, octave, detune of B and
B's channel. Each part has its own voice, LFO, pitch bend, wheel, aftertouch, sustain, volume and expression; in
Dual and Split both follow the same channel, and program change picks A's voice. Play, portamento, controller
ranges, effects and the voice bank are common. The parts share the polyphony: a layer gives half as many notes.

## Panel

The first page is the voice screen: VALUE selects a voice at once. ENTER reloads it (drops edits), or switches
between part A and B when two parts are on.
`<CURSOR` / `CURSOR>` change pages, C1-C3 and VALUE edit, EXIT goes back.

Pages: parts; algorithm; operator (choose OP1-OP6 here), its frequency, tuning, envelope, key scaling; LFO; pitch
envelope; play and portamento; wheel, aftertouch, breath, foot; global (volume, engine, tune); effects.

MENU: User bank, Load patch, Save patch, Rename, Revert, Delete, Init patch, Load file, Drive, Store syx, Init voice, MIDI Ch, Voices (2-24, default 16), Knob mode, CC
edits, Save cfg (`B:\MODDX7.cfg`), Reset cfg, Panic, Load, About.

Name patch: `<CURSOR` / `CURSOR>` move the underline cursor over the 10 characters, VALUE changes the character
under it (space, A–Z, a–z, 0–9, `-_.,'!?#&+/()*:=@`), ENTER keeps the name, EXIT drops the changes. The first 10
characters also name the edit part's voice, which Store syx writes.

## MIDI

Notes, velocity, pitch bend, mod wheel (1), breath (2), foot (4), portamento time (5) and switch (65), sustain
(64), volume (7), expression (11), aftertouch, program change (bank by CC 32), all notes / sound off. Effects
controllers as in the other instruments. Voice parameters have controller numbers too, but only react with
"CC edits" on, so a keyboard's knobs cannot change a voice by accident.

## PC program

`make -C ../../GUI run`.

## Tests

## CPU

About 45 % for 9 notes (0.1), so 16 voices come close to the guard. Voice limit and load: MENU > Load. A guard lowers the voice limit when a block takes
more than 80 % of its time; Panic restores it.

## Files

`dx.h`, `dx_core.c`, `dx_tables.c` (from `gen_tables.py`): engine. `synth.c`: voices, MIDI, render. `carts.c`:
banks and files. `params.c`, `menu.c`: panel and PC remote.

**Controller numbers changed on 2026-12-01: `../../docs/midi.md` replaces any numbers above.**
