/* See settings.h. */
#include "settings.h"
#include "fs.h"

/* the tempo settings (tempo.c), kept in every synth's file that uses tempo; weak: synths without tempo.c */
int va_tempo_record(uint8_t out[3]) __attribute__((weak));
void va_tempo_load(const uint8_t *p, int n) __attribute__((weak));
/* the open user bank (patch.c), kept in every synth's file that has patches; weak: synths without patch.c */
int va_patch_settings(char *out, int max) __attribute__((weak));
void va_patch_settings_load(const char *name) __attribute__((weak));
int va_patch_bank_rev(void) __attribute__((weak));

#define SIZE 2048                       /* the whole file: header, records, end tag */
#define HEAD 8                          /* "VSET", format, 0, u16 length */
#define FORMAT 1

static uint8_t buf[SIZE];
static int len;                         /* bytes in buf (writing: so far; read: the file) */
static uint8_t ok;                      /* writing: everything fitted */
static const char *last_path;

static void put16(uint8_t *p, int v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static int get16(const uint8_t *p) { return p[0] | p[1] << 8; }

void va_settings_begin(void)
{
    buf[0] = 'V'; buf[1] = 'S'; buf[2] = 'E'; buf[3] = 'T'; buf[4] = FORMAT; buf[5] = 0;
    len = HEAD;
    ok = 1;
}

/* a record's header; its data follows at the returned offset, -1 = no room */
static int record(int tag, int n)
{
    if (len + 3 + n + 1 > SIZE) { ok = 0; return -1; }
    buf[len] = (uint8_t)tag;
    put16(buf + len + 1, n);
    len += 3 + n;
    return len - n;
}

void va_settings_put(int tag, const void *data, int n)
{
    const int at = record(tag, n);
    if (at >= 0) for (int i = 0; i < n; i++) buf[at + i] = ((const uint8_t *)data)[i];
}

void va_settings_put8(int tag, int v) { const uint8_t b = (uint8_t)v; va_settings_put(tag, &b, 1); }

void va_settings_put16(int tag, int v)
{
    uint8_t b[2];
    put16(b, v);
    va_settings_put(tag, b, 2);
}

void va_settings_put_text(int tag, const char *s)
{
    int n = 0;
    while (s[n] && n < 255) n++;
    va_settings_put(tag, s, n);
}

/* the parameter's controller id; by index when it has none or an earlier one of the range has the same */
static int id_of(const struct va_param *p, int from, int i)
{
    if (!p[i].cc) return 0xF000 | i;
    for (int k = from; k < i; k++) if (p[k].cc == p[i].cc) return 0xF000 | i;
    return p[i].cc;
}

void va_settings_put_params(const struct va_param *p, const volatile uint8_t *v, int from, int to)
{
    const int at = record(VA_SET_PARAMS, 3 * (to - from));
    if (at < 0) return;
    for (int i = from; i < to; i++) {
        put16(buf + at + 3 * (i - from), id_of(p, from, i));
        buf[at + 3 * (i - from) + 2] = v[i];
    }
}

int va_settings_write(const char *path)
{
    last_path = path;
    uint8_t t[3];
    if (va_tempo_record && va_tempo_record(t)) va_settings_put(VA_SET_TEMPO, t, 3);
    char bank[65];
    if (va_patch_settings && va_patch_settings(bank, 64) >= 0) va_settings_put_text(VA_SET_USER_BANK, bank);
    if (!ok) return -1;
    buf[len++] = VA_SET_END;
    put16(buf + 6, len);
    const int fd = va_fs_create(path);
    if (fd < 0) return -1;
    int good = va_fs_write(fd, buf, len) == len;
    if (va_fs_close(fd) < 0) good = 0;
    return good ? 0 : -1;
}

int va_settings_read(const char *path)
{
    last_path = path;
    len = 0;
    const int fd = va_fs_open(path);
    if (fd < 0) return -1;
    const int got = va_fs_read(fd, buf, SIZE);
    va_fs_close(fd);
    if (got < HEAD + 1 || buf[0] != 'V' || buf[1] != 'S' || buf[2] != 'E' || buf[3] != 'T' || buf[4] != FORMAT ||
        get16(buf + 6) != got)
        return -1;
    len = got;
    if (va_tempo_load) {
        uint8_t t[3];
        const int n = va_settings_get(VA_SET_TEMPO, t, 3);
        if (n >= 3) va_tempo_load(t, n);
    }
    if (va_patch_settings_load) {
        char bank[65];
        va_patch_settings_load(va_settings_get_text(VA_SET_USER_BANK, bank, 65) < 0 ? 0 : bank);
    }
    return 0;
}

/* the offset of the tag's data (its length in *n), -1 = none; with several records of a tag, the first */
static int find(int tag, int *n)
{
    for (int at = HEAD; at + 3 <= len && buf[at] != VA_SET_END;) {
        const int k = get16(buf + at + 1);
        if (at + 3 + k > len) return -1;
        if (buf[at] == tag) { *n = k; return at + 3; }
        at += 3 + k;
    }
    return -1;
}

int va_settings_get(int tag, void *out, int max)
{
    int n;
    const int at = find(tag, &n);
    if (at < 0) return -1;
    for (int i = 0; i < n && i < max; i++) ((uint8_t *)out)[i] = buf[at + i];
    return n;
}

int va_settings_get8(int tag, int def)
{
    int n;
    const int at = find(tag, &n);
    return at >= 0 && n >= 1 ? buf[at] : def;
}

int va_settings_get16(int tag, int index, int def)
{
    int n;
    const int at = find(tag, &n);
    return at >= 0 && n >= 2 * index + 2 ? get16(buf + at + 2 * index) : def;
}

int va_settings_get_text(int tag, char *out, int max)
{
    if (max < 1) return -1;
    const int n = va_settings_get(tag, out, max - 1);
    out[n < 0 ? 0 : n < max - 1 ? n : max - 1] = 0;
    return n;
}

void va_settings_get_params(const struct va_param *p, volatile uint8_t *v, int from, int to)
{
    int n;
    const int at = find(VA_SET_PARAMS, &n);
    if (at < 0) return;
    for (int k = 0; k + 3 <= n; k += 3) {
        const int id = get16(buf + at + k);
        for (int i = from; i < to; i++)
            if (id_of(p, from, i) == id) {
                const int max = va_param_max(&p[i]), x = buf[at + k + 2];
                v[i] = (uint8_t)(x > max ? max : x);
                break;
            }
    }
}

#define DUE 32
static uint8_t written[DUE + 4], before[DUE + 4], known;

int va_settings_due(const void *state, int n)
{
    uint8_t b[DUE + 4];                         /* the synth's state, then the tempo settings and the user bank */
    if (n > DUE) n = DUE;
    for (int i = 0; i < n; i++) b[i] = ((const uint8_t *)state)[i];
    if (va_tempo_record && va_tempo_record(b + n)) n += 3;
    if (va_patch_bank_rev) b[n++] = (uint8_t)va_patch_bank_rev();
    if (!known) {                               /* the first call: the state as loaded */
        for (int i = 0; i < n; i++) written[i] = before[i] = b[i];
        known = 1;
        return 0;
    }
    int same_before = 1, same_written = 1;
    for (int i = 0; i < n; i++) {
        same_before &= b[i] == before[i];
        same_written &= b[i] == written[i];
        before[i] = b[i];
    }
    if (same_written || !same_before) return 0;
    for (int i = 0; i < n; i++) written[i] = b[i];
    return 1;
}

void va_settings_erase(void)
{
    if (last_path) va_fs_delete(last_path);
}
