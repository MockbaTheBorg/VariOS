/* Card launcher: lists the <name>.app files (any case) in the card root and starts the chosen one, using the routines of the
 * flash card loader that are still in RAM at 0x8DD00000. No Roland code is part of this program. The routines
 * used hold the same bytes in loader 1.02 and 1.03, except one string pointer inside the load routine.
 *
 * The last program started is remembered in one data sector of launcher.cfg on the card (config.h). */
#include <stdint.h>

#ifdef HOST_TEST
#include "test_mock.h"
#else
#define lcd_puts    ((void (*)(int col, int row, int len, const char *s))0x8DD036CA)
#define lcd_raw     ((void (*)(int, const uint8_t *packet, int n))0x8DD033BA)
#define delay_ns    ((void (*)(int))0x8DD0224C)
#define panel_start ((void (*)(void *))0x8DD01C56)
#define panel_stop  ((void (*)(void *))0x8DD01C8A)
#define panel_clear ((void (*)(void *))0x8DD02200)
#define enter_down  ((int (*)(void *))0x8DD01AC4)
#define knob_step   ((int (*)(void *))0x8DD021E4)     /* -1, 0 or 1 */
#define load_file   ((int (*)(int device, const char *name, uint32_t dest))0x8DD02BB8)
#define card_mount  ((int (*)(int device))0x8DD030B0)
#define card_root   ((int (*)(int device))0x8DD03156)  /* start a walk of the root folder */
#define card_close  ((void (*)(void))0x8DD032DC)
#define dir_entry   ((const uint8_t *(*)(void *fs, void *dir))0x8DD02F4A)     /* next file or folder, 0 = end */
#define dir_advance ((int (*)(void *fs, void *position))0x8DD05068)

#define DIR_FS       ((void *)0x8DE00438)
#define DIR_STATE    ((void *)0x8DE00464)
#define DIR_POSITION ((void *)0x8DE00484)
#define DIR_OFFSET   (*(volatile uint32_t *)0x8DE00490)
#define DIR_NAME     ((const char *)0x8DE004F5)       /* long name, or the short name if there is none */

#define PANEL        ((void *)0x8DE00004)
#define PANEL_KEYS   ((void *)0x8DE00024)             /* last key pressed per group; releases are ignored */
#define PANEL_KEY(g) (((volatile uint8_t *)PANEL_KEYS)[g])
#define PANEL_COUNT  (*(volatile uint32_t *)0x8DE00014)
#define PANEL_SEEN   (*(volatile uint32_t *)0x8DE00018)
#define CARD_ABSENT() (*(volatile uint16_t *)0xFF800030 & 0x200)

/* mounted volume: data start and sectors per cluster; cached sector read (device object, absolute sector) */
#define FS_DATA_START   (*(volatile uint32_t *)0x8DE00450)
#define FS_CLUSTER_SIZE (*(volatile uint16_t *)0x8DE0045C)
#define read_sector     ((const uint8_t *(*)(void *fs, uint32_t sector))0x8DD045E6)

/* ATA task file of the card, where the loader's own driver has it (common memory) */
#define ATA_DATA      (*(volatile uint16_t *)0xB4000000)
#define ATA_REG(n)    (*(volatile uint8_t *)(0xB4000000 + (n)))
#define ata_put(n, v) (ATA_REG(n) = (uint8_t)(v))
#define ata_status()  ATA_REG(7)
#define ata_get_word() ATA_DATA
#define ata_put_word(w) (ATA_DATA = (w))

static inline void set_sr(uint32_t sr)
{
    __asm__ volatile("ldc %0, sr" : : "r"(sr));
}

/* gcc emits these for initialisers and copies. */
void *memset(void *d, int c, __SIZE_TYPE__ n)
{
    uint8_t *p = d;
    while (n--)
        *p++ = (uint8_t)c;
    return d;
}

void *memcpy(void *d, const void *s, __SIZE_TYPE__ n)
{
    uint8_t *p = d;
    const uint8_t *q = s;
    while (n--)
        *p++ = *q++;
    return d;
}

static inline void start_program(void)
{
    uint32_t boot = *(volatile uint32_t *)0xAFFFFF04, keys = *(volatile uint32_t *)0xAFFFFF00;
    ((void (*)(uint32_t, uint32_t))0xAC001000)(boot, keys);
}
#endif

/* A program that resets the unit to come back to this menu ("Reset unit", bare/instrument_stubs.c) leaves "VLNC"
 * "MENU" in the last 16 bytes of RAM, and "MENU" in launcher.cfg (config.h; the RAM may not survive the reset on the
 * unit): no countdown then. Read once and cleared. */
#ifdef HOST_TEST
static int take_menu_note(void) { return 0; }
#else
static int take_menu_note(void)
{
    volatile uint32_t *note = (volatile uint32_t *)0xAFFFFFF0u;
    const int menu = note[0] == 0x564C4E43u && note[1] == 0x4D454E55u;
    note[0] = note[1] = 0;
    return menu;
}
#endif

#define CARD 4
#define LOAD_ADDRESS 0xAC000000u
#define MAX_APPS 40
#define NAME_SIZE 40            /* file name with ".app" and the final 0 */
#define NAME_WIDTH 12           /* columns 1-12 */
#define SECONDS 5               /* auto start of the remembered program */
#define TICKS_PER_FRAME 12      /* 10 ms ticks: 8 clock frames in about a second */
#define KEY_LEFT 0x01           /* key group 1 */
#define KEY_RIGHT 0x02

typedef struct {
    int count;
    uint32_t config;            /* sector of launcher.cfg, 0 = none */
    char last[NAME_SIZE];       /* file name it holds, "" = none */
    int menu;                   /* launcher.cfg asks for the menu without the countdown */
    char file[MAX_APPS][NAME_SIZE];
} apps_t;

/* HD44780 user characters. Codes 8-15 show slots 0-7 and, unlike 0, are safe inside C strings. */
enum { SLOT_CURSOR, SLOT_BAR_TOP, SLOT_BAR_BOTTOM, SLOT_CLOCK };
#define CODE(slot) ((char)(8 + (slot)))

static const uint8_t cursor_glyph[8] = {0x08, 0x0C, 0x0E, 0x0F, 0x0E, 0x0C, 0x08, 0x00};

/* stopwatch with its hand at 12, 1:30, 3, ... */
static const uint8_t clock_face[8] = {0x04, 0x0E, 0x11, 0x11, 0x15, 0x11, 0x11, 0x0E};
static const uint8_t clock_hand[8][2][2] = {      /* two pixels of the hand: {row, bit} */
    {{3, 0x04}, {2, 0x04}}, {{3, 0x02}, {3, 0x02}}, {{4, 0x02}, {4, 0x02}}, {{5, 0x02}, {5, 0x02}},
    {{5, 0x04}, {6, 0x04}}, {{5, 0x08}, {5, 0x08}}, {{4, 0x08}, {4, 0x08}}, {{3, 0x08}, {3, 0x08}},
};

static char upper(char c)
{
    return c >= 'a' && c <= 'z' ? (char)(c - 32) : c;
}

static int compare_names(const char *a, const char *b)
{
    while (*a && upper(*a) == upper(*b))
        a++, b++;
    return upper(*a) - upper(*b);
}

/* length of the name without ".app", or 0 if the file is not a program */
static int app_name_length(const char *file)
{
    int n = 0;
    while (n < NAME_SIZE && file[n])
        n++;
    if (n >= NAME_SIZE || n < 5 || file[0] == '.' || compare_names(file + n - 4, ".app"))
        return 0;
    return n - 4;
}

static void sleep_ms(int ms)
{
    for (; ms > 0; ms -= 10)
        delay_ns(10000000);     /* the loader's delay overflows above 130 ms */
}

static void set_glyph(int slot, const uint8_t rows[8])
{
    uint8_t packet[11] = {0xF7, (uint8_t)(0x40 | slot << 3), 8};
    for (int i = 0; i < 8; i++)
        packet[3 + i] = rows[i];
    lcd_raw(0, packet, sizeof packet);
}

static void set_clock(int frame)
{
    uint8_t rows[8];
    for (int i = 0; i < 8; i++)
        rows[i] = clock_face[i];
    for (int i = 0; i < 2; i++)
        rows[clock_hand[frame][i][0]] |= clock_hand[frame][i][1];
    set_glyph(SLOT_CLOCK, rows);
}

static void line(int row, const char *text)
{
    char out[16];
    for (int i = 0; i < 16; i++)
        out[i] = *text ? *text++ : ' ';
    lcd_puts(0, row, 16, out);
}

#include "config.h"

/* Read the root folder into a list sorted by name, and the remembered name. Returns 0 if the card cannot be read. */
static int scan(apps_t *apps)
{
    apps->count = 0;
    apps->config = 0;
    apps->last[0] = 0;
    apps->menu = 0;
    if (!card_mount(CARD) || !card_root(CARD))
        return 0;
    const uint8_t *entry;
    for (int guard = 0; guard < 4096 && (entry = dir_entry(DIR_FS, DIR_STATE)) != 0; guard++) {
        const char *name = DIR_NAME;
        int length = app_name_length(name);
        if (!(entry[11] & 0x1A) && length && apps->count < MAX_APPS) {      /* no hidden file, no folder */
            int i = apps->count++;
            for (; i > 0 && compare_names(apps->file[i - 1], name) > 0; i--)
                memcpy(apps->file[i], apps->file[i - 1], NAME_SIZE);
            memcpy(apps->file[i], name, length + 4);
            apps->file[i][length + 4] = 0;
        }
        if (!(entry[11] & 0x1A) && !compare_names(name, CONFIG_FILE))
            apps->config = config_sector(entry);
        DIR_OFFSET += 32;
        dir_advance(DIR_FS, DIR_POSITION);
    }
    if (apps->config)
        apps->menu = config_read(apps->config, apps->last);
    card_close();
    return 1;
}

/* 16 pixel high bar over the right column of both rows */
static void set_scrollbar(int selected, int count)
{
    int height = 32 / count < 3 ? 3 : 32 / count;
    int top = (16 - height) * selected / (count - 1);
    uint8_t cell[16];
    for (int y = 0; y < 16; y++)
        cell[y] = y >= top && y < top + height ? 0x0E : 0x04;
    set_glyph(SLOT_BAR_TOP, cell);
    set_glyph(SLOT_BAR_BOTTOM, cell + 8);
}

/* One list row: cursor, name, countdown (selected row, seconds > 0), scroll bar. A long selected name scrolls. */
static void draw_row(const apps_t *apps, int row, int index, int selected, int shift, int seconds)
{
    char text[17] = "                ";
    if (index < apps->count) {
        const char *file = apps->file[index];
        int length = app_name_length(file);
        text[0] = index == selected ? CODE(SLOT_CURSOR) : ' ';
        for (int i = 0; i < NAME_WIDTH; i++) {
            int at = i;
            if (length > NAME_WIDTH && index == selected)
                at = (i + shift) % (length + 3);        /* three blanks between repeats */
            if (at < length)
                text[1 + i] = file[at];
        }
        if (index == selected && seconds) {
            text[13] = CODE(SLOT_CLOCK);
            text[14] = (char)('0' + seconds);
        }
    }
    if (apps->count > 2)
        text[15] = CODE(row ? SLOT_BAR_BOTTOM : SLOT_BAR_TOP);
    line(row, text);
}

/* Two rows of the list. `top` is the index shown on row 0. */
static void draw_menu(const apps_t *apps, int top, int selected, int shift, int seconds)
{
    if (apps->count > 2)
        set_scrollbar(selected, apps->count);
    draw_row(apps, 0, top, selected, shift, seconds);
    draw_row(apps, 1, top + 1, selected, shift, seconds);
}

/* A little spectrum analyser, with the eight user characters as bar heights. */
static void splash(void)
{
    static const uint8_t wave[16] = {1, 2, 4, 6, 7, 8, 7, 6, 4, 5, 3, 2, 4, 3, 2, 1};
    for (int level = 0; level < 8; level++) {
        uint8_t rows[8];
        for (int y = 0; y < 8; y++)
            rows[y] = y >= 7 - level ? 0x1F : 0;
        set_glyph(level, rows);
    }
    line(0, "VariOS  Launcher");
    for (int frame = 0; frame < 24; frame++) {
        char bars[17];
        for (int x = 0; x < 16; x++) {
            int h = (wave[(x + frame) & 15] + wave[(x * 3 + 32 - frame) & 15]) / 2;
            if (frame > 16)
                h = h * (23 - frame) / 7;       /* fall to silence */
            bars[x] = h ? CODE(h - 1) : ' ';
        }
        bars[16] = 0;
        line(1, bars);
        sleep_ms(50);
    }
}

static void panel_open(void)
{
    panel_start(PANEL);
    set_sr(0x60000000);                 /* as the loader's own menu: the panel is interrupt driven */
    panel_clear(PANEL);
    PANEL_SEEN = 0;
    PANEL_COUNT = 0;
}

static void panel_close(void)
{
    set_sr(0x70000000);
    panel_stop(PANEL);
}

/* VALUE or the cursor buttons move, ENTER (push VALUE) chooses. With `seconds` the selected program starts by itself
 * unless anything else is touched first. Returns the index, or -1 if the card was pulled. The key bytes hold the
 * last press, so they are cleared after every use. */
static int choose(const apps_t *apps, int selected, int seconds)
{
    int top = selected ? selected - 1 : 0, shift = 0, ticks = 0, frame = 0, frame_ticks = 0;
    panel_clear(PANEL_KEYS);
    set_clock(0);
    draw_menu(apps, top, selected, 0, seconds);
    for (;;) {
        if (enter_down(PANEL))
            return selected;
        int step = knob_step(PANEL);
        uint8_t arrows = PANEL_KEY(1), other = PANEL_KEY(0);
        if (arrows)
            step += arrows & KEY_RIGHT ? 1 : arrows & KEY_LEFT ? -1 : 0;
        if (arrows || other) {
            panel_clear(PANEL_KEYS);
        }
        if (seconds && (step || arrows || other)) {     /* stop the countdown */
            seconds = 0;
            draw_row(apps, selected - top, selected, selected, shift, 0);
        }
        int next = selected + step;
        if (next >= 0 && next < apps->count && next != selected) {
            selected = next;
            if (selected < top)
                top = selected;
            if (selected > top + 1)
                top = selected - 1;
            shift = ticks = 0;
            draw_menu(apps, top, selected, 0, 0);
        }
        if (CARD_ABSENT())
            return -1;
        delay_ns(10000000);
        if (seconds && ++frame_ticks == TICKS_PER_FRAME) {
            frame_ticks = 0;
            frame = (frame + 1) & 7;
            set_clock(frame);
            if (!frame) {
                if (!--seconds)
                    return selected;
                draw_row(apps, selected - top, selected, selected, shift, seconds);
            }
        }
        int length = app_name_length(apps->file[selected]);
        if (length > NAME_WIDTH && ++ticks >= (shift ? 30 : 100)) {     /* hold the start for 1 s */
            ticks = 0;
            shift = (shift + 1) % (length + 3);
            draw_row(apps, selected - top, selected, selected, shift, seconds);
        }
    }
}

/* Name centred, then a wipe on row 1. The full bar stays while the card is read. */
static void launch_screen(const char *file)
{
    char text[17] = "                ";
    int length = app_name_length(file);
    if (length > 16)
        length = 16;
    memcpy(text + (16 - length) / 2, file, length);
    line(0, text);
    line(1, "");
    for (int x = 0; x < 16; x++) {
        char block = (char)0xFF;
        lcd_puts(x, 1, 1, &block);
        sleep_ms(20);
    }
}

static void wait_for_enter(const char *top, const char *bottom)
{
    line(0, top);
    line(1, bottom);
    panel_clear(PANEL_KEYS);
    while (!enter_down(PANEL))
        delay_ns(10000000);
}

__attribute__((section(".text.main"))) void main(void)
{
    apps_t apps;
    int selected = 0, first = 1;
    panel_open();
    splash();
    for (;;) {
        if (!scan(&apps)) {
            wait_for_enter("Card error", "ENTER: retry");
            continue;
        }
        if (!apps.count) {
            wait_for_enter("No .app programs", "ENTER: retry");
            continue;
        }
        set_glyph(SLOT_CURSOR, cursor_glyph);   /* the splash used all the slots */
        if (selected >= apps.count)
            selected = 0;
        int seconds = 0;
        if (first) {                            /* offer the remembered program */
            const int menu = take_menu_note() | apps.menu;
            if (apps.menu && apps.config)
                config_save(apps.config, apps.last);    /* the mark is used once: the sector is written without it */
            for (int i = 0; i < apps.count; i++)
                if (!compare_names(apps.file[i], apps.last)) {
                    selected = i;
                    seconds = menu ? 0 : SECONDS;
                }
            first = 0;
        }
        int chosen = choose(&apps, selected, seconds);
        if (chosen < 0) {
            line(0, "Card removed");
            line(1, "Insert card");
            while (CARD_ABSENT())
                delay_ns(10000000);
            sleep_ms(500);
            continue;
        }
        selected = chosen;
        launch_screen(apps.file[selected]);
        panel_close();
        if (load_file(CARD, apps.file[selected], LOAD_ADDRESS)) {
            if (apps.config && compare_names(apps.file[selected], apps.last)) {
                int error = config_save(apps.config, apps.file[selected]);
                if (error) {
                    char text[] = "Not saved: E?";
                    text[12] = (char)('0' + error);
                    line(1, text);
                    sleep_ms(2000);
                }
            }
            break;
        }
        panel_open();
        wait_for_enter("Load failed", "ENTER: menu");
    }
    start_program();
}
