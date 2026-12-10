#include "fat.h"
#include "ata.h"
#include "nand.h"

/* ---- volumes: A: the internal flash (nand.h), B: the PC card ---- */
struct vol {
    uint8_t ready, fat32;
    uint32_t part, fat_lba, root_lba, data_lba, root_cluster, clusters, spc, root_entries;
    uint8_t sec[512];                       /* the sector cache of the FAT and the directories */
    uint32_t sec_lba;
    uint8_t sec_fat_dirty;                  /* sec is a sector of the first FAT, changed: written to every FAT copy later (fat_sync) */
    uint32_t nfats, fat_size, alloc_hint;
};
static struct vol vols[2] = { { .sec_lba = 0xFFFFFFFFu, .alloc_hint = 2 }, { .sec_lba = 0xFFFFFFFFu, .alloc_hint = 2 } };
static struct vol *V = &vols[1];
#define FLASH (V == &vols[0])
#define ready (V->ready)
#define fat32 (V->fat32)
#define part (V->part)
#define fat_lba (V->fat_lba)
#define root_lba (V->root_lba)
#define data_lba (V->data_lba)
#define root_cluster (V->root_cluster)
#define clusters (V->clusters)
#define spc (V->spc)
#define root_entries (V->root_entries)
#define sec (V->sec)
#define sec_lba (V->sec_lba)
#define sec_fat_dirty (V->sec_fat_dirty)
#define nfats (V->nfats)
#define fat_size (V->fat_size)
#define alloc_hint (V->alloc_hint)

/* the volume of a path: "A:..." the flash, anything else the card */
static void pick(const char *path) { V = &vols[(path[0] | 32) == 'a' && path[1] == ':' ? 0 : 1]; }

static int dev_read_many(uint32_t lba, uint8_t *buf, unsigned n) { return FLASH ? nand_read_many(lba, buf, n) : ata_read_many(lba, buf, n); }
static int dev_write_many(uint32_t lba, const uint8_t *buf, unsigned n) { return FLASH ? nand_write_many(lba, buf, n) : ata_write_many(lba, buf, n); }
static int dev_read(uint32_t lba, uint8_t *buf) { return FLASH ? nand_read_many(lba, buf, 1) : ata_read(lba, buf); }
static int dev_write(uint32_t lba, const uint8_t *buf) { return FLASH ? nand_write_many(lba, buf, 1) : ata_write(lba, buf); }

static uint32_t le16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t le32(const uint8_t *p) { return le16(p) | le16(p + 2) << 16; }
static void put16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { put16(p, v); put16(p + 2, v >> 16); }

/* the changed FAT sector to every copy of the FAT. Called before sec holds another sector and at the end of each change */
static int fat_sync(void)
{
    if (!sec_fat_dirty)
        return 0;
    sec_fat_dirty = 0;
    for (uint32_t f = 0; f < nfats; f++)
        if (dev_write(sec_lba + f * fat_size, sec))
            return -1;
    return 0;
}

/* sec is to hold another sector (the caller fills it) */
static int sec_take(uint32_t lba)
{
    if (fat_sync())
        return -1;
    sec_lba = lba;
    return 0;
}

static int load(uint32_t lba)
{
    if (sec_lba == lba)
        return 0;
    if (fat_sync())
        return -1;
    sec_lba = 0xFFFFFFFFu;
    if (dev_read(lba, sec))
        return -1;
    sec_lba = lba;
    return 0;
}
static int store(void) { return dev_write(sec_lba, sec); }

static int mount(void)
{
    if (ready)
        return 0;
    if (FLASH && !nand_present())
        return -1;
    if (load(0))
        return -1;
    part = 0;
    if (sec[0] != 0xEB && sec[0] != 0xE9) {                /* a partition table: the first entry */
        part = le32(sec + 0x1BE + 8);
        if (!part || load(part))
            return -1;
    }
    if (le16(sec + 11) != 512)
        return -1;
    spc = sec[13];
    const uint32_t reserved = le16(sec + 14);
    nfats = sec[16];
    root_entries = le16(sec + 17);
    uint32_t total = le16(sec + 19);
    if (!total)
        total = le32(sec + 32);
    fat_size = le16(sec + 22);
    fat32 = !fat_size;                                      /* as Linux decides: by the BPB, not the cluster count */
    if (fat32)
        fat_size = le32(sec + 36);
    if (!spc || !nfats || !fat_size)
        return -1;
    fat_lba = part + reserved;
    root_lba = fat_lba + nfats * fat_size;
    data_lba = root_lba + (root_entries * 32 + 511) / 512;
    clusters = (total - (data_lba - part)) / spc;
    if (!fat32 && clusters < 4085)
        return -1;                                          /* FAT12: not supported */
    root_cluster = fat32 ? le32(sec + 44) : 0;
    ready = 1;
    return 0;
}

static uint32_t cluster_lba(uint32_t c) { return data_lba + (c - 2) * spc; }

/* ---- the FAT ---- */
static uint32_t fat_get(uint32_t c)
{
    const uint32_t at = fat32 ? c * 4 : c * 2;
    if (load(fat_lba + at / 512))
        return 0xFFFFFFFFu;
    return fat32 ? le32(sec + at % 512) & 0x0FFFFFFFu : le16(sec + at % 512);
}
static int is_end(uint32_t v) { return fat32 ? v >= 0x0FFFFFF8u : v >= 0xFFF8u; }
static int fat_set(uint32_t c, uint32_t v)
{
    const uint32_t at = fat32 ? c * 4 : c * 2;
    if (load(fat_lba + at / 512))
        return -1;
    if (fat32)
        put32(sec + at % 512, (le32(sec + at % 512) & 0xF0000000u) | v);
    else
        put16(sec + at % 512, v);
    sec_fat_dirty = 1;                      /* written to both FATs once sec moves on (fat_sync) */
    return 0;
}
static uint32_t cluster_alloc(void)                         /* a free cluster, marked end of chain; 0 = full */
{
    for (uint32_t n = 0; n < clusters; n++) {
        uint32_t c = 2 + (alloc_hint - 2 + n) % clusters;
        if (fat_get(c) == 0) {
            if (fat_set(c, fat32 ? 0x0FFFFFFFu : 0xFFFFu))
                return 0;
            alloc_hint = c + 1;
            return c;
        }
    }
    return 0;
}
static void chain_free(uint32_t c)
{
    while (c >= 2 && c < clusters + 2) {
        const uint32_t next = fat_get(c);
        if (fat_set(c, 0))
            return;
        if (is_end(next))
            return;
        c = next;
    }
}

/* ---- directories ---- */
/* The name looked for, as written (for matching long names and for writing one), and the long name being collected
 * from the entries before a short one: its checksum, the sequence number expected next and where its entries are. */
#define LFN_MAX   64                        /* characters of a long name, read or written */
#define LFN_PARTS 5                         /* entries of 13 characters that hold LFN_MAX */
static char want[LFN_MAX + 1];
static int want_len;
static char lfn[LFN_PARTS * 13];
static int lfn_len, lfn_ok, lfn_next;
static uint8_t lfn_sum;
struct loc { uint32_t lba; uint16_t off; };                 /* where a 32-byte entry is */
static struct loc lfn_at[LFN_PARTS], found_lfn[LFN_PARTS];   /* the long name's entries: being collected; of the entry found */
static int lfn_n, found_lfn_n;
static uint8_t no_long;                     /* 1: dir_find compares short names only */

static char upper(char c) { return c >= 'a' && c <= 'z' ? (char)(c - 32) : c; }
static void lfn_add(const uint8_t *e)
{
    static const uint8_t at[13] = { 1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30 };
    const int seq = e[0] & 0x1F;
    if (e[0] & 0x40) {                                  /* the last part comes first */
        lfn_len = 0;
        lfn_ok = 1;
        lfn_sum = e[13];
        for (int i = 0; i < LFN_PARTS * 13; i++)
            lfn[i] = 0;
    } else if (seq != lfn_next || e[13] != lfn_sum)
        lfn_ok = 0;
    lfn_next = seq - 1;
    if (!lfn_ok || seq < 1 || seq > LFN_PARTS) {
        lfn_ok = 0;
        return;
    }
    int n = 0;
    for (int i = 0; i < 13; i++) {
        const uint8_t lo = e[at[i]], hi = e[at[i] + 1];
        if (lo == 0 && hi == 0)
            break;
        lfn[(seq - 1) * 13 + i] = hi ? '?' : (char)lo;
        n++;
    }
    if (e[0] & 0x40)
        lfn_len = (seq - 1) * 13 + n;
}
/* the checksum of a short name, which each of its long name's entries holds */
static uint8_t short_sum(const uint8_t *n)
{
    uint8_t s = 0;
    for (int i = 0; i < 11; i++)
        s = (uint8_t)(((s & 1) << 7) + (s >> 1) + n[i]);
    return s;
}
/* the long name collected belongs to short entry e: complete, in order and with e's checksum (else it is left over
 * from a name deleted without its long entries) */
static int lfn_valid(const uint8_t *e)
{
    return lfn_ok && lfn_next == 0 && lfn_len <= LFN_MAX && lfn_sum == short_sum(e);
}
static int lfn_matches(void)
{
    if (!lfn_ok || lfn_len != want_len)
        return 0;
    for (int i = 0; i < want_len; i++)
        if (upper(lfn[i]) != upper(want[i]))
            return 0;
    return 1;
}

/* Looks for name (8.3, or the long name resolve() was given) in a directory (cluster 0 = the FAT16 root). Found: 1, loc and
 * entry set, and found_lfn the long name's entries. */
static int dir_find(uint32_t dir, const uint8_t *name, struct loc *at, uint8_t *entry)
{
    lfn_ok = 0;
    uint32_t c = dir;
    uint32_t left = dir || fat32 ? 0 : root_entries / 16;       /* FAT16 root: fixed sector count */
    uint32_t lba = dir ? cluster_lba(c) : fat32 ? cluster_lba(root_cluster) : root_lba;
    if (!dir && fat32)
        c = root_cluster;
    uint32_t in_cluster = 0;
    for (;;) {
        if (load(lba))
            return -1;
        for (int o = 0; o < 512; o += 32) {
            const uint8_t *e = sec + o;
            if (e[0] == 0)
                return 0;
            if (e[0] == 0xE5) {
                lfn_ok = 0;
                continue;
            }
            if (e[11] == 0x0F) {
                if (e[0] & 0x40)
                    lfn_n = 0;
                if (lfn_n < LFN_PARTS)
                    lfn_at[lfn_n++] = (struct loc){ lba, (uint16_t)o };
                lfn_add(e);
                continue;
            }
            if (!lfn_valid(e))
                lfn_ok = 0;
            int same = 1;
            for (int i = 0; i < 11; i++)
                if (e[i] != name[i]) { same = 0; break; }
            if (!same && !no_long && lfn_matches())
                same = 1;
            if (same) {
                found_lfn_n = lfn_ok ? lfn_n : 0;
                for (int i = 0; i < found_lfn_n; i++)
                    found_lfn[i] = lfn_at[i];
                lfn_ok = 0;
                at->lba = lba; at->off = (uint16_t)o;
                for (int i = 0; i < 32; i++)
                    entry[i] = e[i];
                return 1;
            }
            lfn_ok = 0;
        }
        lba++;
        if (!dir && !fat32) {
            if (++in_cluster >= left)
                break;
            continue;
        }
        if (++in_cluster >= spc) {
            const uint32_t next = fat_get(c);
            if (is_end(next) || next < 2)
                break;
            c = next;
            lba = cluster_lba(c);
            in_cluster = 0;
        }
    }
    return 0;
}

/* The entries of a directory one by one (cluster 0 = the FAT16 root). At the end, c is the directory's last cluster. */
struct walk { uint32_t dir, c, lba, n; int o; };
static void walk_start(struct walk *w, uint32_t dir)
{
    w->dir = dir;
    w->c = dir ? dir : fat32 ? root_cluster : 0;
    w->lba = dir ? cluster_lba(dir) : fat32 ? cluster_lba(root_cluster) : root_lba;
    w->n = 0;
    w->o = 0;
}
static int walk_next(struct walk *w, struct loc *at)        /* 1 = at is the next entry, 0 = the directory ends */
{
    if (w->o >= 512) {
        w->o = 0;
        w->lba++;
        if (!w->dir && !fat32) {
            if (++w->n >= root_entries / 16)
                return 0;
        } else if (++w->n >= spc) {
            const uint32_t next = fat_get(w->c);
            if (is_end(next) || next < 2)
                return 0;
            w->c = next;
            w->lba = cluster_lba(next);
            w->n = 0;
        }
    }
    at->lba = w->lba;
    at->off = (uint16_t)w->o;
    w->o += 32;
    return 1;
}

/* k free entries in a row (a long name and its short entry); a full subdirectory gets more clusters. 0 = found */
static int dir_run(uint32_t dir, int k, struct loc *run)
{
    struct walk w;
    struct loc at;
    int got = 0;
    walk_start(&w, dir);
    while (walk_next(&w, &at)) {
        if (load(at.lba))
            return -1;
        const uint8_t b = sec[at.off];
        if (b == 0 || b == 0xE5) {
            run[got++] = at;
            if (got == k)
                return 0;
        } else
            got = 0;
    }
    if (!dir && !fat32)
        return -1;                                  /* the FAT16 root has a fixed size */
    while (got < k) {
        const uint32_t c = cluster_alloc();
        if (!c || fat_set(w.c, c) || fat_sync())
            return -1;
        for (int i = 0; i < 512; i++)
            sec[i] = 0;
        for (uint32_t s = 0; s < spc; s++) {
            if (sec_take(cluster_lba(c) + s) || store())
                return -1;
        }
        for (uint32_t s = 0; s < spc && got < k; s++)
            for (int o = 0; o < 512 && got < k; o += 32)
                run[got++] = (struct loc){ cluster_lba(c) + s, (uint16_t)o };
        w.c = c;
    }
    return 0;
}

/* "NAME.EXT" component -> 11 bytes. 0 if it does not fit 8.3 */
static int short_name(const char *s, int n, uint8_t *out)
{
    for (int i = 0; i < 11; i++)
        out[i] = ' ';
    int pos = 0, dot = -1;
    for (int i = 0; i < n; i++) {
        char c = s[i];
        if (c == '.') {
            if (dot >= 0 || i == 0)
                return 0;
            dot = i;
            pos = 8;
            continue;
        }
        if (c >= 'a' && c <= 'z')
            c = (char)(c - 32);
        if (c < 33 || c == '"' || c == '*' || c == '+' || c == ',' || c == '/' || c == ':' || c == ';' || c == '<' || c == '=' ||
            c == '>' || c == '?' || c == '[' || c == '\\' || c == ']' || c == '|')
            return 0;
        if (pos >= (dot >= 0 ? 11 : 8))
            return 0;
        out[pos++] = (uint8_t)c;
    }
    return n > 0;
}

/* walks the path to its directory; name = the last component. Returns the directory cluster, or -1 */
static int resolve(const char *path, uint8_t *name)
{
    pick(path);
    if (mount())
        return -1;
    if (path[0] && path[1] == ':')
        path += 2;
    uint32_t dir = 0;
    for (;;) {
        while (*path == '\\' || *path == '/')
            path++;
        int n = 0;
        while (path[n] && path[n] != '\\' && path[n] != '/')
            n++;
        if (!n)
            return -1;
        if (n > LFN_MAX)
            return -1;
        want_len = n;
        for (int i = 0; i < want_len; i++)
            want[i] = path[i];
        if (!short_name(path, n, name))
            for (int i = 0; i < 11; i++)
                name[i] = 0;                    /* only a long name can match */
        const char *after = path + n;
        while (*after == '\\' || *after == '/')
            after++;
        if (!*after)
            return (int)dir;
        struct loc at;
        uint8_t e[32];
        if (dir_find(dir, name, &at, e) != 1 || !(e[11] & 0x10))
            return -1;
        dir = le16(e + 26) | (fat32 ? le16(e + 20) << 16 : 0);
        if (dir == 0 && fat32)
            dir = root_cluster;
        path = after;
    }
}

/* ---- files ---- */
struct file {
    struct vol *v;
    uint8_t used, writing;
    uint32_t first, cluster, size, pos;         /* first cluster, current cluster, size, position */
    uint32_t cluster_pos;                       /* file offset where the current cluster starts */
    struct loc entry;
    uint8_t buf[512];
    uint32_t buf_lba;
    uint16_t fill;                              /* written: bytes in buf */
};
static struct file files[4];

static int new_fd(void)
{
    for (int i = 0; i < 4; i++)
        if (!files[i].used) {
            files[i].v = V;
            files[i].used = 1; files[i].writing = 0; files[i].first = files[i].cluster = files[i].size = files[i].pos = 0;
            files[i].cluster_pos = 0; files[i].fill = 0; files[i].buf_lba = 0xFFFFFFFFu;
            return i;
        }
    return -1;
}

int fat_open(const char *path)
{
    uint8_t name[11], e[32];
    struct loc at;
    const int dir = resolve(path, name);
    if (dir < 0 || dir_find((uint32_t)dir, name, &at, e) != 1 || (e[11] & 0x10))
        return -1;
    const int fd = new_fd();
    if (fd < 0)
        return -1;
    struct file *f = &files[fd];
    f->first = f->cluster = le16(e + 26) | (fat32 ? le16(e + 20) << 16 : 0);
    f->size = le32(e + 28);
    return fd;
}

int fat_seek(int fd, int offset, int whence)
{
    if (fd >= 0 && fd < 4 && files[fd].used) V = files[fd].v;
    if (fd < 0 || fd >= 4 || !files[fd].used || files[fd].writing)
        return -1;
    struct file *f = &files[fd];
    int64_t p = whence == 0 ? offset : whence == 1 ? (int64_t)f->pos + offset : (int64_t)f->size + offset;
    if (p < 0 || p > f->size)
        return -1;
    f->pos = (uint32_t)p;
    return (int)p;
}

int fat_read(int fd, void *buf, int n)
{
    if (fd >= 0 && fd < 4 && files[fd].used) V = files[fd].v;
    if (fd < 0 || fd >= 4 || !files[fd].used || files[fd].writing)
        return -1;
    struct file *f = &files[fd];
    uint8_t *out = buf;
    const uint32_t csize = spc * 512;
    int done = 0;
    while (done < n && f->pos < f->size) {
        /* find the cluster that holds pos (the cursor only moves forward unless seek went back) */
        if (f->pos < f->cluster_pos || !f->cluster) {
            f->cluster = f->first;
            f->cluster_pos = 0;
        }
        while (f->pos >= f->cluster_pos + csize) {
            const uint32_t next = fat_get(f->cluster);
            if (is_end(next) || next < 2)
                return done ? done : -1;
            f->cluster = next;
            f->cluster_pos += csize;
        }
        const uint32_t in = f->pos - f->cluster_pos;
        const uint32_t lba = cluster_lba(f->cluster) + in / 512;
        if (!(in % 512) && n - done >= 512 && f->size - f->pos >= 512) {   /* whole sectors: straight to the caller */
            uint32_t k = (csize - in) / 512;
            if (k > (uint32_t)(n - done) / 512)
                k = (uint32_t)(n - done) / 512;
            if (k > (f->size - f->pos) / 512)
                k = (f->size - f->pos) / 512;
            if (dev_read_many(lba, out + done, k))
                return done ? done : -1;
            done += (int)(k * 512);
            f->pos += k * 512;
            continue;
        }
        if (f->buf_lba != lba) {
            f->buf_lba = 0xFFFFFFFFu;
            if (dev_read(lba, f->buf))
                return done ? done : -1;
            f->buf_lba = lba;
        }
        uint32_t take = 512 - in % 512;
        if (take > (uint32_t)(n - done))
            take = (uint32_t)(n - done);
        if (take > f->size - f->pos)
            take = f->size - f->pos;
        for (uint32_t i = 0; i < take; i++)
            out[done + (int)i] = f->buf[in % 512 + i];
        done += (int)take;
        f->pos += take;
    }
    return done;
}

/* the entry's first cluster and size */
static int entry_update(const struct file *f, int clear_first)
{
    if (sec_take(0xFFFFFFFFu) || load(f->entry.lba))
        return -1;
    uint8_t *e = sec + f->entry.off;
    put16(e + 26, f->first);
    if (fat32)
        put16(e + 20, f->first >> 16);
    put32(e + 28, f->size);
    (void)clear_first;
    return store();
}

/* the case flags of the name resolve() was given (byte 12, as Windows NT writes it): 0x08 = the name part is lower
 * case, 0x10 = the extension is. A name with both cases in one part stays upper case (that needs a long name). */
static uint8_t name_case(void)
{
    int dot = want_len;
    for (int i = 0; i < want_len; i++)
        if (want[i] == '.')
            dot = i;
    uint8_t flags = 0;
    for (int ext = 0; ext < 2; ext++) {
        int lower = 0, upper = 0;
        for (int i = ext ? dot + 1 : 0; i < (ext ? want_len : dot); i++) {
            lower |= want[i] >= 'a' && want[i] <= 'z';
            upper |= want[i] >= 'A' && want[i] <= 'Z';
        }
        if (lower && !upper)
            flags |= ext ? 0x10 : 0x08;
    }
    return flags;
}

/* 1: the name resolve() was given has a part in mixed case, which only a long name keeps */
static int mixed_case(void)
{
    int dot = want_len, lower = 0, upper = 0, mixed = 0;
    for (int i = 0; i < want_len; i++)
        if (want[i] == '.')
            dot = i;
    for (int i = 0; i <= want_len; i++) {
        if (i == dot || i == want_len) {
            mixed |= lower && upper;
            lower = upper = 0;
            continue;
        }
        lower |= want[i] >= 'a' && want[i] <= 'z';
        upper |= want[i] >= 'A' && want[i] <= 'Z';
    }
    return mixed;
}

/* a name a long entry may hold: no control or reserved characters, not ending in a space or a dot */
static int long_ok(void)
{
    if (!want_len || want[want_len - 1] == ' ' || want[want_len - 1] == '.')
        return 0;
    for (int i = 0; i < want_len; i++) {
        const uint8_t c = (uint8_t)want[i];
        if (c < 32 || c == '"' || c == '*' || c == '/' || c == ':' || c == '<' || c == '>' || c == '?' || c == '\\' ||
            c == '|' || c == 127)
            return 0;
    }
    return 1;
}

/* The short name of a new long name, as Windows makes one: the 8.3 name itself when the long name is one in mixed
 * case, else up to 6 characters of the name, "~N" and 3 of the extension, N the first number no short name of the
 * folder has. 0 = made */
static int short_alias(uint32_t dir, const uint8_t *name, uint8_t *out)
{
    if (name[0]) {
        for (int i = 0; i < 11; i++)
            out[i] = name[i];
        return 0;
    }
    int dot = -1;
    for (int i = 1; i < want_len; i++)
        if (want[i] == '.')
            dot = i;
    char base[8], ext[3];
    int nb = 0, ne = 0;
    for (int i = 0; i < (dot >= 0 ? dot : want_len) && nb < 8; i++) {
        char c = want[i];
        if (c == ' ' || c == '.')
            continue;
        if ((uint8_t)c >= 128 || c == '+' || c == ',' || c == ';' || c == '=' || c == '[' || c == ']')
            c = '_';
        base[nb++] = upper(c);
    }
    for (int i = dot + 1; dot >= 0 && i < want_len && ne < 3; i++) {
        char c = want[i];
        if (c == ' ')
            continue;
        if ((uint8_t)c >= 128 || c == '+' || c == ',' || c == ';' || c == '=' || c == '[' || c == ']')
            c = '_';
        ext[ne++] = upper(c);
    }
    if (!nb)
        base[nb++] = '_';
    for (uint32_t n = 1; n < 1000000; n++) {
        char num[8];
        int nd = 0;
        for (uint32_t v = n; v; v /= 10)
            num[nd++] = (char)('0' + v % 10);
        const int keep = nb < 7 - nd ? nb : 7 - nd;
        for (int i = 0; i < 11; i++)
            out[i] = ' ';
        int pos = 0;
        for (int i = 0; i < keep; i++)
            out[pos++] = (uint8_t)base[i];
        out[pos++] = '~';
        while (nd)
            out[pos++] = (uint8_t)num[--nd];
        for (int i = 0; i < ne; i++)
            out[8 + i] = (uint8_t)ext[i];
        struct loc at;
        uint8_t e[32];
        no_long = 1;
        const int r = dir_find(dir, out, &at, e);
        no_long = 0;
        if (r < 0)
            return -1;
        if (!r)
            return 0;
    }
    return -1;
}

/* A new entry for the name resolve() was given (name: its 8.3 form, zeros when it has none), with a long name in the
 * entries before it when the name needs one: no 8.3 form, or a part in mixed case. at = the short entry */
static int entry_new(uint32_t dir, const uint8_t *name, uint8_t attr, uint32_t first, struct loc *at)
{
    const int lng = !name[0] || mixed_case();
    uint8_t sn[11];
    if (lng) {
        if (!long_ok() || short_alias(dir, name, sn))
            return -1;
    } else
        for (int i = 0; i < 11; i++)
            sn[i] = name[i];
    const int nl = lng ? (want_len + 12) / 13 : 0;
    struct loc run[LFN_PARTS + 1];
    if (dir_run(dir, nl + 1, run))
        return -1;
    static const uint8_t pos[13] = { 1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30 };
    const uint8_t sum = short_sum(sn);
    for (int i = 0; i < nl; i++) {                  /* the last part first */
        const int seq = nl - i;
        if (load(run[i].lba))
            return -1;
        uint8_t *l = sec + run[i].off;
        for (int j = 0; j < 32; j++)
            l[j] = 0;
        l[0] = (uint8_t)(seq | (i ? 0 : 0x40));
        l[11] = 0x0F;
        l[13] = sum;
        for (int j = 0; j < 13; j++) {
            const int c = (seq - 1) * 13 + j;
            const uint32_t u = c < want_len ? (uint8_t)want[c] : c == want_len ? 0 : 0xFFFF;
            put16(l + pos[j], u);
        }
        if (store())
            return -1;
    }
    *at = run[nl];
    if (load(at->lba))
        return -1;
    uint8_t *e = sec + at->off;
    for (int i = 0; i < 32; i++)
        e[i] = 0;
    for (int i = 0; i < 11; i++)
        e[i] = sn[i];
    e[11] = attr;
    e[12] = lng ? 0 : name_case();
    put16(e + 26, first);
    if (fat32)
        put16(e + 20, first >> 16);
    put16(e + 24, 0x5A21);                      /* date: 2025-01-01, time 0: the unit has no clock */
    put16(e + 16, 0x5A21);
    put16(e + 18, 0x5A21);
    return store();
}

/* the entry dir_find() found, and its long name's entries, marked free */
static int entry_free(const struct loc *at)
{
    const int n = found_lfn_n;
    struct loc l[LFN_PARTS];
    for (int i = 0; i < n; i++)
        l[i] = found_lfn[i];
    if (load(at->lba))
        return -1;
    sec[at->off] = 0xE5;
    if (store())
        return -1;
    for (int i = 0; i < n; i++) {
        if (load(l[i].lba))
            return -1;
        sec[l[i].off] = 0xE5;
        if (store())
            return -1;
    }
    return 0;
}

int fat_delete(const char *path)
{
    uint8_t name[11], e[32];
    struct loc at;
    const int dir = resolve(path, name);
    if (dir < 0 || dir_find((uint32_t)dir, name, &at, e) != 1 || (e[11] & 0x10))     /* a folder: fat_rmdir */
        return -1;
    const uint32_t first = le16(e + 26) | (fat32 ? le16(e + 20) << 16 : 0);
    if (entry_free(&at))
        return -1;
    if (first >= 2)
        chain_free(first);
    return fat_sync();
}

int fat_create(const char *path)
{
    uint8_t name[11], e[32];
    struct loc at;
    const int dir = resolve(path, name);
    if (dir < 0)
        return -1;
    const int found = dir_find((uint32_t)dir, name, &at, e);
    if (found < 0 || (found && (e[11] & 0x10)))
        return -1;
    if (found) {
        const uint32_t first = le16(e + 26) | (fat32 ? le16(e + 20) << 16 : 0);
        if (load(at.lba))
            return -1;
        put16(sec + at.off + 26, 0);
        put16(sec + at.off + 20, 0);
        put32(sec + at.off + 28, 0);
        if (store())
            return -1;
        if (first >= 2)
            chain_free(first);
        if (fat_sync())
            return -1;
    } else if (entry_new((uint32_t)dir, name, 0x20, 0, &at))
        return -1;
    const int fd = new_fd();
    if (fd < 0)
        return -1;
    files[fd].writing = 1;
    files[fd].entry = at;
    return fd;
}

/* the cluster for the sector that starts at file offset off (the next one to write): allocated and linked when off starts a new one */
static int write_cluster(struct file *f, uint32_t off)
{
    const uint32_t csize = spc * 512;
    if (!f->cluster || off >= f->cluster_pos + csize) {
        /* the sector belongs to a new cluster */
        const uint32_t c = cluster_alloc();
        if (!c)
            return -1;
        if (!f->first)
            f->first = c;
        else if (fat_set(f->cluster, c))
            return -1;
        if (f->cluster)
            f->cluster_pos += csize;
        f->cluster = c;
    }
    return 0;
}

static int flush(struct file *f)                /* the sector in buf, which is full or the last one */
{
    if (!f->fill)
        return 0;
    if (write_cluster(f, f->size - f->fill))
        return -1;
    const uint32_t in = (f->size - f->fill) - f->cluster_pos;
    for (int i = f->fill; i < 512; i++)
        f->buf[i] = 0;
    if (dev_write(cluster_lba(f->cluster) + in / 512, f->buf))
        return -1;
    f->fill = 0;
    return 0;
}

int fat_write(int fd, const void *buf, int n)
{
    if (fd >= 0 && fd < 4 && files[fd].used) V = files[fd].v;
    if (fd < 0 || fd >= 4 || !files[fd].used || !files[fd].writing)
        return -1;
    struct file *f = &files[fd];
    const uint8_t *in = buf;
    for (int i = 0; i < n;) {
        if (!f->fill && n - i >= 512) {         /* whole sectors: straight from the caller, one command up to the cluster's end */
            if (write_cluster(f, f->size))
                return -1;
            const uint32_t at = f->size - f->cluster_pos;
            uint32_t k = (spc * 512 - at) / 512;
            if (k > (uint32_t)(n - i) / 512)
                k = (uint32_t)(n - i) / 512;
            if (dev_write_many(cluster_lba(f->cluster) + at / 512, in + i, k))
                return -1;
            f->size += k * 512;
            i += (int)(k * 512);
            continue;
        }
        f->buf[f->fill++] = in[i++];
        f->size++;
        if (f->fill == 512 && flush(f))
            return -1;
    }
    return n;
}

int fat_close(int fd)
{
    if (fd >= 0 && fd < 4 && files[fd].used) V = files[fd].v;
    if (fd < 0 || fd >= 4 || !files[fd].used)
        return -1;
    struct file *f = &files[fd];
    int r = 0;
    if (f->writing) {
        r = flush(f);
        if (!r)
            r = entry_update(f, 0);
    }
    f->used = 0;
    return r;
}

int fat_mkdir(const char *path)
{
    uint8_t name[11], e[32];
    struct loc at;
    const int dir = resolve(path, name);
    if (dir < 0)
        return -1;
    const int found = dir_find((uint32_t)dir, name, &at, e);
    if (found < 0)
        return -1;
    if (found)
        return (e[11] & 0x10) ? 0 : -1;
    if (!name[0] || mixed_case()) {                 /* a long name: its entries can be made before the cluster is used */
        if (!long_ok())
            return -1;
    }
    const uint32_t c = cluster_alloc();
    if (!c || fat_sync())                           /* the FAT sector out of sec before sec is used for the folder */
        return -1;
    for (int i = 0; i < 512; i++)
        sec[i] = 0;
    for (uint32_t s = 1; s < spc; s++) {
        if (sec_take(cluster_lba(c) + s) || store())
            return -1;
    }
    for (int k = 0; k < 2; k++) {                   /* "." and ".." */
        uint8_t *d = sec + 32 * k;
        for (int i = 0; i < 11; i++)
            d[i] = ' ';
        d[0] = '.';
        if (k)
            d[1] = '.';
        d[11] = 0x10;
        const uint32_t target = k == 0 ? c : (uint32_t)dir == root_cluster && fat32 ? 0 : (uint32_t)dir;
        put16(d + 26, target);
        if (fat32)
            put16(d + 20, target >> 16);
    }
    if (sec_take(cluster_lba(c)) || store())
        return -1;
    return entry_new((uint32_t)dir, name, 0x10, c, &at) ? -1 : 1;
}

/* An empty folder (only "." and ".."): its entry and its clusters are freed. -2 = not empty, -1 = not there or error. */
int fat_rmdir(const char *path)
{
    uint8_t name[11], e[32];
    struct loc at;
    const int dir = resolve(path, name);
    if (dir < 0 || dir_find((uint32_t)dir, name, &at, e) != 1 || !(e[11] & 0x10))
        return -1;
    const uint32_t first = le16(e + 26) | (fat32 ? le16(e + 20) << 16 : 0);
    for (uint32_t c = first; c >= 2 && !is_end(c); c = fat_get(c))      /* anything but ".", ".." and deleted entries */
        for (uint32_t s = 0; s < spc; s++) {
            if (load(cluster_lba(c) + s))
                return -1;
            for (int o = 0; o < 512; o += 32) {
                const uint8_t *d = sec + o;
                if (d[0] == 0)
                    goto empty;
                if (d[0] == 0xE5 || d[11] == 0x0F || d[0] == '.')
                    continue;
                return -2;
            }
        }
empty:
    if (entry_free(&at))
        return -1;
    if (first >= 2)
        chain_free(first);
    return fat_sync();
}

/* Overwrites the first len bytes (at most 512, at most the file's size) of an existing file in its first sector: the file keeps its place on the card (the card launcher needs
 * LAUNCHER.CFG where it is). 0 = done. */
int fat_patch(const char *path, const void *data, int len)
{
    uint8_t name[11], e[32];
    struct loc at;
    const int dir = resolve(path, name);
    if (dir < 0 || len < 1 || len > 512 || dir_find((uint32_t)dir, name, &at, e) != 1 || (e[11] & 0x10))
        return -1;
    const uint32_t first = le16(e + 26) | (fat32 ? le16(e + 20) << 16 : 0);
    if (first < 2 || (uint32_t)len > le32(e + 28))
        return -1;
    static uint8_t buf[512];
    if (dev_read(cluster_lba(first), buf))
        return -1;
    const uint8_t *in = data;
    for (int i = 0; i < len; i++)
        buf[i] = in[i];
    return dev_write(cluster_lba(first), buf);
}

/* ---- directory listing (the SDK's opendir / readdir / closedir; sdk/fs.h) ---- */
static struct { int used; uint32_t dir, c, lba, in_cluster; int o; struct vol *v; } dirs[2];
static uint8_t dirent[0x120];           /* the entry as the firmware returns it: name length at +8, long name at +10 */

void *fat_opendir(const char *path)         /* path ends with a backslash */
{
    char p[96];
    int n = 0;
    while (path[n] && n < 90) { p[n] = path[n]; n++; }
    p[n++] = 'X';                           /* a last component for resolve() to stop at */
    p[n] = 0;
    uint8_t name[11];
    const int dir = resolve(p, name);
    if (dir < 0)
        return 0;
    for (int i = 0; i < 2; i++)
        if (!dirs[i].used) {
            dirs[i].used = 1;
            dirs[i].v = V;
            dirs[i].dir = (uint32_t)dir;
            dirs[i].c = dir ? (uint32_t)dir : fat32 ? root_cluster : 0;
            dirs[i].lba = dir ? cluster_lba(dirs[i].c) : fat32 ? cluster_lba(root_cluster) : root_lba;
            dirs[i].in_cluster = 0;
            dirs[i].o = 0;
            lfn_ok = 0;
            return &dirs[i];
        }
    return 0;
}

const uint8_t *fat_readdir(void *h)
{
    typeof(dirs[0]) *d = h;
    V = d->v;
    for (;;) {
        if (d->o >= 512) {
            d->o = 0;
            d->lba++;
            if (!d->dir && !fat32) {
                if (++d->in_cluster >= root_entries / 16)
                    return 0;
            } else if (++d->in_cluster >= spc) {
                const uint32_t next = fat_get(d->c);
                if (is_end(next) || next < 2)
                    return 0;
                d->c = next;
                d->lba = cluster_lba(next);
                d->in_cluster = 0;
            }
        }
        if (load(d->lba))
            return 0;
        const uint8_t *e = sec + d->o;
        d->o += 32;
        if (e[0] == 0)
            return 0;
        if (e[0] == 0xE5) { lfn_ok = 0; continue; }
        if (e[11] == 0x0F) { lfn_add(e); continue; }
        if (e[11] & 0x08) { lfn_ok = 0; continue; }         /* the volume label */
        if (!lfn_valid(e))
            lfn_ok = 0;
        int len = 0;
        char *out = (char *)dirent + 10;
        if (lfn_ok && lfn_len) {
            for (; len < lfn_len; len++)
                out[len] = lfn[len];
        } else {
            for (int i = 0; i < 8 && e[i] != ' '; i++)          /* with the case flags of byte 12 */
                out[len++] = (char)(e[12] & 0x08 && e[i] >= 'A' && e[i] <= 'Z' ? e[i] + 32 : e[i]);
            if (e[8] != ' ') {
                out[len++] = '.';
                for (int i = 8; i < 11 && e[i] != ' '; i++)
                    out[len++] = (char)(e[12] & 0x10 && e[i] >= 'A' && e[i] <= 'Z' ? e[i] + 32 : e[i]);
            }
        }
        lfn_ok = 0;
        if (len == 1 && out[0] == '.')
            continue;
        if (len == 2 && out[0] == '.' && out[1] == '.')
            continue;
        out[len] = 0;
        dirent[8] = (uint8_t)len;
        dirent[9] = 0;
        return dirent;
    }
}

void fat_closedir(void *h) { ((typeof(dirs[0]) *)h)->used = 0; }
