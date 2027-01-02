/* The start-up screen: the tilemap in text mode, 40 x 32. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <arch/zxn.h>

#include "mem/mem.h"
#include "tilemap/tilemap.h"
#include "palette/palette.h"
#include "layer2/layer2.h"
#include "input/input.h"
#include "spooge.h"
#include "boot/boot.h"

#define COLS        40
#define ROW_TITLE   11
#define ROW_STATUS  14
#define ROW_NAME    16
#define ROW_BAR     18
#define ROW_COUNT   20
#define ROW_CREDITS 30          /* and 31 */

/* A text-mode attribute: the number of a paper and ink pair, times two. */
#define PAIR(n)     ((n) << 1)
#define A_BLANK     PAIR(0)
#define A_TEXT      PAIR(1)
#define A_TITLE     PAIR(2)
#define A_BAR       PAIR(3)
#define A_ERROR     PAIR(4)
#define A_KEY       PAIR(5)

static const uint8_t pairs[] = {
    CFG_COL_BACKGROUND, CFG_COL_BACKGROUND,
    CFG_COL_BACKGROUND, CFG_COL_TEXT,
    CFG_COL_BACKGROUND, CFG_COL_TITLE,
    CFG_COL_BAR_BACKGROUND, CFG_COL_BAR,
    CFG_COL_BACKGROUND, CFG_COL_ERROR,
    CFG_COL_KEY, CFG_COL_BACKGROUND
};

/* Tile n, 0 to 8, has its n left columns set. */
#define BAR_COLS    24
#define BAR_PIXELS  (BAR_COLS * 8)
#define BAR_COL     ((COLS - BAR_COLS) / 2)

/* The bar divides BAR_PIXELS * bytes, which must fit in 32 bits. */
#define BAR_MAX     0x00FFFFFFUL

static uint32_t bar_total;      /* bytes in the whole file */
static uint8_t bar_shift;       /* that bring bar_total down to BAR_MAX */
static uint8_t bar_px;          /* pixels that are set */
static uint32_t bar_k;          /* the K that the count shows */
static char count[24];
static char line[COLS + 1];

/* A reason that starts with a space comes after the name of the file. */
static const char * const reasons[] = {
    "",
    "No answer from the WiFi module",
    "Cannot connect to the server",
    "The server does not have the file",
    "The download stopped",
    "The data arrived damaged",
    "Cannot write to the SD card",
    "The SD card is full",
    "Cannot read the program file",
    " cannot be read",
    " is missing",
    " is the wrong size",
    " is not the right file"
#ifdef CFG_SNAPSHOTS
    , "", "",
    " cannot be unpacked"
#endif
};

static void row_clear(uint8_t row)
{
    sp_tmap_blank(row, 0, COLS, ' ', A_BLANK);
}

/* The text, in the middle of the row. Text longer than a row is cut. */
static void centre(uint8_t row, const char *s, uint8_t attr)
{
    uint16_t n = strlen(s);
    uint8_t col = 0;

    if (n < COLS)
        col = (uint8_t)(COLS - n) >> 1;
    row_clear(row);
    sp_tmap_text(row, col, s, attr);
}

void ui_init(void)
{
    uint8_t i, bits;

    sp_l2_hide();
    ZXN_WRITE_REG(REG_ULA_CONTROL, 0x80);           /* the ULA screen off */
    ZXN_WRITE_REG(REG_FALLBACK_COLOR, CFG_COL_BACKGROUND);
    sp_pal_8bit_load(RPC_SELECT_TILEMAP_PALETTE_0, 0, pairs, sizeof(pairs));

    sp_font_rom_copy(SP_PTR(SPO_TMAP_DEFS));
    bits = 0;
    for (i = 0; i < 9; ++i) {
        memset(SP_PTR(SPO_TMAP_DEFS) + (uint16_t)i * 8, bits, 8);
        bits = (uint8_t)((bits >> 1) | 0x80);
    }

    sp_tmap_setup(SP_PTR(SPO_TMAP_MAP), SPO_TMAP_MAP >> 8, SPO_TMAP_DEFS >> 8, 0,
                  RTC_ACTIVATE_TEXT_MODE);
    for (i = 0; i < SP_TMAP_ROWS; ++i)
        row_clear(i);
    ZXN_WRITE_REG(REG_TILEMAP_CONTROL, RTC_ENABLE_TILEMAP | RTC_ACTIVATE_TEXT_MODE);
}

void ui_off(void)
{
    ZXN_WRITE_REG(REG_TILEMAP_CONTROL, 0);
}

void ui_status(const char *s, const char *name, uint8_t credits)
{
    centre(ROW_TITLE, CFG_TITLE, A_TITLE);
    centre(ROW_STATUS, s, A_TEXT);
    centre(ROW_NAME, name, A_TEXT);
    row_clear(ROW_BAR);
    row_clear(ROW_COUNT);
    row_clear(ROW_CREDITS);
    row_clear(ROW_CREDITS + 1);
#ifdef CFG_DOWNLOADS
    if (credits) {
        centre(ROW_CREDITS, "Powered by NextBestNetwork", A_TEXT);
        centre(ROW_CREDITS + 1, "Built with SPO/OGE", A_TEXT);
    }
#else
    (void)credits;
#endif
}

/* "84K / 164K" */
static void count_draw(uint32_t k)
{
    bar_k = k;
    ultoa(k, count, 10);
    strcat(count, "K / ");
    ultoa((bar_total + 1023) >> 10, count + strlen(count), 10);
    strcat(count, "K");
    centre(ROW_COUNT, count, A_TEXT);
}

void ui_bar_start(uint32_t total)
{
    bar_total = total;
    bar_shift = 0;
    while ((total >> bar_shift) > BAR_MAX)
        ++bar_shift;
    bar_px = 0;
    sp_tmap_blank(ROW_BAR, BAR_COL, BAR_COLS, 0, A_BAR);
    count_draw(0);
}

void ui_bar_at(uint32_t done)
{
    uint32_t k = (done == bar_total ? done + 1023 : done) >> 10;
    uint8_t px, full;

    px = (uint8_t)((done >> bar_shift) * BAR_PIXELS / (bar_total >> bar_shift));
    if (px != bar_px) {
        bar_px = px;
        full = px >> 3;
        sp_tmap_blank(ROW_BAR, BAR_COL, full, 8, A_BAR);
        if (full != BAR_COLS) {
            sp_tmap_blank(ROW_BAR, BAR_COL + full, 1, px & 7, A_BAR);
            sp_tmap_blank(ROW_BAR, BAR_COL + 1 + full, BAR_COLS - 1 - full, 0, A_BAR);
        }
    }
    if (k != bar_k)
        count_draw(k);
}

void ui_error(uint8_t error, const char *name)
{
    const char *reason = reasons[error];
    uint16_t n, room;

    if (*reason == ' ') {
        /* a long name loses its end, not the reason */
        room = COLS - strlen(reason);
        n = strlen(name);
        if (n > room)
            n = room;
        memcpy(line, name, n);
        strcpy(line + n, reason);
        reason = line;
        name = 0;
    }
    ui_status("", name ? name : "", UI_PLAIN);
    centre(ROW_STATUS, reason, A_ERROR);
    sp_tmap_text(ROW_COUNT, 13, " ENTER ", A_KEY);
    sp_tmap_text(ROW_COUNT, 21, "Retry", A_TEXT);
    sp_key_wait_one_of("\r");
    row_clear(ROW_COUNT);
}
