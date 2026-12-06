/* The file service on the M66291: polled device driver (see usbfiles.h). Ported from the OS 1.07 driver sdk/usbdev.c,
 * built there with USB_FILES only (PROXY 3, ran on the unit, about 300 KB/s): same descriptors, endpoint settings and
 * transfer code. The bare runtime never enables IRL0, so no interrupt handler has to be kept quiet.
 *
 * The chip is touched only from instrument_render (usbf_poll), so no FIFO port is used from two contexts. Ports: EP0
 * own port; D0 FIFO = EP4 (requests) or EP5 (replies), 16-bit, switched between whole buffers.
 * Datasheet: docs/manuals/web/ds/m66291.pdf. */
#include <stdint.h>
#include "usbfiles.h"
#include "files_proto.h"
#include "varios.h"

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
#define D0_SEL        R(0x48)
#define D0_CTL        R(0x4A)
#define D0_DATA       R(0x4C)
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
/* Dn FIFO control */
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
    9, 2, 0, 0, 1, 1, 0, 0xC0, 0,                       /* config (total length set below), self-powered */
    9, 4, 0, 0, 2, 0xFF, 0, 0, 0,                       /* IF0 vendor: file service */
    7, 5, 0x04, 0x02, 64, 0, 0,                         /* EP4 OUT bulk 64 */
    7, 5, 0x85, 0x02, 64, 0, 0,                         /* EP5 IN bulk 64 */
};

static const uint8_t str0[] = { 4, 3, 0x09, 0x04 };
static const uint8_t str1[] = { 2 + 2 * 6, 3, 'V',0,'a',0,'r',0,'i',0,'O',0,'S',0 };
static const uint8_t str2[] = { 2 + 2 * 12, 3, 'V',0,'a',0,'r',0,'i',0,'O',0,'S',0,' ',0,'P',0,'r',0,'o',0,'x',0,'y',0 };
static const uint8_t str3[] = { 2 + 2 * 4, 3, '0',0,'0',0,'0',0,'1',0 };

struct usbf_state usbf_state;
static uint32_t blocks;                 /* usbf_poll calls; the chip is connected at CONNECT_BLOCKS */
static void bus_reset(void);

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
static void ep0_stall(void) { EP0_CTL = PID_STALL; usbf_state.stalls++; }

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
    uint32_t k = usbf_state.log_pos++ & 15;
    usbf_state.log[k][0] = rq | (uint32_t)value << 16;
    usbf_state.log[k][1] = index | (uint32_t)length << 16;
    usbf_state.requests++;

    if (type == 0x80 && req == 6) { get_descriptor(value, length); return; }
    if ((type & 0x60) == 0) {                     /* other standard requests */
        static const uint8_t zero[2] = { 0, 0 };
        uint8_t one;
        switch (req) {
        case 0: ep0_send(zero, 2, length); return;                                   /* GET_STATUS */
        case 1: case 3: ep0_ack(); return;                                           /* CLEAR/SET_FEATURE */
        case 5: case 9: ep0_ack(); return;                                           /* SET_ADDRESS/CONFIG (not auto) */
        case 8: one = (uint8_t)configured(); ep0_send(&one, 1, length); return;      /* GET_CONFIGURATION */
        case 10: one = 0; ep0_send(&one, 1, length); return;                         /* GET_INTERFACE */
        case 11: ep0_ack(); return;                                                  /* SET_INTERFACE */
        }
    }
    ep0_stall();
}

static void control(uint32_t turns)
{
    while (turns--) {
        uint16_t st = INT_STATUS0;
        if (st & ST_DVST) {
            INT_STATUS0 = (uint16_t)~ST_DVST;
            if (((st >> 4) & 7) == 1) { usbf_state.resets++; bus_reset(); }
        }
        if (st & ST_CTRT) {
            INT_STATUS0 = (uint16_t)~ST_CTRT;
            if (st & ST_VALID) {                   /* new SETUP: clear VALID, read request, handle */
                INT_STATUS0 = (uint16_t)~ST_VALID;
                setup();
            }                                      /* sequence error (stage 6): the chip stalled already */
        }
    }
}

void usbf_takeover(void)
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
 * EP0: control write 0-3, control read 4-7; EP4 8-23, EP5 24-39 (Buf_siz 7: 448 or 512 bytes, double buffer). */
#define EP4_CFG0 0x47C8   /* bulk, OUT, Buf_siz 7, double buffer, continuous, block 8 */
#define EP5_CFG0 0x67D8   /* bulk, IN, Buf_siz 7, double buffer, continuous, block 24 */
#define EP4_CFG1 0x4040   /* PID BUF, 16-bit FIFO, max packet 64 */
#define EP5_CFG1 0x4040   /* PID BUF, 16-bit FIFO, max packet 64 */
#define TX_CHUNK 446      /* reply bytes per buffer: less than the smallest reading of Buf_siz (448), even */
#define D0_EP4   0x0004   /* D0 FIFO = EP4, 16-bit */
#define D0_EP5   0x0005   /* D0 FIFO = EP5, 16-bit */

static uint16_t d0_sel;
static void d0_select(uint16_t sel)
{
    if (d0_sel == sel) return;
    D0_SEL = d0_sel = sel;
    for (int i = 0; i < 64 && (D0_CTL & F_REQ); i++) { }
}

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
    EPCFG0(4) = EP4_CFG0; EPCFG1(4) = EP4_CFG1;
    EPCFG0(5) = EP5_CFG0; EPCFG1(5) = EP5_CFG1;
    d0_sel = 0;
    d0_select(D0_EP4);
    bus_reset();
    INT_STATUS0 = 0;
    USB_ENABLE = en | 0x0300;                     /* Tr_on = H: D+ pull-up, host enumerates */
}

int usbf_bus(void)
{
    if (blocks < CONNECT_BLOCKS) return USBF_OFF;
    uint32_t st = (INT_STATUS0 >> 4) & 7;
    return st >= 4 ? USBF_SUSPENDED : st == 0 ? USBF_WAIT : st != 3 ? USBF_ENUM : USBF_READY;
}

/* ---- requests on EP4, replies on EP5 ----
 * The messages are the SysEx of files_proto.h (F0 7D 46 ... F7), with larger limits (VSF_USB_MAX bytes of file data).
 * F0 and F7 never occur inside a message, so they frame it: bytes outside F0..F7 are padding and ignored.
 * The PC ends each request with a short packet (adds one 0 byte when it would end on 64). One request at a time:
 * while it runs and its reply is sent, EP4 is not read and the chip answers NAK. */
int va_files_handle_big(const uint8_t *in, int n, uint8_t *out, int size);

#define FILES_RX  (VSF_USB_MAX * 8 / 7 + 400)
#define FILES_TX  (VSF_USB_MAX * 8 / 7 + 400)
static uint8_t rx[FILES_RX], tx[FILES_TX];
static uint32_t rx_len, rx_in, tx_pos;
static volatile uint32_t rx_ready, tx_len;

static void bus_reset(void)
{
    rx_len = rx_in = 0;
    tx_pos = tx_len = 0;
    EPCFG1(4) = EP4_CFG1 | 0x0800;               /* ACLR: clear both EP4 buffers */
    EPCFG1(4) = EP4_CFG1;
    d0_select(D0_EP5);
    D0_CTL = F_BCLR;                             /* drop a reply not taken */
}

static void transfer(void)
{
    if (rx_ready) return;                        /* the service has the request */
    if (tx_len) {                                /* reply: one chunk per free buffer */
        for (int k = 0; k < 2 && tx_pos < tx_len; k++) {
            d0_select(D0_EP5);
            if (D0_CTL & (F_REQ | F_IVAL)) break; /* both buffers wait for the host */
            uint32_t n = tx_len - tx_pos;
            if (n > TX_CHUNK) n = TX_CHUNK;
            const uint8_t *p = tx + tx_pos;
            for (uint32_t i = 0; i < n; i += 2) D0_DATA = (uint16_t)(p[i] | p[i + 1] << 8);
            D0_CTL = F_IVAL;                     /* chunk < buffer: never completed by the chip itself */
            tx_pos += n;
            usbf_state.f_tx_bytes += n;
        }
        if (tx_pos >= tx_len) tx_pos = tx_len = 0;
        return;
    }
    for (int k = 0; k < 2; k++) {                /* request bytes */
        d0_select(D0_EP4);
        uint16_t c = D0_CTL;
        if ((c & F_REQ) || !(c & F_IVAL)) break;
        uint32_t n = c & 0x7FF, done = 0;
        usbf_state.f_rx_bytes += n;
        for (uint32_t i = 0; i < n; i += 2) {
            uint32_t w = D0_DATA;
            for (uint32_t j = 0; j < 2 && i + j < n; j++, w >>= 8) {
                uint8_t b = (uint8_t)w;
                if (done) continue;
                if (b == 0xF0) { rx_in = 1; rx_len = 0; }
                if (!rx_in) continue;
                if (rx_len < FILES_RX) rx[rx_len++] = b;
                else { rx_in = 0; usbf_state.f_dropped++; continue; }
                if (b == 0xF7) { rx_in = 0; done = 1; }
            }
        }
        if (!n) D0_CTL = F_BCLR;                 /* zero-length packet */
        if (done) {
            usbf_state.f_requests++;
            rx_ready = 1;
            va_service_wake = 1;
            return;
        }
    }
}

void usbf_poll(void)
{
    if (blocks < CONNECT_BLOCKS) {
        if (++blocks == CONNECT_BLOCKS) setup_chip();
        return;
    }
    control(2);
    transfer();
}

void usbf_service(void)
{
    if (!rx_ready) return;
    int k = va_files_handle_big(rx, (int)rx_len, tx, FILES_TX - 4);
    if (k > 0) {
        while (k & 1) tx[k++] = 0;               /* even: 16-bit FIFO writes */
        uint32_t last = (uint32_t)k % TX_CHUNK;  /* the last chunk must end in a short packet */
        if (last && !(last & 63)) { tx[k++] = 0; tx[k++] = 0; }
        tx_pos = 0;
        tx_len = (uint32_t)k;
    }
    rx_ready = 0;
}
