/* VariOS instrument remote protocol: shared by the instruments (sdk/remote.c) and the PC (gui/).
 * SysEx over USB MIDI, port "VariOS MIDI". One reply per request.
 *
 *   request  F0 7D 57 cmd seq payload F7        7D = non-commercial ID, 57 = 'W'
 *   reply    F0 7D 57 (cmd | 0x40) seq payload F7
 *   refused  F0 7D 57 7F seq cmd F7             unknown command or bad arguments
 *
 * With no reply the PC sends the same bytes again, same seq. The instrument answers a repeated OPEN or PANEL without
 * doing it again.
 *
 * All payload bytes are 7-bit. "str" is ASCII ended by a 0 byte. "name" is VSR_NAME_LEN bytes without an end
 * mark. "u14" = 2 bytes, "u28" = 4 bytes, least significant first. "ix" is a parameter index: u14 since version 3
 * (one byte before). Version 2: parameter ids ("cc"), patch slots and the number of user slots are u14 (before: 1
 * byte). An id is a controller number, or VA_NRPN2(msb, lsb) of nrpn.h. The instrument describes itself: nothing
 * about a particular synth is built into the protocol. The standard effects block (sdk/fxstd.h, ids NRPN MSB 1-3)
 * is the one thing the PC program knows from gui/looks/mfx.json: the parameters of its effect types
 * (VSR_FX_SLOT ids) show their values as plain numbers, so the PC asks no TEXT for them.
 *
 *   cmd      request payload              reply payload
 *   INFO     -                            version, nparams ix, npages, nfactory u14, nuser u14, synth str, firmware str
 *                                         (nfactory: one byte before version 6)
 *   PARAM    index ix                     index ix, cc u14, choices, default, label str, choices x name str
 *                                         (no names if choices > VSR_MAX_CHOICE_NAMES)
 *   PAGE     index                        index, count, count x param ix, title str (param >= nparams:
 *                                         none, or one that follows the patch on the unit; before version 5
 *                                         always three params, no count)
 *   TEXT     index ix, first, count       index ix, first, count, count x str   (the unit's own value display;
 *                                         count may come back smaller than asked)
 *   STATE    -                            rev u28, bankrev u28, slot u14, edited, cpu u14, voice limit, voices,
 *                                         MIDI channel (0 = omni), save state, name,
 *                                         then (version 6) factoryrev u14, then (version 7) the open user bank
 *                                         (0..9: User0..User9, MIDI bank 100..109; VSR_NO_USER_BANK: none)
 *                                         (bankrev changes with the user slots, and since version 6 when another
 *                                         user bank opens: the PC reads the user slots again; factoryrev changes
 *                                         with the factory slots: the PC reads those again)
 *                                         then the voices sounding now (127 = not counted; older builds end
 *                                         without this byte)
 *   VALUES   first ix, count              first ix, count, values
 *   SET      (index ix, value) pairs      -
 *   PATCH    slot u14, first ix, count    slot u14, first ix, count, name, values   (slot: factory first, then user)
 *   PUT      first ix, count, values      -          into a staging patch
 *   COMMIT   user u14, name                   -          staging patch -> user slot, bank saved
 *   STORE    user u14, name                   -          current patch -> user slot, bank saved
 *   LOAD     slot u14                     -          slot -> current patch
 *   NAME     name                         -          rename the current patch
 *   LCD      -                            cursor mode, cursor column, cursor row, 2 x 16 characters
 *                                         (what the LCD shows now, characters & 0x7F; mode VSR_CURSOR_*),
 *                                         then (version 4) 8 x 8 bytes: the custom characters, slots 0-7, rows
 *                                         top first, 5 dots (bit 4 = left); codes 0-7 and 8-15 show them
 *                                         then, when the unit sends them, 5 LED values: MIDI, TEMPO, PC, USB,
 *                                         MENU (0 off, 1 on, 2 / 3 blinking); the PC reads them if present
 *   KNOBS    - or k, ix                   3 x (assigned ix, used ix)    (version 4) the Home knobs C1-C3
 *                                         (docs/ui.md): assigned = the patch's own (nparams = the synth's
 *                                         default), used = what the knob controls now (nparams = nothing).
 *                                         With k, ix: patch knob k := ix first (ix = nparams: back to default)
 *   WAVE     param ix, value              param ix, value, kind, loop from, loop to, VSR_WAVE_POINTS x (low, high)
 *                                         a picture of the wave this choice plays (instruments that play waves;
 *                                         others refuse): kind VSR_WAVE_*, the loop in points (from = to: none),
 *                                         the points 0..127 (64 = silence) across one cycle or the whole sample
 *   SHOW     -                            count, count x str    what a large display of the synth shows: lines
 *                                         "key=value" the synth chooses (at most VSR_SHOW_LINES of VSR_SHOW_LEN
 *                                         characters; the PC program's look option "screen" draws them; others
 *                                         refuse)
 *   PANEL    (kind, arg) pairs            -          front panel actions, as if done on the unit:
 *                                         VSR_PANEL_PRESS / RELEASE: arg = VSR_KEY_*
 *                                         VSR_PANEL_KNOB + k (k = 0..2 for C1..C3): arg = position 0..127
 *                                         VSR_PANEL_TURN: arg = VALUE steps, 7-bit two's complement
 *
 *   UBANK    bank                         -          (version 7) open user bank 0..9 (User0..User9): the open one
 *                                         is saved first; STATE then tells the bank, the user slots change
 *   FACTORY  on                           -          (version 8) 1: the Factory bank takes saves until the unit
 *                                         restarts or 0 comes (the PC program's setting, to tune the factory
 *                                         patches); its file stays marked protected. Refused without one
 *   FSTORE   slot u14, name               -          (version 8) the current sound into factory slot 0..127,
 *                                         FACTORY 1 first; factoryrev of STATE then changes
 *   TEMPO    - or v u14                   v u14, source           the unit's tempo (tempo.h), BPM x 10, and
 *                                         its source (0 internal, 1 MIDI clock). With v: set it first. An instrument
 *                                         without tempo (or an older build) refuses
 *
 * Sequencer patterns (patch.h; an instrument without them refuses). The PC plays them, the unit only keeps them
 * with the patch. A step is "degrees u28 (25 bits), octave + 2, flags (1 accent, 2 slide)": 6 bytes.
 *   PATTERNS -                            patterns per patch, most steps per pattern
 *   PATGET   slot u14, pattern,           slot u14, pattern, first, count, length (0 = no pattern), mode, scale,
 *            first, count                 root, swing, gate, velocity, accent velocity, count x step
 *                                         slot VSR_CURRENT = the current patch; others as PATCH
 *   PATPUT   pattern, length, mode,       -    into the current patch (STORE saves them with the bank); count <=
 *            scale, root, swing, gate,         VSR_PUT_STEPS; steps past the length are cleared
 *            velocity, accent velocity,
 *            first, count, count x step
 *
 * Instruments that play files (INFO ends in a flag byte 1) have no patch bank and add:
 *   BROWSE   -                            rev u14, nentries u14, npresets u14, preset u14, load state, percent,
 *                                         memory used u28 (KB), memory total u28, folder str, file str, error str
 *   ENTRIES  first u14                    first u14, count, count x (is folder, name str)      the folder
 *   PRESETS  first u14                    first u14, count, count x (bank u14, program, name str)
 *   OPEN     entry u14                    -          open a folder or file of the list
 *   SELECT   preset u14                   -          load a preset of the open file
 *   DRIVE    0 = card, 1 = internal       -
 *   SAVE     -                            -          save the settings on the unit
 * rev changes whenever the folder or preset list does. count may be smaller than what is left.
 * A file player that stores edited sounds on the unit may add:
 *   WRITE    slot u14, name                   -          the edit buffer -> that slot of its user patches
 */
#ifndef VA_REMOTE_PROTO_H
#define VA_REMOTE_PROTO_H

#define VSR_ID0         0x7D
#define VSR_ID1         0x57
#define VSR_VERSION     8           /* the PC program also speaks 1 to 7 (older builds) */
#define VSR_NO_USER_BANK 127
#define VSR_NOT_COUNTED 127
/* an effect type's parameter of the standard effects block (NRPN MSB 1-3, LSB 16..): a plain number */
#define VSR_FX_SLOT(id) ((id) >= 256 && (id) < 640 && ((id) & 127) >= 16)
#define VSR_FX_SLOTS_MAX 32         /* parameters per type, at most (the multi-effect) */
#define VSR_MAX_CHOICE_NAMES 64     /* PARAM: more choices than this are a number range 0..choices-1: no names
                                     * are sent, the value texts come from TEXT */
#define VSR_NAME_LEN    16          /* a patch name; 12 before version 7 */
#define VSR_REPLY       0x40
#define VSR_REFUSED     0x7F
#define VSR_MAX_REQUEST 80          /* bytes, F0 to F7: the PC keeps requests short */
#define VSR_MAX_REPLY   512
#define VSR_CHUNK       32          /* most values per VALUES / PATCH / PUT message */
#define VSR_MAX_PAIRS   24          /* most pairs per SET */

enum {
    VSR_INFO = 1, VSR_PARAM, VSR_PAGE, VSR_TEXT, VSR_STATE, VSR_VALUES, VSR_SET, VSR_PATCH, VSR_PUT,
    VSR_COMMIT, VSR_STORE, VSR_LOAD, VSR_NAME,
    VSR_BROWSE, VSR_ENTRIES, VSR_PRESETS, VSR_OPEN, VSR_SELECT, VSR_DRIVE, VSR_SAVE,
    VSR_LCD, VSR_PANEL, VSR_WRITE, VSR_WAVE,
    VSR_PATTERNS, VSR_PATGET, VSR_PATPUT,   /* 25, 26, 27 */
    VSR_SHOW,                               /* 28 */
    VSR_KNOBS,                              /* 29, version 4 */
    VSR_TEMPO,                              /* 30 */
    VSR_UBANK,                              /* 31, version 7 */
    VSR_FACTORY, VSR_FSTORE                 /* 32, 33, version 8 */
};
#define VSR_SHOW_LINES  12
#define VSR_SHOW_LEN    40          /* characters a line, the end included */
#define VSR_WAVE_POINTS 128
#define VSR_CURRENT     16383       /* PATGET slot: the current patch */
#define VSR_PUT_STEPS   10          /* most steps per PATPUT */
enum { VSR_WAVE_NONE, VSR_WAVE_CYCLE, VSR_WAVE_LOOP, VSR_WAVE_ONESHOT };
enum { VSR_PANEL_PRESS, VSR_PANEL_RELEASE, VSR_PANEL_KNOB, VSR_PANEL_TURN = VSR_PANEL_KNOB + 3 };
/* front panel keys (the same codes as VA_KEY_* in panel.h) */
enum { VSR_KEY_MENU = 0x00, VSR_KEY_EXIT = 0x01, VSR_KEY_ENTER = 0x03, VSR_KEY_PREVIEW = 0x04,
       VSR_KEY_LEFT = 0x10, VSR_KEY_RIGHT = 0x11 };
enum { VSR_CURSOR_OFF, VSR_CURSOR_LINE, VSR_CURSOR_BLINK };    /* = VA_CURSOR_* */
#define VSR_MAX_PANEL   16          /* most pairs per PANEL */
#define VSR_STR_MAX     63          /* longest string in a browser reply */
enum { VSR_LOAD_IDLE, VSR_LOAD_BUSY, VSR_LOAD_OK, VSR_LOAD_ERROR };     /* load state (= MS_*) */
enum { VSR_SAVE_IDLE, VSR_SAVE_BUSY, VSR_SAVE_OK, VSR_SAVE_ERROR };

#endif
