/* USB Audio Class 1.0 on the M66291: polled device driver (see uac.h). Ported from the OS 1.07 driver sdk/usbdev.c,
 * audio part, which ran on the unit (docs/bare/usbaudio.md): same descriptors, endpoint settings and stream code. The
 * bare runtime never enables IRL0, so no interrupt handler has to be kept quiet.
 *
 * Everything that touches the chip runs in instrument_render, so no FIFO port is used from two contexts. Ports: EP0
 * own port; CPU FIFO = EP1 (playback); D1 FIFO = EP3 (capture); D0 FIFO = EP2 (feedback, 8-bit).
 * Datasheet: docs/manuals/web/ds/m66291.pdf. */
#include <stdint.h>
#include "uac.h"

#define R(off)        (*(volatile uint16_t *)(0xA4000000u + (off)))
#define USB_ENABLE    R(0x00)
#define INT_ENABLE0   R(0x10)
#define INT_STATUS0   R(0x18)
#define REQ_TYPE      R(0x20)
#define REQ_VALUE     R(0x22)
#define REQ_INDEX     R(0x24)
#define REQ_LENGTH    R(0x26)
#define CTRL_XFER     R(0x28)
#define EP0_PKT       R(0x2A)
#define AUTO_RESP     R(0x2C)
#define EP0_SEL       R(0x30)
#define EP0_CTL       R(0x32)
#define EP0_DATA      R(0x34)
#define EP0_SEND_LEN  R(0x36)
#define CPU_SEL       R(0x40)
#define CPU_CTL       R(0x42)
#define CPU_DATA      R(0x44)
#define D0_SEL        R(0x48)
#define D0_CTL        R(0x4A)
#define D0_DATA       R(0x4C)
#define D1_SEL        R(0x50)
#define D1_CTL        R(0x52)
#define D1_DATA       R(0x54)
#define EPCFG0(i)     R(0x60 + 4 * ((i) - 1))
#define EPCFG1(i)     R(0x62 + 4 * ((i) - 1))

/* INT_STATUS0 */
#define ST_DVST   0x1000
#define ST_CTRT   0x0800
#define ST_VALID  0x0008
/* EP0_FIFO_CONTROL */
#define PID_BUF   0x4000
#define PID_STALL 0x8000
#define E0_IVAL   0x2000
#define E0_BCLR   0x1000
#define E0_REQ    0x0800
#define E0_CCPL   0x0400
/* CPU / Dn FIFO control */
#define F_IVAL    0x2000
#define F_BCLR    0x1000
#define F_REQ     0x0800

#define CONNECT_BLOCKS 20                /* blocks (about 15 ms) disconnected before the pull-up goes on */

/* ---- descriptors ---- */
static const uint8_t dev_desc[18] = {
    18, 1, 0x10, 0x01, 0, 0, 0, 64,
    0x09, 0x12, 0x01, 0x00,          /* VID 1209 (pid.codes), PID 0001 (test) */
    0x00, 0x01, 1, 2, 3, 1,
};

static const uint8_t cfg_desc[] = {
    9, 2, 0, 0, 3, 1, 0, 0xC0, 0,                       /* config (total length set below), self-powered */
    /* 44.1 kHz, 2 channels, 16-bit; playback asynchronous with feedback endpoint, capture asynchronous (the unit's
     * clock sets the packet sizes, 44 or 45 frames) */
    9, 4, 0, 0, 0, 1, 1, 0, 0,                          /* IF0 AudioControl */
    10, 0x24, 1, 0x00, 0x01, 52, 0, 2, 1, 2,            /* AC header 1.00, total 52, streaming IFs 1 and 2 */
    12, 0x24, 2, 1, 0x01, 0x01, 0, 2, 0x03, 0x00, 0, 0, /* IT 1: USB streaming, 2 ch L/R */
    9, 0x24, 3, 2, 0x03, 0x06, 0, 1, 0,                 /* OT 2: line connector 0x0603, from 1 */
    12, 0x24, 2, 3, 0x13, 0x07, 0, 2, 0x03, 0x00, 0, 0, /* IT 3: synthesizer 0x0713, 2 ch L/R */
    9, 0x24, 3, 4, 0x01, 0x01, 0, 3, 0,                 /* OT 4: USB streaming, from 3 */
    9, 4, 1, 0, 0, 1, 2, 0, 0,                          /* IF1 alt 0: no endpoints */
    9, 4, 1, 1, 2, 1, 2, 0, 0,                          /* IF1 alt 1: 2 endpoints */
    7, 0x24, 1, 1, 1, 0x01, 0x00,                       /* AS general: link 1, delay 1, PCM */
    11, 0x24, 2, 1, 2, 2, 16, 1, 0x44, 0xAC, 0x00,      /* type I, 2 ch, 2 bytes, 16 bits, 44100 */
    9, 5, 0x01, 0x05, 184, 0, 1, 0, 0x82,               /* EP1 OUT iso async, 184 bytes, sync EP 0x82 */
    7, 0x25, 1, 0x01, 0, 0, 0,                          /* AS EP: sampling frequency control */
    9, 5, 0x82, 0x01, 3, 0, 1, 5, 0,                    /* EP2 IN iso feedback, 3 bytes, refresh 2^5 ms */
    9, 4, 2, 0, 0, 1, 2, 0, 0,                          /* IF2 alt 0: no endpoints */
    9, 4, 2, 1, 1, 1, 2, 0, 0,                          /* IF2 alt 1: 1 endpoint */
    7, 0x24, 1, 4, 1, 0x01, 0x00,                       /* AS general: link 4, delay 1, PCM */
    11, 0x24, 2, 1, 2, 2, 16, 1, 0x44, 0xAC, 0x00,      /* type I, 2 ch, 2 bytes, 16 bits, 44100 */
    9, 5, 0x83, 0x05, 184, 0, 1, 0, 0,                  /* EP3 IN iso async, 184 bytes */
    7, 0x25, 1, 0x00, 0, 0, 0,                          /* AS EP: no controls */
};
_Static_assert(sizeof cfg_desc < 256, "config descriptor: one EP0 transfer of 256 bytes at most");

static const uint8_t str0[] = { 4, 3, 0x09, 0x04 };
static const uint8_t str1[] = { 2 + 2 * 6, 3, 'V',0,'a',0,'r',0,'i',0,'O',0,'S',0 };
static const uint8_t str2[] = { 2 + 2 * 12, 3, 'V',0,'a',0,'r',0,'i',0,'O',0,'S',0,' ',0,'A',0,'u',0,'d',0,'i',0,'o',0 };
static const uint8_t str3[] = { 2 + 2 * 4, 3, '0',0,'0',0,'0',0,'1',0 };

struct uac_state uac_state;
static uint32_t blocks;                 /* uac_poll calls; the chip is connected at CONNECT_BLOCKS */
static uint8_t pending_write;           /* control write data stage expected (SET_CUR) */
static void bus_reset(void);
static void stream_reset(void);
static void capture_reset(void);

static void ep0_send(const uint8_t *p, uint32_t n, uint32_t want)
{
    if (n > want) n = want;
    if (n > 256) n = 256;
    EP0_SEL = 0x0401;                             /* 8-bit mode, control read buffer */
    for (int i = 0; i < 1000 && (EP0_CTL & E0_REQ); i++) { }
    EP0_CTL = E0_BCLR;                            /* drop anything left over (IVAL = 0 here) */
    EP0_SEND_LEN = n;
    for (uint32_t i = 0; i < n; i++) EP0_DATA = p[i];
    if (!(EP0_CTL & E0_IVAL)) EP0_CTL = n ? E0_IVAL : (E0_IVAL | E0_BCLR); /* SDLN reached sets IVAL by itself */
    EP0_CTL = PID_BUF | E0_CCPL;
}

static void ep0_ack(void) { EP0_CTL = PID_BUF | E0_CCPL; }
static void ep0_stall(void) { EP0_CTL = PID_STALL; uac_state.stalls++; }

static uint32_t configured(void) { return ((INT_STATUS0 >> 4) & 7) == 3; }

static void get_descriptor(uint16_t value, uint16_t length)
{
    static uint8_t cfg[sizeof cfg_desc];
    const uint8_t *p = 0; uint32_t n = 0;
    switch (value >> 8) {
    case 1: p = dev_desc; n = sizeof dev_desc; break;
    case 2:
        for (uint32_t i = 0; i < sizeof cfg_desc; i++) cfg[i] = cfg_desc[i];
        cfg[2] = (uint8_t)sizeof cfg_desc;
        p = cfg; n = sizeof cfg_desc;
        break;
    case 3:
        switch (value & 0xFF) {
        case 0: p = str0; n = sizeof str0; break;
        case 1: p = str1; n = sizeof str1; break;
        case 2: p = str2; n = sizeof str2; break;
        case 3: p = str3; n = sizeof str3; break;
        }
        break;
    }
    if (p) ep0_send(p, n, length); else ep0_stall();
}

static void setup(void)
{
    uint16_t rq = REQ_TYPE, value = REQ_VALUE, index = REQ_INDEX, length = REQ_LENGTH;
    uint8_t type = rq & 0xFF, req = rq >> 8;
    uint32_t k = uac_state.log_pos++ & 15;
    uac_state.log[k][0] = rq | (uint32_t)value << 16;
    uac_state.log[k][1] = index | (uint32_t)length << 16;
    uac_state.requests++;

    if (type == 0x80 && req == 6) { get_descriptor(value, length); return; }
    if ((type & 0x60) == 0) {                     /* other standard requests */
        static const uint8_t zero[2] = { 0, 0 };
        uint8_t one;
        switch (req) {
        case 0: ep0_send(zero, 2, length); return;                                   /* GET_STATUS */
        case 1: case 3: ep0_ack(); return;                                           /* CLEAR/SET_FEATURE */
        case 5: case 9: ep0_ack(); return;                                           /* SET_ADDRESS/CONFIG (not auto) */
        case 8: one = (uint8_t)configured(); ep0_send(&one, 1, length); return;      /* GET_CONFIGURATION */
        case 10:                                                                     /* GET_INTERFACE */
            one = 0;
            if ((index & 0xFF) == 1) one = (uint8_t)uac_state.alt;
            if ((index & 0xFF) == 2) one = (uint8_t)uac_state.alt_in;
            ep0_send(&one, 1, length); return;
        case 11:                                                                     /* SET_INTERFACE */
            if ((index & 0xFF) == 1) { uac_state.alt = value; stream_reset(); }
            if ((index & 0xFF) == 2) { uac_state.alt_in = value; capture_reset(); }
            ep0_ack(); return;
        }
        ep0_stall(); return;
    }
    if ((type & 0x60) == 0x20) {                  /* class: sampling frequency control on endpoint 1 */
        static uint8_t rate[3] = { 0x44, 0xAC, 0x00 };
        if (type == 0x22 && req == 0x01 && (value >> 8) == 1) {                       /* SET_CUR */
            EP0_SEL = 0x8400;                     /* 8-bit, count down, control write buffer */
            pending_write = 1;
            EP0_CTL = PID_BUF;                    /* accept the data, status after reading it */
            return;
        }
        if (type == 0xA2 && (value >> 8) == 1 && req >= 0x81 && req <= 0x84) { ep0_send(rate, 3, length); return; }
    }
    ep0_stall();
}

static void write_data(void)
{
    EP0_SEL = 0x8400;
    if (EP0_CTL & E0_REQ) return;
    if (!(EP0_CTL & E0_IVAL)) return;
    uint32_t n = EP0_CTL & 0x1FF, v = 0;
    for (uint32_t i = 0; i < n; i++) { uint32_t b = EP0_DATA & 0xFF; if (i < 4) v |= b << (8 * i); }
    uac_state.rate = v;
    pending_write = 0;
    EP0_CTL = PID_BUF | E0_CCPL;
}

static void control(uint32_t turns)
{
    while (turns--) {
        uint16_t st = INT_STATUS0;
        if (st & ST_DVST) {
            INT_STATUS0 = (uint16_t)~ST_DVST;
            if (((st >> 4) & 7) == 1) { uac_state.resets++; pending_write = 0; bus_reset(); }
        }
        if (st & ST_CTRT) {
            INT_STATUS0 = (uint16_t)~ST_CTRT;
            uint32_t sq = st & 7;
            if (st & ST_VALID) {                   /* new SETUP: clear VALID, read request, handle */
                INT_STATUS0 = (uint16_t)~ST_VALID;
                pending_write = 0;
                setup();
            } else if (sq == 6) {
                pending_write = 0;                 /* sequence error: chip stalled already */
            }
        }
        if (pending_write) write_data();
    }
}

void uac_takeover(void)
{
    uint16_t en = USB_ENABLE;
    if ((en & 0xFC00) != 0xDC00) {                /* clocks off: oscillator, PLL, clock */
        USB_ENABLE = 0x9000;                      /* XCKE, 12 MHz crystal */
        for (volatile int i = 0; i < 100000; i++) { }
        USB_ENABLE = 0xD000;                      /* + PLL */
        for (volatile int i = 0; i < 100000; i++) { }
        en = 0xDC00;                              /* + internal clock, transceiver */
    }
    USB_ENABLE = en & ~0x0301;                    /* Tr_on Hi-Z (disconnect), SIE reset */
    blocks = 0;
}

/* FIFO blocks (64 bytes, 0x00-0x2F). Buf_siz n is n or n + 1 blocks (not known which): planned as n + 1.
 * EP0: control write 0-3, control read 4-7; EP1 8-15, EP2 16-17, EP3 20-27. */
#define EP1_CFG0 0xC388   /* iso, OUT, Buf_siz 3, double buffer, block 8 */
#define EP1_CFG1 0x40B8   /* PID BUF, 16-bit FIFO, max packet 184 */
#define EP2_CFG0 0xE110   /* iso, IN, Buf_siz 1, single buffer, block 16 */
#define EP2_CFG1 0x4403   /* PID BUF, 8-bit FIFO, max packet 3 */
#define EP3_CFG0 0xE394   /* iso, IN, Buf_siz 3, double buffer, block 20 */
#define EP3_CFG1 0x40B8   /* PID BUF, 16-bit FIFO, max packet 184 */
#define D0_EP2   0x0042   /* D0 FIFO = EP2, 8-bit */

static void setup_chip(void)
{
    uint16_t en = (USB_ENABLE & ~0x0301) | 1;
    USB_ENABLE = en;                              /* SIE out of reset */
    INT_ENABLE0 = 0x00F1;                         /* no INT pin; DVST on reset/address/config/suspend, CTRT on error */
    for (int i = 1; i <= 6; i++) { EPCFG0(i) = 0; EPCFG1(i) = 0x0040; }
    EP0_PKT = 64;
    CTRL_XFER = 0x8400;                           /* continuous read from block 4 (256 bytes), unit write at block 0 */
    AUTO_RESP = 0x0003;                           /* chip answers SET_ADDRESS and SET_CONFIGURATION */
    EP0_SEL = 0x0401;
    EPCFG0(1) = EP1_CFG0; EPCFG1(1) = EP1_CFG1;
    EPCFG0(2) = EP2_CFG0; EPCFG1(2) = EP2_CFG1;
    EPCFG0(3) = EP3_CFG0; EPCFG1(3) = EP3_CFG1;
    CPU_SEL = 0x0001;                             /* CPU FIFO = EP1, 16-bit, little endian */
    D1_SEL = 0x0003;                              /* D1 FIFO = EP3 by CPU (no DMA), 16-bit, little endian */
    D0_SEL = D0_EP2;
    for (int i = 0; i < 64 && (D0_CTL & F_REQ); i++) { }
    bus_reset();
    INT_STATUS0 = 0;
    USB_ENABLE = en | 0x0300;                     /* Tr_on = H: D+ pull-up, host enumerates */
}

static void bus_reset(void)
{
    uac_state.alt = uac_state.alt_in = 0;
    stream_reset();
    capture_reset();
}

int uac_bus(void)
{
    if (blocks < CONNECT_BLOCKS) return UAC_OFF;
    uint32_t st = (INT_STATUS0 >> 4) & 7;
    return st >= 4 ? UAC_SUSPENDED : st == 0 ? UAC_WAIT : st != 3 ? UAC_ENUM : UAC_READY;
}

/* ---- playback: EP1 iso OUT -> ring -> uac_read, EP2 iso IN feedback from the ring fill ---- */
#define RING      2048u                  /* frames, power of 2 */
#define TARGET    192u                   /* frames kept in the ring (4.4 ms) */
#define FB_NOM    722534u                /* 44.1 frames per ms in 10.14 */
static uint32_t ring[RING];              /* L | R << 16, int16 each */
static uint32_t ring_w, ring_r, fill_avg;

static void stream_reset(void)
{
    ring_w = ring_r = 0;
    uac_state.playing = 0;
    fill_avg = TARGET << 8;
    EPCFG1(1) = EP1_CFG1 | 0x0800;               /* ACLR: clear both EP1 buffers */
    EPCFG1(1) = EP1_CFG1;
}

static void stream_poll(void)
{
    if (uac_state.alt != 1) return;
    for (int k = 0; k < 3; k++) {                /* at most one packet per ms arrives; drain both buffers */
        uint16_t c = CPU_CTL;
        if ((c & F_REQ) || !(c & F_IVAL)) break; /* Creq, or no packet (IVAL = 0) */
        uint32_t n = c & 0x7FF;
        if (n < 4) { CPU_CTL = F_BCLR; continue; } /* empty or broken packet */
        uac_state.packets++;
        uint32_t frames = n >> 2, w = ring_w;
        for (uint32_t i = 0; i < frames; i++) {
            uint32_t l = CPU_DATA, r = CPU_DATA;
            if (w - ring_r < RING) ring[w++ & (RING - 1)] = l | r << 16;
            else uac_state.overruns++;
        }
        for (uint32_t i = frames * 4; i < n; i += 2) (void)CPU_DATA;
        ring_w = w;
    }
    uint32_t fill = ring_w - ring_r;
    uac_state.fill = fill;
    fill_avg += (int32_t)((fill << 8) - fill_avg) >> 6;
    if (!(D0_CTL & (F_REQ | F_IVAL))) {          /* feedback buffer free */
        int32_t err = (int32_t)(TARGET << 8) - (int32_t)fill_avg;   /* frames * 256 */
        int32_t adj = err >> 3;                  /* 32 per frame of error: 100 frames = 0.44 % */
        if (adj > 7000) adj = 7000;
        if (adj < -7000) adj = -7000;
        uint32_t fb = FB_NOM + adj;
        uac_state.feedback = fb;
        D0_DATA = fb & 0xFF; D0_DATA = (fb >> 8) & 0xFF; D0_DATA = (fb >> 16) & 0xFF;
        if (!(D0_CTL & F_IVAL)) D0_CTL = F_IVAL; /* complete the packet if MXPS did not already */
    }
}

int uac_read(float left[32], float right[32])
{
    uint32_t fill = ring_w - ring_r;
    if (!uac_state.playing) {
        if (uac_state.alt != 1 || fill < TARGET) return 0;
        uac_state.playing = 1;
    }
    uint32_t r = ring_r;
    int i = 0;
    for (; i < 32; i++) {
        if (r == ring_w) { uac_state.underruns++; uac_state.playing = 0; break; }
        uint32_t v = ring[r++ & (RING - 1)];
        left[i] = (float)(int16_t)v * (1.0f / 32768.0f);
        right[i] = (float)(int16_t)(v >> 16) * (1.0f / 32768.0f);
    }
    for (; i < 32; i++) left[i] = right[i] = 0.0f;
    ring_r = r;
    return 1;
}

/* ---- capture: uac_capture (render) -> capture ring -> EP3 iso IN, 44 or 45 frames per packet from the ring fill ---- */
#define RING_IN   1024u
#define IN_TARGET 96u                    /* frames kept in the capture ring (2.2 ms) */
static uint32_t ring_in[RING_IN];
static uint32_t in_w, in_r, in_running;

static void capture_reset(void)
{
    in_w = in_r = in_running = 0;
    EPCFG1(3) = EP3_CFG1 | 0x0800;               /* ACLR: clear both EP3 buffers */
    EPCFG1(3) = EP3_CFG1;
}

static void capture_poll(void)
{
    if (uac_state.alt_in != 1) return;
    uint32_t fill = in_w - in_r;
    uac_state.in_fill = fill;
    if (!in_running) { if (fill < IN_TARGET) return; in_running = 1; }
    for (int k = 0; k < 2; k++) {                /* fill both buffers when free */
        uint16_t c = D1_CTL;
        if (c & (F_REQ | F_IVAL)) break;         /* Dreq, or buffer still waiting for the host */
        fill = in_w - in_r;
        uint32_t n = fill > IN_TARGET ? 45 : 44;
        if (n > fill) { n = fill; uac_state.in_short++; }
        uint32_t r = in_r;
        for (uint32_t i = 0; i < n; i++) { uint32_t v = ring_in[r++ & (RING_IN - 1)]; D1_DATA = v; D1_DATA = v >> 16; }
        in_r = r;
        D1_CTL = F_IVAL;                         /* packet complete (shorter than max packet) */
        uac_state.in_packets++;
    }
}

static inline uint32_t to16(float x)
{
    int32_t v = (int32_t)(x * (1.0f / 65536.0f));   /* 2^31 (0 dBFS) -> 32768 */
    if (v > 32767) v = 32767;
    if (v < -32768) v = -32768;
    return (uint16_t)v;
}

void uac_capture(const float *left, const float *right, int stride)
{
    if (uac_state.alt_in != 1) return;
    uint32_t w = in_w;
    for (int i = 0; i < 32; i++) {
        if (w - in_r >= RING_IN) { uac_state.in_overruns += 32 - i; break; }
        ring_in[w++ & (RING_IN - 1)] = to16(left[i * stride]) | to16(right[i * stride]) << 16;
    }
    in_w = w;
}

void uac_poll(void)
{
    if (blocks < CONNECT_BLOCKS) {
        if (++blocks == CONNECT_BLOCKS) setup_chip();
        return;
    }
    control(2);
    stream_poll();
    capture_poll();
}
