/* USB MIDI through the M38K2: a transcription of Roland's driver in VariOS-8 1.20 (0x8C1C7C00-0x8C1C9AC0, decompile in
 * re/decomp/m38.c, protocol in docs/bare/usb.md). The names in the comments are Roland's function addresses.
 *
 * Transfer layer (0x8C1C8FB0): runs when the ready line (PDTRA bit 11) is low and moves one whole packet per call:
 *   state 0 idle:      status bit 1 = 0: the chip has a packet: read its header, state 2
 *   state 1 sending:   status bit 1 = 0: the chip talks first: read its header, state 3
 *                      status bit 1 = 1: write our data bytes, start the next send (0x8C1C8280)
 *   state 2 receiving: status bit 2 or 3: read the data bytes, start the next send
 *   state 3 both:      status bit 2 or 3: read the data bytes, back to state 1 (our header is still waiting)
 * Sends are chosen by priority: string descriptor reply (channel 0), command (channel 1), MIDI (channel 2).
 * Roland runs the layer in its USB task, woken by the IRL2 interrupt; here the main loop is that task (usbmidi_poll).
 * Roland has no time-outs: a transfer is never abandoned, because the chip would stay in the middle of it. */
#include "hw.h"
#include "usbmidi.h"

#define M_DATA   0xB1000000u
#define M_HEAD   0xB1000001u
#define M_STATUS 0xB1000002u
#define READY()  (!(r16(PDTRA) & 0x0800))       /* PDTRA bit 11 low: the chip wants a transfer */
#define IRL2_OFF()  w16(IPRD, (uint16_t)(r16(IPRD) & 0xFF0Fu))
#define IRL2_ON()   w16(IPRD, (uint16_t)((r16(IPRD) & 0xFF0Fu) | 0x60u))

/* Descriptors as VariOS-8 gives them to the chip (driver mode 0: Roland vendor class MIDI, 3 cables). */
static const uint8_t device[18] = { 0x12, 0x01, 0x10, 0x01, 0xFF, 0x00, 0xFF, 0x08, 0x82, 0x05, 0x2F, 0x00, 0x00, 0x01, 0x01, 0x02, 0x03, 0x01 };
static const uint8_t config[55] = {
    0x09, 0x02, 0x37, 0x00, 0x01, 0x01, 0x00, 0xC0, 0x00,
    0x09, 0x04, 0x00, 0x00, 0x02, 0xFF, 0x03, 0x00, 0x00,
    0x07, 0x05, 0x01, 0x02, 0x40, 0x00, 0x00,
    0x07, 0x05, 0x82, 0x02, 0x40, 0x00, 0x00,
    0x09, 0x04, 0x00, 0x01, 0x02, 0xFF, 0x03, 0x00, 0x00,
    0x07, 0x05, 0x01, 0x02, 0x40, 0x00, 0x00,
    0x07, 0x05, 0x82, 0x03, 0x40, 0x00, 0x01,
};
/* string descriptors (table 0x8C2CCF58: language, "Roland", "VariOS", serial) */
static const uint8_t s_lang[] = { 0x04, 0x03, 0x09, 0x04 };
static const uint8_t s_maker[] = { 0x0E, 0x03, 'R', 0, 'o', 0, 'l', 0, 'a', 0, 'n', 0, 'd', 0 };
static const uint8_t s_product[] = { 0x0E, 0x03, 'V', 0, 'a', 0, 'r', 0, 'i', 0, 'O', 0, 'S', 0 };
static const uint8_t s_serial[] = { 0x10, 0x03, '0', 0, '0', 0, '0', 0, '0', 0, '0', 0, '0', 0, '0', 0 };
static const uint8_t s_none[] = { 0x00, 0x00 };
static const uint8_t *const strings[4] = { s_lang, s_maker, s_product, s_serial };
static const uint8_t hub_id[4] = { 0x82, 0x05, 0x31, 0x00 };    /* hub vendor and product (0x8C2CCF68) */

enum { CH_EVENT = 0, CH_CMD = 1, CH_MIDI = 2, CH_OTHER = 3 };
enum { P_OTHER = 1, P_MIDI = 2, P_CMD = 4, P_STRING = 8 };    /* send requests (0x8CA6AC41) */

static volatile uint32_t state;           /* 0x8CA6AC3C: bit 0 our header is out, bit 1 a packet from the chip is coming */
static volatile uint8_t pending;          /* 0x8CA6AC41 */
static uint8_t rx_channel;                /* 0x8CA6AC40: channel of the packet coming in; 4 = a short status packet on channel 0 */
static uint8_t tx_kind;                   /* 0x8CA6AEB8: what the header announced */
static int task_mode;                     /* 0x8CA6AC2C: 0 = start-up, the interrupt runs the layer; 1 = the main loop does */
static volatile int wake;                 /* the interrupt's event 2 to the task */
static volatile int connected;            /* 0x8C36AE28 */
static char version[33];

static void pace(void) { delay_ns(30); }  /* Roland: sub_8C1C6AF0(0x1E) after every byte */
static void wait_ready(void) { while (!READY()) ; }

/* ---------- MIDI out: ring of 128 packets (0x8CA6AC44), up to 64 bytes a transfer ---------- */
static uint32_t mo_ring[128];
static volatile unsigned mo_head, mo_tail, mo_count;   /* 0x8CA6AE44 head (last written), 0x8CA6AE46 tail (last sent), 0x8CA6AE4C */
static unsigned mo_next_tail, mo_bytes;               /* 0x8CA6AE48, 0x8CA6AE54 */
static int mo_mode;                                   /* 0x8CA6AE58: 0 off, 1 held by the chip, 2 running */
static const uint8_t *mo_ptr;                         /* 0x8CA6AE50 */

static void mo_flush(void)                            /* 0x8C1C7E90 */
{
    mo_tail = mo_head;
    mo_count = 0;
    pending &= (uint8_t)~P_MIDI;
    mo_mode = 0;
}

static unsigned mo_header(void)                       /* 0x8C1C7ED0: length - 1 of the next transfer, 0 = nothing */
{
    if (mo_mode != 2 || !mo_count)
        return 0;
    const unsigned first = (mo_tail + 1) & 127;
    unsigned n = mo_head < first ? 128 - first : mo_head - first + 1;   /* contiguous packets */
    if (n > 16)
        n = 16;
    mo_bytes = n * 4;
    mo_next_tail = (first + n - 1) & 127;
    mo_ptr = (const uint8_t *)&mo_ring[first];
    return mo_bytes - 1;
}

static void mo_write(void)                            /* 0x8C1C7F80 */
{
    for (unsigned i = 0; i < mo_bytes; i++) {
        wait_ready();
        w8(M_DATA, mo_ptr[i]);
        pace();
    }
    mo_tail = mo_next_tail;
    mo_count -= mo_bytes / 4;
}

/* ---------- string descriptor replies (channel 0) ---------- */
static const uint8_t *str_ptr;                        /* 0x8CA6AE60 */
static unsigned str_len;                              /* 0x8CA6AE64 */

static unsigned str_header(void)                      /* 0x8C1C80F0 */
{
    if (!str_ptr)
        return 0;
    if (str_ptr[0]) {
        str_len = str_ptr[0];
        return str_len - 1;
    }
    str_len = 2;
    return 1 | 0x20;
}

static void str_write(void)                           /* 0x8C1C8170 */
{
    for (unsigned i = 0; i < str_len; i++) {
        wait_ready();
        w8(M_DATA, str_ptr[i]);
        pace();
    }
    str_ptr = 0;
    pending &= (uint8_t)~P_STRING;
}

/* ---------- commands to the chip (channel 1): ring of 8 (0x8CA6B7D4), one memory read outstanding at a time ---------- */
static struct { uint8_t len, data[16]; uint8_t *reply; } cmd_q[8];
static volatile unsigned cmd_head, cmd_tail;          /* 0x8CA6B835 (last queued), 0x8CA6B834 (last sent) */
static unsigned cmd_cur;                              /* 0x8CA6B836 */
static volatile int cmd_slot = 2;                     /* 0x8CA6B7C8: 2 = free, 1 = a read waits for its reply */
static uint8_t reply_buf[32];                         /* 0x8CA6B87E: replies land in a static buffer, as Roland's */
static uint8_t *cmd_reply = reply_buf;                /* 0x8CA6B7CC */
static volatile unsigned replies;                     /* 0x8CA6B7D0 */
static unsigned reply_len;

static unsigned cmd_header(void)                      /* 0x8C1C8DF0 */
{
    if (cmd_slot == 2) {
        if (cmd_tail != cmd_head) {
            cmd_cur = (cmd_tail + 1) & 7;
            if (cmd_q[cmd_cur].reply)
                cmd_reply = cmd_q[cmd_cur].reply;
            if (!(cmd_q[cmd_cur].data[0] & 0x80)) {   /* a read: the reply comes on channel 1 */
                cmd_slot = 1;
                return (cmd_q[cmd_cur].len - 1u) | 0x20;
            }
            return cmd_q[cmd_cur].len - 1u;
        }
        pending &= (uint8_t)~P_CMD;
    }
    return 0;
}

static void cmd_write(void)                           /* 0x8C1C8E80 */
{
    for (unsigned i = 0; i < cmd_q[cmd_cur].len; i++) {
        wait_ready();
        w8(M_DATA, cmd_q[cmd_cur].data[i]);
        pace();
    }
    cmd_tail = cmd_cur;
}

/* ---------- the next send (0x8C1C8280): our header goes to +1 now, the data when the chip asks ---------- */
static void next_send(void)
{
    unsigned h;
    if (pending & P_STRING) {
        h = str_header();
        if (h) {
            w8(M_HEAD, (uint8_t)h);
            tx_kind = 0;
            state = 1;
            return;
        }
        pending &= (uint8_t)~P_STRING;
    }
    if (pending & P_CMD) {
        h = cmd_header();
        if (h) {
            w8(M_HEAD, (uint8_t)(h | 0x40));
            tx_kind = 1;
            state = 1;
            return;
        }
    }
    if (pending & P_MIDI) {
        h = mo_header();
        if (h) {
            w8(M_HEAD, (uint8_t)(0x80 | h));
            tx_kind = 2;
            state = 1;
            return;
        }
    }
    pending &= (uint8_t)~P_OTHER;                     /* Roland's fourth kind never has anything to send */
}

static void write_data(void)                          /* the writers 0x8CA6AE78[kind] */
{
    if (tx_kind == 0)
        str_write();
    else if (tx_kind == 1)
        cmd_write();
    else if (tx_kind == 2)
        mo_write();
}

/* ---------- receiving ---------- */
/* channel 0: short status packets (header 0-2) and USB events (0x8C1C8430, 0x8C1C84A0, 0x8C1C85B0) */
static unsigned rx_len;
static uint8_t rx_header;
static struct { uint8_t header, len, data[32]; } ev_q[8];          /* 0x8CA6AF74 */
static volatile unsigned ev_head, ev_tail;                        /* 0x8CA6AFB6, 0x8CA6AFB5 */

/* MIDI in: ring of 512 packets (0x8CA6AFB8) with Roland's flow control at 0x4FC bytes (0x8C1C86F0, 0x8C1C87C0, 0x8C1C8880) */
static uint32_t mi_ring[512];
static volatile unsigned mi_head, mi_tail, mi_bytes;              /* 0x8CA6B7B8, 0x8CA6B7BA, 0x8CA6B7BE */
static int mi_held;                                               /* 0x8C1C89F0: the chip was told to stop sending */
static const uint8_t flow_off[14] = { 0x81, 0x48, 0xA5, 0x18, 0x3C, 0x01, 0x18, 0x3C, 0x00, 0x1A, 0x85, 0x18, 0x68, 0x60 };
static const uint8_t flow_on[14] = { 0x81, 0x48, 0xA5, 0x18, 0x3C, 0x01, 0x18, 0x3C, 0x01, 0x1A, 0x85, 0x18, 0x68, 0x60 };
static void command(const uint8_t *data, unsigned len, uint8_t *reply);

static void rx_head_byte(uint8_t h)                   /* the header handlers 0x8CA6AEBC[channel] */
{
    rx_header = h;
    switch (rx_channel) {
    case CH_EVENT:
        if (h < 3) {
            rx_len = h + 1u;
            rx_channel = 4;                           /* short status: its own reader */
        } else
            rx_len = (h & 0x1Fu) + 1;
        break;
    case CH_CMD:
        rx_len = (h & 0x1Fu) + 1;
        break;
    case CH_MIDI:
        rx_len = (h & 0x3Fu) + 1;
        mi_bytes += rx_len;
        if (mi_bytes >= 0x4FC && !mi_held) {
            mi_held = 1;
            command(flow_off, sizeof flow_off, 0);
        }
        break;
    default:
        rx_len = (h & 0x3Fu) + 1;
        break;
    }
}

/* the first byte is read at once, each further one when the ready line is low (all of Roland's readers) */
static void read_bytes(uint8_t *buf, unsigned len, unsigned keep)
{
    for (unsigned i = 0; i < len; i++) {
        if (i)
            wait_ready();
        const uint8_t v = r8(M_DATA);
        if (i < keep)
            buf[i] = v;
        pace();
    }
}

static void rx_data(void)                             /* the readers 0x8CA6AED0[channel] */
{
    uint8_t buf[64];
    switch (rx_channel) {
    case 4: {                                         /* 0x8C1C85B0: a short status for a send kind */
        read_bytes(buf, rx_len, sizeof buf);
        const uint8_t code = buf[0];
        if (code <= 3) {                              /* the chip refused our transfer of kind `code`: it is held */
            if (code == 2)
                mo_mode = 1;                          /* 0x8C1C7EB0 */
            state &= ~1u;
        } else if (code >= 4 && code <= 7) {         /* kind code & 3 may go on */
            if ((code & 3) == 2)
                mo_mode = 2;
        } else if (code >= 9 && code <= 12) {        /* kind code & 3: drop its queue */
            if ((code & 3) == 2)
                mo_flush();
        }
        rx_channel = CH_EVENT;
        break;
    }
    case CH_EVENT: {                                  /* 0x8C1C84A0: a USB event, handled by usbmidi_poll */
        const unsigned next = (ev_head + 1) & 7;
        read_bytes(next != ev_tail ? ev_q[next].data : buf, rx_len, 32);
        if (next != ev_tail) {
            ev_q[next].header = rx_header;
            ev_q[next].len = (uint8_t)rx_len;
            ev_head = next;
        }
        break;
    }
    case CH_CMD:                                      /* 0x8C1C8C40: reply to a memory read */
        read_bytes(cmd_reply, rx_len, sizeof reply_buf);
        reply_len = rx_len;
        cmd_slot = 2;
        replies++;
        break;
    case CH_MIDI: {                                   /* 0x8C1C87C0 */
        read_bytes(buf, rx_len, sizeof buf);
        for (unsigned i = 0; i + 4 <= rx_len && i + 4 <= sizeof buf; i += 4) {
            const unsigned next = (mi_head + 1) & 511;
            if (next == mi_tail)
                break;
            mi_ring[next] = (uint32_t)buf[i] | (uint32_t)buf[i + 1] << 8 | (uint32_t)buf[i + 2] << 16 | (uint32_t)buf[i + 3] << 24;
            mi_head = next;
        }
        break;
    }
    default:                                          /* 0x8C1C83A0: read and dropped */
        read_bytes(buf, rx_len, 0);
        break;
    }
}

/* 0x8C1C8FB0 */
static void transfer(void)
{
    if (READY()) {
        const uint8_t status = r8(M_STATUS);
        switch (state) {
        case 0:
            if (!(status & 2)) {
                const uint8_t h = r8(M_HEAD);
                rx_channel = h >> 6;
                state = 2;
                rx_head_byte(h);
            }
            break;
        case 1:
            if (!(status & 2)) {
                const uint8_t h = r8(M_HEAD);
                rx_channel = h >> 6;
                rx_head_byte(h);
                state |= 2;
            } else {
                write_data();
                state &= ~1u;
                next_send();
            }
            break;
        case 2:
            if (status & 0x0C) {
                rx_data();
                state &= ~2u;
                next_send();
            }
            break;
        case 3:
            if (status & 0x0C) {
                rx_data();
                state &= ~2u;
            }
            break;
        }
    }
    IRL2_ON();
}

/* a send request: masked as Roland does (0x8C1C8D30, 0x8C1C7D90), the header goes out at once when the layer is idle */
static void kick(uint8_t what)
{
    IRL2_OFF();
    pending |= what;
    if (state == 0)
        next_send();
    IRL2_ON();
}

static void command(const uint8_t *data, unsigned len, uint8_t *reply)   /* 0x8C1C8D30 */
{
    const unsigned next = (cmd_head + 1) & 7;
    if (next == cmd_tail || len > sizeof cmd_q[0].data)
        return;
    for (unsigned i = 0; i < len; i++)
        cmd_q[next].data[i] = data[i];
    cmd_q[next].len = (uint8_t)len;
    cmd_q[next].reply = reply;
    cmd_head = next;
    kick(P_CMD);
}

/* start-up: the layer runs here until the queue is empty / the reply is in (Roland: the IRL2 handler runs it; 0x8C1C9170 spins) */
static void run_until(int (*done)(void))
{
    while (!done()) {
        if (task_mode) {
            usbmidi_poll();
        } else if (READY()) {
            IRL2_OFF();
            transfer();
        }
    }
}
static int cmd_drained(void) { return cmd_head == cmd_tail && state == 0; }
static unsigned replies_seen;
static int reply_in(void) { return replies != replies_seen; }

static void write_mem(unsigned at, const uint8_t *data, unsigned len)   /* 0x8C1C9420 / 0x8C1C9170: 13 bytes a command */
{
    while (len) {
        uint8_t buf[16];
        const unsigned n = len > 13 ? 13 : len;
        buf[0] = 0x80;
        buf[1] = (uint8_t)at;
        buf[2] = (uint8_t)(at >> 8);
        for (unsigned i = 0; i < n; i++)
            buf[3 + i] = data[i];
        command(buf, n + 3, 0);
        run_until(cmd_drained);
        at += n;
        data += n;
        len -= n;
    }
}

static unsigned read_mem(unsigned at, unsigned len, uint8_t *out)       /* 0x8C1C9140 + the wait of 0x8C1C9530 */
{
    const uint8_t cmd[4] = { 0x00, (uint8_t)at, (uint8_t)(at >> 8), (uint8_t)len };
    replies_seen = replies;
    reply_len = 0;
    command(cmd, 4, reply_buf);
    run_until(reply_in);
    for (unsigned i = 0; i < reply_len && i < len && i < sizeof reply_buf; i++)
        out[i] = reply_buf[i];
    return reply_len;
}

static unsigned pointer(unsigned at)                  /* 0x8C1C94B0 */
{
    uint8_t p[32] = { 0, 0 };
    read_mem(at, 2, p);
    return p[0] | (unsigned)p[1] << 8;
}

/* 0x8C1C9830 + 0x8C1C9A30 */
void usbmidi_open(void)
{
    IRL2_OFF();
    task_mode = 0;
    state = 0;                                        /* 0x8C1C9740: every queue empty */
    pending = 0;
    connected = 0;
    mo_head = mo_tail = mo_count = 0;
    mo_mode = 2;
    mi_head = mi_tail = mi_bytes = 0;
    mi_held = 0;
    ev_head = ev_tail = 0;
    cmd_head = cmd_tail = 0;
    cmd_slot = 2;
    str_ptr = 0;
    IRL2_ON();
    delay_ns(2000000);
    uint8_t v[32];
    unsigned n = read_mem(0xFEE0, 32, v);
    for (unsigned i = 0; i < 32; i++)
        version[i] = i < n && v[i] >= 32 && v[i] < 127 ? (char)v[i] : ' ';
    version[32] = 0;
    uint8_t b[2] = { 0x0F, 0x0F };
    write_mem(0x000C, b, 2);
    write_mem(pointer(0x00C8) + 8, hub_id, 4);
    b[0] = 0xC0; b[1] = 0x00;
    write_mem(pointer(0x00CA) + 7, b, 2);
    write_mem(pointer(0x00C0), device, sizeof device);
    b[0] = 0x00; b[1] = 0x03;
    write_mem(0x00C2, b, 2);
    write_mem(0x0300, config, sizeof config);
    unsigned at = 0x0300 + sizeof config;
    b[0] = (uint8_t)at; b[1] = (uint8_t)(at >> 8);
    write_mem(0x00C6, b, 2);
    for (int i = 0; i < 4; i++) {
        write_mem(at, strings[i], strings[i][0]);
        at += strings[i][0];
    }
    const uint8_t run[5] = { 0x81, 0x3C, 0xF6, 0x10, 0x60 };    /* 0x8C1C91E0: connect */
    command(run, 5, 0);
    run_until(cmd_drained);
}

/* IRL2 (0x8C1C97A0): at start-up the handler runs the layer itself; later it masks IRL2 and wakes the task, which unmasks at the end */
void usbmidi_isr(void)
{
    IRL2_OFF();
    if (!task_mode)
        transfer();
    else
        wake = 1;
}

void usbmidi_irq(int on)
{
    task_mode = on;
    IRL2_ON();
}

/* USB events (0x8C1C9610) */
static void events(void)
{
    while (ev_tail != ev_head) {
        const unsigned i = (ev_tail + 1) & 7;
        const uint8_t h = ev_q[i].header, len = ev_q[i].len, *d = ev_q[i].data;
        if (!(h & 0xE0)) {
            if (len == 8 && d[0] == 0x00 && d[1] == 0x09) {        /* SET_CONFIGURATION */
                IRL2_OFF();
                mo_tail = mo_head;
                mo_count = 0;
                pending &= (uint8_t)~P_MIDI;
                mo_mode = 0;
                connected = 1;
                IRL2_ON();
            }
            if (len == 7 && (d[0] == 0x05 || d[0] == 0xFF)) {       /* bus reset or cable gone (0x8C1C95A0) */
                IRL2_OFF();
                if (connected)
                    mo_flush();
                connected = 0;
                IRL2_ON();
            }
        }
        if ((h & 0xE0) == 0x20 && len == 8 && d[0] == 0x80 && d[1] == 0x06) {   /* GET_DESCRIPTOR, string (0x8C1C8090) */
            str_ptr = d[2] < 4 ? strings[d[2]] : s_none;
            kick(P_STRING);
        }
        ev_tail = i;
    }
}

/* the task (0x8C1C9A30): runs the layer when the interrupt asked for it, then the events. Without interrupts: whenever the line is low. */
void usbmidi_poll(void)
{
    for (int n = 0; n < 16; n++) {
        if (task_mode) {
            if (!wake)
                break;
            wake = 0;
        } else {
            if (!READY())
                break;
            IRL2_OFF();
        }
        transfer();
    }
    events();
}

int usbmidi_connected(void) { return connected; }

int usbmidi_get(uint8_t packet[4])                     /* 0x8C1C8880 */
{
    if (mi_tail == mi_head)
        return 0;
    IRL2_OFF();
    const unsigned i = (mi_tail + 1) & 511;
    const uint32_t v = mi_ring[i];
    mi_tail = i;
    mi_bytes = mi_bytes >= 4 ? mi_bytes - 4 : 0;
    const int release = mi_bytes == 0 && mi_held;
    if (release)
        mi_held = 0;
    IRL2_ON();
    if (release)
        command(flow_on, sizeof flow_on, 0);
    for (int k = 0; k < 4; k++)
        packet[k] = (uint8_t)(v >> (8 * k));
    return 1;
}

/* a message may start a send after the queue was dropped only at its first packet (0x8C1C7D30) */
static int starts_message(const uint8_t *p)
{
    switch (p[0] & 15) {
    case 4: case 6: case 7: return p[1] == 0xF0;
    case 5: return p[1] != 0xF7;
    default: return 1;
    }
}

/* 0x8C1C7D90 for several packets: 1 = queued (or dropped as Roland drops them), 0 = no room, try again */
int usbmidi_put_many(const uint8_t *packets, unsigned count)
{
    if (!connected)
        return 0;
    if (!count || (128 - 1) - mo_count < count)
        return 0;
    IRL2_OFF();
    for (unsigned k = 0; k < count; k++) {
        const uint8_t *p = packets + 4 * k;
        if (mo_mode == 0 && !starts_message(p))
            continue;
        if (mo_mode != 2)
            mo_mode = 2;
        const unsigned next = (mo_head + 1) & 127;
        if (next == mo_tail)
            break;
        mo_ring[next] = (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
        mo_head = next;
        mo_count++;
        pending |= P_MIDI;
    }
    if (state == 0)
        next_send();
    IRL2_ON();
    return 1;
}

int usbmidi_put(const uint8_t packet[4]) { return usbmidi_put_many(packet, 1); }

const char *usbmidi_version(void) { return version; }
