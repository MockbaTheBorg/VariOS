/* USB-MIDI debug monitor. Add to a program's sources and call va_monitor_midi() from instrument_midi() and
 * va_monitor_service() from va_service(); the PC side is tools/vmon.py. Proxy has it.
 *
 * Requests (USB MIDI cable 0, or DIN):
 *   F0 7D 56 cmd seq payload F7          7D = non-commercial ID, 56 = 'V'
 * Replies go to the USB host on cable mon_cable (default 0 = "VariOS MIDI"):
 *   F0 7D 56 (cmd | 0x40) seq payload F7
 * Numbers: u32 = 5 bytes of 7 bits, LSB first; u14 = 2 bytes. Binary data: 7-in-8 packing
 * (per group of up to 7 bytes: one byte with their top bits, bit i = byte i, then the 7 low parts).
 *
 *   01 PING  [cable]                   -> 41: version, log address, log index address, 0, ext, cable
 *   02 READ  addr:u32 len:u14 width    -> 42: addr, len, packed data   (width 4 / 2 = 32 / 16-bit, else bytes)
 *   03 WRITE addr:u32 width data...    -> 43: addr, len written        (data packed, len multiple of width)
 *   04 LOG                             -> 44: packed log (MON_LOG entries of struct mon_log)
 *   05 CALL  addr:u32 4 x arg:u32      -> 45: ticket. Runs in va_monitor_service() (task context), not here.
 *   06 RESULT                          -> 46: ticket of the last finished call, r0:u32
 * Fallback without SysEx input: Control Change 119 on MIDI channel 16 = PING, CC 118 on channel 16 = LOG.
 *
 * WARNING: READ/WRITE touch any address. Unmapped addresses raise a bus error and crash the program,
 * and writes to its state can do anything. Flash at 0xA0000000 is read-only here (no erase/program). */
#include "varios.h"

#define MON_VERSION   1
#define MON_MAX_READ  256                    /* bytes per READ reply */
#define MON_LOG       8
#define MON_PEEK      12

/* Log of the last MON_LOG messages (queue, message word, extra word, first bytes behind the extra word
 * when it points into RAM). Shows how SysEx and other messages really arrive. */
struct mon_log { uint32_t queue, msg, ext; uint8_t peek[MON_PEEK]; };
struct mon_log mon_log[MON_LOG];
uint32_t mon_log_index, mon_rx_count, mon_req_count, mon_tx_count;
uint32_t mon_cable;
static volatile uint32_t call_addr, call_arg[4], call_ticket, call_done, call_result;

static struct { uint32_t len; uint8_t data[16 + MON_MAX_READ * 8 / 7 + 8]; } tx;
static uint32_t txn;

static int ram_ptr(uint32_t a)
{
    return (a >= 0x8C000000u && a < 0x8FFFFFF0u) || (a >= 0xAC000000u && a < 0xAFFFFFF0u);
}

static void put(uint8_t b) { if (txn < sizeof tx.data) tx.data[txn++] = b; }
static void put32(uint32_t v) { for (int i = 0; i < 5; i++) { put(v & 0x7F); v >>= 7; } }
static void put14(uint32_t v) { put(v & 0x7F); put((v >> 7) & 0x7F); }

static void put_packed(const uint8_t *src, uint32_t n)
{
    while (n) {
        uint32_t k = n < 7 ? n : 7;
        uint8_t hi = 0;
        for (uint32_t i = 0; i < k; i++) hi |= (uint8_t)((src[i] >> 7) << i);
        put(hi);
        for (uint32_t i = 0; i < k; i++) put(src[i] & 0x7F);
        src += k;
        n -= k;
    }
}

static void begin(int cmd, int seq) { txn = 0; put(0xF0); put(0x7D); put(0x56); put((uint8_t)(cmd | 0x40)); put((uint8_t)(seq & 0x7F)); }

static void finish(void)
{
    put(0xF7);
    tx.len = txn;
    va_tx_midi.cable = mon_cable;
    va_tx_midi.sysex = (struct va_sysex *)(void *)&tx;
    va_tx_midi.pending = 1;
    mon_tx_count++;
}

static uint32_t get32(const uint8_t *p) { uint32_t v = 0; for (int i = 4; i >= 0; i--) v = v << 7 | (p[i] & 0x7F); return v; }

/* unpack 7-in-8 data in place (the write index never passes the read index); returns byte count */
static uint32_t unpack(uint8_t *p, uint32_t n)
{
    uint32_t r = 0, w = 0;
    while (r < n) {
        uint8_t hi = p[r++];
        for (uint32_t i = 0; i < 7 && r < n; i++) p[w++] = (uint8_t)(p[r++] | ((hi >> i) & 1) << 7);
    }
    return w;
}

static void ping(int seq)
{
    begin(0x01, seq);
    put(MON_VERSION);
    put32((uint32_t)(uintptr_t)mon_log);
    put32((uint32_t)(uintptr_t)&mon_log_index);
    put32(0);                                /* the VariOS-8 input queue: none here */
    put32(va_midi_ext);
    put((uint8_t)mon_cable);
    finish();
}

static void send_log(int seq)
{
    begin(0x04, seq);
    put_packed((const uint8_t *)mon_log, sizeof mon_log);
    finish();
}

static void do_read(int seq, uint32_t addr, uint32_t len, int width)
{
    static uint8_t buf[MON_MAX_READ];
    if (len > MON_MAX_READ) len = MON_MAX_READ;
    if (width == 4) { addr &= ~3u; len &= ~3u; for (uint32_t i = 0; i < len; i += 4) { uint32_t v = *(volatile uint32_t *)(uintptr_t)(addr + i); buf[i] = (uint8_t)v; buf[i + 1] = (uint8_t)(v >> 8); buf[i + 2] = (uint8_t)(v >> 16); buf[i + 3] = (uint8_t)(v >> 24); } }
    else if (width == 2) { addr &= ~1u; len &= ~1u; for (uint32_t i = 0; i < len; i += 2) { uint16_t v = *(volatile uint16_t *)(uintptr_t)(addr + i); buf[i] = (uint8_t)v; buf[i + 1] = (uint8_t)(v >> 8); } }
    else for (uint32_t i = 0; i < len; i++) buf[i] = *(volatile uint8_t *)(uintptr_t)(addr + i);
    begin(0x02, seq);
    put32(addr);
    put14(len);
    put_packed(buf, len);
    finish();
}

static void do_write(int seq, uint32_t addr, int width, uint8_t *data, uint32_t n)
{
    uint32_t len = unpack(data, n);
    if (width == 4) { addr &= ~3u; len &= ~3u; for (uint32_t i = 0; i < len; i += 4) *(volatile uint32_t *)(uintptr_t)(addr + i) = data[i] | data[i + 1] << 8 | data[i + 2] << 16 | (uint32_t)data[i + 3] << 24; }
    else if (width == 2) { addr &= ~1u; len &= ~1u; for (uint32_t i = 0; i < len; i += 2) *(volatile uint16_t *)(uintptr_t)(addr + i) = (uint16_t)(data[i] | data[i + 1] << 8); }
    else for (uint32_t i = 0; i < len; i++) *(volatile uint8_t *)(uintptr_t)(addr + i) = data[i];
    begin(0x03, seq);
    put32(addr);
    put14(len);
    finish();
}

/* Optional: call from va_service() to enable CALL. */
void va_monitor_service(void)
{
    uint32_t t = call_ticket;
    if (t == call_done) return;
    call_result = ((uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t))(uintptr_t)call_addr)(
        call_arg[0], call_arg[1], call_arg[2], call_arg[3]);
    call_done = t;
}

static void log_msg(const uint8_t *msg)
{
    struct mon_log *e = &mon_log[mon_log_index++ & (MON_LOG - 1)];
    e->queue = 0;
    e->msg = msg[0] | msg[1] << 8 | msg[2] << 16 | (uint32_t)msg[3] << 24;
    e->ext = va_midi_ext;
    const uint8_t *p = (const uint8_t *)(uintptr_t)va_midi_ext;
    for (int i = 0; i < MON_PEEK; i++) e->peek[i] = ram_ptr(va_midi_ext) ? p[i] : 0;
}

/* Call from instrument_midi() for every message. Returns 1 if the message was a monitor request (va_midi_consume is set). */
int va_monitor_midi(const uint8_t *msg)
{
    mon_rx_count++;
    log_msg(msg);

    if (msg[0] == 0xBF && (msg[1] == 119 || msg[1] == 118)) {   /* fallback: CC 119 / 118 on channel 16 */
        mon_req_count++;
        if (msg[1] == 119) ping(0); else send_log(0);
        return 1;
    }
    if (msg[0] != 0x01 || !ram_ptr(va_midi_ext)) return 0;
    struct va_sysex *s = (struct va_sysex *)(uintptr_t)va_midi_ext;      /* { len, F0 ... F7 } */
    uint32_t n = s->len;
    uint8_t *d = s->data;
    if (n < 6 || n > 4096 || d[0] != 0xF0 || d[1] != 0x7D || d[2] != 0x56) return 0;
    mon_req_count++;
    va_midi_consume = 1;
    int cmd = d[3], seq = d[4];
    uint8_t *p = d + 5;
    n -= 6;                                  /* payload bytes before F7 */
    switch (cmd) {
    case 0x01: if (n >= 1 && p[0] <= 15) mon_cable = p[0]; ping(seq); break;
    case 0x02: if (n >= 8) do_read(seq, get32(p), (uint32_t)(p[5] | p[6] << 7), p[7]); break;
    case 0x03: if (n >= 7) do_write(seq, get32(p), p[5], p + 6, n - 6); break;
    case 0x04: send_log(seq); break;
    case 0x05:
        if (n >= 25 && call_ticket == call_done) {       /* one call at a time */
            call_addr = get32(p);
            for (int i = 0; i < 4; i++) call_arg[i] = get32(p + 5 + 5 * i);
            call_ticket = (call_ticket + 1) & 0x7F;
            va_service_wake = 1;
            begin(0x05, seq); put((uint8_t)call_ticket); finish();
        }
        break;
    case 0x06: begin(0x06, seq); put((uint8_t)call_done); put32(call_result); finish(); break;
    }
    return 1;
}
