/* See vs_client.h. One request is on the wire at a time; it is repeated if no reply arrives. The roland driver
 * is at the end. */
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "vs_client.h"

#define TIMEOUT_MS  400
#define RETRIES     4
#define POLL_MS     100
#define PROBE_MS    1000
#define QUEUE       4096        /* a connect asks for every parameter, page, text and patch at once */
#define PAYLOAD     256         /* VSR requests stay within VSR_MAX_REQUEST; roland reads up to this */
#define TEXT_CHUNK  16
#define BROWSE_MS   300
#define LCD_MS      100
#define SHOW_MS     400
#define TEMPO_MS    500
#define BUSY_TRIES  150         /* instruments that play files may stay silent while they load: about a minute */
#define R_POLL_MS   400         /* roland: the edit area is read again this often */
#define R_CHUNK     64          /* roland: most data bytes per DT1 the client sends */
#define R_EDIT_MAX  4096
#define R_GAP_MS    5           /* roland: after a DT1 (no reply comes) */
#define R_LOAD_MS   300         /* roland: after a program change, before reading the new patch */

/* vsr: cmd and data. roland: cmd R_RQ1 (addr, size), R_DT1 (addr, data), R_SHORT (data = status, d1, d2) */
enum { R_RQ1 = 0x11, R_DT1 = 0x12, R_SHORT = 0x100 };
struct request { int cmd, n, addr, size, wait, raw; uint8_t data[PAYLOAD]; };

struct vs_client {
    struct vs_io io;
    struct vs_synth synth;
    struct vs_state state;
    struct vs_patch bank[VS_MAX_PATCHES];
    uint8_t value[VS_MAX_PARAMS];
    int pending[VS_MAX_PARAMS];             /* value waiting to be sent, or -1 */
    int npending;
    struct request queue[QUEUE];
    int head, count;
    struct request flight;
    int in_flight, tries, seq;
    uint64_t sent_ms, poll_ms;
    int connected, ready, have_state;
    int total;                              /* requests of the handshake, for the progress event */
    int values_dirty, bank_dirty;           /* a read is queued */
    int has_browser, have_browse, restart;
    uint64_t browse_ms;
    struct vs_browser browser;
    struct vs_preset presets[VS_MAX_PRESETS];
    struct vs_lcd lcd;
    uint64_t lcd_ms;
    struct vs_show show;
    uint64_t show_ms;
    int tempo_known, tempo10, tempo_source;     /* known: 1 read, 0 not yet, -1 the synth has none */
    uint64_t tempo_ms;
    int show_on;
    struct vs_wave wave[64];                    /* pictures asked for and known, reused in turn */
    int pat_count, pat_steps;                   /* PATTERNS; 0 = none */
    int knob_own[3], knob_used[3];              /* KNOBS (protocol 4); -1 = default / nothing, -2 = not read */
    struct vs_unit_pattern pattern[8];
    int raw_addr, raw_len;                      /* the last vs_client_map_read() answered */
    uint8_t raw[PAYLOAD];                    /* pictures asked for and known, reused in turn */
    int wave_next;
    int knob[3], turn;                      /* front panel movements not sent yet; knob -1 = none */
    /* finding synths that are not ours */
    struct vs_probe probe[VS_MAX_PROBES];
    int nprobes, probe_step, found;
    /* roland */
    const struct vs_rmap *map;
    uint8_t edit[R_EDIT_MAX];
    int got;                                /* bytes of the request in flight received */
    uint64_t wait_until;
    int polling, name_poll;
    int sel, ind;                           /* the selector's value; the indirect parameter's value (map regions) */
    /* Roland's OS 1.07 with our remote panel (os107/remote): LCD and PANEL of our protocol beside the Roland SysEx */
    int rp_in_flight, rp_tries, rp_seq, rp_n;
    uint64_t rp_sent, rp_lcd_ms;
    uint8_t rp_msg[VSR_MAX_REQUEST];
    int rp_key[16][2], rp_nkeys;            /* key presses and releases not sent yet */
};

static void roland_tick(struct vs_client *c, uint64_t now);
static void roland_input(struct vs_client *c, const uint8_t *m, int n, uint64_t now);
static void roland_transmit(struct vs_client *c, uint64_t now);
static void roland_flush_sets(struct vs_client *c);
static void rp_input(struct vs_client *c, const uint8_t *m, int n);

static void emit(struct vs_client *c, enum vs_event ev, int arg)
{
    if (c->io.event) c->io.event(c->io.user, ev, arg);
}

struct vs_client *vs_client_new(const struct vs_io *io)
{
    struct vs_client *c = calloc(1, sizeof *c);
    if (!c) return 0;
    c->io = *io;
    vs_client_reset(c);
    return c;
}

void vs_client_free(struct vs_client *c) { free(c); }

void vs_client_reset(struct vs_client *c)
{
    c->head = c->count = c->in_flight = c->tries = 0;
    c->connected = c->ready = c->have_state = c->values_dirty = c->bank_dirty = 0;
    c->npending = 0;
    c->sent_ms = c->poll_ms = 0;
    for (int i = 0; i < VS_MAX_PARAMS; i++) c->pending[i] = -1;
    memset(&c->synth, 0, sizeof c->synth);
    memset(&c->state, 0, sizeof c->state);
    c->has_browser = c->have_browse = c->restart = 0;
    c->browse_ms = 0;
    memset(&c->browser, 0, sizeof c->browser);
    c->browser.list = c->presets;
    memset(&c->lcd, 0, sizeof c->lcd);
    c->lcd_ms = 0;
    memset(&c->show, 0, sizeof c->show);
    c->show_ms = 0;
    c->tempo_known = c->tempo10 = c->tempo_source = 0;
    c->tempo_ms = 0;
    memset(c->wave, 0, sizeof c->wave);
    c->pat_count = c->pat_steps = 0;
    for (int k = 0; k < 3; k++) c->knob_own[k] = c->knob_used[k] = -2;
    c->knob[0] = c->knob[1] = c->knob[2] = -1;
    c->turn = 0;
    c->probe_step = c->found = 0;
    c->map = 0;
    c->got = c->polling = c->name_poll = 0;
    c->wait_until = 0;
}

void vs_client_probes(struct vs_client *c, const struct vs_probe *probes, int n)
{
    c->nprobes = n < 0 ? 0 : n > VS_MAX_PROBES ? VS_MAX_PROBES : n;
    memcpy(c->probe, probes, sizeof *probes * (size_t)c->nprobes);
}

const char *vs_client_driver(const struct vs_client *c) { return c->map ? "roland" : "vsr"; }

int vs_client_ready(const struct vs_client *c) { return c->ready; }

int vs_client_busy(const struct vs_client *c)
{
    if (c->map) return c->npending || c->count || (c->in_flight && !c->polling);
    return c->npending || c->count ||
           (c->in_flight && c->flight.cmd != VSR_STATE && c->flight.cmd != VSR_BROWSE && c->flight.cmd != VSR_LCD &&
            !(c->flight.cmd == VSR_TEMPO && !c->flight.n));
}

const struct vs_synth *vs_client_synth(const struct vs_client *c) { return &c->synth; }
const struct vs_state *vs_client_state(const struct vs_client *c) { return &c->state; }

int vs_client_value(const struct vs_client *c, int p)
{
    if (p < 0 || p >= c->synth.nparams) return 0;
    return c->pending[p] >= 0 ? c->pending[p] : c->value[p];
}

const struct vs_patch *vs_client_patch(const struct vs_client *c, int slot)
{
    return slot >= 0 && slot < c->synth.nfactory + c->synth.nuser ? &c->bank[slot] : 0;
}

void vs_client_current(const struct vs_client *c, struct vs_patch *out)
{
    memset(out, 0, sizeof *out);
    memcpy(out->name, c->state.name, sizeof out->name);
    for (int i = 0; i < c->synth.nparams; i++) out->value[i] = (uint8_t)vs_client_value(c, i);
}

const char *vs_client_text(const struct vs_client *c, int p, int v)
{
    if (p < 0 || p >= c->synth.nparams || v < 0 || v > 255) return "";
    const struct vs_param *d = &c->synth.param[p];
    if (d->choices) return v < d->choices ? d->name[v] : "";
    if (v <= 127) return d->text[v];
    static char t[VS_TEXT];                         /* past the table: a number (roland, two nibbles) */
    snprintf(t, sizeof t, "%d", v + d->base);
    return t;
}

const struct vs_show *vs_client_show(const struct vs_client *c) { return &c->show; }
void vs_client_show_on(struct vs_client *c, int on) { c->show_on = on; if (on) c->show_ms = 0; }

const char *vs_show_get(const struct vs_show *s, const char *key)
{
    size_t n = strlen(key);
    for (int k = 0; k < s->n; k++)
        if (!strncmp(s->line[k], key, n) && s->line[k][n] == '=') return s->line[k] + n + 1;
    return "";
}

const struct vs_lcd *vs_client_lcd(const struct vs_client *c) { return &c->lcd; }

static struct vs_wave *find_wave(struct vs_client *c, int param, int value)
{
    for (int i = 0; i < 64; i++)
        if (c->wave[i].state && c->wave[i].param == param && c->wave[i].value == value) return &c->wave[i];
    return 0;
}

static void push(struct vs_client *c, int cmd, const uint8_t *data, int n);

/* a parameter index as the instrument's protocol wants it (u14 since 3); returns the bytes written */
static int put_ix(const struct vs_client *c, uint8_t *x, int i)
{
    x[0] = (uint8_t)(i & 127);
    if (c->synth.protocol < 3) return 1;
    x[1] = (uint8_t)(i >> 7);
    return 2;
}

/* a request with a parameter index, then up to two bytes */
static void push_ix(struct vs_client *c, int cmd, int i, int nmore, int b, int d)
{
    uint8_t x[4];
    int n = put_ix(c, x, i);
    if (nmore > 0) x[n++] = (uint8_t)b;
    if (nmore > 1) x[n++] = (uint8_t)d;
    push(c, cmd, x, n);
}

const struct vs_wave *vs_client_wave(struct vs_client *c, int param, int value)
{
    if (c->map || !c->ready || param < 0 || param >= c->synth.nparams || value < 0 || value > 127) return 0;
    struct vs_wave *w = find_wave(c, param, value);
    if (w) return w->state == 2 ? w : 0;
    w = &c->wave[c->wave_next];
    c->wave_next = (c->wave_next + 1) % 64;
    memset(w, 0, sizeof *w);
    w->param = param;
    w->value = value;
    w->state = 1;
    uint8_t x[3];
    int n = put_ix(c, x, param);
    x[n++] = (uint8_t)value;
    push(c, VSR_WAVE, x, n);
    return 0;
}

/* ---------- sending ---------- */

static void push(struct vs_client *c, int cmd, const uint8_t *data, int n)
{
    if (c->count >= QUEUE) return;
    struct request *r = &c->queue[(c->head + c->count++) % QUEUE];
    memset(r, 0, sizeof *r);
    r->cmd = cmd;
    r->n = n;
    if (n) memcpy(r->data, data, (size_t)n);
}

static void push3(struct vs_client *c, int cmd, int n, int a, int b, int d)
{
    uint8_t x[3] = { (uint8_t)a, (uint8_t)b, (uint8_t)d };
    push(c, cmd, x, n);
}

/* moves waiting parameter values into the queue, so that they keep their place before what follows */
static void flush_sets(struct vs_client *c)
{
    if (c->map) { roland_flush_sets(c); return; }
    uint8_t x[3 * VSR_MAX_PAIRS];
    int n = 0, pairs = 0;
    for (int p = 0; c->npending && p < c->synth.nparams; p++) {
        if (c->pending[p] < 0) continue;
        c->value[p] = (uint8_t)c->pending[p];
        n += put_ix(c, x + n, p);
        x[n++] = (uint8_t)c->pending[p];
        c->pending[p] = -1;
        c->npending--;
        if (++pairs == VSR_MAX_PAIRS) { push(c, VSR_SET, x, n); n = pairs = 0; }
    }
    if (n) push(c, VSR_SET, x, n);
}

static void transmit(struct vs_client *c, uint64_t now)
{
    if (c->map) { roland_transmit(c, now); return; }
    uint8_t m[VSR_MAX_REQUEST];
    int n = 0;
    m[n++] = 0xF0; m[n++] = VSR_ID0; m[n++] = VSR_ID1; m[n++] = (uint8_t)c->flight.cmd; m[n++] = (uint8_t)c->seq;
    memcpy(m + n, c->flight.data, c->flight.n);
    n += c->flight.n;
    m[n++] = 0xF7;
    c->sent_ms = now;
    c->io.send(c->io.user, m, n);           /* last: a test transport may answer from inside */
}

static void start(struct vs_client *c, uint64_t now)
{
    c->seq = (c->seq + 1) & 127;
    c->in_flight = 1;
    c->tries = 0;
    transmit(c, now);
}

/* moves waiting knob and VALUE movements into the queue */
static void flush_panel(struct vs_client *c)
{
    uint8_t x[2 * VSR_MAX_PANEL];
    int n = 0;
    for (int k = 0; k < 3; k++)
        if (c->knob[k] >= 0) { x[n++] = (uint8_t)(VSR_PANEL_KNOB + k); x[n++] = (uint8_t)c->knob[k]; c->knob[k] = -1; }
    while (c->turn && n < 2 * VSR_MAX_PANEL) {      /* one step each, as the encoder sends them; the rest next time */
        int d = c->turn > 0 ? 1 : -1;
        x[n++] = VSR_PANEL_TURN;
        x[n++] = (uint8_t)(d & 127);
        c->turn -= d;
    }
    if (!n) return;
    push(c, VSR_PANEL, x, n);
    c->lcd_ms = c->poll_ms = 0;             /* show the result soon */
}

static void next(struct vs_client *c, uint64_t now)
{
    if (c->in_flight) return;
    if (!c->count) flush_sets(c);
    if (!c->count) flush_panel(c);
    if (c->count) {
        c->flight = c->queue[c->head];
        c->head = (c->head + 1) % QUEUE;
        c->count--;
        start(c, now);
    } else if (c->ready && c->has_browser && now - c->browse_ms >= BROWSE_MS) {
        c->browse_ms = now;
        c->flight.cmd = VSR_BROWSE;
        c->flight.n = 0;
        start(c, now);
    } else if (c->ready && c->tempo_known >= 0 && now - c->tempo_ms >= TEMPO_MS) {
        c->tempo_ms = now;
        c->flight.cmd = VSR_TEMPO;
        c->flight.n = 0;
        start(c, now);
    } else if (c->ready && c->show_on && c->show.known >= 0 && now - c->show_ms >= SHOW_MS) {
        c->show_ms = now;
        c->flight.cmd = VSR_SHOW;
        c->flight.n = 0;
        start(c, now);
    } else if (c->ready && c->lcd.known >= 0 && now - c->lcd_ms >= LCD_MS) {
        c->lcd_ms = now;
        c->flight.cmd = VSR_LCD;
        c->flight.n = 0;
        start(c, now);
    } else if (c->ready && now - c->poll_ms >= POLL_MS) {
        c->poll_ms = now;
        c->flight.cmd = VSR_STATE;
        c->flight.n = 0;
        start(c, now);
    }
}

void vs_client_tick(struct vs_client *c, uint64_t now)
{
    if (c->map) { roland_tick(c, now); return; }
    if (c->in_flight && now - c->sent_ms >= TIMEOUT_MS) {
        if (c->connected && ++c->tries <= (c->has_browser ? BUSY_TRIES : RETRIES)) {
            transmit(c, now);
        } else if (c->connected) {
            vs_client_reset(c);
            c->sent_ms = now;
            emit(c, VS_EV_LOST, 0);
        } else {
            c->in_flight = 0;               /* still looking: probe again below */
        }
    }
    if (!c->connected) {
        if (!c->found && !c->in_flight && (!c->sent_ms || now - c->sent_ms >= PROBE_MS)) {
            int k = c->probe_step++ % (c->nprobes + 1);         /* ours first, then the others in turn */
            if (k == 0) {
                c->flight.cmd = VSR_INFO;
                c->flight.n = 0;
                start(c, now ? now : 1);
            } else {
                c->sent_ms = now ? now : 1;
                c->io.send(c->io.user, c->probe[k - 1].request, c->probe[k - 1].nrequest);
            }
        }
        return;
    }
    next(c, now);
}

/* ---------- replies ---------- */

struct reader { const uint8_t *p; int n, bad; };

static int get(struct reader *r)
{
    if (r->n <= 0) { r->bad = 1; return 0; }
    r->n--;
    return *r->p++;
}
static int get14(struct reader *r) { int a = get(r); return a | get(r) << 7; }
static uint32_t get28(struct reader *r) { uint32_t a = (uint32_t)get14(r); return a | (uint32_t)get14(r) << 14; }

static void get_str(struct reader *r, char *out, int size)
{
    int i = 0, b;
    while ((b = get(r)) != 0) if (i < size - 1) out[i++] = (char)b;
    out[i] = 0;
}

/* a patch name: 16 bytes, 12 before protocol 7 (synth.name_len) */
static void get_name(struct vs_client *c, struct reader *r, char *out)
{
    const int len = c->synth.name_len;
    for (int i = 0; i < len; i++) out[i] = (char)get(r);
    int n = len;
    while (n && (out[n - 1] == ' ' || !out[n - 1])) n--;
    for (int i = n; i <= len; i++) out[i] = 0;
}

static void read_values(struct vs_client *c)
{
    for (int i = 0; i < c->synth.nparams; i += VSR_CHUNK) {
        int n = c->synth.nparams - i;
        push_ix(c, VSR_VALUES, i, 1, n < VSR_CHUNK ? n : VSR_CHUNK, 0);
    }
    c->values_dirty = 1;
}

/* a u14 of protocol 2 that was one byte in protocol 1 */
static int get_wide(const struct vs_client *c, struct reader *r) { return c->synth.protocol >= 2 ? get14(r) : get(r); }
/* a parameter index: u14 since protocol 3 */
static int get_ix(const struct vs_client *c, struct reader *r) { return c->synth.protocol >= 3 ? get14(r) : get(r); }

/* a slot as the instrument's protocol wants it; returns the bytes written */
static int put_slot(const struct vs_client *c, uint8_t *x, int slot)
{
    x[0] = (uint8_t)(slot & 127);
    if (c->synth.protocol < 2) return 1;
    x[1] = (uint8_t)(slot >> 7);
    return 2;
}

static void read_patches(struct vs_client *c, int from, int to)
{
    for (int s = from; s < to; s++)
        for (int i = 0; i < c->synth.nparams; i += VSR_CHUNK) {
            int n = c->synth.nparams - i;
            uint8_t x[5];
            int at = put_slot(c, x, s);
            at += put_ix(c, x + at, i);
            x[at++] = (uint8_t)(n < VSR_CHUNK ? n : VSR_CHUNK);
            push(c, VSR_PATCH, x, at);
        }
    c->bank_dirty = 1;
}

static int queued(const struct vs_client *c, int cmd)
{
    for (int i = 0; i < c->count; i++)
        if (c->queue[(c->head + i) % QUEUE].cmd == cmd) return 1;
    return 0;
}

static void got_info(struct vs_client *c, struct reader *r)
{
    struct vs_synth *s = &c->synth;
    int version = get(r);
    s->protocol = version;
    s->nparams = get_ix(c, r); s->npages = get(r); s->nfactory = version >= 6 ? get14(r) : get(r); s->nuser = get_wide(c, r);
    get_str(r, s->name, sizeof s->name);
    get_str(r, s->version, sizeof s->version);
    s->name_len = version >= 7 ? VSR_NAME_LEN : 12;
    c->has_browser = !r->bad && r->n > 0 && r->p[0] == 1;
    if (r->bad || version < 1 || version > VSR_VERSION || s->nparams > VS_MAX_PARAMS || s->npages > VS_MAX_PAGES ||
        s->nfactory + s->nuser > VS_MAX_PATCHES) {
        emit(c, VS_EV_ERROR, VSR_INFO);
        return;
    }
    c->connected = 1;
    for (int i = 0; i < s->nparams; i++) push_ix(c, VSR_PARAM, i, 0, 0, 0);
    for (int i = 0; i < s->npages; i++) push3(c, VSR_PAGE, 1, i, 0, 0);
    c->total = 0;                           /* set once the parameters say how much text to read */
}

static void got_param(struct vs_client *c, struct reader *r)
{
    int i = get_ix(c, r);
    if (i >= c->synth.nparams) return;
    struct vs_param *p = &c->synth.param[i];
    p->cc = get_wide(c, r); p->choices = get(r); p->def = get(r);
    get_str(r, p->label, sizeof p->label);
    p->max = p->choices ? p->choices - 1 : 127;
    if (p->choices > VSR_MAX_CHOICE_NAMES) p->choices = 0;      /* a number range: shown as a knob */
    for (int k = 0; k < p->choices; k++) get_str(r, p->name[k], VS_TEXT);
    if (!p->choices && VSR_FX_SLOT(p->cc))         /* an effect type's parameter: a plain number */
        for (int v = 0; v <= p->max; v++) snprintf(p->text[v], VS_TEXT, "%d", v);
    else if (!p->choices)
        for (int v = 0; v <= p->max; v += TEXT_CHUNK) push_ix(c, VSR_TEXT, i, 2, v, TEXT_CHUNK);
    if (i == c->synth.nparams - 1) {        /* the last one: now the rest of the handshake */
        read_patches(c, 0, c->synth.nfactory + c->synth.nuser);
        push3(c, VSR_STATE, 0, 0, 0, 0);
        c->total = c->count;
    }
}

static void got_state(struct vs_client *c, struct reader *r)
{
    struct vs_state s;
    memset(&s, 0, sizeof s);
    s.rev = get28(r); s.bankrev = get28(r); s.slot = get_wide(c, r); s.edited = get(r);
    s.cpu = get14(r); s.voice_limit = get(r); s.voices = get(r); s.channel = get(r); s.save = get(r);
    get_name(c, r, s.name);
    s.active = r->n > 0 ? get(r) : VSR_NOT_COUNTED;         /* older builds do not send it */
    if (s.active == VSR_NOT_COUNTED) s.active = -1;
    s.factoryrev = r->n >= 2 ? get14(r) : 0;                /* protocol 6 */
    s.user_bank = r->n >= 1 ? get(r) : VSR_NO_USER_BANK;    /* protocol 7 */
    if (s.user_bank > 9) s.user_bank = -1;
    if (r->bad) return;
    int values = !c->have_state || s.rev != c->state.rev;
    int bank = c->have_state && s.bankrev != c->state.bankrev;
    int factory = c->have_state && s.factoryrev != c->state.factoryrev;
    int changed = !c->have_state || memcmp(&s, &c->state, sizeof s);
    c->state = s;
    c->have_state = 1;
    if (values && !queued(c, VSR_VALUES)) read_values(c);
    if ((bank || factory) && !queued(c, VSR_PATCH))
        read_patches(c, factory ? 0 : c->synth.nfactory, bank ? c->synth.nfactory + c->synth.nuser : c->synth.nfactory);
    if (changed && c->ready) emit(c, VS_EV_STATE, 0);
    if (changed) c->show_ms = 0;                /* another patch, maybe: read the display soon */
}

/* ---------- browser ---------- */

static void push_first(struct vs_client *c, int cmd, int first)
{
    uint8_t x[2] = { (uint8_t)(first & 127), (uint8_t)(first >> 7) };
    push(c, cmd, x, 2);
}

/* reads the folder again, then the presets; a read already under way starts over when its reply comes */
static void read_lists(struct vs_client *c)
{
    c->browser.got_entries = c->browser.got_presets = 0;
    if (queued(c, VSR_ENTRIES) || queued(c, VSR_PRESETS)) c->restart = 1;
    else push_first(c, VSR_ENTRIES, 0);
}

static void got_browse(struct vs_client *c, struct reader *r)
{
    struct vs_browser b = c->browser;
    b.rev = get14(r);
    b.nentries = get14(r);
    b.npresets = get14(r);
    b.preset = get14(r);
    b.state = get(r);
    b.percent = get(r);
    b.used_kb = get28(r);
    b.total_kb = get28(r);
    get_str(r, b.dir, sizeof b.dir);
    get_str(r, b.file, sizeof b.file);
    get_str(r, b.error, sizeof b.error);
    if (r->bad) return;
    if (b.nentries > VS_MAX_ENTRIES) b.nentries = VS_MAX_ENTRIES;
    if (b.npresets > VS_MAX_PRESETS) b.npresets = VS_MAX_PRESETS;
    int lists = !c->have_browse || b.rev != c->browser.rev || b.nentries != c->browser.nentries ||
                b.npresets != c->browser.npresets;
    int changed = lists || b.preset != c->browser.preset || b.state != c->browser.state ||
                  b.percent != c->browser.percent || b.used_kb != c->browser.used_kb || strcmp(b.file, c->browser.file) ||
                  strcmp(b.dir, c->browser.dir) || strcmp(b.error, c->browser.error);
    c->browser = b;
    c->have_browse = 1;
    if (lists) read_lists(c);
    if (changed) { emit(c, VS_EV_BROWSE, 0); c->show_ms = 0; }
}

static void got_list(struct vs_client *c, int cmd, struct reader *r)
{
    struct vs_browser *b = &c->browser;
    if (c->restart) {
        c->restart = 0;
        push_first(c, VSR_ENTRIES, 0);
        return;
    }
    int first = get14(r), n = get(r);
    int entries = cmd == VSR_ENTRIES, total = entries ? b->nentries : b->npresets;
    int k = 0;
    for (; k < n && first + k < total; k++) {
        if (entries) {
            struct vs_entry *e = &b->entry[first + k];
            e->is_dir = get(r);
            get_str(r, e->name, sizeof e->name);
        } else {
            struct vs_preset *p = &c->presets[first + k];
            p->bank = get14(r);
            p->program = get(r);
            get_str(r, p->name, sizeof p->name);
        }
    }
    if (r->bad) return;
    if (entries) b->got_entries = first + k;
    else b->got_presets = first + k;
    if (first + k < total && k) {
        push_first(c, cmd, first + k);
    } else if (entries && b->npresets) {
        push_first(c, VSR_PRESETS, 0);
    } else {
        emit(c, VS_EV_LISTS, 0);
    }
}

static void got_reply(struct vs_client *c, int cmd, struct reader *r)
{
    switch (cmd) {
    case VSR_INFO: got_info(c, r); break;
    case VSR_PARAM: got_param(c, r); break;
    case VSR_PAGE: {
        int i = get(r);
        if (i >= c->synth.npages) break;
        struct vs_page *g = &c->synth.page[i];
        int n = c->synth.protocol >= 5 ? get(r) : 3;   /* any number since 5 */
        for (int k = 0; k < n; k++) { int p = get_ix(c, r); if (k < VS_PAGE_PARAMS) g->param[k] = p; }
        for (int k = n; k < VS_PAGE_PARAMS; k++) g->param[k] = VS_MAX_PARAMS;
        get_str(r, g->title, sizeof g->title);
        break;
    }
    case VSR_TEXT: {
        int p = get_ix(c, r), first = get(r), n = get(r);
        if (p >= c->synth.nparams) break;
        for (int k = 0; k < n && first + k < 128; k++) get_str(r, c->synth.param[p].text[first + k], VS_TEXT);
        break;
    }
    case VSR_STATE: got_state(c, r); break;
    case VSR_LCD: {
        struct vs_lcd l;
        memset(&l, 0, sizeof l);                /* compared whole, padding included */
        l.known = 1;
        l.cursor = get(r); l.col = get(r); l.row = get(r);
        for (int k = 0; k < 2; k++) for (int i = 0; i < 16; i++) l.text[k][i] = (char)get(r);
        if (c->synth.protocol >= 4) for (int k = 0; k < 8; k++) for (int i = 0; i < 8; i++) l.glyph[k][i] = (unsigned char)get(r);
        if (r->n >= 5) { l.have_leds = 1; for (int i = 0; i < 5; i++) l.leds[i] = get(r); }     /* protocol 6 */
        if (r->bad) break;
        if (memcmp(&l, &c->lcd, sizeof l)) { c->lcd = l; emit(c, VS_EV_LCD, 0); }
        break;
    }
    case VSR_SHOW: {
        struct vs_show s;
        memset(&s, 0, sizeof s);                /* compared whole */
        s.known = 1;
        s.n = get(r);
        if (s.n > VSR_SHOW_LINES) s.n = VSR_SHOW_LINES;
        for (int k = 0; k < s.n; k++) get_str(r, s.line[k], VSR_SHOW_LEN);
        if (r->bad) break;
        if (memcmp(&s, &c->show, sizeof s)) { c->show = s; emit(c, VS_EV_SHOW, 0); }
        break;
    }
    case VSR_WAVE: {
        int p = get_ix(c, r), v = get(r);
        struct vs_wave *w = find_wave(c, p, v);
        if (!w) break;
        w->kind = get(r); w->loop_from = get(r); w->loop_to = get(r);
        for (int i = 0; i < VS_WAVE_POINTS; i++) { w->low[i] = (uint8_t)get(r); w->high[i] = (uint8_t)get(r); }
        if (r->bad) w->kind = VS_WAVE_NONE;
        w->state = 2;
        emit(c, VS_EV_WAVE, p);
        break;
    }
    case VSR_TEMPO: {
        int v = get14(r), source = get(r);
        if (r->bad) break;
        if (c->tempo_known != 1 || v != c->tempo10 || source != c->tempo_source) {
            c->tempo_known = 1;
            c->tempo10 = v;
            c->tempo_source = source;
            emit(c, VS_EV_TEMPO, 0);
        }
        break;
    }
    case VSR_KNOBS: {
        int own[3], used[3];
        for (int k = 0; k < 3; k++) { own[k] = get14(r); used[k] = get14(r); }
        if (r->bad) break;
        for (int k = 0; k < 3; k++) {
            c->knob_own[k] = own[k] >= c->synth.nparams ? -1 : own[k];
            c->knob_used[k] = used[k] >= c->synth.nparams ? -1 : used[k];
        }
        emit(c, VS_EV_KNOBS, 0);
        break;
    }
    case VSR_PATTERNS:
        c->pat_count = get(r);
        c->pat_steps = get(r);
        if (r->bad || c->pat_count > 8 || c->pat_steps > VS_PAT_STEPS) c->pat_count = c->pat_steps = 0;
        emit(c, VS_EV_PATTERN, -1);
        break;
    case VSR_PATGET: {
        get14(r);
        int k = get(r), first = get(r), n = get(r);
        if (k >= 8 || r->bad) break;
        struct vs_unit_pattern *p = &c->pattern[k];
        if (!first) memset(p, 0, sizeof *p);
        p->length = get(r); p->mode = get(r); p->scale = get(r); p->root = get(r); p->swing = get(r); p->gate = get(r);
        p->velocity = get(r); p->accent = get(r);
        for (int i = 0; i < n && first + i < VS_PAT_STEPS; i++) {
            p->degrees[first + i] = get28(r);
            p->octave[first + i] = get(r) - 2;
            p->flags[first + i] = get(r);
        }
        if (!r->bad) emit(c, VS_EV_PATTERN, k);
        break;
    }
    case VSR_BROWSE: got_browse(c, r); break;
    case VSR_ENTRIES:
    case VSR_PRESETS: got_list(c, cmd, r); break;
    case VSR_VALUES: {
        int first = get_ix(c, r), n = get(r);
        for (int k = 0; k < n && first + k < c->synth.nparams; k++) {
            int v = get(r);
            if (!r->bad) c->value[first + k] = (uint8_t)v;
        }
        if (c->values_dirty && !queued(c, VSR_VALUES)) {
            c->values_dirty = 0;
            if (c->ready) emit(c, VS_EV_VALUES, 0);
        }
        break;
    }
    case VSR_PATCH: {
        int slot = get_wide(c, r), first = get_ix(c, r), n = get(r);
        if (slot >= VS_MAX_PATCHES) break;
        struct vs_patch *p = &c->bank[slot];
        get_name(c, r, p->name);
        for (int k = 0; k < n && first + k < VS_MAX_PARAMS; k++) p->value[first + k] = (uint8_t)get(r);
        if (c->bank_dirty && !queued(c, VSR_PATCH)) {
            c->bank_dirty = 0;
            if (c->ready) emit(c, VS_EV_BANK, 0);
        }
        break;
    }
    }
}

void vs_client_input(struct vs_client *c, const uint8_t *m, int n, uint64_t now)
{
    if (c->map) {
        if (n >= 6 && m[0] == 0xF0 && m[1] == VSR_ID0 && m[2] == VSR_ID1) rp_input(c, m, n);
        else roland_input(c, m, n, now);
        return;
    }
    if (!c->connected && !c->found)
        for (int k = 0; k < c->nprobes; k++) {
            const struct vs_probe *p = &c->probe[k];
            int i = 0;
            while (i < p->nreply && i < n && (p->reply[i] == 0xFF || p->reply[i] == m[i])) i++;
            if (i == p->nreply) {
                c->found = 1;                   /* until reset: the caller chooses the map */
                c->in_flight = 0;
                emit(c, VS_EV_FOUND, k);
                return;
            }
        }
    if (n < 6 || m[0] != 0xF0 || m[1] != VSR_ID0 || m[2] != VSR_ID1 || m[n - 1] != 0xF7) return;
    if (!c->in_flight || m[4] != c->seq) return;
    struct reader r = { m + 5, n - 6, 0 };
    if (m[3] == VSR_REFUSED) {
        c->in_flight = 0;
        if (c->flight.cmd == VSR_ENTRIES || c->flight.cmd == VSR_PRESETS) c->have_browse = 0;  /* list changed */
        else if (c->flight.cmd == VSR_PATTERNS || c->flight.cmd == VSR_PATGET || c->flight.cmd == VSR_PATPUT) {
            if (c->flight.cmd == VSR_PATTERNS) { c->pat_count = c->pat_steps = 0; emit(c, VS_EV_PATTERN, -1); }
        }
        else if (c->flight.cmd == VSR_WAVE) {               /* no wave there, or an older build */
            struct vs_wave *w = find_wave(c, c->flight.data[0], c->flight.data[1]);
            if (w) { w->state = 2; w->kind = VS_WAVE_NONE; emit(c, VS_EV_WAVE, w->param); }
        }
        else if (c->flight.cmd == VSR_TEMPO) {              /* a synth without tempo, or an older build */
            c->tempo_known = -1;
            emit(c, VS_EV_TEMPO, 0);
        }
        else if (c->flight.cmd == VSR_SHOW) {               /* no large display */
            if (c->show.known >= 0) { c->show.known = -1; emit(c, VS_EV_SHOW, 0); }
        }
        else if (c->flight.cmd == VSR_LCD || c->flight.cmd == VSR_PANEL) {      /* older instrument */
            if (c->lcd.known >= 0) { c->lcd.known = -1; emit(c, VS_EV_LCD, 0); }
        }
        else emit(c, VS_EV_ERROR, c->flight.cmd);
    } else if (m[3] == (c->flight.cmd | VSR_REPLY)) {
        c->in_flight = 0;
        got_reply(c, c->flight.cmd, &r);
    } else {
        return;
    }
    if (c->connected && !c->ready) {
        if (c->total && !c->count && c->have_state && !c->values_dirty) {
            c->ready = 1;
            emit(c, VS_EV_READY, 0);
        } else if (c->total) {
            int done = c->total - c->count;
            emit(c, VS_EV_PROGRESS, done < 0 ? 99 : done * 99 / c->total);
        }
    }
    if (c->connected) next(c, now);
}

/* ---------- changes ---------- */

void vs_client_set(struct vs_client *c, int p, int v)
{
    if (!c->ready || p < 0 || p >= c->synth.nparams) return;
    int max = c->synth.param[p].max;
    v = v < 0 ? 0 : v > max ? max : v;
    if (v == vs_client_value(c, p)) return;
    if (c->pending[p] < 0) c->npending++;
    c->pending[p] = v;
}

/* a name as the unit takes it: synth.name_len bytes, spaces after it; returns that length */
static int name_bytes(const struct vs_client *c, uint8_t *out, const char *name)
{
    const int len = c->synth.name_len;
    int i = 0;
    for (; i < len && name[i]; i++) {
        unsigned char ch = (unsigned char)name[i];
        out[i] = ch >= 32 && ch < 127 ? ch : '?';
    }
    for (; i < len; i++) out[i] = ' ';
    return len;
}

static void roland_load(struct vs_client *c, int slot);
static void roland_rename(struct vs_client *c, const char *name);
static void roland_store(struct vs_client *c, int user, const char *name);

void vs_client_load(struct vs_client *c, int slot)
{
    if (!c->ready || slot < 0 || slot >= c->synth.nfactory + c->synth.nuser) return;
    if (c->map) { roland_load(c, slot); return; }
    flush_sets(c);
    uint8_t x[2];
    push(c, VSR_LOAD, x, put_slot(c, x, slot));
    push3(c, VSR_STATE, 0, 0, 0, 0);
}

void vs_client_user_bank(struct vs_client *c, int bank)
{
    if (!c->ready || c->map || c->synth.protocol < 7 || bank < 0 || bank > 9) return;
    uint8_t x[1] = { (uint8_t)bank };
    push(c, VSR_UBANK, x, 1);
    push3(c, VSR_STATE, 0, 0, 0, 0);
}

void vs_client_rename(struct vs_client *c, const char *name)
{
    uint8_t x[VSR_NAME_LEN];
    if (!c->ready) return;
    if (c->map) { roland_rename(c, name); return; }
    flush_sets(c);
    push(c, VSR_NAME, x, name_bytes(c, x, name));
    push3(c, VSR_STATE, 0, 0, 0, 0);
}

void vs_client_apply(struct vs_client *c, const struct vs_patch *p)
{
    if (!c->ready || c->map) return;                /* roland: no patch files yet */
    for (int i = 0; i < c->synth.nparams; i++) vs_client_set(c, i, p->value[i]);
    vs_client_rename(c, p->name);
    emit(c, VS_EV_VALUES, 0);
}

static void push_slot_name(struct vs_client *c, int cmd, int user, const char *name)
{
    uint8_t x[2 + VSR_NAME_LEN];
    int n = put_slot(c, x, user);
    push(c, cmd, x, n + name_bytes(c, x + n, name));
}

void vs_client_store(struct vs_client *c, int user, const char *name)
{
    if (!c->ready || user < 0 || user >= c->synth.nuser) return;
    if (c->map) { roland_store(c, user, name); return; }
    flush_sets(c);
    push_slot_name(c, VSR_STORE, user, name);
    push3(c, VSR_STATE, 0, 0, 0, 0);
}

int vs_client_factory_writable(struct vs_client *c, int on)
{
    if (!c->ready || c->map || c->synth.protocol < 8 || !c->synth.nfactory) return 0;
    uint8_t x[1] = { (uint8_t)(on != 0) };
    push(c, VSR_FACTORY, x, 1);
    return 1;
}

void vs_client_store_factory(struct vs_client *c, int slot, const char *name)
{
    if (!c->ready || c->map || c->synth.protocol < 8 || slot < 0 || slot >= c->synth.nfactory) return;
    flush_sets(c);
    push_slot_name(c, VSR_FSTORE, slot, name);
    push3(c, VSR_STATE, 0, 0, 0, 0);
}

void vs_client_write(struct vs_client *c, int user, const struct vs_patch *p)
{
    if (!c->ready || c->map || user < 0 || user >= c->synth.nuser) return;
    flush_sets(c);
    for (int i = 0; i < c->synth.nparams; i += VSR_CHUNK) {
        uint8_t x[3 + VSR_CHUNK];
        int n = c->synth.nparams - i, at = put_ix(c, x, i);
        if (n > VSR_CHUNK) n = VSR_CHUNK;
        x[at++] = (uint8_t)n;
        for (int k = 0; k < n; k++) x[at++] = p->value[i + k] & 127;
        push(c, VSR_PUT, x, at);
    }
    push_slot_name(c, VSR_COMMIT, user, p->name);
    push3(c, VSR_STATE, 0, 0, 0, 0);
}

const struct vs_browser *vs_client_browser(const struct vs_client *c) { return c->has_browser ? &c->browser : 0; }

static void browser_command(struct vs_client *c, int cmd, int value, int bytes)
{
    if (!c->ready || !c->has_browser) return;
    uint8_t x[2] = { (uint8_t)(value & 127), (uint8_t)(value >> 7) };
    flush_sets(c);
    push(c, cmd, x, bytes);
    push3(c, VSR_BROWSE, 0, 0, 0, 0);
}

void vs_client_open(struct vs_client *c, int entry)
{
    if (entry >= 0 && entry < c->browser.nentries) browser_command(c, VSR_OPEN, entry, 2);
}

void vs_client_select(struct vs_client *c, int preset)
{
    if (preset >= 0 && preset < c->browser.npresets) browser_command(c, VSR_SELECT, preset, 2);
}

void vs_client_drive(struct vs_client *c, int drive) { browser_command(c, VSR_DRIVE, drive != 0, 1); }
void vs_client_save_settings(struct vs_client *c) { browser_command(c, VSR_SAVE, 0, 0); }

void vs_client_save_as(struct vs_client *c, int slot, const char *name)
{
    if (!c->ready || !vs_client_browser(c) || slot < 0 || slot > 16383) return;
    flush_sets(c);
    push_slot_name(c, VSR_WRITE, slot, name);
    push3(c, VSR_STATE, 0, 0, 0, 0);
}

/* ---------- front panel ---------- */

void vs_client_key(struct vs_client *c, int key, int down)
{
    if (!c->ready || c->lcd.known < 0) return;
    if (c->map) {                           /* OS 1.07: sent by rp_tick, in order with the knobs and VALUE */
        if (c->rp_nkeys < 16) { c->rp_key[c->rp_nkeys][0] = key; c->rp_key[c->rp_nkeys++][1] = down; }
        c->rp_lcd_ms = 0;
        return;
    }
    flush_sets(c);
    flush_panel(c);                         /* movements first: the order matters to the unit */
    uint8_t x[2] = { (uint8_t)(down ? VSR_PANEL_PRESS : VSR_PANEL_RELEASE), (uint8_t)(key & 127) };
    push(c, VSR_PANEL, x, 2);
    c->lcd_ms = c->poll_ms = 0;
}

void vs_client_knob(struct vs_client *c, int knob, int pos)
{
    if (!c->ready || c->lcd.known < 0 || knob < 0 || knob > 2) return;
    c->knob[knob] = pos < 0 ? 0 : pos > 127 ? 127 : pos;
}

void vs_client_turn(struct vs_client *c, int steps)
{
    if (!c->ready || c->lcd.known < 0) return;
    c->turn += steps;
}

/* ---------- roland ---------- */

static void r_push(struct vs_client *c, int cmd, int addr, int size, const uint8_t *data, int n, int wait)
{
    if (c->count >= QUEUE) return;
    struct request *r = &c->queue[(c->head + c->count++) % QUEUE];
    memset(r, 0, sizeof *r);
    r->cmd = cmd;
    r->addr = addr;
    r->size = size;
    r->wait = wait;
    r->n = n;
    if (n) memcpy(r->data, data, (size_t)n);
}

static void r_short(struct vs_client *c, int status, int d1, int d2, int wait)
{
    uint8_t x[3] = { (uint8_t)status, (uint8_t)d1, (uint8_t)d2 };
    r_push(c, R_SHORT, 0, 0, x, 3, wait);
}

/* data in DT1 messages of at most R_CHUNK bytes */
static void r_write(struct vs_client *c, int addr, const uint8_t *data, int n)
{
    for (int i = 0; i < n; i += R_CHUNK) r_push(c, R_DT1, addr + i, 0, data + i, n - i < R_CHUNK ? n - i : R_CHUNK, R_GAP_MS);
}

/* where the patches of the selected bank are, or R_BANK_NONE */
static int r_bank_base(const struct vs_client *c)
{
    const struct vs_rmap *m = c->map;
    int b = c->synth.bank;
    return b >= 0 && m->bank_at[b] != R_BANK_SHARED ? m->bank_at[b] : m->bank_address;
}

static void r_read_name(struct vs_client *c, int slot)
{
    const struct vs_rmap *m = c->map;
    int base = r_bank_base(c);
    if (base != R_BANK_NONE) r_push(c, R_RQ1, base + slot * m->bank_stride + m->bank_name_offset, m->bank_name_len, 0, 0, 0);
}

static void r_read_names(struct vs_client *c)
{
    if (r_bank_base(c) == R_BANK_NONE) {    /* names from the description, or numbers only */
        int b = c->synth.bank, known = b >= 0 && c->map->bank_has_names[b];
        for (int s = 0; s < c->synth.nuser; s++) {
            if (known) memcpy(c->bank[s].name, c->map->bank_names[b][s], sizeof c->bank[s].name);
            else c->bank[s].name[0] = 0;
        }
        if (c->ready) emit(c, VS_EV_BANK, 0);
        return;
    }
    for (int s = 0; s < c->map->nslots; s++) r_read_name(c, s);
}

/* where region i is now (a region that follows the indirect parameter moves with it) */
static int r_region_addr(const struct vs_client *c, int i)
{
    const struct vs_rmap *m = c->map;
    return m->region[i][0] + (m->region[i][2] == R_FOLLOW_INDIRECT ? c->ind * m->indirect_stride : 0);
}

/* where parameter p is now; -1 = the selector, which has no address */
static int r_addr(const struct vs_client *c, int p)
{
    const struct vs_rmap *m = c->map;
    if (m->address[p] < 0) return -1;
    return m->address[p] + (m->follow[p] == R_FOLLOW_SELECT ? c->sel * m->select_stride :
                            m->follow[p] == R_FOLLOW_INDIRECT ? c->ind * m->indirect_stride : 0);
}

/* where the n bytes at addr are in c->edit, or -1 */
static int r_off(const struct vs_client *c, int addr, int n)
{
    const struct vs_rmap *m = c->map;
    if (addr < 0) return -1;
    if (!m->nregions) {
        int off = addr - m->edit_address;
        return off >= 0 && off + n <= m->edit_size && off + n <= R_EDIT_MAX ? off : -1;
    }
    for (int i = 0, at = 0; i < m->nregions; at += m->region[i][1], i++) {
        int off = addr - r_region_addr(c, i);
        if (off >= 0 && off + n <= m->region[i][1]) return at + off;
    }
    return -1;
}

/* parameter p's value on the unit, from c->edit; -1 = not there */
static int r_raw(const struct vs_client *c, int p)
{
    int n = c->map->nibbles[p] == 1 ? 1 : 2, off = r_off(c, r_addr(c, p), n);
    if (off < 0) return -1;
    const uint8_t *b = c->edit + off;
    return c->map->nibbles[p] == 2 ? (b[0] & 15) << 4 | (b[1] & 15) : c->map->nibbles[p] == R_SEPTETS ? (b[0] & 127) << 7 | (b[1] & 127) : b[0];
}

static void r_read_current(struct vs_client *c)
{
    if (c->map->current_address >= 0) r_push(c, R_RQ1, c->map->current_address, 3, 0, 0, 0);
}

static void r_read_edit(struct vs_client *c)
{
    const struct vs_rmap *m = c->map;
    for (int i = 0; i < m->nregions; i++) r_push(c, R_RQ1, r_region_addr(c, i), m->region[i][1], 0, 0, 0);
    if (m->nregions) return;
    if (!m->read_ranges) { r_push(c, R_RQ1, m->edit_address, m->edit_size, 0, 0, 0); return; }
    for (int i = 0; i < m->nranges; i++) r_push(c, R_RQ1, m->edit_address + m->range[i][0], m->range[i][1], 0, 0, 0);
}

/* r is a read of the edit area (whole, or one range when read by range, or one region) */
static int r_is_edit(const struct vs_client *c, const struct request *r)
{
    const struct vs_rmap *m = c->map;
    for (int i = 0; i < m->nregions; i++) if (r->addr == r_region_addr(c, i) && r->size == m->region[i][1]) return 1;
    if (m->nregions) return 0;
    if (r->addr == m->edit_address && r->size == m->edit_size) return 1;
    for (int i = 0; m->read_ranges && i < m->nranges; i++)
        if (r->addr == m->edit_address + m->range[i][0] && r->size == m->range[i][1]) return 1;
    return 0;
}

static void r_decode_name(const struct vs_rmap *m, const uint8_t *b, int len, char *out)
{
    int n = len < VS_NAME_LEN ? len : VS_NAME_LEN;
    for (int i = 0; i < n; i++)
        out[i] = m->charset[0] ? (b[i] < 64 ? m->charset[b[i]] : '?') : (b[i] >= 32 && b[i] < 127 ? (char)b[i] : '?');
    while (n && out[n - 1] == ' ') n--;
    out[n] = 0;
}

static void r_encode_name(const struct vs_rmap *m, const char *name, uint8_t *out)
{
    int end = 0;
    for (int i = 0; i < m->name_len; i++) {
        if (!end && !name[i]) end = 1;
        char ch = end ? ' ' : name[i];
        if (!m->charset[0]) { out[i] = (uint8_t)(ch >= 32 && ch < 127 ? ch : '?'); continue; }
        const char *at = strchr(m->charset, ch);
        out[i] = at && ch ? (uint8_t)(at - m->charset) : 0;     /* not in the set: the first character (space) */
    }
}

void vs_client_use_map(struct vs_client *c, const struct vs_rmap *map)
{
    if (!c->found || c->connected) return;
    c->map = map;
    c->synth = map->synth;
    c->synth.nfactory = 0;
    c->synth.nuser = map->nslots < VS_MAX_PATCHES ? map->nslots : VS_MAX_PATCHES;
    c->synth.name_len = map->name_len < VS_NAME_LEN ? map->name_len : VS_NAME_LEN;
    c->synth.bank = -1;                     /* the unit does not say which bank it is on */
    memset(&c->state, 0, sizeof c->state);
    c->state.channel = map->channel;
    c->state.slot = -1;                     /* the unit does not say which patch it is on */
    c->state.active = -1;
    c->have_state = 1;
    memset(&c->lcd, 0, sizeof c->lcd);      /* known 0: is there a remote panel (os107/remote)? rp_tick asks */
    c->rp_in_flight = c->rp_nkeys = 0;
    c->rp_lcd_ms = 0;
    c->knob[0] = c->knob[1] = c->knob[2] = -1;
    c->turn = 0;
    if (!map->remote_panel) c->lcd.known = -1;                  /* no front panel over MIDI */
    c->connected = 1;
    c->in_flight = 0;
    c->count = 0;
    c->sel = c->ind = 0;
    r_read_current(c);                      /* its bank first, then that bank's names */
    r_read_edit(c);
    if (map->current_address < 0) r_read_names(c);
    c->total = c->count + (map->current_address < 0 ? 0 : map->nslots);
}

static void roland_transmit(struct vs_client *c, uint64_t now)
{
    const struct vs_rmap *m = c->map;
    const struct request *r = &c->flight;
    c->sent_ms = now;
    if (r->cmd == R_SHORT) {
        if (c->io.send_short) c->io.send_short(c->io.user, r->data[0] | ((m->channel - 1) & 15), r->data[1], r->data[2]);
        return;
    }
    uint8_t x[16 + PAYLOAD];
    int n = 0, sum = 0;
    x[n++] = 0xF0; x[n++] = 0x41; x[n++] = (uint8_t)m->device;
    for (int i = 0; i < m->nmodel; i++) x[n++] = m->model[i];
    x[n++] = (uint8_t)r->cmd;
    int from = n;
    for (int i = m->address_bytes - 1; i >= 0; i--) x[n++] = (uint8_t)(r->addr >> (7 * i) & 127);
    if (r->cmd == R_RQ1)
        for (int i = m->address_bytes - 1; i >= 0; i--) x[n++] = (uint8_t)(r->size >> (7 * i) & 127);
    else
        for (int i = 0; i < r->n; i++) x[n++] = r->data[i] & 127;
    for (int i = from; i < n; i++) sum += x[i];
    x[n++] = (uint8_t)(-sum & 127);
    x[n++] = 0xF7;
    c->io.send(c->io.user, x, n);
}

static void r_apply_edit(struct vs_client *c);

static void roland_flush_sets(struct vs_client *c)
{
    int moved = 0;
    for (int p = 0; c->npending && p < c->synth.nparams; p++) {
        if (c->pending[p] < 0) continue;
        c->value[p] = (uint8_t)c->pending[p];
        c->pending[p] = -1;
        c->npending--;
        if (p == c->map->select_param) {     /* another part shown: nothing to send */
            c->sel = c->value[p];
            moved = 1;
            continue;
        }
        int raw = c->value[p] + c->map->min[p], wide = c->map->nibbles[p], n = wide == 1 ? 1 : 2;
        uint8_t v[2] = { (uint8_t)(raw & 127), 0 };
        if (wide == 2) { v[0] = (uint8_t)(raw >> 4 & 15); v[1] = (uint8_t)(raw & 15); }
        if (wide == R_SEPTETS) { v[0] = (uint8_t)(raw >> 7 & 127); v[1] = (uint8_t)(raw & 127); }
        int addr = r_addr(c, p), off = r_off(c, addr, n);
        if (off >= 0) memcpy(c->edit + off, v, (size_t)n);
        r_write(c, addr, v, n);
        moved |= c->map->nregions > 0;      /* other controls may show the same byte */
        if (!c->state.edited) { c->state.edited = 1; emit(c, VS_EV_STATE, 0); }
    }
    if (moved) r_apply_edit(c);
    if (moved && c->ready) emit(c, VS_EV_VALUES, 0);    /* the selector, and what follows it */
}

/* the edit area just read: its values and name */
static void r_apply_edit(struct vs_client *c)
{
    const struct vs_rmap *m = c->map;
    int changed = 0;
    if (m->indirect_param >= 0) {           /* the shown part's sample: read the other one */
        int ind = r_raw(c, m->indirect_param);
        if (ind >= 0 && ind != c->ind) {
            c->ind = ind;
            for (int i = 0; i < m->nregions; i++)
                if (m->region[i][2] == R_FOLLOW_INDIRECT) r_push(c, R_RQ1, r_region_addr(c, i), m->region[i][1], 0, 0, 0);
        }
    }
    for (int p = 0; p < c->synth.nparams; p++) {
        if (c->pending[p] >= 0) continue;   /* not sent yet: the unit still has the old value */
        int raw = r_raw(c, p);
        if (raw < 0) continue;
        raw -= m->min[p];
        uint8_t v = (uint8_t)(raw < 0 ? 0 : raw > c->synth.param[p].max ? c->synth.param[p].max : raw);
        if (v != c->value[p]) { c->value[p] = v; changed = 1; }
    }
    if (m->load_param >= 0 && c->value[m->load_param] != c->state.slot) {     /* the slot follows it */
        c->state.slot = c->value[m->load_param];
        if (c->ready) emit(c, VS_EV_STATE, 0);
    }
    char name[VS_NAME_LEN + 1];
    int off = r_off(c, m->name_address, m->name_len);
    if (off >= 0) r_decode_name(m, c->edit + off, m->name_len, name);
    else name[0] = 0;
    int renamed = strcmp(name, c->state.name) != 0;
    if (renamed) memcpy(c->state.name, name, sizeof name);
    if (c->ready && changed) emit(c, VS_EV_VALUES, 0);
    if (c->ready && renamed) emit(c, VS_EV_STATE, 0);
}

/* the unit's bank select and program: which bank and slot it is on */
static void r_apply_current(struct vs_client *c)
{
    const struct vs_rmap *m = c->map;
    const uint8_t *d = c->flight.data;
    int bank = -1, slot = -1;
    for (int b = 0; b < c->synth.nbanks && bank < 0; b++)
        if (d[0] == m->bank_msb && d[1] == m->bank_lsb[b] && d[2] >= m->bank_program[b] &&
            d[2] < m->bank_program[b] + c->synth.nuser) { bank = b; slot = d[2] - m->bank_program[b]; }
    if (bank != c->synth.bank || !c->ready) {       /* connecting: the names were left for now */
        c->synth.bank = bank;
        r_read_names(c);
        if (!c->ready) c->total = c->count + 1;
        if (c->ready) emit(c, VS_EV_BANK, 0);
    }
    if (slot != c->state.slot) {
        c->state.slot = slot;
        c->state.edited = 0;                /* another patch, chosen on the unit */
        if (c->ready) emit(c, VS_EV_STATE, 0);
    }
}

static void r_finished(struct vs_client *c)
{
    const struct vs_rmap *m = c->map;
    const struct request *r = &c->flight;
    c->in_flight = 0;
    if (r->raw) {                           /* vs_client_map_read() */
        c->raw_addr = r->addr;
        c->raw_len = r->size < PAYLOAD ? r->size : PAYLOAD;
        memcpy(c->raw, r->data, (size_t)c->raw_len);
        emit(c, VS_EV_DATA, r->addr);
        return;
    }
    if (r_is_edit(c, r)) { r_apply_edit(c); return; }
    if (r->addr == m->current_address && r->size == 3) { r_apply_current(c); return; }
    int base = r_bank_base(c);
    if (base == R_BANK_NONE) return;
    int rel = r->addr - base - m->bank_name_offset;
    if (rel >= 0 && rel % m->bank_stride == 0 && rel / m->bank_stride < c->synth.nuser && r->size == m->bank_name_len) {
        struct vs_patch *p = &c->bank[rel / m->bank_stride];
        char name[VS_NAME_LEN + 1];
        r_decode_name(m, r->data, m->bank_name_len, name);
        if (strcmp(name, p->name)) {
            memcpy(p->name, name, sizeof name);
            if (c->ready) emit(c, VS_EV_BANK, 0);
        }
    }
}

static void roland_input(struct vs_client *c, const uint8_t *x, int n, uint64_t now)
{
    const struct vs_rmap *m = c->map;
    int h = 3 + m->nmodel;                  /* F0 41 dev model.. */
    if (n < h + 3 + m->address_bytes || x[0] != 0xF0 || x[1] != 0x41 || x[2] != m->device || x[n - 1] != 0xF7) return;
    if (memcmp(x + 3, m->model, (size_t)m->nmodel) || x[h] != R_DT1) return;
    int sum = 0;
    for (int i = h + 1; i < n - 1; i++) sum += x[i];
    if (sum & 127) return;                  /* checksum */
    int addr = 0;
    for (int i = 0; i < m->address_bytes; i++) addr = addr << 7 | x[h + 1 + i];
    const uint8_t *d = x + h + 1 + m->address_bytes;
    int len = n - (h + 1 + m->address_bytes) - 2;
    for (int i = 0; i < len; i++) {
        int off = r_off(c, addr + i, 1);
        if (off >= 0) c->edit[off] = d[i];
    }
    struct request *r = &c->flight;
    if (!c->in_flight || r->cmd != R_RQ1 || addr < r->addr || addr >= r->addr + r->size) {
        if (c->ready && !c->in_flight) r_apply_edit(c);       /* sent by the unit itself (TxEdit) */
        return;
    }
    for (int i = 0; i < len && addr + i - r->addr < PAYLOAD; i++) r->data[addr + i - r->addr] = d[i];   /* names */
    c->got += len;
    if (c->got < r->size && addr + len < r->addr + r->size) return;    /* the unit leaves out unused addresses */
    r_finished(c);
    if (!c->ready) {
        if (!c->count) {
            for (int s = 0; c->state.slot < 0 && s < c->synth.nuser; s++)    /* the slot the edited patch came from */
                if (!strcmp(c->bank[s].name, c->state.name)) c->state.slot = s;
            c->ready = 1;
            emit(c, VS_EV_READY, 0);
        } else {
            emit(c, VS_EV_PROGRESS, (c->total - c->count) * 99 / (c->total ? c->total : 1));
        }
    }
    roland_tick(c, now);
}

/* ---------- the remote panel of OS 1.07 (os107/remote): our LCD and PANEL requests, one at a time, beside the Roland SysEx ---------- */

#define RP_TIMEOUT_MS 300
#define RP_TRIES 3

static void rp_send(struct vs_client *c, int cmd, const uint8_t *x, int n, uint64_t now)
{
    int k = 0;
    c->rp_seq = (c->rp_seq + 1) & 127;
    c->rp_msg[k++] = 0xF0; c->rp_msg[k++] = VSR_ID0; c->rp_msg[k++] = VSR_ID1; c->rp_msg[k++] = (uint8_t)cmd;
    c->rp_msg[k++] = (uint8_t)c->rp_seq;
    if (n) memcpy(c->rp_msg + k, x, (size_t)n);
    k += n;
    c->rp_msg[k++] = 0xF7;
    c->rp_n = k;
    c->rp_in_flight = 1;
    c->rp_tries = 0;
    c->rp_sent = now;
    c->io.send(c->io.user, c->rp_msg, c->rp_n);
}

static void rp_tick(struct vs_client *c, uint64_t now)
{
    if (c->lcd.known < 0) return;
    if (c->rp_in_flight) {
        if (now - c->rp_sent < RP_TIMEOUT_MS) return;
        if (++c->rp_tries < RP_TRIES) { c->rp_sent = now; c->io.send(c->io.user, c->rp_msg, c->rp_n); return; }
        c->rp_in_flight = 0;
        if (c->lcd.known == 0) { c->lcd.known = -1; emit(c, VS_EV_LCD, 0); }      /* the plain OS: no remote panel */
        return;
    }
    uint8_t x[2 * VSR_MAX_PANEL];
    int n = 0;
    while (c->rp_nkeys && n < 2 * VSR_MAX_PANEL) {
        x[n++] = (uint8_t)(c->rp_key[0][1] ? VSR_PANEL_PRESS : VSR_PANEL_RELEASE);
        x[n++] = (uint8_t)(c->rp_key[0][0] & 127);
        memmove(c->rp_key[0], c->rp_key[1], sizeof c->rp_key[0] * (size_t)--c->rp_nkeys);
    }
    for (int k = 0; k < 3 && n < 2 * VSR_MAX_PANEL; k++)
        if (c->knob[k] >= 0) { x[n++] = (uint8_t)(VSR_PANEL_KNOB + k); x[n++] = (uint8_t)c->knob[k]; c->knob[k] = -1; }
    while (c->turn && n < 2 * VSR_MAX_PANEL) {
        int d = c->turn > 0 ? 1 : -1;
        x[n++] = VSR_PANEL_TURN;
        x[n++] = (uint8_t)(d & 127);
        c->turn -= d;
    }
    if (n) { rp_send(c, VSR_PANEL, x, n, now); c->rp_lcd_ms = 0; return; }
    if (now - c->rp_lcd_ms >= LCD_MS) { c->rp_lcd_ms = now; rp_send(c, VSR_LCD, 0, 0, now); }
}

static void rp_input(struct vs_client *c, const uint8_t *m, int n)
{
    if (!c->rp_in_flight || m[4] != c->rp_seq || m[n - 1] != 0xF7) return;
    c->rp_in_flight = 0;
    if (m[3] != (VSR_LCD | VSR_REPLY)) return;
    struct reader r = { m + 5, n - 6, 0 };
    struct vs_lcd l;
    memset(&l, 0, sizeof l);
    l.known = 1;
    l.cursor = get(&r); l.col = get(&r); l.row = get(&r);
    for (int k = 0; k < 2; k++) for (int i = 0; i < 16; i++) l.text[k][i] = (char)get(&r);
    if (r.n >= 64) for (int k = 0; k < 8; k++) for (int i = 0; i < 8; i++) l.glyph[k][i] = (unsigned char)get(&r);
    if (r.n >= 5) { l.have_leds = 1; for (int i = 0; i < 5; i++) l.leds[i] = get(&r); }
    if (r.bad) return;
    if (memcmp(&l, &c->lcd, sizeof l)) { c->lcd = l; emit(c, VS_EV_LCD, 0); }
}

static void roland_tick(struct vs_client *c, uint64_t now)
{
    if (c->connected) rp_tick(c, now);
    if (c->in_flight) {
        if (now - c->sent_ms < TIMEOUT_MS) return;
        if (++c->tries <= RETRIES) { c->got = 0; transmit(c, now); return; }
        vs_client_reset(c);
        c->sent_ms = now;
        emit(c, VS_EV_LOST, 0);
        return;
    }
    if (now < c->wait_until) return;
    if (!c->count) flush_sets(c);
    c->polling = 0;
    if (!c->count) {
        if (!c->ready || now - c->poll_ms < R_POLL_MS) return;
        c->poll_ms = now;
        r_read_current(c);                  /* the unit's own patch choice */
        r_read_edit(c);                     /* edits on the unit's own panel */
        r_read_name(c, c->name_poll++ % c->synth.nuser);    /* and, slowly, the bank's names */
        c->polling = 1;
    }
    c->flight = c->queue[c->head];
    c->head = (c->head + 1) % QUEUE;
    c->count--;
    c->tries = 0;
    c->got = 0;
    transmit(c, now ? now : 1);
    if (c->flight.cmd == R_RQ1) c->in_flight = 1;
    else c->wait_until = now + (uint64_t)c->flight.wait;
}

/* bank select for the current bank, then the program */
static void r_select(struct vs_client *c, int program)
{
    const struct vs_rmap *m = c->map;
    if (c->synth.nbanks && c->synth.bank >= 0) {        /* unknown: stay on the unit's bank */
        r_short(c, 0xB0, 0, m->bank_msb, 0);
        r_short(c, 0xB0, 32, m->bank_lsb[c->synth.bank], 0);
        program += m->bank_program[c->synth.bank];
    }
    r_short(c, 0xC0, program & 127, 0, R_LOAD_MS);
}

static void roland_load(struct vs_client *c, int slot)
{
    if (c->map->load_param >= 0) {          /* OS 1.07: the shown part's sample number */
        if (c->pending[c->map->load_param] < 0) c->npending++;
        c->pending[c->map->load_param] = slot;
    }
    flush_sets(c);
    if (c->map->load_param < 0) r_select(c, slot);
    r_read_edit(c);
    c->state.slot = slot;
    c->state.edited = 0;
    emit(c, VS_EV_STATE, 0);
}

void vs_client_bank(struct vs_client *c, int bank)
{
    if (!c->ready || !c->map || bank < 0 || bank >= c->synth.nbanks || bank == c->synth.bank) return;
    flush_sets(c);
    c->synth.bank = bank;
    r_select(c, 0);
    r_read_edit(c);
    r_read_names(c);
    c->state.slot = 0;
    c->state.edited = 0;
    emit(c, VS_EV_STATE, 0);
}

static void roland_rename(struct vs_client *c, const char *name)
{
    const struct vs_rmap *m = c->map;
    uint8_t x[VS_NAME_LEN];
    if (m->name_len > VS_NAME_LEN) return;
    flush_sets(c);
    r_encode_name(m, name, x);
    r_write(c, m->name_address, x, m->name_len);
    int off = r_off(c, m->name_address, m->name_len);
    if (off >= 0) memcpy(c->edit + off, x, (size_t)m->name_len);
    r_decode_name(m, x, m->name_len, c->state.name);
    emit(c, VS_EV_STATE, 0);
}

/* the edit area, renamed, into a slot of the selected bank (the unit's work area: kept by its Bank Save) */
static void roland_store(struct vs_client *c, int user, const char *name)
{
    const struct vs_rmap *m = c->map;
    int base = r_bank_base(c);
    if ((c->synth.nbanks && c->synth.bank >= c->synth.writable) || base == R_BANK_NONE || !c->synth.writable || m->nregions) {
        emit(c, VS_EV_ERROR, R_DT1);
        return;
    }
    if (m->edit_size > R_EDIT_MAX) return;
    roland_rename(c, name);                 /* flushes the values into c->edit first */
    int to = base + user * m->bank_stride;
    if (!m->nranges) r_write(c, to, c->edit, m->edit_size);
    for (int i = 0; i < m->nranges; i++) r_write(c, to + m->range[i][0], c->edit + m->range[i][0], m->range[i][1]);
    r_read_name(c, user);
    c->state.slot = user;
    c->state.edited = 0;
    emit(c, VS_EV_STATE, 0);
}

/* ---------- roland: other parts of the map ---------- */

int vs_client_map_read(struct vs_client *c, int addr, int size)
{
    if (!c->map || !c->ready || size <= 0 || size > PAYLOAD) return 0;
    r_push(c, R_RQ1, addr, size, 0, 0, 0);
    c->queue[(c->head + c->count - 1) % QUEUE].raw = 1;
    return 1;
}

void vs_client_reread(struct vs_client *c, int slot)
{
    if (!c->map || !c->ready) return;
    if (slot >= 0 && slot < c->synth.nuser) r_read_name(c, slot);
    r_read_edit(c);
}

const uint8_t *vs_client_map_data(const struct vs_client *c, int *addr, int *len)
{
    *addr = c->raw_addr;
    *len = c->raw_len;
    return c->raw;
}

int vs_client_map_write(struct vs_client *c, int addr, const uint8_t *data, int n)
{
    if (!c->map || !c->ready || n <= 0) return 0;
    flush_sets(c);
    r_write(c, addr, data, n);
    return 1;
}

/* ---------- vsr: sequencer patterns ---------- */

void vs_client_patterns(const struct vs_client *c, int *count, int *steps)
{
    *count = c->map ? 0 : c->pat_count;
    *steps = c->map ? 0 : c->pat_steps;
}

/* ---------- tempo ---------- */

int vs_client_tempo(const struct vs_client *c, int *bpm10, int *source)
{
    *bpm10 = c->tempo10;
    *source = c->tempo_source;
    return c->tempo_known == 1;
}

void vs_client_set_tempo(struct vs_client *c, int bpm10)
{
    if (c->map || !c->ready || c->tempo_known != 1) return;
    uint8_t x[2] = { (uint8_t)(bpm10 & 127), (uint8_t)(bpm10 >> 7 & 127) };
    c->tempo10 = bpm10;
    push(c, VSR_TEMPO, x, 2);
}

/* ---------- Home knobs (protocol 4) ---------- */

void vs_client_knobs_ask(struct vs_client *c)
{
    if (!c->map && c->ready && c->synth.protocol >= 4) push(c, VSR_KNOBS, 0, 0);
}

void vs_client_assign_knob(struct vs_client *c, int knob, int param)
{
    if (c->map || !c->ready || c->synth.protocol < 4 || knob < 0 || knob > 2 || param >= c->synth.nparams) return;
    int ix = param < 0 ? c->synth.nparams : param;
    uint8_t x[3] = { (uint8_t)knob, (uint8_t)(ix & 127), (uint8_t)(ix >> 7) };
    flush_sets(c);
    push(c, VSR_KNOBS, x, 3);
}

int vs_client_knobs(const struct vs_client *c, int own[3], int used[3])
{
    for (int k = 0; k < 3; k++) { own[k] = c->knob_own[k]; used[k] = c->knob_used[k]; }
    return c->knob_own[0] != -2;
}

void vs_client_pattern_ask(struct vs_client *c)
{
    if (!c->map && c->ready) push(c, VSR_PATTERNS, 0, 0);
}

void vs_client_pattern_read(struct vs_client *c, int index)
{
    if (c->map || !c->ready || index < 0 || index >= c->pat_count) return;
    uint8_t x[5] = { VSR_CURRENT & 127, VSR_CURRENT >> 7, (uint8_t)index, 0, (uint8_t)c->pat_steps };
    push(c, VSR_PATGET, x, 5);
}

const struct vs_unit_pattern *vs_client_pattern(const struct vs_client *c, int index)
{
    return index >= 0 && index < 8 ? &c->pattern[index] : 0;
}

void vs_client_pattern_write(struct vs_client *c, int index, const struct vs_unit_pattern *p)
{
    if (c->map || !c->ready || index < 0 || index >= c->pat_count) return;
    int len = p->length < 0 ? 0 : p->length > c->pat_steps ? c->pat_steps : p->length;
    flush_sets(c);
    for (int first = 0; first == 0 || first < len; first += VSR_PUT_STEPS) {
        int n = len - first < VSR_PUT_STEPS ? len - first : VSR_PUT_STEPS;
        uint8_t x[11 + 6 * VSR_PUT_STEPS];
        int k = 0;
        x[k++] = (uint8_t)index; x[k++] = (uint8_t)len; x[k++] = (uint8_t)(p->mode & 127); x[k++] = (uint8_t)(p->scale & 127);
        x[k++] = (uint8_t)(p->root & 127); x[k++] = (uint8_t)(p->swing & 127); x[k++] = (uint8_t)(p->gate & 127);
        x[k++] = (uint8_t)(p->velocity & 127); x[k++] = (uint8_t)(p->accent & 127);
        x[k++] = (uint8_t)first; x[k++] = (uint8_t)(n < 0 ? 0 : n);
        for (int i = 0; i < n; i++) {
            uint32_t d = p->degrees[first + i];
            for (int b = 0; b < 4; b++) x[k++] = (uint8_t)(d >> (7 * b) & 127);
            x[k++] = (uint8_t)(p->octave[first + i] + 2);
            x[k++] = (uint8_t)(p->flags[first + i] & 3);
        }
        push(c, VSR_PATPUT, x, k);
        if (len == 0) break;
    }
}

