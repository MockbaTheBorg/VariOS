#include <stdio.h>
#include <string.h>
#include "vc2emu.h"

static const int ranges[][2] = { { 0, 2 * 128 + 0x4B }, { 3 * 128, 0x43 }, { 4 * 128, 0x0F }, { 5 * 128, 0x0E } };

int vc2_exists(int off)
{
    for (unsigned i = 0; i < sizeof ranges / sizeof ranges[0]; i++)
        if (off >= ranges[i][0] && off < ranges[i][0] + ranges[i][1]) return 1;
    return 0;
}

void vc2_set_name(uint8_t *p, const char *name)
{
    int end = 0;
    for (int i = 0; i < 12; i++) {
        if (!end && !name[i]) end = 1;
        p[1 + i] = (uint8_t)(end ? ' ' : name[i]);
    }
}

void vc2_get_name(const uint8_t *p, char *out)
{
    memcpy(out, p + 1, 12);
    int n = 12;
    while (n && out[n - 1] == ' ') n--;
    out[n] = 0;
}

static void make_patch(uint8_t *p, const char *name, int seed)
{
    for (int i = 0; i < VC2_PATCH; i++) p[i] = vc2_exists(i) ? (uint8_t)((i * 7 + seed) & 63) : 0;
    p[0] = (uint8_t)(seed % 12);                /* algorithm */
    p[3 * 128 + 0x38] = (uint8_t)(100 + seed % 20);     /* carrier TVA level */
    p[3 * 128 + 0x0F] = 64;                     /* OSC1 octave 0 */
    p[3 * 128 + 0x3E] = 64;                     /* pan centre */
    vc2_set_name(p, name);
}

void vc2_init(struct vc2 *u)
{
    memset(u, 0, sizeof *u);
    char name[16];
    for (int i = 0; i < VC2_USER; i++) {
        snprintf(name, sizeof name, "User %d", i + 1);
        make_patch(u->user[i], name, i);
    }
    for (int i = 0; i < VC2_PRESET; i++) {
        snprintf(name, sizeof name, "Preset %d", i + 1);
        make_patch(u->preset[i], name, 1000 + i);
    }
    u->setup[0] = 87; u->setup[1] = 1; u->setup[2] = 0;     /* U001 */
    memcpy(u->temp, u->user[0], VC2_PATCH);
    u->msb = 87; u->lsb = 1;
}

/* the byte at a packed address, 0 = none */
static uint8_t *at(struct vc2 *u, int a)
{
    int top = a >> 21, rest = a & ((1 << 21) - 1);
    if (a >= (1 << 21) && a < (1 << 21) + 3) return &u->setup[a - (1 << 21)];
    if (top == 0x10 && rest < VC2_PATCH && vc2_exists(rest)) return &u->temp[rest];
    if (top >= 0x20 && top <= 0x23) {
        int patch = (top - 0x20) * 128 + (rest >> 14), off = rest & 16383;
        if (patch < VC2_USER && off < VC2_PATCH && vc2_exists(off)) return &u->user[patch][off];
    }
    return 0;
}

static void dt1(int a, const uint8_t *d, int n, void (*out)(void *, const uint8_t *, int), void *user)
{
    uint8_t m[300];
    int k = 0, sum = 0;
    m[k++] = 0xF0; m[k++] = 0x41; m[k++] = 0x10; m[k++] = 0; m[k++] = 0; m[k++] = 0x0D; m[k++] = 0x12;
    for (int i = 3; i >= 0; i--) m[k++] = (uint8_t)(a >> (7 * i) & 127);
    memcpy(m + k, d, (size_t)n);
    k += n;
    for (int i = 7; i < k; i++) sum += m[i];
    m[k++] = (uint8_t)(-sum & 127);
    m[k++] = 0xF7;
    out(user, m, k);
}

static void program(struct vc2 *u, int pc)
{
    if (u->msb != 87) return;
    const uint8_t *p = 0;
    if (u->lsb == 0 && pc < VC2_PRESET) p = u->preset[pc];
    else if (u->lsb >= 1 && u->lsb <= 4 && (u->lsb - 1) * 128 + pc < VC2_USER) p = u->user[(u->lsb - 1) * 128 + pc];
    if (!p) return;                             /* no such patch: the unit stays */
    memcpy(u->temp, p, VC2_PATCH);
    u->setup[0] = (uint8_t)u->msb; u->setup[1] = (uint8_t)u->lsb; u->setup[2] = (uint8_t)pc;
}

void vc2_midi(struct vc2 *u, const uint8_t *m, int n, void (*out)(void *, const uint8_t *, int), void *user)
{
    if (u->silent) return;
    if (n == 3 && m[0] == 0xB0 && m[1] == 0) { u->msb = m[2]; return; }
    if (n == 3 && m[0] == 0xB0 && m[1] == 32) { u->lsb = m[2]; return; }
    if (n == 2 && m[0] == 0xC0) { program(u, m[1]); return; }
    if (n < 14 || m[0] != 0xF0 || m[1] != 0x41 || (m[2] != 0x10 && m[2] != 0x7F) || m[3] || m[4] || m[5] != 0x0D ||
        m[n - 1] != 0xF7)
        return;
    int sum = 0;
    for (int i = 7; i < n - 1; i++) sum += m[i];
    if (sum & 127) return;
    int a = m[7] << 21 | m[8] << 14 | m[9] << 7 | m[10];
    if (m[6] == 0x12) {
        for (int i = 11; i < n - 2; i++) {
            uint8_t *b = at(u, a + i - 11);
            if (b) { *b = m[i]; u->writes++; }
        }
        return;
    }
    if (m[6] != 0x11) return;
    int size = m[11] << 21 | m[12] << 14 | m[13] << 7 | m[14];
    uint8_t d[256];
    int start = -1, k = 0;
    for (int x = a; x <= a + size; x++) {               /* runs of existing addresses, 256 bytes at most */
        uint8_t *b = x < a + size ? at(u, x) : 0;
        if (b && k == 256) { dt1(start, d, k, out, user); k = 0; start = -1; }
        if (b) { if (start < 0) start = x; d[k++] = *b; continue; }
        if (k) dt1(start, d, k, out, user);
        k = 0; start = -1;
    }
}
