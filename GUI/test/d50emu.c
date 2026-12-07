/* See d50emu.h */
#include <stdio.h>
#include <string.h>
#include "d50emu.h"

static const char charset[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz1234567890-";

void d50_set_name(uint8_t *p, int len, const char *name)
{
    int end = 0;
    for (int i = 0; i < len; i++) {
        if (!end && !name[i]) end = 1;
        const char *at = end ? 0 : strchr(charset, name[i]);
        p[i] = at ? (uint8_t)(at - charset) : 0;
    }
}

void d50_get_name(const uint8_t *p, int len, char *out)
{
    for (int i = 0; i < len; i++) out[i] = p[i] < 64 ? charset[p[i]] : '?';
    while (len && out[len - 1] == ' ') len--;
    out[len] = 0;
}

void d50_init(struct d50 *d)
{
    memset(d, 0, sizeof *d);
    for (int b = 0; b < D50_BANKS; b++)
        for (int s = 0; s < D50_SLOTS; s++) {
            uint8_t *p = d->bank[b][s];
            char name[24];
            snprintf(name, sizeof name, "%s%d Patch %d%d", b < 8 ? "Int" : "Pre", b < 8 ? b + 1 : b - 7, s / 8 + 1, s % 8 + 1);
            d50_set_name(p + 0x180, 18, name);
            p[0x180 + 0x20] = (uint8_t)(50 + s % 50);       /* Total Volume */
            p[0x180 + 0x12] = (uint8_t)(s % 9);             /* Key Mode */
            p[0x0D] = (uint8_t)(s + b);                     /* Upper Partial-1 Cutoff */
            d50_set_name(p + 0x40 * 2, 10, "Upper Tone");
        }
    memcpy(d->edit, d->bank[0][0], D50_PATCH);
}

/* the byte at a 7-bit packed address, or 0 if there is none */
static uint8_t *at(struct d50 *d, int addr)
{
    if (addr >= 0 && addr < D50_PATCH) return &d->edit[addr];
    int w = addr - D50_WORK;
    if (w >= 0 && w < D50_SLOTS * D50_PATCH) return &d->bank[d->current][w / D50_PATCH][w % D50_PATCH];
    return 0;
}

static void dt1(struct d50 *d, int addr, const uint8_t *data, int n, void (*out)(void *, const uint8_t *, int), void *user)
{
    uint8_t m[8 + 256 + 2];
    int k = 0, sum = 0;
    m[k++] = 0xF0; m[k++] = 0x41; m[k++] = (uint8_t)d->device; m[k++] = 0x14; m[k++] = 0x12;
    m[k++] = (uint8_t)(addr >> 14 & 127); m[k++] = (uint8_t)(addr >> 7 & 127); m[k++] = (uint8_t)(addr & 127);
    memcpy(m + k, data, (size_t)n);
    k += n;
    for (int i = 5; i < k; i++) sum += m[i];
    m[k++] = (uint8_t)(-sum & 127);
    m[k++] = 0xF7;
    out(user, m, k);
}

void d50_midi(struct d50 *d, const uint8_t *m, int n, void (*out)(void *, const uint8_t *, int), void *user)
{
    if (d->silent || n < 2) return;
    int status = m[0] & 0xF0, ch = m[0] & 15;
    if (status == 0xB0 && ch == d->device && n >= 3) {
        if (m[1] == 32) d->lsb = m[2];
        return;
    }
    if (status == 0xC0 && ch == d->device) {
        if (d->lsb < D50_BANKS) d->current = d->lsb;
        if (m[1] < D50_SLOTS) memcpy(d->edit, d->bank[d->current][m[1]], D50_PATCH);
        return;
    }
    if (m[0] != 0xF0 || n < 10 || m[1] != 0x41 || m[2] != d->device || m[3] != 0x14 || m[n - 1] != 0xF7) return;
    int sum = 0;
    for (int i = 5; i < n - 1; i++) sum += m[i];
    if (sum & 127) return;
    int addr = m[5] << 14 | m[6] << 7 | m[7];
    if (m[4] == 0x11 && n == 13) {                          /* RQ1: answered in DT1s of at most 256 bytes */
        d->requests++;
        int size = m[8] << 14 | m[9] << 7 | m[10];
        uint8_t buf[256];
        for (int done = 0; done < size;) {
            int k = size - done < 256 ? size - done : 256;
            for (int i = 0; i < k; i++) { uint8_t *b = at(d, addr + done + i); buf[i] = b ? *b : 0; }
            dt1(d, addr + done, buf, k, out, user);
            done += k;
        }
    } else if (m[4] == 0x12) {                              /* DT1 */
        d->writes++;
        for (int i = 8; i < n - 2; i++) { uint8_t *b = at(d, addr + i - 8); if (b) *b = m[i]; }
    }
}
