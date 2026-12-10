/* See patch.h. Integer code only. */
#include "patch.h"
#include "bank.h"
#include "fs.h"
#include "remote.h"

/* tempo.c; weak: instruments without it */
int va_tempo_used(void) __attribute__((weak));
int va_tempo_setting(void) __attribute__((weak));
void va_tempo_set(int v10) __attribute__((weak));

#define EXTRA_MAX 1024
#define HEAD      14
#define CHUNK     4096              /* the bank is written in pieces of this size */
#define OLD_FACTORY 16              /* factory patches of older versions: settings numbered the user slots after them */

volatile uint8_t va_patch_slot, va_patch_loaded, va_patch_state;

static const struct va_patch_def *D;
static void (*renamed)(void);
static int (*reverter)(void);
static volatile uint8_t load_req, list_req;
static volatile uint8_t dirty[2];                   /* the bank changed: write it at the next service */
static const char *volatile save_msg = "";
static int sel_load, sel_save, sel_bank;
static int nids, slot_size, one;
static uint8_t extra_buf[EXTRA_MAX];
static uint8_t patterns[VA_PATTERN_BYTES];          /* of the current patch */
static uint8_t knobs[VA_KNOB_VALUES];               /* of the current patch: the Home knobs' parameter ids */
#define MORE (VA_KNOB_VALUES + VA_TEMPO_VALUES)
#define VBUF (VA_PATCH_PARAMS + MORE)
static int tempo10;                                 /* of the current patch, 0 = none stored */
static uint8_t detached;                            /* the sound is Init, not the slot va_patch_slot names */

/* the bank folder, the open user bank and which of them are on the card */
static char key[16];
static const char *const bank_names[VA_USER_BANKS] = {
    "User0", "User1", "User2", "User3", "User4", "User5", "User6", "User7", "User8", "User9",
};
static int ub;                                      /* the open user bank, 0..VA_USER_BANKS-1 */
static uint8_t bank_there[VA_USER_BANKS];           /* its file is on the card */
static uint8_t prot[2];                             /* the bank is protected */
static uint8_t factory_ok;                          /* Factory.bnk was read */
static uint8_t factory_open;                        /* the PC program lets saves into the Factory bank (VSR_FACTORY) */

static uint8_t migrate;                             /* the open user bank came from an older version's file ... */
static char migrate_path[64];                       /* ... this one, deleted once User0.bnk is written */
static uint8_t settings_new;                        /* the settings file read last numbers slots 0..255 */
static uint8_t bank_rev;                            /* counts opened banks (settings.c: the file is written again) */
static uint8_t factory_rev;                         /* counts reads and changes of the Factory bank (remote.c) */
static volatile uint8_t erase_req;                  /* System > Erase banks: done by va_patch_service() */
static uint8_t erased;                              /* ... and done */

extern volatile uint32_t va_service_wake __attribute__((weak));     /* PC tests may have none */
static volatile uint8_t want_bank;
static volatile int8_t want_i, want_prog;           /* the bank to open; the slot to play there, -1: the first used */
static void want(int i, int prog)
{
    if (i < 0 || i >= VA_USER_BANKS) return;
    want_i = (int8_t)i;
    want_prog = (int8_t)prog;
    want_bank = 1;
    if (&va_service_wake) va_service_wake = 1;
}

/* the values patch.c keeps: the synth's parameters, then the knob values and the tempo */
static int nvals(void) { return D->nparams + MORE; }
static int id_of(int p) { return p < D->nparams ? D->params[p].cc : VA_KNOB_VALUE_ID(p - D->nparams); }

static int bank_of(int slot) { return slot >= VA_NFACTORY; }
static uint8_t *image(int b) { return D->image + b * one; }
static uint8_t *slot_at(int slot) { return image(bank_of(slot)) + HEAD + 2 * nids + slot % VA_NFACTORY * slot_size; }
static uint8_t *patterns_of(uint8_t *s) { return s + 4 + VA_PATCH_NAME + nids + D->extra; }
static void copy(uint8_t *to, const uint8_t *from, int n) { for (int i = 0; i < n; i++) to[i] = from[i]; }
static void zero(uint8_t *p, int n) { for (int i = 0; i < n; i++) p[i] = 0; }
static int get16(const uint8_t *p) { return p[0] | p[1] << 8; }
static void put16(uint8_t *p, int v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static int len_of(const char *s) { int n = 0; while (s[n]) n++; return n; }
static char upper(char c) { return c >= 'a' && c <= 'z' ? (char)(c - 32) : c; }
static int same_name(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) if (upper(*a) != upper(*b)) return 0;
    return !*a && !*b;
}
static void text_copy(char *to, const char *from, int max)
{
    int i = 0;
    for (; i < max && from[i]; i++) to[i] = from[i];
    to[i] = 0;
}

/* a slot's name field: VA_PATCH_NAME characters, spaces after the name */
static void copy_name(char *to, const char *from)
{
    int i = 0;
    for (; i < VA_PATCH_NAME && from[i]; i++) to[i] = from[i];
    for (; i < VA_PATCH_NAME; i++) to[i] = ' ';
}

/* the current patch's name (D->name): up to VA_PATCH_NAME characters without the spaces at the end, then NULs */
static void set_name(const char *from)
{
    int n = 0;
    while (n < VA_PATCH_NAME && from[n]) n++;
    while (n > 0 && from[n - 1] == ' ') n--;
    for (int i = 0; i <= VA_PATCH_NAME; i++) D->name[i] = i < n ? from[i] : 0;
}

static void defaults(uint8_t *v)
{
    for (int p = 0; p < D->nparams; p++) v[p] = D->params[p].def;
    for (int k = 0; k < MORE; k++) v[D->nparams + k] = 0;
}

/* the Init sound: the defaults, and what the synth's init hook changes (the effect types' own settings ...) */
static void init_values(uint8_t *v, uint8_t *extra)
{
    defaults(v);
    if (extra) zero(extra, D->extra);
    if (D->init) {
        static uint8_t scratch[EXTRA_MAX];
        D->init(v, extra ? extra : scratch);
    }
}

static void clamp(uint8_t *v)
{
    for (int p = 0; p < D->nparams; p++) {          /* a bank file may hold anything */
        int max = va_param_max(&D->params[p]);
        if (v[p] > max) v[p] = (uint8_t)max;
    }
    for (int k = 0; k < MORE; k++) v[D->nparams + k] &= 127;
}

/* "B:\BNK\<key>\<name>.bnk" (name 0: the folder, "B:\BNK\<key>") */
static char *bank_path(char *out, const char *name)
{
    char *p = va_str(out, "B:\\BNK\\");
    p = va_str(p, key);
    if (name) { *p++ = '\\'; p = va_str(p, name); p = va_str(p, ".bnk"); }
    *p = 0;
    return out;
}

static void clear_bank(int b)
{
    uint8_t *h = image(b);
    copy(h, D->image, HEAD + 2 * nids);             /* bank 0's header and ids, as va_patch_init made them */
    h[5] = 0;
    zero(h + HEAD + 2 * nids, VA_NUSER * slot_size);
    for (int i = 0; i < VA_NUSER; i++) copy_name((char *)slot_at(b * VA_NFACTORY + i) + 4, "Empty");
    prot[b] = 0;
}

void va_patch_init(const struct va_patch_def *def)
{
    D = def;
    factory_open = 0;
    nids = 0;
    for (int p = 0; p < nvals(); p++)
        if (id_of(p)) put16(D->image + HEAD + 2 * nids++, id_of(p));
    slot_size = VA_SLOT_SIZE(nids - MORE, D->extra);       /* nids counts the knob and tempo values too */
    one = VA_BANK_ONE(D->nparams, D->extra);
    uint8_t *h = D->image;
    h[0] = 'V'; h[1] = 'B'; h[2] = 'N'; h[3] = 'K'; h[4] = 2; h[5] = 0;
    put16(h + 6, nids); put16(h + 8, VA_NUSER); put16(h + 10, D->extra); h[12] = VA_PATTERNS; h[13] = VA_STEPS;
    if (D->key) text_copy(key, D->key, (int)sizeof key - 1);
    else {                                          /* "B:\Mod-CZ.bnk" -> "CZ" */
        const char *s = D->path, *n = s;
        for (; *s; s++) if (*s == '\\' || *s == ':') n = s + 1;
        if ((n[0] | 32) == 'm' && (n[1] | 32) == 'o' && (n[2] | 32) == 'd' && n[3] == '-') n += 4;
        int k = 0;
        while (n[k] && n[k] != '.' && k < (int)sizeof key - 1) { key[k] = upper(n[k]); k++; }
        key[k] = 0;
    }
    clear_bank(0);
    clear_bank(1);
    prot[0] = 1;                                    /* until a Factory.bnk says otherwise */
    ub = 0;                                         /* until the settings say otherwise */
    migrate = 0;
    load_req = 1;
}

int va_patch_used(int user) { return user >= 0 && user < VA_NUSER && slot_at(VA_NFACTORY + user)[0]; }
int va_patch_slot_used(int slot)
{
    if (slot < 0 || slot >= VA_NSLOTS) return 0;
    return slot_at(slot)[0] || (slot == 0 && !factory_ok && !D->user_only);
}
int va_patch_protected(int slot) { return slot >= 0 && slot < VA_NSLOTS && prot[bank_of(slot)]; }
/* while a Factory slot plays (Init): a user patch shows its name */
const char *va_patch_error(void)
{
    return D && !D->user_only && !factory_ok && va_patch_slot < VA_NFACTORY ? "No Factory bank" : 0;
}

static int unlocked(int b) { return !prot[b] || (!b && factory_open); }

static void request_save(int b)
{
    if (!b) factory_rev++;
    save_msg = "Saving...";
    va_patch_state = VSR_SAVE_BUSY;
    dirty[b] = 1;
}

static void write_slot(int slot, const char *name, const uint8_t *values, const uint8_t *extra, int extra_len)
{
    uint8_t *s = slot_at(slot);
    if (extra_len > D->extra) extra_len = D->extra;
    s[0] = 1; s[1] = 0;
    put16(s + 2, extra_len);
    copy_name((char *)s + 4, name);
    uint8_t *v = s + 4 + VA_PATCH_NAME;
    for (int p = 0; p < nvals(); p++)
        if (id_of(p)) *v++ = values[p];
    zero(v, D->extra);
    for (int i = 0; i < extra_len; i++) v[i] = extra[i];
}

/* the slot's values into values[], which hold the defaults (or whatever a missing value should be) */
static void read_values(const uint8_t *s, uint8_t *values)
{
    const uint8_t *v = s + 4 + VA_PATCH_NAME;
    for (int p = 0; p < nvals(); p++)
        if (id_of(p)) values[p] = *v++;
}

/* name, values, extra of any slot; returns the extra length. An empty slot is all defaults: "Init" in place of the
 * missing Factory bank's first slot, else "Empty" */
static int fetch(int slot, char *name, uint8_t *values, uint8_t *extra)
{
    const uint8_t *s = slot_at(slot);
    const int init = !s[0] && slot == 0 && !factory_ok && !D->user_only;
    if (name) copy_name(name, s[0] ? (const char *)s + 4 : init ? "Init" : "Empty");
    if (values && init) init_values(values, extra);
    else {
        if (values) defaults(values);
        if (extra) zero(extra, D->extra);
    }
    if (init) return D->init ? D->extra : 0;
    if (!s[0]) return 0;
    if (values) read_values(s, values);
    if (extra) for (int i = 0; i < D->extra; i++) extra[i] = s[4 + VA_PATCH_NAME + nids + i];
    return get16(s + 2);
}

/* values: the synth's nparams only */
void va_patch_get(int slot, char *name, uint8_t *values)
{
    uint8_t v[VBUF];
    if (slot < 0 || slot >= VA_NSLOTS) return;
    fetch(slot, name, values ? v : 0, 0);
    if (values) copy(values, v, D->nparams);
}

/* the stored tempo of the current patch back (after loading a sound has written its own over it) */
void va_patch_tempo_apply(void) { if (va_tempo_set && tempo10) va_tempo_set(tempo10); }

void va_patch_load(int slot)
{
    uint8_t v[VBUF];
    char name[VA_PATCH_NAME];
    if (slot < 0 || slot >= VA_NSLOTS) return;
    int len = fetch(slot, name, v, extra_buf);
    clamp(v);
    va_patch_slot = (uint8_t)slot;
    if (!slot_at(slot)[0]) zero(patterns, VA_PATTERN_BYTES);
    else copy(patterns, patterns_of(slot_at(slot)), VA_PATTERN_BYTES);
    set_name(name);
    copy(knobs, v + D->nparams, VA_KNOB_VALUES);
    detached = 0;
    D->apply(v, extra_buf, len);
    tempo10 = v[D->nparams + VA_KNOB_VALUES] << 7 | v[D->nparams + VA_KNOB_VALUES + 1];
    va_patch_tempo_apply();
    *D->edited = 0;
    va_ui_loaded();
}

/* every parameter at its default, named Init (not one of the slots: the patch stays marked as edited) */
static void init_sound(void)
{
    uint8_t v[VBUF];
    init_values(v, extra_buf);
    zero(patterns, VA_PATTERN_BYTES);
    zero(knobs, VA_KNOB_VALUES);
    set_name("Init");
    D->apply(v, extra_buf, D->init ? D->extra : 0);
    detached = 1;
    tempo10 = 0;
    *D->edited = 1;
    va_ui_loaded();
}

/* the Home knobs: ids in two 7-bit halves */
int va_patch_knob(int k)
{
    if (!D || k < 0 || k > 2) return -1;
    int id = knobs[2 * k] << 7 | knobs[2 * k + 1];
    for (int p = 0; id && p < D->nparams; p++) if (D->params[p].cc == id) return p;
    return -1;
}
void va_patch_set_knob(int k, int param)
{
    if (!D || k < 0 || k > 2) return;
    int id = param >= 0 && param < D->nparams ? D->params[param].cc : 0;
    knobs[2 * k] = (uint8_t)(id >> 7 & 127);
    knobs[2 * k + 1] = (uint8_t)(id & 127);
    *D->edited = 1;
    va_ui_loaded();                     /* the knob controls something else now: its offset starts at 0 */
}
void va_patch_knobs_clear(void) { zero(knobs, VA_KNOB_VALUES); }

int va_patch_user_only(void) { return D && D->user_only; }

/* MIDI: bank = CC 0, 0 the Factory bank (not in a synth whose sources are its factory sounds), VA_USER_BANK_CC + n
 * user bank n (opened first, at the next service, if another is open). An empty slot is not loaded */
void va_patch_program(int bank, int program)
{
    if (program < 0 || program >= VA_NUSER) return;
    int slot;
    if (bank == 0 && !D->user_only) slot = program;
    else if (bank >= VA_USER_BANK_CC && bank < VA_USER_BANK_CC + VA_USER_BANKS) {
        if (bank - VA_USER_BANK_CC != ub || want_bank) { want(bank - VA_USER_BANK_CC, program); return; }
        slot = VA_NFACTORY + program;
    } else return;
    if (!va_patch_slot_used(slot)) return;
    va_patch_load(slot);
    va_patch_loaded = 1;
}

static int store_slot(int slot)
{
    uint8_t v[VBUF];
    if (slot < 0 || slot >= VA_NSLOTS) return -1;
    if (!unlocked(bank_of(slot))) {
        save_msg = "Bank protected";
        va_patch_state = VSR_SAVE_ERROR;
        return -1;
    }
    for (int p = 0; p < D->nparams; p++) v[p] = D->value[p];
    copy(v + D->nparams, knobs, VA_KNOB_VALUES);
    tempo10 = va_tempo_used && va_tempo_used() ? va_tempo_setting() : 0;
    v[D->nparams + VA_KNOB_VALUES] = (uint8_t)(tempo10 >> 7 & 127);
    v[D->nparams + VA_KNOB_VALUES + 1] = (uint8_t)(tempo10 & 127);
    int len = D->capture ? D->capture(extra_buf) : 0;
    if (len < 0) {
        save_msg = "Cannot save";
        va_patch_state = VSR_SAVE_ERROR;
        return -1;
    }
    write_slot(slot, D->name, v, extra_buf, len);
    copy(patterns_of(slot_at(slot)), patterns, VA_PATTERN_BYTES);
    va_patch_slot = (uint8_t)slot;
    detached = 0;
    *D->edited = 0;
    va_ui_loaded();                     /* the front level's offsets are in the patch now */
    request_save(bank_of(slot));
    return 0;
}

void va_patch_store(int user) { if (user >= 0 && user < VA_NUSER) store_slot(VA_NFACTORY + user); }

/* the PC program's setting: saves into the Factory bank (it must have been read), its file still marked protected */
int va_patch_factory_open(int on)
{
    if (on && (!D || D->user_only || !factory_ok)) return 0;
    factory_open = (uint8_t)(on != 0);
    return 1;
}
void va_patch_store_factory(int slot, const char *name)
{
    if (!factory_open || slot < 0 || slot >= VA_NFACTORY) return;
    va_patch_rename_only(name);
    store_slot(slot);
}

void va_patch_put(int user, const char *name, const uint8_t *values)
{
    if (user < 0 || user >= VA_NUSER) return;
    const int slot = VA_NFACTORY + user;
    if (prot[1]) {
        save_msg = "Bank protected";
        va_patch_state = VSR_SAVE_ERROR;
        return;
    }
    uint8_t *s = slot_at(slot);
    /* the instrument's own data and the patterns stay what the slot had: the PC sends values only */
    int len = s[0] ? get16(s + 2) : 0;
    for (int i = 0; i < len && i < D->extra; i++) extra_buf[i] = s[4 + VA_PATCH_NAME + nids + i];
    uint8_t v[VBUF];                    /* the PC sends the synth's values: the knobs stay what the slot had */
    defaults(v);
    if (s[0]) read_values(s, v);
    copy(v, values, D->nparams);
    write_slot(slot, name, v, extra_buf, len);
    request_save(1);
}

const uint8_t *va_patch_pattern(int slot, int pattern)
{
    if (pattern < 0 || pattern >= VA_PATTERNS) return 0;
    if (slot < 0) return patterns + pattern * VA_PATTERN_SIZE;
    if (slot >= VA_NSLOTS || !slot_at(slot)[0]) return 0;
    return patterns_of(slot_at(slot)) + pattern * VA_PATTERN_SIZE;
}

uint8_t *va_patch_pattern_edit(int pattern)
{
    if (pattern < 0 || pattern >= VA_PATTERNS) return 0;
    *D->edited = 1;
    return patterns + pattern * VA_PATTERN_SIZE;
}

const struct va_remote_patterns va_patch_remote_patterns = { VA_PATTERNS, VA_STEPS, va_patch_pattern, va_patch_pattern_edit };

void va_patch_rename(const char *name)
{
    set_name(name);
    *D->edited = 1;
    if (renamed) renamed();
}

void va_patch_on_rename(void (*hook)(void)) { renamed = hook; }
void va_patch_on_revert(int (*hook)(void)) { reverter = hook; }

/* the current patch's name, without marking it edited (Save and Rename of a saved patch) */
void va_patch_rename_only(const char *name)
{
    set_name(name);
    if (renamed) renamed();
}

/* ---------- files ---------- */

/* Reads a bank file into bank b, slot by slot, matching values by id; 0 = no bank there */
static int load_file(const char *path, int b)
{
    static uint8_t head[HEAD], ids[2 * 256], rec[VA_SLOT_SIZE(256, EXTRA_MAX)];
    int fd = va_bank_open(path);
    if (fd < 0) return 0;
    int ok = va_bank_next(fd, head, HEAD) == HEAD && head[0] == 'V' && head[1] == 'B' && head[2] == 'N' &&
             head[3] == 'K' && (head[4] == 1 || head[4] == 2);
    const int fname = head[4] == 1 ? 12 : VA_PATCH_NAME;           /* version 1: names of 12 characters */
    int fids = get16(head + 6), fslots = get16(head + 8), fextra = get16(head + 10), fpat = head[12], fsteps = head[13];
    ok = ok && fids <= 256 && fextra <= EXTRA_MAX && fslots <= VA_NUSER && fpat <= VA_PATTERNS && fsteps <= VA_STEPS &&
         va_bank_next(fd, ids, 2 * fids) == 2 * fids;
    if (ok) prot[b] = head[5] & 1;
    int fpsize = VA_PATTERN_HEAD + 4 * fsteps, fsize = 4 + fname + fids + fextra + fpat * fpsize;
    uint8_t v[VBUF];
    for (int u = 0; ok && u < fslots; u++) {
        if (va_bank_next(fd, rec, fsize) != fsize) break;       /* a short file: the slots read stay */
        if (!rec[0]) continue;
        defaults(v);
        for (int k = 0; k < fids; k++) {
            int id = get16(ids + 2 * k);
            for (int p = 0; p < nvals(); p++)
                if (id_of(p) == id) { v[p] = rec[4 + fname + k]; break; }
        }
        clamp(v);
        int len = get16(rec + 2);
        if (len > fextra) len = fextra;
        const int slot = b * VA_NFACTORY + u;
        char name[VA_PATCH_NAME + 1];
        for (int i = 0; i <= VA_PATCH_NAME; i++) name[i] = i < fname ? (char)rec[4 + i] : 0;
        write_slot(slot, name, v, rec + 4 + fname + fids, len);
        uint8_t *to = patterns_of(slot_at(slot));
        const uint8_t *from = rec + 4 + fname + fids + fextra;
        zero(to, VA_PATTERN_BYTES);
        for (int n = 0; n < fpat; n++, to += VA_PATTERN_SIZE, from += fpsize) {
            copy(to, from, fpsize);
            if (to[0] > fsteps) to[0] = (uint8_t)fsteps;
        }
    }
    va_bank_close(fd);
    return ok;
}

/* collects the file into pieces of CHUNK bytes */
static struct { int fd, n, bad; uint8_t data[CHUNK]; } out;

static void emit(const uint8_t *p, int n)
{
    while (n) {
        int room = CHUNK - out.n, k = n < room ? n : room;
        copy(out.data + out.n, p, k);
        out.n += k; p += k; n -= k;
        if (out.n == CHUNK) {
            if (!out.bad) out.bad = va_bank_put(out.fd, out.data, CHUNK);
            out.n = 0;
        }
    }
}

/* bank b into path: the header and the slots up to the last used one, without the patterns and steps no slot needs */
static int save_file(int b, const char *path)
{
    static uint8_t head[HEAD];
    int slots = 0, npat = 0, nsteps = 0;
    for (int u = 0; u < VA_NUSER; u++) {
        uint8_t *s = slot_at(b * VA_NFACTORY + u);
        if (!s[0]) continue;
        slots = u + 1;
        const uint8_t *p = patterns_of(s);
        for (int n = 0; n < VA_PATTERNS; n++, p += VA_PATTERN_SIZE) {
            int len = p[0] > VA_STEPS ? VA_STEPS : p[0];
            if (!len) continue;
            if (n + 1 > npat) npat = n + 1;
            if (len > nsteps) nsteps = len;
        }
    }
    copy(head, image(b), HEAD);
    head[5] = prot[b];
    put16(head + 8, slots); head[12] = (uint8_t)npat; head[13] = (uint8_t)nsteps;
    char folder[32];
    va_fs_mkdir("B:\\BNK");                         /* "exists" is fine */
    va_fs_mkdir(bank_path(folder, 0));
    out.fd = va_bank_create(path);
    if (out.fd < 0) return -1;
    out.n = out.bad = 0;
    emit(head, HEAD);
    emit(image(b) + HEAD, 2 * nids);
    for (int u = 0; u < slots; u++) {
        uint8_t *s = slot_at(b * VA_NFACTORY + u);
        emit(s, 4 + VA_PATCH_NAME + nids + D->extra);
        const uint8_t *p = patterns_of(s);
        for (int n = 0; n < npat; n++) emit(p + n * VA_PATTERN_SIZE, VA_PATTERN_HEAD + 4 * nsteps);
    }
    if (out.n && !out.bad) out.bad = va_bank_put(out.fd, out.data, out.n);
    return va_bank_commit(out.fd, path, !out.bad);
}

static char path_buf[64];

/* the open user bank from its file (or, the first time, User0 from an older version's); 0 = there was a file */
static int read_user(void)
{
    clear_bank(1);
    migrate = 0;
    if (load_file(bank_path(path_buf, bank_names[ub]), 1)) return 0;
    if (ub) return -1;
    /* User.bnk of the versions with named banks, else the one bank of the versions before ("B:\Mod-CZ.bnk") */
    int found = load_file(bank_path(migrate_path, "User"), 1);
    if (!found && D->path) {
        text_copy(migrate_path, D->path, (int)sizeof migrate_path - 1);
        found = load_file(migrate_path, 1);
    }
    if (!found) return -1;
    migrate = 1;                                    /* written as User0.bnk, then the old file goes */
    dirty[1] = 1;
    return 0;
}

/* which user banks are on the card */
static void list_banks(void)
{
    for (int i = 0; i < VA_USER_BANKS; i++) {
        int fd = va_bank_open(bank_path(path_buf, bank_names[i]));
        bank_there[i] = fd >= 0;
        if (fd >= 0) va_bank_close(fd);
    }
}

int va_patch_banks(void) { return VA_USER_BANKS; }
const char *va_patch_bank(int i) { return i >= 0 && i < VA_USER_BANKS ? bank_names[i] : ""; }
int va_patch_bank_there(int i) { return i >= 0 && i < VA_USER_BANKS && (bank_there[i] || (i == ub && migrate)); }
const char *va_patch_bank_name(void) { return bank_names[ub]; }
int va_patch_bank_open(void) { return ub; }

/* the file's header says it is protected */
static int file_protected(const char *path)
{
    static uint8_t h[HEAD];
    int fd = va_bank_open(path);
    if (fd < 0) return 0;
    int p = va_bank_next(fd, h, HEAD) == HEAD && h[0] == 'V' && h[1] == 'B' && (h[5] & 1);
    va_bank_close(fd);
    return p;
}

/* writes what changed; 0 = nothing failed */
static int save_dirty(void)
{
    int failed = 0;
    for (int b = 0; b < 2; b++) {
        if (!dirty[b]) continue;
        dirty[b] = 0;
        bank_path(path_buf, b ? bank_names[ub] : "Factory");
        int f;
        if (file_protected(path_buf)) {             /* protected on the card since it was read (the PC program) */
            prot[b] = 1;
            f = -1;
        } else f = save_file(b, path_buf);
        if (!f && b && migrate) {
            migrate = 0;
            va_bank_delete(migrate_path);
        }
        if (!f && b) list_req = 1;
        failed |= f;
    }
    return failed;
}

/* opens user bank i now (task context): the open one is saved first; if that fails, it stays open. 0 = opened */
static int open_bank(int i)
{
    if (i < 0 || i >= VA_USER_BANKS || i == ub) return -1;
    if (save_dirty()) {
        dirty[1] = 1;                               /* tried again at the next change */
        save_msg = "Save error";
        va_patch_state = VSR_SAVE_ERROR;
        va_ui_title(save_msg);
        return -1;
    }
    ub = i;
    read_user();
    bank_rev++;
    return 0;
}

void va_patch_bank_select(int i) { want(i, -1); }

/* settings.c: the open bank's name into the file, and back (name 0: a file without one, of an older version) */
int va_patch_settings(char *o, int max)
{
    if (!D) return -1;
    text_copy(o, bank_names[ub], max);
    return len_of(o);
}
/* "User3"; a name of the versions with named banks opens User0 */
void va_patch_settings_load(const char *name)
{
    settings_new = name != 0;
    if (!D || !name) return;
    for (int i = 0; i < VA_USER_BANKS; i++) if (same_name(name, bank_names[i])) { open_bank(i); return; }
    open_bank(0);                                   /* at the start nothing is unsaved yet */
}
int va_patch_slot_upgrade(int slot)
{
    if (settings_new || slot < OLD_FACTORY) return slot;
    slot += VA_NFACTORY - OLD_FACTORY;
    return slot < VA_NSLOTS ? slot : 0;
}
int va_patch_bank_rev(void) { return bank_rev; }
int va_patch_factory_rev(void) { return factory_rev; }

void va_patch_reload(void) { load_req = 1; }

/* System > Erase banks: the user banks that are not protected go, and an older version's bank; the open one is empty
 * again. Asked from the panel, done by va_patch_service() (file access stays in the task context) */
static void erase_now(void)
{
    for (int i = 0; i < VA_USER_BANKS; i++) {
        if (i == ub ? prot[1] : file_protected(bank_path(path_buf, bank_names[i]))) continue;
        va_bank_delete(bank_path(path_buf, bank_names[i]));
    }
    va_bank_delete(bank_path(path_buf, "User"));    /* older versions' banks */
    if (D->path) va_bank_delete(D->path);
    migrate = 0;
    dirty[1] = 0;
    if (!prot[1]) clear_bank(1);
    list_req = 1;
    erased = 1;
    va_ui_title("Banks erased");
}
void va_patch_erase(void)
{
    if (!D) return;
    erased = 0;
    erase_req = 1;
}
int va_patch_erased(void) { return erased; }

void va_patch_service(void)
{
    if (load_req) {
        load_req = 0;
        clear_bank(0);
        factory_ok = !D->user_only && load_file(bank_path(path_buf, "Factory"), 0);   /* none: the sources are the factory */
        factory_rev++;
        if (!factory_ok) prot[0] = 1;
        read_user();
        list_req = 1;
    }
    if (want_bank) {
        want_bank = 0;
        const int prog = want_prog;
        if (want_i == ub || !open_bank(want_i)) {
            int u = prog;
            if (u < 0) for (u = 0; u < VA_NUSER && !va_patch_used(u); u++) {}
            if (u < VA_NUSER && va_patch_used(u)) {
                va_patch_load(VA_NFACTORY + u);
                if (prog >= 0) va_patch_loaded = 1;     /* MIDI: the LCD shows the title */
            } else if (va_patch_slot >= VA_NFACTORY) *D->edited = 1;     /* the sound stays, it is in no slot now */
            if (prog < 0) va_ui_title(bank_names[ub]);
        }
    }
    if (erase_req) {
        erase_req = 0;
        erase_now();
    }
    if (dirty[0] || dirty[1]) {
        int failed = save_dirty();
        save_msg = failed ? "Save error" : "Saved";
        va_ui_title(save_msg);
        if (!dirty[0] && !dirty[1]) va_patch_state = failed ? VSR_SAVE_ERROR : VSR_SAVE_OK;    /* unless changed again meanwhile */
    }
    if (list_req) {
        list_req = 0;
        list_banks();
    }
}

/* the PC tool: the def's factory patches into a protected Factory bank file (path 0: the bank folder's Factory.bnk) */
int va_patch_export_factory(const char *path)
{
    if (!D || !D->factory) return -1;
    clear_bank(0);
    for (int i = 0; i < VA_FACTORY_BUILTIN; i++) {
        uint8_t v[VBUF];
        char n[VA_PATCH_NAME + 1];
        zero((uint8_t *)n, sizeof n);
        defaults(v);
        zero(extra_buf, D->extra);
        D->factory(i, n, v, extra_buf);
        clamp(v);
        write_slot(i, n, v, extra_buf, D->extra);
    }
    prot[0] = 1;
    return save_file(0, path ? path : bank_path(path_buf, "Factory"));
}

/* ---------- panel ---------- */

/* "P001 Name" (factory) or "U001 Name": a slot as the menu's slot choosers show it */
static void slot_show(char *row, int slot, int width)
{
    char name[VA_PATCH_NAME];
    char *p = va_patch_number(row, slot);
    if (!va_patch_slot_used(slot)) { va_str(p + 1, "(empty)"); return; }
    va_patch_get(slot, name, 0);
    for (int i = 0; i < VA_PATCH_NAME && p + 1 + i < row + width; i++) p[1 + i] = name[i];
}

/* "P001" / "U001": a slot's number, for the bottom row and the slot choosers; returns the next position */
char *va_patch_number(char *p, int slot)
{
    int n = slot % VA_NFACTORY + 1;
    *p++ = slot < VA_NFACTORY ? 'P' : 'U';
    if (n < 100) *p++ = '0';
    if (n < 10) *p++ = '0';
    return va_dec(p, (uint32_t)n);
}

/* "P:Name" (factory) or "U:Name": the patch on the LCD's top row, no number (the PC program shows bank:program) */
void va_patch_title(char *row, int slot)
{
    char name[VA_PATCH_NAME + 1];
    for (int i = 0; i < 16; i++) row[i] = ' ';
    if (slot < 0 || slot >= VA_NSLOTS) return;
    row[0] = slot < VA_NFACTORY ? 'P' : 'U';
    row[1] = ':';
    va_patch_get(slot, name, 0);
    for (int i = 0; i < VA_PATCH_NAME && 2 + i < 16; i++) row[2 + i] = name[i];
}

/* a slot's name for Home (sdk/ui.c), NUL terminated: the current patch's as it is now (renamed, not yet saved) */
void va_patch_name_of(int slot, char *o)
{
    char n[VA_PATCH_NAME + 1];
    const char *s = n;
    for (int i = 0; i <= VA_PATCH_NAME; i++) n[i] = 0;
    if (slot == va_patch_slot) s = D->name;
    else va_patch_get(slot, n, 0);
    int i = 0;
    for (; i < VA_PATCH_NAME && s[i]; i++) o[i] = s[i];
    o[i] = 0;
}

/* the current patch, with the name as it is now (renamed or not yet saved); column 15 "*" while edited */
void va_patch_home(char *row)
{
    for (int i = 0; i < 16; i++) row[i] = ' ';
    row[0] = va_patch_slot < VA_NFACTORY ? 'P' : 'U';
    row[1] = ':';
    va_marquee(row + 2, 14, D->name);
    if (*D->edited) row[15] = '*';
}

/* the next slot from s in direction d (d = 0: s itself if it qualifies, else the nearest after it, else before it)
 * that ok() accepts; s if there is none */
static int step(int s, int d, int (*ok)(int))
{
    int dir = d < 0 ? -1 : 1, n = d < 0 ? -d : d;
    if (!n) {
        if (s < 0 || s >= VA_NSLOTS) s = 0;
        if (ok(s)) return s;
        int t = step(s, 1, ok);
        return ok(t) ? t : step(s, -1, ok);
    }
    int at = s;
    for (int k = 0; k < VA_NSLOTS && n; k++) {
        int t = at + dir;
        if (t < 0 || t >= VA_NSLOTS) break;
        at = t;
        if (ok(at)) { s = at; n--; }
    }
    return s;
}

static int in_slot(void) { return !detached && (!D->is_slot || D->is_slot()); }
static int loadable(int slot) { return va_patch_slot_used(slot) && !(D->user_only && slot < VA_NFACTORY); }
static int writable(int slot) { return slot >= 0 && slot < VA_NSLOTS && unlocked(bank_of(slot)) && (bank_of(slot) || factory_ok); }
static int deletable(int slot) { return writable(slot) && slot_at(slot)[0]; }

void va_patch_load_show(char *r, int done)
{
    (void)done;
    sel_load = step(sel_load, 0, loadable);
    if (!loadable(sel_load)) { va_str(r, "No patches"); return; }
    slot_show(r, sel_load, 15);
}
void va_patch_load_turn(int d) { sel_load = step(sel_load, d, loadable); }
int va_patch_load_enter(void)
{
    if (!loadable(sel_load)) return VA_STAY;
    va_patch_load(sel_load);
    return VA_CLOSE;
}

/* Save: VALUE picks the slot; ENTER on a used one asks first ("Replace? ENTER"); then the name entry, with the
 * current name; its ENTER saves, EXIT gives up */
static uint32_t save_ask;               /* va_ui_opened when "Replace?" was asked, 0 = not asked */
static int save_named(const char *text)
{
    va_patch_rename_only(text);
    store_slot(sel_save);
    va_ui_title(save_msg);
    return VA_CLOSE;
}
static int free_slot(int slot) { return writable(slot) && !slot_at(slot)[0]; }
static uint32_t save_seen;              /* va_ui_opened when the item showed last */
void va_patch_save_show(char *r, int done)
{
    if (save_seen != va_ui_opened || !writable(sel_save)) {
        /* opened again: the patch's own slot, else the first free one of the open bank, else its first */
        save_seen = va_ui_opened;
        const int f = step(VA_NFACTORY - 1, 1, free_slot);
        sel_save = writable(va_patch_slot) && in_slot() ? va_patch_slot
                 : free_slot(f) ? f : step(VA_NFACTORY - 1, 1, writable);
    }
    if (done) va_str(r, save_msg);
    else if (!writable(sel_save)) va_str(r, "Bank protected");
    else if (save_ask == va_ui_opened) va_str(r, "Replace? ENTER");
    else slot_show(r, sel_save, 15);
}
void va_patch_save_turn(int d) { sel_save = step(sel_save, d, writable); save_ask = 0; }
int va_patch_save_enter(void)
{
    if (!writable(sel_save)) return VA_STAY;
    if (slot_at(sel_save)[0] && save_ask != va_ui_opened) { save_ask = va_ui_opened; return VA_STAY; }
    save_ask = 0;
    va_ui_text("Save as", D->name, VA_PATCH_NAME, save_named);
    return VA_STAY;
}

/* Rename: the current patch; a saved one keeps its sound as saved and gets the new name in its bank at once */
static int rename_done(const char *text)
{
    if (slot_at(va_patch_slot)[0] && writable(va_patch_slot) && in_slot()) {
        copy_name((char *)slot_at(va_patch_slot) + 4, text);
        request_save(bank_of(va_patch_slot));
        va_patch_rename_only(text);
    } else {
        va_patch_rename(text);
    }
    return VA_LIST;
}
void va_patch_name_show(char *r, int done) { (void)done; for (int i = 0; i < VA_PATCH_NAME && D->name[i]; i++) r[i] = D->name[i]; }
int va_patch_name_enter(void) { va_ui_text("Rename patch", D->name, VA_PATCH_NAME, rename_done); return VA_STAY; }

/* Revert: the current patch as stored, without the edits */
void va_patch_revert_show(char *r, int done) { (void)done; va_str(r, *D->edited ? "Undo edits" : "No edits"); }
int va_patch_revert_enter(void)
{
    if (!*D->edited) return VA_LIST;
    if (reverter && !reverter()) { va_ui_title("Nothing to undo"); return VA_CLOSE; }
    if (!reverter) {
        if (!va_patch_slot_used(va_patch_slot)) { va_ui_title("Not saved"); return VA_CLOSE; }
        va_patch_load(va_patch_slot);
    }
    va_ui_title("Reverted");
    return VA_CLOSE;
}

/* Delete: VALUE picks a used slot of a bank that is not protected, ENTER asks, ENTER again empties it; the sound
 * playing stays */
static int sel_delete = VA_NFACTORY;
static uint32_t delete_ask;
void va_patch_delete_show(char *r, int done)
{
    sel_delete = step(sel_delete, 0, deletable);
    if (done) va_str(r, save_msg);
    else if (!deletable(sel_delete)) va_str(r, "No patches");
    else if (delete_ask == va_ui_opened) va_str(r, "Delete? ENTER");
    else slot_show(r, sel_delete, 15);
}
void va_patch_delete_turn(int d) { sel_delete = step(sel_delete, d, deletable); delete_ask = 0; }
int va_patch_delete_enter(void)
{
    if (!deletable(sel_delete)) return VA_STAY;
    if (delete_ask != va_ui_opened) { delete_ask = va_ui_opened; return VA_STAY; }
    delete_ask = 0;
    uint8_t *s = slot_at(sel_delete);
    zero(s, slot_size);
    copy_name((char *)s + 4, "Empty");
    if (va_patch_slot == sel_delete) *D->edited = 1;        /* now only in the synth: save it again */
    request_save(bank_of(sel_delete));
    va_ui_title("Deleted");
    return VA_LIST;
}

void va_patch_init_show(char *r, int done) { (void)done; va_str(r, "ENTER: reset"); }
int va_patch_init_enter(void) { init_sound(); va_ui_title("Init"); return VA_CLOSE; }
void va_patch_init_sound(void) { init_sound(); }

/* User bank: VALUE picks one of User0..User9, ENTER opens it */
static uint32_t bank_seen;              /* va_ui_opened when the item showed last: opened again, it starts at the open bank */
void va_patch_bank_show(char *r, int done)
{
    (void)done;
    if (bank_seen != va_ui_opened) {
        bank_seen = va_ui_opened;
        sel_bank = ub;
    }
    char *p = va_str(r, bank_names[sel_bank]);
    if (!va_patch_bank_there(sel_bank)) va_str(p, " (empty)");
}
void va_patch_bank_turn(int d)
{
    sel_bank += d;
    if (sel_bank < 0) sel_bank = 0;
    if (sel_bank >= VA_USER_BANKS) sel_bank = VA_USER_BANKS - 1;
}
int va_patch_bank_enter(void)
{
    va_patch_bank_select(sel_bank);
    return VA_CLOSE;
}
