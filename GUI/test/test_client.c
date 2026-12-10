/* The PC library against the instrument's own firmware code (MOD-CZ), in one process: handshake, both
 * directions of changes, patch bank, patch files, lost messages, reconnect and malformed requests. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "patch.h"
#include "varios.h"
#include "modcz.h"
#include "remote.h"
#include "vs_client.h"
#include "vs_patchfile.h"

uint32_t va_midi_queue, va_midi_consume, va_midi_ext;
struct va_tx va_tx_midi, va_tx_status;
extern uint32_t now_ms;
void va_service(void);

static char slot_name[VA_PATCH_NAME];
static int slot_value(int user, int param)
{
    uint8_t v[VA_PATCH_PARAMS];
    va_patch_get(VA_NFACTORY + user, slot_name, v);
    return v[param];
}

static struct vs_client *cl;
static uint8_t reply[VSR_MAX_REPLY];
static int reply_n, drop_every, unplugged, sent, longest;
static int events[32];
static uint64_t now = 1;
static int failures;

#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

static void send(void *u, const uint8_t *m, int n)
{
    (void)u;
    sent++;
    if (n > longest) longest = n;
    if (unplugged || (drop_every && sent % drop_every == 0)) return;       /* request lost */
    reply_n = va_remote_handle(m, n, reply);
    if (drop_every && sent % drop_every == 1) reply_n = 0;                  /* reply lost */
}
static void event(void *u, enum vs_event e, int arg) { (void)u; (void)arg; events[e]++; }

/* runs the link for a while; the unit's service task and audio render run too */
static void run(int ms)
{
    for (int t = 0; t < ms; t++) {
        now++;
        now_ms = (uint32_t)now;
        vs_client_tick(cl, now);
        for (int k = 0; k < 20 && reply_n; k++) {
            static uint8_t m[VSR_MAX_REPLY];
            int n = reply_n;
            memcpy(m, reply, (size_t)n);
            reply_n = 0;
            vs_client_input(cl, m, n, now);
        }
        if (now % 100 == 0) { va_bus_t bus = { { 0 } }; instrument_render(bus); }
        if (now % 500 == 0) va_service();
    }
}

int main(void)
{
    remove("MODCZ.bnk");
    instrument_init();
    struct vs_io io = { send, event, 0 };
    cl = vs_client_new(&io);

    run(3000);
    CHECK(vs_client_ready(cl) && events[VS_EV_READY] == 1 && !events[VS_EV_ERROR]);
    const struct vs_synth *s = vs_client_synth(cl);
    CHECK(!strcmp(s->name, "MOD-CZ") && s->nparams == NPARAM && s->npages == NPAGES);
    CHECK(s->nfactory == VA_NFACTORY && s->nuser == VA_NUSER && longest <= VSR_MAX_REQUEST);
    printf("handshake: %d requests, longest %d bytes\n", sent, longest);
    for (int p = 0; p < NPARAM; p++) {
        CHECK(s->param[p].cc == mx_params[p].cc && s->param[p].choices == mx_params[p].choices);
        CHECK(!strcmp(s->param[p].label, mx_params[p].label));
        for (int k = 0; mx_params[p].names && k < mx_params[p].choices; k++) CHECK(!strcmp(s->param[p].name[k], mx_params[p].names[k]));
        CHECK(vs_client_value(cl, p) == mx_value[p]);
        for (int v = 0; v <= va_param_max(&mx_params[p]); v++) {
            char want[8] = { 0 };
            mx_format(p, v, want);
            if (strcmp(vs_client_text(cl, p, v), want)) { CHECK(!"text"); break; }
        }
    }
    CHECK(!strcmp(vs_client_patch(cl, 1)->name, "CZ Reso Bass") && vs_client_patch(cl, 1)->value[P_CUTOFF] == 20);
    CHECK(!strcmp(vs_client_state(cl)->name, "Init"));

    /* PC -> unit, with merging */
    int before = sent;
    for (int v = 0; v <= 100; v++) vs_client_set(cl, P_CUTOFF, v);
    vs_client_set(cl, P_W1, 99);                            /* clamped */
    CHECK(vs_client_value(cl, P_CUTOFF) == 100);
    run(20);
    CHECK(mx_value[P_CUTOFF] == 100 && mx_value[P_W1] == 7 && mx_edited && sent - before <= 4);

    /* unit -> PC (panel or MIDI CC) */
    events[VS_EV_VALUES] = 0;
    mx_set(P_EMPH, 77);
    run(300);
    CHECK(vs_client_value(cl, P_EMPH) == 77 && events[VS_EV_VALUES] && vs_client_state(cl)->edited);

    /* load, rename, store */
    vs_client_load(cl, 2);
    run(300);
    CHECK(va_patch_slot == 2 && vs_client_value(cl, P_CUTOFF) == 60 && !strcmp(vs_client_state(cl)->name, "Sine Bell"));
    vs_client_set(cl, P_CUTOFF, 61);
    vs_client_store(cl, 4, "My Bell");
    run(1500);
    CHECK(va_patch_slot == VA_NFACTORY + 4 && slot_value(4, P_CUTOFF) == 61 && !memcmp(slot_name, "My Bell     ", 12));
    CHECK(!strcmp(vs_client_patch(cl, VA_NFACTORY + 4)->name, "My Bell") && vs_client_state(cl)->save == VSR_SAVE_OK);
    CHECK(vs_client_patch(cl, VA_NFACTORY + 4)->value[P_CUTOFF] == 61);
    FILE *f = fopen("BNK/CZ/User.bnk", "rb");
    CHECK(f != 0);
    if (f) fclose(f);

    /* write a patch to a slot, apply one to the edit buffer */
    struct vs_patch p = *vs_client_patch(cl, 1);
    strcpy(p.name, "From the PC");
    p.value[P_REVERB] = 99;
    vs_client_write(cl, 7, &p);
    run(1500);
    CHECK(slot_value(7, P_REVERB) == 99 && slot_value(7, P_CUTOFF) == 20);
    CHECK(!strcmp(vs_client_patch(cl, VA_NFACTORY + 7)->name, "From the PC"));
    strcpy(p.name, "Edit buffer");
    vs_client_apply(cl, &p);
    run(300);
    CHECK(mx_value[P_REVERB] == 99 && !memcmp(mx_name, "Edit buffer ", 12) && mx_edited);

    /* patch files */
    struct vs_file_patch out[2], in[8];
    out[0].patch = p; out[0].user = -1;
    out[1].patch = *vs_client_patch(cl, VA_NFACTORY + 4); out[1].user = 4;
    CHECK(!vs_patchfile_save("test.vsp", s, out, 2));
    CHECK(vs_patchfile_load("test.vsp", s, in, 8) == 2);
    CHECK(!memcmp(&in[0].patch, &out[0].patch, sizeof p) && in[1].user == 4 && !strcmp(in[1].patch.name, "My Bell"));
    f = fopen("part.vsp", "w");
    fputs("# VariOS patch file 2\nsynth = MOD-CZ\n[patch]\nname = Partial\ncc74 = 500\ncc999 = 1\n", f);
    fclose(f);
    CHECK(vs_patchfile_load("part.vsp", s, in, 8) == 1 && in[0].patch.value[P_CUTOFF] == 127);
    CHECK(in[0].patch.value[P_VOLUME] == mx_params[P_VOLUME].def);
    f = fopen("other.vsp", "w");
    fputs("# VariOS patch file 2\nsynth = POLY-3\n[patch]\n", f);
    fclose(f);
    CHECK(vs_patchfile_load("other.vsp", s, in, 8) == -2);
    CHECK(vs_patchfile_load("BNK/CZ/User.bnk", s, in, 8) == -3);
    CHECK(vs_patchfile_load("does-not-exist", s, in, 8) == -1);

    /* front panel: the LCD as the unit shows it, keys and VALUE as if used on the unit */
    {
        extern char lcd[2][17];                 /* hostfw.c: what the firmware's LCD holds */
        run(2500);                              /* the panel code has taken the LCD over */
        const struct vs_lcd *l = vs_client_lcd(cl);
        CHECK(l->known == 1 && !memcmp(l->text[0], lcd[0], 16) && !memcmp(l->text[1], lcd[1], 16));
        /* Home (docs/ui.md): "aaa:bbb" (here an edited user patch), the name below, the underline cursor under bbb */
        CHECK(l->text[0][3] == ':' && l->text[0][7] == '*' && l->cursor == VSR_CURSOR_LINE && l->row == 0 && l->col == 6);
        /* KNOBS: the patch's own assignment (none) and what the knobs control (Mod-CZ's default) */
        int own[3], used[3];
        vs_client_knobs_ask(cl);
        run(300);
        CHECK(vs_client_knobs(cl, own, used) && own[0] == -1 && used[0] == P_CUTOFF && used[1] == P_EMPH && events[VS_EV_KNOBS] == 1);
        vs_client_assign_knob(cl, 1, P_W1);
        run(300);
        CHECK(vs_client_knobs(cl, own, used) && own[1] == P_W1 && used[1] == P_W1 && va_patch_knob(1) == P_W1);
        vs_client_assign_knob(cl, 1, -1);
        run(300);
        CHECK(vs_client_knobs(cl, own, used) && own[1] == -1 && used[1] == P_EMPH && va_patch_knob(1) < 0);
        /* a PC knob moves C1 as an offset; Home shows the knob screen, C1's value as a line with a dot (glyphs with the
         * LCD, protocol 4: slot 0 the line, slots 1-2 the dot's cells) */
        vs_client_knob(cl, 0, 64);
        run(300);
        int cut = mx_value[P_CUTOFF];
        vs_client_knob(cl, 0, 127);
        run(300);
        CHECK(mx_value[P_CUTOFF] > cut && !memcmp(l->text[0], "Cut  Emph Cont P", 16));
        CHECK(l->glyph[0][3] == 0x1F && l->glyph[0][2] == 0 && l->text[1][0] >= 8 && l->text[1][0] <= 10);
        vs_client_knob(cl, 0, 64);
        run(300);
        CHECK(mx_value[P_CUTOFF] == cut);
        /* ENTER: the knob screen; VALUE: the next knob page, FX; the cursor under the page number */
        run(2000);
        vs_client_key(cl, VSR_KEY_ENTER, 1);
        vs_client_key(cl, VSR_KEY_ENTER, 0);
        vs_client_turn(cl, 1);
        run(300);
        CHECK(!memcmp(l->text[0], "Send Send Lvl  P", 16) && l->text[1][15] == '1');
        CHECK(!memcmp(l->text[0], lcd[0], 16) && events[VS_EV_LCD] >= 2);
        CHECK(l->cursor == VSR_CURSOR_LINE && l->row == 1 && l->col == 15);
    }

    /* unplug and reconnect */
    unplugged = 1;
    run(4000);
    CHECK(events[VS_EV_LOST] == 1 && !vs_client_ready(cl));
    unplugged = 0;
    run(5000);
    CHECK(vs_client_ready(cl) && events[VS_EV_READY] == 2);

    /* sequencer patterns kept with the patch: limits, write one, read it back */
    {
        int count = 0, steps = 0;
        vs_client_pattern_ask(cl);
        run(2000);
        vs_client_patterns(cl, &count, &steps);
        CHECK(count == 8 && steps == 32);
        struct vs_unit_pattern u;
        memset(&u, 0, sizeof u);
        u.length = 23; u.mode = 1; u.scale = 2; u.root = 45; u.swing = 60; u.gate = 70; u.velocity = 90; u.accent = 120;
        for (int i = 0; i < 23; i++) { u.degrees[i] = (1u << (i % 25)) | (i == 5 ? 1u << 24 : 0); u.octave[i] = i % 5 - 2; u.flags[i] = i % 4; }
        vs_client_pattern_write(cl, 3, &u);
        run(3000);
        CHECK(vs_client_state(cl)->edited);
        memset((void *)vs_client_pattern(cl, 3), 0, sizeof u);
        vs_client_pattern_read(cl, 3);
        run(2000);
        const struct vs_unit_pattern *b = vs_client_pattern(cl, 3);
        CHECK(b->length == 23 && b->mode == 1 && b->scale == 2 && b->root == 45 && b->swing == 60 && b->gate == 70 &&
              b->velocity == 90 && b->accent == 120);
        int same = 1;                   /* the steps played; past the length the unit keeps nothing */
        for (int i = 0; i < 23; i++) same &= b->degrees[i] == u.degrees[i] && b->octave[i] == u.octave[i] && b->flags[i] == u.flags[i];
        CHECK(same);
    }

    /* a poor link: one request in 7 and one reply in 7 lost */
    drop_every = 7;
    vs_client_reset(cl);
    run(900000);                        /* every lost message costs one timeout (144 patches to read) */
    CHECK(vs_client_ready(cl) && events[VS_EV_READY] == 3);
    vs_client_set(cl, P_CUTOFF, 5);
    run(3000);
    CHECK(mx_value[P_CUTOFF] == 5);
    drop_every = 0;

    /* malformed and random requests must be refused or ignored, never break anything */
    uint8_t m[VSR_MAX_REQUEST + 8], r[VSR_MAX_REPLY];
    unsigned x = 1;
    for (int i = 0; i < 200000; i++) {
        x = x * 1103515245u + 12345u;
        int n = 6 + (int)(x >> 8) % (VSR_MAX_REQUEST - 4);
        for (int k = 0; k < n; k++) { x = x * 1103515245u + 12345u; m[k] = (x >> 16) & (i & 1 ? 127 : 31); }
        m[0] = 0xF0; m[1] = VSR_ID0; m[2] = VSR_ID1; m[3] = (uint8_t)(1 + (x >> 20) % 15); m[n - 1] = 0xF7;
        int len = va_remote_handle(m, n, r);
        if (len > VSR_MAX_REPLY || (len && r[len - 1] != 0xF7)) { CHECK(!"reply"); break; }
        for (int k = 1; k < len - 1; k++) if (r[k] & 0x80) { CHECK(!"8-bit reply"); i = 200000; break; }
    }
    for (int q = 0; q < NPARAM; q++) CHECK(mx_value[q] <= va_param_max(&mx_params[q]));

    vs_client_free(cl);
    printf(failures ? "FAILED (%d)\n" : "all client and protocol checks passed\n", failures);
    return failures != 0;
}
