/* See patch.h. Integer code only. */
#include "patch.h"
#include "bank.h"
#include "remote.h"

/* tempo.c; weak: instruments without it */
int va_tempo_used(void) __attribute__((weak));
int va_tempo_setting(void) __attribute__((weak));
void va_tempo_set(int v10) __attribute__((weak));

#define EXTRA_MAX 1024
#define HEAD      14
#define CHUNK     4096              /* the bank is written in pieces of this size */

volatile uint8_t va_patch_slot, va_patch_loaded, va_patch_state;

static const struct va_patch_def *D;
static void (*renamed)(void);
static int (*reverter)(void);
static volatile uint8_t save_req, load_req;
static const char *volatile save_msg = "";
static int sel_load, sel_save;
static int nids, slot_size;
static uint8_t extra_buf[EXTRA_MAX];
static uint8_t patterns[VA_PATTERN_BYTES];          /* of the current patch */
static uint8_t knobs[VA_KNOB_VALUES];               /* of the current patch: the Home knobs' parameter ids */
#define MORE (VA_KNOB_VALUES + VA_TEMPO_VALUES)
#define VBUF (VA_PATCH_PARAMS + MORE)
static int tempo10;                                 /* of the current patch, 0 = none stored */

/* the values patch.c keeps: the synth's parameters, then the knob values and the tempo */
static int nvals(void) { return D->nparams + MORE; }
static int id_of(int p) { return p < D->nparams ? D->params[p].cc : VA_KNOB_VALUE_ID(p - D->nparams); }

static uint8_t *patterns_of(uint8_t *s);
static uint8_t *slot_at(uint8_t *image, int user) { return image + HEAD + 2 * nids + user * slot_size; }
static void copy(uint8_t *to, const uint8_t *from, int n) { for (int i = 0; i < n; i++) to[i] = from[i]; }
static void zero(uint8_t *p, int n) { for (int i = 0; i < n; i++) p[i] = 0; }
static int get16(const uint8_t *p) { return p[0] | p[1] << 8; }
static void put16(uint8_t *p, int v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

static void copy_name(char *to, const char *from)
{
    int i = 0;
    for (; i < VA_PATCH_NAME && from[i]; i++) to[i] = from[i];
    for (; i < VA_PATCH_NAME; i++) to[i] = ' ';
}

static void defaults(uint8_t *v)
{
    for (int p = 0; p < D->nparams; p++) v[p] = D->params[p].def;
    for (int k = 0; k < MORE; k++) v[D->nparams + k] = 0;
}

static uint8_t *patterns_of(uint8_t *s) { return s + 4 + VA_PATCH_NAME + nids + D->extra; }

static void clamp(uint8_t *v)
{
    for (int p = 0; p < D->nparams; p++) {          /* a bank file may hold anything */
        int max = va_param_max(&D->params[p]);
        if (v[p] > max) v[p] = (uint8_t)max;
    }
    for (int k = 0; k < MORE; k++) v[D->nparams + k] &= 127;
}

static void factory(int i, char *name, uint8_t *values, uint8_t *extra)
{
    char n[VA_PATCH_NAME + 1];
    zero((uint8_t *)n, sizeof n);
    defaults(values);
    zero(extra, D->extra);
    D->factory(i, n, values, extra);
    if (name) copy_name(name, n);
}

void va_patch_init(const struct va_patch_def *def)
{
    D = def;
    nids = 0;
    for (int p = 0; p < nvals(); p++)
        if (id_of(p)) put16(D->image + HEAD + 2 * nids++, id_of(p));
    slot_size = VA_SLOT_SIZE(nids - MORE, D->extra);       /* nids counts the knob and tempo values too */
    uint8_t *h = D->image;
    h[0] = 'V'; h[1] = 'B'; h[2] = 'N'; h[3] = 'K'; h[4] = 1; h[5] = 0;
    put16(h + 6, nids); put16(h + 8, VA_NUSER); put16(h + 10, D->extra); h[12] = VA_PATTERNS; h[13] = VA_STEPS;
    zero(slot_at(D->image, 0), VA_NUSER * slot_size);
    for (int u = 0; u < VA_NUSER; u++) copy_name((char *)slot_at(D->image, u) + 4, "Empty");
    load_req = 1;
}

int va_patch_used(int user) { return slot_at(D->image, user)[0]; }

static void request_save(void)
{
    save_msg = "Saving...";
    va_patch_state = VSR_SAVE_BUSY;
    save_req = 1;
}

static void write_slot(int user, const char *name, const uint8_t *values, const uint8_t *extra, int extra_len)
{
    uint8_t *s = slot_at(D->image, user);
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

/* name, values, extra of any slot; returns the extra length */
static int fetch(int slot, char *name, uint8_t *values, uint8_t *extra)
{
    if (slot < VA_NFACTORY) {
        factory(slot, name, values, extra);
        return D->extra;
    }
    const uint8_t *s = slot_at(D->image, slot - VA_NFACTORY);
    if (name) copy_name(name, (const char *)s + 4);
    defaults(values);
    zero(extra, D->extra);
    if (!s[0]) return 0;
    read_values(s, values);
    for (int i = 0; i < D->extra; i++) extra[i] = s[4 + VA_PATCH_NAME + nids + i];
    return get16(s + 2);
}

/* values: the synth's nparams only */
void va_patch_get(int slot, char *name, uint8_t *values)
{
    uint8_t v[VBUF];
    if (slot < 0 || slot >= VA_NFACTORY + VA_NUSER) return;
    if (slot < VA_NFACTORY) {
        static uint8_t scratch[EXTRA_MAX];          /* not extra_buf: the MIDI task asks while the panel loads */
        factory(slot, name, v, scratch);
    } else {
        const uint8_t *s = slot_at(D->image, slot - VA_NFACTORY);
        if (name) copy_name(name, (const char *)s + 4);
        if (!values) return;
        defaults(v);
        if (s[0]) read_values(s, v);
    }
    if (values) copy(values, v, D->nparams);
}

/* the stored tempo of the current patch back (after loading a sound has written its own over it) */
void va_patch_tempo_apply(void) { if (va_tempo_set && tempo10) va_tempo_set(tempo10); }

void va_patch_load(int slot)
{
    uint8_t v[VBUF];
    char name[VA_PATCH_NAME];
    if (slot < 0 || slot >= VA_NFACTORY + VA_NUSER) return;
    int len = fetch(slot, name, v, extra_buf);
    clamp(v);
    va_patch_slot = (uint8_t)slot;
    if (slot < VA_NFACTORY || !va_patch_used(slot - VA_NFACTORY)) zero(patterns, VA_PATTERN_BYTES);
    else copy(patterns, patterns_of(slot_at(D->image, slot - VA_NFACTORY)), VA_PATTERN_BYTES);
    copy_name(D->name, name);
    D->name[VA_PATCH_NAME] = 0;
    copy(knobs, v + D->nparams, VA_KNOB_VALUES);
    D->apply(v, extra_buf, len);
    tempo10 = v[D->nparams + VA_KNOB_VALUES] << 7 | v[D->nparams + VA_KNOB_VALUES + 1];
    va_patch_tempo_apply();
    *D->edited = 0;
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

void va_patch_program(int bank, int program)
{
    int slot = bank == 0 ? (program < VA_NFACTORY ? program : -1) : bank == 1 ? VA_NFACTORY + program : -1;
    if (slot < 0 || slot >= VA_NFACTORY + VA_NUSER) return;
    va_patch_load(slot);
    va_patch_loaded = 1;
}

void va_patch_store(int user)
{
    uint8_t v[VBUF];
    if (user < 0 || user >= VA_NUSER) return;
    for (int p = 0; p < D->nparams; p++) v[p] = D->value[p];
    copy(v + D->nparams, knobs, VA_KNOB_VALUES);
    tempo10 = va_tempo_used && va_tempo_used() ? va_tempo_setting() : 0;
    v[D->nparams + VA_KNOB_VALUES] = (uint8_t)(tempo10 >> 7 & 127);
    v[D->nparams + VA_KNOB_VALUES + 1] = (uint8_t)(tempo10 & 127);
    int len = D->capture ? D->capture(extra_buf) : 0;
    if (len < 0) {
        save_msg = "Cannot save";
        va_patch_state = VSR_SAVE_ERROR;
        return;
    }
    write_slot(user, D->name, v, extra_buf, len);
    copy(patterns_of(slot_at(D->image, user)), patterns, VA_PATTERN_BYTES);
    va_patch_slot = (uint8_t)(VA_NFACTORY + user);
    *D->edited = 0;
    va_ui_loaded();                     /* the front level's offsets are in the patch now */
    request_save();
}

void va_patch_put(int user, const char *name, const uint8_t *values)
{
    if (user < 0 || user >= VA_NUSER) return;
    uint8_t *s = slot_at(D->image, user);
    /* the instrument's own data and the patterns stay what the slot had: the PC sends values only */
    int len = s[0] ? get16(s + 2) : 0;
    for (int i = 0; i < len && i < D->extra; i++) extra_buf[i] = s[4 + VA_PATCH_NAME + nids + i];
    uint8_t v[VBUF];                    /* the PC sends the synth's values: the knobs stay what the slot had */
    defaults(v);
    if (s[0]) read_values(s, v);
    copy(v, values, D->nparams);
    write_slot(user, name, v, extra_buf, len);
    request_save();
}

const uint8_t *va_patch_pattern(int slot, int pattern)
{
    if (pattern < 0 || pattern >= VA_PATTERNS) return 0;
    if (slot < 0) return patterns + pattern * VA_PATTERN_SIZE;
    if (slot < VA_NFACTORY || slot >= VA_NFACTORY + VA_NUSER || !va_patch_used(slot - VA_NFACTORY)) return 0;
    return patterns_of(slot_at(D->image, slot - VA_NFACTORY)) + pattern * VA_PATTERN_SIZE;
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
    copy_name(D->name, name);
    *D->edited = 1;
    if (renamed) renamed();
}

void va_patch_on_rename(void (*hook)(void)) { renamed = hook; }
void va_patch_on_revert(int (*hook)(void)) { reverter = hook; }

/* the current patch's name, without marking it edited (Save and Rename of a saved patch) */
void va_patch_rename_only(const char *name)
{
    copy_name(D->name, name);
    if (renamed) renamed();
}

/* Reads a bank file into the image, slot by slot, matching values by id; 0 = no bank there */
static int load_file(const char *path)
{
    static uint8_t head[HEAD], ids[2 * 256], rec[VA_SLOT_SIZE(256, EXTRA_MAX)];
    int fd = va_bank_open(path);
    if (fd < 0) return 0;
    int ok = va_bank_next(fd, head, HEAD) == HEAD && head[0] == 'V' && head[1] == 'B' && head[2] == 'N' &&
             head[3] == 'K' && head[4] == 1;
    int fids = get16(head + 6), fslots = get16(head + 8), fextra = get16(head + 10), fpat = head[12], fsteps = head[13];
    ok = ok && fids <= 256 && fextra <= EXTRA_MAX && fslots <= VA_NUSER && fpat <= VA_PATTERNS && fsteps <= VA_STEPS &&
         va_bank_next(fd, ids, 2 * fids) == 2 * fids;
    int fpsize = VA_PATTERN_HEAD + 4 * fsteps, fsize = 4 + VA_PATCH_NAME + fids + fextra + fpat * fpsize;
    uint8_t v[VBUF];
    for (int u = 0; ok && u < fslots; u++) {
        if (va_bank_next(fd, rec, fsize) != fsize) break;       /* a short file: the slots read stay */
        if (!rec[0]) continue;
        defaults(v);
        for (int k = 0; k < fids; k++) {
            int id = get16(ids + 2 * k);
            for (int p = 0; p < nvals(); p++)
                if (id_of(p) == id) { v[p] = rec[4 + VA_PATCH_NAME + k]; break; }
        }
        clamp(v);
        int len = get16(rec + 2);
        if (len > fextra) len = fextra;
        write_slot(u, (const char *)rec + 4, v, rec + 4 + VA_PATCH_NAME + fids, len);
        uint8_t *to = patterns_of(slot_at(D->image, u));
        const uint8_t *from = rec + 4 + VA_PATCH_NAME + fids + fextra;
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

/* the header and the slots up to the last used one, without the patterns and steps no slot needs */
static int save_file(void)
{
    static uint8_t head[HEAD];
    int slots = 0, npat = 0, nsteps = 0;
    for (int u = 0; u < VA_NUSER; u++) {
        uint8_t *s = slot_at(D->image, u);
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
    copy(head, D->image, HEAD);
    put16(head + 8, slots); head[12] = (uint8_t)npat; head[13] = (uint8_t)nsteps;
    out.fd = va_bank_create(D->path);
    if (out.fd < 0) return -1;
    out.n = out.bad = 0;
    emit(head, HEAD);
    emit(D->image + HEAD, 2 * nids);
    for (int u = 0; u < slots; u++) {
        uint8_t *s = slot_at(D->image, u);
        emit(s, 4 + VA_PATCH_NAME + nids + D->extra);
        const uint8_t *p = patterns_of(s);
        for (int n = 0; n < npat; n++) emit(p + n * VA_PATTERN_SIZE, VA_PATTERN_HEAD + 4 * nsteps);
    }
    if (out.n && !out.bad) out.bad = va_bank_put(out.fd, out.data, out.n);
    return va_bank_commit(out.fd, D->path, !out.bad);
}

void va_patch_reload(void) { load_req = 1; }

/* the factory reset: the bank file goes */
void va_patch_erase(void)
{
    if (D) va_bank_delete(D->path);
}

void va_patch_service(void)
{
    if (load_req) {
        load_req = 0;
        load_file(D->path);
    }
    if (save_req) {
        save_req = 0;
        int failed = save_file();
        save_msg = failed ? "Save error" : "Saved";
        va_ui_title(save_msg);
        if (!save_req) va_patch_state = failed ? VSR_SAVE_ERROR : VSR_SAVE_OK;     /* unless changed again meanwhile */
    }
}

/* ---------- panel ---------- */

/* "P001 Name" (factory) or "U001 Name": a slot as the menu's slot choosers show it */
static void slot_show(char *row, int slot, int width)
{
    char name[VA_PATCH_NAME];
    char *p = va_patch_number(row, slot);
    if (slot >= VA_NFACTORY && !va_patch_used(slot - VA_NFACTORY)) { va_str(p + 1, "(empty)"); return; }
    va_patch_get(slot, name, 0);
    for (int i = 0; i < VA_PATCH_NAME && p + 1 + i < row + width; i++) p[1 + i] = name[i];
}

/* "P001" / "U001": a slot's number, for the bottom row and the slot choosers; returns the next position */
char *va_patch_number(char *p, int slot)
{
    int n = slot < VA_NFACTORY ? slot + 1 : slot - VA_NFACTORY + 1;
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
    if (slot < 0 || slot >= VA_NFACTORY + VA_NUSER) return;
    row[0] = slot < VA_NFACTORY ? 'P' : 'U';
    row[1] = ':';
    va_patch_get(slot, name, 0);
    for (int i = 0; i < VA_PATCH_NAME; i++) row[2 + i] = name[i];
}

/* a slot's name for Home (sdk/ui.c), NUL terminated: the current patch's as it is now (renamed, not yet saved) */
void va_patch_name_of(int slot, char *out)
{
    char n[VA_PATCH_NAME + 1];
    const char *s = n;
    for (int i = 0; i <= VA_PATCH_NAME; i++) n[i] = 0;
    if (slot == va_patch_slot) s = D->name;
    else va_patch_get(slot, n, 0);
    int i = 0;
    for (; i < VA_PATCH_NAME && s[i]; i++) out[i] = s[i];
    out[i] = 0;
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

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

void va_patch_load_show(char *r, int done)
{
    (void)done;
    if (D->user_only && sel_load < VA_NFACTORY) sel_load = VA_NFACTORY;
    slot_show(r, sel_load, 15);
}
void va_patch_load_turn(int d)
{
    sel_load = clampi(sel_load + d, D->user_only ? VA_NFACTORY : 0, VA_NFACTORY + VA_NUSER - 1);
}
int va_patch_load_enter(void)
{
    if (sel_load >= VA_NFACTORY && !va_patch_used(sel_load - VA_NFACTORY)) return VA_STAY;
    va_patch_load(sel_load);
    return VA_CLOSE;
}

/* Save: VALUE picks the user slot; ENTER on a used one asks first ("Replace? ENTER"); then the name entry, with
 * the current name; its ENTER saves, EXIT gives up */
static uint32_t save_ask;               /* va_ui_opened when "Replace?" was asked, 0 = not asked */
static int save_named(const char *text)
{
    va_patch_rename_only(text);
    va_patch_store(sel_save);
    va_ui_title(save_msg);
    return VA_CLOSE;
}
void va_patch_save_show(char *r, int done)
{
    if (done) va_str(r, save_msg);
    else if (save_ask == va_ui_opened) va_str(r, "Replace? ENTER");
    else slot_show(r, VA_NFACTORY + sel_save, 15);
}
void va_patch_save_turn(int d) { sel_save = clampi(sel_save + d, 0, VA_NUSER - 1); save_ask = 0; }
int va_patch_save_enter(void)
{
    if (va_patch_used(sel_save) && save_ask != va_ui_opened) { save_ask = va_ui_opened; return VA_STAY; }
    save_ask = 0;
    va_ui_text("Save as", D->name, VA_PATCH_NAME, save_named);
    return VA_STAY;
}

/* Rename: the current patch; a user patch keeps its sound as saved and gets the new name in the bank at once */
static int rename_done(const char *text)
{
    if (va_patch_slot >= VA_NFACTORY && va_patch_used(va_patch_slot - VA_NFACTORY)) {
        uint8_t *s = slot_at(D->image, va_patch_slot - VA_NFACTORY);
        copy_name((char *)s + 4, text);
        request_save();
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
    if (!reverter) va_patch_load(va_patch_slot);
    va_ui_title("Reverted");
    return VA_CLOSE;
}

/* Delete: VALUE picks a used user slot, ENTER asks, ENTER again empties it; the sound playing stays */
static int sel_delete;
static uint32_t delete_ask;
void va_patch_delete_show(char *r, int done)
{
    if (done) va_str(r, save_msg);
    else if (delete_ask == va_ui_opened) va_str(r, "Delete? ENTER");
    else slot_show(r, VA_NFACTORY + sel_delete, 15);
}
void va_patch_delete_turn(int d) { sel_delete = clampi(sel_delete + d, 0, VA_NUSER - 1); delete_ask = 0; }
int va_patch_delete_enter(void)
{
    if (!va_patch_used(sel_delete)) return VA_STAY;
    if (delete_ask != va_ui_opened) { delete_ask = va_ui_opened; return VA_STAY; }
    delete_ask = 0;
    uint8_t *s = slot_at(D->image, sel_delete);
    zero(s, slot_size);
    copy_name((char *)s + 4, "Empty");
    if (va_patch_slot == VA_NFACTORY + sel_delete) *D->edited = 1;      /* now only in the synth: save it again */
    request_save();
    va_ui_title("Deleted");
    return VA_LIST;
}

void va_patch_init_show(char *r, int done) { (void)done; va_str(r, "ENTER: reset"); }
int va_patch_init_enter(void) { va_patch_load(0); va_ui_title("Init"); return VA_CLOSE; }
