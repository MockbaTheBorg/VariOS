# Writing a look for your synth

A "look" is a JSON file that tells the PC program (`gui/build/varios`) how to lay out one synth: its tabs, which of
the synth's pages go in which titled box, and longer names for its controls. This file is for whoever made a synth
in `instruments/<name>/` and wants it to look right in the program. The full reference is in `../README.md`
("Description files"); this is the short path.

## Before you start

Your instrument must answer the program. In the instrument:

- describe parameters and pages with `sdk/ui.h` (`struct va_param`, `struct va_page`, `struct va_ui_def`);
- fill a `struct va_remote_def` (example: `instruments/modcz/menu.c`);
- add `../../sdk/remote.c` to `SRCS`;
- call `va_remote_init()` at start and `va_remote_midi()` for SysEx in `instrument_midi()`.

That alone is enough to use the synth: with no look, the program shows one "Panel" tab with every page in the
synth's own order. The look only makes it tidy.

## Steps

1. Copy a look close to yours. `modcz.json` (subtractive, three tabs) or `modsf2.json` (small, two tabs) are good
   starting points; `modjv80.json` shows patch slots and `page_labels`.
   ```sh
   cp gui/looks/modcz.json gui/looks/<name>.json
   ```
2. Set `synth`, `match.vsr` and `accent`. `match.vsr` must be exactly the name your synth's INFO reply gives
   (the `name` in your `struct va_remote_def`).
3. Lay out `tabs` and `sections` using your page titles exactly as written in your `struct va_page` table
   (`title`, case and spaces included).
4. Write `labels` for your CCs (the unit shows 5 characters; here you can say "Cutoff" instead of "Cutof").
5. Check it, then look at it:
   ```sh
   make -C gui test-looks          # every look reads, is found by its synth name, sections fit the tabs
   make -C gui shot-<name>         # screenshots with your simulator: gui/build/<name>.png, -tab1, -tab2
   ```
   `shot-<name>` needs `make -C instruments/<name> sim` to work (it builds it for you). Or run it live:
   `make -C instruments/<name> sim`, run `../sim` inside `instruments/<name>/build/sim.d`, then
   `gui/build/varios --port "VariOS MIDI (sim)"`.

Looks are read again every time a synth connects, so edit, restart the simulator, and see the change.

## The file

```json
{
  "format": 1,
  "synth": "MOD-CZ",
  "driver": "vsr",
  "match": { "vsr": "MOD-CZ" },
  "accent": "#f0a23c",
  "include": ["mfx.json"],
  "tabs": ["Panel", "Matrix", "Effects"],
  "options": { "once": true },
  "sections": [
    { "tab": 0, "column": 0, "title": "CONTROLLERS", "pages": ["MASTER", "LFO/GLIDE"] },
    { "tab": 0, "column": 1, "title": "OSCILLATORS", "pages": ["OSC 1", "OSC 2", "OSC 3"] },
    { "tab": 2, "column": "below", "title": "MULTI-FX", "pages": ["MFX", "MFX CTRL", "MFX MIX"] },
    { "tab": "settings", "column": 0, "title": "TUNING", "pages": ["TUNING"] }
  ],
  "labels": { "74": "Cutoff", "71": "Emphasis", "0": "Bend range" },
  "page_labels": [
    { "page": "COMMON", "label": "Level", "text": "Patch level" },
    { "label": "Analg", "text": "Analog feel" }
  ],
  "choices": { "29": ["Low pass", "Band pass", "High pass"] }
}
```

| Key | Meaning |
|---|---|
| `format` | always 1 |
| `synth` | name in the window title |
| `driver` | `"vsr"` for our synths |
| `match.vsr` | the synth name from its INFO reply; this is how the file is found |
| `accent` | CSS color for the synth's highlights; pick one not used by another look |
| `include` | other files merged in after this one; use `["mfx.json"]` if you use the SDK multi-effect (`sdk/fx.c`), which gives its types and controls their names |
| `tabs` | up to 6 names; "Settings" is always added at the end |
| `sections` | titled boxes of your pages: `tab` (index, or `"settings"` for the Settings tab), `column` (0-7, or `"below"` for full width under the columns, for a box whose size changes), `title`, `pages` (up to 8 titles) |
| `labels` | longer control names by CC number; `"0"` names every control without a CC |
| `page_labels` | controls without a CC, by their 5-character label; add `"page"` only when the same label means two things |
| `choices` | longer names for a list control's choices, by CC |
| `live_labels` | controls whose names follow another setting (see `../README.md`) |
| `effects` | each effect's parameters by type, so the window draws only the ones the chosen type uses (`mfx.json`, written by `bare/tools/fxtables.py`) |
| `options` | see below |

Options:

- `once`: a parameter that appears on several of the unit's pages gets only one control per tab.
- `user_slots`: N: the synth stores edited sounds in N user slots (VSR WRITE); shows the slot number and name fields for storing.
- `no_sound_files`: no Open / Save file buttons.
- `patch_bank`: the MIDI bank of our Factory bank (CC 0, default 0). The open user bank is 100-109 (User0-User9, protocol 7; an older unit: `patch_bank` + 1), picked in the Patches tab. The Factory bank's unused slots are not listed. The patch list numbers them as the unit's Home does.
- `card_only`: no drive choice in the browser.
- `vector`: `{ "x": cc, "y": cc, "corners": ["A", "B", "C", "D"] }`: a joystick pad for those two CCs under the
  page that has both (MOD-WS; `../README.md` "Vector pad").
- `no_defaults`: a double click on a control without a CC brings back the patch's own value, not a default.

JSON has no comments: keep notes in your instrument's README instead.

## Tips

- Pages you leave out of `sections` still show, after the listed ones. Use that while you work, and make sure
  the final look lists them all.
- A page title in `sections` that your synth does not have is skipped without a warning; `test-looks` does not know your
  pages, so check the screenshot.
- Put about the same number of controls in each column of a tab; four columns fit a normal window.
- Group like the unit's front panel and manual, not like the page order in code.
- Limits: 256 parameters, 64 pages, 128 patches, values 0-127, 12-character patch names.
- Do not edit `mfx.json` by hand: `bare/tools/fxtables.py` writes it.
- Do not edit other synths' looks. A personal override can go in `~/.varios/looks/`, which is searched
  before `gui/looks/`.

When it works, add a line for your synth to `../README.md` if its layout needs explaining, and mention the look in
your instrument's README.
