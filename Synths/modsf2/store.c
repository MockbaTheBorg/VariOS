/* Sample memory, folders, and loading. ms_service() runs in the CHLD task and is the only code that
 * touches files; panel and MIDI code only leave requests. Integer code only, see loader.h. */
#include "ui.h"
#include "loader.h"

#ifndef MS_ARENA_MAX
#define MS_ARENA_MAX (40u << 20)
#endif

struct ms_region ms_regions[MS_MAX_REGIONS];
volatile int ms_nregions;
volatile uint32_t ms_blocks;
volatile uint8_t ms_state, ms_percent;
const char *volatile ms_error = "";
const char *volatile ms_dir_error = "";
char ms_dir[MS_PATH];
char ms_file[MS_PATH];
struct ms_entry ms_entries[MS_MAX_FILES];
volatile int ms_nentries;
volatile int ms_npresets, ms_preset;
volatile uint32_t ms_listrev;
uint32_t ms_used_bytes, ms_total_bytes;

static uint8_t *arena;
static uint32_t used, file_mark;
static int is_sf2;
static void (*progress_hook)(void);

/* requests: each writer stores the value, then bumps the serial */
static volatile int req_preset, req_entry, req_bank, req_program;
static volatile uint32_t serial_preset, serial_entry, serial_program, serial_dir;
static char req_path[MS_PATH];
static volatile int req_path_preset;
static volatile uint32_t serial_path;
static uint32_t done_path;
static uint32_t done_preset, done_entry, done_program, done_dir;
static char req_dir[MS_PATH];

/* ---------- helpers ---------- */

void *ms_alloc(uint32_t bytes)
{
    if (!arena || bytes > ms_total_bytes) return 0;
    uint32_t n = (bytes + 3u) & ~3u;
    if (n > ms_total_bytes - used) return 0;
    void *p = arena + used;
    used += n;
    ms_used_bytes = used;
    return p;
}

uint32_t ms_mark(void) { return used; }
void ms_release(uint32_t mark) { used = mark; ms_used_bytes = used; }

uint32_t ms_udiv(uint32_t n, uint32_t d)
{
    uint32_t q = 0, r = 0;
    if (!d) return 0;
    for (int i = 31; i >= 0; i--) {
        uint32_t carry = r >> 31;
        r = r << 1 | ((n >> i) & 1u);
        if (carry || r >= d) { r -= d; q |= 1u << i; }
    }
    return q;
}

int32_t ms_log2_q16(uint32_t x)
{
    if (!x) x = 1;
    int e = 31;
    while (!(x >> e)) e--;
    uint32_t m = e >= 16 ? x >> (e - 16) : x << (16 - e);      /* 1.0 .. 2.0 in 16.16 */
    int32_t frac = 0;
    for (int i = 0; i < 16; i++) {
        m = (uint32_t)(((uint64_t)m * m) >> 16);
        frac <<= 1;
        if (m >= (2u << 16)) { m >>= 1; frac |= 1; }
    }
    return (e << 16) + frac;
}

int ms_cents(uint32_t num, uint32_t den)
{
    int32_t d = ms_log2_q16(num) - ms_log2_q16(den);
    return (int)(((int64_t)d * 1200) >> 16);
}

int ms_len(const char *s) { int n = 0; while (s[n]) n++; return n; }

void ms_copy(char *to, const char *from, int size)
{
    if (to == from) return;
    int i = 0;
    for (; i < size - 1 && from[i]; i++) to[i] = from[i];
    to[i] = 0;
}

void ms_append(char *to, const char *from, int size)
{
    int n = ms_len(to);
    if (n < size) ms_copy(to + n, from, size - n);
}

int ms_lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

int ms_has_ext(const char *name, const char *ext)
{
    int n = ms_len(name), e = ms_len(ext);
    if (n <= e) return 0;
    for (int i = 0; i < e; i++) if (ms_lower(name[n - e + i]) != ms_lower(ext[i])) return 0;
    return 1;
}

void ms_zero(void *p, uint32_t n)
{
    volatile uint8_t *b = p;                    /* volatile: no memset from the compiler */
    while (n--) *b++ = 0;
}

void ms_bytes(void *to, const void *from, uint32_t n)
{
    volatile uint8_t *t = to;
    const uint8_t *f = from;
    while (n--) *t++ = *f++;
}

void ms_region_defaults(struct ms_region *r)
{
    ms_zero(r, sizeof *r);
    r->gen[G_FC] = 13500;
    r->gen[G_MODLFO_DELAY] = r->gen[G_VIBLFO_DELAY] = -12000;
    r->gen[G_MOD_DELAY] = r->gen[G_MOD_ATTACK] = r->gen[G_MOD_HOLD] = r->gen[G_MOD_DECAY] = -12000;
    r->gen[G_MOD_RELEASE] = -12000;
    r->gen[G_VOL_DELAY] = r->gen[G_VOL_ATTACK] = r->gen[G_VOL_HOLD] = r->gen[G_VOL_DECAY] = -12000;
    r->gen[G_VOL_RELEASE] = -12000;
    r->gen[G_KEYNUM] = r->gen[G_VELOCITY] = r->gen[G_ROOT] = -1;
    r->gen[G_SCALE] = 100;
    r->hikey = r->hivel = 127;
    r->root = 60;
    r->veltrack = 100;
    r->seq_len = 1;
    r->hirand = 255;
    r->rate = 44100;
}

/* ---------- files ---------- */

int ms_open(struct ms_stream *s, const char *path)
{
    ms_close(s);
    ms_copy(s->path, path, MS_PATH);
    s->pos = 0;
    s->fd = va_fs_open(s->path);
    if (s->fd < 0) return -1;
    s->is_open = 1;
    return 0;
}

void ms_close(struct ms_stream *s)
{
    if (s->is_open) va_fs_close(s->fd);
    s->is_open = 0;
}

int ms_read(struct ms_stream *s, void *buf, uint32_t n)
{
    int got = va_fs_read(s->fd, buf, (int)n);
    if (got > 0) s->pos += (uint32_t)got;
    return got == (int)n ? 0 : -1;
}

int ms_goto(struct ms_stream *s, uint32_t pos)
{
    static uint8_t skip[2048];
    if (pos == s->pos) return 0;
    if (va_fs_seek(s->fd, (int)pos, VA_SEEK_SET) == (int)pos) {
        s->pos = pos;
        return 0;
    }
    /* seek did not do it: read forward (reopening to go back) */
    if (pos < s->pos) {
        static char path[MS_PATH];
        ms_copy(path, s->path, MS_PATH);
        if (ms_open(s, path)) return -1;
    }
    while (s->pos < pos) {
        uint32_t n = pos - s->pos > sizeof skip ? sizeof skip : pos - s->pos;
        if (ms_read(s, skip, n)) return -1;
    }
    return 0;
}

void ms_fail(const char *why) { ms_error = why; }

/* ---------- requests ---------- */

void ms_request_preset(int preset) { req_preset = preset; serial_preset++; }
void ms_request_entry(int entry) { req_entry = entry; serial_entry++; }
void ms_request_program(int bank, int program) { req_bank = bank; req_program = program; serial_program++; }

void ms_request_file(const char *path, int preset)
{
    ms_copy(req_path, path, MS_PATH);
    req_path_preset = preset;
    serial_path++;
}

void ms_request_dir(const char *dir)
{
    ms_copy(req_dir, dir, MS_PATH);
    serial_dir++;
}

static int newer_request(void)
{
    return serial_preset != done_preset || serial_entry != done_entry || serial_program != done_program ||
           serial_dir != done_dir || serial_path != done_path;
}

void ms_set_progress_hook(void (*hook)(void)) { progress_hook = hook; }

int ms_progress(uint32_t done, uint32_t total)
{
    static uint8_t shown;
    uint32_t t = total >> 8, d = done >> 8;
    uint32_t pct = t ? ms_udiv(d * 100u, t) : total ? ms_udiv(done * 100u, total) : 0;
    ms_percent = (uint8_t)(pct > 99 ? 99 : pct);
    va_load_set(ms_percent);                    /* the menu's "Loading... NN%" */
    if (ms_percent != shown) {
        shown = ms_percent;
        if (progress_hook) progress_hook();
    }
    return newer_request();
}

/* ---------- folders ---------- */

static int less(const struct ms_entry *a, const struct ms_entry *b)
{
    if (a->is_dir != b->is_dir) return a->is_dir;
    int i = 0;
    while (a->name[i] && ms_lower(a->name[i]) == ms_lower(b->name[i])) i++;
    return ms_lower((unsigned char)a->name[i]) < ms_lower((unsigned char)b->name[i]);
}

/* the firmware's directory entry carries no attribute byte: a folder is what opendir accepts */
static int is_folder(const char *name)
{
    static char path[MS_PATH];
    ms_copy(path, ms_dir, MS_PATH);
    ms_append(path, name, MS_PATH);
    ms_append(path, "\\", MS_PATH);
    void *d = va_fs_opendir(path);
    if (!d) return 0;
    va_fs_closedir(d);
    return 1;
}

/* insertion sort: folders first, then by name */
static void insert(const struct ms_entry *e, int first, int n)
{
    int at = n;
    while (at > first && less(e, &ms_entries[at - 1])) {
        ms_bytes(&ms_entries[at], &ms_entries[at - 1], sizeof *e);
        at--;
    }
    ms_bytes(&ms_entries[at], e, sizeof *e);
}

/* the browser stays in Mod-SF2's folders of each drive, X:\SF2\ and X:\SFZ\, and the folders under them; the
 * drive's top shows those two only */
static const char *const roots[2] = { "SF2\\", "SFZ\\" };
static int in_root(const char *dir, int r)
{
    int i = 0;
    for (; roots[r][i]; i++) if ((dir[3 + i] | 32) != (roots[r][i] | 32)) return 0;
    return 1;
}
static void keep_in_root(char *dir)
{
    dir[0] = dir[0] == 'A' || dir[0] == 'a' ? 'A' : 'B';
    if (dir[1] != ':' || dir[2] != '\\') dir[3] = 0;
    if (!dir[3] || in_root(dir, 0) || in_root(dir, 1)) { dir[1] = ':'; dir[2] = '\\'; return; }
    dir[1] = ':'; dir[2] = '\\';
    ms_copy(dir + 3, roots[0], MS_PATH - 3);
}
static int is_root_name(const char *name)
{
    for (int r = 0; r < 2; r++) {
        int i = 0;
        while (roots[r][i] != '\\' && (name[i] | 32) == (roots[r][i] | 32)) i++;
        if (roots[r][i] == '\\' && !name[i]) return 1;
    }
    return 0;
}

static int drive_ready(char drive)
{
    char root[4] = { drive, ':', '\\', 0 };
    void *d = va_fs_opendir(root);
    if (d) va_fs_closedir(d);
    return d != 0;
}

static void scan(void)
{
    static struct ms_entry e;
    int n = 0;
    ms_nentries = 0;
    int len = ms_len(ms_dir);
    if (len > 3) {                                      /* not the drive's top */
        ms_copy(ms_entries[0].name, "..", MS_NAME);
        ms_entries[0].is_dir = 1;
        n = 1;
    }
    int first = n;
    static struct ms_entry other[32];                   /* names that may be folders: checked after the listing */
    int nother = 0;
    void *d = va_fs_opendir(ms_dir);
    /* a root missing on a drive that is there: nothing there yet, not an error */
    ms_dir_error = d ? "" : len > 7 ? "No folder" : drive_ready(ms_dir[0]) ? "" : ms_dir[0] == 'A' ? "Drive not ready" : "Card not ready";
    if (!d) {
        ms_listrev++;
        return;
    }
    for (int guard = 0; guard < 4096 && n < MS_MAX_FILES; guard++) {
        const uint8_t *de = va_fs_readdir(d);
        if (!de) break;
        uint32_t l = VA_DE_NAMELEN(de);
        if (!l || l >= MS_NAME) continue;               /* names this long cannot be shown or opened */
        for (uint32_t i = 0; i < l; i++) e.name[i] = VA_DE_NAME(de)[i];
        e.name[l] = 0;
        if (e.name[0] == '.') continue;
        e.is_dir = 0;
        if (len <= 3) {                                 /* the top: the two folders only */
            if (is_root_name(e.name) && nother < 32) ms_bytes(&other[nother++], &e, sizeof e);
            continue;
        }
        if (ms_has_ext(e.name, ".sf2") || ms_has_ext(e.name, ".sfz")) insert(&e, first, n++);
        else if (nother < 32 && !ms_has_ext(e.name, ".bin") && !ms_has_ext(e.name, ".wav"))
            ms_bytes(&other[nother++], &e, sizeof e);
    }
    va_fs_closedir(d);
    for (int i = 0; i < nother && n < MS_MAX_FILES; i++) {
        if (!is_folder(other[i].name)) continue;
        other[i].is_dir = 1;
        insert(&other[i], first, n++);
    }
    ms_nentries = n;
    ms_listrev++;
}

/* ---------- loading ---------- */

/* nothing may play from memory that is about to be reused: wait until the render has seen ms_nregions = 0 */
static void silence(void)
{
    ms_nregions = 0;
#ifndef VA_HOST
    uint32_t from = ms_blocks;
    for (uint32_t spin = 0; spin < 20000000u && ms_blocks - from < 2; spin++) { }
#endif
}

static int nfiles_sfz(void)
{
    int n = 0;
    for (int i = 0; i < ms_nentries; i++) n += !ms_entries[i].is_dir && ms_has_ext(ms_entries[i].name, ".sfz");
    return n;
}

static void finish(int result, int nregions)
{
    if (!result) {
        ms_percent = 100;
        ms_nregions = nregions;
        ms_state = MS_OK;
    } else if (result == MS_FAILED) {
        ms_state = MS_ERROR;
    }                                                   /* cancelled: the next request follows */
}

static void load_preset(int preset)
{
    if (!is_sf2 || preset < 0 || preset >= ms_npresets) return;
    silence();
    ms_release(file_mark);
    ms_preset = preset;
    ms_state = MS_LOADING;
    ms_percent = 0;
    if (progress_hook) progress_hook();
    int n = 0, r = sf2_load(preset, &n);
    finish(r, n);
}

static void load_file(const char *path)
{
    int sf2 = ms_has_ext(path, ".sf2");
    silence();
    ms_release(0);
    ms_copy(ms_file, path, MS_PATH);
    is_sf2 = 0;
    ms_npresets = 0;
    ms_preset = 0;
    ms_state = MS_LOADING;
    ms_percent = 0;
    if (progress_hook) progress_hook();
    if (sf2) {
        ms_listrev++;
        int n = 0, r = sf2_open(ms_file, &n);
        if (r) { finish(r, 0); ms_listrev++; return; }
        is_sf2 = 1;
        ms_npresets = n;
        file_mark = ms_mark();
        ms_listrev++;
    } else {
        file_mark = 0;
        ms_npresets = 1;
        ms_listrev++;
        int n = 0, r = sfz_load(ms_file, &n);
        finish(r, n);
    }
}

void ms_preset_name(int preset, char *out)
{
    out[0] = 0;
    if (is_sf2) {
        sf2_preset_name(preset, out);
        return;
    }
    if (!ms_file[0]) return;
    int a = ms_len(ms_file);
    while (a > 0 && ms_file[a - 1] != '\\') a--;
    ms_copy(out, ms_file + a, MS_PRESET_NAME);
    int n = ms_len(out);
    if (n > 4 && ms_has_ext(out, ".sfz")) out[n - 4] = 0;
}

void ms_preset_number(int preset, int *bank, int *program)
{
    *bank = *program = 0;
    if (is_sf2) sf2_preset_number(preset, bank, program);
}

static void open_entry(int i)
{
    static char path[MS_PATH];
    if (i < 0 || i >= ms_nentries) return;
    const struct ms_entry *e = &ms_entries[i];
    if (e->is_dir) {
        if (e->name[0] == '.' && e->name[1] == '.') {
            int n = ms_len(ms_dir) - 1;
            while (n > 3 && ms_dir[n - 1] != '\\') n--;
            ms_dir[n] = 0;
        } else {
            ms_append(ms_dir, e->name, MS_PATH);
            ms_append(ms_dir, "\\", MS_PATH);
        }
        scan();
        return;
    }
    ms_copy(path, ms_dir, MS_PATH);
    ms_append(path, e->name, MS_PATH);
    int sf2 = ms_has_ext(path, ".sf2");
    load_file(path);
    /* a soundfont starts with its first preset */
    if (sf2 && is_sf2 && !newer_request()) load_preset(0);
}

/* a patch's source: the file (its folder becomes the folder shown) and the preset in it */
static void open_path(const char *path, int preset)
{
    int same = 1, cut = ms_len(path);
    for (int i = 0; i < MS_PATH; i++) {
        if (ms_file[i] != path[i]) { same = 0; break; }
        if (!path[i]) break;
    }
    if (same && is_sf2) {
        if (preset < ms_npresets && !(preset == ms_preset && ms_state == MS_OK)) load_preset(preset);
        return;
    }
    if (same && ms_state == MS_OK) return;
    while (cut > 0 && path[cut - 1] != '\\') cut--;
    if (cut) {
        ms_copy(ms_dir, path, cut + 1);
        scan();
    }
    load_file(path);
    if (is_sf2 && !newer_request()) load_preset(preset < ms_npresets ? preset : 0);
}

/* MIDI program change. SF2: bank and program of the preset list (bank 0 if the bank is not there).
 * SFZ: the Nth .sfz file of the folder. */
static void program_change(int bank, int program)
{
    if (is_sf2) {
        int fallback = -1;
        for (int i = 0; i < ms_npresets; i++) {
            int b, p;
            sf2_preset_number(i, &b, &p);
            if (p != program) continue;
            if (b == bank) { fallback = i; break; }
            if (b == 0) fallback = i;
        }
        if (fallback >= 0 && !(fallback == ms_preset && ms_state == MS_OK)) load_preset(fallback);
        return;
    }
    if (program >= nfiles_sfz()) return;
    for (int i = 0, n = 0; i < ms_nentries; i++)
        if (!ms_entries[i].is_dir && ms_has_ext(ms_entries[i].name, ".sfz") && n++ == program) {
            open_entry(i);
            return;
        }
}

static void init_memory(void)
{
    for (uint32_t size = MS_ARENA_MAX; size >= (4u << 20); size -= 4u << 20) {
        arena = va_fw_malloc(size);
        /* the allocator carves from the top of the heap, next to the boot stack: leave the last 256 KB alone */
        if (arena) { ms_total_bytes = size - 0x40000u; break; }
    }
}

void ms_service(void)
{
    static int started;
    if (!started) {
        started = 1;
        init_memory();
        if (!arena) { ms_error = "No memory"; ms_state = MS_ERROR; }
    }
    if (!arena) return;
    for (int guard = 0; guard < 8 && newer_request(); guard++) {
        if (serial_dir != done_dir) {
            done_dir = serial_dir;
            ms_copy(ms_dir, req_dir, MS_PATH);
            keep_in_root(ms_dir);
            scan();
        }
        if (serial_path != done_path) {
            done_path = serial_path;
            static char path[MS_PATH];
            ms_copy(path, req_path, MS_PATH);
            open_path(path, req_path_preset);
        }
        if (serial_entry != done_entry) {
            done_entry = serial_entry;
            open_entry(req_entry);
        } else if (serial_program != done_program) {
            done_program = serial_program;
            program_change(req_bank, req_program);
        } else if (serial_preset != done_preset) {
            done_preset = serial_preset;
            load_preset(req_preset);
        }
    }
    /* a request can cancel a load without starting another one (drive change, unknown program): load again */
    if (ms_state == MS_LOADING && !newer_request()) {
        if (is_sf2) {
            load_preset(ms_preset);
        } else {
            static char again[MS_PATH];
            ms_copy(again, ms_file, MS_PATH);
            load_file(again);
            if (is_sf2 && !newer_request()) load_preset(0);
        }
    }
}

/* a sound is loading or asked for (the menu shows "Loading...", the runtime holds MIDI back) */
int ms_busy(void) { return newer_request() || ms_state == MS_LOADING; }
