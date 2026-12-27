/* The screen: Layer 2, 256 x 192.
 *
 * It is made of cells of 8 x 8, as the original's is: a cell is a part of a
 * block, or ground, in light or in shadow. Where a cell gets its look is
 * worked out from the blocks each time, so a block that goes needs only the
 * cells around it again.
 */
#include <stdint.h>
#include <arch/zxn.h>

#include "palette/palette.h"
#include "view/view.h"
#include "game/ramps.h"
#include "game/shade.h"

/* WORKAROUND(z88dk #3217): the plain form is shade itself. See BANK_TABLE. */
static const uint8_t *shades = shade;

uint8_t to_bank;
static uint8_t shown_bank = L2_A;

BANK_ARRAY(uint8_t, palettes, 256 + 256 + 96 + 4 * 64);
static const uint16_t pal_at_room[PALS + 1] = { 0, 256, 512, 608, 672, 736, 800, 864 };
BANK_TABLE(uint16_t, pal_at);
static const uint8_t pal_first_room[PALS] = { 0, 0, 128, 176, 176, 176, 176 };
BANK_TABLE(uint8_t, pal_first);
static const uint8_t pal_set_room[PALS] = { SET_BLOCKS, SET_MENU, SET_COMMON, SET_GROUND0, SET_GROUND1, SET_GROUND2, SET_GROUND3 };
BANK_TABLE(uint8_t, pal_set);

BANK_ARRAY(uint8_t, ground, 256);         /* 16 x 16 */
static uint8_t blocks_room[9][128];      /* the 7 shapes, and those for two hits and for no end */
static uint8_t (*blocks)[128] = blocks_room;
#define SHAPE_TWICE 7
#define SHAPE_SOLID 8

/* What Layer 2 shows. */
BANK_ARRAY(uint8_t, shown, CELLS);
BANK_ARRAY(uint8_t, shown_magnet, MAGNETS);
static uint8_t shown_digits_room[2][6];
static uint8_t (*shown_digits)[6] = shown_digits_room;
static uint8_t shown_lives;
BANK_ARRAY(uint8_t, shining, SHINES);     /* cell + 1 */

/* The light on a block, by its step. */
static const uint8_t light_room[8] = { 1, 5, 2, 6, 3, 4, 4, 0 };
BANK_TABLE(uint8_t, light);

#define THERE(c) (!(shown[c] & CELL_GONE))

/* ---- the tools ---- */

void palette_use(uint8_t n)
{
    const uint8_t *p = palettes + pal_at[n];
    uint8_t count = (uint8_t)((pal_at[n + 1] - pal_at[n]) >> 1);

    ZXN_WRITE_REG(REG_PALETTE_CONTROL, RPC_SELECT_LAYER_2_PALETTE_0);
    ZXN_WRITE_REG(REG_PALETTE_INDEX, pal_first[n]);
    for (; count; --count) {
        ZXN_NEXTREGA(REG_PALETTE_VALUE_16, *p++);
        ZXN_NEXTREGA(REG_PALETTE_VALUE_16, *p++);
    }
}

void colour_set(uint8_t index, uint8_t colour)
{
    ZXN_WRITE_REG(REG_PALETTE_CONTROL, RPC_SELECT_LAYER_2_PALETTE_0);
    ZXN_WRITE_REG(REG_PALETTE_INDEX, index);
    ZXN_WRITE_REG(REG_PALETTE_VALUE_8, colour);
}

uint8_t *pixel_at(uint8_t x, uint8_t y)
{
    ZXN_WRITE_MMU2((to_bank << 1) + (y >> 5));
    return SP_PTR(WIN_TO) + ((uint16_t)(y & 31) << 8 | x);
}

void screen_hidden(void) { to_bank = L2_A + L2_B - shown_bank; }

void screen_show(void)
{
    shown_bank = to_bank;
    tick_wait();
    ZXN_WRITE_REG(REG_LAYER_2_RAM_PAGE, to_bank);
}

void box_fill(uint8_t x, uint8_t y, uint16_t w, uint8_t h, uint8_t colour)
{
    uint8_t *p;
    uint8_t n;

    for (; h; --h, ++y) {
        p = pixel_at(x, y);
        n = (uint8_t)w;
        do
            *p++ = colour;
        while (--n);
    }
}

void letter_draw(uint8_t x, uint8_t y, uint8_t letter, uint8_t ramp)
{
    pic_t pic;
    const uint8_t *from;
    uint8_t *to;
    uint8_t r, c;

    pic_get(PIC_FONT_LETTERS, &pic);
    from = SP_PTR(WIN_FROM) + pic.off + letter * 48;
    y -= 5;
    for (r = 0; r != 6; ++r, ++y, ++ramp) {
        to = pixel_at(x, y);
        ZXN_WRITE_MMU3(pic.page);
        for (c = 8; c; --c, ++to)
            if (*from++ != PIC_TRANSPARENT)
                *to = ramp;
    }
}

static const uint8_t bright_room[5] = { MENU_MAGENTA, MENU_GREEN, MENU_CYAN, MENU_YELLOW, MENU_WHITE };
static const uint8_t dim_room[5] = { MENU_MAGENTA_DIM, MENU_GREEN_DIM, MENU_CYAN_DIM, MENU_YELLOW_DIM, MENU_WHITE_DIM };
BANK_TABLE(uint8_t, bright);
BANK_TABLE(uint8_t, dim);

uint8_t menu_ramp(uint8_t colour)
{
    uint8_t ink = (colour & 7) - 3;

    return colour & 0x40 ? bright[ink] : dim[ink];
}

uint16_t text_draw(uint16_t a, uint8_t ramp)
{
    uint8_t x = orig8(a), y = orig8(a + 1), n = orig8(a + 3) & 63;

    if (ramp == RAMP_OWN)
        ramp = menu_ramp(orig8(a + 2));
    a += 4;
    for (; n; --n, x += 8)
        letter_draw(x, y, orig8(a++), ramp);
    return a;
}

void pic_draw(uint16_t n, uint8_t x, uint8_t y)
{
    pic_t pic;
    const uint8_t *from;
    uint8_t *to;
    uint8_t r, c, v;

    pic_get(n, &pic);
    from = SP_PTR(WIN_FROM) + pic.off;
    for (r = (uint8_t)pic.h; r; --r, ++y) {
        /* A picture that starts above the screen */
        if (y >= 192) {
            from += pic.w;
            continue;
        }
        to = pixel_at(x, y);
        ZXN_WRITE_MMU3(pic.page);
        for (c = (uint8_t)pic.w; c; --c, ++to) {
            v = *from++;
            if (v != PIC_TRANSPARENT)
                *to = v;
        }
    }
}

/* ---- the play area ---- */

/* The cell at column 1 to 30 and row 1 to 23. */
static void cell_draw(uint8_t cx, uint8_t cy)
{
    uint8_t *to = pixel_at(cx << 3, cy << 3);
    const uint8_t *from;
    uint8_t r, c, k = 0, add, dark = cx == 1 || cy == 1;

    if (cy >= 4 && cy < 4 + ROWS) {
        k = (cy - 4) * COLUMNS + ((cx - 1) >> 1);
        if (THERE(k)) {
            k = shown[k] & 15;
            from = blocks[k < 6 ? 0 : k < 11 ? SHAPE_TWICE : SHAPE_SOLID] + ((cx - 1) << 3 & 8);
            add = k << 3;
            for (r = 8; r; --r, to += 248, from += 8)
                for (c = 8; c; --c) {
                    k = *from++;
                    if (k != PIC_TRANSPARENT)
                        k += add;
                    *to++ = dark && cx == 1 ? shades[k] : k;
                }
            return;
        }
    }
    if (!dark && cx > 1 && cy > 4 && cy <= 4 + ROWS)
        dark = THERE((cy - 5) * COLUMNS + ((cx - 2) >> 1));
    from = ground + ((cy & 1) << 7) + ((cx & 1) << 3);
    add = dark ? 16 : 0;
    for (r = 8; r; --r, to += 248, from += 8)
        for (c = 8; c; --c)
            *to++ = *from++ + add;
}

static void block_light(uint8_t cell, uint8_t shape)
{
    uint8_t y = 32 + cell / COLUMNS * 8, x = 8 + cell % COLUMNS * 16;
    uint8_t add = (shown[cell] & 15) << 3, r, c, v;
    const uint8_t *from = blocks[shape];
    uint8_t *to = pixel_at(x, y);

    for (r = 8; r; --r, to += 240)
        for (c = 16; c; --c, ++to) {
            v = *from++;
            if (v != PIC_TRANSPARENT)
                *to = v + add;
        }
}

static void block_plain(uint8_t cell)
{
    uint8_t cy = 4 + cell / COLUMNS, cx = 1 + cell % COLUMNS * 2;

    cell_draw(cx, cy);
    cell_draw(cx + 1, cy);
}

/* A magnet, and the blocks that stand over its edge. */
static void magnet_draw(uint8_t n)
{
    uint8_t mx = magnets[n].x - 5, my = magnets[n].y - 5, c, x, y;

    pic_draw(PIC_MAGNET_OFF, mx, my);
    if (magnets[n].frame & 1)
        pic_draw(PIC_MAGNET_ON, mx, my);
    shown_magnet[n] = magnets[n].frame;
    for (c = 0, x = 8, y = 32; c != CELLS; ++c) {
        if (THERE(c) && x < mx + 32 && x + 16 > mx && y < my + 30 && y + 8 > my)
            block_plain(c);
        x += 16;
        if (x == 248) {
            x = 8;
            y += 8;
        }
    }
}

/* The cells of a block that went, and its shadow. */
static void block_gone(uint8_t cell)
{
    uint8_t cy = 4 + cell / COLUMNS, cx = 1 + cell % COLUMNS * 2, n, x, y;

    for (y = cy; y != cy + 2; ++y)
        for (x = cx; x != cx + 3 && x != 31; ++x)
            cell_draw(x, y);
    x = cx << 3;
    y = cy << 3;
    for (n = 0; n != magnets_n; ++n)
        if (x < magnets[n].x + 27 && x + 29 > magnets[n].x && y < magnets[n].y + 25 && y + 21 > magnets[n].y)
            magnet_draw(n);
}

static void digits_draw(uint8_t n)
{
    const player_t *p = n ? &other : &now;
    uint8_t side_n = mode != DOUBLE_PLAY && player_two ? !n : n;
    uint8_t *old = shown_digits[side_n];
    uint8_t i, d, r, c, x = side_n ? 0xC0 : 0x10, v;
    const uint8_t *from, *g;
    uint8_t *to;
    pic_t pic;

    pic_get(PIC_PANEL_DIGITS, &pic);
    for (i = 0; i != 6; ++i, x += 8) {
        d = p->score[2 - (i >> 1)];
        d = i & 1 ? d & 15 : d >> 4;
        if (old[i] == d)
            continue;
        old[i] = d;
        from = SP_PTR(WIN_FROM) + pic.off + d * 64;
        for (r = 21; r != 29; ++r) {
            to = pixel_at(x, r);
            g = ground + ((r & 15) << 4 | (x & 15));
            ZXN_WRITE_MMU3(pic.page);
            for (c = 8; c; --c) {
                v = *from++;
                *to++ = v == PIC_TRANSPARENT ? *g : v;
                ++g;
            }
        }
    }
}

static void best_draw(void)
{
    uint8_t i, d;
    pic_t pic;
    uint8_t *to;
    const uint8_t *from;
    uint8_t r, c;

    pic_get(PIC_PANEL_DIGITS, &pic);
    for (i = 0; i != 6; ++i) {
        d = best[2 - (i >> 1)];
        d = i & 1 ? d & 15 : d >> 4;
        from = SP_PTR(WIN_FROM) + pic.off + d * 64;
        for (r = 21; r != 29; ++r) {
            to = pixel_at(0x68 + i * 8, r);
            ZXN_WRITE_MMU3(pic.page);
            for (c = 8; c; --c, ++to, ++from)
                if (*from != PIC_TRANSPARENT)
                    *to = *from;
        }
    }
}

static void lives_draw(void)
{
    uint8_t n;

    for (n = shown_lives; n < now.lives && n < 15; ++n)
        if (n)
            pic_draw(PIC_PANEL_LIFE, 8 + (n - 1) * 16, 185);
    shown_lives = now.lives;
}

static const uint8_t top_room[8] = { 0, 1, 2, 1, 3, 4, 3, 5 };
static const uint16_t pics_room[6] = { PIC_BORDER_TOP_A, PIC_BORDER_TOP_B, PIC_BORDER_TOP_C, PIC_BORDER_TOP_D, PIC_BORDER_TOP_E, PIC_BORDER_TOP_F };
BANK_TABLE(uint8_t, top);
BANK_TABLE(uint16_t, pics);

/* The frame: pipes up both sides and along the top. */
static void border_draw(void)
{
    uint8_t n, y;

    for (n = 0, y = 160; n != 4; ++n, y -= 56) {
        pic_draw(PIC_BORDER_SIDE_A, 0, y);
        pic_draw(PIC_BORDER_SIDE_B, 248, y);
        if (n != 3) {
            pic_draw(PIC_BORDER_SIDE_C, 0, y - 24);
            pic_draw(PIC_BORDER_SIDE_D, 248, y - 24);
        }
    }
    for (n = 0; n != 8; ++n)
        pic_draw(pics[top[n]], n << 5, 0);
}

static void pixels_get(uint16_t n, uint8_t *to, uint16_t count)
{
    pic_t pic;
    const uint8_t *from;

    pic_get(n, &pic);
    ZXN_WRITE_MMU3(pic.page);
    from = SP_PTR(WIN_FROM) + pic.off;
    for (; count; --count)
        *to++ = *from++;
}

/* ---- called from main memory ---- */

void *view_start(void)
{
    uint8_t n;

    /* The palettes come from the card once, by way of the palette that is not
     * shown. */
    for (n = 0; n != PALS; ++n) {
        load_palette(pal_set[n], RPC_SELECT_LAYER_2_PALETTE_1);
        sp_pal_9bit_save(RPC_SELECT_LAYER_2_PALETTE_1, pal_first[n], palettes + pal_at[n],
                         (uint8_t)((pal_at[n + 1] - pal_at[n]) >> 1));
    }
    load_palette(SET_SPRITES, RPC_SELECT_SPRITES_PALETTE_0);
    pixels_get(PIC_BLOCK_SHAPES, blocks[0], 7 * 128);
    pixels_get(PIC_BLOCK_TWICE, blocks[SHAPE_TWICE], 128);
    pixels_get(PIC_BLOCK_SOLID, blocks[SHAPE_SOLID], 128);
    sprites_start();
    scores_start();
    return 0;
}

static const uint16_t grounds_room[4] = { PIC_GROUND_G0, PIC_GROUND_G1, PIC_GROUND_G2, PIC_GROUND_G3 };
BANK_TABLE(uint16_t, grounds);

void *view_round(void)
{
    uint8_t n, x, y, g = now.level & 3;
    uint16_t a;

    sprites_hide();
    screen_hidden();
    pixels_get(grounds[g], ground, 256);
    for (n = 0; n != CELLS; ++n)
        shown[n] = cells[n];
    for (n = 0; n != SHINES; ++n)
        shining[n] = 0;
    border_draw();
    for (y = 1; y != 24; ++y)
        for (x = 1; x != 31; ++x)
            cell_draw(x, y);
    pic_draw(PIC_PANEL_1UP, 0x1C, 12);
    pic_draw(PIC_PANEL_2UP, 0xCC, 12);
    pic_draw(PIC_PANEL_HI, 0x78, 12);
    if (mode == DOUBLE_PLAY)
        pic_draw(PIC_PANEL_POST, 0x7D, 0xA9);
    for (n = 0; n != 6; ++n)
        shown_digits[0][n] = shown_digits[1][n] = 0xFF;
    digits_draw(0);
    digits_draw(1);
    best_draw();
    shown_lives = 0;
    lives_draw();
    /* In some rounds a magnet covers the high score, as in the original. */
    for (n = 0; n != magnets_n; ++n)
        magnet_draw(n);

    /* Whose turn, and the number of the round */
    box_fill(0x58, 133, 80, 32, 0);
    n = now.round + 1;
    while (n >= 100)
        n -= 100;
    if (mode == DOUBLE_PLAY)
        a = text_draw(O_TEXT_ON, RAMP_WHITE);
    else {
        text_draw(O_TEXT_ROUND, RAMP_WHITE);
        box_fill(orig8(O_TEXT_ROUND) + 56, orig8(O_TEXT_ROUND + 1) - 5, 8, 6, 0);
        letter_draw(orig8(O_TEXT_ROUND) + 56, orig8(O_TEXT_ROUND + 1), player_two + 1, RAMP_WHITE);
    }
    a = O_TEXT_ROUND + 12;
    text_draw(a, RAMP_WHITE);
    x = orig8(a) + 48;
    y = orig8(a + 1);
    box_fill(x, y - 5, 16, 6, 0);
    letter_draw(x, y, n / 10, RAMP_WHITE);
    letter_draw(x + 8, y, n % 10, RAMP_WHITE);

    ZXN_WRITE_REG(REG_GLOBAL_TRANSPARENCY_COLOR, 0xE3);
    screen_show();
    palette_use(PAL_BLOCKS);
    palette_use(PAL_COMMON);
    palette_use(PAL_GROUND + g);
    sprites_new();
    score_new = 0;
    return 0;
}

void *view_shine(uint8_t n)
{
    uint8_t c;

    for (c = 0; c != CELLS; ++c)
        if (!(shown[c] & (CELL_GONE | CELL_NEXT))) {
            if (n != 7)
                block_light(c, light[n]);
            else
                block_plain(c);
        }
    return 0;
}

void *view_begin(void)
{
    uint8_t x, y, n;

    for (y = 16; y != 21; ++y)
        for (x = 11; x != 21; ++x)
            cell_draw(x, y);
    for (n = 0; n != magnets_n; ++n)
        magnet_draw(n);
    return 0;
}

void *view_pass(void)
{
    sprites_pass();
    return 0;
}

void *view_make(void *part)
{
    sprites_make((uint16_t)part);
    return 0;
}

void *view_draw(void)
{
    uint8_t n, c, s;

    for (n = 0; n != CELLS; ++n)
        if (shown[n] != cells[n]) {
            c = shown[n] ^ cells[n];
            shown[n] = cells[n];
            if (c & CELL_GONE)
                block_gone(n);
        }
    for (n = 0; n != SHINES; ++n) {
        s = shines[n].stage;
        c = shining[n];
        if (c && (!s || c != shines[n].cell + 1)) {
            if (THERE(c - 1))
                block_plain(c - 1);
            shining[n] = 0;
        }
        if (s > 1) {
            block_light(shines[n].cell, light[(s >> 1) - 1]);
            shining[n] = shines[n].cell + 1;
        }
    }
    for (n = 0; n != magnets_n; ++n)
        if (shown_magnet[n] != magnets[n].frame)
            magnet_draw(n);
    if (score_new) {
        score_new = 0;
        digits_draw(0);
        digits_draw(1);
    }
    if (shown_lives != now.lives)
        lives_draw();
    return 0;
}
