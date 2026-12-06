/* SoundFont 2 reader. At open only the headers (the pdta list) are read; sf2_load() then reads just the
 * sample data the chosen preset uses. Modulator lists (pmod, imod) are ignored: the engine applies the
 * SoundFont default modulators itself. Integer code only, see loader.h. */
#include "loader.h"

#define PHDR 38
#define BAG  4
#define GEN  4
#define INST 22
#define SHDR 46
#define PAD_FRAMES 8                    /* silence after every sample block, for interpolation */
#define MAX_BLOCK  (64u << 20)

static struct {
    struct ms_stream s;
    uint32_t smpl_pos, smpl_frames;
    const uint8_t *phdr, *pbag, *pgen, *inst, *ibag, *igen, *shdr;
    uint32_t nphdr, npbag, npgen, ninst, nibag, nigen, nshdr;
    int npresets;
} F;

static uint16_t order[MS_MAX_PRESETS];          /* preset list sorted by bank, program */

static int tag(const uint8_t *p, const char *t) { return p[0] == (uint8_t)t[0] && p[1] == (uint8_t)t[1] &&
                                                         p[2] == (uint8_t)t[2] && p[3] == (uint8_t)t[3]; }

static uint32_t key_of(int raw)
{
    const uint8_t *h = F.phdr + (uint32_t)raw * PHDR;
    return le16(h + 22) << 16 | le16(h + 20);           /* bank, program */
}

static void sort_presets(void)
{
    for (int i = 0; i < F.npresets; i++) order[i] = (uint16_t)i;
    for (int gap = F.npresets / 2; gap > 0; gap /= 2)
        for (int i = gap; i < F.npresets; i++) {
            uint16_t v = order[i];
            uint32_t k = key_of(v);
            int j = i;
            for (; j >= gap && key_of(order[j - gap]) > k; j -= gap) order[j] = order[j - gap];
            order[j] = v;
        }
}

static int parse_pdta(const uint8_t *p, uint32_t size)
{
    static const struct { char id[5]; uint8_t rec; } want[9] = {
        { "phdr", PHDR }, { "pbag", BAG }, { "pmod", 10 }, { "pgen", GEN }, { "inst", INST },
        { "ibag", BAG }, { "imod", 10 }, { "igen", GEN }, { "shdr", SHDR } };
    const uint8_t *data[9] = { 0 };
    uint32_t count[9] = { 0 };
    uint32_t o = 0;
    while (o + 8 <= size) {
        uint32_t len = le32(p + o + 4);
        if (len > size - o - 8) return -1;
        for (int i = 0; i < 9; i++)
            if (tag(p + o, want[i].id)) {
                data[i] = p + o + 8;
                count[i] = ms_udiv(len, want[i].rec);
            }
        o += 8 + len + (len & 1);
    }
    if (count[0] < 2 || count[1] < 1 || count[3] < 1 || count[4] < 1 || count[5] < 1 || count[7] < 1 || count[8] < 1)
        return -1;
    F.phdr = data[0]; F.nphdr = count[0];
    F.pbag = data[1]; F.npbag = count[1];
    F.pgen = data[3]; F.npgen = count[3];
    F.inst = data[4]; F.ninst = count[4];
    F.ibag = data[5]; F.nibag = count[5];
    F.igen = data[7]; F.nigen = count[7];
    F.shdr = data[8]; F.nshdr = count[8];
    return 0;
}

static int open_headers(void)
{
    uint8_t h[12];
    if (ms_read(&F.s, h, 12) || !tag(h, "RIFF") || !tag(h + 8, "sfbk")) { ms_fail("Not an SF2"); return MS_FAILED; }
    uint32_t pdta_pos = 0, pdta_size = 0;
    uint32_t pos = 12;
    for (int guard = 0; guard < 16 && !(pdta_size && F.smpl_frames); guard++) {
        if (ms_goto(&F.s, pos) || ms_read(&F.s, h, 8)) break;
        uint32_t len = le32(h + 4);
        if (tag(h, "LIST") && len >= 4 && !ms_read(&F.s, h + 8, 4)) {
            if (tag(h + 8, "pdta")) { pdta_pos = pos + 12; pdta_size = len - 4; }
            if (tag(h + 8, "sdta")) {
                uint8_t s[8];
                uint32_t at = pos + 12;
                if (!ms_read(&F.s, s, 8) && tag(s, "smpl")) {
                    F.smpl_pos = at + 8;
                    F.smpl_frames = le32(s + 4) / 2;
                }
            }
        }
        if (len > 0x7FFFFFF0u - pos) break;
        pos += 8 + len + (len & 1);
    }
    if (!pdta_size || !F.smpl_frames || pdta_size > MAX_BLOCK) { ms_fail("Bad SF2"); return MS_FAILED; }
    uint8_t *p = ms_alloc(pdta_size);
    if (!p) { ms_fail("Out of memory"); return MS_FAILED; }
    if (ms_goto(&F.s, pdta_pos)) { ms_fail("Seek error"); return MS_FAILED; }
    for (uint32_t done = 0; done < pdta_size;) {
        uint32_t n = pdta_size - done > 0x8000u ? 0x8000u : pdta_size - done;
        if (ms_read(&F.s, p + done, n)) { ms_fail("Read error"); return MS_FAILED; }
        done += n;
        if (ms_progress(done, pdta_size)) return MS_CANCEL;
    }
    if (parse_pdta(p, pdta_size)) { ms_fail("Bad SF2"); return MS_FAILED; }
    return 0;
}

int sf2_open(const char *path, int *npresets)
{
    ms_close(&F.s);
    F.smpl_frames = 0;
    F.npresets = 0;
    *npresets = 0;
    if (ms_open(&F.s, path)) { ms_fail("Cannot open"); return MS_FAILED; }
    int r = open_headers();
    ms_close(&F.s);                             /* reopened by sf2_load */
    if (r) return r;
    uint32_t n = F.nphdr - 1;                   /* the last record is the terminator */
    F.npresets = (int)(n > MS_MAX_PRESETS ? MS_MAX_PRESETS : n);
    sort_presets();
    *npresets = F.npresets;
    return 0;
}

void sf2_preset_name(int preset, char *out)
{
    out[0] = 0;
    if (preset < 0 || preset >= F.npresets) return;
    const uint8_t *h = F.phdr + (uint32_t)order[preset] * PHDR;
    int i = 0;
    for (; i < 20 && h[i]; i++) out[i] = h[i] >= 32 && h[i] < 127 ? (char)h[i] : '?';
    out[i] = 0;
}

void sf2_preset_number(int preset, int *bank, int *program)
{
    *bank = *program = 0;
    if (preset < 0 || preset >= F.npresets) return;
    uint32_t k = key_of(order[preset]);
    *bank = (int)(k >> 16);
    *program = (int)(k & 0xFFFF);
}

/* ---------- zones -> regions ---------- */

struct zone { int16_t gen[G_COUNT]; uint8_t set[G_COUNT]; };

static void zone_clear(struct zone *z) { ms_zero(z, sizeof *z); }

/* applies the generators [first, last) of a gen list; returns 1 if the zone ends in the terminal generator */
static int zone_read(struct zone *z, const uint8_t *list, uint32_t count, uint32_t first, uint32_t last,
                     int terminal)
{
    int found = 0;
    for (uint32_t g = first; g < last && g < count; g++) {
        const uint8_t *r = list + g * GEN;
        uint32_t op = le16(r);
        if (op >= G_COUNT) continue;
        z->gen[op] = (int16_t)le16(r + 2);
        z->set[op] = 1;
        if ((int)op == terminal) found = 1;
    }
    return found;
}

static void range_of(const struct zone *z, int op, int *lo, int *hi)
{
    if (!z->set[op]) return;
    int a = z->gen[op] & 0xFF, b = (z->gen[op] >> 8) & 0xFF;
    if (a > *lo) *lo = a;
    if (b < *hi) *hi = b;
}

static int clamp16(int v) { return v < -32768 ? -32768 : v > 32767 ? 32767 : v; }

/* sample ranges used by the regions, in frames of the smpl chunk; filled by collect() */
static struct span { uint32_t start, end; } spans[MS_MAX_REGIONS], blocks[MS_MAX_SAMPLES];
static uint32_t block_at[MS_MAX_SAMPLES];       /* offset of each block in the loaded memory, in frames */
static struct zone zg, zl, zp, zpg;             /* instrument global / local, preset local / global */

static void make_region(struct ms_region *r, struct span *sp, const struct zone *iz, const struct zone *pz,
                        const struct zone *pg, int klo, int khi, int vlo, int vhi, const uint8_t *sh)
{
    ms_region_defaults(r);
    for (int op = 0; op < G_COUNT; op++) if (iz->set[op]) r->gen[op] = iz->gen[op];
    /* preset level: added to the instrument values; a few generators are instrument-only */
    for (int op = 0; op < G_COUNT; op++) {
        if (op <= G_START_C || op == G_END_C || op == G_STARTLOOP_C || op == G_ENDLOOP_C || op == G_KEYRANGE ||
            op == G_VELRANGE || op == G_KEYNUM || op == G_VELOCITY || op == G_SAMPLEMODES || op == G_EXCLUSIVE ||
            op == G_ROOT || op == G_INSTRUMENT || op == G_SAMPLEID)
            continue;
        const struct zone *z = pz->set[op] ? pz : pg->set[op] ? pg : 0;
        if (z) r->gen[op] = (int16_t)clamp16(r->gen[op] + z->gen[op]);
    }
    r->lokey = (uint8_t)klo; r->hikey = (uint8_t)khi;
    r->lovel = (uint8_t)vlo; r->hivel = (uint8_t)vhi;
    r->flags = MS_R_SF2;

    int64_t start = (int64_t)le32(sh + 20) + r->gen[G_START] + (int64_t)r->gen[G_START_C] * 32768;
    int64_t end = (int64_t)le32(sh + 24) + r->gen[G_END] + (int64_t)r->gen[G_END_C] * 32768;
    int64_t ls = (int64_t)le32(sh + 28) + r->gen[G_STARTLOOP] + (int64_t)r->gen[G_STARTLOOP_C] * 32768;
    int64_t le = (int64_t)le32(sh + 32) + r->gen[G_ENDLOOP] + (int64_t)r->gen[G_ENDLOOP_C] * 32768;
    if (start < 0) start = 0;
    if (end > F.smpl_frames) end = F.smpl_frames;
    if (end < start) end = start;
    int mode = r->gen[G_SAMPLEMODES] & 3;
    r->loop_mode = (uint8_t)(mode == 1 ? MS_LOOP_ALWAYS : mode == 3 ? MS_LOOP_RELEASE : MS_LOOP_NONE);
    if (ls < start || le > end || le - ls < 2) r->loop_mode = MS_LOOP_NONE, ls = start, le = end;
    sp->start = (uint32_t)start;
    sp->end = (uint32_t)end;
    r->end = (uint32_t)(end - start);
    r->loop_start = (uint32_t)(ls - start);
    r->loop_end = (uint32_t)(le - start);
    r->rate = le32(sh + 36);
    if (r->rate < 400 || r->rate > 384000) r->rate = 44100;
    int root = sh[40] > 127 ? 60 : sh[40];
    if (r->gen[G_ROOT] >= 0 && r->gen[G_ROOT] <= 127) root = r->gen[G_ROOT];
    r->root = (uint8_t)root;
    r->corr = (int8_t)sh[41];
    r->group = r->off_by = (uint16_t)r->gen[G_EXCLUSIVE];
}

/* builds ms_regions[] and spans[] for a preset; returns the region count */
static int collect(int preset)
{
    const uint8_t *h = F.phdr + (uint32_t)order[preset] * PHDR;
    uint32_t b0 = le16(h + 24), b1 = le16(h + PHDR + 24);
    int n = 0;
    zone_clear(&zpg);
    for (uint32_t b = b0; b < b1 && b + 1 < F.npbag; b++) {
        zone_clear(&zp);
        int has_inst = zone_read(&zp, F.pgen, F.npgen, le16(F.pbag + b * BAG), le16(F.pbag + (b + 1) * BAG),
                                 G_INSTRUMENT);
        if (!has_inst) {
            if (b == b0) ms_bytes(&zpg, &zp, sizeof zp);
            continue;
        }
        uint32_t inst = (uint16_t)zp.gen[G_INSTRUMENT];
        if (inst + 1 >= F.ninst) continue;
        uint32_t i0 = le16(F.inst + inst * INST + 20), i1 = le16(F.inst + (inst + 1) * INST + 20);
        zone_clear(&zg);
        for (uint32_t ib = i0; ib < i1 && ib + 1 < F.nibag; ib++) {
            zone_clear(&zl);
            int has_sample = zone_read(&zl, F.igen, F.nigen, le16(F.ibag + ib * BAG), le16(F.ibag + (ib + 1) * BAG),
                                       G_SAMPLEID);
            if (!has_sample) {
                if (ib == i0) ms_bytes(&zg, &zl, sizeof zl);
                continue;
            }
            uint32_t sid = (uint16_t)zl.gen[G_SAMPLEID];
            if (sid + 1 >= F.nshdr) continue;
            const uint8_t *sh = F.shdr + sid * SHDR;
            if (le16(sh + 44) & 0x8010) continue;          /* ROM sample or compressed (sf3) */
            for (int op = 0; op < G_COUNT; op++)           /* local over global */
                if (!zl.set[op] && zg.set[op]) zl.gen[op] = zg.gen[op], zl.set[op] = 1;
            int klo = 0, khi = 127, vlo = 0, vhi = 127;
            range_of(&zl, G_KEYRANGE, &klo, &khi);
            range_of(&zl, G_VELRANGE, &vlo, &vhi);
            range_of(zp.set[G_KEYRANGE] ? &zp : &zpg, G_KEYRANGE, &klo, &khi);
            range_of(zp.set[G_VELRANGE] ? &zp : &zpg, G_VELRANGE, &vlo, &vhi);
            if (klo > khi || vlo > vhi) continue;
            if (n >= MS_MAX_REGIONS) return n;
            make_region(&ms_regions[n], &spans[n], &zl, &zp, &zpg, klo, khi, vlo, vhi, sh);
            if (ms_regions[n].end >= 2) n++;
        }
    }
    return n;
}

/* merges the (sorted) spans into blocks; returns the block count, or -1 if there are too many */
static int merge_spans(int n)
{
    static uint16_t idx[MS_MAX_REGIONS];
    for (int i = 0; i < n; i++) idx[i] = (uint16_t)i;
    for (int gap = n / 2; gap > 0; gap /= 2)
        for (int i = gap; i < n; i++) {
            uint16_t v = idx[i];
            int j = i;
            for (; j >= gap && spans[idx[j - gap]].start > spans[v].start; j -= gap) idx[j] = idx[j - gap];
            idx[j] = v;
        }
    int nb = 0;
    for (int i = 0; i < n; i++) {
        const struct span *s = &spans[idx[i]];
        if (nb && s->start <= blocks[nb - 1].end) {
            if (s->end > blocks[nb - 1].end) blocks[nb - 1].end = s->end;
            continue;
        }
        if (nb >= MS_MAX_SAMPLES) return -1;
        blocks[nb].start = s->start;
        blocks[nb].end = s->end;
        nb++;
    }
    return nb;
}

static int read_blocks(int nb, int16_t *mem, uint32_t total_bytes)
{
    uint32_t done = 0;
    for (int b = 0; b < nb; b++) {
        uint32_t frames = blocks[b].end - blocks[b].start;
        uint8_t *to = (uint8_t *)(mem + block_at[b]);
        if (ms_goto(&F.s, F.smpl_pos + blocks[b].start * 2)) { ms_fail("Seek error"); return MS_FAILED; }
        for (uint32_t got = 0; got < frames * 2;) {
            uint32_t k = frames * 2 - got > 0x8000u ? 0x8000u : frames * 2 - got;
            if (ms_read(&F.s, to + got, k)) { ms_fail("Read error"); return MS_FAILED; }
            got += k;
            done += k;
            if (ms_progress(done, total_bytes)) return MS_CANCEL;
        }
        ms_zero(to + frames * 2, PAD_FRAMES * 2);
    }
    return 0;
}

int sf2_load(int preset, int *nregions)
{
    *nregions = 0;
    if (preset < 0 || preset >= F.npresets) { ms_fail("No such preset"); return MS_FAILED; }
    int n = collect(preset);
    if (!n) { ms_fail("Empty preset"); return MS_FAILED; }
    int nb = merge_spans(n);
    if (nb < 0) { ms_fail("Too many samples"); return MS_FAILED; }
    uint32_t frames = 0, data = 0;
    for (int b = 0; b < nb; b++) {
        block_at[b] = frames;
        uint32_t len = blocks[b].end - blocks[b].start;
        if (len > MAX_BLOCK) { ms_fail("Too big"); return MS_FAILED; }
        frames += len + PAD_FRAMES;
        data += len * 2;
        if (frames > MAX_BLOCK) { ms_fail("Too big"); return MS_FAILED; }
    }
    int16_t *mem = ms_alloc(frames * 2);
    if (!mem) { ms_fail("Too big"); return MS_FAILED; }
    for (int i = 0; i < n; i++) {
        int lo = 0, hi = nb - 1;
        while (lo < hi) {                       /* last block starting at or before the span */
            int mid = (lo + hi + 1) / 2;
            if (blocks[mid].start <= spans[i].start) lo = mid;
            else hi = mid - 1;
        }
        ms_regions[i].data = mem + block_at[lo] + (spans[i].start - blocks[lo].start);
    }
    if (ms_open(&F.s, F.s.path)) { ms_fail("Cannot open"); return MS_FAILED; }
    int r = read_blocks(nb, mem, data);
    ms_close(&F.s);
    if (r) return r;
    *nregions = n;
    return 0;
}
