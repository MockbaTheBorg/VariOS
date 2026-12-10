/* File service (protocol: files_proto.h): the PC lists, hashes, reads, writes and deletes files on the unit's
 * drives. Integer code only.
 *
 * On the unit (VA_BARE): call va_files_midi() from instrument_midi() for SysEx (msg[0] == 1) and va_files_service()
 * from va_service(). instrument_midi only takes the request; the file work runs in va_service (card files are for
 * task context only, sdk/fs.h) and the reply leaves through va_tx_status. The USB bulk transport: bare/usbfiles.c.
 * On the PC (VA_HOST, tests and simulators): va_files_handle() does one request at once. */
#include <stdint.h>
#include "fs.h"
#include "files_proto.h"

/* ---------- SHA-256 ---------- */

struct sha { uint32_t h[8], n; uint8_t buf[64]; uint32_t total_lo, total_hi; };

static const uint32_t K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2 };

#define ROR(x, n) ((x) >> (n) | (x) << (32 - (n)))

static void sha_block(struct sha *s, const uint8_t *p)
{
    uint32_t w[64], a, b, c, d, e, f, g, h;
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[4 * i] << 24 | p[4 * i + 1] << 16 | p[4 * i + 2] << 8 | p[4 * i + 3];
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = ROR(w[i - 15], 7) ^ ROR(w[i - 15], 18) ^ w[i - 15] >> 3;
        uint32_t s1 = ROR(w[i - 2], 17) ^ ROR(w[i - 2], 19) ^ w[i - 2] >> 10;
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    a = s->h[0]; b = s->h[1]; c = s->h[2]; d = s->h[3]; e = s->h[4]; f = s->h[5]; g = s->h[6]; h = s->h[7];
    for (int i = 0; i < 64; i++) {
        uint32_t t1 = h + (ROR(e, 6) ^ ROR(e, 11) ^ ROR(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
        uint32_t t2 = (ROR(a, 2) ^ ROR(a, 13) ^ ROR(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    s->h[0] += a; s->h[1] += b; s->h[2] += c; s->h[3] += d; s->h[4] += e; s->h[5] += f; s->h[6] += g; s->h[7] += h;
}

static void sha_init(struct sha *s)
{
    static const uint32_t h0[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c,
                                    0x1f83d9ab, 0x5be0cd19 };
    for (int i = 0; i < 8; i++) s->h[i] = h0[i];
    s->n = 0;
    s->total_lo = s->total_hi = 0;
}

static void sha_add(struct sha *s, const uint8_t *p, uint32_t n)
{
    uint32_t lo = s->total_lo + n;
    if (lo < s->total_lo) s->total_hi++;
    s->total_lo = lo;
    while (n) {
        if (!s->n && n >= 64) { sha_block(s, p); p += 64; n -= 64; continue; }
        s->buf[s->n++] = *p++;
        n--;
        if (s->n == 64) { sha_block(s, s->buf); s->n = 0; }
    }
}

static void sha_end(struct sha *s, uint8_t out[32])
{
    uint32_t hi = s->total_hi << 3 | s->total_lo >> 29, lo = s->total_lo << 3;
    uint8_t pad = 0x80, z = 0, len[8];
    sha_add(s, &pad, 1);
    while (s->n != 56) sha_add(s, &z, 1);
    for (int i = 0; i < 4; i++) { len[i] = (uint8_t)(hi >> (24 - 8 * i)); len[4 + i] = (uint8_t)(lo >> (24 - 8 * i)); }
    sha_add(s, len, 8);
    for (int i = 0; i < 32; i++) out[i] = (uint8_t)(s->h[i / 4] >> (24 - 8 * (i % 4)));
}

/* ---------- requests ---------- */

#define LIST_MAX    512
#define POOL_SIZE   32768
#define IO_SIZE     16384

static struct entry { uint32_t size; uint16_t name; uint8_t dir; } *list;
static char *pool, *io;
static int nlist, pool_used;
static char list_folder[256];
static int fds[VSF_HANDLES] = { -1, -1, -1, -1 };
static uint32_t wpos[VSF_HANDLES];

/* what the instrument may show: the last request, its status and file or folder name, bytes read and written */
uint8_t va_files_last_cmd, va_files_last_status;
char va_files_last_name[14];
uint32_t va_files_bytes;

static uint8_t *out_p, *out_end;
static uint32_t max_read = VSF_MAX_READ, max_write = VSF_MAX_WRITE;   /* per transport: va_files_handle_big */
static int reply_max = VSF_MAX_REPLY;
static void put(int b) { if (out_p < out_end) *out_p++ = (uint8_t)(b & 0x7F); }
static void put14(uint32_t v) { put((int)v); put((int)(v >> 7)); }
static void put35(uint32_t v) { for (int i = 0; i < 5; i++, v >>= 7) put((int)v); }
static void put_str(const char *s) { while (*s) put(*s++); put(0); }
static void put_data(const uint8_t *p, uint32_t n)
{
    while (n) {
        uint32_t k = n < 7 ? n : 7;
        int hi = 0;
        for (uint32_t i = 0; i < k; i++) hi |= (p[i] >> 7) << i;
        put(hi);
        for (uint32_t i = 0; i < k; i++) put(p[i]);
        p += k;
        n -= k;
    }
}

static uint32_t get14(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 7; }
static uint32_t get35(const uint8_t *p) { uint32_t v = 0; for (int i = 4; i >= 0; i--) v = v << 7 | p[i]; return v; }
static int str_len(const uint8_t *p, int n) { int k = 0; while (k < n && p[k]) k++; return k < n ? k : -1; }
#ifdef VA_BARE
int nand_present(void) __attribute__((weak));   /* the runtime's flash driver (nand.c) */
static int flash_there(void) { return nand_present && nand_present(); }
#endif
static int internal_writable;               /* INTERNAL 1: drive A: may be written until the next boot */
static int read_only(const char *path) { return (path[0] | 32) == 'a' && !internal_writable; }

static int setup(void)
{
    if (list) return 1;
    char *m = va_fw_malloc(sizeof *list * LIST_MAX + POOL_SIZE + IO_SIZE);   /* one block: the bare runtime gives one */
    if (!m) return 0;
    list = (struct entry *)(void *)m;
    pool = m + sizeof *list * LIST_MAX;
    io = pool + POOL_SIZE;
    return 1;
}

static int file_size(const char *path)
{
    int fd = va_fs_open(path);
    if (fd < 0) return -1;
    int n = va_fs_seek(fd, 0, VA_SEEK_END);
    va_fs_close(fd);
    return n;
}

static void copy_join(char *out, int size, const char *a, const char *b)
{
    int k = 0;
    while (*a && k < size - 1) out[k++] = *a++;
    while (*b && k < size - 1) out[k++] = *b++;
    out[k] = 0;
}

/* the folder into list[]: folders first, then files, each by name as the firmware gives them */
static int scan(const char *folder)
{
    static char path[512];
    nlist = pool_used = 0;
    void *d = va_fs_opendir(folder);
    if (!d) return 0;
    for (int guard = 0; guard < 4096 && nlist < LIST_MAX; guard++) {
        const uint8_t *e = va_fs_readdir(d);
        if (!e) break;
        uint32_t n = VA_DE_NAMELEN(e);
        const char *name = VA_DE_NAME(e);
        if (!n || n > 255 || pool_used + (int)n + 1 > POOL_SIZE) continue;
        if ((n == 1 && name[0] == '.') || (n == 2 && name[0] == '.' && name[1] == '.')) continue;
        list[nlist].name = (uint16_t)pool_used;
        for (uint32_t i = 0; i < n; i++) pool[pool_used++] = name[i];
        pool[pool_used++] = 0;
        nlist++;
    }
    va_fs_closedir(d);
    for (int i = 0; i < nlist; i++) {           /* the entry carries no attributes: ask for each */
        copy_join(path, sizeof path, folder, pool + list[i].name);
        int k = 0;
        while (path[k]) k++;
        if (k < (int)sizeof path - 2) { path[k] = '\\'; path[k + 1] = 0; }
        void *sub = va_fs_opendir(path);
        list[i].dir = sub != 0;
        if (sub) va_fs_closedir(sub);
        if (k < (int)sizeof path - 2) path[k] = 0;
        int sz = list[i].dir ? 0 : file_size(path);
        list[i].size = sz < 0 ? 0 : (uint32_t)sz;
        if (!list[i].dir && sz < 0) list[i].dir = 2;    /* opens neither way: the volume label */
    }
    int w = 0;                                  /* drop the volume label, folders first */
    for (int pass = 1; pass >= 0; pass--)
        for (int i = 0; i < nlist; i++)
            if (list[i].dir == pass) {
                struct entry t = list[i];
                for (int j = i; j > w; j--) list[j] = list[j - 1];
                list[w++] = t;
            }
    nlist = w;
    copy_join(list_folder, sizeof list_folder, folder, "");
    return 1;
}

static int do_list(const uint8_t *a, int n)
{
    if (n < 3) return VSF_E_BAD;
    uint32_t first = get14(a);
    int len = str_len(a + 2, n - 2);
    if (len < 1 || len > 250) return VSF_E_BAD;
    const char *folder = (const char *)a + 2;
    int same = 1;
    for (int i = 0; i <= len; i++) if (list_folder[i] != folder[i]) same = 0;
    if ((first == 0 || !same) && !scan(folder)) return VSF_E_NOTFOUND;
    put(VSF_OK);
    put14((uint32_t)nlist);
    put14(first);
    uint8_t *count_at = out_p;
    put(0);
    int count = 0;
    for (uint32_t i = first; (int)i < nlist && count < 127; i++) {
        const char *name = pool + list[i].name;
        int k = 0;
        while (name[k]) k++;
        if (out_p + 1 + 5 + k + 1 + 2 > out_end) break;
        put(list[i].dir ? VSF_DIR : 0);
        put35(list[i].size);
        put_str(name);
        count++;
    }
    *count_at = (uint8_t)count;
    return -1;                                  /* reply written */
}

/* the bytes from..to of an open file into the hash */
static uint32_t hash_range(struct sha *s, int fd, uint32_t from, uint32_t to)
{
    uint32_t got = 0;
    if (va_fs_seek(fd, (int)from, VA_SEEK_SET) != (int)from) return 0;
    while (from + got < to) {
        uint32_t want = to - from - got < IO_SIZE ? to - from - got : IO_SIZE;
        int k = va_fs_read(fd, io, (int)want);
        if (k <= 0) break;
        sha_add(s, (const uint8_t *)io, (uint32_t)k);
        got += (uint32_t)k;
    }
    return got;
}

static int do_hash(const uint8_t *a, int n)
{
    int len = str_len(a, n);
    if (len < 1) return VSF_E_BAD;
    int sample = len + 1 < n && a[len + 1] == 1;
    int fd = va_fs_open((const char *)a);
    if (fd < 0) return VSF_E_NOTFOUND;
    int end = va_fs_seek(fd, 0, VA_SEEK_END);
    if (end < 0) { va_fs_close(fd); return VSF_E_IO; }
    static struct sha s;
    sha_init(&s);
    uint32_t size = (uint32_t)end;
    if (sample) {                               /* the size, then the first and last VSF_SAMPLE bytes */
        uint8_t le[4] = { (uint8_t)size, (uint8_t)(size >> 8), (uint8_t)(size >> 16), (uint8_t)(size >> 24) };
        sha_add(&s, le, 4);
        if (size <= 2 * VSF_SAMPLE) hash_range(&s, fd, 0, size);
        else { hash_range(&s, fd, 0, VSF_SAMPLE); hash_range(&s, fd, size - VSF_SAMPLE, size); }
    } else size = hash_range(&s, fd, 0, size);
    va_fs_close(fd);
    uint8_t digest[32];
    sha_end(&s, digest);
    put(VSF_OK);
    put35(size);
    put_data(digest, 32);
    return -1;
}

static int do_open(const uint8_t *a, int n)
{
    if (n < 2 || str_len(a + 1, n - 1) < 1) return VSF_E_BAD;
    const char *path = (const char *)a + 1;
    int h = 0;
    while (h < VSF_HANDLES && fds[h] >= 0) h++;
    if (h == VSF_HANDLES) return VSF_E_HANDLE;
    int fd, size = 0;
    if (a[0] == 1) {
        if (read_only(path)) return VSF_E_READONLY;
        fd = va_fs_create(path);
        if (fd < 0) return VSF_E_IO;
    } else {
        fd = va_fs_open(path);
        if (fd < 0) return VSF_E_NOTFOUND;
        size = va_fs_seek(fd, 0, VA_SEEK_END);
        if (size < 0 || va_fs_seek(fd, 0, VA_SEEK_SET) != 0) { va_fs_close(fd); return VSF_E_IO; }
    }
    fds[h] = fd;
    wpos[h] = 0;
    put(VSF_OK);
    put(h);
    put35((uint32_t)size);
    return -1;
}

static int do_read(const uint8_t *a, int n)
{
    if (n < 8 || a[0] >= VSF_HANDLES || fds[a[0]] < 0) return n < 8 ? VSF_E_BAD : VSF_E_HANDLE;
    int fd = fds[a[0]];
    uint32_t off = get35(a + 1), count = get14(a + 6);
    if (count > max_read) count = max_read;
    if (va_fs_seek(fd, (int)off, VA_SEEK_SET) != (int)off) return VSF_E_IO;
    int k = va_fs_read(fd, io, (int)count);
    if (k < 0) return VSF_E_IO;
    va_files_bytes += (uint32_t)k;
    put(VSF_OK);
    put35(off);
    put_data((const uint8_t *)io, (uint32_t)k);
    return -1;
}

static int do_write(const uint8_t *a, int n)
{
    if (n < 6 || a[0] >= VSF_HANDLES || fds[a[0]] < 0) return n < 6 ? VSF_E_BAD : VSF_E_HANDLE;
    int h = a[0];
    uint32_t off = get35(a + 1);
    if (off != wpos[h]) return VSF_E_BAD;
    const uint8_t *p = a + 6;
    int m = n - 6, w = 0;
    while (m > 0 && w < (int)max_write) {          /* unpack */
        int hi = *p++, k = --m < 7 ? m : 7;
        for (int i = 0; i < k; i++) io[w++] = (char)(p[i] | ((hi >> i) & 1) << 7);
        p += k;
        m -= k;
    }
    int k = va_fs_write(fds[h], io, w);
    if (k != w) return VSF_E_IO;
    wpos[h] += (uint32_t)w;
    va_files_bytes += (uint32_t)w;
    put(VSF_OK);
    put14((uint32_t)w);
    return -1;
}

static int do_close(const uint8_t *a, int n)
{
    if (n < 1 || a[0] >= VSF_HANDLES || fds[a[0]] < 0) return VSF_E_HANDLE;
    int r = va_fs_close(fds[a[0]]);
    fds[a[0]] = -1;
    list_folder[0] = 0;                         /* a size may have changed */
    return r < 0 ? VSF_E_IO : VSF_OK;
}

static int do_delete(const uint8_t *a, int n)
{
    if (str_len(a, n) < 1) return VSF_E_BAD;
    const char *path = (const char *)a;
    if (read_only(path)) return VSF_E_READONLY;
    va_fs_delete(path);
    list_folder[0] = 0;
    int fd = va_fs_open(path);
    if (fd >= 0) { va_fs_close(fd); return VSF_E_IO; }
    return VSF_OK;
}

static int do_folder(const uint8_t *a, int n, int make)
{
    if (str_len(a, n) < 1) return VSF_E_BAD;
    const char *path = (const char *)a;
    if (read_only(path)) return VSF_E_READONLY;
    list_folder[0] = 0;
    int r = make ? va_fs_mkdir(path) : va_fs_rmdir(path);
    return r >= 0 ? VSF_OK : r == -66 ? VSF_E_EXISTS : r == -57 ? VSF_E_NOTEMPTY : r == -60 ? VSF_E_NOTFOUND : VSF_E_IO;
}

/* the instrument's LCD, if it lets the PC see it: fills rows, returns 1 */
int va_files_lcd(char rows[2][16]) __attribute__((weak));

int va_files_handle(const uint8_t *in, int n, uint8_t *out)
{
    if (n < 6 || in[0] != 0xF0 || in[1] != VSF_ID0 || in[2] != VSF_ID1 || in[n - 1] != 0xF7) return 0;
    int cmd = in[3], seq = in[4];
    out_p = out;
    out_end = out + reply_max - 1;
    *out_p++ = 0xF0; *out_p++ = VSF_ID0; *out_p++ = VSF_ID1;
    put(cmd | VSF_REPLY);
    put(seq);
    uint8_t *status_at = out_p;
    const uint8_t *a = in + 5;
    int m = n - 6, r;
    if (cmd != VSF_HELLO && cmd != VSF_LCD) {       /* the PC polls these: not worth showing */
        const uint8_t *path = cmd == VSF_LIST ? a + 2 : cmd == VSF_OPEN ? a + 1 : cmd == VSF_HASH || cmd == VSF_DELETE ||
                              cmd == VSF_MKDIR || cmd == VSF_RMDIR ? a : 0;
        va_files_last_cmd = (uint8_t)cmd;
        if (path && m > 2) {                        /* its last name, "X:\A\B\" shows "B" */
            int e = 0, b = 0, i = 0;
            for (; i < m - (int)(path - a) && path[i]; i++) if (path[i] != '\\') e = i + 1;
            for (i = 0; i < e; i++) if (path[i] == '\\') b = i + 1;
            int k = 0;
            for (i = b; i < e && k < (int)sizeof va_files_last_name - 1; i++) va_files_last_name[k++] = (char)path[i];
            va_files_last_name[k] = 0;
        }
    }
    if (!setup()) r = VSF_E_NOMEM;
#ifdef VA_BARE
    /* drive A: (the internal flash) through the runtime's flash driver (nand.c), when the chip answers */
    else if (!flash_there() && cmd == VSF_INTERNAL) r = VSF_E_UNSUPPORTED;
    else if (!flash_there() && cmd != VSF_HELLO && cmd != VSF_LCD && cmd != VSF_READ && cmd != VSF_WRITE &&
             cmd != VSF_CLOSE && m > 2 && (a[cmd == VSF_LIST ? 2 : cmd == VSF_OPEN ? 1 : 0] | 32) == 'a') r = VSF_E_NOTFOUND;
#endif
    else switch (cmd) {
    case VSF_HELLO:
        put(VSF_OK); put(VSF_VERSION); put14(max_read); put14(max_write); put(VSF_F_MKDIR);
        r = -1;
        break;
    case VSF_LIST: r = do_list(a, m); break;
    case VSF_HASH: r = do_hash(a, m); break;
    case VSF_OPEN: r = do_open(a, m); break;
    case VSF_READ: r = do_read(a, m); break;
    case VSF_WRITE: r = do_write(a, m); break;
    case VSF_CLOSE: r = do_close(a, m); break;
    case VSF_DELETE: r = do_delete(a, m); break;
    case VSF_MKDIR: r = do_folder(a, m, 1); break;
    case VSF_RMDIR: r = do_folder(a, m, 0); break;
    case VSF_INTERNAL: if (m < 1) { r = VSF_E_BAD; break; } internal_writable = a[0] == 1; r = VSF_OK; break;
    case VSF_LCD: {
        char rows[2][16];
        if (!va_files_lcd || !va_files_lcd(rows)) { r = VSF_E_UNSUPPORTED; break; }
        put(VSF_OK);
        for (int i = 0; i < 32; i++) put(rows[i / 16][i % 16]);
        r = -1;
        break;
    }
    default: r = VSF_E_BAD;
    }
    if (r >= 0) { out_p = status_at; put(r); }
    if (cmd != VSF_HELLO && cmd != VSF_LCD) va_files_last_status = (uint8_t)(r >= 0 ? r : VSF_OK);
    *out_p++ = 0xF7;
    return (int)(out_p - out);
}

/* the same with the limits of the USB bulk transport (sdk/usbdev.c): VSF_USB_MAX bytes of file data, out holds size */
int va_files_handle_big(const uint8_t *in, int n, uint8_t *out, int size)
{
    max_read = max_write = VSF_USB_MAX;
    reply_max = size;
    int k = va_files_handle(in, n, out);
    max_read = VSF_MAX_READ;
    max_write = VSF_MAX_WRITE;
    reply_max = VSF_MAX_REPLY;
    return k;
}


#ifdef VA_BARE
/* ---------- on the unit (bare runtime): instrument_midi takes, va_service does ---------- */
#include "varios.h"

static struct { uint32_t len; uint8_t data[VSF_MAX_REQUEST]; } req;
static struct { uint32_t len; uint8_t data[VSF_MAX_REPLY]; } reply;
static struct { uint32_t len; uint8_t data[8]; } busy;
static volatile uint32_t req_ready;
uint32_t va_files_count;

static void send_now(void *msg)
{
    va_tx_midi.cable = 0;
    va_tx_midi.sysex = (struct va_sysex *)msg;
    va_tx_midi.pending = 1;
}

int va_files_midi(const uint8_t *msg)
{
    if (msg[0] != 0x01 || !va_midi_ext) return 0;
    const struct va_sysex *s = (const struct va_sysex *)(uintptr_t)va_midi_ext;
    uint32_t n = s->len;
    if (n < 6 || s->data[0] != 0xF0 || s->data[1] != VSF_ID0 || s->data[2] != VSF_ID1) return 0;
    va_midi_consume = 1;
    if (s->data[3] == VSF_LCD && n == 6) {      /* the screen: at once, not counted as file work */
        static struct { uint32_t len; uint8_t data[6 + 32 + 1]; } lcd;
        char rows[2][16];
        uint8_t *b = lcd.data;
        b[0] = 0xF0; b[1] = VSF_ID0; b[2] = VSF_ID1; b[3] = VSF_LCD | VSF_REPLY; b[4] = s->data[4] & 0x7F;
        int ok = va_files_lcd && va_files_lcd(rows);
        b[5] = ok ? VSF_OK : VSF_E_UNSUPPORTED;
        int k = 6;
        for (int i = 0; ok && i < 32; i++) b[k++] = (uint8_t)(rows[i / 16][i % 16] & 0x7F);
        b[k++] = 0xF7;
        lcd.len = (uint32_t)k;
        send_now(&lcd);
        return 1;
    }
    if (req_ready || n > sizeof req.data) {     /* one at a time */
        uint8_t *b = busy.data;
        b[0] = 0xF0; b[1] = VSF_ID0; b[2] = VSF_ID1; b[3] = (uint8_t)((s->data[3] | VSF_REPLY) & 0x7F);
        b[4] = s->data[4] & 0x7F; b[5] = req_ready ? VSF_E_BUSY : VSF_E_BAD; b[6] = 0xF7;
        busy.len = 7;
        send_now(&busy);
        return 1;
    }
    for (uint32_t i = 0; i < n; i++) req.data[i] = s->data[i];
    req.len = n;
    req_ready = 1;
    va_service_wake = 1;
    return 1;
}

void va_files_service(void)
{
    if (!req_ready || va_tx_status.pending) return;
    int k = va_files_handle(req.data, (int)req.len, reply.data);
    if (k) {
        reply.len = (uint32_t)k;
        va_tx_status.cable = 0;
        va_tx_status.sysex = (struct va_sysex *)(void *)&reply;
        va_tx_status.pending = 1;               /* the runtime sends it from its main loop */
    }
    va_files_count++;
    req_ready = 0;
}
#endif
