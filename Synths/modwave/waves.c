/* Loads B:\WAV. Runs in the CHLD task: integer code only, no division by a non-constant.
 *
 * The folder says what a file is:
 *   waveforms  one cycle: the "smpl" loop if there is one, else the whole file, at most MW_CYCLE_MAX frames. Its pitch
 *              follows from that length (the root note in the file is ignored; single-cycle sets often carry a wrong
 *              one). Frames before the loop are an attack, played once.
 *   loops      the "smpl" loop (after the attack before it) or, without one, the whole file
 *   oneshots   played once, any loop ignored
 * The root note of loops and one-shots is the "smpl" one, C4 if there is none.
 * PCM of 8, 16, 24 or 32 bits; of several channels only the first is used. */
#include "waves.h"
#include "fs.h"
#include "remote_proto.h"

#define ARENA_MAX   (8u << 20)
#define ARENA_MIN   (1u << 20)
#define PATH_MAX_   96
#define FILE_NAME   64

struct mw_wave mw_wave[MW_SLOTS];
volatile uint8_t mw_ready, mw_count, mw_skipped;

static char names[MW_SLOTS][MW_NAME];
#define N4(i) names[i], names[i + 1], names[i + 2], names[i + 3]
#define N16(i) N4(i), N4(i + 4), N4(i + 8), N4(i + 12)
const char *const mw_names[MW_SLOTS] = { N16(0), N16(16), N16(32), N16(48) };

/* pictures for the PC program (WAVE): min and max of each 1/128th, 0..127 */
static uint8_t picture[MW_SLOTS][2 * VSR_WAVE_POINTS], picture_loop[MW_SLOTS];

static uint8_t *arena;
static uint32_t arena_size, arena_used;
static char files[MW_SLOTS][FILE_NAME];

enum { T_CYCLE, T_LOOP, T_ONESHOT, NTYPES };
static const char *const dirs[NTYPES] = { "B:\\WAV\\waveforms\\", "B:\\WAV\\loops\\", "B:\\WAV\\oneshots\\" };

static void *alloc(uint32_t bytes)
{
    uint32_t n = (bytes + 3u) & ~3u;
    if (bytes > arena_size || n > arena_size - arena_used) return 0;
    void *p = arena + arena_used;
    arena_used += n;
    return p;
}

static uint32_t udiv(uint32_t n, uint32_t d)
{
    uint32_t q = 0, r = 0;
    for (int i = 31; i >= 0; i--) {
        r = r << 1 | ((n >> i) & 1u);
        if (r >= d) { r -= d; q |= 1u << i; }
    }
    return q;
}

static uint32_t le16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t le32(const uint8_t *p) { return le16(p) | le16(p + 2) << 16; }
static int tag(const uint8_t *p, const char *t) { return p[0] == t[0] && p[1] == t[1] && p[2] == t[2] && p[3] == t[3]; }

struct info {
    uint32_t channels, bits, rate, data_at, data_len;
    int has_smpl, has_loop;
    uint32_t note_q8, loop_start, loop_end;     /* end: one past the last frame */
};

static int read_at(int fd, uint32_t at, uint8_t *buf, int n)
{
    return va_fs_seek(fd, (int)at, VA_SEEK_SET) == (int)at && va_fs_read(fd, buf, n) == n;
}

static int parse(int fd, struct info *w)
{
    uint8_t h[60];
    w->channels = w->bits = w->rate = w->data_at = w->data_len = 0;
    w->has_smpl = w->has_loop = 0;
    w->note_q8 = 60u << 8;
    w->loop_start = w->loop_end = 0;
    if (!read_at(fd, 0, h, 12) || !tag(h, "RIFF") || !tag(h + 8, "WAVE")) return 0;
    uint32_t at = 12;
    for (int guard = 0; guard < 64 && read_at(fd, at, h, 8); guard++) {
        uint32_t n = le32(h + 4);
        if (n > 0x1000000u) return 0;
        if (tag(h, "fmt ")) {
            if (n < 16 || va_fs_read(fd, h, 16) != 16) return 0;
            uint32_t format = le16(h);
            if (format != 1 && format != 0xFFFE) return 0;      /* integer PCM (plain or extensible) */
            w->channels = le16(h + 2);
            w->rate = le32(h + 4);
            w->bits = le16(h + 14);
        } else if (tag(h, "data")) {
            w->data_at = at + 8;
            w->data_len = n;
        } else if (tag(h, "smpl") && n >= 36) {
            int want = n >= 60 ? 60 : 36;
            if (va_fs_read(fd, h, want) != want) return 0;
            uint32_t note = le32(h + 12), fraction = le32(h + 16);
            w->has_smpl = 1;
            if (note > 0 && note < 128) w->note_q8 = (note << 8) + (fraction >> 24);
            if (le32(h + 28) && want == 60) {                   /* the first loop */
                w->has_loop = 1;
                w->loop_start = le32(h + 44);
                w->loop_end = le32(h + 48) + 1;
            }
        }
        at += 8 + n + (n & 1u);
    }
    return w->channels >= 1 && w->channels <= 8 && w->rate >= 4000 && w->rate <= 192000 && w->data_at &&
           (w->bits == 8 || w->bits == 16 || w->bits == 24 || w->bits == 32);
}

/* frames of the data chunk -> 16-bit mono (first channel); returns the frames read */
static uint32_t read_frames(int fd, const struct info *w, int16_t *out, uint32_t frames)
{
    static uint8_t buf[2048];
    uint32_t bytes = w->bits >> 3, frame = bytes * w->channels, done = 0;
    uint32_t per = udiv(sizeof buf, frame);
    if (va_fs_seek(fd, (int)w->data_at, VA_SEEK_SET) != (int)w->data_at) return 0;
    while (done < frames) {
        uint32_t n = frames - done < per ? frames - done : per;
        int got = va_fs_read(fd, buf, (int)(n * frame));
        if (got != (int)(n * frame)) break;
        const uint8_t *p = buf;
        for (uint32_t i = 0; i < n; i++, p += frame)
            out[done++] = bytes == 1 ? (int16_t)((p[0] - 128) * 256) : (int16_t)le16(p + bytes - 2);
    }
    return done;
}

/* one cycle of len frames -> the table of 1024 points and its octaves (half-band filtered, circular) */
static int make_cycle(struct mw_wave *m, const int16_t *x, uint32_t len)
{
    int16_t *level[MW_MIPS];
    for (int k = 0; k < MW_MIPS; k++) {
        level[k] = alloc((((1u << MW_BITS) >> k) + 1) * 2);
        if (!level[k]) return 0;
        m->mip[k] = level[k];
    }
    for (uint32_t i = 0; i < 1u << MW_BITS; i++) {
        uint32_t p = i * len, a = p >> MW_BITS, b = a + 1 < len ? a + 1 : 0;
        int32_t f = (int32_t)(p & ((1u << MW_BITS) - 1));
        level[0][i] = (int16_t)(x[a] + (((x[b] - x[a]) * f) >> MW_BITS));
    }
    for (int k = 1; k < MW_MIPS; k++) {
        const int16_t *s = level[k - 1];
        uint32_t size = (1u << MW_BITS) >> k, mask = 2 * size - 1;
        for (uint32_t i = 0; i < size; i++) {
            uint32_t c = 2 * i;
            int32_t y = 256 * s[c] + 150 * (s[(c - 1) & mask] + s[(c + 1) & mask])
                        - 25 * (s[(c - 3) & mask] + s[(c + 3) & mask]) + 3 * (s[(c - 5) & mask] + s[(c + 5) & mask]);
            y = (y + 256) >> 9;
            level[k][i] = (int16_t)(y > 32767 ? 32767 : y < -32768 ? -32768 : y);
        }
    }
    for (int k = 0; k < MW_MIPS; k++) level[k][(1u << MW_BITS) >> k] = level[k][0];
    return 1;
}

/* Octaves of a loop or one-shot for playing it above its root. Half-band filter: 39 taps, Kaiser window (beta 6),
 * flat to 0.2 of the rate (-0.01 dB), -60 dB from 0.3 on; the odd taps, scaled by 2^15 (the centre one is
 * 16380). Past the end a loop goes on at its loop start, a one-shot is silent. Octaves that do not fit in memory
 * are left out: the sample then aliases there, as without them. */
static const int16_t half_tap[10] = { 10352, -3246, 1721, -1015, 606, -349, 187, -89, 35, -8 };

static void make_levels(struct mw_wave *m)
{
    m->mip[0] = m->data;
    m->levels = 1;
    for (int k = 1; k < MW_SMIPS; k++) {
        const int16_t *s = m->mip[k - 1];
        uint32_t from = mw_frames(m->len, k - 1), size = mw_frames(m->len, k);
        uint32_t loop = m->loop >> (k - 1), span = from - loop;
        int loops = m->kind == MW_LOOP && span;
        int16_t *d = alloc((size + 1) * 2);
        if (!d) return;
        for (uint32_t i = 0; i < size; i++) {
            int32_t c = (int32_t)(2 * i), y = 16380 * s[c];
            for (int j = 0; j < 10; j++) {
                int32_t t = 2 * j + 1, a = c - t, b = c + t, xa = 0, xb = 0;
                if (a >= 0) xa = s[a];
                if ((uint32_t)b < from) xb = s[b];
                else if (loops) {
                    uint32_t r = (uint32_t)b - from;
                    while (r >= span) r -= span;
                    xb = s[loop + r];
                }
                y += half_tap[j] * (xa + xb);
            }
            y = (y + 16384) >> 15;
            d[i] = (int16_t)(y > 32767 ? 32767 : y < -32768 ? -32768 : y);
        }
        /* the guard: where the next frame comes from, to the nearest frame of this octave */
        if (loops) {
            uint32_t r = (size << k) - m->len, lspan = m->len - m->loop;
            while (r >= lspan) r -= lspan;
            uint32_t g = (m->loop + r + (1u << (k - 1))) >> k;
            d[size] = d[g < size ? g : size - 1];
        } else {
            d[size] = 0;
        }
        m->mip[k] = d;
        m->levels = (uint8_t)(k + 1);
    }
}

static int load_wave(const char *path, int type, struct mw_wave *m)
{
    static int16_t one[MW_CYCLE_MAX];
    struct info w;
    int ok = 0, fd = va_fs_open(path);
    if (fd < 0) return 0;
    if (parse(fd, &w)) {
        uint32_t frames = udiv(w.data_len, (w.bits >> 3) * w.channels);
        int loop = type != T_ONESHOT && w.has_loop && w.loop_start < w.loop_end && w.loop_end <= frames &&
                   w.loop_end - w.loop_start >= 2;
        uint32_t start = loop ? w.loop_start : 0, end = loop ? w.loop_end : frames;
        m->rate = w.rate;
        m->note_q8 = (int32_t)w.note_q8;
        m->period = type == T_CYCLE ? end - start : 0;
        if (end - start < 2 || (type == T_CYCLE && end - start > MW_CYCLE_MAX)) {
            /* nothing to play, or too long to be one cycle */
        } else if (type == T_CYCLE && start == 0) {
            if (read_frames(fd, &w, one, end) == end && make_cycle(m, one, end)) {
                m->kind = MW_CYCLE;
                ok = 1;
            }
        } else {
            uint32_t mark = arena_used;
            int16_t *data = alloc((end + 1) * 2);
            if (data && read_frames(fd, &w, data, end) == end) {
                data[end] = type == T_ONESHOT ? 0 : data[start];
                m->data = data;
                m->len = end;
                m->loop = start;
                m->kind = type == T_ONESHOT ? MW_ONESHOT : MW_LOOP;
                make_levels(m);
                ok = 1;
            } else {
                arena_used = mark;
            }
        }
    }
    va_fs_close(fd);
    return ok;
}

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

static int before(const char *a, const char *b)
{
    int i = 0;
    while (a[i] && lower(a[i]) == lower(b[i])) i++;
    return lower((unsigned char)a[i]) < lower((unsigned char)b[i]);
}

/* the first MW_SLOTS names in order, whatever order the folder lists them in */
static int scan(const char *dir)
{
    static char name[FILE_NAME];
    int n = 0;
    void *d = va_fs_opendir(dir);
    if (!d) return 0;
    for (int guard = 0; guard < 4096; guard++) {
        const uint8_t *de = va_fs_readdir(d);
        if (!de) break;
        uint32_t l = VA_DE_NAMELEN(de);
        if (l < 5 || l >= FILE_NAME) continue;
        for (uint32_t i = 0; i < l; i++) name[i] = VA_DE_NAME(de)[i];
        name[l] = 0;
        if (name[0] == '.' || name[l - 4] != '.' || lower(name[l - 3]) != 'w' || lower(name[l - 2]) != 'a' ||
            lower(name[l - 1]) != 'v') continue;
        int at = n < MW_SLOTS ? n : MW_SLOTS;
        while (at > 0 && before(name, files[at - 1])) at--;
        if (at == MW_SLOTS) continue;
        if (n < MW_SLOTS) n++;
        for (int i = n - 1; i > at; i--)
            for (int c = 0; c < FILE_NAME; c++) ((volatile char *)files[i])[c] = files[i - 1][c];
        for (uint32_t i = 0; i <= l; i++) ((volatile char *)files[at])[i] = name[i];
    }
    va_fs_closedir(d);
    return n;
}

/* "07_Cello.wav" -> "Cello": without a leading number and the extension */
static void short_name(char *to, const char *from)
{
    int len = 0, i = 0, k = 0;
    while (from[len]) len++;
    len -= 4;
    while (i < len && from[i] >= '0' && from[i] <= '9') i++;
    while (i < len && (from[i] == '_' || from[i] == ' ' || from[i] == '-')) i++;
    if (i == len) i = 0;
    while (i < len && k < MW_NAME - 1) { char c = from[i++]; to[k++] = c >= 32 && c < 127 ? c : '?'; }
    to[k] = 0;
}

static uint8_t level7(int32_t v) { return (uint8_t)((v + 32768) >> 9); }

static void make_picture(int slot)
{
    const struct mw_wave *m = &mw_wave[slot];
    const int16_t *x = m->kind == MW_CYCLE ? m->mip[0] : m->data;
    uint32_t len = m->kind == MW_CYCLE ? 1u << MW_BITS : m->len;
    for (uint32_t c = 0; c < VSR_WAVE_POINTS; c++) {
        uint32_t a = (len * c) >> 7, b = (len * (c + 1)) >> 7;
        int32_t lo = 32767, hi = -32768;
        if (b <= a) b = a + 1;
        for (uint32_t i = a; i < b && i < len; i++) { if (x[i] < lo) lo = x[i]; if (x[i] > hi) hi = x[i]; }
        picture[slot][2 * c] = level7(lo);
        picture[slot][2 * c + 1] = level7(hi);
    }
    picture_loop[slot] = m->kind == MW_LOOP ? (uint8_t)udiv(m->loop << 7, len) : 0;
}

int mw_picture(int wave, uint8_t *kind, uint8_t *from, uint8_t *to, uint8_t *points)
{
    if (!mw_ready || wave < 0 || wave >= mw_count) return 0;
    const struct mw_wave *m = &mw_wave[wave];
    *kind = m->kind == MW_CYCLE ? VSR_WAVE_CYCLE : m->kind == MW_LOOP ? VSR_WAVE_LOOP : VSR_WAVE_ONESHOT;
    *from = picture_loop[wave];
    *to = m->kind == MW_LOOP ? VSR_WAVE_POINTS - 1 : 0;
    for (int i = 0; i < 2 * VSR_WAVE_POINTS; i++) points[i] = picture[wave][i];
    return 1;
}

void mw_load(void)
{
    for (int i = 0; i < MW_SLOTS; i++) { names[i][0] = '-'; names[i][1] = 0; }
    for (uint32_t size = ARENA_MAX; size >= ARENA_MIN && !arena; size >>= 1)
        if ((arena = va_fw_malloc(size))) arena_size = size - 0x40000u;     /* the top is next to the boot stack */
    arena_used = 0;
    int slot = 0, skipped = 0;
    for (int type = 0; arena && type < NTYPES; type++) {
        int n = scan(dirs[type]);
        for (int i = 0; i < n; i++) {
            static char path[PATH_MAX_];
            int p = 0;
            for (const char *s = dirs[type]; *s; s++) path[p++] = *s;
            for (const char *s = files[i]; *s; s++) path[p++] = *s;
            path[p] = 0;
            if (slot < MW_SLOTS && load_wave(path, type, &mw_wave[slot])) short_name(names[slot++], files[i]);
            else skipped++;
        }
    }
    for (int i = 0; i < slot; i++) make_picture(i);
    mw_count = (uint8_t)slot;
    mw_skipped = (uint8_t)skipped;
    __asm__ volatile("" ::: "memory");
    mw_ready = 1;
}
