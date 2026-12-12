/* See ui.h and docs/ui.md. Integer code only. */
#include "ui.h"
#include "varios.h"
#include "fxstd.h"

#define TITLE_TICKS 3           /* va_ui_tick() calls (about 0.5 s apart) a title stays: 1 to 1.5 s */
#define WAKE        2           /* knob steps before a knob counts after a page change (ignores jitter) */
#define QUIET_MS   200          /* the CHLD task draws only when the panel has been quiet this long */
#define BAR_CELLS  7
#define OWN_TICKS  4            /* va_ui_tick() calls (about 0.5 s apart) before taking over from the splash */
#define PEEK_MS   1500          /* Home: the knob screen shows this long after a knob turned */
#define DOT_MS    1000          /* knob screen: a turned knob's value shows as a line with a dot this long */
#define PANIC_MS  1000          /* row 1 shows PANIC this long */
#define PANIC_HOLD_MS 1000      /* EXIT held this long without a turn: Panic */
#define REPEAT_FIRST_MS 400     /* a held CURSOR button repeats after this long */
#define REPEAT_MS  200          /* then this often */
#define POLL_MS     20          /* va_ui_poll() looks at the held buttons at most this often */

/* menu modes: the categories (Menu1), a category's pages or items (Menu1-2), a page or an item opened */
enum { M_CATS, M_PAGES, M_LIST, M_PAGE, M_ITEM, M_CONFIRM, M_DONE, M_TEXT, M_LOAD, M_ABOUT };

static const struct va_ui_def *U;
static int mode, item, ticks;
static int knob_pos[3] = { -1, -1, -1 };        /* last position seen, -1 = unknown */
static int knob_set[3] = { -1, -1, -1 };        /* value this knob last stored while caught */
static int knob_off[3];                         /* moved, but not caught yet: show the arrow */
static int knob_rest[3];                        /* position when the page appeared */
static int knob_awake[3];                       /* turned on purpose since then */
static char title[16];
static int title_left;
static uint32_t panel_ms;
static volatile uint8_t title_on, redraw, lock;
static uint8_t blink;                           /* Home: a browsed field is hidden in this half of the blink */
static int fx_base = -1;
int va_patch_knob(int k) __attribute__((weak));                 /* patch.c: the patch's own knob page */
void va_patch_set_knob(int k, int param) __attribute__((weak));

/* text entry (va_ui_text) */
static const char charset[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_.,'!?#&+/()*:=@";
#define NCHARS ((int)sizeof charset - 1)
static char text_buf[VA_TEXT_MAX], text_title[16];
static int text_len, text_pos, text_from;
static int (*text_done)(const char *);

char *va_str(char *p, const char *s) { while (*s) *p++ = *s++; return p; }

char *va_dec(char *p, uint32_t v)
{
    char t[10];
    int n = 0;
    do { t[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
    while (n) *p++ = t[--n];
    return p;
}

static void clear16(char *p) { for (int i = 0; i < 16; i++) p[i] = ' '; }

#define MQ_STEP_MS  400         /* a marquee moves at most a character this often: once a va_ui_tick() (0.5 s) */
#define MQ_HOLD       3         /* steps it stays at the start and at the end */
static struct marquee { char *dst; char text[VA_MARQUEE_MAX]; int len, step; uint32_t last; } marquees[VA_MARQUEES];
static int marquee_next;
uint32_t va_ui_opened = 1;

void va_show_loading(char *row, int percent)
{
    const char *t = "Loading...";
    int i = 0;
    for (; t[i]; i++) row[i] = t[i];
    for (; i < 16; i++) row[i] = ' ';
    if (percent < 0) return;
    if (percent > 99) percent = 99;
    row[15] = '%';
    row[14] = (char)('0' + percent % 10);
    if (percent >= 10) row[13] = (char)('0' + percent / 10);
}

void va_marquee(char *dst, int width, const char *text)
{
    int len = 0;
    while (len < VA_MARQUEE_MAX && text[len]) len++;
    while (len > 0 && text[len - 1] == ' ') len--;
    int off = 0;
    if (len > width) {
        struct marquee *m = 0;
        for (int i = 0; i < VA_MARQUEES && !m; i++) if (marquees[i].dst == dst) m = &marquees[i];
        if (!m) { m = &marquees[marquee_next]; marquee_next = (marquee_next + 1) % VA_MARQUEES; m->dst = dst; m->len = -1; }
        int same = m->len == len;
        for (int i = 0; same && i < len; i++) same = m->text[i] == text[i];
        if (!same) {
            for (int i = 0; i < len; i++) m->text[i] = text[i];
            m->len = len;
            m->step = 0;
            m->last = va_ms();
        } else if (va_ms() - m->last >= MQ_STEP_MS) {
            m->last = va_ms();
            if (++m->step >= MQ_HOLD + (len - width) + MQ_HOLD) m->step = 0;
        }
        int n = len - width, k = m->step;
        off = k < MQ_HOLD ? 0 : k < MQ_HOLD + n ? k - MQ_HOLD : n;
    }
    for (int i = 0; i < width; i++) dst[i] = off + i < len ? text[off + i] : ' ';
}

static void put(char *row, int col, const char *s, int max)
{
    for (int i = 0; i < max && s[i] && col + i < 16; i++) row[col + i] = s[i];
}

void va_ui_title(const char *text)
{
    clear16(title);
    put(title, 0, text, 16);
    title_left = TITLE_TICKS;
    title_on = 1;
    redraw = 1;
}

/* "1".."9", "A".."Z", "a".."z": menu numbers (from 1) and knob page numbers (from 0) */
static char digit(int n) { return (char)(n < 10 ? '0' + n : n < 36 ? 'A' + n - 10 : n < 62 ? 'a' + n - 36 : '?'); }

/* The parameter a page entry shows now (the effects block's VA_FXV_* entries follow the patch), or -1. */
static int entry_param(int e)
{
    if (e == 255) return -1;
    if (e < VA_FXV_TIME || e > VA_FXV_BAL) return e;
    int i = fx_base < 0 ? -1 : va_fx_page_param(&U->value[fx_base], e);
    return i < 0 ? -1 : fx_base + i;
}

/* How parameter p looks now: its table entry, or for the effects block what its type makes of it (*t; *title: the
 * long name of a parameter of an effect type). 0 = not used now: nothing to show or change. */
static const struct va_param *describe(int p, struct va_param *t, const char **title)
{
    *title = 0;
    if (p < 0) return 0;
    const struct va_param *d = &U->params[p];
    if (fx_base < 0 || p < fx_base || p >= fx_base + VA_FXP_COUNT) return d;
    *t = *d;
    int r = va_fx_describe(&U->value[fx_base], p - fx_base, t, title);
    return r == 0 ? d : r == 1 ? t : 0;
}

/* a value as the synth shows it; a choice among an effect type's parameters by their names */
static void format(int p, const struct va_param *d, int v, char *out)
{
    if (d != &U->params[p] && d->names) { for (int i = 0; i < 5 && d->names[v][i]; i++) out[i] = d->names[v][i]; return; }
    U->format(p, v, out);
}

/* after a change by the user: a parameter of an effect type shows its long name, a choice with long names the chosen
 * one, on the top row */
static void changed(const struct va_param *d, const char *name, int v)
{
    if (d->long_names) va_ui_title(d->long_names[v]);
    else if (name) va_ui_title(name);
}

/* the knob screen's 4 characters: the label's abbreviation, or its first 4 */
static void put4(char *row, int col, const char *s)
{
    int n = 0;
    while (n < 5 && s[n]) n++;
    while (n > 0 && s[n - 1] == ' ') n--;
    int i = 0;
    while (i < n && s[i] == ' ') i++;
    for (int k = 0; k < 4 && i < n; k++, i++) row[col + k] = s[i];
}

/* ---------- structure (docs/ui.md) ---------- */

enum { L_FRONT, L_MENU };
enum { V_HOME, V_KNOBS };               /* the front level's two screens */
enum { C_PAGES, C_ITEMS };
#define MAXPAGES 96
#define NCATS     8
struct seg { const struct va_item *it; int n; };
struct cat { const char *name; int kind; const struct va_page *const *pages; int npages; struct seg seg[5]; };
static struct cat cats[NCATS];
static int ncats, nedit;
static const struct va_page *edit_pages[MAXPAGES], *fx_pages[16], *tune_pages[1];
static struct va_page tune_page;
static int home_page = -1;              /* a synth's VA_PAGE_HOME page, -1 = none */
static int level, view, kpage, focus, cat, pg, cpos;   /* knob page; menu: category, page of it, field */
static int win;                         /* a menu page: its first parameter on screen (cpos - win = the column) */

static int is_home_entry(int e) { return e == VA_PAGE_HOME; }
static int page_entry(const struct va_page *g, int i) { return i >= 0 && i < g->n ? g->param[i] : 255; }

/* A menu page shows only the entries that mean something now (an effect type uses some of its slots): i-th of those */
static int is_shown(int e) { struct va_param t; const char *nm; return describe(entry_param(e), &t, &nm) != 0; }
static int shown_n(const struct va_page *g)
{
    int n = 0;
    for (int i = 0; i < g->n; i++) n += is_shown(g->param[i]);
    return n;
}
static int shown_entry(const struct va_page *g, int i)
{
    for (int k = 0; k < g->n; k++) if (is_shown(g->param[k]) && i-- == 0) return g->param[k];
    return 255;
}
static int is_fx_entry(int e)
{
    return (e >= VA_FXV_TIME && e <= VA_FXV_BAL) || (fx_base >= 0 && e >= fx_base && e < fx_base + VA_FXP_COUNT);
}

/* ---------- knobs ---------- */

static int knob_caught[3];                      /* the knob reached its offset's position */
static int fine_pos[3] = { -1, -1, -1 }, fine_from[3];  /* EXIT held: where the knob and the value / offset were */
static int exit_down, exit_used, cur_key;      /* cur_key: the CURSOR button held, 1 = left, 2 = right */
static uint32_t exit_ms, cur_next;              /* when EXIT went down; when a held CURSOR repeats next */
static volatile uint8_t poll_queued;            /* va_ui_poll() queued an event not handled yet */
static uint32_t panic_ms, peek_ms, dot_ms[3];
static int peek_on, panic_on;

static void uncatch(void)
{
    for (int k = 0; k < 3; k++) {
        knob_set[k] = -1; knob_off[k] = 0; knob_awake[k] = 0; knob_rest[k] = knob_pos[k]; knob_caught[k] = 0;
        fine_pos[k] = -1;
    }
}

/* Front-level offsets, by parameter: the stored value (base), the knob offset (-64..63, knob units), the value set */
#define NOFF 12
static struct off { int p; uint8_t base, eff; int8_t off; } offs[NOFF];
static int noff;
static volatile uint32_t loads;
static uint32_t loads_seen;
void va_ui_loaded(void) { loads++; }

static void offsets_check(void)
{
    if (loads == loads_seen) return;
    loads_seen = loads;
    noff = 0;
    for (int k = 0; k < 3; k++) knob_caught[k] = 0;
    redraw = 1;
}

static struct off *offset_of(int p, int make)
{
    offsets_check();
    for (int i = 0; i < noff; i++)
        if (offs[i].p == p) {
            struct off *o = &offs[i];
            if (U->value[p] != o->eff) { o->base = o->eff = U->value[p]; o->off = 0; }  /* changed elsewhere */
            return o;
        }
    if (!make) return 0;
    if (noff == NOFF) { for (int i = 1; i < NOFF; i++) offs[i - 1] = offs[i]; noff--; }
    struct off *o = &offs[noff++];
    o->p = p; o->base = o->eff = U->value[p]; o->off = 0;
    return o;
}

static int offset_value(const struct va_param *d, const struct off *o, int off)
{
    int v = d->choices ? o->base + ((off * d->choices) >> 7) : o->base + off, max = va_param_max(d);
    return v < 0 ? 0 : v > max ? max : v;
}

static void offset_set(struct off *o, const struct va_param *d, const char *name, int off)
{
    if (off < -64) off = -64;
    if (off > 63) off = 63;
    o->off = (int8_t)off;
    int v = offset_value(d, o, off);
    o->eff = (uint8_t)v;
    if (v != U->value[o->p]) { U->set(o->p, v); changed(d, name, v); }
}

/* the encoder on an offset: count steps of the value (a choice: the next choice) */
static void offset_step(struct off *o, const struct va_param *d, const char *name, int step)
{
    int off = o->off, dir = step > 0 ? 1 : -1, n = step > 0 ? step : -step;
    if (d->choices) {
        int v = offset_value(d, o, off);
        for (int i = 0; i < 128 && off > -64 && off < 63 && offset_value(d, o, off) == v; i++) off += dir;
    } else off += dir * n;
    offset_set(o, d, name, off);
}

/* ---------- knob pages: the patch's own, the synth's, FX, Tune ---------- */

static int nfront(void) { return 1 + U->nfront + (fx_base >= 0) + (U->tune != 0); }
static int fx_screen(void) { return fx_base >= 0 ? 1 + U->nfront : -1; }
static int tune_screen(void) { return U->tune ? 1 + U->nfront + (fx_base >= 0) : -1; }

static int front_param(int s, int k)
{
    if (s == 0) {
        int p = U->home_knob ? U->home_knob(k) : va_patch_knob ? va_patch_knob(k) : -1;
        if (p >= 0) return p;
        if (U->knobs) return U->knobs[k] == 255 ? -1 : U->knobs[k];
        return nedit ? entry_param(page_entry(edit_pages[0], k)) : -1;
    }
    if (s <= U->nfront) return entry_param(page_entry(&U->front[s - 1], k));
    if (s == fx_screen()) {
        static const uint8_t fx[3] = { VA_FXP_RVSEND, VA_FXP_CHSEND, VA_FXP_MFLEV };
        return fx_base + fx[k];
    }
    if (s == tune_screen()) return U->tune[k] == 255 ? -1 : U->tune[k];
    return -1;
}

static void knob_page_goto(int s)
{
    int n = nfront();
    kpage = s < 0 ? 0 : s >= n ? n - 1 : s;
    uncatch();
    for (int k = 0; k < 3; k++) dot_ms[k] = 0;
}

static void front_home(void)
{
    level = L_FRONT;
    view = V_HOME;
    peek_on = 0;
    uncatch();
    redraw = 1;
}

/* ---------- Home: the lists (va_lists) and the sources (va_sources) ---------- */

void va_patch_name_of(int slot, char *out) __attribute__((weak));
void va_patch_load(int slot) __attribute__((weak));
int va_patch_save_enter(void) __attribute__((weak));
int va_patch_slot_used(int slot) __attribute__((weak));
int va_patch_user_only(void) __attribute__((weak));
const char *va_patch_error(void) __attribute__((weak));
int va_patch_banks(void) __attribute__((weak));
const char *va_patch_bank(int i) __attribute__((weak));
int va_patch_bank_open(void) __attribute__((weak));
void va_patch_bank_select(int i) __attribute__((weak));
extern volatile uint8_t va_patch_slot __attribute__((weak));
#define NSLOTS 256                      /* VA_NSLOTS (patch.h) */
#define NPRESET 128                     /* VA_NFACTORY */

static int has_patches(void) { return va_patch_load && &va_patch_slot; }

/* a synth without lists of its own and with patch.c's patches: 000 the Factory bank, 100..109 the open user bank,
 * as MIDI bank select (CC 0) picks them; the right field holds the user banks */
static int pl_end(int l) { return l ? NSLOTS - NPRESET : NPRESET; }
static int pl_ok(int l, int i)
{
    return l ? va_patch_slot_used(NPRESET + i) : !(va_patch_user_only && va_patch_user_only()) && va_patch_slot_used(i);
}
static int pl_current(int *l) { int s = va_patch_slot; *l = s >= NPRESET; return *l ? s - NPRESET : s; }
static void pl_play(int l, int i) { va_patch_load(l ? NPRESET + i : i); }
static void pl_name(int l, int i, char *out) { va_patch_name_of(l ? NPRESET + i : i, out); }
static int pl_number(int l, int i, int *bank) { *bank = l ? 100 + va_patch_bank_open() : 0; return i; }   /* VA_USER_BANK_CC */
static const struct va_lists patch_lists = { 2, pl_end, pl_ok, pl_current, pl_play, pl_name, pl_number };
static const struct va_lists *LS;               /* Home's lists: the synth's, patch_lists or none */
static const struct va_sources *SR;
static int bank_of(int l, int i);
static int seq_step(int *l, int *i, int dir);

/* a synth without sources of its own: Home's right field is where the sound comes from, Factory or User0..User9
 * (bank numbers 000.. and 100..109); turning it steps through them */
static int pb_count(void) { return 1 + va_patch_banks(); }
static const char *pb_name(int i) { return i ? va_patch_bank(i - 1) : "Factory"; }
static int pb_current(void)
{
    int l = -1, i = LS->current(&l);
    if (i < 0 || l < 0 || l >= LS->n) return -1;
    int b = bank_of(l, i);
    return b >= 100 ? 1 + b - 100 : 0;                                  /* VA_USER_BANK_CC */
}
static void pb_select(int i)
{
    if (i) { va_patch_bank_select(i - 1); return; }
    int l = 0, k = -1;
    if (seq_step(&l, &k, 1) && bank_of(l, k) < 100) LS->play(l, k);    /* the first factory sound */
}
static const struct va_sources patch_banks = { pb_count, pb_name, pb_current, pb_select };

enum { H_BANK, H_PROG, H_SRC };                 /* Home's fields: aaa, bbb, the source */
static int hfield = H_PROG;
static uint8_t hb_on, hs_on;                    /* browsing a sound (aaa or bbb), a source */
static int hb_l, hb_i, hs_i, seen_l = -2, seen_i = -2, seen_src = -2;

static int bank_of(int l, int i) { int b = l; if (LS->number) LS->number(l, i, &b); return b; }
static int prog_of(int l, int i) { int b = l; return LS->number ? LS->number(l, i, &b) : i; }

/* the next sound (dir 1) or the one before (-1), through all lists; 0 = none */
static int seq_step(int *l, int *i, int dir)
{
    int L = *l, I = *i;
    for (int guard = 0; guard < 100000; guard++) {
        I += dir;
        if (I < 0 || I >= LS->end(L)) {
            L += dir;
            if (L < 0 || L >= LS->n) return 0;
            I = dir > 0 ? -1 : LS->end(L);
            continue;
        }
        if (LS->ok(L, I)) { *l = L; *i = I; return 1; }
    }
    return 0;
}

/* the first sound of the next bank (aaa) or of the one before */
static void bank_step(int *l, int *i, int dir)
{
    int b = bank_of(*l, *i), L = *l, I = *i;
    while (bank_of(L, I) == b) if (!seq_step(&L, &I, dir)) return;
    if (dir < 0) {
        int b2 = bank_of(L, I), pl = L, pi = I;
        while (seq_step(&pl, &pi, -1) && bank_of(pl, pi) == b2) { L = pl; I = pi; }
    }
    *l = L; *i = I;
}

/* a sound changed from elsewhere (MIDI, the PC) ends the browse */
static void home_track(void)
{
    if (LS) {
        int l = -1, i = LS->current(&l);
        if (l != seen_l || i != seen_i) { seen_l = l; seen_i = i; hb_on = 0; redraw = 1; }
    }
    if (SR) {
        int s = SR->current();
        if (s != seen_src) { seen_src = s; hs_on = 0; redraw = 1; }
    }
}

static int has_sources(void) { return SR && SR->count() > 0; }

static void home_turn(int step)
{
    home_track();
    blink = 0;
    if (hfield == H_SRC) {
        if (!has_sources()) return;
        if (!hs_on) {
            hs_i = SR->current();
            if (hs_i < 0) { hs_i = 0; if (step > 0) step--; }      /* none open: from the first */
        }
        int n = SR->count(), s = hs_i + step;
        hs_i = s < 0 ? 0 : s >= n ? n - 1 : s;
        hs_on = hs_i != SR->current();
        return;
    }
    if (!LS) return;
    if (!hb_on) {
        hb_i = LS->current(&hb_l);
        if (hb_i < 0 || hb_l < 0 || hb_l >= LS->n || hb_i >= LS->end(hb_l) || !LS->ok(hb_l, hb_i)) {
            hb_l = 0; hb_i = -1;                        /* nothing playing: from the first sound */
            if (!seq_step(&hb_l, &hb_i, 1)) return;
            if (step > 0) step--;
        }
    }
    int dir = step > 0 ? 1 : -1;
    for (int n = step > 0 ? step : -step; n > 0; n--)
        if (hfield == H_BANK) bank_step(&hb_l, &hb_i, dir);
        else if (!seq_step(&hb_l, &hb_i, dir)) break;
    int cl = -1, ci = LS->current(&cl);
    hb_on = cl != hb_l || ci != hb_i;
}

static void home_cancel(void) { hb_on = hs_on = 0; }

/* ENTER at Home: load what is browsed; else the knob screen */
static void home_enter(void)
{
    home_track();
    if (hs_on) { hs_on = 0; SR->select(hs_i); if (LS) hfield = H_PROG; return; }     /* then back to bbb */
    if (hb_on) { hb_on = 0; LS->play(hb_l, hb_i); return; }
    view = V_KNOBS;
    uncatch();
}

static void home_cursor(int d)
{
    home_cancel();
    int f = hfield + d, last = has_sources() ? H_SRC : H_PROG;
    if (!LS) f = H_SRC;
    hfield = f < H_BANK ? H_BANK : f > last ? last : f;
}

/* "MPC-014 Sound Effects.bin": short = "MPC-014", long = "Sound Effects"; without a space both are "MPC-014" */
static void src_names(const char *f, char *shrt, char *lng)
{
    int n = 0, sp = -1, dot = -1;
    while (f[n] && n < VA_MARQUEE_MAX - 1) { if (f[n] == ' ' && sp < 0) sp = n; if (f[n] == '.') dot = n; n++; }
    if (dot < 0 || dot < sp) dot = n;
    int a = sp < 0 ? dot : sp, k = 0;
    for (int i = 0; i < a; i++) shrt[k++] = f[i];
    shrt[k] = 0;
    k = 0;
    for (int i = sp < 0 ? 0 : sp + 1; i < dot; i++) lng[k++] = f[i];
    lng[k] = 0;
}

static void num3(char *p, int v)
{
    if (v < 0) { p[0] = p[1] = p[2] = '-'; return; }
    if (v > 999) v = 999;
    p[0] = (char)('0' + v / 100); p[1] = (char)('0' + v / 10 % 10); p[2] = (char)('0' + v % 10);
}

int va_unit_ready(void) __attribute__((weak));      /* the runtime: 0 until the synth has loaded what it starts with */

static int home_cursor_col(void) { return hfield == H_BANK ? 2 : hfield == H_PROG ? 6 : 15; }

/* a sound loads: the synth says so, or the runtime still waits for what it starts with */
static int sound_loading(void) { return (U->busy && U->busy()) || (va_unit_ready && !va_unit_ready()); }

static void home(char row[2][16])
{
    char name[VA_MARQUEE_MAX], shrt[VA_MARQUEE_MAX], lng[VA_MARQUEE_MAX];
    home_track();
    if (!LS && U->home_show) { U->home_show(row); return; }
    int l = -1, i = -1, browsing = hb_on;
    if (browsing) { l = hb_l; i = hb_i; }
    else if (LS) i = LS->current(&l);
    int have = LS && i >= 0 && l >= 0 && l < LS->n;
    if (LS) {
        num3(row[0], have ? bank_of(l, i) : -1);
        row[0][3] = ':';
        num3(row[0] + 4, have ? prog_of(l, i) : -1);
        if (browsing && blink) for (int c = hfield == H_BANK ? 0 : 4, e = c + 3; c < e; c++) row[0][c] = ' ';
        if (!browsing && *U->edited) row[0][7] = '*';
    }
    int s = hs_on ? hs_i : SR ? SR->current() : -1;
    const int ub = have && !hs_on && SR != &patch_banks && va_patch_bank ? bank_of(l, i) - 100 : -1;
    if (ub >= 0 && ub < 10) {                                   /* one of our user patches: its bank, not the source */
        src_names(va_patch_bank(ub), shrt, lng);
        int n = 0;
        while (shrt[n]) n++;
        put(row[0], 16 - n, shrt, n);
    } else if (SR && s >= 0 && s < SR->count()) {
        src_names(SR->name(s), shrt, lng);
        int n = 0;
        while (shrt[n]) n++;
        if (n <= 8) put(row[0], 16 - n, shrt, n);
        else va_marquee(row[0] + 8, 8, shrt);
        if (hs_on && blink) for (int c = 8; c < 16; c++) row[0][c] = ' ';
    } else lng[0] = 0;
    const char *err = U->error ? U->error() : 0;
    if (!err && LS == &patch_lists && va_patch_error) err = va_patch_error();
    if (sound_loading() && !hb_on && !hs_on) va_show_loading(row[1], va_load_percent);     /* until all is loaded */
    else if (hfield == H_SRC && SR) va_marquee(row[1], 16, lng);
    else if (err && err[0] && !browsing) va_marquee(row[1], 16, err);
    else if (have) { name[0] = 0; LS->name(l, i, name); va_marquee(row[1], 16, name); }
    else if (!LS) put(row[1], 0, U->about_name, 16);
}

/* ---------- the menu ---------- */

static void panic(void)
{
    if (U->panic) U->panic();
    panic_on = 1;
    panic_ms = va_ms();
}
static void show_panic(char *row, int done) { (void)done; va_str(row, "ENTER: all off"); }
static int do_panic(void) { panic(); return VA_STAY; }
static const struct va_item panic_item = { "Panic", show_panic, 0, 0, do_panic };
static const struct va_item load_item = { "Load", 0, 0, 0, 0 };         /* CPU and voices: the M_LOAD screen */
static const struct va_item about_item = { "About", 0, 0, 0, 0 };

static int cat_count(const struct cat *c)
{
    if (c->kind == C_PAGES) return c->npages;
    int n = 0;
    for (int s = 0; s < 5; s++) n += c->seg[s].n;
    return n;
}
static const struct va_item *cat_item(const struct cat *c, int i)
{
    for (int s = 0; s < 5; s++) { if (i < c->seg[s].n) return &c->seg[s].it[i]; i -= c->seg[s].n; }
    return &about_item;
}

static struct cat *add_cat(const char *name, int kind)
{
    struct cat *k = &cats[ncats];
    k->name = name; k->kind = kind; k->pages = 0; k->npages = 0;
    for (int s = 0; s < 5; s++) { k->seg[s].it = 0; k->seg[s].n = 0; }
    return k;
}
static void add_seg(struct cat *k, const struct va_item *it, int n)
{
    for (int s = 0; s < 5; s++) if (!k->seg[s].n) { k->seg[s].it = it; k->seg[s].n = it ? n : 0; return; }
}
static void keep_cat(struct cat *k) { if (ncats < NCATS && cat_count(k) > 0) ncats++; }

static int menu_count(void) { return cat_count(&cats[cat]); }
static const struct va_item *menu_item(void) { return cat_item(&cats[cat], item); }
static const struct va_page *page_now(void) { return cats[cat].pages[pg]; }

static void open_menu(void)
{
    level = L_MENU; mode = M_CATS; title_on = 0;
    if (cat >= ncats) cat = 0;
}
static void close_menu(void)
{
    level = L_FRONT;
    mode = M_CATS;
    uncatch();
    redraw = 1;
}

static void open_page(int g)
{
    pg = g;
    mode = M_PAGE;
    cpos = win = 0;
    uncatch();
    va_ui_title(page_now()->title);
}

static void open_cat(void)
{
    struct cat *c = &cats[cat];
    va_ui_opened++;
    title_on = 0;
    if (c->kind == C_PAGES) {
        if (c->npages == 1) open_page(0);
        else { mode = M_PAGES; if (pg >= c->npages) pg = 0; }
    } else { mode = M_LIST; if (item >= menu_count()) item = 0; }
}

/* the menu one level up from a page: its category's list of pages, or the categories (a category of one page) */
static void page_up(void) { mode = cats[cat].npages > 1 ? M_PAGES : M_CATS; uncatch(); }

static uint8_t went;                    /* va_ui_goto() went to a page (from a menu item's enter()) */
void va_ui_goto(int to)
{
    if (to < 0 || to >= U->npages) return;
    went = 1;
    if (to == home_page) { close_menu(); front_home(); return; }
    for (int c = 0; c < ncats; c++)
        for (int i = 0; cats[c].kind == C_PAGES && i < cats[c].npages; i++)
            if (cats[c].pages[i] == &U->pages[to]) { level = L_MENU; cat = c; open_page(i); return; }
}

/* The items every synth has, after its own. The platform supplies the actions (bare runtime); without them the
 * items are not shown. Both resets restart the synth with its files gone; "Reset unit" goes to the launcher's menu. */
void va_settings_erase(void) __attribute__((weak));     /* deletes the synth's settings file */
void va_patch_erase(void) __attribute__((weak));        /* patch.c: deletes the user banks that are not protected */
void va_unit_reset(int to_menu) __attribute__((weak));  /* restarts the unit; does not return */
#define SURE "Sure? ENTER=yes"
static void show_settings(char *row, int done) { (void)done; va_str(row, "Settings only"); }
static void show_factory(char *row, int done) { (void)done; va_str(row, "Banks are kept"); }
int va_patch_erased(void) __attribute__((weak));
static void show_erase(char *row, int done) { va_str(row, !done ? "User banks" : va_patch_erased() ? "Erased" : "Erasing..."); }
static void show_unit(char *row, int done) { (void)done; va_str(row, "To launcher menu"); }
static int do_reset_settings(void) { va_settings_erase(); va_unit_reset(0); return VA_LIST; }
static int do_factory_reset(void)
{
    va_settings_erase();
    va_unit_reset(0);
    return VA_LIST;
}
extern volatile uint32_t va_service_wake __attribute__((weak));     /* PC tests may have none */
static int do_erase_banks(void)
{
    va_patch_erase();
    if (&va_service_wake) va_service_wake = 1;
    return VA_STAY;
}
static int do_reset_unit(void) { va_unit_reset(1); return VA_LIST; }
#define NRESET 3
static const struct va_item resets[NRESET] = {
    { "Reset settings", show_settings, 0, SURE, do_reset_settings },
    { "Factory reset", show_factory, 0, SURE, do_factory_reset },
    { "Reset unit", show_unit, 0, SURE, do_reset_unit },
};
static const struct va_item erase_item = { "Erase banks", show_erase, 0, SURE, do_erase_banks };

/* Controller > "Knob C1".."Knob C3": what the knob controls on page 0 in this patch. VALUE steps through the
 * parameters in the order of the Edit and Effect pages ("Default" first: the synth's own choice); the row shows the
 * label and the page. */
static int assignable(int i, const struct va_page **page)       /* the i-th parameter of the pages, -1 = past the end */
{
    for (int c = 0; c < ncats; c++) {
        if (cats[c].kind != C_PAGES) continue;
        for (int g = 0; g < cats[c].npages; g++)
            for (int k = 0; k < cats[c].pages[g]->n; k++) {
                int e = cats[c].pages[g]->param[k];
                if (e >= VA_FXV_TIME || !U->params[e].cc) continue;     /* following the effect type / not stored */
                int dup = 0;                                            /* a parameter on two pages: the first */
                for (int h = 0; h < g && !dup; h++)
                    for (int j = 0; j < cats[c].pages[h]->n; j++) if (cats[c].pages[h]->param[j] == e) dup = 1;
                for (int j = 0; j < k; j++) if (cats[c].pages[g]->param[j] == e) dup = 1;
                if (dup) continue;
                if (i-- == 0) { *page = cats[c].pages[g]; return e; }
            }
    }
    return -1;
}
static void knob_assign_show(int k, char *row)
{
    int p = va_patch_knob(k);
    if (p < 0) { va_str(row, "Default"); return; }
    int i = 0, e;
    const struct va_page *g = 0;
    while ((e = assignable(i, &g)) >= 0 && e != p) i++;
    put(row, 0, U->params[p].label, 5);                 /* "Cut   FILTER": label, then its page */
    if (e >= 0) put(row, 6, g->title, 10);
}
static void knob_assign_turn(int k, int d)
{
    int p = va_patch_knob(k), i = -1, e;                /* -1 = Default */
    const struct va_page *g;
    if (p >= 0) { i = 0; while ((e = assignable(i, &g)) >= 0 && e != p) i++; if (e < 0) i = -1; }
    i += d;
    if (i < -1) i = -1;
    e = i < 0 ? -1 : assignable(i, &g);
    while (i >= 0 && e < 0) e = assignable(--i, &g);    /* past the last: the last */
    va_patch_set_knob(k, e);
}
static void show_k1(char *r, int done) { (void)done; knob_assign_show(0, r); }
static void show_k2(char *r, int done) { (void)done; knob_assign_show(1, r); }
static void show_k3(char *r, int done) { (void)done; knob_assign_show(2, r); }
static void turn_k1(int d) { knob_assign_turn(0, d); }
static void turn_k2(int d) { knob_assign_turn(1, d); }
static void turn_k3(int d) { knob_assign_turn(2, d); }
static const struct va_item knob_items[3] = {
    { "Knob C1", show_k1, turn_k1, 0, 0 }, { "Knob C2", show_k2, turn_k2, 0, 0 }, { "Knob C3", show_k3, turn_k3, 0, 0 },
};

/* "Tempo" and "Tempo source" (tempo.c), in MIDI, when the synth uses tempo */
const struct va_item *va_tempo_menu(int *n) __attribute__((weak));

void va_ui_init(const struct va_ui_def *def)
{
    U = def;
    LS = U->lists ? U->lists : !U->home_show && has_patches() && va_patch_name_of ? &patch_lists : 0;
    SR = U->sources ? U->sources : LS && has_patches() && va_patch_banks ? &patch_banks : 0;   /* no sources: the user banks */
    hfield = LS ? H_PROG : H_SRC;
    level = L_FRONT; view = V_HOME; mode = M_CATS; kpage = focus = cat = pg = cpos = win = item = 0;
    uncatch();
    fx_base = -1;
    for (int g = 0; g < U->npages && fx_base < 0; g++)
        for (int k = 0; k < U->pages[g].n; k++) {
            int p = U->pages[g].param[k];
            if (p < VA_FXV_TIME && U->params[p].cc == VA_FX_ID_RV(0)) fx_base = p - VA_FXP_RVTYPE;
        }
    int ne = 0, nf = 0;
    home_page = -1;
    for (int g = 0; g < U->npages; g++) {
        int e = U->pages[g].param[0];
        if (is_home_entry(e)) { if (home_page < 0) home_page = g; }
        else if (is_fx_entry(e)) { if (nf < 16) fx_pages[nf++] = &U->pages[g]; }
        else if (ne < MAXPAGES) edit_pages[ne++] = &U->pages[g];
    }
    nedit = ne;
    int tn = 0;
    const struct va_item *tempo = va_tempo_menu ? va_tempo_menu(&tn) : 0;
    int resets_on = va_unit_reset && va_settings_erase;
    int knobs_on = 0;                   /* the patch keeps its knob page: patch.c's patches (its Save patch item) */
    int banks_on = 0;                   /* patch.c's banks: System > Erase banks */
    for (int i = 0; va_patch_save_enter && U->patch && i < U->npatch; i++)
        if (U->patch[i].enter == va_patch_save_enter) banks_on = va_patch_erase && va_patch_erased;
    for (int i = 0; va_patch_set_knob && va_patch_save_enter && !U->home_knob && U->patch && i < U->npatch; i++)
        if (U->patch[i].enter == va_patch_save_enter) knobs_on = 1;
    struct cat *k;
    ncats = 0;
    k = add_cat("Edit", C_PAGES); k->pages = edit_pages; k->npages = ne; keep_cat(k);
    k = add_cat("Source", C_ITEMS); add_seg(k, U->source, U->nsource); keep_cat(k);
    k = add_cat("Controller", C_ITEMS); add_seg(k, knobs_on ? knob_items : 0, 3); keep_cat(k);
    k = add_cat("Effect", C_PAGES); k->pages = fx_pages; k->npages = nf; keep_cat(k);
    if (U->tune) {
        tune_page.title = "Tune";
        tune_page.param = U->tune;
        tune_page.n = 3;
        tune_pages[0] = &tune_page;
        k = add_cat("Tune", C_PAGES); k->pages = tune_pages; k->npages = 1; keep_cat(k);
    }
    k = add_cat("MIDI", C_ITEMS); add_seg(k, U->midi, U->nmidi); add_seg(k, tempo, tn); keep_cat(k);
    k = add_cat("System", C_ITEMS);
    add_seg(k, U->system, U->nsystem);
    add_seg(k, U->panic ? &panic_item : 0, 1);
    add_seg(k, resets_on ? resets : 0, NRESET);
    add_seg(k, banks_on ? &erase_item : 0, 1);
    add_seg(k, U->load ? &load_item : 0, 1);
    add_seg(k, &about_item, 1);
    keep_cat(k);
    k = add_cat("Disk", C_ITEMS); add_seg(k, U->patch, U->npatch); keep_cat(k);
}

/* ---------- knob movements ---------- */

/* knob k sets parameter p absolutely, with catch (the menu's pages; the knob screen of a synth without offsets) */
static void knob_abs(int k, int p, const struct va_param *d, const char *name, int pos, int last)
{
    int v = U->value[p], nv;
    if (exit_down) {                                    /* fine: a whole turn moves the value by about 16 */
        exit_used = 1;
        if (fine_pos[k] < 0) { fine_pos[k] = last < 0 ? pos : last; fine_from[k] = v; }
        nv = fine_from[k] + (pos - fine_pos[k]) / 8;
        int max = va_param_max(d);
        nv = nv < 0 ? 0 : nv > max ? max : nv;
        if (nv != v) { U->set(p, nv); changed(d, name, nv); }
        knob_set[k] = -1;
        return;
    }
    nv = va_param_scale(d, pos);
    if (!*U->knob_jump && knob_set[k] != v) {           /* not caught (or the value changed elsewhere) */
        int ov = last < 0 ? nv : va_param_scale(d, last);
        int near = d->choices ? 0 : 1;
        int hit = (nv - v <= near && v - nv <= near) || (ov <= v && v <= nv) || (nv <= v && v <= ov);
        if (!hit) { knob_off[k] = 1; return; }
    }
    knob_off[k] = 0;
    knob_set[k] = nv;
    if (nv != v) { U->set(p, nv); changed(d, name, nv); }
}

static void knob_page(int k, int pos, int last)
{
    struct va_param t;
    const char *name;
    int p = entry_param(shown_entry(page_now(), win + k));
    const struct va_param *d = describe(p, &t, &name);
    if (!d) return;
    cpos = win + k;
    title_on = 0;
    dot_ms[k] = va_ms();
    knob_abs(k, p, d, name, pos, last);
}

static void knob_front(int k, int pos, int last)
{
    struct va_param t;
    const char *name;
    int p = front_param(kpage, k);
    const struct va_param *d = describe(p, &t, &name);
    if (!d) return;
    focus = k;
    dot_ms[k] = va_ms();
    if (view == V_HOME) { peek_on = 1; peek_ms = va_ms(); }
    title_on = 0;
    if (U->absolute) { knob_abs(k, p, d, name, pos, last); return; }
    struct off *o = offset_of(p, 1);
    if (exit_down) {
        exit_used = 1;
        if (fine_pos[k] < 0) { fine_pos[k] = last < 0 ? pos : last; fine_from[k] = o->off; }
        offset_set(o, d, name, fine_from[k] + (pos - fine_pos[k]) / 8);
        knob_caught[k] = 0;
        return;
    }
    if (!knob_caught[k] && !*U->knob_jump) {
        int to = 64 + o->off, from = last < 0 ? to : last;     /* first report: the knob stands where it says */
        int hit = (pos - to <= 1 && to - pos <= 1) || (from <= to && to <= pos) || (pos <= to && to <= from);
        if (!hit) { knob_off[k] = 1; return; }
    }
    knob_caught[k] = 1;
    knob_off[k] = 0;
    offset_set(o, d, name, pos - 64);
}

static void knob_move(int k, int pos)
{
    int last = knob_pos[k], known = last >= 0;      /* where the knob was is known (the panel may not say at power-on) */
    knob_pos[k] = pos;
    if (!va_lcd_owned || (level != L_FRONT && mode != M_PAGE)) { knob_rest[k] = pos; return; }
    if (pos == last) return;
    if (!knob_awake[k]) {
        if (knob_rest[k] < 0) knob_rest[k] = last < 0 ? pos : last;
        int moved = pos - knob_rest[k];
        if (last >= 0 && moved < WAKE && moved > -WAKE) return;
        knob_awake[k] = 1;
        last = knob_rest[k] < 0 ? last : knob_rest[k];      /* catch: look at the whole movement */
    }
    if (!known) last = -1;
    if (level == L_FRONT) knob_front(k, pos, last);
    else knob_page(k, pos, last);
}

void va_ui_text(const char *title, const char *text, int len, int (*done)(const char *))
{
    if (len < 1) len = 1;
    if (len > VA_TEXT_MAX) len = VA_TEXT_MAX;
    clear16(text_title);
    put(text_title, 0, title, 16);
    int end = 0;
    while (end < len && text[end]) end++;
    for (int i = 0; i < len; i++) text_buf[i] = i < end ? text[i] : ' ';
    text_len = len;
    text_pos = 0;
    text_done = done;
    text_from = level == L_FRONT ? -1 : mode;
    level = L_MENU;
    mode = M_TEXT;
    title_on = 0;
    redraw = 1;
}

/* VALUE in the text entry: the next / previous character of the set, wrapping around */
static void text_turn(int step)
{
    int i = 0;
    while (i < NCHARS && charset[i] != text_buf[text_pos]) i++;
    if (i == NCHARS) i = step > 0 ? -1 : 0;                 /* not in the set: start at its ends */
    i += step;
    while (i < 0) i += NCHARS;
    while (i >= NCHARS) i -= NCHARS;
    text_buf[text_pos] = charset[i];
}

static void text_leave(int r)
{
    if (r == VA_CLOSE || text_from < 0) close_menu();
    else mode = text_from == M_PAGE ? M_PAGE : M_LIST;
}

/* ---------- encoder and buttons ---------- */

static void page_value(int step)
{
    struct va_param t;
    const char *name;
    int p = entry_param(shown_entry(page_now(), cpos));
    const struct va_param *d = describe(p, &t, &name);
    if (!d) return;
    if (d->choices) step = step > 0 ? 1 : -1;
    int v = U->value[p] + step, max = va_param_max(d);
    if (v < 0) v = 0;
    if (v > max) v = max;
    knob_off[cpos - win] = 0;
    title_on = 0;
    if (v != U->value[p]) { U->set(p, v); changed(d, name, v); }
}

/* EXIT held + VALUE on the front level: fine-tunes the knob touched last */
static void front_value(int step)
{
    struct va_param t;
    const char *name;
    int p = front_param(kpage, focus);
    const struct va_param *d = describe(p, &t, &name);
    if (!d) return;
    if (U->absolute) {
        int v = U->value[p] + step, max = va_param_max(d);
        v = v < 0 ? 0 : v > max ? max : v;
        if (v != U->value[p]) { U->set(p, v); changed(d, name, v); }
    } else offset_step(offset_of(p, 1), d, name, step);
    knob_caught[focus] = 0;
    dot_ms[focus] = va_ms();
    if (view == V_HOME) { peek_on = 1; peek_ms = va_ms(); }
}

static int wrap(int v, int n) { return n <= 0 ? 0 : v < 0 ? n - 1 : v >= n ? 0 : v; }

static void encoder(int step)
{
    if (exit_down) { exit_used = 1; step = step > 0 ? 1 : -1; }    /* fine: single steps */
    if (level == L_FRONT) {
        if (exit_down) front_value(step);
        else if (view == V_HOME) { peek_on = 0; home_turn(step); }
        else knob_page_goto(kpage + step);
        title_on = 0;
        return;
    }
    int d = step > 0 ? 1 : -1;
    switch (mode) {
    case M_CATS: cat = wrap(cat + d, ncats); break;
    case M_PAGES: pg = wrap(pg + d, cats[cat].npages); break;
    case M_LIST: item = wrap(item + d, menu_count()); break;
    case M_PAGE: page_value(step); break;
    case M_TEXT: text_turn(step); break;
    case M_ITEM: if (menu_item()->turn) menu_item()->turn(step); break;
    }
}

static void do_enter(void)
{
    went = 0;
    int r = menu_item()->enter ? menu_item()->enter() : VA_LIST;
    if (went) return;                                   /* va_ui_goto(): the page it went to */
    if (r == VA_STAY && mode == M_CONFIRM) mode = M_DONE;
    if (r == VA_LIST) mode = M_LIST;
    if (r == VA_CLOSE) close_menu();
}

static void enter(void)
{
    if (level == L_FRONT) {
        title_on = 0;
        peek_on = 0;
        if (view == V_KNOBS) { view = V_HOME; uncatch(); }
        else if (LS || SR) home_enter();
        else view = V_KNOBS;
        return;
    }
    const struct va_item *it = menu_item();
    switch (mode) {
    case M_CATS: open_cat(); break;
    case M_PAGES: open_page(pg); break;
    case M_LIST:
        va_ui_opened++;
        if (it == &load_item) mode = M_LOAD;
        else if (it == &about_item) mode = M_ABOUT;
        else if (it->turn || it->show) mode = M_ITEM;   /* its screen first: ENTER there acts */
        else if (it->confirm) mode = M_CONFIRM;
        else if (it->enter) do_enter();
        break;
    case M_DONE: mode = M_LIST; break;
    case M_ITEM: if (it->confirm) mode = M_CONFIRM; else if (it->enter) do_enter(); break;
    case M_CONFIRM: do_enter(); break;
    case M_TEXT: text_leave(text_done ? text_done(text_buf) : VA_LIST); break;
    }
}

/* EXIT, when released without a turn while it was held: one level up */
static void exit_tap(void)
{
    if (level == L_FRONT) {
        peek_on = 0;
        if (view == V_KNOBS) { view = V_HOME; uncatch(); }
        else home_cancel();
        return;
    }
    switch (mode) {
    case M_CATS: close_menu(); break;
    case M_PAGES: case M_LIST: mode = M_CATS; break;
    case M_PAGE: page_up(); break;
    case M_ITEM: case M_CONFIRM: case M_DONE: mode = M_LIST; va_ui_opened++; break;    /* the open question ends */
    case M_LOAD: case M_ABOUT: mode = M_LIST; break;
    case M_TEXT: text_leave(VA_LIST); break;
    }
}

/* a menu page: the cursor on parameter c; the three on screen follow it (the knobs then control those three) */
static void page_cursor(int c)
{
    int n = shown_n(page_now()), w = win;
    cpos = c >= n ? n - 1 : c;
    if (cpos < 0) cpos = 0;
    if (cpos < w) w = cpos;
    if (cpos > w + 2) w = cpos - 2;
    if (w + 3 > n) w = n > 3 ? n - 3 : 0;           /* fewer now (another effect type): no gap at the end */
    if (w != win) { win = w; uncatch(); }
}

/* <CURSOR / CURSOR>, when pressed, and again while held (va_ui_poll) */
static void cursor(int d)
{
    if (level == L_FRONT) {
        if (view == V_HOME) home_cursor(d);
        return;
    }
    switch (mode) {
    case M_PAGE: page_cursor(cpos + d); break;
    case M_TEXT:
        if (d < 0 && text_pos > 0) text_pos--;
        if (d > 0 && text_pos < text_len - 1) text_pos++;
        break;
    }
}

static void key(uint32_t k, int down)
{
    if (k == VA_KEY_EXIT) {
        if (down) { exit_down = 1; exit_used = 0; exit_ms = va_ms(); return; }
        if (!exit_down) return;
        exit_down = 0;
        for (int i = 0; i < 3; i++) fine_pos[i] = -1;
        if (exit_used) { uncatch(); return; }       /* a fine adjustment, not a tap */
        exit_tap();
        return;
    }
    if (k == VA_KEY_LEFT || k == VA_KEY_RIGHT) {
        int bit = k == VA_KEY_LEFT ? 1 : 2;
        if (down) {
            cur_key = bit;
            cur_next = va_ms() + REPEAT_FIRST_MS;
            cursor(bit == 1 ? -1 : 1);
        } else if (cur_key == bit) cur_key = 0;
        return;
    }
    if (!down) return;
    if (k == VA_KEY_MENU) {
        if (level == L_FRONT) open_menu(); else close_menu();
    } else if (k == VA_KEY_ENTER) enter();
}

/* MIDI CC 36 / 37 / 39: knob page 0's offsets, 64 = as stored. Queued like a panel event (the MIDI task calls it). */
#define CMD_KNOB_CC 0x96u
void va_ui_knob_cc(int k, int value)
{
    if (k >= 0 && k < 3) va_ui_remote(CMD_KNOB_CC | (uint32_t)k << 8 | (uint32_t)(value & 127) << 16);
}
static void knob_cc(int k, int value)
{
    struct va_param t;
    const char *name;
    int p = front_param(0, k);
    const struct va_param *d = describe(p, &t, &name);
    if (!d) return;
    offset_set(offset_of(p, 1), d, 0, value - 64);
    if (kpage == 0) knob_caught[k] = 0;                 /* the panel knob catches up with it */
}

/* va_ui_poll(): a held button's next step */
#define CMD_REPEAT    0x97u     /* the held CURSOR button again */
#define CMD_EXIT_HELD 0x98u     /* EXIT held without a turn: Panic */
static void held(uint32_t cmd)
{
    poll_queued = 0;
    if (cmd == CMD_REPEAT && cur_key) {
        cur_next = va_ms() + REPEAT_MS;
        cursor(cur_key == 1 ? -1 : 1);
    }
    if (cmd == CMD_EXIT_HELD && exit_down && !exit_used) {
        exit_used = 1;                                  /* its release is not a tap */
        panic();
    }
}

int va_ui_poll(void)
{
    static uint32_t last;
    if (!U) return 0;
    uint32_t now = va_ms();
    if (poll_queued && now - last < 500) return 0;     /* not handled yet (a full queue drops it: try again later) */
    if (now - last < POLL_MS) return 0;
    last = now;
    uint32_t cmd = 0;
    if (cur_key && (int32_t)(now - cur_next) >= 0) cmd = CMD_REPEAT;
    else if (exit_down && !exit_used && U->panic && now - exit_ms >= PANIC_HOLD_MS) cmd = CMD_EXIT_HELD;
    if (!cmd) return 0;
    poll_queued = 1;
    va_ui_event(cmd);
    return 1;
}

static void handle(uint32_t raw)
{
    uint32_t cmd = VA_CMD(raw);
    offsets_check();
    if (cmd == CMD_KNOB_CC) { knob_cc((int)VA_A(raw), (int)VA_B(raw)); redraw = 1; return; }
    if (cmd == CMD_REPEAT || cmd == CMD_EXIT_HELD) { held(cmd); redraw = 1; return; }
    if (cmd == VA_CMD_KNOB) {
        int id = (int)VA_KNOB_ID(raw);
        if (VA_KNOB_SUB(raw) == 0 && id >= 2 && id <= 4) {
            panel_ms = va_ms();
            knob_move(id - 2, VA_KNOB(raw));
            redraw = 1;
        }
        return;
    }
    if (cmd != VA_CMD_PRESS && cmd != VA_CMD_RELEASE && cmd != VA_CMD_ENC) return;    /* H8 status packets */
    panel_ms = va_ms();
    if (cmd != VA_CMD_ENC && VA_KEY(raw) == VA_KEY_PREVIEW) {
        U->preview(cmd == VA_CMD_PRESS);
    } else {
        va_lcd_owned = 1;
        if (cmd == VA_CMD_ENC) encoder(VA_ENC(raw));
        else key(VA_KEY(raw), cmd == VA_CMD_PRESS);
    }
    redraw = 1;
}

/* Panel events come from two tasks: KYBD (the panel) and the MIDI task (the PC, va_ui_remote()). Each has its own
 * queue; whoever gets the lock handles both queues until they are empty, so events never run concurrently. A
 * task that finds the lock taken leaves its event to the holder, which looks again after letting go. */
#define EVQ 16
static struct { volatile uint32_t e[EVQ]; volatile uint8_t in, out; } evq[2];
static volatile uint8_t ev_lock;

static int queued(void) { return evq[0].in != evq[0].out || evq[1].in != evq[1].out; }

static void enqueue(int from, uint32_t raw)
{
    uint8_t next = (uint8_t)((evq[from].in + 1) % EVQ);
    if (next != evq[from].out) {                /* full: dropped */
        evq[from].e[evq[from].in] = raw;
        evq[from].in = next;
    }
    while (queued()) {
        if (!va_trylock(&ev_lock)) return;
        for (int q = 0; q < 2; q++)
            while (evq[q].out != evq[q].in) {
                handle(evq[q].e[evq[q].out]);
                evq[q].out = (uint8_t)((evq[q].out + 1) % EVQ);
            }
        va_unlock(&ev_lock);
    }
}

void va_ui_event(uint32_t raw) { if (U) enqueue(0, raw); }
void va_ui_remote(uint32_t raw) { if (U) enqueue(1, raw); }

/* label, bar of full blocks, value right-aligned. No division by a variable (see panel.h). */
static void bar(char *row, const char *label, int v, int max, const char *value, int len)
{
    put(row, 0, label, 3);
    for (int i = 0; i < BAR_CELLS; i++) row[4 + i] = 2 * BAR_CELLS * v >= (2 * i + 1) * max ? (char)0xFF : '.';
    for (int i = 0; i < len && i < 5; i++) row[16 - len + i] = value[i];
}

static void load_screen(char row[2][16])
{
    int cpu = 0, voices = 0, limit = 0;
    U->load(&cpu, &voices, &limit);
    if (cpu > 999) cpu = 999;
    char s[24], *p = va_dec(s, (uint32_t)cpu);
    *p++ = '%';
    bar(row[0], "CPU", cpu, 100, s, (int)(p - s));
    p = va_dec(s, (uint32_t)voices); *p++ = '/'; p = va_dec(p, (uint32_t)limit);
    bar(row[1], "VCS", voices, limit ? limit : 1, s, (int)(p - s));
}

/* ---------- custom characters (docs/ui.md) ----------
 * Slot 0: a plain line, the cells of a knob's value line without its dot. Slots 1-6: the cells with the dot, two for
 * each knob (a 3 x 3 dot can cover two cells). Shown as codes 8-15 (code 0 would end a C string). */

void va_lcd_glyph(int slot, const uint8_t rows[8]) __attribute__((weak));
static uint8_t glyph_rows[8][8];                /* what the slots hold: the remote protocol sends it (VSR_LCD) */
static int dot_drawn[3] = { -1, -1, -1 };       /* the dot column drawn for each knob */
static uint8_t line_drawn;
static int more_drawn = -1;                     /* the arrows slot 7 holds: 1 = left, 2 = right, 3 = both */
#define LINE_ROW 3

static void set_glyph(int slot, const uint8_t r[8])
{
    for (int i = 0; i < 8; i++) glyph_rows[slot][i] = r[i];
    va_lcd_glyph(slot, r);
}

void va_ui_glyphs(uint8_t out[8][8])
{
    for (int s = 0; s < 8; s++) for (int i = 0; i < 8; i++) out[s][i] = glyph_rows[s][i];
}

int va_ui_home_param(int k) { return U && k >= 0 && k < 3 ? front_param(0, k) : -1; }

/* the dot's column 0..19 over the knob's four cells: where the value stands in its range */
static int dot_x(int p, const struct va_param *d)
{
    int max = va_param_max(d);
    return max ? (U->value[p] * 19 + max / 2) / max : 0;
}

/* the line with the dot in the four cells at row + col (codes 8-15) */
static void dot_line(char *row, int k, int x)
{
    if (!va_lcd_glyph) {
        for (int c = 0; c < 4; c++) row[c] = c == x / 5 ? 'o' : '-';
        return;
    }
    if (!line_drawn) {
        uint8_t r[8] = { 0 };
        r[LINE_ROW] = 0x1F;
        set_glyph(0, r);
        line_drawn = 1;
    }
    int first = -1;
    for (int c = 0; c < 4; c++) {
        uint8_t r[8] = { 0 };
        int dot = 0;
        r[LINE_ROW] = 0x1F;
        for (int px = 0; px < 5; px++) {
            int dx = c * 5 + px - x;
            if (dx >= -1 && dx <= 1) {
                uint8_t bit = (uint8_t)(0x10 >> px);
                r[LINE_ROW - 1] |= bit; r[LINE_ROW] |= bit; r[LINE_ROW + 1] |= bit;
                dot = 1;
            }
        }
        if (!dot) { row[c] = 8; continue; }
        int slot = 1 + 2 * k + (first >= 0);
        if (first < 0) first = c;
        if (dot_drawn[k] != x) set_glyph(slot, r);
        row[c] = (char)(8 + slot);
    }
    dot_drawn[k] = x;
}

/* A menu page with more than three parameters: in the bottom right cell, which way more of them lie (1 = left,
 * 2 = right, 3 = both): a triangle, or two (slot 7, code 15) */
static char more_cell(int more)
{
    if (!va_lcd_glyph) return more == 1 ? '<' : more == 2 ? '>' : '=';
    static const uint8_t shape[3][8] = {
        { 0, 0x02, 0x06, 0x0E, 0x06, 0x02, 0, 0 },      /* left */
        { 0, 0x08, 0x0C, 0x0E, 0x0C, 0x08, 0, 0 },      /* right */
        { 0, 0x0A, 0x1B, 0x1B, 0x1B, 0x0A, 0, 0 },      /* both */
    };
    if (more_drawn != more) { set_glyph(7, shape[more - 1]); more_drawn = more; }
    return 15;
}

/* three parameters: labels on row 0, values on row 1, columns 0, 5, 10 (the knob screen and the menu's pages) */
static void three(char row[2][16], const struct va_page *g)
{
    for (int k = 0; k < 3; k++) {
        struct va_param t;
        const char *name;
        int p = g ? entry_param(shown_entry(g, win + k)) : front_param(kpage, k), col = 5 * k;
        const struct va_param *d = describe(p, &t, &name);
        if (!d) { if (!g) row[0][col] = '-'; continue; }
        int v = U->value[p];
        char s[8] = { 0 };
        format(p, d, v, s);
        put4(row[0], col, d->abbr && d == &U->params[p] ? d->abbr : d->label);
        if (dot_ms[k] && va_ms() - dot_ms[k] < DOT_MS) dot_line(row[1] + col, k, dot_x(p, d));
        else put4(row[1], col, s);
        if (!*U->knob_jump && knob_off[k] && knob_pos[k] >= 0) {
            int to, pos = knob_pos[k];
            if (!g && !U->absolute) { struct off *o = offset_of(p, 0); to = 64 + (o ? o->off : 0); }
            else { to = v; pos = va_param_scale(d, pos); }
            if (pos != to) row[1][col + 4] = pos < to ? '>' : '<';     /* arrow: which way to turn the knob */
        }
    }
}

/* the knob screen: "Cut  Res  Env  P" / "  64   12  -3  0" */
static void knob_screen(char row[2][16])
{
    three(row, 0);
    row[0][15] = 'P';
    row[1][15] = digit(kpage);
}

/* "Menu3-1" */
static void menu_path(char *row, int depth)
{
    char *p = va_str(row, "Menu");
    *p++ = digit(cat + 1);
    if (depth > 1) { *p++ = '-'; *p++ = digit((cats[cat].kind == C_PAGES ? pg : item) + 1); }
}

/* builds the screen from the current state */
static void compose(char row[2][16], int *cmode, int *ccol, int *cline)
{
    clear16(row[0]); clear16(row[1]);
    *cmode = VA_CURSOR_OFF; *ccol = 0; *cline = 1;
    if (level == L_FRONT) {
        if (peek_on && va_ms() - peek_ms >= PEEK_MS) peek_on = 0;
        if (view == V_KNOBS || peek_on) {
            knob_screen(row);
            if (title_on) for (int i = 0; i < 15; i++) row[0][i] = title[i];
            if (view == V_KNOBS) { *cmode = VA_CURSOR_LINE; *ccol = 15; *cline = 1; }
        } else {
            home(row);
            if (title_on) for (int i = 0; i < 16; i++) row[0][i] = title[i];
            else if (LS || SR) { *cmode = VA_CURSOR_LINE; *ccol = home_cursor_col(); *cline = 0; }
        }
    } else if (mode == M_CATS) {
        menu_path(row[0], 1);
        put(row[1], 0, cats[cat].name, 16);
    } else if (mode == M_PAGES) {
        menu_path(row[0], 2);
        put(row[1], 0, page_now()->title, 16);
    } else if (mode == M_LIST) {
        menu_path(row[0], 2);
        put(row[1], 0, menu_item()->name, 16);
    } else if (mode == M_PAGE) {
        page_cursor(cpos);                              /* the page may have changed length (an effect type) */
        three(row, page_now());
        if (*U->edited) row[0][15] = '*';
        int more = (win > 0) | (win + 3 < shown_n(page_now())) << 1;
        if (more) row[1][15] = more_cell(more);
        if (title_on) for (int i = 0; i < 16; i++) row[0][i] = title[i];
        *cmode = VA_CURSOR_LINE; *ccol = 5 * (cpos - win); *cline = 1;
    } else if (mode == M_TEXT) {
        put(row[0], 0, text_title, 16);
        for (int i = 0; i < text_len; i++) row[1][i] = text_buf[i];
        *cmode = VA_CURSOR_LINE; *ccol = text_pos;
    } else if (mode == M_LOAD) {
        load_screen(row);
    } else if (mode == M_ABOUT) {
        put(row[0], 0, U->about_name, 16);
        put(row[1], 0, U->about_what, 16);
    } else {
        const struct va_item *it = menu_item();
        put(row[0], 0, it->name, 16);
        if (mode == M_CONFIRM && it->confirm) put(row[1], 0, it->confirm, 16);
        else if (it->show) it->show(row[1], mode == M_DONE);
        if (title_on) for (int i = 0; i < 16; i++) row[0][i] = title[i];
    }
    /* every other screen too: its bottom row says so while a sound loads (Home's row already does) */
    if (!(level == L_FRONT && view != V_KNOBS && !peek_on) && sound_loading()) {
        clear16(row[1]);
        va_show_loading(row[1], va_load_percent);
        *cmode = VA_CURSOR_OFF;
    }
    if (panic_on && va_ms() - panic_ms < PANIC_MS) { clear16(row[1]); put(row[1], 0, "PANIC", 5); *cmode = VA_CURSOR_OFF; }
    else panic_on = 0;
}

void va_ui_flush(void)
{
    static char row[2][16];
    if (!U) return;
    va_led(VA_LED_MENU, level == L_MENU);       /* lit while the menu is open */
    redraw = 1;
    while (redraw && va_lcd_owned) {
        if (!va_trylock(&lock)) return;         /* the other task draws: it sees redraw and repeats */
        while (redraw) {
            int cm, cc, cl;
            redraw = 0;
            offsets_check();
            compose(row, &cm, &cc, &cl);
            va_lcd_draw(row, cm, cc, cl);
        }
        va_unlock(&lock);
    }
}

void va_lcd_sync(void) __attribute__((weak));      /* the runtime's: the LCD written now */
void va_ui_show_now(void)
{
    va_ui_flush();
    if (va_lcd_sync) va_lcd_sync();
}

volatile uint8_t va_load_percent;
static uint32_t load_total, load_done;
void va_load_set(int percent)
{
    if (percent < 0) percent = 0;
    if (percent > 99) percent = 99;
    if (percent == va_load_percent) return;
    va_load_percent = (uint8_t)percent;
    va_ui_show_now();
}
void va_load_reset(void) { load_total = 0; load_done = 0; va_load_percent = 0; }
void va_load_begin(uint32_t total)
{
    load_total = total;
    load_done = 0;
    va_load_percent = 0;
    va_ui_show_now();
}
void va_load_add(uint32_t bytes)
{
    if (!load_total) return;
    load_done += bytes;
    /* in 256-byte units: no overflow up to 4 GB, no division routine needed beyond one per call */
    const uint32_t t = (load_total >> 8) + 1u, d = load_done >> 8;
    va_load_set((int)(d * 100u / t));
}

void va_ui_tick(void)
{
    if (!U) return;
    if (ticks < OWN_TICKS) {
        if (++ticks < OWN_TICKS) return;
        if (!va_lcd_owned) { va_lcd_owned = 1; redraw = 1; }
    }
    if (title_on && title_left > 0 && !--title_left) title_on = 0;
    blink ^= 1;
    if (va_ms() - panel_ms < QUIET_MS) return;
    va_ui_flush();
}
