/* The things that move, on hardware sprites.
 *
 * At the start each picture is cut in tiles of 16 x 16, in pages of their own.
 * Pattern memory is a cache of the tiles: 64 of them, more than a picture of
 * the game needs. A tile that is not there goes in a place that neither this
 * picture nor the one before uses, so it can be written at any time.
 */
#include <stdint.h>
#include <arch/zxn.h>

#include "sprite/sprite.h"
#include "view/view.h"

#define PATTERNS 64
#define NONE     0xFF

typedef struct { uint8_t tile, columns, rows; } shape_t;

/* The shapes of all frames, type by type. first has where a type starts. */
#define TYPES    12
#define SHAPES   104
BANK_ARRAY(shape_t, shapes, SHAPES);
BANK_ARRAY(uint8_t, first, TYPES);
static const uint8_t frames_room[TYPES] = { 0, 20, 9, 0, 11, 6, 3, 5, 10, 14, 10, 1 };
BANK_TABLE(uint8_t, frames);

BANK_ARRAY(uint8_t, place, TILES_MAX);    /* of a tile in pattern memory */
BANK_ARRAY(uint8_t, empty, TILES_MAX);    /* wholly transparent */
BANK_ARRAY(uint8_t, tile_at, PATTERNS);
BANK_ARRAY(uint8_t, used, PATTERNS);
static uint8_t now_n = 2, hand, tiles_n;

/* Where a thing was at the last two passes. */
BANK_ARRAY(uint8_t, was_type, THINGS);
BANK_ARRAY(uint8_t, was_x, THINGS);
BANK_ARRAY(uint8_t, was_y, THINGS);
BANK_ARRAY(uint8_t, is_x, THINGS);
BANK_ARRAY(uint8_t, is_y, THINGS);
BANK_ARRAY(uint8_t, moved, THINGS);       /* its place then counts */

/* Pictures that the original makes at its start: moved copies. The place of a
 * thing here is exact, so the copy is the same picture. */
static uint16_t unmoved(uint16_t p)
{
    if (p == 0x7D4E)
        return 0x7E38;
    if (p == 0x828A)
        return 0x7F42;
    if (p == 0x81F2)
        return 0x8188;
    if (p >= 0x7B48 && p < 0x7D4E)
        return 0x7B16;
    return p;
}

static void tile_cut(const pic_t *pic, uint8_t tx, uint8_t ty, uint8_t h)
{
    uint8_t *to = SP_PTR(WIN_TO) + ((uint16_t)(tiles_n & 31) << 8);
    const uint8_t *from;
    uint8_t r, c, y, x, v, any = 0;

    ZXN_WRITE_MMU2(PAGE_TILES + (tiles_n >> 5));
    ZXN_WRITE_MMU3(pic->page);
    for (r = 0; r != 16; ++r) {
        y = ty + r;
        from = SP_PTR(WIN_FROM) + pic->off + y * pic->w + tx;
        x = tx;
        for (c = 0; c != 16; ++c, ++x) {
            v = y < h && x < (uint8_t)pic->w ? *from++ : PIC_TRANSPARENT;
            if (v != PIC_TRANSPARENT)
                any = 1;
            *to++ = v;
        }
    }
    empty[tiles_n++] = !any;
}

BANK_ARRAY(uint16_t, source, SHAPES);

void sprites_start(void)
{
    uint8_t type, f, n = 0, k, h, x, y;
    uint16_t p, i;
    pic_t pic;
    shape_t *s = shapes;

    for (type = 1; type != TYPES; ++type) {
        first[type] = n;
        for (f = 0; f != frames[type]; ++f, ++n, ++s) {
            p = unmoved(orig16(orig16(O_TYPES + type * 2) + f * 2));
            /* A pair of jets that nobody has yet shows no flames. */
            source[n] = type == T_PRIZE && f == 6 ? 0 : p;
            for (k = 0; k != n; ++k)
                if (source[k] == source[n])
                    break;
            if (k != n) {
                *s = shapes[k];
                continue;
            }
            for (i = 0;; ++i) {
                pic_get(i, &pic);
                if (pic.src == p - ORIG_FIRST + 2)
                    break;
            }
            h = (uint8_t)pic.h;
            if (!source[n])
                h = 12;
            if (p == 0x8778)
                h = 17;                 /* see size_set in rules.c */
            s->tile = tiles_n;
            s->columns = (uint8_t)(pic.w + 15) >> 4;
            s->rows = (h + 15) >> 4;
            for (y = 0; y != s->rows; ++y)
                for (x = 0; x != s->columns; ++x)
                    tile_cut(&pic, x << 4, y << 4, h);
        }
    }
    for (k = 0; k != TILES_MAX; ++k)
        place[k] = NONE;
    for (k = 0; k != PATTERNS; ++k)
        tile_at[k] = NONE;
}

static uint8_t pattern_of(uint8_t tile)
{
    uint8_t p = place[tile];

    if (p == NONE) {
        do
            hand = (hand + 1) & (PATTERNS - 1);
        while (used[hand] == now_n || used[hand] == (uint8_t)(now_n - 1));
        p = hand;
        if (tile_at[p] != NONE)
            place[tile_at[p]] = NONE;
        tile_at[p] = tile;
        place[tile] = p;
        ZXN_WRITE_MMU3(PAGE_TILES + (tile >> 5));
        /* The interrupt selects a sprite, and that moves the place to write. */
        while (sprites_ready)
            ;
        sp_spr_8bpp_pattern_upload(p, 1, SP_PTR(WIN_FROM) + ((uint16_t)(tile & 31) << 8));
    }
    used[p] = now_n;
    return p;
}

void sprites_new(void)
{
    uint8_t n;

    for (n = 0; n != THINGS; ++n)
        was_type[n] = 0;
}

void sprites_pass(void)
{
    const thing_t *t = things;
    uint8_t n, k, d;

    for (n = 0; n != THINGS; ++n, ++t) {
        k = t->type;
        was_x[n] = is_x[n];
        was_y[n] = is_y[n];
        is_x[n] = t->x;
        is_y[n] = t->y;
        moved[n] = 0;
        if (k && k == was_type[n]) {
            /* A thing that jumps is another thing in the same place. */
            d = is_x[n] - was_x[n] + 16;
            if (d <= 32) {
                d = is_y[n] - was_y[n] + 16;
                moved[n] = d <= 32;
            }
        }
        was_type[n] = k;
    }
}

static uint8_t between(uint8_t a, uint8_t b, uint8_t part)
{
    uint8_t d;

    if (b >= a) {
        d = b - a;
        return a + (uint8_t)(((uint16_t)d * part + 128) >> 8);
    }
    d = a - b;
    return a - (uint8_t)(((uint16_t)d * part + 128) >> 8);
}

void sprites_make(uint16_t part)
{
    const thing_t *t = &things[THINGS - 1];
    const shape_t *s;
    uint8_t *to = sprite_bytes;
    uint8_t n = THINGS, c, r, tile, y, count = 0;
    uint16_t x, tx;
    static uint8_t last;

    ++now_n;
    do {
        --n;
        if (t->type && !(t->type & T_GONE) && frames[t->type]) {
            x = is_x[n];
            y = is_y[n];
            if (moved[n] && part < 256) {
                x = between(was_x[n], x, (uint8_t)part);
                y = between(was_y[n], y, (uint8_t)part);
            }
            s = &shapes[first[t->type] + t->frame];
            tile = s->tile;
            x += 32;
            y += 32;
            for (r = s->rows; r; --r) {
                tx = x;
                for (c = s->columns; c; --c, ++tile, tx += 16)
                    if (!empty[tile] && count != SPRITES_MAX) {
                        *to++ = (uint8_t)tx;
                        *to++ = y;
                        *to++ = tx >> 8;
                        *to++ = 0x80 | pattern_of(tile);
                        ++count;
                    }
                y += 16;
            }
        }
        --t;
    } while (n);
    r = count;
    while (count < last) {
        *to++ = 0;
        *to++ = 0;
        *to++ = 0;
        *to++ = 0;
        ++count;
    }
    last = r;
    sprite_n = count;
    sprites_ready = 1;
}
