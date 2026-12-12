# A/B against Korg's and Roland's plugins

These scripts compare our synths with the plugins they follow. The plugins run offline in `vst3winhost`
(`~/Coding/Music/VSTHost`). Our side uses each synth's PC renderer (`Synths/<synth>/build/render`, built by
`make -C Synths test-<synth>` or, quicker, `mkr.sh <synth>`).

Scratch files go to `$AB_WORK`, by default `.tmp/ab/` at the top of the repository. Never commit them: plugin states
and renders hold the plugins' data. Python that reads plugin data runs with `python3 -I`, as the scripts do.

## The host

    vst3winhost PLUGIN --render OUT.wav --events-blocks EVENTS --dur SECONDS [--program N] [--state FILE]
                [--tempo BPM] [--param INDEX=VALUE] --rate 44100 -q

- EVENTS uses the same format as our renderers: `<block> <status hex> <data1> <data2>` per line, with 32-frame
  blocks.
- `--state` loads a state and writes the plugin's state back to it when the host quits. Always pass a copy.
- To get a plugin's default state, render once with `--state` naming a file that does not exist yet.

## Analysis

| Script | What it gives |
|---|---|
| `abcmp.py A.wav B.wav` | Onset, peak, envelope every 0.1 s, f0 and spectral centroid at three times |
| `lvl.py PLUGIN.wav OURS.wav` | One line: early (0–150 ms) and peak level difference (ours minus plugin), centroids, f0 |
| `harm.py F0 REF.wav X.wav [CUTOFF]` | Harmonic levels of X against REF (dB), plus Mod-WS's 4-pole filter model |
| `f0trk.py A.wav B.wav [STEP]` | Pitch of both every step (wave sequences, pitch envelopes) |
| `xfc.py WAV...` | Root against octave energy every 40 ms (crossfades) |

## Korg

- **M1** (`kab.sh`, `kbatch.sh M1 modm1 2 ...`):
  - The default state is in combination mode. `--program N` plays combination N, which is our bank 2 ("COMBIS")
    sound N.
  - The state is zlib-compressed from offset 32.
  - The plugin ignores a SysEx mode change, and its effects cannot be switched off. Compare early levels (`lvl.py`).
- **WAVESTATION** (`drystate.py ws`, `wsfilt.py`, `wsset.py`, `wsedit.py`, `wspart.py`, `wsp.py`):
  - The state "WSAL" is not compressed. RAM1 performances start at offset 16 and take 181 bytes each, as ours do.
    RAM1 patches start at 27166 and take 426 bytes each.
  - `--program N` plays RAM1 performance N, which is our bank 0 sound 35+N.
  - The scripts edit the plugin state and print the matching `--set` arguments for Mod-WS's renderer. This gives
    both sides one part, one oscillator and a chosen cutoff or wave.
  - The plugin's wave sequences follow the host tempo (`--tempo`, default 120).
- **TRITON Extreme** (`drystate.py triton [--master]`, `txedit.py`, `txab.sh`, `tbatch.sh`):
  - The state is JSON with a JUCE trailer.
  - The offline render ignores program changes. A MIDI program change, bank select and an edited program number in
    the state all have no effect. Only the program in the state plays, which is Bank A P000 "BD Grand Concert",
    our entry 0 sound 0.
  - `txedit.py` changes that program's settings by their keys. `txab.sh` makes the same change on both sides.
    Our renderer takes `--set BYTE VALUE` on timbre 0's program record.
  - `--master` also switches off ValveForce and the master EQ, which we do not have.
- **ARP Odyssey**:
  - The plugin is parameter-based, and its state is JSON (`dsp_settings`, values 0–1).
  - Our factory patches are our own, so a comparison needs a mapping of the parameters. This is not done yet.

## Roland

- **XV-5080** (`xvstate.py`, `koastate.py`, `xvdump.py`, `xvab.sh`, `xvabr.sh`, `xvbatch.py`, `batchsum.py`):
  - The scripts put one of our patches (or a rhythm set) into the plugin's temporary patch and switch its effects
    off.
  - They read the parameter descriptors from the plugin binary through `Tools/rom/modxv3080/`.
  - Work files are in `$AB_WORK/xv/`:
    - `def.state`: a saved plugin state.
    - `rootab/` and `root/`: card folders for VA_ROOT.
    - `ev.txt` and `evd.txt`: events.
  - `xvbatch.py` prints level, balance, envelope and spectral distance for each patch. `batchsum.py` summarizes the
    output.

## Results of the review of 2026-12-12

The results are in the synths' READMEs:

- Mod-M1: +8 dB.
- Mod-WS: the pan law and the output level.
- Mod-TRex: +4.4 dB.
- Mod-XV3080: the earlier A/B.

Open items:

- Mod-WS: wave sequences step sooner in the plugin.
- Mod-WS: LeadRockGuitar part 2 plays an octave low.
- Mod-M1: the combination timbre level is still a linear estimate.
- Mod-TRex: the mf multisample is brighter at low velocity.
- Mod-ARP: no parameter mapping yet.
