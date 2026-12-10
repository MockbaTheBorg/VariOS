/* The voice bank: DX7 SysEx files (.syx) from the card, storing voices. Integer code only.
 * dy_service() runs in the CHLD task and is the only code that touches files.
 *
 * Accepted in a .syx file: 32-voice dumps (4104 bytes, any number of them), single voice dumps (163 bytes), and
 * files of bare packed voices (multiples of 4096 bytes). */
#include "moddx7.h"
#include "fs.h"
#include "remote_proto.h"

#define BANK_BYTES      (DX_BANK * DX_PACKED)
#define DUMP_BYTES      (6 + BANK_BYTES + 2)
#define FILE_MAX        (DY_MAX_PRESETS / DX_BANK * DUMP_BYTES + 256)
#define USER_DIR        "B:\\SYX\\DX7"
#define USER_PATH       USER_DIR "\\USER.syx"

volatile uint8_t dy_state;
const char *volatile dy_error = "";
const char *volatile dy_dir_error = "";
char dy_dir[DY_PATH], dy_file[DY_PATH];
struct dy_entry dy_entries[DY_MAX_FILES];
volatile int dy_nentries, dy_npresets;
volatile int dy_preset[DY_PARTS];
volatile uint8_t dy_cart;
volatile uint32_t dy_listrev;
uint32_t dy_bank_bytes;
volatile uint8_t dy_store_state;

static uint8_t bank[DY_MAX_PRESETS][DX_PACKED];
static uint8_t file_buf[FILE_MAX];

static volatile int req_entry, req_store;
static volatile uint32_t serial_entry, serial_dir, serial_store;
static uint32_t done_entry, done_dir, done_store;
static char req_dir[DY_PATH];

int dy_len(const char *s) { int n = 0; while (s[n]) n++; return n; }

void dy_copy(char *to, const char *from, int size)
{
    if (to == from) return;
    int i = 0;
    for (; i < size - 1 && from[i]; i++) to[i] = from[i];
    to[i] = 0;
}

static void append(char *to, const char *from, int size)
{
    int n = dy_len(to);
    if (n < size) dy_copy(to + n, from, size - n);
}

static void bytes(void *to, const void *from, uint32_t n)
{
    volatile uint8_t *t = to;                   /* volatile: no memcpy from the compiler */
    const uint8_t *f = from;
    while (n--) *t++ = *f++;
}

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

static int is_syx(const char *name)
{
    int n = dy_len(name);
    return n > 4 && name[n - 4] == '.' && lower(name[n - 3]) == 's' && lower(name[n - 2]) == 'y' &&
           lower(name[n - 1]) == 'x';
}

/* ---------- the bank ---------- */

void dy_preset_name(int preset, char *out)
{
    if (preset >= 0 && preset < dy_npresets) dy_voice_name(bank[preset] + 118, out);
    else out[0] = 0;
}

void dy_select_part(int part, int preset)
{
    if (preset < 0 || preset >= dy_npresets) return;
    dy_preset[part] = preset;
    dy_user = 0;
    if (part == DY_EDIT) dy_cart = 1;
    dy_voice_unpack(dy_voice[part], bank[preset]);
    dy_voice_loaded(part, 0);
}

void dy_select(int preset) { dy_select_part(DY_EDIT, preset); }

/* a new bank: both parts take their voice numbers from it */
static void select_both(void)
{
    for (int part = 0; part < DY_PARTS; part++)
        dy_select_part(part, dy_preset[part] < dy_npresets ? dy_preset[part] : 0);
}

void dy_bank_from_sysex(const uint8_t *packed, int n)
{
    bytes(bank, packed, (uint32_t)n * DX_PACKED);
    dy_npresets = n;
    dy_bank_bytes = (uint32_t)n * DX_PACKED;
    dy_copy(dy_file, "MIDI", DY_PATH);
    dy_state = DY_OK;
    dy_listrev++;
    dy_preset[0] = dy_preset[1] = 0;
    select_both();
}

/* voices found in file_buf[0..len) -> bank; returns how many */
static int parse(int len)
{
    int n = 0, i = 0;
    while (i + 163 <= len && n < DY_MAX_PRESETS) {
        const uint8_t *d = file_buf + i;
        if (d[0] != 0xF0 || d[1] != 0x43 || (d[2] & 0xF0)) { i++; continue; }
        if (d[3] == 9 && i + 6 + BANK_BYTES <= len && n + DX_BANK <= DY_MAX_PRESETS) {
            bytes(bank[n], d + 6, BANK_BYTES);
            n += DX_BANK;
            i += 6 + BANK_BYTES;
        } else if (d[3] == 0 && d[4] == 1 && d[5] == 0x1B) {
            static uint8_t v[DX_SIZE];
            bytes(v, d + 6, 155);
            v[DXV_OP_ON] = 0x3F;
            dy_voice_clamp(v);
            dy_voice_pack(bank[n++], v);
            i += 163;
        } else {
            i++;
        }
    }
    if (!n && len >= BANK_BYTES && !(len & (BANK_BYTES - 1))) {    /* no headers */
        n = len / DX_PACKED;
        if (n > DY_MAX_PRESETS) n = DY_MAX_PRESETS;
        bytes(bank, file_buf, (uint32_t)n * DX_PACKED);
    }
    return n;
}

static int read_file(const char *path)
{
    int fd = va_fs_open(path);
    if (fd < 0) return -1;
    int len = 0;
    while (len < FILE_MAX) {
        int got = va_fs_read(fd, file_buf + len, FILE_MAX - len);
        if (got <= 0) break;
        len += got;
    }
    va_fs_close(fd);
    return len;
}

static void load(const char *path)
{
    dy_state = DY_LOADING;
    int len = read_file(path);
    /* parse() rewrites the bank: nothing selects from it meanwhile */
    int n = 0, before = dy_npresets;
    if (len > 0) {
        dy_npresets = 0;
        n = parse(len);
    }
    if (!n) {
        dy_npresets = before;                   /* the old bank is untouched */
        dy_error = len < 0 ? "Cannot open" : "No DX7 voices";
        dy_state = DY_ERROR;
        dy_listrev++;
        return;
    }
    dy_copy(dy_file, path, DY_PATH);
    dy_npresets = n;
    dy_bank_bytes = (uint32_t)n * DX_PACKED;
    dy_state = DY_OK;
    dy_listrev++;
    dy_preset[0] = dy_preset[1] = 0;
    select_both();
}

/* ---------- storing ---------- */

static int store(int slot)
{
    static uint8_t user[DUMP_BYTES], v[DX_SIZE], packed[DX_PACKED];
    int part = DY_EDIT;
    bytes(v, dy_voice[part], DX_SIZE);
    dy_voice_pack(packed, v);

    int fd = va_fs_open(USER_PATH);
    int have = fd >= 0;
    if (have) {
        have = va_fs_read(fd, user, DUMP_BYTES) == DUMP_BYTES && user[0] == 0xF0 && user[1] == 0x43 && user[3] == 9;
        va_fs_close(fd);
        if (!have) return -1;                   /* some other file of that name: leave it alone */
    } else {
        static const uint8_t head[6] = { 0xF0, 0x43, 0x00, 0x09, 0x20, 0x00 };
        bytes(user, head, 6);
        dy_voice_init(v);
        for (int i = 0; i < DX_BANK; i++) dy_voice_pack(user + 6 + i * DX_PACKED, v);
    }
    bytes(user + 6 + slot * DX_PACKED, packed, DX_PACKED);
    int sum = 0;
    for (int i = 0; i < BANK_BYTES; i++) sum += user[6 + i];
    user[6 + BANK_BYTES] = (uint8_t)(-sum & 127);
    user[DUMP_BYTES - 1] = 0xF7;

    va_fs_mkdir("B:\\SYX");                  /* "exists" is fine */
    va_fs_mkdir(USER_DIR);
    fd = va_fs_create(USER_PATH);
    if (fd < 0) return -1;
    int ok = va_fs_write(fd, user, DUMP_BYTES) == DUMP_BYTES;
    if (va_fs_close(fd) < 0) ok = 0;
    if (!ok) return -1;

    int same = 1;                               /* the open bank is that file: update it in memory */
    for (int i = 0; i < (int)sizeof USER_PATH; i++)
        if (lower(dy_file[i]) != lower(USER_PATH[i])) { same = 0; break; }
    if (same && slot < dy_npresets) {
        bytes(bank[slot], packed, DX_PACKED);
        dy_preset[part] = slot;
        dy_part_edited[part] = 0;
        if (part == DY_EDIT) dy_edited = 0;
        dy_listrev++;
    }
    return 0;
}

/* ---------- folders ---------- */

static int less(const struct dy_entry *a, const struct dy_entry *b)
{
    if (a->is_dir != b->is_dir) return a->is_dir;
    int i = 0;
    while (a->name[i] && lower(a->name[i]) == lower(b->name[i])) i++;
    return lower((unsigned char)a->name[i]) < lower((unsigned char)b->name[i]);
}

/* the firmware's directory entry carries no attribute byte: a folder is what opendir accepts */
static int is_folder(const char *name)
{
    static char path[DY_PATH];
    dy_copy(path, dy_dir, DY_PATH);
    append(path, name, DY_PATH);
    append(path, "\\", DY_PATH);
    void *d = va_fs_opendir(path);
    if (!d) return 0;
    va_fs_closedir(d);
    return 1;
}

static void insert(const struct dy_entry *e, int first, int n)
{
    int at = n;
    while (at > first && less(e, &dy_entries[at - 1])) {
        bytes(&dy_entries[at], &dy_entries[at - 1], sizeof *e);
        at--;
    }
    bytes(&dy_entries[at], e, sizeof *e);
}

/* the browser stays in Mod-DX7's folder of each drive, X:\SYX\DX7\, and the folders under it */
#define ROOT_REL    "SYX\\DX7\\"
#define ROOT_LEN    (3 + (int)sizeof ROOT_REL - 1)
static void keep_in_root(char *dir)
{
    static char root[DY_PATH];
    root[0] = dir[0] == 'A' || dir[0] == 'a' ? 'A' : 'B';
    root[1] = ':';
    root[2] = '\\';
    dy_copy(root + 3, ROOT_REL, DY_PATH - 3);
    int i = 0;
    while (i < ROOT_LEN && dir[i] && (dir[i] | 32) == (root[i] | 32)) i++;
    if (i < ROOT_LEN) dy_copy(dir, root, DY_PATH);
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
    static struct dy_entry e;
    int n = 0;
    dy_nentries = 0;
    int len = dy_len(dy_dir);
    if (len > ROOT_LEN) {                               /* a folder under the root: the way back up */
        dy_copy(dy_entries[0].name, "..", DY_NAME);
        dy_entries[0].is_dir = 1;
        n = 1;
    }
    int first = n;
    static struct dy_entry other[32];                   /* names that may be folders: checked after the listing */
    int nother = 0;
    void *d = va_fs_opendir(dy_dir);
    /* the root missing on a drive that is there: nothing there yet, not an error */
    dy_dir_error = d ? "" : len > ROOT_LEN ? "No folder" : drive_ready(dy_dir[0]) ? "" : dy_dir[0] == 'A' ? "Drive not ready" : "Card not ready";
    if (!d) {
        dy_listrev++;
        return;
    }
    for (int guard = 0; guard < 4096 && n < DY_MAX_FILES; guard++) {
        const uint8_t *de = va_fs_readdir(d);
        if (!de) break;
        uint32_t l = VA_DE_NAMELEN(de);
        if (!l || l >= DY_NAME) continue;
        for (uint32_t i = 0; i < l; i++) e.name[i] = VA_DE_NAME(de)[i];
        e.name[l] = 0;
        if (e.name[0] == '.') continue;
        e.is_dir = 0;
        if (is_syx(e.name)) insert(&e, first, n++);
        else {                                          /* folders have no ".xxx" ending as a rule */
            int dot = l > 4 && e.name[l - 4] == '.';
            if (!dot && nother < 32) bytes(&other[nother++], &e, sizeof e);
        }
    }
    va_fs_closedir(d);
    for (int i = 0; i < nother && n < DY_MAX_FILES; i++) {
        if (!is_folder(other[i].name)) continue;
        other[i].is_dir = 1;
        insert(&other[i], first, n++);
    }
    dy_nentries = n;
    dy_listrev++;
}

/* ---------- requests ---------- */

void dy_request_entry(int entry) { req_entry = entry; serial_entry++; }
void dy_request_dir(const char *dir) { dy_copy(req_dir, dir, DY_PATH); serial_dir++; }
void dy_request_store(int slot) { req_store = slot; dy_store_state = VSR_SAVE_BUSY; serial_store++; }

static void open_entry(int i)
{
    static char path[DY_PATH];
    if (i < 0 || i >= dy_nentries) return;
    const struct dy_entry *e = &dy_entries[i];
    dy_copy(path, dy_dir, DY_PATH);
    if (e->is_dir && e->name[0] == '.' && e->name[1] == '.') {
        int n = dy_len(path) - 1;                       /* the trailing backslash */
        while (n > 0 && path[n - 1] != '\\') n--;
        path[n] = 0;
        dy_copy(dy_dir, path, DY_PATH);
        scan();
        return;
    }
    append(path, e->name, DY_PATH);
    if (e->is_dir) {
        append(path, "\\", DY_PATH);
        dy_copy(dy_dir, path, DY_PATH);
        scan();
    } else {
        load(path);
    }
}

void dy_service(void)
{
    if (serial_dir != done_dir) {
        done_dir = serial_dir;
        dy_copy(dy_dir, req_dir, DY_PATH);
        keep_in_root(dy_dir);
        scan();
    }
    if (serial_entry != done_entry) {
        done_entry = serial_entry;
        open_entry(req_entry);
    }
    if (serial_store != done_store) {
        done_store = serial_store;
        dy_store_state = store(req_store) ? VSR_SAVE_ERROR : VSR_SAVE_OK;
    }
}
