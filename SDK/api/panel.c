/* LCD drawing for the synth UI (see panel.h): a shadow of the two rows, written to the LCD only where it changed, and
 * a copy of the screen for the remote protocol. The runtime provides va_lcd_put and va_lcd_cursor
 * (bare/instrument_stubs.c; PC builds: host/hostfw.c). Integer code only. */
#include "panel.h"

int  va_lcd_put(int col, int row, int len, const char *s);
void va_lcd_cursor(int mode, int col, int row);

volatile uint32_t va_lcd_owned;

static char shadow[2][16];
static int shadow_valid, cur_mode = -1, cur_col, cur_row;
/* the screen as last written by anyone: va_lcd_read() */
static volatile char screen[2][16];             /* 0 = never written: read as a space */
static volatile int screen_mode, screen_col, screen_row;

static void mirror(int col, int row, int len, const char *s)
{
    if (row < 0 || row > 1 || col < 0) return;
    for (int i = 0; i < len && col + i < 16; i++) screen[row][col + i] = s[i];
}

void va_lcd_read(char row[2][16], int *mode, int *col, int *line)
{
    for (int r = 0; r < 2; r++) for (int i = 0; i < 16; i++) row[r][i] = screen[r][i] ? screen[r][i] : ' ';
    *mode = screen_mode; *col = screen_col; *line = screen_row;
}

int va_trylock(volatile uint8_t *lock)
{
    return !__sync_lock_test_and_set(lock, 1);
}


void va_lcd_draw(char row[2][16], int mode, int col, int line)
{
    int wrote = 0;
    for (int r = 0; r < 2; r++) {
        int same = shadow_valid;
        for (int i = 0; i < 16; i++) if (shadow[r][i] != row[r][i]) same = 0;
        if (same) continue;
        for (int i = 0; i < 16; i++) shadow[r][i] = row[r][i];
        va_lcd_put(0, r, 16, shadow[r]);
        mirror(0, r, 16, shadow[r]);
        wrote = 1;
    }
    shadow_valid = 1;
    if (wrote || mode != cur_mode || col != cur_col || line != cur_row) {     /* text writes move the cursor */
        cur_mode = mode; cur_col = col; cur_row = line;
        va_lcd_cursor(mode, col, line);
        screen_mode = mode; screen_col = col; screen_row = line;
    }
}
