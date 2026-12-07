/* Roland OS 1.07 with a remote front panel: the PC program (gui/) sees the unit's LCD and LEDs and works its keys, VALUE and
 * knobs C1-C3 over USB MIDI, with the protocol of our own synths (bare/sdk/remote_proto.h), commands LCD and PANEL only.
 * Nothing else of OS 1.07 changes. build.py patches these entries into re/os107.bin (README.md):
 *   remote_usb0   USB driver task, handler of cable 0 packets: our SysEx (F0 7D 57 ..) is taken, the rest goes to the OS
 *   remote_wait   panel task, its wait for events: panel packets from the PC are handed to the OS's dispatcher there,
 *                 as the H8's own packets are
 *   remote_h8tx   the H8 packet sender: LED packets "97 row column value" are noted
 *   remote_lcd    LCD packet sender (code entry): the HD44780's display and character memory are followed
 * Integer code only: it runs in the OS's tasks, on their stacks (small: keep frames small). */
#include <stdint.h>
#include "../../SDK/api/remote_proto.h"

#define OS_USB0      ((void (*)(const uint32_t *))0x8C098700u)        /* the OS's handler of cable 0 packets */
#define OS_WAIT      ((uint32_t (*)(uint32_t))0x8C0406E6u)            /* wait for any of the event bits, returns them */
#define OS_DISPATCH  ((void (*)(const uint32_t *))0x8C0C43E0u)        /* panel task: one H8 packet to the user interface */
#define OS_POST      ((void (*)(uint32_t, uint32_t))0x8C040864u)      /* post event bits to a task (its TCB) */
#define OS_H8TX      ((void (*)(uint32_t, uint32_t))0x8C02FE80u)      /* queue a 4-byte packet for the H8 */
#define OS_USBTX     ((int (*)(const uint32_t *))0x8C031320u)         /* queue a USB-MIDI packet; 0 = ring full */
#define OS_RUNNING   (*(volatile uint32_t *)0x8CF9618Cu)               /* TCB of the running task */
#define EV_REMOTE    0x40u                                            /* panel task: packets from the PC are waiting (unused by the OS there) */

/* ---------- LCD: an HD44780 followed through the commands the OS sends ---------- */
static uint8_t ddram[0x80], cgram[64], disp = 0x0C, addr, cgaddr, to_cg;
static int lcd_ready;

extern void remote_lcd_enter(int a, const uint8_t *pkt, int len);
/* the entry of 0x8C0281D0(0, {F7, command, n, n data bytes}, len): every LCD write of the OS goes through it */
void remote_lcd(int a, const uint8_t *pkt, int len)
{
    if (!lcd_ready) { for (int i = 0; i < 0x80; i++) ddram[i] = ' '; lcd_ready = 1; }
    const uint8_t cmd = pkt[1];
    const int n = pkt[2];
    if (cmd & 0x80) { addr = cmd & 0x7F; to_cg = 0; }
    else if (cmd & 0x40) { cgaddr = cmd & 0x3F; to_cg = 1; }
    else if (cmd & 0x08) disp = cmd;
    else if (cmd == 0x01) { for (int i = 0; i < 0x80; i++) ddram[i] = ' '; addr = 0; to_cg = 0; }
    else if ((cmd & 0xFE) == 0x02) { addr = 0; to_cg = 0; }
    for (int i = 0; i < n; i++) {
        if (to_cg) cgram[cgaddr++ & 63] = pkt[3 + i];
        else { ddram[addr & 0x7F] = pkt[3 + i]; addr = addr == 0x27 ? 0x40 : (addr + 1) & 0x7F; }
    }
    remote_lcd_enter(a, pkt, len);
}

/* ---------- LEDs ---------- */
static volatile uint8_t led[2][3];             /* row 0 PC, MIDI, MENU; row 1 USB, TEMPO (as on the unit) */

void remote_h8tx(uint32_t ring, uint32_t packet)
{
    if ((packet & 0xFF) == 0x97) {
        const unsigned r = packet >> 8 & 0xFF, c = packet >> 16 & 0xFF;
        if (r < 2 && c < 3) led[r][c] = (uint8_t)(packet >> 24);
    }
    OS_H8TX(ring, packet);
}

/* ---------- panel packets from the PC, handed over in the panel task ---------- */
#define QUEUE 64
static volatile uint32_t queue[QUEUE], q_in, q_out, panel_tcb;

uint32_t remote_wait(uint32_t mask)
{
    panel_tcb = OS_RUNNING;
    const uint32_t f = OS_WAIT(mask);
    while (q_out != q_in) {
        const uint32_t p = queue[q_out % QUEUE];
        OS_DISPATCH(&p);
        q_out++;
    }
    return f & ~EV_REMOTE;
}

static void panel(uint32_t packet)
{
    if (q_in - q_out < QUEUE) { queue[q_in % QUEUE] = packet; q_in++; }
}

/* ---------- the protocol ---------- */
static uint8_t in[VSR_MAX_REQUEST + 4], out[160];
static unsigned in_len, out_len;
static int ours, last_seq = -1;

static void put(unsigned v) { if (out_len < sizeof out) out[out_len++] = (uint8_t)(v & 0x7F); }

static void reply(void)
{
    for (unsigned i = 0; i < out_len; i += 3) {
        const unsigned left = out_len - i, n = left > 3 ? 3 : left;
        uint32_t p = left > 3 ? 4 : left == 3 ? 7 : left == 2 ? 6 : 5;
        for (unsigned k = 0; k < n; k++) p |= (uint32_t)out[i + k] << (8 * (k + 1));
        for (uint32_t spin = 0; spin < 4000000 && !OS_USBTX(&p); spin++) {}
    }
}

static void request(void)
{
    if (in_len < 6 || in[in_len - 1] != 0xF7) return;
    const unsigned cmd = in[3], seq = in[4], n = in_len - 6;
    const uint8_t *a = in + 5;
    out_len = 0;
    out[out_len++] = 0xF0; out[out_len++] = VSR_ID0; out[out_len++] = VSR_ID1;
    out[out_len++] = (uint8_t)(cmd | VSR_REPLY); out[out_len++] = (uint8_t)seq;
    if (cmd == VSR_LCD && n == 0) {
        int mode = !(disp & 4) ? VSR_CURSOR_OFF : disp & 1 ? VSR_CURSOR_BLINK : disp & 2 ? VSR_CURSOR_LINE : VSR_CURSOR_OFF;
        const unsigned row = addr >= 0x40, col = addr & 0x3F;
        if (col >= 16) mode = VSR_CURSOR_OFF;
        put((unsigned)mode); put(col < 16 ? col : 0); put(row);
        for (unsigned r = 0; r < 2; r++)
            for (unsigned c = 0; c < 16; c++) put(lcd_ready ? ddram[r * 0x40 + c] : ' ');
        for (unsigned i = 0; i < 64; i++) put(cgram[i] & 31);
        /* version 6: the LEDs in the order MIDI, TEMPO, PC, USB, MENU (0 off, 1 on, 2 / 3 blinking) */
        put(led[0][1]); put(led[1][1]); put(led[0][0]); put(led[1][0]); put(led[0][2]);
    } else if (cmd == VSR_PANEL && !(n & 1) && n <= 2 * VSR_MAX_PANEL) {
        if ((int)seq != last_seq) {
            last_seq = (int)seq;
            for (unsigned i = 0; i < n; i += 2) {
                const unsigned kind = a[i], arg = a[i + 1];
                if (kind == VSR_PANEL_PRESS || kind == VSR_PANEL_RELEASE)
                    panel((kind == VSR_PANEL_PRESS ? 0x91u : 0x90u) | (arg >> 4) << 8 | (arg & 15) << 16);
                else if (kind >= VSR_PANEL_KNOB && kind < VSR_PANEL_KNOB + 3) {
                    const unsigned v = arg > 127 ? 127 : arg;       /* 0..127, as the unit's H8 sends its knobs (in a 10-bit field) */
                    panel(0x94u | (kind - VSR_PANEL_KNOB) << 8 | (v & 63) << 16 | (v >> 6 & 15) << 24);
                } else if (kind == VSR_PANEL_TURN) {
                    const int d = arg & 64 ? (int)arg - 128 : (int)arg;
                    if (d) panel(0x95u | ((unsigned)d & 15) << 16 | ((unsigned)d >> 4 & 15) << 24);
                }
            }
            if (panel_tcb) OS_POST(panel_tcb, EV_REMOTE);
        }
    } else {
        return;                                         /* everything else stays unanswered: the PC knows OS 1.07 otherwise */
    }
    out[out_len++] = 0xF7;
    reply();
}

/* USB MIDI cable 0, one 4-byte packet: SysEx that starts F0 7D 57 is ours, everything else is the OS's */
void remote_usb0(const uint32_t *packet)
{
    const uint8_t *p = (const uint8_t *)packet;
    const unsigned cin = p[0] & 0x0F;
    if (cin == 4 && p[1] == 0xF0 && p[2] == VSR_ID0 && p[3] == VSR_ID1) { ours = 1; in_len = 0; }
    if (ours && cin >= 4 && cin <= 7) {
        const unsigned n = cin == 4 || cin == 7 ? 3 : cin == 6 ? 2 : 1;
        for (unsigned i = 0; i < n; i++)
            if (in_len < sizeof in) in[in_len++] = p[1 + i];
        if (cin != 4) { ours = 0; request(); }
        return;
    }
    OS_USB0(packet);
}
