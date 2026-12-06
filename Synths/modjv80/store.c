/* Sample memory, bank files and patch loading. mj_service() runs in the CHLD task and is the only code that
 * touches files; panel and MIDI code only leave requests. Integer code only: no float, no libc, and no
 * division by a non-constant. The card file layout is described in jvcard.py.
 *
 * Memory, from the bottom: tables of Internal.bin, tables of the current bank, waves of the current patch. */
#include "ui.h"
#include "modjv80.h"
#include "patch.h"
#include "fs.h"
#include "remote_proto.h"
#ifndef VA_HOST
#include "varios.h"
#endif

#ifndef MJ_ARENA_MAX
#define MJ_ARENA_MAX (40u << 20)
#endif

#define DIR_PATH    "B:\\ROM\\JV\\"
#define INTERNAL    "INT Internal.bin"
#define HEADER      48
#define MULTI_SIZE  60
#define SAMPLE_SIZE 20
#define BLOCK       (1u << 20)
#define MAX_WAVES   (4 * MJ_ZONES)
_Static_assert(MAX_WAVES >= MJ_RHYTHM_KEYS, "a rhythm set may use a wave on every key");
_Static_assert(sizeof(struct mj_rset) == MJ_RSET_SIZE, "struct mj_rset has padding");

struct bank {
    char path[MJ_PATH];
    char name[MJ_BANK_NAME + 1];
    uint32_t nmulti, nsample, npatch, nrhythm, rate, audio, audio_size;
    const uint8_t *multi, *sample, *patch, *rhythm;
};

/* where a patch's waves and record come from: the extra data of the patch bank (sdk/patch.h). Only bytes. */
struct source_ref {
    uint8_t kind;                       /* 1 = the record kept here, 2 = patch number of the file */
    uint8_t spare, patch_lo, patch_hi;
    char file[MJ_NAME];
    uint8_t record[MJ_PATCH_SIZE];
};

struct mj_loaded mj_cur;
volatile int mj_ready;
volatile uint32_t mj_blocks;
volatile uint32_t mj_loads;
volatile uint8_t mj_state;
volatile uint8_t mj_rhythm;
volatile uint8_t mj_named;
char mj_name[13] = "Init";
static const uint8_t *edit_set;         /* the chosen rhythm set in the bank tables, 0 = a patch is chosen */
volatile uint8_t mj_percent;
volatile uint32_t mj_listrev;
const char *volatile mj_error = "";
struct mj_bank_file mj_banks[MJ_MAX_BANKS];
volatile int mj_nbanks, mj_bank, mj_npatches, mj_patchno;
char mj_bank_name[MJ_BANK_NAME + 1];
uint32_t mj_used_bytes, mj_total_bytes;

static uint8_t *arena;
static uint32_t used, internal_mark, bank_mark;
static struct bank internal, other, *current;  /* current: the tables the patch in the edit buffer takes waves from */
static char other_file[MJ_NAME];        /* what `other` holds, "" = nothing */
static char source[MJ_NAME];            /* the file `current` comes from */
static int have_internal;
static struct mj_wave waves[MAX_WAVES];
#define EXP_BYTES   0x7C00u             /* exponent table of one block, at block + 0x400 */
static uint8_t exps[EXP_BYTES];
static const struct bank *exp_bank;     /* what exps[] holds */
static uint32_t exp_block;

/* requests: each writer stores the value, then bumps the serial */
static volatile int req_patch, req_bank, req_pbank, req_program;
static volatile uint32_t serial_patch, serial_bank, serial_program, serial_waves, serial_revert, serial_ref;
static uint32_t done_patch, done_bank, done_program, done_waves, done_revert, done_ref;
static struct source_ref req_ref;

/* ---------- helpers ---------- */

uint32_t mj_udiv(uint32_t n, uint32_t d)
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

int mj_len(const char *s) { int n = 0; while (s[n]) n++; return n; }
static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static uint32_t le16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t le32(const uint8_t *p) { return le16(p) | le16(p + 2) << 16; }

static void copy(char *to, const char *from, int size)
{
    int i = 0;
    for (; i < size - 1 && from[i]; i++) to[i] = from[i];
    to[i] = 0;
}

static void bytes(void *to, const void *from, uint32_t n)
{
    volatile uint8_t *t = to;                   /* volatile: no memcpy from the compiler */
    const uint8_t *f = from;
    while (n--) *t++ = *f++;
}

static int compare(const char *a, const char *b)
{
    int i = 0;
    while (a[i] && lower(a[i]) == lower(b[i])) i++;
    return lower((unsigned char)a[i]) - lower((unsigned char)b[i]);
}

/* ---------- memory ---------- */

static void *alloc(uint32_t n)
{
    n = (n + 3u) & ~3u;
    if (n > mj_total_bytes - used) return 0;
    void *p = arena + used;
    used += n;
    mj_used_bytes = used;
    return p;
}

static void release(uint32_t mark) { used = mark; mj_used_bytes = used; }

/* ---------- files ---------- */

struct stream { int fd; uint32_t pos; const char *path; };

static int s_open(struct stream *s, const char *path)
{
    s->path = path;
    s->pos = 0;
    s->fd = va_fs_open(path);
    return s->fd < 0 ? -1 : 0;
}

static int s_read(struct stream *s, void *buf, uint32_t n)
{
    int got = va_fs_read(s->fd, buf, (int)n);
    if (got > 0) s->pos += (uint32_t)got;
    return got == (int)n ? 0 : -1;
}

static int s_goto(struct stream *s, uint32_t pos)
{
    static uint8_t skip[2048];
    if (pos == s->pos) return 0;
    if (va_fs_seek(s->fd, (int)pos, VA_SEEK_SET) == (int)pos) {
        s->pos = pos;
        return 0;
    }
    /* seek did not do it: read forward (reopening to go back) */
    if (pos < s->pos) {
        va_fs_close(s->fd);
        if (s_open(s, s->path)) return -1;
    }
    while (s->pos < pos) {
        uint32_t n = pos - s->pos > sizeof skip ? sizeof skip : pos - s->pos;
        if (s_read(s, skip, n)) return -1;
    }
    return 0;
}

/* ---------- banks ---------- */

static void scan(void)
{
    int n = 0;
    void *d = va_fs_opendir(DIR_PATH);
    if (!d) return;
    for (int guard = 0; guard < 4096 && n < MJ_MAX_BANKS; guard++) {
        const uint8_t *de = va_fs_readdir(d);
        if (!de) break;
        uint32_t l = VA_DE_NAMELEN(de);
        if (l < 4 || l >= MJ_NAME) continue;
        static char name[MJ_NAME];
        for (uint32_t i = 0; i < l; i++) name[i] = VA_DE_NAME(de)[i];
        name[l] = 0;
        if (name[0] == '.' || compare(name + l - 4, ".bin")) continue;
        /* Internal.bin first, the others by name */
        int top = !compare(name, INTERNAL), at = n;
        while (at > 0 && compare(mj_banks[at - 1].file, INTERNAL) && (top || compare(name, mj_banks[at - 1].file) < 0)) {
            bytes(&mj_banks[at], &mj_banks[at - 1], sizeof mj_banks[0]);
            at--;
        }
        copy(mj_banks[at].file, name, MJ_NAME);
        n++;
    }
    va_fs_closedir(d);
    mj_nbanks = n;
    mj_listrev++;
}

int mj_loading(void) { return mj_state == MJ_LOADING; }

/* reads the header and the three tables of a file into sample memory; 0 = ok */
static int open_bank(struct bank *b, const char *file)
{
    static uint8_t h[HEADER];
    struct stream s;
    copy(b->path, DIR_PATH, MJ_PATH);
    copy(b->path + mj_len(b->path), file, MJ_PATH - mj_len(b->path));
    if (s_open(&s, b->path)) { mj_error = "File not found"; return -1; }
    int bad = s_read(&s, h, HEADER) || h[0] != 'M' || h[1] != 'J' || h[2] != 'C' || h[3] != '1';
    if (!bad) {
        b->nmulti = le16(h + 4);
        b->nsample = le16(h + 6);
        b->npatch = le16(h + 8);
        b->rate = le16(h + 10) * 100u;
        b->nrhythm = le16(h + 14);
        for (int i = 0; i < MJ_BANK_NAME; i++) b->name[i] = (char)h[16 + i];
        b->name[MJ_BANK_NAME] = 0;
        uint32_t multi_at = le32(h + 32), sample_at = le32(h + 36), patch_at = le32(h + 40);
        b->audio = le32(h + 44);
        bad = le16(h + 12) != MJ_PATCH_SIZE || !b->nmulti || b->nmulti > 1024 || !b->nsample || b->nsample > 8192 ||
              !b->npatch || b->npatch > 512 || b->nrhythm > MJ_MAX_SETS || !b->rate || multi_at != HEADER ||
              sample_at != multi_at + b->nmulti * MULTI_SIZE || patch_at != sample_at + b->nsample * SAMPLE_SIZE;
        uint32_t rhythm_at = patch_at + b->npatch * MJ_PATCH_SIZE, tables_end = rhythm_at + b->nrhythm * MJ_RSET_SIZE;
        bad = bad || b->audio < tables_end || b->audio > tables_end + 3;
        if (!bad) {
            uint32_t size = b->audio - HEADER;
            uint8_t *t = alloc(size);
            if (!t) { mj_error = "No memory"; va_fs_close(s.fd); return -1; }
            bad = s_read(&s, t, size);
            b->multi = t;
            b->sample = t + (sample_at - HEADER);
            b->patch = t + (patch_at - HEADER);
            b->rhythm = t + (rhythm_at - HEADER);
        }
    }
    va_fs_close(s.fd);
    if (bad) { mj_error = "Bad file"; return -1; }
    return 0;
}

static void silence(void)
{
    mj_ready = 0;
    mj_loads++;
#ifndef VA_HOST
    /* nothing may play from memory that is about to be reused: wait until the render has seen mj_ready = 0 */
    uint32_t from = mj_blocks;
    for (uint32_t spin = 0; spin < 20000000u && mj_blocks - from < 2; spin++) { }
#endif
}

/* makes the tables of a file the current ones (call after silence()) */
static int use_source(const char *file)
{
    current = 0;
    edit_set = 0;                       /* it may point into tables that are about to go */
    if (have_internal && !compare(file, INTERNAL)) {
        current = &internal;
    } else if (other_file[0] && !compare(file, other_file)) {
        current = &other;
    } else {
        other_file[0] = 0;
        release(internal_mark);
        if (!open_bank(&other, file)) {
            copy(other_file, file, MJ_NAME);
            current = &other;
        }
        bank_mark = used;
    }
    if (!current) { source[0] = 0; return -1; }
    copy(source, file, MJ_NAME);
    return 0;
}

/* chooses a bank; no patch of it is loaded yet. 0 = ok */
static int select_bank(int n)
{
    if (n < 0 || n >= mj_nbanks) return -1;
    silence();
    release(bank_mark);
    edit_set = 0;
    mj_bank = n;
    mj_npatches = 0;
    mj_bank_name[0] = 0;
    mj_listrev++;
    if (use_source(mj_banks[n].file)) { mj_state = MJ_ERROR; return -1; }
    copy(mj_bank_name, current->name, sizeof mj_bank_name);
    mj_npatches = (int)(current->npatch + current->nrhythm);       /* the sets follow the patches */
    mj_listrev++;
    return 0;
}

void mj_patch_name(int patch, char *out)
{
    int i = 0;
    const uint8_t *p = 0;
    if (patch >= 0 && patch < mj_npatches) {
        if (current && !compare(source, mj_banks[mj_bank].file))
            p = (uint32_t)patch < current->npatch ? current->patch + (uint32_t)patch * MJ_PATCH_SIZE
                : current->rhythm + ((uint32_t)patch - current->npatch) * MJ_RSET_SIZE;
    }
    if (p) for (; i < 12; i++) out[i] = (char)p[i];
    out[i] = 0;
}

/* ---------- waves ---------- */

struct job { const struct bank *b; uint32_t id; };

static void reverse(int16_t *d, uint32_t n)
{
    for (uint32_t i = 0, j = n; i + 1 < j; i++) {
        int16_t t = d[i];
        d[i] = d[--j];
        d[j] = t;
    }
}

/* Reads one sample and decodes it to 16 bit. Loop types: 0 forward, 1 ping-pong (unrolled to a forward loop),
 * 2 one-shot, 4 / 5 / 6 reversed one-shot (the emulated JV-880 plays 4 and 5 once through too).
 *
 * Ping-pong is not a mirror image of the audio. The chip reads the deltas backwards and goes on adding them, each
 * end of the loop twice (Nuked-SC55, pcm.cpp), so behind frame k of the way back stands 2 end - audio[k - 1].
 * The deltas of such a loop sum to zero, which makes the period of twice the loop close. */
static int load_wave(struct stream *s, const struct bank *b, uint32_t id, struct mj_wave *w)
{
    const uint8_t *r = b->sample + id * SAMPLE_SIZE;
    uint32_t start = le32(r), loop = le32(r + 4), end = le32(r + 8);
    int type = r[12];
    uint32_t low = loop < start ? loop : start;
    if (low > end || start > end || loop > end || (low >> 20) != (end >> 20) || (low & (BLOCK - 1)) < 0x8000u) {
        mj_error = "Bad sample";
        return -1;
    }
    uint32_t aligned = low & ~15u, frames = ((end - aligned) >> 4) + 1;
    uint32_t block = aligned & ~(BLOCK - 1);
    uint32_t first = (aligned - block - 0x8000u) >> 4;      /* nibble number in the exponent table */
    int pingpong = type == 1;

    uint32_t decoded = 16u * frames;
    uint32_t span = end - loop;
    /* room for the decoded audio, or for the unrolled ping-pong loop, and the guard frame */
    uint32_t room = decoded + (pingpong ? span + 1 : 0) + 4;
    int16_t *d = alloc(room * 2);
    if (!d) { mj_error = "No memory"; return -1; }
    if (exp_bank != b || exp_block != block) {
        exp_bank = 0;
        if (s_goto(s, b->audio + block + 0x400u) || s_read(s, exps, EXP_BYTES)) goto bad;
        exp_bank = b;
        exp_block = block;
    }
    /* the deltas go to the upper half of the destination and are expanded forwards */
    uint8_t *raw = (uint8_t *)d + decoded;
    if (s_goto(s, b->audio + aligned) || s_read(s, raw, decoded)) goto bad;
    int32_t acc = 0;
    for (uint32_t f = 0; f < frames; f++) {
        uint32_t n = first + f;
        int e = exps[n >> 1] >> ((n & 1) << 2) & 15;
        for (uint32_t i = 16 * f; i < 16 * f + 16; i++) {
            acc += (int32_t)((uint32_t)(int32_t)(int8_t)raw[i] << e);
            int32_t v = acc >> 1;                           /* 24-bit output is acc << 7; keep the top 16 bits */
            d[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        }
    }

    uint32_t from = start - aligned, ls = loop - aligned, len = end - aligned + 1;
    w->looped = type < 2 && loop < end;
    if (type >= 4) {                                        /* reversed */
        len -= from;
        for (uint32_t i = 0; i < len; i++) d[i] = d[i + from];
        reverse(d, len);
        from = ls = 0;
    }
    if (w->looped && pingpong) {                            /* append the way back */
        int32_t top = d[len - 1];
        uint32_t out = len;
        for (uint32_t k = len; k-- > ls; ) {
            int32_t v = 2 * top - (k ? d[k - 1] : 0);
            d[out++] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        }
        len = out;
    }
    if (!w->looped) ls = from;
    d[len] = w->looped ? d[ls] : 0;
    uint32_t base = ls < from ? ls : from;                  /* the loop may begin before the sample does */
    w->data = d + base;
    w->start = from - base;
    w->loop_start = ls - base;
    w->loop_end = len - base;
    w->root = r[13] & 127;
    w->volume = r[14] & 127;
    /* 1024 = in tune, 0.1 cent steps, larger = the sample is flat. The loop has its own correction on top. */
    w->tune = (int32_t)le16(r + 16) - 1024;
    w->loop_tune = (int32_t)le16(r + 18) - 1024;
    release((uint32_t)((uint8_t *)(d + len + 1) - arena + 3) & ~3u);
    return 0;
bad:
    mj_error = "Read error";
    return -1;
}

static int newer_request(void)
{
    return serial_patch != done_patch || serial_bank != done_bank || serial_program != done_program ||
           serial_waves != done_waves || serial_revert != done_revert || serial_ref != done_ref;
}

/* A rhythm set has no common part (the JV-80 takes effects from the performance). Chosen here: a short room, no
 * chorus; the effect pages change it. */
static void rhythm_common(struct mj_patch *p, const uint8_t *set)
{
    for (volatile uint8_t *z = (volatile uint8_t *)p; z < (volatile uint8_t *)(p + 1); z++) *z = 0;
    for (int i = 0; i < 12; i++) p->name[i] = (char)set[i];
    p->c.reverb_level = 64;
    p->c.reverb_time = 64;
    p->c.patch_level = 127;
    p->c.patch_pan = 64;
}

/* the wave of a tone: its multisample, in the card's own file or among the internal waves; 0 = none */
static const uint8_t *multisample(const struct mj_tone *tone, const struct bank **b)
{
    if (!tone->tone_switch) return 0;
    /* group 0 = internal waves; 1 (expansion) and 2 (PCM card) only occur for the card's own waves */
    *b = tone->wave_group ? current : have_internal ? &internal : 0;
    if (!*b || tone->wave_number >= (*b)->nmulti) return 0;
    return (*b)->multi + (uint32_t)tone->wave_number * MULTI_SIZE;
}

/* zone k of a multisample joins the zones z, and its sample the load jobs; 0 = the zone is unused */
static int add_zone(struct mj_zones *z, const struct bank *b, const uint8_t *m, int k, struct job *job, int *njobs)
{
    uint32_t id = le16(m + 28 + 2 * k);
    if (id >= b->nsample) return 0;
    int j = 0;
    while (j < *njobs && (job[j].b != b || job[j].id != id)) j++;
    if (j == *njobs) {
        if (j >= MAX_WAVES) return 0;
        job[j].b = b, job[j].id = id, (*njobs)++;
    }
    z->hikey[z->n] = m[12 + k];
    z->wave[z->n] = &waves[j];
    z->n++;
    return 1;
}

/* the patch bank's name buffer follows the edit buffer */
static void take_name(void)
{
    for (int i = 0; i < 12; i++) mj_name[i] = mj_edit.name[i] ? mj_edit.name[i] : ' ';
    mj_name[12] = 0;
}

/* puts patch n of the chosen bank into the edit buffer; 0 = ok */
static int fetch_patch(int n)
{
    if (n < 0 || n >= mj_npatches) return -1;
    const uint8_t *record = 0;
    const char *file = mj_banks[mj_bank].file;
    silence();
    release(bank_mark);
    if (use_source(file)) { mj_state = MJ_ERROR; return -1; }
    if (!record && (uint32_t)n >= current->npatch)
        edit_set = current->rhythm + ((uint32_t)n - current->npatch) * MJ_RSET_SIZE;
    else if (!record)
        record = current->patch + (uint32_t)n * MJ_PATCH_SIZE;
    mj_patchno = n;
    mj_rhythm = edit_set != 0;
    if (edit_set) rhythm_common(&mj_edit, edit_set);
    else bytes(&mj_edit, record, MJ_PATCH_SIZE);
    mj_named = 0;
    take_name();
    mj_params_view();
    return 0;
}

/* loads the waves the edit buffer asks for and lets it play */
static void load_waves(void)
{
    static struct job job[MAX_WAVES];
    static struct mj_loaded next;
    if (!current) return;
    silence();
    release(bank_mark);
    exp_bank = 0;
    mj_state = MJ_LOADING;
    mj_percent = 0;
    bytes(&next.patch, &mj_edit, MJ_PATCH_SIZE);
    next.rate = current->rate;

    int njobs = 0;
    for (int t = 0; t < 4; t++) {
        const struct bank *b;
        const uint8_t *m = multisample(&next.patch.t[t], &b);
        next.tone[t].n = 0;
        next.tone_rate[t] = current->rate;
        if (!m) continue;
        next.tone_rate[t] = b->rate;
        for (int k = 0; k < MJ_ZONES; k++) add_zone(&next.tone[t], b, m, k, job, &njobs);
    }
    next.rhythm = edit_set != 0;
    if (edit_set) bytes(&next.set, edit_set, MJ_RSET_SIZE);
    for (int i = 0; i < MJ_RHYTHM_KEYS; i++) {
        const struct bank *b;
        const uint8_t *m = edit_set ? multisample(&next.set.key[i].t, &b) : 0;
        next.key[i].n = 0;
        next.key_rate[i] = current->rate;
        if (!m) continue;
        next.key_rate[i] = b->rate;
        /* only the zone the key plays: the first that reaches its source key, else the last one used */
        int use = -1;
        for (int k = 0; k < MJ_ZONES && le16(m + 28 + 2 * k) < b->nsample; k++) {
            use = k;
            if (m[12 + k] >= next.set.key[i].source_key) break;
        }
        if (use >= 0) add_zone(&next.key[i], b, m, use, job, &njobs);
    }

    /* by file, then in file order: backward seeks may be slow */
    static uint8_t order[MAX_WAVES];
    for (int i = 0; i < njobs; i++) {
        uint32_t key = le32(job[i].b->sample + job[i].id * SAMPLE_SIZE);
        int at = i;
        while (at > 0) {
            const struct job *p = &job[order[at - 1]];
            if (p->b < job[i].b || (p->b == job[i].b && le32(p->b->sample + p->id * SAMPLE_SIZE) <= key)) break;
            order[at] = order[at - 1];
            at--;
        }
        order[at] = (uint8_t)i;
    }
    struct stream s;
    const struct bank *open = 0;
    int failed = 0;
    for (int i = 0; i < njobs && !failed; i++) {
        const struct job *j = &job[order[i]];
        if (j->b != open) {
            if (open) va_fs_close(s.fd);
            open = 0;
            if (s_open(&s, j->b->path)) { mj_error = "File not found"; failed = 1; break; }
            open = j->b;
        }
        failed = load_wave(&s, j->b, j->id, &waves[order[i]]);
        mj_percent = (uint8_t)mj_udiv((uint32_t)(i + 1) * 99u, (uint32_t)njobs);
        va_load_set(mj_percent);                        /* the menu's "Loading... NN%" */
        if (newer_request()) break;                         /* give up: the newer request loads again */
    }
    if (open) va_fs_close(s.fd);
    if (failed) { mj_state = MJ_ERROR; return; }
    if (newer_request()) return;
    bytes(&mj_cur, &next, sizeof next);
    bytes(&mj_cur.patch, &mj_edit, MJ_PATCH_SIZE);          /* with what was changed during the load */
    mj_percent = 100;
    mj_state = MJ_OK;
    mj_ready = 1;
    mj_patch_loads++;
}

volatile uint32_t mj_patch_loads;

/* ---------- requests ---------- */

void mj_request_patch(int patch) { mj_params_patch(); req_patch = patch; serial_patch++; }
void mj_request_bank(int bank) { mj_params_patch(); req_bank = bank; serial_bank++; }
void mj_request_program(int bank, int patch)
{
    /* the patch that is playing, asked for again, keeps its settings */
    if (!(mj_ready && !mj_named && patch == mj_patchno && (bank < 0 || bank == mj_bank))) mj_params_patch();
    req_pbank = bank;
    req_program = patch;
    serial_program++;
}
void mj_request_waves(void) { serial_waves++; }
void mj_request_revert(void) { mj_params_patch(); serial_revert++; }

/* ---------- patches of our bank (sdk/patch.h) ---------- */

void mj_rename(void)                    /* mj_name -> the playing patch */
{
    for (int i = 0; i < 12; i++) {
        mj_edit.name[i] = mj_name[i];
        mj_cur.patch.name[i] = mj_name[i];
    }
}

static const char internal_name[] = INTERNAL;

/* factory patch i: every fourth patch of the internal bank, by reference. Nothing of Roland's is in the program. */
void mj_factory_patch(int i, char *name, uint8_t *values, uint8_t *extra)
{
    (void)values;
    struct source_ref *r = (struct source_ref *)extra;
    int n = i * 4;
    r->kind = 2;
    r->patch_lo = (uint8_t)n;
    for (int k = 0; internal_name[k]; k++) r->file[k] = internal_name[k];
    if (have_internal && (uint32_t)n < internal.npatch) {
        const uint8_t *p = internal.patch + (uint32_t)n * MJ_PATCH_SIZE;
        for (int k = 0; k < 12; k++) name[k] = (char)p[k];
    } else {
        char *p = name;
        const char *w = "Internal ";
        while (*w) *p++ = *w++;
        va_dec(p, (uint32_t)n + 1);
    }
}

/* loading a patch: the loader gets the request, the knobs of the bank's values follow */
void mj_apply_patch(const uint8_t *v, const uint8_t *extra, int extra_len)
{
    if (extra_len >= (int)sizeof req_ref) {
        bytes(&req_ref, extra, sizeof req_ref);
        req_ref.file[MJ_NAME - 1] = 0;
        serial_ref++;
    }
    for (int p = 0; p < P_TONE; p++) mj_set(p, v[p]);
}

int mj_capture_patch(uint8_t *extra)
{
    struct source_ref *r = (struct source_ref *)extra;
    if (!source[0] || mj_state != MJ_OK || mj_rhythm) return -1;
    for (unsigned i = 0; i < sizeof *r; i++) extra[i] = 0;
    r->kind = 1;
    copy(r->file, source, MJ_NAME);
    mj_rename();
    bytes(r->record, &mj_edit, MJ_PATCH_SIZE);
    return (int)sizeof *r;
}

_Static_assert(sizeof(struct source_ref) == 4 + MJ_NAME + MJ_PATCH_SIZE, "params.c sizes the bank by this");

static void load_ref(void)
{
    static struct source_ref r;
    bytes(&r, &req_ref, sizeof r);
    if (r.kind == 2) {                          /* a patch of a file: as if chosen from the list */
        for (int i = 0; i < mj_nbanks; i++) {
            if (compare(mj_banks[i].file, r.file)) continue;
            int n = r.patch_lo | r.patch_hi << 8;
            if (select_bank(i)) return;
            if (!fetch_patch(n)) load_waves();
            return;
        }
        mj_error = "No such file";
        mj_state = MJ_ERROR;
        return;
    }
    if (r.kind != 1) return;
    silence();
    release(bank_mark);
    if (use_source(r.file)) { mj_state = MJ_ERROR; return; }
    edit_set = 0;
    mj_rhythm = 0;
    bytes(&mj_edit, r.record, MJ_PATCH_SIZE);
    mj_named = 1;
    mj_rename();
    mj_params_view();
    load_waves();
}

/* the first patch of the chosen bank that there is */
static void load_first(void)
{
    if (!fetch_patch(0)) load_waves();
    else mj_state = MJ_ERROR;
}

static void start(void)
{
    for (uint32_t size = MJ_ARENA_MAX; size >= (4u << 20); size -= 4u << 20) {
        arena = va_fw_malloc(size);
        /* the allocator carves from the top of the heap, next to the boot stack: leave the last 256 KB alone */
        if (arena) { mj_total_bytes = size - 0x40000u; break; }
    }
    if (!arena) { mj_error = "No memory"; mj_state = MJ_ERROR; return; }
    scan();
    if (!mj_nbanks) { mj_error = "No ROM\\JV files"; mj_state = MJ_ERROR; return; }
    if (!compare(mj_banks[0].file, INTERNAL)) have_internal = !open_bank(&internal, INTERNAL);
    if (have_internal) copy(source, INTERNAL, MJ_NAME);
    if (!have_internal) release(0);
    internal_mark = bank_mark = used;
}

void mj_service(void)
{
    static int started;
    if (!started) {
        started = 1;
        start();
    }
    if (!arena || !mj_nbanks) return;
    for (int guard = 0; guard < 8 && newer_request(); guard++) {
        if (serial_bank != done_bank) {
            done_bank = serial_bank;
            if (!select_bank(req_bank)) load_first();
        } else if (serial_program != done_program) {
            done_program = serial_program;
            int bank = req_pbank, patch = req_program, changed = 0;
            if (bank >= 0 && (bank != mj_bank || !mj_npatches)) {
                if (select_bank(bank)) continue;
                changed = 1;
            }
            if (!changed && mj_ready && !mj_named && patch == mj_patchno) continue;
            if (!fetch_patch(patch)) load_waves();
            else if (changed) load_first();                 /* a bank without that patch */
        } else if (serial_patch != done_patch) {
            done_patch = serial_patch;
            if (!fetch_patch(req_patch)) load_waves();
        } else if (serial_ref != done_ref) {
            done_ref = serial_ref;
            load_ref();
        } else if (serial_revert != done_revert) {
            done_revert = serial_revert;
            if (!fetch_patch(mj_patchno)) load_waves();
        } else if (serial_waves != done_waves) {
            done_waves = serial_waves;
            load_waves();
        }
    }
    /* a request can cancel a load without starting another one: load again */
    if (mj_state == MJ_LOADING && !newer_request()) load_waves();
}

/* a sound is loading or asked for (the menu shows "Loading...", the runtime holds MIDI back) */
int mj_busy(void) { return newer_request() || mj_state == MJ_LOADING; }
