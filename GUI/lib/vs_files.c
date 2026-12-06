#include <stdio.h>
#include <string.h>
#include <glib/gstdio.h>
#include "vs_files.h"
#include "files_proto.h"

#define WAIT_MS     3000                /* most requests */
#define HASH_MS     120000              /* the unit reads the whole file: about 1 MB/s */
#define WRITE_MAX   384                 /* larger SysEx do not reach the unit (PROXY 2 announces 1024) */

struct vs_files {
    void (*send)(void *user, const uint8_t *msg, int n);
    void *user;
    GAsyncQueue *in;
    int seq, max_read, max_write;
    int cap_read, cap_write;            /* what the transport carries */
    volatile gint cancel;
    volatile gint64 done, total;
};

struct reply { int n; uint8_t m[]; };

struct vs_files *vs_files_new(void (*send)(void *user, const uint8_t *msg, int n), void *user)
{
    struct vs_files *f = g_new0(struct vs_files, 1);
    f->send = send;
    f->user = user;
    f->in = g_async_queue_new_full(g_free);
    f->max_read = f->cap_read = VSF_MAX_READ;
    f->max_write = f->cap_write = WRITE_MAX;
    return f;
}

void vs_files_set_limits(struct vs_files *f, int max_read, int max_write)
{
    f->max_read = f->cap_read = MIN(max_read, VSF_USB_MAX);
    f->max_write = f->cap_write = MIN(max_write, VSF_USB_MAX);
}

void vs_files_free(struct vs_files *f)
{
    if (!f) return;
    g_async_queue_unref(f->in);
    g_free(f);
}

void vs_files_input(struct vs_files *f, const uint8_t *m, int n)
{
    if (n < 7 || m[0] != 0xF0 || m[1] != VSF_ID0 || m[2] != VSF_ID1 || !(m[3] & VSF_REPLY)) return;
    struct reply *r = g_malloc(sizeof *r + (size_t)n);
    r->n = n;
    memcpy(r->m, m, (size_t)n);
    g_async_queue_push(f->in, r);
}

void vs_files_cancel(struct vs_files *f, int on) { g_atomic_int_set(&f->cancel, on); }

void vs_files_progress(struct vs_files *f, uint64_t *done, uint64_t *total)
{
    *done = (uint64_t)f->done;
    *total = (uint64_t)f->total;
}

const char *vs_files_error(int r)
{
    switch (r) {
    case 0: return "done";
    case VS_FILES_LOST: return "the unit does not answer";
    case VS_FILES_LOCAL: return "the file on the computer cannot be read or written";
    case VS_FILES_CANCELLED: return "cancelled";
    case VS_FILES_MISMATCH: return "the copy differs from the original";
    case VSF_E_BAD: return "the unit refused the request";
    case VSF_E_BUSY: return "the unit is busy";
    case VSF_E_NOTFOUND: return "not found";
    case VSF_E_IO: return "the unit's drive reported an error (full?)";
    case VSF_E_READONLY: return "the internal drive is read-only here";
    case VSF_E_HANDLE: return "too many open files on the unit";
    case VSF_E_NOMEM: return "the unit is out of memory";
    case VSF_E_UNSUPPORTED: return "the unit's PROXY cannot do this (update it)";
    case VSF_E_EXISTS: return "already there";
    case VSF_E_NOTEMPTY: return "the folder is not empty";
    default: return "unknown error";
    }
}

int vs_files_sample_local(const char *path, uint8_t digest[32], uint32_t *size)
{
    FILE *in = fopen(path, "rb");
    if (!in || fseek(in, 0, SEEK_END)) { if (in) fclose(in); return 0; }
    long end = ftell(in);
    uint32_t n = (uint32_t)end;
    uint8_t le[4] = { (uint8_t)n, (uint8_t)(n >> 8), (uint8_t)(n >> 16), (uint8_t)(n >> 24) };
    GChecksum *c = g_checksum_new(G_CHECKSUM_SHA256);
    g_checksum_update(c, le, 4);
    static __thread uint8_t buf[VSF_SAMPLE];
    long parts[2][2] = { { 0, end <= 2L * VSF_SAMPLE ? end : VSF_SAMPLE }, { end - VSF_SAMPLE, end } };
    int ok = 1;
    for (int i = 0; i < (end <= 2L * VSF_SAMPLE ? 1 : 2) && ok; i++)
        for (long at = parts[i][0]; at < parts[i][1] && ok; ) {
            size_t want = (size_t)MIN((long)sizeof buf, parts[i][1] - at);
            ok = !fseek(in, at, SEEK_SET) && fread(buf, 1, want, in) == want;
            g_checksum_update(c, buf, (gssize)want);
            at += (long)want;
        }
    fclose(in);
    gsize len = 32;
    g_checksum_get_digest(c, digest, &len);
    g_checksum_free(c);
    if (size) *size = n;
    return ok;
}

/* ---------- requests ---------- */

static GByteArray *msg_new(struct vs_files *f, int cmd)
{
    GByteArray *b = g_byte_array_new();
    f->seq = (f->seq + 1) & 0x7F;
    uint8_t h[5] = { 0xF0, VSF_ID0, VSF_ID1, (uint8_t)cmd, (uint8_t)f->seq };
    g_byte_array_append(b, h, 5);
    return b;
}

static void add(GByteArray *b, int v) { uint8_t x = (uint8_t)(v & 0x7F); g_byte_array_append(b, &x, 1); }
static void add14(GByteArray *b, uint32_t v) { add(b, (int)v); add(b, (int)(v >> 7)); }
static void add35(GByteArray *b, uint32_t v) { for (int i = 0; i < 5; i++, v >>= 7) add(b, (int)v); }
static void add_str(GByteArray *b, const char *s) { while (*s) add(b, *s++); add(b, 0); }
static void add_data(GByteArray *b, const uint8_t *p, int n)
{
    while (n > 0) {
        int k = n < 7 ? n : 7, hi = 0;
        for (int i = 0; i < k; i++) hi |= (p[i] >> 7) << i;
        add(b, hi);
        for (int i = 0; i < k; i++) add(b, p[i]);
        p += k;
        n -= k;
    }
}

static uint32_t get14(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 7; }
static uint32_t get35(const uint8_t *p) { uint32_t v = 0; for (int i = 4; i >= 0; i--) v = v << 7 | p[i]; return v; }
static int unpack(const uint8_t *p, int n, uint8_t *out, int max)
{
    int w = 0;
    while (n > 0) {
        int hi = *p++;
        n--;
        int k = n < 7 ? n : 7;
        for (int i = 0; i < k && w < max; i++) out[w++] = (uint8_t)(p[i] | ((hi >> i) & 1) << 7);
        p += k;
        n -= k;
    }
    return w;
}

/* send, wait for its reply: the status (or VS_FILES_*), *reply = payload after the status (g_free) */
static int ask(struct vs_files *f, GByteArray *b, int wait_ms, struct reply **reply)
{
    add(b, 0);
    b->data[b->len - 1] = 0xF7;
    int cmd = b->data[3], seq = b->data[4];
    struct reply *r;
    while ((r = g_async_queue_try_pop(f->in))) g_free(r);          /* late replies of a lost request */
    gint64 end = g_get_monotonic_time() + (gint64)wait_ms * 1000;
    for (int busy = 0;; ) {
        f->send(f->user, b->data, (int)b->len);
        int status = VS_FILES_LOST;
        while ((r = g_async_queue_timeout_pop(f->in, MAX(1, end - g_get_monotonic_time())))) {
            if (r->m[3] == (cmd | VSF_REPLY) && r->m[4] == seq) { status = r->m[5]; break; }
            g_free(r);
        }
        if (status == VSF_E_BUSY && busy++ < 100 && g_get_monotonic_time() < end) {     /* a lost request still runs */
            g_free(r);
            g_usleep(50000);
            continue;
        }
        g_byte_array_free(b, TRUE);
        if (status < 0) return status;
        if (reply) *reply = r;
        else g_free(r);
        return status;
    }
}

static const uint8_t *payload(const struct reply *r, int *n)
{
    *n = r->n - 7;                      /* F0 7D 46 cmd seq status ... F7 */
    return r->m + 6;
}

int vs_files_hello(struct vs_files *f, int *version)
{
    struct reply *r = 0;
    int s = ask(f, msg_new(f, VSF_HELLO), WAIT_MS, &r);
    if (s) { g_free(r); return s; }
    int n;
    const uint8_t *p = payload(r, &n);
    if (n >= 6) {
        if (version) *version = p[0];
        f->max_read = MIN((int)get14(p + 1), f->cap_read);
        f->max_write = MIN((int)get14(p + 3), f->cap_write);
    }
    g_free(r);
    return 0;
}

void vs_files_entries_free(GArray *a)
{
    if (!a) return;
    for (guint i = 0; i < a->len; i++) g_free(g_array_index(a, struct vs_entry, i).name);
    g_array_free(a, TRUE);
}

int vs_files_list(struct vs_files *f, const char *folder, GArray **out)
{
    GArray *a = g_array_new(FALSE, TRUE, sizeof(struct vs_entry));
    uint32_t first = 0, total = 1;
    while (first < total) {
        GByteArray *b = msg_new(f, VSF_LIST);
        add14(b, first);
        add_str(b, folder);
        struct reply *r = 0;
        int s = ask(f, b, WAIT_MS * 5, &r);
        if (s) { g_free(r); vs_files_entries_free(a); return s; }
        int n;
        const uint8_t *p = payload(r, &n), *end = p + n;
        if (n < 5) { g_free(r); vs_files_entries_free(a); return VSF_E_BAD; }
        total = get14(p);
        int count = p[4];
        p += 5;
        int got = 0;                    /* the reply can arrive cut short (the unit's 1024 bytes): go on from what was read */
        for (int i = 0; i < count && p + 7 <= end; i++) {
            struct vs_entry e = { 0 };
            e.dir = p[0] & VSF_DIR;
            e.size = get35(p + 1);
            const uint8_t *name = p + 6, *z = memchr(name, 0, (size_t)(end - name));
            if (!z) break;
            e.name = g_strndup((const char *)name, (gsize)(z - name));
            g_array_append_val(a, e);
            p = z + 1;
            got++;
        }
        g_free(r);
        if (!got) break;
        first += (uint32_t)got;
    }
    *out = a;
    return 0;
}

int vs_files_hash(struct vs_files *f, const char *path, int sample, uint32_t *size, uint8_t digest[32])
{
    GByteArray *b = msg_new(f, VSF_HASH);
    add_str(b, path);
    if (sample) add(b, 1);
    struct reply *r = 0;
    int s = ask(f, b, HASH_MS, &r);
    if (s) { g_free(r); return s; }
    int n;
    const uint8_t *p = payload(r, &n);
    if (n < 5 + 37) { g_free(r); return VSF_E_BAD; }
    if (size) *size = get35(p);
    unpack(p + 5, n - 5, digest, 32);
    g_free(r);
    return 0;
}

static int simple(struct vs_files *f, int cmd, const char *path)
{
    GByteArray *b = msg_new(f, cmd);
    add_str(b, path);
    return ask(f, b, WAIT_MS * 3, 0);
}

int vs_files_delete(struct vs_files *f, const char *path) { return simple(f, VSF_DELETE, path); }
int vs_files_mkdir(struct vs_files *f, const char *path) { return simple(f, VSF_MKDIR, path); }
int vs_files_rmdir(struct vs_files *f, const char *path) { return simple(f, VSF_RMDIR, path); }

int vs_files_internal(struct vs_files *f, int on)
{
    GByteArray *b = msg_new(f, VSF_INTERNAL);
    add(b, on);
    return ask(f, b, WAIT_MS, 0);
}

static int open_file(struct vs_files *f, const char *path, int create, int *handle, uint32_t *size)
{
    GByteArray *b = msg_new(f, VSF_OPEN);
    add(b, create);
    add_str(b, path);
    struct reply *r = 0;
    int s = ask(f, b, WAIT_MS * 3, &r);
    if (s) { g_free(r); return s; }
    int n;
    const uint8_t *p = payload(r, &n);
    if (n < 6) { g_free(r); return VSF_E_BAD; }
    *handle = p[0];
    if (size) *size = get35(p + 1);
    g_free(r);
    return 0;
}

static void close_file(struct vs_files *f, int handle)
{
    GByteArray *b = msg_new(f, VSF_CLOSE);
    add(b, handle);
    ask(f, b, WAIT_MS * 3, 0);
}

static int compare(struct vs_files *f, const char *path, const char *local)
{
    uint8_t mine[32], theirs[32];
    gsize len = 32;
    char *data = 0;
    gsize size = 0;
    if (!g_file_get_contents(local, &data, &size, 0)) return VS_FILES_LOCAL;
    GChecksum *c = g_checksum_new(G_CHECKSUM_SHA256);
    g_checksum_update(c, (const guchar *)data, (gssize)size);
    g_checksum_get_digest(c, mine, &len);
    g_checksum_free(c);
    g_free(data);
    uint32_t n;
    int s = vs_files_hash(f, path, 0, &n, theirs);
    if (s) return s;
    return n == size && !memcmp(mine, theirs, 32) ? 0 : VS_FILES_MISMATCH;
}

int vs_files_get(struct vs_files *f, const char *path, const char *local)
{
    int h;
    uint32_t size;
    int s = open_file(f, path, 0, &h, &size);
    if (s) return s;
    FILE *out = fopen(local, "wb");
    if (!out) { close_file(f, h); return VS_FILES_LOCAL; }
    f->done = 0;
    f->total = size;
    static __thread uint8_t buf[VSF_USB_MAX];
    uint32_t at = 0;
    while (at < size && !s) {
        if (g_atomic_int_get(&f->cancel)) { s = VS_FILES_CANCELLED; break; }
        GByteArray *b = msg_new(f, VSF_READ);
        add(b, h);
        add35(b, at);
        add14(b, (uint32_t)MIN((uint32_t)f->max_read, size - at));
        struct reply *r = 0;
        s = ask(f, b, WAIT_MS, &r);
        if (!s) {
            int n;
            const uint8_t *p = payload(r, &n);
            int k = n > 5 ? unpack(p + 5, n - 5, buf, (int)sizeof buf) : 0;
            if (!k) s = VSF_E_IO;
            else if (fwrite(buf, 1, (size_t)k, out) != (size_t)k) s = VS_FILES_LOCAL;
            at += (uint32_t)k;
            f->done = at;
        }
        g_free(r);
    }
    if (fclose(out) && !s) s = VS_FILES_LOCAL;
    close_file(f, h);
    if (!s) s = compare(f, path, local);
    if (s) g_remove(local);
    return s;
}

int vs_files_put(struct vs_files *f, const char *local, const char *path)
{
    char *data = 0;
    gsize size = 0;
    if (!g_file_get_contents(local, &data, &size, 0)) return VS_FILES_LOCAL;
    int h, s = open_file(f, path, 1, &h, 0);
    if (s) { g_free(data); return s; }
    f->done = 0;
    f->total = (gint64)size;
    for (gsize at = 0; at < size && !s; ) {
        if (g_atomic_int_get(&f->cancel)) { s = VS_FILES_CANCELLED; break; }
        int k = (int)MIN((gsize)f->max_write, size - at);
        GByteArray *b = msg_new(f, VSF_WRITE);
        add(b, h);
        add35(b, (uint32_t)at);
        add_data(b, (const uint8_t *)data + at, k);
        s = ask(f, b, WAIT_MS, 0);
        at += (gsize)k;
        f->done = (gint64)at;
    }
    close_file(f, h);
    if (!s) {                           /* the unit's own reading of what it now holds */
        uint8_t mine[32], theirs[32];
        gsize len = 32;
        GChecksum *c = g_checksum_new(G_CHECKSUM_SHA256);
        g_checksum_update(c, (const guchar *)data, (gssize)size);
        g_checksum_get_digest(c, mine, &len);
        g_checksum_free(c);
        uint32_t n;
        s = vs_files_hash(f, path, 0, &n, theirs);
        if (!s && (n != size || memcmp(mine, theirs, 32))) s = VS_FILES_MISMATCH;
    }
    if (s == VS_FILES_CANCELLED || s == VS_FILES_MISMATCH) vs_files_delete(f, path);    /* no half files */
    g_free(data);
    return s;
}
