/* See vs_patchfile.h */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vs_patchfile.h"
#include "nrpn.h"

#define MAGIC "# VariOS patch file 2"     /* 2: the common controller map */

int vs_patchfile_save(const char *path, const struct vs_synth *s, const struct vs_file_patch *p, int n)
{
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    fprintf(f, "%s\nsynth = %s\n", MAGIC, s->name);
    for (int k = 0; k < n; k++) {
        fprintf(f, "\n[patch]\nname = %s\n", p[k].patch.name);
        if (p[k].user >= 0) fprintf(f, "user = %d\n", p[k].user + 1);
        for (int g = 0; g < s->npages; g++)
            for (int i = 0; i < VS_PAGE_PARAMS; i++) {
                int q = s->page[g].param[i];
                if (q >= s->nparams) continue;
                int v = p[k].patch.value[q];
                const struct vs_param *d = &s->param[q];
                const char *text = d->choices ? (v < d->choices ? d->name[v] : "") : d->text[v & 127];
                fprintf(f, "%s%d = %d    # %s %s: %s\n", d->cc < 128 ? "cc" : "nrpn", d->cc < 128 ? d->cc : d->cc - 128, v, s->page[g].title, d->label, text);
            }
    }
    int bad = ferror(f);
    if (fclose(f)) bad = 1;
    return bad ? -1 : 0;
}

static char *trim(char *p)
{
    while (*p == ' ' || *p == '\t') p++;
    char *e = p + strlen(p);
    while (e > p && strchr(" \t\r\n", e[-1])) *--e = 0;
    return p;
}

int vs_patchfile_load(const char *path, const struct vs_synth *s, struct vs_file_patch *p, int max)
{
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    char line[256];
    int n = 0, in = 0, synth_ok = 0, result = 0;
    if (!fgets(line, sizeof line, f) || strncmp(line, MAGIC, strlen(MAGIC))) { fclose(f); return -3; }
    while (!result && fgets(line, sizeof line, f)) {
        char *t = trim(line);
        if (!*t || *t == '#') continue;
        if (!strcmp(t, "[patch]")) {
            if (!synth_ok) result = -3;
            else if (n >= max) break;
            else {
                memset(&p[n], 0, sizeof p[n]);
                for (int i = 0; i < s->nparams; i++) p[n].patch.value[i] = (uint8_t)s->param[i].def;
                p[n].user = -1;
                n++;
                in = 1;
            }
            continue;
        }
        char *eq = strchr(t, '=');
        if (!eq) continue;
        *eq = 0;
        char *key = trim(t), *val = trim(eq + 1);
        if (!strcmp(key, "name") && in) {
            snprintf(p[n - 1].patch.name, sizeof p[n - 1].patch.name, "%.*s", VSR_NAME_LEN, val);
            continue;
        }
        char *hash = strchr(val, '#');
        if (hash) *hash = 0;
        val = trim(val);
        if (!strcmp(key, "synth")) {
            if (strcmp(val, s->name)) result = -2;
            else synth_ok = 1;
        } else if (!strcmp(key, "user") && in) {
            int u = atoi(val) - 1;
            p[n - 1].user = u >= 0 && u < s->nuser ? u : -1;
        } else if ((!strncmp(key, "cc", 2) || !strncmp(key, "nrpn", 4)) && in) {
            int cc = *key == 'c' ? atoi(key + 2) : VA_NRPN(atoi(key + 4)), v = atoi(val);
            for (int i = 0; i < s->nparams; i++) {
                if (s->param[i].cc != cc) continue;
                int top = s->param[i].max;
                p[n - 1].patch.value[i] = (uint8_t)(v < 0 ? 0 : v > top ? top : v);
            }
        }
    }
    if (!result && ferror(f)) result = -1;
    fclose(f);
    return result ? result : n ? n : -3;
}
