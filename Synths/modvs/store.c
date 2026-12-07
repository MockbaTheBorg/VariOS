/* Mod-VS loader: the wave ROM (VS.bin), the factory bank (PATCH.bin), the patch files of B:\VS\ (.p00), patch
 * decoding and saving. Integer code only (CHLD task through va_service, and the PC tests): no float, no libc, no
 * division by a non-constant, no multi-byte reads through casted pointers into unaligned data.
 *
 * A patch body is 5370 bytes of bit fields, most significant bit first (vsfields.h has their places). The factory
 * bank is 512 bodies after a 48-byte header; a .p00 file is one body after a 32-byte header. Sounds 0..511 are the
 * factory patches, then the files of B:\VS\ in name order. Save writes the current patch, with the effects block of
 * the panel and a new name, as B:\VS\VSnnn.p00: the V-Synth's own format (the unit writes 8.3 names only, so the
 * patch's name is inside the file). */
#define VS_FIELD_TABLES
#include "modvs.h"
#include "fs.h"
#include "remote.h"
#include "ui.h"
#include "tempo.h"

#define ROM_MAGIC       0x31525356u     /* "VSR1" */
#define BANK_SIZE       (VS_BANK_HEAD + VS_FACTORY * VS_BODY)

struct vs_rom vs_rom;
struct vsy_patch vs_cur;
uint8_t vs_cur_body[VS_BODY];
volatile int vs_ready;
volatile uint32_t vs_loads;
volatile uint8_t vs_state;
const char *volatile vs_error = "";
struct vsy_entry vs_files[VS_MAX_FILES];
static char file_names[VS_MAX_FILES][13];
volatile int vs_nfiles, vs_sound = -1;
volatile uint32_t vs_listrev;
volatile uint8_t vs_save_state;
const char *volatile vs_save_msg = "";

static const uint8_t *bank;             /* PATCH.bin */
static int have_rom = -1;
static volatile int want_sound = -1;
static volatile uint32_t want_rev, done_rev;
static volatile uint8_t save_req;
static char save_name[12];
static volatile int save_target = -1;           /* the file saved over, -1 = a new one */
static volatile uint8_t rename_req, delete_req;
static volatile int delete_file = -1;
static uint8_t file_body[VS_P00_HEAD + VS_BODY];

static void copy(void *to, const void *from, uint32_t n) { uint8_t *t = to; const uint8_t *f = from; while (n--) *t++ = *f++; }
static uint32_t le16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t le32(const uint8_t *p) { return le16(p) | le16(p + 2) << 16; }
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static int upper(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
static void fail(const char *why) { vs_error = why; vs_state = VS_ERROR; }

/* ---------- bit fields ---------- */

int32_t vs_getbits(const uint8_t *body, uint32_t bit, int w)
{
    uint32_t v = 0;
    for (int k = 0; k < w; k++, bit++) v = v << 1 | ((body[bit >> 3] >> (7 - (bit & 7))) & 1u);
    return (int32_t)v;
}

void vs_putbits(uint8_t *body, uint32_t bit, int w, uint32_t v)
{
    for (int k = w - 1; k >= 0; k--, bit++) {
        uint8_t m = (uint8_t)(0x80u >> (bit & 7));
        if (v >> k & 1u) body[bit >> 3] |= m;
        else body[bit >> 3] &= (uint8_t)~m;
    }
}

void vs_put_common(uint8_t *body, int f, int32_t v)
{
    const struct vs_fdef *d = &vs_common_f[f];
    if (v < d->lo) v = d->lo;
    if (v > d->hi) v = d->hi;
    vs_putbits(body, d->bit, d->width, (uint32_t)(v + d->bias));
}

static void name_of(const uint8_t *body, char *out)
{
    int i = 0;
    for (; i < 12; i++) {
        int c = vs_getbits(body, 8u + 7u * (uint32_t)i, 7);
        out[i] = c >= 0x20 && c < 0x7F ? (char)c : ' ';
    }
    while (i > 0 && out[i - 1] == ' ') i--;
    out[i] = 0;
}

static int32_t field(const uint8_t *body, const struct vs_fdef *f, int zone)
{
    return vs_getbits(body, f->bit + 8u * f->stride * (uint32_t)zone, f->width) - f->bias;
}

void vs_decode(const uint8_t *body, struct vsy_patch *p)
{
    name_of(body, p->name);
    for (int i = 0; i < VC_N; i++) p->c[i] = field(body, &vs_common_f[i], 0);
    /* zones: 1..16 key ranges; the zone whose top is 127 is the last one used */
    int n = 0;
    while (n < VS_ZONES) {
        int top = p->c[VC_ZONE_1_RANGE_UPPER + n];
        p->zone_top[n++] = (uint8_t)(top < 0 ? 0 : top > 127 ? 127 : top);
        if (top >= 127) break;
    }
    p->zone_top[n - 1] = 127;
    p->nzones = (uint8_t)n;
    for (int z = 0; z < n; z++)
        for (int i = 0; i < VZ_N; i++) p->z[z][i] = field(body, &vs_zone_f[i], z);
}

/* ---------- wave ROM and factory bank ---------- */

static int read_all(int fd, uint8_t *to, uint32_t n)
{
    while (n) {
        int chunk = n > 65536u ? 65536 : (int)n;
        int got = va_fs_read(fd, to, chunk);
        if (got <= 0) return -1;
        va_load_add((uint32_t)got);           /* the "Loading... NN%" of the menu */
        to += got;
        n -= (uint32_t)got;
    }
    return 0;
}

/* VS.bin (vsrom.py) and PATCH.bin: one allocation (the bare runtime gives only one) */
static int load_rom(void)
{
    uint8_t h[64];
    int fd = va_fs_open(VS_ROM_FILE);
    if (fd < 0) { fail("No ROM\\VS\\VS.bin"); return -1; }
    if (va_fs_read(fd, h, 64) != 64 || le32(h) != ROM_MAGIC) { va_fs_close(fd); fail("Bad VS.bin"); return -1; }
    uint32_t nw = le16(h + 4), esize = le16(h + 6), t_at = le32(h + 12), p_at = le32(h + 16), words = le32(h + 20);
    if (nw < 1 || nw > 999 || esize != 48 || t_at != 64 || p_at != t_at + nw * esize || words > 40u * 1024u * 1024u) {
        va_fs_close(fd); fail("Bad VS.bin"); return -1;
    }
    uint32_t tsize = nw * (uint32_t)sizeof(struct vsy_wave);
    uint8_t *mem = va_fw_malloc(tsize + words * 2u + BANK_SIZE + nw * 48u + 64u);
    if (!mem) { va_fs_close(fd); fail("No memory for ROM"); return -1; }
    mem = (uint8_t *)(((uintptr_t)mem + 15u) & ~(uintptr_t)15u);
    vs_state = VS_LOADING;
    struct vsy_wave *w = (struct vsy_wave *)mem;
    int16_t *pcm = (int16_t *)(mem + tsize);
    uint8_t *raw = (uint8_t *)pcm + ((words * 2u + 15u) & ~15u);
    uint8_t *bk = raw + ((nw * 48u + 15u) & ~15u);
    va_load_begin(nw * 48u + words * 2u + BANK_SIZE);   /* the ROM and the patch bank: the menu's percentage */
    if (read_all(fd, raw, nw * 48u) || read_all(fd, (uint8_t *)pcm, words * 2u)) {
        va_fs_close(fd); fail("ROM read error"); return -1;
    }
    va_fs_close(fd);
    for (uint32_t i = 0; i < nw; i++) {
        const uint8_t *e = raw + 48u * i;
        copy(w[i].name, e, 16);
        w[i].name[15] = 0;
        w[i].first = le32(e + 16);
        w[i].len = le32(e + 20);
        w[i].loop_start = le32(e + 24);
        w[i].loop_end = le32(e + 28);
        w[i].tempo = le32(e + 32);
        w[i].period = (uint16_t)le16(e + 36);
        w[i].key = e[38];
        w[i].loop_mode = e[39];
        w[i].loop2_start = le32(e + 40);
        w[i].loop2_end = le32(e + 44);
        /* every reference must stay inside the PCM (with 32 samples past the end): the engine does not check */
        if (!w[i].len || w[i].first + w[i].len + 32u > words || w[i].loop_end >= w[i].len
            || w[i].loop_start > w[i].loop_end) { fail("Bad ROM: waves"); return -1; }
        if (!w[i].tempo) w[i].tempo = 1200000u;
    }
    fd = va_fs_open(VS_BANK_FILE);
    if (fd < 0) { fail("No ROM\\VS\\PATCH.bin"); return -1; }
    int bad = read_all(fd, bk, BANK_SIZE);
    va_fs_close(fd);
    if (bad) { fail("Bad PATCH.bin"); return -1; }
    vs_rom.wave = w;
    vs_rom.pcm = pcm;
    vs_rom.pcm_words = words;
    vs_rom.nwaves = (int)nw;
    bank = bk;
    return 0;
}

/* ---------- the patch files ---------- */

static int is_p00(const char *n, int len)
{
    return len > 4 && n[len - 4] == '.' && upper(n[len - 3]) == 'P' && n[len - 2] == '0' && n[len - 1] == '0';
}

static int before(const char *a, const char *b)
{
    while (*a && upper(*a) == upper(*b)) a++, b++;
    return upper(*a) < upper(*b);
}

static int path_of(char *path, const char *dir, const char *name)
{
    int p = 0;
    while (*dir) path[p++] = *dir++;
    while (*name && p < VS_NAME + 15) path[p++] = *name++;
    path[p] = 0;
    return p;
}

/* a .p00 file into file_body; 0 if it is one */
static int read_p00(const char *name)
{
    char path[VS_NAME + 16];
    path_of(path, VS_USER_DIR, name);
    int fd = va_fs_open(path);
    if (fd < 0) return -1;
    int bad = read_all(fd, file_body, sizeof file_body);
    va_fs_close(fd);
    if (bad || file_body[0] != 0 || file_body[1] != 0x1E || file_body[2] != 'S' || file_body[3] != 'V'
        || file_body[16] != 'P' || file_body[17] != 'A' || file_body[18] != 'T' || be32(file_body + 28) != VS_BODY)
        return -1;
    return 0;
}

static void list_files(void)
{
    int n = 0;
    void *d = va_fs_opendir(VS_USER_DIR);
    if (d) {
        const uint8_t *e;
        while ((e = va_fs_readdir(d)) && n < VS_MAX_FILES) {
            int len = (int)VA_DE_NAMELEN(e);
            const char *name = VA_DE_NAME(e);
            if (len >= VS_NAME || !is_p00(name, len)) continue;
            for (int k = 0; k < len; k++) vs_files[n].file[k] = name[k];
            vs_files[n].file[len] = 0;
            n++;
        }
        va_fs_closedir(d);
    }
    for (int i = 1; i < n; i++)
        for (int j = i; j > 0 && before(vs_files[j].file, vs_files[j - 1].file); j--) {
            struct vsy_entry t = vs_files[j]; vs_files[j] = vs_files[j - 1]; vs_files[j - 1] = t;
        }
    /* the names inside the files (the list shows them) */
    for (int i = 0; i < n; i++) {
        if (read_p00(vs_files[i].file)) { copy(file_names[i], "(bad file)", 11); continue; }
        name_of(file_body + VS_P00_HEAD, file_names[i]);
    }
    vs_nfiles = n;
    vs_listrev++;
}

/* ---------- the sound ---------- */

static char *three(char *o, int n)
{
    int h = 0, t = 0;
    while (n >= 100) { n -= 100; h++; }
    while (n >= 10) { n -= 10; t++; }
    o[0] = (char)('0' + h); o[1] = (char)('0' + t); o[2] = (char)('0' + n);
    return o + 3;
}

/* "001 Da 'V' Code" (factory, as the V-Synth numbers them), "U01 My Patch" (files) */
void vs_sound_name(int s, char *out)
{
    if (s < 0 || s >= vs_nsounds || !bank) { out[0] = 0; return; }
    char *o = out;
    const char *n;
    char tmp[13];
    if (s < VS_FACTORY) {                       /* no number on the LCD: the PC program shows bank:program */
        *o++ = 'P';
        name_of(bank + VS_BANK_HEAD + (uint32_t)s * VS_BODY, tmp);
        n = tmp;
    } else {
        *o++ = 'U';
        n = file_names[s - VS_FACTORY];
    }
    *o++ = ':';
    while (*n) *o++ = *n++;
    *o = 0;
}

void vs_file_name(int f, char *out)
{
    const char *n = f >= 0 && f < vs_nfiles ? file_names[f] : "";
    int i = 0;
    for (; n[i] && i < 12; i++) out[i] = n[i];
    out[i] = 0;
}

static int select_sound(int s)
{
    const uint8_t *body;
    if (s < VS_FACTORY) body = bank + VS_BANK_HEAD + (uint32_t)s * VS_BODY;
    else {
        if (read_p00(vs_files[s - VS_FACTORY].file)) { fail("Bad patch file"); return -1; }
        body = file_body + VS_P00_HEAD;
    }
    vs_ready = 0;                       /* the engine drops its voices and keeps away from vs_cur */
    copy(vs_cur_body, body, VS_BODY);
    vs_decode(vs_cur_body, &vs_cur);
    va_tempo_set(vs_cur.c[VC_PATCH_TEMPO] < 200 ? 1200 : vs_cur.c[VC_PATCH_TEMPO]);     /* BPM x 10 */
    vs_sound = s;
    vs_loads++;
    vs_ready = 1;
    return 0;
}

/* ---------- save ---------- */

void vs_request_save(const char *name12, int file)
{
    copy(save_name, name12, 12);
    save_target = file;
    vs_save_msg = "Saving...";
    vs_save_state = VSR_SAVE_BUSY;
    save_req = 1;
}

static int save_patch(void)
{
    static const uint8_t head[VS_P00_HEAD] = {
        0x00, 0x1E, 'S', 'V', 'D', '0', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        'P', 'A', 'T', 'a', 'K', 'A', 'T', 'E', 0, 0, 0, 0x20, 0, 0, 0x14, 0xFA,
    };
    copy(file_body, head, VS_P00_HEAD);
    uint8_t *b = file_body + VS_P00_HEAD;
    copy(b, vs_cur_body, VS_BODY);
    vs_effects_to_body(b);
    vs_put_common(b, VC_PATCH_TEMPO, va_tempo_setting());
    for (int i = 0; i < 12; i++) {
        int c = save_name[i];
        vs_putbits(b, 8u + 7u * (uint32_t)i, 7, (uint32_t)(c >= 0x20 && c < 0x7F ? c : ' '));
    }
    va_fs_mkdir("B:\\VS");
    char file[VS_NAME], path[VS_NAME + 16];
    /* over a file: the same file name; else the first free VSnnn.p00 */
    for (int k = save_target >= 0 && save_target < vs_nfiles ? 0 : 1; k < 1000; k++) {
        if (k == 0) {
            int i = 0;
            for (; vs_files[save_target].file[i]; i++) file[i] = vs_files[save_target].file[i];
            file[i] = 0;
            goto write;
        }
        char *o = file;
        *o++ = 'V'; *o++ = 'S';
        o = three(o, k);
        *o++ = '.'; *o++ = 'p'; *o++ = '0'; *o++ = '0'; *o = 0;
        int used = 0;
        for (int i = 0; i < vs_nfiles && !used; i++) {
            const char *a = vs_files[i].file, *c = file;
            while (*a && upper(*a) == upper(*c)) a++, c++;
            used = !*a && !*c;
        }
        if (used) continue;
    write:
        path_of(path, VS_USER_DIR, file);
        int fd = va_fs_create(path);
        if (fd < 0) return -1;
        int n = va_fs_write(fd, file_body, (int)sizeof file_body);
        va_fs_close(fd);
        if (n != (int)sizeof file_body) return -1;
        /* the saved patch becomes the current sound, as on the V-Synth */
        list_files();
        for (int i = 0; i < vs_nfiles; i++) {
            const char *a = vs_files[i].file, *c = file;
            while (*a && upper(*a) == upper(*c)) a++, c++;
            if (!*a && !*c) { vs_sound = VS_FACTORY + i; break; }
        }
        copy(vs_cur.name, b, 0);        /* the playing sound keeps its voices: only the name changes */
        name_of(b, vs_cur.name);
        return 0;
    }
    return -1;
}

/* a new name for the current patch: in its file too when it is one of the files */
void vs_request_rename(const char *name12)
{
    copy(save_name, name12, 12);
    for (int i = 0; i < 12; i++) vs_cur.name[i] = name12[i];
    vs_cur.name[12] = 0;
    if (vs_sound >= VS_FACTORY) { vs_save_msg = "Saving..."; vs_save_state = VSR_SAVE_BUSY; rename_req = 1; }
}

void vs_request_delete(int file) { delete_file = file; vs_save_msg = "Deleting..."; delete_req = 1; }

static int rename_file(void)
{
    int f = vs_sound - VS_FACTORY;
    if (f < 0 || f >= vs_nfiles || read_p00(vs_files[f].file)) return -1;
    uint8_t *b = file_body + VS_P00_HEAD;
    for (int i = 0; i < 12; i++) {
        int c = save_name[i];
        vs_putbits(b, 8u + 7u * (uint32_t)i, 7, (uint32_t)(c >= 0x20 && c < 0x7F ? c : ' '));
    }
    char path[VS_NAME + 16];
    path_of(path, VS_USER_DIR, vs_files[f].file);
    int fd = va_fs_create(path);
    if (fd < 0) return -1;
    int n = va_fs_write(fd, file_body, (int)sizeof file_body);
    va_fs_close(fd);
    if (n != (int)sizeof file_body) return -1;
    name_of(b, file_names[f]);
    vs_listrev++;
    return 0;
}

/* the file goes; the sound playing stays (as a factory sound would: it is the next save's) */
static int delete_patch(void)
{
    int f = delete_file;
    if (f < 0 || f >= vs_nfiles) return -1;
    char path[VS_NAME + 16], cur[VS_NAME];
    int cur_file = vs_sound - VS_FACTORY;
    cur[0] = 0;
    if (cur_file >= 0 && cur_file != f) for (int i = 0; i < VS_NAME; i++) cur[i] = vs_files[cur_file].file[i];
    path_of(path, VS_USER_DIR, vs_files[f].file);
    if (va_fs_delete(path) < 0) return -1;
    list_files();
    if (cur_file == f) vs_sound = 0;            /* the list has it no more */
    else if (cur[0])
        for (int i = 0; i < vs_nfiles; i++) {
            const char *a = vs_files[i].file, *c = cur;
            while (*a && upper(*a) == upper(*c)) a++, c++;
            if (!*a && !*c) { vs_sound = VS_FACTORY + i; break; }
        }
    return 0;
}

/* ---------- requests ---------- */

void vs_request_sound(int s) { want_sound = s; want_rev++; }

void vs_service(void)
{
    if (have_rom < 0) {
        have_rom = !load_rom();
        if (have_rom) { list_files(); vs_state = VS_IDLE; }
    }
    if (have_rom <= 0) return;
    if (save_req) {
        save_req = 0;
        int failed = save_patch();
        vs_save_msg = failed ? "Save error" : "Saved";
        if (!save_req) vs_save_state = failed ? VSR_SAVE_ERROR : VSR_SAVE_OK;
        va_ui_title(vs_save_msg);
    }
    if (rename_req) {
        rename_req = 0;
        int failed = rename_file();
        vs_save_msg = failed ? "Save error" : "Saved";
        vs_save_state = failed ? VSR_SAVE_ERROR : VSR_SAVE_OK;
        va_ui_title(vs_save_msg);
    }
    if (delete_req) {
        delete_req = 0;
        vs_save_msg = delete_patch() ? "Delete error" : "Deleted";
        va_ui_title(vs_save_msg);
    }
    if (want_rev == done_rev) return;
    uint32_t rev = want_rev;
    int s = want_sound;
    if (s < 0) s = 0;
    if (s >= vs_nsounds) s = vs_nsounds - 1;
    vs_state = VS_LOADING;
    vs_state = select_sound(s) ? VS_ERROR : VS_OK;
    done_rev = rev;
}

/* a sound is loading or asked for (the menu shows "Loading...", the runtime holds MIDI back) */
int vs_busy(void) { return want_rev != done_rev || vs_state == VS_LOADING; }
