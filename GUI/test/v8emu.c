/* VariOS-8 emulator for tests (v8emu.h) */
#include <stdio.h>
#include <string.h>
#include "v8emu.h"

static const int block_size[3] = { 0x26, 0x50, 0x64 };
static const int block_303[9] = { 0x18, 0x30, 0x08, 0x50, 0x50, 0x50, 0x50, 0x50, 0x50 };

static int nblocks(const struct v8 *u) { return u->tb303 ? 9 : 3; }
int v8_block_size(const struct v8 *u, int b) { return b >= 0 && b < nblocks(u) ? (u->tb303 ? block_303 : block_size)[b] : 0; }

void v8_set_name(uint8_t *patch, const char *name)
{
    int end = 0;
    for (int i = 0; i < 12; i++) {
        if (!name[i]) end = 1;
        patch[i] = end ? ' ' : (uint8_t)name[i];
    }
}

void v8_get_name(const uint8_t *patch, char *out)
{
    memcpy(out, patch, 12);
    int n = 12;
    while (n && out[n - 1] == ' ') n--;
    out[n] = 0;
}

static void fill(struct v8 *u)
{
    u->setup[0] = 87;
    u->msb = 87;
    for (int p = 0; p < V8_USER; p++) {
        char name[16];
        snprintf(name, sizeof name, "Patch %03d", p + 1);
        for (int b = 0; b < nblocks(u); b++)
            for (int i = 0; i < v8_block_size(u, b); i++) u->user[p][b * 128 + i] = (uint8_t)((p + b * 7 + i) & 127);
        v8_set_name(u->user[p], name);
        if (u->tb303) {                                 /* patterns as the unit has them */
            for (int b = 3; b < 9; b++)
                for (int i = 0; i < 16; i++) {
                    uint8_t *x = u->user[p] + b * 128;
                    x[i] = (uint8_t)((p + b + i) % 13); x[16 + i] = i % 5 == 0; x[32 + i] = (uint8_t)(i % 3);
                    x[48 + i] = i % 4 == 0; x[64 + i] = i % 7 == 6;
                }
            u->user[p][0x0D] = 7; u->user[p][0x0E] = 8;     /* tempo 120 */
            continue;
        }
        u->user[p][0x0D] = p & 1;                       /* solo */
        u->user[p][256 + 0x03] = 64;                    /* OSC 1 coarse 0 */
    }
    memcpy(u->temp, u->user[0], V8_PATCH);
}

void v8_init(struct v8 *u) { memset(u, 0, sizeof *u); fill(u); }
void v8_init_303(struct v8 *u) { memset(u, 0, sizeof *u); u->tb303 = 1; fill(u); }

/* where an address is: the bytes and how many are left in its block, or 0 */
static uint8_t *locate(struct v8 *u, int a0, int a1, int a2, int a3, int *left)
{
    if (a0 == 0x01 && a1 == 0 && a2 == 0 && a3 < 9) { *left = 9 - a3; return u->setup + a3; }
    uint8_t *patch = a0 == 0x10 && a1 == 0 ? u->temp : a0 == 0x20 ? u->user[a1] : 0;
    int b = a2 - (u->tb303 ? 0x10 : 0);                 /* the 303's blocks start at 00 10 00 */
    if (!patch || b < 0 || b >= nblocks(u) || a3 >= v8_block_size(u, b)) return 0;
    *left = v8_block_size(u, b) - a3;
    return patch + b * 128 + a3;
}

void v8_midi(struct v8 *u, const uint8_t *m, int n, void (*out)(void *user, const uint8_t *m, int n), void *user)
{
    if (u->silent || n < 1) return;
    if ((m[0] & 0xF0) == 0xB0 && n >= 3 && (m[0] & 15) == 0) {
        if (m[1] == 0) u->msb = m[2];
        if (m[1] == 32) u->lsb = m[2];
        return;
    }
    if ((m[0] & 0xF0) == 0xC0 && n >= 2 && (m[0] & 15) == 0) {
        if (u->msb != 87 || u->lsb != 0) return;
        u->setup[2] = m[1];
        memcpy(u->temp, u->user[m[1]], V8_PATCH);
        return;
    }
    if (n < 12 || m[0] != 0xF0 || m[1] != 0x41 || m[3] != 0x00 || m[4] != 0x6D || m[n - 1] != 0xF7) return;
    int sum = 0;
    for (int i = 6; i < n - 1; i++) sum += m[i];
    if (sum & 127) return;
    int left;
    uint8_t *at = locate(u, m[6], m[7], m[8], m[9], &left);
    if (!at) return;
    if (m[5] == 0x12) {                             /* DT1 */
        int len = n - 12;
        for (int i = 0; i < len && i < left; i++) at[i] = m[10 + i];
        u->writes += len;
        return;
    }
    if (m[5] != 0x11 || n != 16) return;            /* RQ1 */
    u->requests++;
    int size = m[10] << 21 | m[11] << 14 | m[12] << 7 | m[13];
    if (size > left) size = left;
    uint8_t r[16 + 128];
    int k = 0;
    r[k++] = 0xF0; r[k++] = 0x41; r[k++] = 0x10; r[k++] = 0x00; r[k++] = 0x6D; r[k++] = 0x12;
    for (int i = 6; i < 10; i++) r[k++] = m[i];
    memcpy(r + k, at, (size_t)size);
    k += size;
    sum = 0;
    for (int i = 6; i < k; i++) sum += r[i];
    r[k++] = (uint8_t)(-sum & 127);
    r[k++] = 0xF7;
    out(user, r, k);
}
