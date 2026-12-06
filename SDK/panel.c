#include "hw.h"
#include "panel.h"

#define SCSMR2  (SCIF + 0x00)
#define SCBRR2  (SCIF + 0x04)
#define SCSCR2  (SCIF + 0x08)
#define SCFTDR2 (SCIF + 0x0C)
#define SCFSR2  (SCIF + 0x10)
#define SCFRDR2 (SCIF + 0x14)
#define SCFCR2  (SCIF + 0x18)
#define SCSPTR2 (SCIF + 0x20)
#define TDFE 0x20
#define TEND 0x40
#define RDF  0x02
#define DR   0x01
#define BRR_31250  0x42
#define BRR_208333 9

/* VariOS-8 0x8C1D7FF0 (the same in the loader at 0x8DD01B88): reset order, FIFO reset pulses, then receive and transmit enable. */
static void scif_open(uint8_t brr)
{
    for (int i = 0; i < 4; i++)
        w16(SCSCR2, 0);
    w16(SCSMR2, 0);
    w16(SCSPTR2, 3);
    w8(SCBRR2, brr);
    w16(SCFCR2, brr == BRR_31250 ? 0x08 : 0x628);
    w16(SCFCR2, 0x608);
    w16(SCFCR2, 0x628);
    w16(SCFCR2, 0x62E);
    w16(SCFCR2, 0x628);
    w16(SCSCR2, 0x10);
    w16(SCSCR2, 0x30);
    w16(SCSCR2, 0x70);
}

static void put(uint8_t v)
{
    while (!(r16(SCFSR2) & TDFE))
        ;
    w8(SCFTDR2, v);
    w16(SCFSR2, (uint16_t)(r16(SCFSR2) & ~TDFE));
}

void panel_send(uint8_t a, uint8_t b, uint8_t c, uint8_t d)
{
    put(a); put(b); put(c); put(d);
}

static void flush(void)
{
    while (!(r16(SCFSR2) & TEND))
        ;
}

/* init list of OS 1.07 (docs/data/panel_init_os107.txt) */
static const uint8_t init[][4] = {
    { 0xF9, 0x11, 0x68, 0x00 }, { 0xFA, 0x1D, 0x13, 0x00 }, { 0xF1, 0x11, 0x03, 0x14 }, { 0xF8, 0x01, 0x02, 0x1D },
    { 0xF3, 0x37, 0x60, 0x7F },
    { 0xF4, 0x05, 0x00, 0x00 }, { 0xF4, 0x06, 0x01, 0x00 }, { 0xF4, 0x07, 0x02, 0x00 },
    { 0xF5, 0x00, 0x03, 0x10 }, { 0xF5, 0x01, 0x03, 0x10 }, { 0xF5, 0x02, 0x03, 0x10 },
    { 0xF6, 0x00, 0x00, 0x00 }, { 0xF6, 0x10, 0x02, 0x00 }, { 0xF6, 0x20, 0x18, 0x07 }, { 0xF6, 0x30, 0x20, 0x08 },
    { 0xF6, 0x40, 0x3D, 0x0F }, { 0xF6, 0x50, 0x3F, 0x0F }, { 0xF6, 0x00, 0x00, 0x10 }, { 0xF6, 0x10, 0x00, 0x11 },
    { 0xF6, 0x20, 0x3F, 0x11 },
    { 0xF0, 0x01, 0x1D, 0x00 }, { 0xF0, 0x00, 0x02, 0x00 },
};

void panel_open(void)
{
    scif_open(BRR_31250);
    panel_send(0xFC, 0x02, 0x00, 0x00);
    flush();
    delay_ns(2000000);
    scif_open(BRR_208333);
    delay_ns(1000000);
    for (unsigned i = 0; i < sizeof init / sizeof init[0]; i++) {
        panel_send(init[i][0], init[i][1], init[i][2], init[i][3]);
        delay_ns(100000);
    }
}

static uint8_t led_value[2][3];                  /* what was sent: row 0 PC, MIDI, MENU; row 1 USB, TEMPO */
void panel_led(uint8_t row, uint8_t column, uint8_t on)
{
    if (row < 2 && column < 3) led_value[row][column] = on;
    panel_send(0x97, row, column, on);
}

uint8_t panel_led_value(uint8_t row, uint8_t column) { return row < 2 && column < 3 ? led_value[row][column] : 0; }

int panel_poll(uint8_t packet[4])
{
    static uint8_t buf[4];
    static unsigned have;
    while (r16(SCFSR2) & (RDF | DR)) {
        uint8_t v = r8(SCFRDR2);
        w16(SCFSR2, (uint16_t)(r16(SCFSR2) & ~(RDF | DR)));
        if (v >= 0x90)
            have = 0;                   /* a command byte starts a packet */
        else if (have == 0)
            continue;                   /* stray data byte */
        buf[have++] = v;
        if (have == 4) {
            have = 0;
            for (int i = 0; i < 4; i++)
                packet[i] = buf[i];
            return 1;
        }
    }
    return 0;
}
