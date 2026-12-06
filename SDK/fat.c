#include "fat.h"
#include "ata.h"

/* ---- volume ---- */
static uint8_t ready, fat32;
static uint32_t part, fat_lba, root_lba, data_lba, root_cluster, clusters, spc, root_entries;
static uint8_t sec[512];                    /* the sector cache of the FAT and the directories */
static uint32_t sec_lba = 0xFFFFFFFFu;
static uint8_t sec_fat_dirty;               /* sec is a sector of the first FAT, changed: written to every FAT copy later (fat_sync) */
static uint32_t nfats, fat_size;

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
        if (ata_write(sec_lba + f * fat_size, sec))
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
    if (ata_read(lba, sec))
        return -1;
    sec_lba = lba;
    return 0;
}
static int store(void) { return ata_write(sec_lba, sec); }

static int mount(void)
{
    if (ready)
        return 0;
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
static uint32_t alloc_hint = 2;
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
/* The name looked for, as written (for matching long names), and the long name being collected from the entries before a short one. */
static char want[64];
static int want_len;
static char lfn[64];
static int lfn_len, lfn_ok;

static char upper(char c) { return c >= 'a' && c <= 'z' ? (char)(c - 32) : c; }
static void lfn_add(const uint8_t *e)
{
    static const uint8_t at[13] = { 1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30 };
    const int seq = e[0] & 0x1F;
    if (e[0] & 0x40) {                                  /* the last part comes first */
        lfn_len = 0;
        lfn_ok = 1;
        for (int i = 0; i < 64; i++)
            lfn[i] = 0;
    }
    if (!lfn_ok || seq < 1 || seq * 13 > 64) {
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
static int lfn_matches(void)
{
    if (!lfn_ok || lfn_len != want_len)
        return 0;
    for (int i = 0; i < want_len; i++)
        if (upper(lfn[i]) != upper(want[i]))
            return 0;
    return 1;
}

struct loc { uint32_t lba; uint16_t off; };                 /* where a 32-byte entry is */

/* Walks a directory (cluster 0 = the FAT16 root). With name == 0 it looks for a free entry. Found: 1, loc and entry set. */
static int dir_find(uint32_t dir, const uint8_t *name, struct loc *at, uint8_t *entry, int *full)
{
    if (full)
        *full = 0;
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
            if (!name) {
                if (e[0] == 0 || e[0] == 0xE5) { at->lba = lba; at->off = (uint16_t)o; return 1; }
                continue;
            }
            if (e[0] == 0)
                return 0;
            if (e[0] == 0xE5) {
                lfn_ok = 0;
                continue;
            }
            if (e[11] == 0x0F) {
                lfn_add(e);
                continue;
            }
            int same = 1;
            for (int i = 0; i < 11; i++)
                if (e[i] != name[i]) { same = 0; break; }
            if (!same && lfn_matches())
                same = 1;
            lfn_ok = 0;
            if (same) {
                at->lba = lba; at->off = (uint16_t)o;
                for (int i = 0; i < 32; i++)
                    entry[i] = e[i];
                return 1;
            }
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
    if (full)
        *full = 1;
    return 0;
}

/* a free entry; a full subdirectory gets one more cluster */
static int dir_slot(uint32_t dir, struct loc *at)
{
    int full;
    const int r = dir_find(dir, 0, at, 0, &full);
    if (r)
        return r;
    if (!dir && !fat32)
        return -1;
    uint32_t last = dir ? dir : root_cluster, next;
    while (!is_end(next = fat_get(last)) && next >= 2)
        last = next;
    const uint32_t c = cluster_alloc();
    if (!c || fat_set(last, c) || fat_sync())
        return -1;
    for (int i = 0; i < 512; i++)
        sec[i] = 0;
    for (uint32_t s = 0; s < spc; s++) {
        if (sec_take(cluster_lba(c) + s) || store())
            return -1;
    }
    at->lba = cluster_lba(c);
    at->off = 0;
    return 1;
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
        want_len = n < 63 ? n : 63;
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
        if (dir_find(dir, name, &at, e, 0) != 1 || !(e[11] & 0x10))
            return -1;
        dir = le16(e + 26) | (fat32 ? le16(e + 20) << 16 : 0);
        if (dir == 0 && fat32)
            dir = root_cluster;
        path = after;
    }
}

/* ---- files ---- */
struct file {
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
    if (dir < 0 || dir_find((uint32_t)dir, name, &at, e, 0) != 1 || (e[11] & 0x10))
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
            if (ata_read_many(lba, out + done, k))
                return done ? done : -1;
            done += (int)(k * 512);
            f->pos += k * 512;
            continue;
        }
        if (f->buf_lba != lba) {
            f->buf_lba = 0xFFFFFFFFu;
            if (ata_read(lba, f->buf))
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
    for (int part = 0; part < 2; part++) {
        int lower = 0, upper = 0;
        for (int i = part ? dot + 1 : 0; i < (part ? want_len : dot); i++) {
            lower |= want[i] >= 'a' && want[i] <= 'z';
            upper |= want[i] >= 'A' && want[i] <= 'Z';
        }
        if (lower && !upper)
            flags |= part ? 0x10 : 0x08;
    }
    return flags;
}

static int entry_new(uint32_t dir, const uint8_t *name, uint8_t attr, uint32_t first, struct loc *at)
{
    if (dir_slot(dir, at) != 1 || load(at->lba))
        return -1;
    uint8_t *e = sec + at->off;
    for (int i = 0; i < 32; i++)
        e[i] = 0;
    for (int i = 0; i < 11; i++)
        e[i] = name[i];
    e[11] = attr;
    e[12] = name_case();
    put16(e + 26, first);
    if (fat32)
        put16(e + 20, first >> 16);
    put16(e + 24, 0x5A21);                      /* date: 2025-01-01, time 0: the unit has no clock */
    put16(e + 16, 0x5A21);
    put16(e + 18, 0x5A21);
    return store();
}

int fat_delete(const char *path)
{
    uint8_t name[11], e[32];
    struct loc at;
    const int dir = resolve(path, name);
    if (dir < 0 || dir_find((uint32_t)dir, name, &at, e, 0) != 1 || (e[11] & 0x10))     /* a folder: fat_rmdir */
        return -1;
    const uint32_t first = le16(e + 26) | (fat32 ? le16(e + 20) << 16 : 0);
    if (load(at.lba))
        return -1;
    sec[at.off] = 0xE5;
    if (store())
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
    const int found = dir_find((uint32_t)dir, name, &at, e, 0);
    if (!found && !name[0])
        return -1;                              /* a new file needs a short name */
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
    if (ata_write(cluster_lba(f->cluster) + in / 512, f->buf))
        return -1;
    f->fill = 0;
    return 0;
}

int fat_write(int fd, const void *buf, int n)
{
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
            if (ata_write_many(cluster_lba(f->cluster) + at / 512, in + i, k))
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
    const int found = dir_find((uint32_t)dir, name, &at, e, 0);
    if (found < 0 || (!found && !name[0]))
        return -1;
    if (found)
        return (e[11] & 0x10) ? 0 : -1;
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
    if (dir < 0 || dir_find((uint32_t)dir, name, &at, e, 0) != 1 || !(e[11] & 0x10))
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
    if (load(at.lba))
        return -1;
    sec[at.off] = 0xE5;
    if (store())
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
    if (dir < 0 || len < 1 || len > 512 || dir_find((uint32_t)dir, name, &at, e, 0) != 1 || (e[11] & 0x10))
        return -1;
    const uint32_t first = le16(e + 26) | (fat32 ? le16(e + 20) << 16 : 0);
    if (first < 2 || (uint32_t)len > le32(e + 28))
        return -1;
    static uint8_t buf[512];
    if (ata_read(cluster_lba(first), buf))
        return -1;
    const uint8_t *in = data;
    for (int i = 0; i < len; i++)
        buf[i] = in[i];
    return ata_write(cluster_lba(first), buf);
}

/* ---- directory listing (the SDK's opendir / readdir / closedir; sdk/fs.h) ---- */
static struct { int used; uint32_t dir, c, lba, in_cluster; int o; } dirs[2];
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
