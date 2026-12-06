#ifndef BARE_LCD_H
#define BARE_LCD_H
#include <stdint.h>
void lcd_init(void);
void lcd_line(int row, const char *text);   /* row 0 or 1; padded / cut to 16 characters */

/* Without waiting, for loops that serve audio: post the text, then call lcd_task often (one LCD byte at most). */
void lcd_post(int row, const char *text);
void lcd_task(void);
void lcd_flush(void);
int  lcd_idle(void);                     /* 1: nothing posted is left to write */
void lcd_glyph(int slot, const uint8_t rows[8]);  /* custom character 0..7 (codes 0-7 and 8-15), 5 x 8 dots */
void lcd_cursor(int mode, int pos);     /* 0 off, 1 underline, 2 blink; pos 0..31 (row * 16 + column) */                    /* all posted text onto the LCD at once */
#endif
