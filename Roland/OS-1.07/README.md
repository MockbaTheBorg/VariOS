# OS 1.07 with a remote front panel

Roland's OS 1.07 (VariOS mode, `original.BIN`) with one addition: the PC program (`GUI/`, look `os107.json`) shows the
unit's LCD and LEDs and works its keys, VALUE and knobs C1-C3, as it does with our own synths. Everything else is the
plain OS. `make` builds `build/OS-1.07.APP` (about 0.5 MB, the same size as Roland's); it replaced Roland's `ModCard/OS-1.07.APP`
on 2026-12-05 (the plain image is `original.BIN`).

## What changes

The protocol is the one of our synths (`SDK/api/remote_proto.h`), commands LCD and PANEL only; every other SysEx
(Roland's own, V-Producer's block 60) reaches the OS as before. INFO stays unanswered, so the PC still finds the unit
as OS 1.07 and reads its parameters the Roland way.

| Patch | Where | What it does |
|---|---|---|
| `remote_usb0` | pool 0x8C0311CC (USB task, cable 0 handler 0x8C098700) | takes SysEx starting `F0 7D 57`, answers LCD and PANEL |
| `remote_wait` | pool 0x8C0C49FC (panel task, wait 0x8C0406E6) | hands the PC's panel packets to the OS dispatcher 0x8C0C43E0, in the panel task, as the H8's own |
| `remote_h8tx` | the 5 pool slots of the H8 sender 0x8C02FE80 | notes LED packets `97 row column value` |
| `remote_lcd` | code entry 0x8C0281D0 (LCD packet sender, 12 bytes, replayed by `entry.S`) | follows the HD44780: text, cursor, custom characters |
| copier | boot jump literal 0x8C00102C | copies the code (appended after the image) to 0x8CFB1000 before the OS starts |
| heap start | 0x8C0F7BFC: 0x8CFA5E2C to 0x8CFB9000 | the code sits above what the OS clears at boot; the 44 MB wave memory stays |

Panel packets as the H8 sends them on the unit: keys `91/90 code>>4 code&15`, knob `94 k v&63 v>>6` (v = 0..127 as the H8 sends it, though the field has 10 bits; k = 0..2),
VALUE `95 0 d&15 d>>4&15`. The LCD reply ends with the 8 custom characters and the LEDs MIDI, TEMPO, PC, USB, MENU.

## Checked

Vemu only (2026-12-05), started from the card through the launcher: boots to `001 Part1` in the same time as the plain
OS. MENU, VALUE, ENTER, EXIT and C1/C2 from the PC change the screen as on the unit (MENU opens Menu1 with the MENU LED
on, a knob shows its popup), LCD and LEDs follow, 4 samples imported in a row over the USB disk. Not yet on the unit.
