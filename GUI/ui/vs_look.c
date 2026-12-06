/* See vs_look.h */
#include <string.h>
#include <stdlib.h>
#include <json-glib/json-glib.h>
#include "vs_look.h"

#define DEFAULT_ACCENT "#a3acb5"
#define MAX_INCLUDE_DEPTH 4

/* the parsers stay alive: the look's strings point into them */
struct data { GPtrArray *parsers; };

static const char *str_member(JsonObject *o, const char *key)
{
    JsonNode *n = json_object_get_member(o, key);
    return n && JSON_NODE_HOLDS_VALUE(n) && json_node_get_value_type(n) == G_TYPE_STRING ? json_node_get_string(n) : 0;
}

static JsonArray *array_member(JsonObject *o, const char *key)
{
    JsonNode *n = json_object_get_member(o, key);
    return n && JSON_NODE_HOLDS_ARRAY(n) ? json_node_get_array(n) : 0;
}

static JsonObject *object_member(JsonObject *o, const char *key)
{
    JsonNode *n = json_object_get_member(o, key);
    return n && JSON_NODE_HOLDS_OBJECT(n) ? json_node_get_object(n) : 0;
}

static const char *array_str(JsonArray *a, guint i)
{
    JsonNode *n = json_array_get_element(a, i);
    return n && JSON_NODE_HOLDS_VALUE(n) && json_node_get_value_type(n) == G_TYPE_STRING ? json_node_get_string(n) : 0;
}

static int cc_key(const char *key, char **error, const char *file)
{
    char *end;
    long cc = strtol(key, &end, 10);
    if (*key && !*end && cc >= 0 && cc < 16384) return (int)cc;     /* a controller, or 128 + NRPN */
    *error = g_strdup_printf("%s: \"%s\" is not a controller or parameter id", file, key);
    return -1;
}

/* grows an array of n items by m, the new ones zeroed */
#define GROW(p, n, m) ((p) = g_renew(__typeof__(*(p)), (p), (n) + (m)), memset((p) + (n), 0, sizeof *(p) * (m)))

static int read_sections(struct vs_look *l, JsonArray *a, const char *file, char **error)
{
    guint n = json_array_get_length(a);
    GROW(l->sections, l->nsections, n);
    for (guint i = 0; i < n; i++) {
        JsonNode *e = json_array_get_element(a, i);
        JsonObject *o = JSON_NODE_HOLDS_OBJECT(e) ? json_node_get_object(e) : 0;
        struct vs_section *s = &l->sections[l->nsections];
        if (!o || !(s->title = str_member(o, "title"))) {
            *error = g_strdup_printf("%s: section %u has no title", file, i + 1);
            return 0;
        }
        const char *tab = str_member(o, "tab"), *column = str_member(o, "column");
        if (tab && !strcmp(tab, "settings")) s->tab = VS_SETTINGS;
        else if (!tab) s->tab = (int)CLAMP(json_object_get_int_member_with_default(o, "tab", 0), 0, VS_MAX_TABS - 1);
        else { *error = g_strdup_printf("%s: section \"%s\": tab \"%s\"", file, s->title, tab); return 0; }
        if (column && !strcmp(column, "below")) s->column = VS_BELOW;
        else if (!column) s->column = (int)CLAMP(json_object_get_int_member_with_default(o, "column", 0), 0, 7);
        else { *error = g_strdup_printf("%s: section \"%s\": column \"%s\"", file, s->title, column); return 0; }
        JsonArray *pages = array_member(o, "pages");
        guint np = pages ? json_array_get_length(pages) : 0;
        if (np > VS_SECTION_PAGES) {
            *error = g_strdup_printf("%s: section \"%s\" has more than %d pages", file, s->title, VS_SECTION_PAGES);
            return 0;
        }
        for (guint k = 0; k < np; k++) s->pages[k] = array_str(pages, k);
        l->nsections++;
    }
    return 1;
}

static int read_labels(struct vs_look *l, JsonObject *o, const char *file, char **error)
{
    GList *keys = json_object_get_members(o);
    int ok = 1;
    for (GList *k = keys; k && ok; k = k->next) {
        int cc = cc_key(k->data, error, file);
        const char *text = str_member(o, k->data);
        if (cc < 0 || !text) { ok = 0; if (!*error) *error = g_strdup_printf("%s: label %s is not text", file, (char *)k->data); break; }
        GROW(l->labels, l->nlabels, 1);
        l->labels[l->nlabels++] = (struct vs_label){ cc, text };
    }
    g_list_free(keys);
    return ok;
}

static int read_page_labels(struct vs_look *l, JsonArray *a, const char *file, char **error)
{
    guint n = json_array_get_length(a);
    GROW(l->page_labels, l->npage_labels, n);
    for (guint i = 0; i < n; i++) {
        JsonNode *e = json_array_get_element(a, i);
        JsonObject *o = JSON_NODE_HOLDS_OBJECT(e) ? json_node_get_object(e) : 0;
        struct vs_page_label *p = &l->page_labels[l->npage_labels];
        if (!o || !(p->label = str_member(o, "label")) || !(p->text = str_member(o, "text"))) {
            *error = g_strdup_printf("%s: page label %u needs \"label\" and \"text\"", file, i + 1);
            return 0;
        }
        p->page = str_member(o, "page");
        l->npage_labels++;
    }
    return 1;
}

static int read_choices(struct vs_look *l, JsonObject *o, const char *file, char **error)
{
    GList *keys = json_object_get_members(o);
    int ok = 1;
    for (GList *k = keys; k && ok; k = k->next) {
        int cc = cc_key(k->data, error, file);
        JsonArray *names = array_member(o, k->data);
        if (cc < 0 || !names) { ok = 0; if (!*error) *error = g_strdup_printf("%s: choices %s is not a list", file, (char *)k->data); break; }
        GROW(l->choices, l->nchoices, 1);
        struct vs_choices *c = &l->choices[l->nchoices++];
        c->cc = cc;
        c->n = (int)json_array_get_length(names);
        c->name = g_new0(const char *, c->n);
        for (int i = 0; i < c->n; i++) c->name[i] = array_str(names, (guint)i);
    }
    g_list_free(keys);
    return ok;
}

static int read_live(struct vs_look *l, JsonArray *a, const char *file, char **error)
{
    guint n = json_array_get_length(a);
    GROW(l->live, l->nlive, n);
    for (guint i = 0; i < n; i++) {
        JsonNode *e = json_array_get_element(a, i);
        JsonObject *o = JSON_NODE_HOLDS_OBJECT(e) ? json_node_get_object(e) : 0;
        JsonArray *ccs = o ? array_member(o, "ccs") : 0, *def = o ? array_member(o, "default") : 0;
        JsonArray *by = o ? array_member(o, "by_value") : 0;
        struct vs_live *v = &l->live[l->nlive];
        if (!ccs || !by || !json_object_has_member(o, "follows") || json_array_get_length(ccs) > VS_LIVE_CCS) {
            *error = g_strdup_printf("%s: live label %u needs \"follows\", \"ccs\" (at most %d) and \"by_value\"", file,
                                     i + 1, VS_LIVE_CCS);
            return 0;
        }
        v->follows = (int)json_object_get_int_member(o, "follows");
        v->nccs = (int)json_array_get_length(ccs);
        for (int k = 0; k < v->nccs; k++) {
            v->cc[k] = (int)json_array_get_int_element(ccs, (guint)k);
            v->def[k] = def ? array_str(def, (guint)k) : 0;
        }
        v->nvalues = (int)json_array_get_length(by);
        v->name = g_new0(const char *, (gsize)(v->nvalues * v->nccs));
        for (int t = 0; t < v->nvalues; t++) {
            JsonNode *row = json_array_get_element(by, (guint)t);
            if (!JSON_NODE_HOLDS_ARRAY(row)) continue;                  /* null: the default names */
            JsonArray *r = json_node_get_array(row);
            for (int k = 0; k < v->nccs && k < (int)json_array_get_length(r); k++)
                v->name[t * v->nccs + k] = array_str(r, (guint)k);
        }
        l->nlive++;
    }
    return 1;
}

static int read_effects(struct vs_look *l, JsonArray *a, const char *file, char **error)
{
    for (guint i = 0; i < json_array_get_length(a); i++) {
        JsonNode *e = json_array_get_element(a, i);
        JsonObject *o = JSON_NODE_HOLDS_OBJECT(e) ? json_node_get_object(e) : 0;
        JsonArray *types = o ? array_member(o, "types") : 0, *as = o ? array_member(o, "assign") : 0;
        if (!types || !json_object_has_member(o, "type") || !json_object_has_member(o, "first") || l->nfx == VS_FX_GROUPS) {
            *error = g_strdup_printf("%s: effect %u needs \"type\", \"first\" and \"types\" (at most %d effects)", file,
                                     i + 1, VS_FX_GROUPS);
            return 0;
        }
        struct vs_fx_group *g = &l->fx[l->nfx++];
        g->title = str_member(o, "title");
        g->type = (int)json_object_get_int_member(o, "type");
        g->first = (int)json_object_get_int_member(o, "first");
        g->ntypes = (int)json_array_get_length(types);
        g->types = g_new0(struct vs_fx_type, g->ntypes);
        for (int t = 0; t < g->ntypes; t++) {
            JsonArray *rows = json_array_get_array_element(types, (guint)t);
            struct vs_fx_type *y = &g->types[t];
            y->n = (int)json_array_get_length(rows);
            y->name = g_new0(const char *, y->n + 1);
            y->max = g_new0(int, y->n);
            y->def = g_new0(int, y->n);
            for (int k = 0; k < y->n; k++) {
                JsonArray *r = json_array_get_array_element(rows, (guint)k);
                y->name[k] = array_str(r, 0);
                y->max[k] = (int)json_array_get_int_element(r, 1);
                y->def[k] = (int)json_array_get_int_element(r, 2);
            }
        }
        for (guint k = 0; as && k < json_array_get_length(as) && g->nassign < 3; k++)
            g->assign[g->nassign++] = (int)json_array_get_int_element(as, k);
    }
    return 1;
}

/* ---------- roland: probe and parameter map ---------- */

/* "F0 41 00 14" -> bytes; "??" = any (0xFF). Returns the count, -1 if malformed. */
static int hex_bytes(const char *s, uint8_t *out, int max)
{
    int n = 0;
    while (s && *s) {
        if (*s == ' ') { s++; continue; }
        if (n == max || !s[1]) return -1;
        if (s[0] == '?' && s[1] == '?') out[n++] = 0xFF;
        else {
            char h[3] = { s[0], s[1], 0 }, *end;
            long v = strtol(h, &end, 16);
            if (*end) return -1;
            out[n++] = (uint8_t)v;
        }
        s += 2;
    }
    return n;
}

/* an address or size: hex string of 7-bit bytes ("00 03 40"), or a number of bytes */
static int address_member(JsonObject *o, const char *key, int *out, const char *file, char **error)
{
    JsonNode *n = json_object_get_member(o, key);
    if (n && JSON_NODE_HOLDS_VALUE(n) && json_node_get_value_type(n) == G_TYPE_INT64) {
        *out = (int)json_node_get_int(n);
        return 1;
    }
    uint8_t b[4];
    int k = n ? hex_bytes(str_member(o, key), b, 4) : -1;
    if (k <= 0) { *error = g_strdup_printf("%s: \"%s\" must be hex bytes (\"00 03 40\") or a number", file, key); return 0; }
    int v = 0;
    for (int i = 0; i < k; i++) {
        if (b[i] > 127) { *error = g_strdup_printf("%s: \"%s\" has a byte over 7F", file, key); return 0; }
        v = v << 7 | b[i];
    }
    *out = v;
    return 1;
}

static int read_probe(struct vs_look *l, JsonObject *o, const char *file, char **error)
{
    struct vs_probe *p = &l->probe;
    const char *identity = str_member(o, "identity");
    if (identity) {                         /* Universal Identity Request, reply from any device */
        static const uint8_t req[] = { 0xF0, 0x7E, 0x7F, 0x06, 0x01, 0xF7 }, head[] = { 0xF0, 0x7E, 0xFF, 0x06, 0x02 };
        memcpy(p->request, req, sizeof req);
        p->nrequest = sizeof req;
        memcpy(p->reply, head, sizeof head);
        int k = hex_bytes(identity, p->reply + sizeof head, VS_PROBE_BYTES - (int)sizeof head);
        if (k <= 0) { *error = g_strdup_printf("%s: probe \"identity\" must be hex bytes", file); return 0; }
        p->nreply = (int)sizeof head + k;
    } else {
        p->nrequest = hex_bytes(str_member(o, "request"), p->request, VS_PROBE_BYTES);
        p->nreply = hex_bytes(str_member(o, "reply"), p->reply, VS_PROBE_BYTES);
        if (p->nrequest < 3 || p->nreply < 1 || p->request[0] != 0xF0 || p->request[p->nrequest - 1] != 0xF7) {
            *error = g_strdup_printf("%s: probe needs \"request\" (a whole SysEx) and \"reply\" (its start), or \"identity\"", file);
            return 0;
        }
    }
    l->has_probe = 1;
    return 1;
}

/* a value list: an array of names, or the name of one in "lists" */
static JsonArray *value_list(JsonObject *roland, JsonObject *param)
{
    JsonArray *a = array_member(param, "list");
    if (a) return a;
    const char *name = str_member(param, "list");
    JsonObject *lists = name ? object_member(roland, "lists") : 0;
    return lists ? array_member(lists, name) : 0;
}

/* "follow" of a block or region: R_FIXED, R_FOLLOW_SELECT or R_FOLLOW_INDIRECT; -1 = not a known word */
static int follow_member(JsonObject *o)
{
    const char *f = str_member(o, "follow");
    return !f ? R_FIXED : !strcmp(f, "select") ? R_FOLLOW_SELECT : !strcmp(f, "indirect") ? R_FOLLOW_INDIRECT : -1;
}

static int add_param(struct vs_rmap *m, JsonObject *roland, JsonObject *o, int base, const char *prefix, int follow,
                     const char *file, char **error)
{
    struct vs_synth *s = &m->synth;
    const char *label = str_member(o, "label"), *page = str_member(o, "page");
    int offset;
    if (!label || !page || !address_member(o, "offset", &offset, file, error)) {
        if (!*error) *error = g_strdup_printf("%s: a parameter needs \"offset\", \"page\" and \"label\"", file);
        return 0;
    }
    if (s->nparams == VS_MAX_PARAMS) { *error = g_strdup_printf("%s: more than %d parameters", file, VS_MAX_PARAMS); return 0; }
    int i = s->nparams++;
    struct vs_param *p = &s->param[i];
    m->address[i] = base + offset;
    m->follow[i] = (uint8_t)follow;
    /* "min".."max": the values the unit takes; the control goes 0..max-min, lists and numbers start at "min" */
    /* "nibbles": 2 = a value in two bytes of 4 bits, high first, up to 255 (VariOS-8 and 303 tempo);
     * "bytes": 2 = a value in two bytes of 7 bits, high first (OS 1.07 sample number; values up to 127 here) */
    int nib = (int)json_object_get_int_member_with_default(o, "nibbles", 1), top = nib == 2 ? 255 : 127;
    if (nib != 1 && nib != 2) { *error = g_strdup_printf("%s: %s: \"nibbles\" is 1 or 2", file, label); return 0; }
    int bytes = (int)json_object_get_int_member_with_default(o, "bytes", 1);
    if (bytes != 1 && (bytes != 2 || nib != 1)) { *error = g_strdup_printf("%s: %s: \"bytes\" is 1 or 2, not with \"nibbles\"", file, label); return 0; }
    m->nibbles[i] = (uint8_t)(bytes == 2 ? R_SEPTETS : nib);
    int min = (int)CLAMP(json_object_get_int_member_with_default(o, "min", 0), 0, top);
    m->min[i] = min;
    p->max = (int)CLAMP(json_object_get_int_member_with_default(o, "max", 127), min, top) - min;
    p->def = (int)CLAMP(json_object_get_int_member_with_default(o, "default", min) - min, 0, p->max);
    g_strlcpy(p->label, label, sizeof p->label);
    JsonArray *list = value_list(roland, o);
    int nlist = list ? (int)json_array_get_length(list) : 0, shift = (int)json_object_get_int_member_with_default(o, "shift", 0);
    const char *control = str_member(o, "control");
    if (str_member(o, "list") && !list) { *error = g_strdup_printf("%s: %s: no list \"%s\"", file, label, str_member(o, "list")); return 0; }
    int dropdown = list && nlist == p->max + 1 && nlist <= VS_MAX_CHOICES &&
                   (control ? !strcmp(control, "list") : nlist <= 12);
    if (dropdown) {
        p->choices = nlist;
        for (int v = 0; v < nlist; v++) g_strlcpy(p->name[v], array_str(list, (guint)v) ? array_str(list, (guint)v) : "?", VS_TEXT);
    } else {
        p->base = min + shift;
        for (int v = 0; v <= p->max && v < 128; v++) {
            const char *t = v < nlist ? array_str(list, (guint)v) : 0;
            if (t) g_strlcpy(p->text[v], t, VS_TEXT);
            else g_snprintf(p->text[v], VS_TEXT, "%d", v + min + shift);
        }
    }
    /* its page: "prefix page", made when first used */
    char title[sizeof s->page[0].title];
    g_snprintf(title, sizeof title, "%s%s%s", prefix ? prefix : "", prefix ? " " : "", page);
    int g = 0;
    while (g < s->npages && strcmp(s->page[g].title, title)) g++;
    if (g == s->npages) {
        if (g == VS_MAX_PAGES) { *error = g_strdup_printf("%s: more than %d pages", file, VS_MAX_PAGES); return 0; }
        s->npages++;
        g_strlcpy(s->page[g].title, title, sizeof s->page[g].title);
        s->page[g].skip = prefix ? (int)strlen(prefix) + 1 : 0;
        for (int k = 0; k < VS_PAGE_PARAMS; k++) s->page[g].param[k] = VS_MAX_PARAMS;
    }
    int k = 0;
    while (k < VS_PAGE_PARAMS && s->page[g].param[k] < VS_MAX_PARAMS) k++;
    if (k == VS_PAGE_PARAMS) { *error = g_strdup_printf("%s: page %s has more than %d parameters", file, title, VS_PAGE_PARAMS); return 0; }
    s->page[g].param[k] = i;
    return 1;
}

static int read_roland(struct vs_look *l, JsonObject *o, const char *file, char **error)
{
    struct vs_rmap *m = l->map = g_new0(struct vs_rmap, 1);
    JsonObject *edit = object_member(o, "edit"), *name = object_member(o, "name"), *bank = object_member(o, "bank");
    JsonArray *regions = array_member(o, "regions");
    m->select_param = m->indirect_param = m->load_param = -1;
    m->nmodel = hex_bytes(str_member(o, "model"), m->model, 4);
    m->device = (int)json_object_get_int_member_with_default(o, "device", 0x10) & 127;
    m->address_bytes = (int)json_object_get_int_member_with_default(o, "address_bytes", 4);
    if (m->nmodel <= 0 || m->address_bytes < 1 || m->address_bytes > 4 || (!edit && !regions) || !name || !bank) {
        *error = g_strdup_printf("%s: \"roland\" needs \"model\", \"address_bytes\" (1-4), \"edit\" or \"regions\", \"name\" and \"bank\"", file);
        return 0;
    }
    /* "regions": [{"address", "size", "follow": "indirect"}]: the data, when it is not in one edit area */
    int total = 0;
    for (guint i = 0; regions && i < json_array_get_length(regions); i++) {
        JsonNode *e = json_array_get_element(regions, i);
        JsonObject *r = JSON_NODE_HOLDS_OBJECT(e) ? json_node_get_object(e) : 0;
        int f = r ? follow_member(r) : -1;
        if (!r || i >= R_MAX_REGIONS || f == R_FOLLOW_SELECT || f < 0 || !address_member(r, "address", &m->region[i][0], file, error) ||
            !address_member(r, "size", &m->region[i][1], file, error) || m->region[i][1] < 1 || m->region[i][1] > 256) {
            if (!*error) *error = g_strdup_printf("%s: region %u: {\"address\", \"size\" 1-256, \"follow\": \"indirect\"}, at most %d",
                                                  file, i + 1, R_MAX_REGIONS);
            return 0;
        }
        m->region[i][2] = f;
        total += m->region[i][1];
        m->nregions++;
    }
    if (total > 4096) { *error = g_strdup_printf("%s: the regions hold more than 4096 bytes", file); return 0; }
    const char *cs = str_member(o, "charset");
    if (cs && strlen(cs) != 64) { *error = g_strdup_printf("%s: \"charset\" must have 64 characters", file); return 0; }
    if (cs) memcpy(m->charset, cs, 64);
    if ((edit && (!address_member(edit, "address", &m->edit_address, file, error) || !address_member(edit, "size", &m->edit_size, file, error))) ||
        !address_member(name, "address", &m->name_address, file, error) ||
        !address_member(bank, "address", &m->bank_address, file, error) ||
        !address_member(bank, "stride", &m->bank_stride, file, error) ||
        !address_member(bank, "name_offset", &m->bank_name_offset, file, error))
        return 0;
    m->channel = (int)json_object_get_int_member_with_default(o, "channel", m->device < 16 ? m->device + 1 : 1);
    m->current_address = -1;
    m->tempo_address = -1;
    JsonObject *pt = object_member(o, "patterns");      /* {"address", "stride", "count", "steps", "tempo"} */
    if (pt) {
        if (!address_member(pt, "address", &m->pattern_address, file, error) ||
            !address_member(pt, "stride", &m->pattern_stride, file, error)) return 0;
        if (json_object_has_member(pt, "tempo") && !address_member(pt, "tempo", &m->tempo_address, file, error)) return 0;
        m->pattern_count = (int)CLAMP(json_object_get_int_member_with_default(pt, "count", 0), 0, 8);
        m->pattern_steps = (int)CLAMP(json_object_get_int_member_with_default(pt, "steps", 16), 1, 32);
    }
    JsonObject *cur = object_member(o, "current");
    if (cur && !address_member(cur, "address", &m->current_address, file, error)) return 0;
    JsonArray *ranges = edit ? array_member(edit, "ranges") : 0;
    for (guint i = 0; ranges && i < json_array_get_length(ranges); i++) {
        JsonNode *e = json_array_get_element(ranges, i);
        JsonObject *r = JSON_NODE_HOLDS_OBJECT(e) ? json_node_get_object(e) : 0;
        if (!r || i >= G_N_ELEMENTS(m->range) || !address_member(r, "offset", &m->range[i][0], file, error) ||
            !address_member(r, "size", &m->range[i][1], file, error) || m->range[i][0] + m->range[i][1] > m->edit_size) {
            if (!*error) *error = g_strdup_printf("%s: edit range %u: {\"offset\", \"size\"} inside the edit area, at most %d",
                                                  file, i + 1, (int)G_N_ELEMENTS(m->range));
            return 0;
        }
        m->nranges++;
    }
    m->read_ranges = edit && json_object_get_boolean_member_with_default(edit, "read_ranges", FALSE);
    if (m->read_ranges && !m->nranges) {
        *error = g_strdup_printf("%s: edit \"read_ranges\" needs \"ranges\"", file);
        return 0;
    }
    if (m->channel < 1 || m->channel > 16) { *error = g_strdup_printf("%s: \"channel\" must be 1-16", file); return 0; }
    m->name_len = (int)json_object_get_int_member_with_default(name, "length", 0);
    m->nslots = (int)json_object_get_int_member_with_default(bank, "slots", 0);
    m->bank_name_len = (int)json_object_get_int_member_with_default(bank, "name_length", m->name_len);
    if (m->name_len < 1 || m->name_len > VS_NAME_LEN || m->bank_name_len < 1 || m->bank_name_len > VS_NAME_LEN || m->nslots < 1 || m->nslots > VS_MAX_PATCHES || m->bank_stride < 1 ||
        (m->edit_size < 1 && !m->nregions)) {
        *error = g_strdup_printf("%s: name length 1-%d, bank slots 1-%d, a stride and an edit size", file, VS_NAME_LEN, VS_MAX_PATCHES);
        return 0;
    }
    struct vs_synth *s = &m->synth;
    s->d50_numbers = !g_strcmp0(str_member(bank, "numbering"), "d50");
    s->plain_numbers = !g_strcmp0(str_member(bank, "numbering"), "plain");
    m->bank_msb = (int)json_object_get_int_member_with_default(bank, "select_msb", 0);
    s->writable = (int)json_object_get_int_member_with_default(bank, "writable", 0);
    const char *note = str_member(bank, "store_note");
    g_strlcpy(s->store_note, note ? note : "", sizeof s->store_note);
    JsonArray *banks = array_member(bank, "banks");
    for (guint i = 0; banks && i < json_array_get_length(banks) && i < VS_MAX_BANKS; i++) {
        JsonNode *e = json_array_get_element(banks, i);
        JsonArray *b = JSON_NODE_HOLDS_ARRAY(e) ? json_node_get_array(e) : 0;
        JsonObject *bo = JSON_NODE_HOLDS_OBJECT(e) ? json_node_get_object(e) : 0;
        m->bank_at[i] = R_BANK_SHARED;
        if (b && json_array_get_length(b) == 2 && array_str(b, 0)) {        /* ["name", LSB]: the shared work area */
            g_strlcpy(s->bank_name[i], array_str(b, 0), sizeof s->bank_name[i]);
            m->bank_lsb[i] = (int)json_array_get_int_element(b, 1) & 127;
        } else if (bo && str_member(bo, "name")) {
            g_strlcpy(s->bank_name[i], str_member(bo, "name"), sizeof s->bank_name[i]);
            m->bank_lsb[i] = (int)json_object_get_int_member_with_default(bo, "lsb", 0) & 127;
            m->bank_program[i] = (int)json_object_get_int_member_with_default(bo, "program", 0) & 127;
            if (json_object_has_member(bo, "address") && !address_member(bo, "address", &m->bank_at[i], file, error)) return 0;
            if (json_object_get_boolean_member_with_default(bo, "unreadable", FALSE)) m->bank_at[i] = R_BANK_NONE;
            JsonArray *names = array_member(bo, "names");      /* for a bank that cannot be read */
            for (guint k = 0; names && k < json_array_get_length(names) && k < VS_MAX_PATCHES; k++)
                g_strlcpy(m->bank_names[i][k], array_str(names, k) ? array_str(names, k) : "", VS_NAME_LEN + 1);
            m->bank_has_names[i] = names != 0;
            const char *label = str_member(bo, "label");
            g_strlcpy(s->bank_label[i], label ? label : "", sizeof s->bank_label[i]);
            s->bank_first[i] = (int)json_object_get_int_member_with_default(bo, "first", 1);
        } else {
            *error = g_strdup_printf("%s: a bank is [\"name\", bank select LSB] or {\"name\", \"lsb\", \"program\", "
                                     "\"address\", \"unreadable\", \"label\", \"first\"}", file);
            return 0;
        }
        s->nbanks++;
    }
    /* "select": {"page", "label", "list", "stride"}: a control kept here (no address) that moves every parameter of
     * a block with "follow": "select" by its value * stride (OS 1.07: the part shown) */
    JsonObject *sel = object_member(o, "select");
    if (sel) {
        JsonObject *copy = json_object_new();
        GList *keys = json_object_get_members(sel);
        for (GList *k = keys; k; k = k->next)
            json_object_set_member(copy, k->data, json_node_copy(json_object_get_member(sel, k->data)));
        g_list_free(keys);
        json_object_set_int_member(copy, "offset", 0);
        int ok = address_member(sel, "stride", &m->select_stride, file, error) && add_param(m, o, copy, 0, 0, R_FIXED, file, error);
        json_object_unref(copy);
        if (!ok) return 0;
        m->select_param = m->synth.nparams - 1;
        m->address[m->select_param] = -1;
    }
    JsonObject *templates = object_member(o, "templates");
    JsonArray *blocks = array_member(o, "blocks");
    for (guint b = 0; blocks && b < json_array_get_length(blocks); b++) {
        JsonNode *e = json_array_get_element(blocks, b);
        JsonObject *blk = JSON_NODE_HOLDS_OBJECT(e) ? json_node_get_object(e) : 0;
        int base;
        if (!blk || !address_member(blk, "address", &base, file, error)) {
            if (!*error) *error = g_strdup_printf("%s: block %u needs an \"address\"", file, b + 1);
            return 0;
        }
        int follow = follow_member(blk);
        if (follow < 0 || (follow == R_FOLLOW_SELECT && !sel)) {
            *error = g_strdup_printf("%s: block %u: \"follow\" is \"select\" (needs \"select\") or \"indirect\"", file, b + 1);
            return 0;
        }
        const char *t = str_member(blk, "template");
        JsonArray *params = t && templates ? array_member(templates, t) : array_member(blk, "params");
        if (!params) { *error = g_strdup_printf("%s: block %u: no template \"%s\" or \"params\"", file, b + 1, t ? t : ""); return 0; }
        for (guint i = 0; i < json_array_get_length(params); i++) {
            JsonNode *pn = json_array_get_element(params, i);
            if (!JSON_NODE_HOLDS_OBJECT(pn) ||
                !add_param(m, o, json_node_get_object(pn), base, str_member(blk, "prefix"), follow, file, error)) {
                if (!*error) *error = g_strdup_printf("%s: block %u: parameter %u is not an object", file, b + 1, i + 1);
                return 0;
            }
        }
    }
    if (!s->nparams) { *error = g_strdup_printf("%s: \"roland\" has no parameters", file); return 0; }
    /* "indirect": {"param", "stride"}: blocks and regions with "follow": "indirect" move by that parameter's value
     * * stride (OS 1.07: the sample of the part shown). bank "load": Load sets that parameter to the slot. */
    JsonObject *ind = object_member(o, "indirect");
    int at;
    if (ind) {
        if (!address_member(ind, "param", &at, file, error) || !address_member(ind, "stride", &m->indirect_stride, file, error)) return 0;
        /* the one that follows the selector, else a fixed one */
        for (int i = 0; i < s->nparams && m->indirect_param < 0; i++) if (m->address[i] == at && m->follow[i] == R_FOLLOW_SELECT) m->indirect_param = i;
        for (int i = 0; i < s->nparams && m->indirect_param < 0; i++) if (m->address[i] == at && m->follow[i] == R_FIXED) m->indirect_param = i;
        if (m->indirect_param < 0) { *error = g_strdup_printf("%s: \"indirect\": no parameter at that address", file); return 0; }
    }
    if (json_object_has_member(bank, "load")) {
        if (!address_member(bank, "load", &at, file, error)) return 0;
        for (int i = 0; i < s->nparams && m->load_param < 0; i++) if (m->address[i] == at && m->follow[i] == R_FOLLOW_SELECT) m->load_param = i;
        if (m->load_param < 0) { *error = g_strdup_printf("%s: bank \"load\": no parameter at that address that follows the selector", file); return 0; }
    }
    for (int i = 0; i < s->nparams; i++) {
        int a = m->address[i], n = m->nibbles[i] == 1 ? 1 : 2, inside = a < 0;
        if (m->follow[i] == R_FOLLOW_INDIRECT && !ind) { *error = g_strdup_printf("%s: %s follows \"indirect\", which is missing", file, s->param[i].label); return 0; }
        for (int r = 0; r < m->nregions && !inside; r++)
            inside = (m->region[r][2] == R_FOLLOW_INDIRECT) == (m->follow[i] == R_FOLLOW_INDIRECT) &&
                     a >= m->region[r][0] && a + n <= m->region[r][0] + m->region[r][1];
        if (!m->nregions) inside = a >= m->edit_address && a + n <= m->edit_address + m->edit_size;
        if (!inside) {
            *error = g_strdup_printf("%s: %s is outside the edit area", file, s->param[i].label);
            return 0;
        }
    }
    return 1;
}

/* the file at path into l: its own entries first, then those of its includes (so its own win) */
static int read_file(struct vs_look *l, const char *path, int depth, char **error)
{
    struct data *d = l->data;
    JsonParser *p = json_parser_new_immutable();
    GError *e = 0;
    if (!json_parser_load_from_mapped_file(p, path, &e)) {
        *error = g_strdup_printf("%s", e->message);
        g_error_free(e);
        g_object_unref(p);
        return 0;
    }
    g_ptr_array_add(d->parsers, p);
    JsonNode *root = json_parser_get_root(p);
    if (!root || !JSON_NODE_HOLDS_OBJECT(root)) { *error = g_strdup_printf("%s: not a JSON object", path); return 0; }
    JsonObject *o = json_node_get_object(root);
    if (json_object_get_int_member_with_default(o, "format", 0) != 1) {
        *error = g_strdup_printf("%s: \"format\" must be 1", path);
        return 0;
    }
    if (depth == 0) {                       /* what only the synth's own file says */
        l->synth = str_member(o, "synth");
        l->driver = str_member(o, "driver");
        JsonObject *m = object_member(o, "match");
        l->match = m ? str_member(m, l->driver ? l->driver : "vsr") : 0;
        if (!l->driver) l->driver = "vsr";
        if (!l->synth) l->synth = l->match;
        if (!l->synth) { *error = g_strdup_printf("%s: no \"synth\" name", path); return 0; }
        if (!l->match) l->match = l->synth;
        JsonObject *probe = object_member(o, "probe"), *roland = object_member(o, "roland");
        if (probe && !read_probe(l, probe, path, error)) return 0;
        if (roland && !read_roland(l, roland, path, error)) return 0;
        if (!strcmp(l->driver, "files") && !l->has_probe) {
            *error = g_strdup_printf("%s: driver \"files\" needs \"probe\"", path);
            return 0;
        }
        if (!strcmp(l->driver, "roland") && (!l->has_probe || !l->map)) {
            *error = g_strdup_printf("%s: driver \"roland\" needs \"probe\" and \"roland\"", path);
            return 0;
        }
        if (l->map) g_strlcpy(l->map->synth.name, l->synth, sizeof l->map->synth.name);
        const char *accent = str_member(o, "accent");
        if (accent) l->accent = accent;
        JsonArray *tabs = array_member(o, "tabs");
        for (guint i = 0; tabs && i < json_array_get_length(tabs) && i < VS_MAX_TABS; i++) l->tabs[i] = array_str(tabs, i);
        JsonObject *opt = object_member(o, "options");
        if (opt) {
            l->once = json_object_get_boolean_member_with_default(opt, "once", FALSE);
            l->no_sound_files = json_object_get_boolean_member_with_default(opt, "no_sound_files", FALSE);
            l->patch_bank = (int)CLAMP(json_object_get_int_member_with_default(opt, "patch_bank", 0), 0, 126);
            l->card_only = json_object_get_boolean_member_with_default(opt, "card_only", FALSE);
            l->no_defaults = json_object_get_boolean_member_with_default(opt, "no_defaults", FALSE);
            l->user_slots = (int)CLAMP(json_object_get_int_member_with_default(opt, "user_slots", 0), 0, 128);
            l->lcd_number_name = json_object_get_boolean_member_with_default(opt, "lcd_number_name", FALSE);
            l->lcd_play = json_object_get_boolean_member_with_default(opt, "lcd_play", FALSE);
            l->sample_import = json_object_get_boolean_member_with_default(opt, "sample_import", FALSE);
            if (l->map) l->map->remote_panel = json_object_get_boolean_member_with_default(opt, "remote_panel", FALSE);
            l->screen = json_object_get_boolean_member_with_default(opt, "screen", FALSE);
            JsonArray *wv = array_member(opt, "waves");          /* the CCs that choose a wave */
            for (guint i = 0; wv && i < json_array_get_length(wv) && l->nwave_cc < 8; i++)
                l->wave_cc[l->nwave_cc++] = (int)json_array_get_int_element(wv, i);
            JsonObject *vec = object_member(opt, "vector");      /* {"x": cc, "y": cc, "corners": [4 names]} */
            JsonArray *vc = vec ? array_member(vec, "corners") : 0;
            int square = vec && json_object_get_boolean_member_with_default(vec, "square", FALSE);
            if (vec && (!json_object_has_member(vec, "x") || !json_object_has_member(vec, "y")
                        || (!square && (!vc || json_array_get_length(vc) != 4)))) {
                *error = g_strdup_printf("%s: \"vector\" needs \"x\", \"y\" and four \"corners\" (or \"square\")", path);
                return 0;
            }
            if (vec) {
                l->vector_x = (int)json_object_get_int_member(vec, "x");
                l->vector_y = (int)json_object_get_int_member(vec, "y");
                l->vector_square = square;
                for (int i = 0; i < 4; i++) l->vector_corners[i] = vc && (guint)i < json_array_get_length(vc) ? array_str(vc, (guint)i) : "";
            }
            JsonObject *lt = object_member(opt, "lcd_type");     /* {"page", "label", "names": [...]} */
            JsonArray *ln = lt ? array_member(lt, "names") : 0;
            if (lt && (!str_member(lt, "page") || !str_member(lt, "label") || !ln)) {
                *error = g_strdup_printf("%s: \"lcd_type\" needs \"page\", \"label\" and \"names\"", path);
                return 0;
            }
            if (lt) {
                l->lcd_page = str_member(lt, "page");
                l->lcd_label = str_member(lt, "label");
                l->nlcd_names = MIN((int)json_array_get_length(ln), (int)G_N_ELEMENTS(l->lcd_names));
                for (int i = 0; i < l->nlcd_names; i++) l->lcd_names[i] = array_str(ln, (guint)i);
            }
        }
    }
    JsonArray *a;
    JsonObject *m;
    if ((a = array_member(o, "sections")) && !read_sections(l, a, path, error)) return 0;
    if ((m = object_member(o, "labels")) && !read_labels(l, m, path, error)) return 0;
    if ((a = array_member(o, "page_labels")) && !read_page_labels(l, a, path, error)) return 0;
    if ((m = object_member(o, "choices")) && !read_choices(l, m, path, error)) return 0;
    if ((a = array_member(o, "live_labels")) && !read_live(l, a, path, error)) return 0;
    if ((a = array_member(o, "effects")) && !read_effects(l, a, path, error)) return 0;
    JsonArray *inc = array_member(o, "include");
    for (guint i = 0; inc && i < json_array_get_length(inc); i++) {
        const char *name = array_str(inc, i);
        if (!name) continue;
        if (depth >= MAX_INCLUDE_DEPTH) { *error = g_strdup_printf("%s: includes nested too deep", path); return 0; }
        char *dir = g_path_get_dirname(path), *sub = g_build_filename(dir, name, NULL);
        int ok = read_file(l, sub, depth + 1, error);
        g_free(dir);
        g_free(sub);
        if (!ok) return 0;
    }
    return 1;
}

static struct vs_look *look_new(void)
{
    struct vs_look *l = g_new0(struct vs_look, 1);
    struct data *d = g_new0(struct data, 1);
    d->parsers = g_ptr_array_new_with_free_func(g_object_unref);
    l->data = d;
    l->accent = DEFAULT_ACCENT;
    l->driver = "vsr";
    return l;
}

struct vs_look *vs_look_load(const char *path, char **error)
{
    struct vs_look *l = look_new();
    *error = 0;
    if (!read_file(l, path, 0, error)) {
        vs_look_free(l);
        return 0;
    }
    l->file = g_strdup(path);
    return l;
}

struct vs_look *vs_look_find(const char *const *dirs, const char *driver, const char *match)
{
    for (; *dirs; dirs++) {
        GDir *dir = g_dir_open(*dirs, 0, 0);
        if (!dir) continue;
        GPtrArray *names = g_ptr_array_new_with_free_func(g_free);
        const char *n;
        while ((n = g_dir_read_name(dir)))
            if (g_str_has_suffix(n, ".json")) g_ptr_array_add(names, g_strdup(n));
        g_dir_close(dir);
        g_ptr_array_sort_values(names, (GCompareFunc)strcmp);      /* the same file wins every time */
        struct vs_look *found = 0;
        for (guint i = 0; !found && i < names->len; i++) {
            char *path = g_build_filename(*dirs, names->pdata[i], NULL), *error;
            /* shared parts (mfx.json) have no "synth" or "match": quick test before reading the includes */
            JsonParser *p = json_parser_new_immutable();
            if (json_parser_load_from_mapped_file(p, path, 0) && JSON_NODE_HOLDS_OBJECT(json_parser_get_root(p))) {
                JsonObject *o = json_node_get_object(json_parser_get_root(p));
                JsonObject *m = object_member(o, "match");
                const char *drv = str_member(o, "driver"), *what = m ? str_member(m, driver) : 0;
                if (!what) what = str_member(o, "synth");
                if (!strcmp(drv ? drv : "vsr", driver) && what && !strcmp(what, match)) {
                    found = vs_look_load(path, &error);
                    if (!found) { g_printerr("%s\n", error); g_free(error); }
                }
            }
            g_object_unref(p);
            g_free(path);
        }
        g_ptr_array_free(names, TRUE);
        if (found) return found;
    }
    return 0;
}

struct vs_look *vs_look_auto(const char *synth)
{
    struct vs_look *l = look_new();
    l->synth = l->match = g_intern_string(synth);
    return l;
}

void vs_look_free(struct vs_look *l)
{
    if (!l) return;
    for (int i = 0; i < l->nchoices; i++) g_free(l->choices[i].name);
    for (int i = 0; i < l->nlive; i++) g_free(l->live[i].name);
    for (int i = 0; i < l->nfx; i++) {
        for (int t = 0; t < l->fx[i].ntypes; t++) {
            g_free(l->fx[i].types[t].name);
            g_free(l->fx[i].types[t].max);
            g_free(l->fx[i].types[t].def);
        }
        g_free(l->fx[i].types);
    }
    g_free(l->sections);
    g_free(l->labels);
    g_free(l->page_labels);
    g_free(l->choices);
    g_free(l->live);
    g_free((char *)l->file);
    g_free(l->map);
    struct data *d = l->data;
    g_ptr_array_free(d->parsers, TRUE);
    g_free(d);
    g_free(l);
}

const struct vs_fx_group *vs_look_fx(const struct vs_look *l, int cc, int *index)
{
    for (int i = 0; i < l->nfx; i++) {
        const struct vs_fx_group *g = &l->fx[i];
        if (cc == g->type) { *index = -1; return g; }
        if (cc >= g->first && cc < g->first + VSR_FX_SLOTS_MAX) { *index = cc - g->first; return g; }
    }
    return 0;
}

const char *vs_look_label(const struct vs_look *l, int cc)
{
    for (int i = 0; i < l->nlabels; i++)
        if (l->labels[i].cc == cc) return l->labels[i].text;
    return 0;
}

const char *vs_look_page_label(const struct vs_look *l, const char *page, const char *label)
{
    for (int i = 0; i < l->npage_labels; i++) {
        const struct vs_page_label *p = &l->page_labels[i];
        if (!strcmp(p->label, label) && (!p->page || !strcmp(p->page, page))) return p->text;
    }
    return 0;
}

const char *vs_look_choice(const struct vs_look *l, int cc, int index)
{
    for (int i = 0; i < l->nchoices; i++)
        if (l->choices[i].cc == cc) return index >= 0 && index < l->choices[i].n ? l->choices[i].name[index] : 0;
    return 0;
}

const char *vs_look_live(const struct vs_look *l, int cc, int (*value)(int cc, void *user), void *user)
{
    for (int i = 0; i < l->nlive; i++) {
        const struct vs_live *v = &l->live[i];
        for (int k = 0; k < v->nccs; k++) {
            if (v->cc[k] != cc) continue;
            int t = value(v->follows, user);
            const char *name = t >= 0 && t < v->nvalues ? v->name[t * v->nccs + k] : 0;
            return name ? name : v->def[k];
        }
    }
    return 0;
}

int vs_look_probes(const char *const *dirs, struct vs_probe *out, char **file, int max)
{
    int n = 0;
    const char *seen[VS_MAX_PROBES];
    GPtrArray *keep = g_ptr_array_new_with_free_func(g_free);
    for (; *dirs && n < max; dirs++) {
        GDir *dir = g_dir_open(*dirs, 0, 0);
        if (!dir) continue;
        GPtrArray *names = g_ptr_array_new_with_free_func(g_free);
        const char *name;
        while ((name = g_dir_read_name(dir)))
            if (g_str_has_suffix(name, ".json")) g_ptr_array_add(names, g_strdup(name));
        g_dir_close(dir);
        g_ptr_array_sort_values(names, (GCompareFunc)strcmp);
        for (guint i = 0; i < names->len && n < max; i++) {
            char *path = g_build_filename(*dirs, names->pdata[i], NULL), *error = 0;
            JsonParser *p = json_parser_new_immutable();
            int roland = 0;
            if (json_parser_load_from_mapped_file(p, path, 0) && JSON_NODE_HOLDS_OBJECT(json_parser_get_root(p)))
            {
                const char *d = str_member(json_node_get_object(json_parser_get_root(p)), "driver");
                roland = !g_strcmp0(d, "roland") || !g_strcmp0(d, "files");     /* both found by a probe */
            }
            g_object_unref(p);
            struct vs_look *l = roland ? vs_look_load(path, &error) : 0;
            if (error) { g_printerr("%s\n", error); g_free(error); }
            int dup = 0;
            for (int k = 0; l && k < n; k++) dup |= !strcmp(seen[k], l->match);
            if (l && !dup && n < VS_MAX_PROBES) {
                out[n] = l->probe;
                file[n] = g_strdup(path);
                char *m = g_strdup(l->match);
                g_ptr_array_add(keep, m);
                seen[n++] = m;
            }
            vs_look_free(l);
            g_free(path);
        }
        g_ptr_array_free(names, TRUE);
    }
    g_ptr_array_free(keep, TRUE);
    return n;
}
