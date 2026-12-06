/* Samples for OS 1.07 (VariOS mode): see vs_vpw.h */
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>
#include <glib/gstdio.h>
#include "vs_vpw.h"
#include "vpenc/vpenc.h"

#define ACK_MS      3000                /* each DT1's acknowledgement */
#define LOAD_MS     60000               /* the unit's loading, as V-Producer waits */
#define POLL_MS     250

static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static unsigned le16(const uint8_t *p) { return (unsigned)p[0] | (unsigned)p[1] << 8; }
static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static void put16(uint8_t *p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

/* ---------- the file ---------- */

struct pcm { const uint8_t *data; int tag, bits, bytes, channels; };

/* sample i of channel ch, -1..1 */
static double pcm_at(const struct pcm *s, size_t i, int ch)
{
    const uint8_t *p = s->data + (i * (size_t)s->channels + (size_t)ch) * (size_t)s->bytes;
    if (s->tag == 3) {
        if (s->bits == 64) { double d; memcpy(&d, p, 8); return d; }
        float f; memcpy(&f, p, 4); return f;
    }
    switch (s->bits) {
    case 8:  return (p[0] - 128) / 128.0;
    case 16: return (int16_t)le16(p) / 32768.0;
    case 24: return (int32_t)((uint32_t)p[0] << 8 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 24) / 2147483648.0;
    default: return (int32_t)le32(p) / 2147483648.0;
    }
}

static void chunk(GByteArray *o, const char *id, const void *p, uint32_t n)
{
    uint8_t h[8];
    memcpy(h, id, 4); put32(h + 4, n);
    g_byte_array_append(o, h, 8);
    g_byte_array_append(o, p, n);
    if (n & 1) g_byte_array_append(o, (const uint8_t *)"", 1);
}

GBytes *vs_vpw_convert(const uint8_t *w, size_t n, int type, int key, char **error)
{
    if (n < 12 || memcmp(w, "RIFF", 4) || memcmp(w + 8, "WAVE", 4)) {
        *error = g_strdup("Not a WAV file");
        return 0;
    }
    const uint8_t *fmt = 0, *data = 0;
    size_t fmtn = 0, datan = 0;
    for (size_t i = 12; i + 8 <= n; ) {
        size_t len = le32(w + i + 4), body = i + 8;
        if (len > n - body) len = n - body;
        if (!memcmp(w + i, "fmt ", 4)) { fmt = w + body; fmtn = len; }
        else if (!memcmp(w + i, "data", 4)) { data = w + body; datan = len; }
        i = body + len + (len & 1);
    }
    if (!fmt || fmtn < 16 || !data) {
        *error = g_strdup("The WAV file has no sound data");
        return 0;
    }
    struct pcm s = { data, (int)le16(fmt), (int)le16(fmt + 14), 0, (int)le16(fmt + 2) };
    uint32_t rate = le32(fmt + 4);
    if (s.tag == 0xFFFE && fmtn >= 26) s.tag = (int)le16(fmt + 24);        /* WAVE_FORMAT_EXTENSIBLE: its sub-format */
    s.bytes = (s.bits + 7) / 8;
    int known = (s.tag == 1 && (s.bits == 8 || s.bits == 16 || s.bits == 24 || s.bits == 32)) ||
                (s.tag == 3 && (s.bits == 32 || s.bits == 64));
    if (!known || s.channels < 1 || rate < 1000 || rate > 768000) {
        *error = g_strdup_printf("This kind of WAV file is not supported (format %d, %d bits, %u Hz)", s.tag, s.bits, rate);
        return 0;
    }
    size_t frames = datan / ((size_t)s.channels * (size_t)s.bytes);
    if (!frames) {
        *error = g_strdup("The WAV file is empty");
        return 0;
    }
    int out_ch = s.channels > 1 ? 2 : 1;
    size_t out_frames = rate == VS_VPW_RATE ? frames : (size_t)((double)frames * VS_VPW_RATE / rate);
    if (!out_frames) out_frames = 1;
    if (out_frames > VS_VPW_MAX_FRAMES) {
        *error = g_strdup_printf("The sample is too long (at most %d seconds)", VS_VPW_MAX_FRAMES / VS_VPW_RATE);
        return 0;
    }
    size_t enc_frames = out_frames < VS_VPW_MIN_FRAMES ? VS_VPW_MIN_FRAMES : out_frames;   /* the encoder's minimum: silence after */
    int16_t *pcm = g_new0(int16_t, enc_frames * (size_t)out_ch);
    for (size_t k = 0; k < out_frames; k++) {
        double pos = rate == VS_VPW_RATE ? (double)k : (double)k * rate / VS_VPW_RATE, f = pos - floor(pos);
        size_t i = (size_t)pos, j = i + 1 < frames ? i + 1 : i;
        for (int ch = 0; ch < out_ch; ch++) {
            double v = f ? pcm_at(&s, i, ch) * (1 - f) + pcm_at(&s, j, ch) * f : pcm_at(&s, i, ch);
            long q = lround(v * 32768.0);
            pcm[k * (size_t)out_ch + (size_t)ch] = (int16_t)(q > 32767 ? 32767 : q < -32768 ? -32768 : q);
        }
    }
    /* the VariPhrase analysis: V-Producer's encoder (lib/vpenc), with V-Producer's settings */
    struct vpenc_job job = { .pcm = pcm, .frames = (unsigned)enc_frames, .channels = out_ch, .type = type, .key = key,
                             .tempo = 1200000, .loop_start = 0, .loop_end = (int)enc_frames };
    G_LOCK_DEFINE_STATIC(encoder);                                      /* one encode at a time */
    G_LOCK(encoder);
    int st = vpenc_run(&job);
    GBytes *out = 0;
    if (st != 1 || !job.chunk[0] || job.chunk_size[0] < 44)
        *error = g_strdup_printf("The sample could not be analysed (VariPhrase encoder: %d)", st);
    else {
        GByteArray *o = g_byte_array_new();
        uint8_t f[16];
        put16(f, 1); put16(f + 2, (unsigned)out_ch); put32(f + 4, VS_VPW_RATE); put32(f + 8, VS_VPW_RATE * (uint32_t)out_ch * 2);
        put16(f + 12, (unsigned)out_ch * 2); put16(f + 14, 16);
        g_byte_array_append(o, (const uint8_t *)"RIFF\0\0\0\0WAVE", 12);
        chunk(o, "fmt ", f, 16);
        /* vpfl gives the sizes of the others; data is the PCM (vpfl says LINR), not the encoder's work buffer */
        static const struct { const char *id; int i; } order[] = {
            { "vpfl", 0 }, { "vpsc", 2 }, { "vplp", 4 }, { "vpno", 3 }, { "vpdt", 5 }, { "vmdl", 1 }, { "rdmd", 7 } };
        for (size_t k = 0; k < G_N_ELEMENTS(order); k++)
            if (job.chunk[order[k].i] && job.chunk_size[order[k].i]) chunk(o, order[k].id, job.chunk[order[k].i], job.chunk_size[order[k].i]);
        chunk(o, "data", pcm, (uint32_t)(enc_frames * (size_t)out_ch * 2));
        put32(o->data + 4, o->len - 8);
        out = g_byte_array_free_to_bytes(o);
    }
    vpenc_release();
    G_UNLOCK(encoder);
    g_free(pcm);
    return out;
}

/* ---- tempo: onsets (spectral flux, 5 ms steps), their autocorrelation summed over 4 beats and weighted towards
 * 120 BPM; exact when the sample is whole bars of 4/4 at that tempo (a loop). Tested on drum and arpeggio loops of
 * 72-174 BPM, 1-4 bars: right or twice/half the tempo, but for arpeggios of 8ths at 174 BPM; none found in a sine, a
 * vocal phrase, two hits, sustained notes. */
#define TEMPO_HOP 220
#define TEMPO_WIN 2048
static void fft(double *re, double *im, int n)
{
    for (int i = 1, j = 0; i < n; i++) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { double t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
    }
    for (int len = 2; len <= n; len <<= 1) {
        double a = -2 * G_PI / len, wr = cos(a), wi = sin(a);
        for (int i = 0; i < n; i += len) {
            double cr = 1, ci = 0;
            for (int k = 0; k < len / 2; k++) {
                int u = i + k, v = i + k + len / 2;
                double tr = re[v] * cr - im[v] * ci, ti = re[v] * ci + im[v] * cr;
                re[v] = re[u] - tr; im[v] = im[u] - ti; re[u] += tr; im[u] += ti;
                double nr = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = nr;
            }
        }
    }
}

int vs_vpw_tempo(GBytes *wav)
{
    gsize n;
    const uint8_t *w = g_bytes_get_data(wav, &n), *fmt = 0, *data = 0;
    uint32_t data_n = 0;
    for (gsize i = 12; i + 8 <= n; ) {
        uint32_t l = le32(w + i + 4);
        if (l > n - i - 8) break;
        if (!memcmp(w + i, "fmt ", 4) && l >= 16) fmt = w + i + 8;
        if (!memcmp(w + i, "data", 4)) { data = w + i + 8; data_n = l; }
        i += 8 + l + (l & 1);
    }
    if (!fmt || !data || le16(fmt + 14) != 16 || le32(fmt + 4) != VS_VPW_RATE || !le16(fmt + 2)) return 0;
    int ch = (int)le16(fmt + 2);
    size_t frames = data_n / (2u * (unsigned)ch);
    double secs = (double)frames / VS_VPW_RATE, fps = (double)VS_VPW_RATE / TEMPO_HOP;
    if (secs < 1 || secs > 120 || frames < TEMPO_WIN) return 0;
    size_t hops = (frames - TEMPO_WIN) / TEMPO_HOP;
    if (hops < 50) return 0;
    double *on = g_new0(double, hops), *mag = g_new0(double, TEMPO_WIN / 2 + 1), *prev = g_new0(double, TEMPO_WIN / 2 + 1);
    double *re = g_new(double, TEMPO_WIN), *im = g_new(double, TEMPO_WIN), *hann = g_new(double, TEMPO_WIN);
    for (int i = 0; i < TEMPO_WIN; i++) hann[i] = 0.5 - 0.5 * cos(2 * G_PI * i / (TEMPO_WIN - 1));
    for (size_t h = 0; h < hops; h++) {
        for (int i = 0; i < TEMPO_WIN; i++) {
            double x = 0;
            for (int c = 0; c < ch; c++) x += (int16_t)le16(data + 2 * ((h * TEMPO_HOP + (size_t)i) * (size_t)ch + (size_t)c));
            re[i] = x / ch * hann[i]; im[i] = 0;
        }
        fft(re, im, TEMPO_WIN);
        double flux = 0;
        for (int k = 0; k <= TEMPO_WIN / 2; k++) {
            mag[k] = log1p(sqrt(re[k] * re[k] + im[k] * im[k]) / 100);
            if (h && mag[k] > prev[k]) flux += mag[k] - prev[k];
        }
        on[h] = flux;
        double *t = prev; prev = mag; mag = t;
    }
    g_free(mag); g_free(prev); g_free(re); g_free(im); g_free(hann);
    double mean = 0, r0 = 0;
    for (size_t h = 0; h < hops; h++) mean += on[h];
    mean /= (double)hops;
    for (size_t h = 0; h < hops; h++) { on[h] -= mean; r0 += on[h] * on[h]; }
    int lo = (int)(fps * 60 / 200), hi = (int)(fps * 60 / 60) + 1;
    if ((size_t)hi > hops / 2) hi = (int)(hops / 2);
    size_t nacf = (size_t)hi * 4 + 2 < hops ? (size_t)hi * 4 + 2 : hops;
    double *acf = g_new0(double, nacf);
    for (size_t L = 0; L < nacf && r0 > 1e-9; L++) {
        double a = 0;
        for (size_t h = 0; h + L < hops; h++) a += on[h] * on[h + L];
        acf[L] = a / r0;
    }
    g_free(on);
    double best = -1, comb_at = 0;
    int at = 0;
    for (int L = lo; L < hi && r0 > 1e-9; L++) {
        double sum = 0;
        int k_n = 0;
        for (int k = 1; k <= 4; k++) {
            size_t i = (size_t)(k * L);
            if (i + 1 >= hops || i + 1 >= nacf) break;
            sum += fmax(acf[i - 1], fmax(acf[i], acf[i + 1])); k_n++;
        }
        if (k_n < 2) continue;
        double bpm = fps * 60 / L;
        if (bpm < 60 || bpm > 200) continue;
        double comb = sum / k_n, o = log2(bpm / 120) / 0.6, score = comb * exp(-0.5 * o * o);
        if (score > best) { best = score; comb_at = comb; at = L; }
    }
    if (!at) { g_free(acf); return 0; }
    double bpm = fps * 60 / at, d = acf[at - 1] - 2 * acf[at] + acf[at + 1];
    if (d < 0) bpm = fps * 60 / (at + 0.5 * (acf[at - 1] - acf[at + 1]) / d);
    g_free(acf);
    double fit = 0, err = 1;
    for (int beats = 4; beats <= 1024; beats += 4) {
        double t = 60.0 * beats / secs;
        if (t >= 55 && t <= 205 && fabs(t / bpm - 1) < err) { err = fabs(t / bpm - 1); fit = t; }
    }
    if (comb_at < 0.2) return 0;
    if (err < 0.01) bpm = round(fit * 100) / 100;                    /* a loop is whole frames long: 0.01 BPM */
    else if (comb_at >= 0.45) bpm = round(bpm * 10) / 10;
    else return 0;
    int tempo = (int)lround(bpm * 10000);
    return tempo < 200000 || tempo > 2500000 ? 0 : tempo;
}

void vs_vpw_name(const char *path, char out[VS_VPW_NAME + 1])
{
    char *base = g_path_get_basename(path), *dot = strrchr(base, '.');
    if (dot) *dot = 0;
    int k = 0;
    for (const char *q = base; *q && k < VS_VPW_NAME; q++) {
        char c = g_ascii_toupper(*q);
        if (g_ascii_isalnum(c) || c == '_' || c == '-') out[k++] = c;
        else if (k && out[k - 1] != '_') out[k++] = '_';
    }
    while (k && out[k - 1] == '_') k--;
    out[k] = 0;
    if (!k) strcpy(out, "SAMPLE");
    g_free(base);
}

static int is_varios_drive(const char *dir)
{
    /* A mount whose disk is gone (the unit or Vemu unplugged, the desktop not yet cleaned up) still lists its cached files,
     * but nothing written there reaches the unit, which then answers a load with 126 (no such file): skip it. */
    struct stat st;
    char sys[64];
    if (stat(dir, &st)) return 0;
    g_snprintf(sys, sizeof sys, "/sys/dev/block/%u:%u", major(st.st_dev), minor(st.st_dev));
    if (!g_file_test(sys, G_FILE_TEST_EXISTS)) return 0;
    GDir *d = g_dir_open(dir, 0, 0);
    if (!d) return 0;
    const char *e;
    int found = 0;
    while (!found && (e = g_dir_read_name(d))) found = g_str_has_prefix(e, "VariOS-");
    g_dir_close(d);
    return found;
}

char *vs_vpw_drive(void)
{
    const char *env = g_getenv("VARIOS_DRIVE");
    if (env && *env) return g_strdup(env);
    char *text = 0, *found = 0;
    if (!g_file_get_contents("/proc/mounts", &text, 0, 0)) return 0;
    char **lines = g_strsplit(text, "\n", -1);
    for (int i = 0; lines[i] && !found; i++) {
        char **f = g_strsplit(lines[i], " ", 4);
        if (f[0] && f[1] && f[2] && (!strcmp(f[2], "vfat") || !strcmp(f[2], "msdos"))) {
            char *dir = g_strcompress(f[1]);            /* "\040" for a space */
            if (is_varios_drive(dir)) found = dir;
            else g_free(dir);
        }
        g_strfreev(f);
    }
    g_strfreev(lines);
    g_free(text);
    return found;
}

/* ---------- the transfer ---------- */

enum step { IDLE, OPENING, WRITING, CLOSING, LOADING, POLLING, OPENING_AFTER, DELETING, CLOSING_AFTER };

struct vs_vpw {
    struct vs_vpw_io io;
    enum step step;
    int slot, failed;
    char name[VS_VPW_NAME + 1], file[VS_VPW_NAME + 5], *path, text[200], note[80];
    GBytes *wav;
    uint64_t deadline, next_poll;
    GThread *writer;
    gint written;                           /* the writer: 0 running, 1 done, -1 failed (write_error) */
    char *write_error;
};

struct vs_vpw *vs_vpw_new(const struct vs_vpw_io *io)
{
    struct vs_vpw *v = g_new0(struct vs_vpw, 1);
    v->io = *io;
    return v;
}

void vs_vpw_free(struct vs_vpw *v)
{
    if (!v) return;
    if (v->writer) g_thread_join(v->writer);
    if (v->wav) g_bytes_unref(v->wav);
    g_free(v->write_error);
    g_free(v->path);
    g_free(v);
}

int vs_vpw_busy(const struct vs_vpw *v) { return v->step != IDLE; }

static void send(struct vs_vpw *v, int rq1, int a2, int a3, const uint8_t *d, int n)
{
    uint8_t m[64];
    int k = 0;
    m[k++] = 0xF0; m[k++] = 0x41; m[k++] = 0x10; m[k++] = 0x00; m[k++] = 0x1D; m[k++] = rq1 ? 0x11 : 0x12;
    m[k++] = 0x60; m[k++] = 0x00; m[k++] = (uint8_t)a2; m[k++] = (uint8_t)a3;
    for (int i = 0; i < n && k < (int)sizeof m - 2; i++) m[k++] = d[i];
    int sum = 0;
    for (int i = 6; i < k; i++) sum += m[i];
    m[k++] = (uint8_t)(-sum & 127);
    m[k++] = 0xF7;
    v->io.send(v->io.user, m, k);
}

static void storage(struct vs_vpw *v, int close, enum step next, uint64_t now)
{
    uint8_t d[2] = { 0, (uint8_t)close };   /* storage 0: the RAM disk */
    send(v, 0, 0x01, 0x00, d, 2);
    v->step = next;
    v->deadline = now + ACK_MS;
}

static void progress(struct vs_vpw *v, int percent, const char *text)
{
    if (v->io.progress) v->io.progress(v->io.user, percent, text);
}

static void finish(struct vs_vpw *v)
{
    v->step = IDLE;
    if (v->wav) { g_bytes_unref(v->wav); v->wav = 0; }
    if (!v->failed) g_snprintf(v->text, sizeof v->text, "%s is sample %03d%s", v->name, v->slot + 1, v->note);
    v->io.done(v->io.user, !v->failed, v->text);
}

static void fail(struct vs_vpw *v, const char *fmt, ...) G_GNUC_PRINTF(2, 3);
static void fail(struct vs_vpw *v, const char *fmt, ...)
{
    if (v->failed) return;                  /* the first reason is the one told */
    va_list a;
    va_start(a, fmt);
    g_vsnprintf(v->text, sizeof v->text, fmt, a);
    va_end(a);
    v->failed = 1;
}

/* the file is not left on the drive: open, delete, close */
static void clean_up(struct vs_vpw *v, uint64_t now) { storage(v, 0, OPENING_AFTER, now); }

void vs_vpw_set_tempo(struct vs_vpw *v, int slot, int tempo)
{
    uint8_t m[16] = { 0xF0, 0x41, 0x10, 0x00, 0x1D, 0x12, 0x30, (uint8_t)(slot & 127), 0x00, 0x00,
                      (uint8_t)((tempo >> 21) & 127), (uint8_t)((tempo >> 14) & 127), (uint8_t)((tempo >> 7) & 127), (uint8_t)(tempo & 127) };
    int sum = 0;
    for (int i = 6; i < 14; i++) sum += m[i];
    m[14] = (uint8_t)(-sum & 127);
    m[15] = 0xF7;
    v->io.send(v->io.user, m, 16);
}

int vs_vpw_start(struct vs_vpw *v, const char *drive, const char *name, GBytes *wav, int slot, uint64_t now)
{
    if (v->step != IDLE || slot < 0 || slot > 127) return 0;
    g_strlcpy(v->name, name, sizeof v->name);
    g_snprintf(v->file, sizeof v->file, "%s.vpw", v->name);
    g_free(v->path);
    v->path = g_build_filename(drive, v->file, NULL);
    if (v->wav) g_bytes_unref(v->wav);
    v->wav = g_bytes_ref(wav);
    v->slot = slot;
    v->failed = 0;
    v->note[0] = 0;
    progress(v, 0, "Opening the unit's drive…");
    storage(v, 0, OPENING, now);
    return 1;
}

/* Every storage open and close of the unit tells the PC that its medium changed (SCSI UNIT ATTENTION). Linux then refuses every
 * write to the disk ("device offline or changed": Input/output error) until it checks the medium again, which it does every 2 s
 * on its own; a failed write may leave the mounted file system out of step with the disk. So before the drive is written, the
 * check is made at once by opening the disk (sd_open looks for a media change), or, without access to it (99-varios.rules),
 * by waiting for the kernel's own check. */
static int media_check(const char *dir)          /* 1: dir is on the unit's disk */
{
    struct stat st;
    if (stat(dir, &st)) return 0;
    char path[96], *vendor = 0;                 /* only the unit's disk ("Roland", a whole disk or a partition of one) */
    g_snprintf(path, sizeof path, "/sys/dev/block/%u:%u/device/vendor", major(st.st_dev), minor(st.st_dev));
    if (!g_file_get_contents(path, &vendor, 0, 0)) {
        g_snprintf(path, sizeof path, "/sys/dev/block/%u:%u/../device/vendor", major(st.st_dev), minor(st.st_dev));
        if (!g_file_get_contents(path, &vendor, 0, 0)) return 0;
    }
    const int unit = !strncmp(vendor, "Roland", 6);
    g_free(vendor);
    if (!unit) return 0;
    g_snprintf(path, sizeof path, "/dev/block/%u:%u", major(st.st_dev), minor(st.st_dev));
    int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd >= 0) close(fd);
    else g_usleep(2500000);
    return 1;
}

static gpointer delete_file(gpointer user)
{
    struct vs_vpw *v = user;
    char *dir = g_path_get_dirname(v->path);
    const int unit = media_check(dir);
    g_unlink(v->path);
    int fd = unit ? open(dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC) : -1;     /* written now, while the unit's storage is open */
    if (fd >= 0) { fsync(fd); close(fd); }
    g_free(dir);
    g_atomic_int_set(&v->written, 1);
    return 0;
}

static gpointer write_file(gpointer user)
{
    struct vs_vpw *v = user;
    char *dir = g_path_get_dirname(v->path);
    media_check(dir);
    g_free(dir);
    gsize n;
    const uint8_t *d = g_bytes_get_data(v->wav, &n);
    int fd = g_open(v->path, O_WRONLY | O_CREAT | O_TRUNC, 0644), ok = fd >= 0;
    for (gsize at = 0; ok && at < n; ) {
        ssize_t w = write(fd, d + at, n - at);
        if (w <= 0) ok = 0;
        else at += (gsize)w;
    }
    if (ok && fsync(fd)) ok = 0;
    int e = errno;
    if (fd >= 0 && close(fd)) ok = 0;
    if (!ok) {
        v->write_error = g_strdup_printf("Could not write %s: %s", v->path, g_strerror(e ? e : EIO));
        g_unlink(v->path);
    }
    g_atomic_int_set(&v->written, ok ? 1 : -1);
    return 0;
}

int vs_vpw_input(struct vs_vpw *v, const uint8_t *m, int n, uint64_t now)
{
    static const uint8_t head[] = { 0xF0, 0x41, 0x10, 0x00, 0x1D, 0x12, 0x60, 0x00 };
    if (n < 12 || memcmp(m, head, sizeof head) || m[n - 1] != 0xF7) return 0;
    if (v->step == IDLE) return 1;
    int c = m[8];
    if (n == 17 && c == 0x02 && m[9] == 0x01) {                 /* progress */
        if (v->step != POLLING) return 1;
        int pct = m[14];
        progress(v, 45 + (pct > 100 ? 100 : pct) * 55 / 100, "The unit is loading the sample…");
        if (pct >= 100) clean_up(v, now);
        return 1;
    }
    if (n != 13) return 1;
    int rr = m[10];
    switch (v->step) {
    case OPENING:
        if (c != 0x01) break;
        if (rr) { fail(v, "The unit did not open its drive (code %d)", rr); finish(v); break; }
        progress(v, 5, "Copying the sample to the unit's drive…");
        g_atomic_int_set(&v->written, 0);
        v->step = WRITING;
        v->writer = g_thread_new("vpw", write_file, v);
        break;
    case CLOSING:
        if (c != 0x01) break;
        if (v->failed) { finish(v); break; }
        uint8_t d[2 + VS_VPW_NAME + 4] = { (uint8_t)(v->slot >> 7), (uint8_t)(v->slot & 127) };
        int k = (int)strlen(v->file);
        memcpy(d + 2, v->file, (size_t)k);
        send(v, 0, 0x02, 0x00, d, 2 + k);
        progress(v, 40, "The unit is loading the sample…");
        v->step = LOADING;
        v->deadline = now + ACK_MS;
        break;
    case LOADING:
        if (c != 0x02) break;
        if (rr) {                   /* 4 and 126: no such file on the unit's drive (seen in Vemu: 126 for a file never there) */
            fail(v, "The unit did not load %s (code %d%s)", v->file, rr,
                 rr == 4 || rr == 126 ? ": the file is not on its drive. Is the drive mounted elsewhere?" : "");
            clean_up(v, now);
            break;
        }
        v->step = POLLING;
        v->next_poll = now;
        v->deadline = now + LOAD_MS;
        break;
    case OPENING_AFTER:
        if (c != 0x01) break;
        g_atomic_int_set(&v->written, 0);
        v->step = DELETING;
        v->writer = g_thread_new("vpw", delete_file, v);
        break;
    case CLOSING_AFTER:
        if (c == 0x01) finish(v);
        break;
    default:
        break;
    }
    return 1;
}

void vs_vpw_tick(struct vs_vpw *v, uint64_t now)
{
    switch (v->step) {
    case IDLE:
        return;
    case WRITING: {
        int w = g_atomic_int_get(&v->written);
        if (!w) return;
        g_thread_join(v->writer);
        v->writer = 0;
        if (w < 0) fail(v, "%s", v->write_error);
        g_clear_pointer(&v->write_error, g_free);
        progress(v, 35, "Closing the unit's drive…");
        storage(v, 1, CLOSING, now);                 /* closed even after a failed copy */
        return;
    }
    case DELETING:
        if (!g_atomic_int_get(&v->written)) return;
        g_thread_join(v->writer);
        v->writer = 0;
        storage(v, 1, CLOSING_AFTER, now);
        return;
    case POLLING:
        if (now >= v->deadline) { fail(v, "The unit did not finish loading %s", v->file); clean_up(v, now); return; }
        if (now >= v->next_poll) {
            static const uint8_t size[4] = { 0, 0, 0, 5 };
            send(v, 1, 0x02, 0x01, size, 4);
            v->next_poll = now + POLL_MS;
        }
        return;
    default:
        if (now < v->deadline) return;
        if (v->step == OPENING_AFTER || v->step == CLOSING_AFTER) {      /* loaded or not, as it was */
            if (v->step == OPENING_AFTER) g_snprintf(v->note, sizeof v->note, "; %s is still on its drive", v->file);
            finish(v);
            return;
        }
        fail(v, "The unit did not answer");
        if (v->step == LOADING) clean_up(v, now);
        else finish(v);
    }
}
