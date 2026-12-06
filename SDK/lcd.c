/* HD44780 16x2: data byte at 0xB3800000, control lines on port A (all three inverted against the LCD pins).
 * Sequence and delays: card loader 0x8DD0349C / 0x8DD03570 / 0x8DD03418, same as VariOS-8 0x8C1C5360. */
#include "hw.h"
#include "lcd.h"

#define PIN_BUSY 0x0100     /* input: LCD D7 */
#define PIN_E    0x1000     /* 0 = enable active */
#define PIN_CMD  0x2000     /* 1 = command, 0 = data */
#define PIN_WR   0x8000     /* 1 = write, 0 = read */

static void port_a(uint16_t clear, uint16_t set)
{
    w16(PDTRA, (uint16_t)((r16(PDTRA) & ~clear) | set));
}

static void lcd_byte(int data, uint8_t value)
{
    port_a(0, PIN_WR);
    port_a(PIN_CMD, data ? 0 : PIN_CMD);
    w8(LCD_DATA, value);
    delay_ns(60);
    port_a(PIN_E, 0);
    delay_ns(300);
    port_a(0, PIN_E);
    delay_ns(200);
    if (data)
        delay_ns(6000);
}

static int lcd_busy(void)
{
    port_a(PIN_WR, 0);
    port_a(0, PIN_CMD);
    delay_ns(60);
    port_a(PIN_E, 0);
    delay_ns(300);
    uint16_t pins = r16(PDTRA);
    port_a(0, PIN_E);
    delay_ns(200);
    return (pins & PIN_BUSY) != 0;
}

/* Roland waits for ever. We give up after more than 10 ms so that a wrong busy bit still leaves text. */
static void lcd_wait(void)
{
    for (int i = 0; i < 20000 && lcd_busy(); i++)
        ;
}

static void lcd_command(uint8_t value)
{
    lcd_byte(0, value);
    lcd_wait();
}

static char wanted[32], shown[32];    /* lcd_post / lcd_task */
static int cursor;                      /* screen position the LCD will write next, -1 = unknown */
/* custom characters (CGRAM slots 0-7, shown as codes 0-7 and 8-15) and the visible cursor (lcd_glyph, lcd_cursor) */
static uint8_t glyph[8][8];
static volatile uint8_t glyph_pending;  /* slots to upload */
static int glyph_slot = -1, glyph_row;  /* the upload under way */
static int cur_want = 0x0C, cur_shown = 0x0C, cur_pos;  /* display control command, position 0..31 */

void lcd_init(void)
{
    lcd_byte(0, 0x30);
    delay_ns(4100000);
    lcd_byte(0, 0x30);
    delay_ns(100000);
    lcd_command(0x30);
    lcd_command(0x38);      /* 8 bit, 2 lines */
    lcd_command(0x08);      /* display off */
    lcd_command(0x01);      /* clear */
    lcd_command(0x06);      /* cursor moves right */
    lcd_command(0x0C);      /* display on, no cursor */
    for (int i = 0; i < 32; i++)
        wanted[i] = shown[i] = ' ';
    cursor = -1;
    cur_want = cur_shown = 0x0C;
    glyph_slot = -1;
}

void lcd_glyph(int slot, const uint8_t rows[8])
{
    slot &= 7;
    for (int i = 0; i < 8; i++)
        glyph[slot][i] = rows[i] & 31;
    if (glyph_slot == slot)
        glyph_slot = -1;                /* changed during its upload: again */
    glyph_pending |= (uint8_t)(1 << slot);
}

void lcd_cursor(int mode, int pos)
{
    cur_want = mode == 1 ? 0x0E : mode == 2 ? 0x0D : 0x0C;
    cur_pos = pos & 31;
}

/* nothing left to write: text, glyphs, cursor */
static int lcd_done(void)
{
    for (int i = 0; i < 32; i++)
        if (wanted[i] != shown[i])
            return 0;
    return !glyph_pending && glyph_slot < 0 && cur_want == cur_shown && (cur_want == 0x0C || cursor == cur_pos);
}

int lcd_idle(void) { return lcd_done(); }

void lcd_line(int row, const char *text)
{
    lcd_command((uint8_t)(0x80 | (row & 1) << 6));
    for (int i = 0; i < 16; i++) {
        char c = *text ? *text++ : ' ';
        wanted[(row & 1) * 16 + i] = shown[(row & 1) * 16 + i] = c;
        lcd_byte(1, (uint8_t)c);
        lcd_wait();
    }
    cursor = -1;
}

void lcd_post(int row, const char *text)
{
    for (int i = 0; i < 16; i++)
        wanted[(row & 1) * 16 + i] = *text ? *text++ : ' ';
}

/* everything posted onto the LCD now (before a long load holds the main loop) */
void lcd_flush(void)
{
    for (int n = 0; n < 200; n++) {
        lcd_wait();
        if (lcd_done())
            return;
        lcd_task();
    }
}

void lcd_task(void)
{
    if (lcd_busy())
        return;
    if (glyph_slot < 0 && glyph_pending) {     /* a custom character first: one byte a call */
        glyph_slot = 0;
        while (!(glyph_pending & (1 << glyph_slot)))
            glyph_slot++;
        glyph_pending &= (uint8_t)~(1 << glyph_slot);
        glyph_row = -1;
    }
    if (glyph_slot >= 0) {
        if (glyph_row < 0)
            lcd_byte(0, (uint8_t)(0x40 | glyph_slot << 3));
        else
            lcd_byte(1, glyph[glyph_slot][glyph_row]);
        cursor = -1;                    /* the address points into CGRAM now */
        if (++glyph_row == 8)
            glyph_slot = -1;
        return;
    }
    int i = 0;
    while (i < 32 && wanted[i] == shown[i])
        i++;
    if (i == 32) {                      /* text done: the visible cursor */
        if (cur_want != 0x0C && cursor != cur_pos) {
            lcd_byte(0, (uint8_t)(0x80 | (cur_pos >> 4) << 6 | (cur_pos & 15)));
            cursor = cur_pos;
        } else if (cur_shown != cur_want) {
            lcd_byte(0, (uint8_t)cur_want);
            cur_shown = cur_want;
        }
        return;
    }
    if (cur_shown != 0x0C) {            /* no cursor while text moves the address */
        lcd_byte(0, 0x0C);
        cur_shown = 0x0C;
        return;
    }
    if (cursor != i) {
        lcd_byte(0, (uint8_t)(0x80 | (i >> 4) << 6 | (i & 15)));
        cursor = i;
    } else {
        shown[i] = wanted[i];
        lcd_byte(1, (uint8_t)shown[i]);
        cursor = (i & 15) == 15 ? -1 : i + 1;
    }
}
