/* Client for the synths on the unit: learns what the synth is, mirrors its current patch and patch bank, and
 * sends changes. No GUI and no MIDI code: the caller moves the bytes and calls vs_client_tick() regularly.
 * Two drivers behind one interface:
 *   vsr     our instruments (sdk/remote_proto.h): they describe themselves.
 *   roland  Roland's programs (Roland exclusive format, RQ1 / DT1): they do not, so the caller hands over a map
 *           of their parameters (struct vs_rmap, from the synth's description file) once a probe found them. */
#ifndef VS_CLIENT_H
#define VS_CLIENT_H

#include <stdint.h>
#include "remote_proto.h"

#define VS_MAX_PARAMS   512         /* vsr: at most VA_REMOTE_MAX_PARAMS (256) */
#define VS_MAX_PAGES    128
#define VS_PAGE_PARAMS  32          /* vsr: 3 before version 5 */
#define VS_NAME_LEN     24          /* longest patch name (vs_synth.name_len) */
#define VS_MAX_PATCHES  256         /* 128 factory + 128 user (16 + 128 before protocol 6) */
#define VS_MAX_CHOICES  64
#define VS_TEXT         24          /* parameter labels, choice names and value texts, with the end byte */

struct vs_param {
    int cc, choices, def;
    int max;                                    /* highest value */
    char label[VS_TEXT];
    char name[VS_MAX_CHOICES][VS_TEXT];         /* choice names */
    char text[128][VS_TEXT];                    /* continuous: how the unit displays each value */
    int base;                                   /* roland, values over 127 (no text): shown as value + base */
};
/* a group of controls, one row in the program: the unit's LCD page (vsr) or a block of the map (roland).
 * Unused entries of param[] are >= nparams. */
struct vs_page {
    char title[24];
    int skip;                                   /* characters of the title not shown (roland: "U1 ") */
    int param[VS_PAGE_PARAMS];
};

#define VS_MAX_BANKS    16

struct vs_synth {
    char name[24], version[16];
    int nparams, npages, nfactory, nuser;
    int protocol;                               /* vsr: the instrument's version */
    int name_len;                               /* longest patch name */
    struct vs_param param[VS_MAX_PARAMS];
    struct vs_page page[VS_MAX_PAGES];
    /* roland: banks the user slots come from (one at a time), and how slots are numbered */
    int nbanks, bank, writable;                 /* writable: banks 0..writable-1 can be stored into */
    char bank_name[VS_MAX_BANKS][16];
    int d50_numbers;                            /* slots 11..88 (group, number) instead of U01.. */
    int plain_numbers;                          /* slots 001..128, no bank (OS 1.07 samples) */
    char bank_label[VS_MAX_BANKS][4];           /* "" or slots shown as label + 3 digits from bank_first ("U065") */
    int bank_first[VS_MAX_BANKS];
    char store_note[96];                        /* said after storing a patch, "" = nothing */
};

struct vs_patch {
    char name[VS_NAME_LEN + 1];                 /* trailing spaces removed */
    uint8_t value[VS_MAX_PARAMS];
};

struct vs_state {
    uint32_t rev, bankrev;
    int slot, edited, cpu, voice_limit, voices, channel, save;
    int active;                                 /* voices sounding now, -1 = the synth does not say */
    int factoryrev;                             /* protocol 6: changes with the factory slots (else 0) */
    int user_bank;                              /* protocol 7: the open user bank 0..9 (MIDI bank 100..109), -1 = none */
    char name[VS_NAME_LEN + 1];
};

/* instruments that play files (no patch bank): the folder and the presets of the open file */
#define VS_MAX_ENTRIES  256
#define VS_MAX_PRESETS  2048

struct vs_entry { char name[VSR_STR_MAX + 1]; int is_dir; };
struct vs_preset { char name[24]; int bank, program; };

struct vs_browser {
    int rev, nentries, npresets, preset, state, percent;       /* state: VSR_LOAD_* */
    uint32_t used_kb, total_kb;
    char dir[VSR_STR_MAX + 1], file[VSR_STR_MAX + 1], error[VSR_STR_MAX + 1];
    int got_entries, got_presets;                               /* how far the lists have been read */
    struct vs_entry entry[VS_MAX_ENTRIES];
    struct vs_preset *list;                                     /* VS_MAX_PRESETS */
};

/* the unit's LCD, read about ten times a second */
struct vs_lcd {
    int known;                                  /* 1 = read, 0 = not yet, -1 = the unit cannot send it */
    char text[2][17];
    int cursor, col, row;                       /* cursor: VSR_CURSOR_* */
    unsigned char glyph[8][8];                  /* protocol 4: custom characters (codes 0-7, 8-15), else blank */
    int have_leds, leds[5];                     /* the unit's LEDs (VS_LED_* order: MIDI, TEMPO, PC, USB, MENU), as its
                                                 * panel packets set them: 0 off, 1 on, 2 / 3 blinking */
};

enum vs_event {
    VS_EV_PROGRESS,     /* connecting: arg = percent */
    VS_EV_READY,        /* synth description, values and bank are known */
    VS_EV_LOST,         /* the unit stopped answering */
    VS_EV_STATE,        /* vs_client_state() changed */
    VS_EV_VALUES,       /* parameter values changed on the unit */
    VS_EV_BANK,         /* a patch in the bank changed */
    VS_EV_ERROR,        /* the unit refused a request: arg = command */
    VS_EV_BROWSE,       /* load state, current preset or memory changed */
    VS_EV_LISTS,        /* the folder and preset lists have been read again */
    VS_EV_LCD,          /* vs_client_lcd() changed */
    VS_EV_FOUND,        /* not one of ours, but probe arg answered: vs_client_use_map() to go on */
    VS_EV_WAVE,         /* a wave's picture arrived (vs_client_wave) */
    VS_EV_PATTERN,      /* vsr: a pattern of the current patch was read (arg = index), or -1: the limits are known */
    VS_EV_DATA,         /* roland: a vs_client_map_read() was answered: vs_client_map_data(); arg = its address */
    VS_EV_SHOW,         /* vs_client_show() changed */
    VS_EV_KNOBS,        /* vs_client_knobs() read */
    VS_EV_TEMPO,        /* vs_client_tempo() changed */
};

struct vs_io {
    void (*send)(void *user, const uint8_t *msg, int n);        /* one complete SysEx */
    void (*event)(void *user, enum vs_event ev, int arg);       /* may be 0 */
    void *user;
    void (*send_short)(void *user, int status, int d1, int d2); /* roland: bank select, program change */
};

/* A synth that does not answer our INFO is asked with these, in turn, until a reply starts with `reply`
 * (0xFF = any byte). The Identity Request is one. */
#define VS_PROBE_BYTES  32
#define VS_MAX_PROBES   16
struct vs_probe {
    uint8_t request[VS_PROBE_BYTES], reply[VS_PROBE_BYTES];
    int nrequest, nreply;
};

#define R_SEPTETS       3
#define R_MAX_REGIONS   16
enum { R_FIXED, R_FOLLOW_SELECT, R_FOLLOW_INDIRECT };

/* roland: a synth's parameters and where they are. Addresses are the 7-bit address bytes packed into an int
 * (00 03 40 = 3 << 7 | 0x40), so that arithmetic on them is ordinary arithmetic. */
struct vs_rmap {
    int remote_panel;                           /* the unit may answer our LCD and PANEL (OS 1.07 built from os107/remote) */
    uint8_t model[4];
    int nmodel, device, address_bytes;
    char charset[65];                           /* the character of each name byte 0..63; "" = ASCII */
    int edit_address, edit_size;                /* the patch being edited, read in one request */
    int name_address, name_len;                 /* its name */
    int bank_address, bank_stride, nslots;      /* the patches of the selected bank */
    int bank_name_offset;                       /* a patch's name in it */
    int bank_name_len;                          /* its length (OS 1.07: samples 12, the performance 16) */
    int bank_msb, bank_lsb[VS_MAX_BANKS];       /* bank select */
    int bank_program[VS_MAX_BANKS];             /* program change of the bank's first slot */
    /* where the bank's patches are: R_BANK_SHARED = at bank_address (the unit's work area, the selected bank),
     * R_BANK_NONE = nowhere (presets: names unknown, not writable), else its own address */
    int bank_at[VS_MAX_BANKS];
    /* a bank whose names cannot be read (R_BANK_NONE) may have them here, from the description file */
    int bank_has_names[VS_MAX_BANKS];
    char bank_names[VS_MAX_BANKS][VS_MAX_PATCHES][VS_NAME_LEN + 1];
    int channel;                                /* MIDI channel 1-16 for bank select and program change */
    int current_address;                        /* -1, or where the unit says bank select MSB, LSB and program */
    int read_ranges;
    /* patterns the synth keeps in its patch (VariOS-303): where the first is, the next one further, how many, their
     * steps, the tempo (two nibbles; -1 none); count 0 = none */
    int pattern_address, pattern_stride, pattern_count, pattern_steps, tempo_address;                            /* the unit answers one block per request: read the edit area by range */
    int nranges, range[8][2];                   /* parts of the edit area that exist (offset, size): what a store
                                                 * writes; none = all of it */
    struct vs_synth synth;                      /* name, parameters (max, label, choices or text) and pages */
    int address[VS_MAX_PARAMS];                 /* of each parameter; -1 = the selector (kept by the client) */
    int min[VS_MAX_PARAMS];                     /* its lowest value on the unit: the control's 0 */
    /* 1: one byte; 2: two bytes of 4 bits, high first (tempo 20-250); R_SEPTETS: two bytes of 7 bits, high first */
    uint8_t nibbles[VS_MAX_PARAMS];
    /* Synths whose data is not in one area (OS 1.07: Common, 6 parts, the samples). When nregions > 0 the edit
     * buffer is these regions one after the other, each read with its own request, instead of edit_address.
     * region: address, size, R_FIXED or R_FOLLOW_INDIRECT. */
    int nregions, region[R_MAX_REGIONS][3];
    /* a parameter's address moves: R_FOLLOW_SELECT by selector value * select_stride (the part shown),
     * R_FOLLOW_INDIRECT by the value of indirect_param * indirect_stride (that part's sample) */
    uint8_t follow[VS_MAX_PARAMS];
    int select_param, select_stride;            /* -1 = none: the selector, a control without address */
    int indirect_param, indirect_stride;        /* -1 = none */
    int load_param;                             /* -1, or Load writes the slot number into it instead of a program
                                                 * change, and the slot shown follows it */
};

#define R_BANK_SHARED   (-1)
#define R_BANK_NONE     (-2)

struct vs_client;

struct vs_client *vs_client_new(const struct vs_io *io);
void vs_client_free(struct vs_client *c);
void vs_client_reset(struct vs_client *c);                      /* forget everything and connect again */
void vs_client_input(struct vs_client *c, const uint8_t *msg, int n, uint64_t now_ms);
void vs_client_tick(struct vs_client *c, uint64_t now_ms);      /* every few milliseconds */
/* the probes to try after INFO; copied */
void vs_client_probes(struct vs_client *c, const struct vs_probe *probes, int n);
/* after VS_EV_FOUND: talk to the synth with this map (kept, not copied, until the next reset) */
void vs_client_use_map(struct vs_client *c, const struct vs_rmap *map);
const char *vs_client_driver(const struct vs_client *c);        /* "vsr" or "roland" */

int vs_client_ready(const struct vs_client *c);
int vs_client_busy(const struct vs_client *c);                  /* changes not yet confirmed by the unit */
const struct vs_synth *vs_client_synth(const struct vs_client *c);
const struct vs_state *vs_client_state(const struct vs_client *c);
int vs_client_value(const struct vs_client *c, int param);
const struct vs_patch *vs_client_patch(const struct vs_client *c, int slot);   /* factory first, then user */
void vs_client_current(const struct vs_client *c, struct vs_patch *out);       /* the edit buffer */
const char *vs_client_text(const struct vs_client *c, int param, int value);

/* 0 unless the instrument plays files */
const struct vs_browser *vs_client_browser(const struct vs_client *c);
void vs_client_open(struct vs_client *c, int entry);
void vs_client_select(struct vs_client *c, int preset);
void vs_client_drive(struct vs_client *c, int drive);           /* 0 = card, 1 = internal flash */
void vs_client_save_settings(struct vs_client *c);
/* the edit buffer -> a slot of the user patches of an instrument that plays files (VSR_WRITE) */
void vs_client_save_as(struct vs_client *c, int slot, const char *name);

const struct vs_lcd *vs_client_lcd(const struct vs_client *c);

/* the lines of the synth's large display (remote_proto.h SHOW: "key=value"), read while vs_client_show_on() */
struct vs_show {
    int known;                                  /* 1 = read, 0 = not yet, -1 = the synth has none */
    int n;
    char line[VSR_SHOW_LINES][VSR_SHOW_LEN];
};
const struct vs_show *vs_client_show(const struct vs_client *c);
void vs_client_show_on(struct vs_client *c, int on);   /* the program shows it: keep reading it */
/* the value of key in the lines, or "" */
const char *vs_show_get(const struct vs_show *s, const char *key);

/* the picture of the wave a choice plays (synths that play waves, remote_proto.h WAVE) */
#define VS_WAVE_POINTS  128
enum { VS_WAVE_NONE, VS_WAVE_CYCLE, VS_WAVE_LOOP, VS_WAVE_ONESHOT };
struct vs_wave {
    int param, value, state;                    /* state: 0 free, 1 asked, 2 known */
    int kind;                                   /* VS_WAVE_*; NONE: the synth has none there */
    int loop_from, loop_to;                     /* points; equal: no loop */
    uint8_t low[VS_WAVE_POINTS], high[VS_WAVE_POINTS];     /* 0..127, 64 = silence */
};
/* 0 while it is asked for (VS_EV_WAVE when it comes) */
const struct vs_wave *vs_client_wave(struct vs_client *c, int param, int value);

/* vsr: sequencer patterns kept with the patch (remote_proto.h PATTERNS, PATGET, PATPUT) */
#define VS_PAT_STEPS    32
struct vs_unit_pattern {
    int length;                                 /* 0 = none */
    int mode, scale, root, swing, gate, velocity, accent;
    uint32_t degrees[VS_PAT_STEPS];
    int octave[VS_PAT_STEPS];                   /* -2..+2 */
    int flags[VS_PAT_STEPS];                    /* 1 accent, 2 slide */
};
/* Home knobs C1-C3 (protocol 4, docs/ui.md): ask reads them (VS_EV_KNOBS); assign sets the current patch's knob to a
 * parameter (-1 = the synth's default) and reads them back. vs_client_knobs gives the patch's own assignment and
 * what each knob controls now (-1 = default / nothing); returns 0 while not read. */
/* the unit's tempo: returns 0 when the synth has none (or has not said yet); *bpm10 BPM x 10, *source 0 internal,
 * 1 MIDI clock */
int vs_client_tempo(const struct vs_client *c, int *bpm10, int *source);
void vs_client_set_tempo(struct vs_client *c, int bpm10);
void vs_client_knobs_ask(struct vs_client *c);
void vs_client_assign_knob(struct vs_client *c, int knob, int param);
int vs_client_knobs(const struct vs_client *c, int own[3], int used[3]);
/* how many patterns a patch keeps and their most steps; 0 = none (or not known yet: VS_EV_PATTERN -1) */
void vs_client_patterns(const struct vs_client *c, int *count, int *steps);
/* ask the synth whether it keeps patterns: VS_EV_PATTERN -1 with the answer */
void vs_client_pattern_ask(struct vs_client *c);

/* read one of the current patch's: VS_EV_PATTERN when it is in vs_client_pattern() */
void vs_client_pattern_read(struct vs_client *c, int index);
const struct vs_unit_pattern *vs_client_pattern(const struct vs_client *c, int index);
/* write one into the current patch (the unit marks it edited; STORE keeps it) */
void vs_client_pattern_write(struct vs_client *c, int index, const struct vs_unit_pattern *p);

/* roland: any part of the synth's map (addresses packed like vs_rmap's, 7 bits a byte). A read is answered by
 * VS_EV_DATA with the bytes in vs_client_data() (valid until the next one); a write is DT1. 0 = not now */
int vs_client_map_read(struct vs_client *c, int addr, int size);
const uint8_t *vs_client_map_data(const struct vs_client *c, int *addr, int *len);
int vs_client_map_write(struct vs_client *c, int addr, const uint8_t *data, int n);
/* roland: read slot's name and the edit area again, after the unit changed them by other means (a sample import) */
void vs_client_reread(struct vs_client *c, int slot);

/* the front panel, as if used on the unit; ignored until ready. Knob movements are merged. */
void vs_client_key(struct vs_client *c, int key, int down);    /* key: VSR_KEY_* */
void vs_client_knob(struct vs_client *c, int knob, int pos);   /* knob 0..2 = C1..C3, pos 0..127 */
void vs_client_turn(struct vs_client *c, int steps);           /* VALUE, + = clockwise */

/* changes; ignored until ready. Rapid vs_client_set() calls for one parameter are merged. */
void vs_client_set(struct vs_client *c, int param, int value);
void vs_client_load(struct vs_client *c, int slot);
void vs_client_rename(struct vs_client *c, const char *name);
void vs_client_user_bank(struct vs_client *c, int bank);    /* protocol 7: open User0..User9 on the unit */
void vs_client_apply(struct vs_client *c, const struct vs_patch *p);            /* into the edit buffer */
void vs_client_store(struct vs_client *c, int user, const char *name);          /* edit buffer -> user slot */
/* protocol 8: let the unit save into its Factory bank (until it restarts), and store the edit buffer into factory
 * slot 0..nfactory-1; 0 = the unit cannot */
int vs_client_factory_writable(struct vs_client *c, int on);
void vs_client_store_factory(struct vs_client *c, int slot, const char *name);
void vs_client_write(struct vs_client *c, int user, const struct vs_patch *p);  /* patch -> user slot */
/* roland: the bank the user slots come from (bank select and its first patch) */
void vs_client_bank(struct vs_client *c, int bank);

#endif
