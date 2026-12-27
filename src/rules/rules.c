#include <stdint.h>
#include <string.h>

#include "rules/rules.h"

/* The deepest search of the release build takes minutes for this file, and the
 * rules are a small part of the time of a picture. */
#ifdef __SDCC
#pragma max_allocs_per_node 5000
#endif

/* Tables of the original. */
#define O_THINGS      0x9AD0
#define O_LEVELS      0x6CBD
#define O_TYPES       0x777E
#define O_MAGNETS     0x8E06
#define O_PRIZES_EARLY 0x9E6A
#define O_PRIZES_LATE 0x9E8A
#define O_ALIEN_X     0x9F27
#define O_ALIENS      0x9F2B
#define O_LIFE_AT     0x9654
#define O_ZONES       0xABEE
#define O_ZONES_WIDE  0xABFC
#define O_ANGLES      0xAC0A
#define O_SINES       0xAD58
#define O_ROW_SCORES  0xAFE4
#define O_JETS        0x891C
#define O_BIRD        0x8778

static uint8_t last_ball;           /* the ball that moved last */
static uint8_t lift_bat;            /* the bat that has the jets */
static uint16_t prizes;             /* the table of this round */
static uint8_t hit_row, hit_x, hit_y, hit_cell;

/* Things that the routines below work on. */
static thing_t *t, *u;

#define TICK ((uint8_t)clock_)
#define R_LOW ((uint8_t)random_)
#define R_HIGH ((uint8_t)(random_ >> 8))

void random_next(void)
{
    uint8_t v = orig8(random_at);
    uint8_t low = R_LOW + keys + v + 5;
    uint8_t high = R_HIGH + (uint8_t)~v + 0x16;

    /* The original's last addition takes in the low byte of the address. */
    high += (uint8_t)random_at;
    random_ = low | (uint16_t)high << 8;
    random_at = (random_at + 1) & 0x9FFF;
}

/* The size of the picture of t. */
static void size_set(void)
{
    uint16_t p = orig16(orig16(O_TYPES + (uint8_t)(t->type << 1)) + (uint8_t)(t->frame << 1));

    t->columns = orig8(p);
    /* A fault of the original: the bird before this one is a row too high, and
     * its last row is the size of this one. The start-up changes it to 17. */
    t->rows = p == O_JETS ? jets_rows : p == O_BIRD ? 17 : orig8(p + 1);
}

static void sound_set(uint8_t n, uint8_t type, uint8_t a) { sounds[n].type = type; sounds[n].a = a; }

/* The first free sound of 4, or else the last of the 5. */
static void sound_new(uint8_t type, uint8_t a)
{
    uint8_t n = 0;

    while (n != 4 && sounds[n].type)
        ++n;
    sound_set(n, type, a);
}

/* ---- scores ---- */

static uint8_t bcd(uint8_t a, uint8_t b, uint8_t *carry)
{
    uint8_t low = (a & 15) + (b & 15) + *carry, high = (a >> 4) + (b >> 4);

    if (low > 9) {
        low -= 10;
        ++high;
    }
    *carry = 0;
    if (high > 9) {
        high -= 10;
        *carry = 1;
    }
    return high << 4 | low;
}

static void score_add(uint16_t n)
{
    uint8_t *s = mode == DOUBLE_PLAY && side ? other.score : now.score;
    uint16_t p = O_LIFE_AT;
    uint8_t next, carry = 0;

    do
        next = orig8(p++);
    while (next <= s[2]);
    s[0] = bcd(s[0], (uint8_t)n, &carry);
    s[1] = bcd(s[1], n >> 8, &carry);
    s[2] = bcd(s[2], 0, &carry);
    if (s[2] >= next) {
        ++now.lives;
        sound_new(7, 0x20);
    }
    score_new = 1;
}

static void score_block(uint8_t cell, uint8_t row)
{
    uint8_t h = orig8(O_ROW_SCORES + row * 2), l = orig8(O_ROW_SCORES + row * 2 + 1), carry = 0;

    if ((cells[cell] & 15) >= 6) {
        l = bcd(l, l, &carry);
        h = bcd(h, h, &carry);
    }
    score_add((uint16_t)h << 8 | l);
}

/* ---- moving and hitting ---- */

/* Whether two lengths meet, one from a and one from b. */
static uint8_t meet(uint8_t a, uint8_t aw, uint8_t b, uint8_t bw)
{
    uint8_t d = b - a;

    if (b >= a)
        return d < aw;
    return (uint8_t)(0 - d) <= bw;
}

static uint8_t touch(const thing_t *a, const thing_t *b)
{
    return meet(a->x, a->w, b->x, b->w) && meet(a->y, a->h, b->y, b->h);
}

/* The same, but the things go 2 pixels into each other first. */
static uint8_t overlap(const thing_t *a, const thing_t *b)
{
    return meet(a->x, a->w - 2, b->x, b->w - 2) && meet(a->y, a->h - 2, b->y, b->h - 2);
}

static uint8_t at_magnet(const magnet_t *m)
{
    return meet(t->x, t->w, m->x, 15) && meet(t->y, t->h, m->y, 14);
}

static void turn(uint8_t b) { t->angle = ((t->angle ^ b) + 1) & 63; }

static uint8_t keep_top(void)
{
    if (t->y >= 8)
        return 0;
    t->y = 8;
    return 1;
}

static uint8_t keep_left(void)
{
    if (t->x >= 8)
        return 0;
    t->x = 8;
    return 1;
}

static uint8_t keep_right(void)
{
    if ((uint8_t)(t->w + t->x) < 0xF9)
        return 0;
    t->x = 0xF8 - t->w;
    return 1;
}

static void keep_in(void)
{
    keep_top();
    keep_left();
    keep_right();
}

static void walls(void)
{
    if (keep_top())
        turn(0x3F);
    if (keep_left())
        turn(0x1F);
    if (keep_right())
        turn(0x1F);
}

static uint16_t times_speed(uint8_t v)
{
    uint16_t r = (uint16_t)v * t->speed;

    return r;
}

static void move(void)
{
    uint8_t n = t->angle & 15, q = t->angle & 0x30;
    uint8_t a = orig8(O_SINES + n), b = orig8(O_SINES + 16 - n);
    uint16_t dx, dy, p;

    if (q & 0x10) {
        dx = times_speed(b);
        dy = times_speed(a);
    } else {
        dx = times_speed(a);
        dy = times_speed(b);
    }
    if (q == 0x10 || q == 0x20)
        dx = 0 - dx;
    if (q & 0x20)
        dy = 0 - dy;
    p = ((uint16_t)t->x << 8 | t->xf) + dx;
    t->x = p >> 8;
    t->xf = (uint8_t)p;
    p = ((uint16_t)t->y << 8 | t->yf) + dy;
    t->y = p >> 8;
    t->yf = (uint8_t)p;
}

/* The next frame of t. beat counts to it: its two high bits, less one each
 * pass, start again from its low bits. rate has the last frame and the first. */
static void animate(void)
{
    uint8_t b = t->beat, e;

    if (b >= 0x40) {
        t->beat = b - 0x40;
        return;
    }
    e = (t->frame & 0x3F) + 1;
    if (t->rate >> 4 < e)
        e = t->rate & 15;
    t->frame = e;
    size_set();
    t->beat = b | (b << 2 & 0xC0);
}

static void alien_burst(thing_t *a)
{
    a->type = T_BURST;
    a->frame = 0;
    a->beat = 0x50;
    a->rate = 0x90;
    a->x += (uint8_t)(a->columns - 2) * 4;
    a->columns = 2;
    a->rows = 13;
    a->y += 4;
}

static uint8_t alien_there(void)
{
    uint8_t k = things[ALIEN].type & T_KIND;

    return k && k != T_BURST;
}

/* t is a bat or a ball. An alien that it touches bursts. */
static void hit_alien(void)
{
    uint8_t e, a;

    if (!alien_there() || !overlap(t, &things[ALIEN]))
        return;
    alien_burst(&things[ALIEN]);
    if ((t->type & T_KIND) == T_BALL) {
        if (t->angle & 0x10)
            e = R_HIGH & 0x80 ? 0x20 : 0x00;
        else
            e = R_HIGH & 0x80 ? 0x30 : 0x10;
        a = R_HIGH & 0x0C;
        if (!a)
            a = t->angle & 0x0C;
        t->angle = a | e;
        t->beat &= 0x80;
    }
    sound_set(3, 6, 0x30);
    score_add(0x0350);
}

/* ---- blocks ---- */

static void prize_new(void);

#define BLOCK(c) (!(cells[c] & CELL_GONE))

static void block_shine(void)
{
    uint8_t n;

    for (n = 0; n != SHINES; ++n)
        if (!shines[n].stage) {
            shines[n].stage = 1;
            shines[n].cell = hit_cell;
            break;
        }
    sound_set(4, 2, 9);
    sounds[4].b = 0xB0;
}

/* t hits a block when it is on one. hit says so. The block pushes t out at the
 * side where it is less deep, and turns it. */
static void blocks(void)
{
    uint8_t row, top, d, c, l, h, a, b, e, rest, deep, x0, y0, angle0, kind, two, sx, sy;

    hit = 0;
    if (t->y >= 0x80 || (uint8_t)(t->y + t->h) < 0x20)
        return;
    c = 0;
    top = 0x20;
    for (row = 0;; ++row, c += COLUMNS, top += 8) {
        if (row == ROWS)
            return;
        if (top >= t->y ? (uint8_t)(top - t->y) < t->h : (uint8_t)(t->y - top) <= 8)
            break;
    }
    deep = t->y + t->h - top;
    h = top;
    a = t->x - 8;
    l = 8;
    while (a >= 16) {
        a -= 16;
        ++c;
        l += 16;
    }
    rest = a - 16;
    two = 0;
    if (!BLOCK(c)) {
        if (l != 0xE8 && (uint8_t)(t->w + rest) < t->w) {
            two = 1;
            if (BLOCK(c + 1)) {
                ++c;
                l += 16;
                goto found;
            }
        }
        if (h >= 0x78)
            return;
        h += 8;
        if (deep < 8)
            return;
        c += COLUMNS;
        ++row;
        if (!BLOCK(c)) {
            if (!two)
                return;
            l += 16;
            ++c;
            if (!BLOCK(c))
                return;
        }
    }
found:
    hit_row = row;
    hit_cell = c;
    hit_x = l;
    hit_y = h;
    x0 = t->x;
    y0 = t->y;
    /* d: the sides where t can go. 1 left, 2 right, 4 up, 8 down. */
    d = 15;
    if (l == 0xE8 || BLOCK(c + 1))
        d &= ~2;
    if (l == 0x08 || BLOCK(c - 1))
        d &= ~1;
    if (h >= 0x21 && BLOCK(c - COLUMNS))
        d &= ~4;
    if (h < 0x78 && BLOCK(c + COLUMNS))
        d &= ~8;
    kind = t->type & T_KIND;
    angle0 = t->angle;
    b = 0x3F;
    a = 0;
    if ((t->type & 0x3F) != T_SHOT) {
        d &= angle0 < 0x20 ? ~8 : ~4;
        d &= ((angle0 + 0x10) & 0x3F) < 0x20 ? ~2 : ~1;
        a = d;
        while (a & 3 && a & 12) {
            sx = d & 1 ? t->w + t->x - l : l + 16 - t->x;
            sy = d & 4 ? t->h + t->y - h : h + 8 - t->y;
            e = d;
            d &= ~12;
            a = sy >= sx ? d : e & 12;
        }
    }
    if (a & 1) {
        t->x = l - t->w;
        b = 0x1F;
    } else if (a & 2) {
        t->x = l + 16;
        b = 0x1F;
    } else if (a & 4)
        t->y = h - t->h;
    else
        t->y = h + 8;
    turn(b);
    hit = 1;

    if (kind == T_SAUCER || kind == T_BIRD) {
        /* It goes there one pixel at a time. */
        home = t->x | (uint16_t)t->y << 8;
        t->x = x0;
        t->y = y0;
        return;
    }
    if (kind == T_SHOT) {
        t->frame = 2;
        t->rows = 6;
        t->x &= 0xF8;
        t->beat = 0x50;
        t->rate = 0x50;
    } else if (kind != T_BALL)
        return;
    else if (cells[c] & CELL_SOLID) {
        block_shine();
        return;
    }
    two = things[BAT1].kind == 7 || things[BAT2].kind == 7;
    if (!(kind == T_BALL && two) && !(cells[c] & CELL_NEXT)) {
        if (!(cells[c] & CELL_SOLID))
            cells[c] |= CELL_NEXT;
        block_shine();
        return;
    }
    --now.left;
    score_block(c, row);
    if (kind == T_BALL) {
        t->beat &= 0x80;
        if (two) {
            t->x = x0;
            t->y = y0;
            t->angle = angle0;
        }
    }
    if ((R_HIGH & 15) < 5)
        prize_new();
    if (kind != T_SHOT)
        sound_new(1, 4);
    cells[c] |= CELL_GONE;
}

/* ---- prizes ---- */

/* A prize falls from the block that broke. Its kind is not one that would do
 * nothing now. */
static void prize_new(void)
{
    thing_t *p = &things[PRIZE], *keep;
    uint8_t has, k, n;

    if (p->type || (mode == DOUBLE_PLAY && hit_x == 0x78))
        return;
    p->type = T_PRIZE;
    fall = 0;
    p->x = hit_x;
    p->y = hit_y;
    has = mode == DOUBLE_PLAY && hit_x >= 0x80 ? things[BAT2].kind : things[BAT1].kind;
    p->beat = 0xF0;
    p->rate = 0x60;
    p->old_rows = 0;
    p->w = 16;
    p->h = 8;
again:
    random_next();
    k = orig8(prizes + (R_HIGH & 15));
    if (k == has)
        goto again;
    switch (k) {
    case 4:
        for (n = 0; n != 3; ++n)
            if (things[n].type && things[n].speed == 2)
                goto again;
        break;
    case 2:
        if (balls_n != 1)
            goto again;
        break;
    case 5:
        if (life_given)
            goto again;
        break;
    case 6:
        if (things[JETS].type || (now.round >= 6 && R_LOW & 0xC0))
            goto again;
        break;
    case 1:
        if (mode == DOUBLE_PLAY && (things[BAT1].kind == 1 || things[BAT2].kind == 1))
            goto again;
        break;
    }
    p->kind = k;
    p->frame = k;
    keep = t;
    t = p;
    size_set();
    t = keep;
}

static void change_swap(void)
{
    uint8_t c = change2;

    change2 = change;
    change = c;
}

/* Another ball, like the last one that moved. */
static void ball_copy(uint8_t n, const thing_t *from, uint8_t angle)
{
    thing_t *b = &things[n];

    b->x = from->x;
    b->y = from->y;
    b->old_rows = 0;
    b->speed = from->speed;
    b->type = from->type;
    b->frame = from->frame;
    b->angle = angle;
}

/* The bat u gets the prize t. */
static void prize_take(void)
{
    uint8_t k = t->kind, a, d, e;
    thing_t from;

    if (t->frame == PRIZE_BOMB) {
        balls_n = 0;
        return;
    }
    side = u->x & 0x80;
    bounces = 0;
    score_add(0x0400);
    if (k != 5)
        sound_new(12, 2);
    if (!--u->kind)
        change = 0x80;
    fall = (uint16_t)(uint8_t)(0 - ((TICK & 1) + 1)) << 8;
    points_x = (R_LOW & 1) + 1;
    if (!(R_LOW & 0x80))
        points_x = 0 - points_x;
    t->type = T_POINTS;
    t->frame = 0;
    size_set();
    if (k == 6) {
        thing_t *j = &things[JETS];

        j->type = T_JETS;
        j->old_rows = 0;
        lift_bat = u == &things[BAT1] ? BAT1 : BAT2;
        j->x = u->x + (u->w == 0x1C ? 4 : 12);
        j->y = u->y + 6;
        jets_rows = 0x1B;
        lift = 0;
        ++u->kind;
        return;
    }
    u->kind = k;
    if (k == 1)
        change = 1;
    if (k == 0) {
        things[HALF].old_rows = 0;
        u->part = 0x20;
        u->frame = change ? 10 : 0;
        sound_new(9, 0xC0);
        clock_ &= 0xFFFE;
        return;
    }
    if (u->w >= 0x22) {
        things[HALF].old_rows = 0;
        u->part = 0x4E;
        u->frame = 4;
        sound_new(10, 0x10);
        clock_ &= 0xFFFE;
    }
    switch (k) {
    case 8:
        score_add(0x5000);
        break;
    case 9:
        if (alien_there()) {
            alien_burst(&things[ALIEN]);
            sound_set(3, 6, 0x30);
            score_add(0x0350);
        }
        break;
    case 5:
        sound_new(7, 0x20);
        life_given = 1;
        ++now.lives;
        break;
    case 4:
        u->kind = 0xFF;
        things[0].speed = things[1].speed = things[2].speed = 2;
        things[0].rate = (R_LOW & 31) + 31;
        things[1].rate = (R_HIGH & 31) + 31;
        things[2].rate = ((uint8_t)(R_HIGH + R_LOW) & 31) + 31;
        break;
    case 2:
        balls_n = 3;
        u->kind = 0xFF;
        from = things[last_ball];
        a = from.angle & 15;
        d = a == 4 ? 8 : 4;
        e = a == 4 || a == 8 ? 12 : 8;
        ball_copy(things[0].type ? 1 : 0, &from, (from.angle & 0x30) | e);
        ball_copy(things[1].type ? 2 : 1, &from, (from.angle & 0x30) | d);
        break;
    }
}

/* t falls: faster by `more` in each pass, to the speed `most`. */
static void fall_on(uint8_t more, uint8_t most)
{
    uint16_t y;

    fall += more;
    if (fall >> 8 == most)
        fall = (uint16_t)most << 8;
    y = ((uint16_t)t->y << 8 | fall_f) + fall;
    t->y = y >> 8;
    fall_f = (uint8_t)y;
    if (t->y >= 0xC0)
        t->type |= T_GONE;
}

static void prize_move(void)
{
    if (t->y >= 0xA0 && t->y < 0xB0) {
        u = &things[BAT1];
        if (overlap(t, u))
            prize_take();
        else if (mode == DOUBLE_PLAY) {
            u = &things[BAT2];
            if (touch(t, u)) {
                change_swap();
                prize_take();
                change_swap();
            }
        }
    }
    fall_on(8, 2);
}

static void points_move(void)
{
    t->x += points_x;
    keep_left();
    keep_right();
    fall_on(0x28, 0x80);
}

/* ---- the bats ---- */

static void bat_shape(void)
{
    uint8_t c = (t->part & 1) << 1;

    t->x = (t->x + 1) & 0xFC;
    things[HALF].type |= T_GONE;
    t->frame = c * 2 + (t->x >> 2 & 1);
    t->columns = 4 + c;
}

static void bat_move(void)
{
    uint8_t a, b, odd = TICK & 1;
    thing_t *s;

    side = t->x & 0x80;
    if (keys & KEY_LEFT)
        t->x -= 4;
    if (keys & KEY_RIGHT)
        t->x += 4;
    hit_alien();
    a = t->part;
    b = a & 0xC1;
    if (a != 0x41 && a != 0x61 && b != 0x80 && b != 0x81 && (a & 0x40 || !(change & 0x80))) {
        /* It grows or gets smaller, as two halves that move apart. */
        t->frame = 2;
        t->columns = 3;
        things[HALF].type = T_BAT;
        if (!(a & 0x40)) {
            if (odd)
                --t->x;
            keep_in();
            things[HALF].x = (a & 0x1E) + t->x + 8;
            if (odd)
                return;
            t->w += 2;
            a = (a + 2) | 0x20;
            if (a != 0x30) {
                t->part = a;
                return;
            }
            t->part = 0x81;
            t->w = 0x2C;
        } else {
            if (odd)
                ++t->x;
            keep_in();
            a &= 0x3E;
            things[HALF].x = a + t->x + 8;
            if (odd)
                return;
            t->w -= 2;
            if (a >= 2) {
                t->part = (a - 2) | 0x40;
                return;
            }
            t->w = 0x1C;
            t->part = 0x80;
        }
        bat_shape();
        return;
    }
    keep_left();
    keep_right();
    if (change) {
        keep_right();
        if (!(change & 0x40)) {
            /* It starts to become a gun, or a bat again. */
            t->part = (t->part & 0x7D) | 0x41;
            if (change & 0x80) {
                t->frame = 12;
                t->rate = 0xF0;
                change = 0xC0;
            } else {
                t->rate = 0xAA;
                t->frame = 6;
                change = 0x41;
            }
            return;
        }
        if (odd)
            animate();
        beep(1, 0xC8);
        if (t->frame != (change & 0x80 ? 0 : 10))
            return;
        change = 0;
        if (t->part & 0x20) {
            t->part = 0x22;
            return;
        }
        t->part = 0x80;
    }
    t->frame = (t->part & 1) << 2 | (t->x >> 2 & 1);
    if (t->kind != 1)
        return;
    t->frame += 10;
    if (gun_side >= 2) {
        gun_side -= 2;
        return;
    }
    if (!(keys & KEY_FIRE))
        return;
    s = &things[SHOT];
    if (s->type && (++s)->type)
        return;
    s->type = T_SHOT;
    s->frame = 0;
    s->rows = 8;
    s->x = t->x + 12;
    s->y = 0xAC;
    s->old_rows = 0;
    s->part = 0;
    gun_side = ((uint8_t)~gun_side & 1) + 0x16;
    sound_new(11, 2);
}

/* In double play each bat stays in its half. */
static void bats_apart(void)
{
    thing_t *b = &things[BAT1];

    if ((uint8_t)(b->w + b->x) >= 0x80) {
        b->x = 0x80 - b->w;
        if (b->w == 0x1C || b->w == 0x2C)
            b->frame |= 1;
    }
    b = &things[BAT2];
    if (b->x < 0x80) {
        b->x = 0x80;
        b->frame &= ~1;
    }
}

/* ---- the balls ---- */

/* Where a ball meets the bat u gives its new angle. */
static void ball_angle(uint8_t v)
{
    uint16_t p = O_ANGLES + (v & 3) * 6;
    uint8_t a = 4;

    /* A bat gives an angle that is a multiple of 4. Only a magnet gives others,
     * and the original would stop here. */
    if (t->angle & 3)
        return;
    while (a != t->angle) {
        ++p;
        a += 4;
        if (a == 0x10)
            a += 4;
    }
    t->angle = orig8(p);
}

static void ball_bat(void)
{
    uint8_t a;
    uint16_t p;

    if (t->y < 0x98 || t->old_y >= 0xAA)
        return;
    u = &things[BAT1];
    if (!touch(t, u)) {
        if (mode != DOUBLE_PLAY)
            return;
        u = &things[BAT2];
        if (!touch(t, u))
            return;
    }
    t->beat = (t->beat & 0x7F) | (u->x & 0x80);
    sound_new(3, 0);
    if (u->kind == 3 && u->w == 0x1C) {
        a = t->x >= u->x ? (t->x - u->x) & 0xFC : 0;
        if (a >= 0x19)
            a = 0x18;
        t->part = (t->part & 0x80) | a;
        t->kind = 0xB0;
        t->y = 0xA7;
        return;
    }
    t->y = 0xA6;
    t->beat &= 0x80;
    p = u->w == 0x1C ? O_ZONES : O_ZONES_WIDE;
    a = t->x + 3;
    if (a >= u->x) {
        a -= u->x;
        while (a >= orig8(p))
            p += 2;
    }
    a = orig8(p + 1);
    if (a & 4) {
        turn(0x1F);
        ball_angle(a);
        turn(0x1F);
    } else
        ball_angle(a);
}

static void ball_end(void)
{
    t->part |= 0x80;
    t->frame = t->x & 7;
    if (t->y < 0xC0)
        return;
    pulls[last_ball].wait = 0;
    pulls[last_ball].turn = 0;
    t->type |= T_GONE;
    --balls_n;
}

static void ball_hits(void)
{
    ball_bat();
    blocks();
    hit_alien();
    ball_end();
}

/* A bat that catches holds the ball t. Returns 0 when it does not. */
static uint8_t ball_held(void)
{
    uint8_t a, k;
    thing_t *b = &things[BAT1];

    if (!t->kind)
        return 0;
    k = keys;
    a = --t->kind;
    if (a && mode == DOUBLE_PLAY && (t->x >= 0x88 || (t->x >= 0x80 && (t->part & 0x7F) < 10))) {
        b = &things[BAT2];
        k = keys2;
    }
    if (a && !(k & KEY_FIRE) && (b->kind & 0x7F) == 3) {
        t->x = (t->part & 0x7F) + b->x;
        t->y = 0xA7;
        keep_in();
        ball_end();
        return 1;
    }
    t->kind = 0;
    if (b->kind & 0x80)
        b->kind = 0xFF;
    a = (t->part & 0x7F) + 0x24;
    if (a == 0x30)
        a = 0x34;
    t->angle = a;
    t->part &= 0x80;
    t->y = 0xA6;
    t->beat &= 0x80;
    sound_new(4, 2);
    ball_end();
    return 1;
}

static void ball_move(void)
{
    pull_t *p = &pulls[last_ball];
    magnet_t *m;
    uint8_t a, b, c, n;

    side = t->beat & 0x80;
    ++balls_seen;
    if (p->wait)
        --p->wait;
    else if (p->turn) {
        /* A magnet turns the ball. When it lets go, the angle is a multiple of
         * 4 again, and not one of the four straight ways. */
        b = t->angle = (p->turn + t->angle) & 63;
        c = (b + 2) & 0x3C;
        if (!(c & 15))
            c = (b & 0x0C ? c - 4 : c + 4) & 63;
        p->to = c;
        m = &magnets[p->magnet];
        if (!(m->frame & 1) && at_magnet(m)) {
            move();
            keep_in();
            a = t->angle;
            t->angle = c;
            ball_hits();
            if (t->angle == c)
                t->angle = a;
            return;
        }
        p->wait = 2;
        p->turn = 0;
        t->angle = c;
        goto free;
    } else
        for (n = 0, m = magnets; n != magnets_n; ++n, ++m)
            if (!(m->frame & 1) && at_magnet(m)) {
                p->magnet = n;
                p->wait = 0;
                b = ((t->angle + 0x10) & 63) >= 0x20 ? 0xFE : 0;
                if ((uint8_t)(m->y + 4) >= t->y)
                    b ^= 0xFE;
                p->turn = 0xFF ^ b;
                break;
            }
    if (ball_held())
        return;
    c = TICK;
    if (!(c & 3)) {
        /* A ball that hits nothing for long changes its angle. */
        ++t->beat;
        if ((t->beat & 0x7F) == 0x7F) {
            t->beat &= 0x80;
            a = (t->angle + 4) & 15;
            if (!a)
                a = 4;
            t->angle = (t->angle & 0x30) | a;
        }
        if (!(c & 7) && ++t->rate == 0x94) {
            t->rate = 0;
            if (t->speed != 6)
                ++t->speed;
        }
    }
free:
    move();
    a = t->angle;
    walls();
    if (t->angle != a)
        sound_new(3, 0);
    ball_hits();
}

/* ---- the rest ---- */

static void shot_move(void)
{
    side = t->x & 0x80;
    ++balls_seen;
    if (t->frame >= 2) {
        t->x &= 0xF8;
        animate();
        if (t->frame)
            return;
    } else {
        t->frame ^= 1;
        t->y -= 6;
        if (t->y >= 3 && t->y < 0xFA) {
            blocks();
            if (!alien_there() || !overlap(t, &things[ALIEN]))
                return;
            alien_burst(&things[ALIEN]);
            t->frame = 2;
            t->rows = 6;
            t->beat = 0x50;
            t->rate = 0x50;
            t->x &= 0xF8;
            sound_set(3, 6, 0x30);
            score_add(0x0350);
            return;
        }
    }
    t->type |= T_GONE;
    gun_side &= 1;
}

static void jets_move(void)
{
    uint16_t v, y;

    t->frame = TICK & 1;
    size_set();
    v = lift - 0x20;
    if (TICK >= 0x38)
        lift = v;
    y = ((uint16_t)t->y << 8 | lift_f) + v;
    lift_f = (uint8_t)y;
    t->y = y >> 8;
    things[BAT1].y = things[BAT2].y = t->y - 6;
}

static void spark_move(void)
{
    move();
    if (t->y < 0xC0) {
        walls();
        if (--t->part)
            return;
        if (t->frame != 4) {
            ++t->frame;
            size_set();
            t->kind >>= 1;
            t->part = t->kind + 1;
            return;
        }
    }
    t->type |= T_GONE;
}

static void alien_new(void)
{
    thing_t *a = &things[ALIEN], *keep;
    uint16_t p = now.round & 1 ? O_ALIENS + 6 : O_ALIENS;

    if (now.level == 4 || things[BAT1].kind == 9 || things[BAT2].kind == 9 || now.left >= 0x2C || a->type)
        return;
    memset(a, 0, sizeof(thing_t));
    a->type = orig8(p);
    a->beat = orig8(p + 1);
    a->rate = orig8(p + 2);
    a->w = orig8(p + 3);
    a->h = orig8(p + 4);
    a->speed = orig8(p + 5);
    a->x = orig8(O_ALIEN_X + (R_LOW & 3));
    a->angle = 0x10;
    a->kind = 0x10;
    home = 0;
    keep = t;
    t = a;
    size_set();
    t = keep;
}

static void bomb_new(void)
{
    thing_t *p = &things[PRIZE];

    if (p->type || (uint8_t)(R_HIGH + R_LOW) & 63)
        return;
    p->old_rows = 0;
    if ((uint8_t)(t->y + 8) >= 0xC0)
        return;
    p->y = t->y + 8;
    p->type = T_PRIZE;
    p->x = t->x + 8;
    p->frame = PRIZE_BOMB;
    p->w = p->h = 8;
    p->columns = 2;
    p->rows = 16;
    fall = 0;
}

static void alien_move(void)
{
    uint8_t l, h;

    if (t->y < 8) {
        ++t->y;
        return;
    }
    bomb_new();
    h = home >> 8;
    if (h) {
        l = (uint8_t)home;
        if (l < 16) {
            l = 16;
            home = l | (uint16_t)h << 8;
        }
        if (t->x > l)
            --t->x;
        else if (t->x < l)
            ++t->x;
        if (t->y > h)
            --t->y;
        else if (t->y < h)
            ++t->y;
        else if (t->x == l)
            home = 0;
    } else {
        if (!(TICK & 3)) {
            l = t->angle - t->kind;
            if (!l)
                t->kind = R_LOW & 63;
            else
                t->angle = (l & 0x20 ? t->angle + 1 : t->angle - 1) & 63;
        }
        move();
        blocks();
        keep_in();
    }
    if (t->y >= 0xC0) {
        t->type |= T_GONE;
        return;
    }
    animate();
    if (hit)
        t->kind = R_LOW & 63;
}

static void burst_move(void)
{
    t->rate = 0x90;
    animate();
    if ((t->frame & 0x3F) == 9)
        t->type |= T_GONE;
}

static void things_move(void)
{
    uint8_t n;

    for (n = 0; n != THINGS; ++n) {
        t = &things[n];
        switch (t->type & T_KIND) {
        case T_BALL: last_ball = n; ball_move(); break;
        case T_PRIZE: prize_move(); break;
        case T_SHOT: shot_move(); break;
        case T_JETS: jets_move(); break;
        case T_SPARK: spark_move(); break;
        case T_SAUCER:
        case T_BIRD: alien_move(); break;
        case T_BURST: burst_move(); break;
        case T_POINTS: points_move(); break;
        }
    }
}

static void shines_move(void)
{
    uint8_t n;

    for (n = 0; n != SHINES; ++n)
        if (shines[n].stage)
            shines[n].stage = cells[shines[n].cell] & CELL_GONE ? 0 : (shines[n].stage + 1) & 15;
}

/* What is below the screen goes. A ball that smashes gets its own frame, and
 * after a time it is a common ball again. */
static void things_view(uint8_t draw)
{
    uint8_t n, *k1 = &things[BAT1].kind, *k2 = &things[BAT2].kind;

    for (n = 0; n != THINGS; ++n)
        if (things[n].type && things[n].y >= 0xC0)
            things[n].type |= T_GONE;
    if (!draw || (*k1 != 7 && *k2 != 7))
        return;
    for (n = 0; n != 3; ++n) {
        if (things[n].type != T_BALL)
            continue;
        things[n].frame = BALL_SMASH;
        things[n].part &= 0x7F;
        if (!(TICK & 1) && ++bounces >= 0xF8) {
            if (*k1 == 7)
                *k1 = 0xFF;
            if (*k2 == 7)
                *k2 = 0xFF;
        }
        if (*k1 != 7 && *k2 != 7)
            break;
    }
}

void pass_end(void)
{
    uint8_t n, l;

    for (n = 0, t = things; n != THINGS; ++n, ++t) {
        if (!t->type)
            continue;
        if (t->type & T_GONE)
            t->type = 0;
        l = t->x;
        if (t->old_rows && t->old_x < l)
            l = t->old_x;
        if (l >= 0xF8)
            continue;
        t->old_x = t->x;
        t->old_y = t->y;
        t->old_columns = t->columns;
        t->old_rows = t->rows;
    }
}

static void things_gone(void)
{
    uint8_t n;

    for (n = 0; n != THINGS; ++n)
        if (things[n].type)
            things[n].type |= T_GONE;
}

static void magnet_switch(void)
{
    uint8_t n;

    if (!magnets_n)
        return;
    do {
        random_next();
        n = R_LOW & 3;
    } while (n >= magnets_n);
    magnets[n].frame ^= 1;
    magnet_beep();
}

uint8_t pass_play(void)
{
    uint8_t k;

    if (R_HIGH == 0x99)
        magnet_switch();
    balls_seen = 0;
    test_pass();
    keys = keys_read(0);
    ++clock_;
    alien_new();
    random_next();
    t = &things[BAT1];
    bat_move();
    if (mode == DOUBLE_PLAY) {
        change_swap();
        k = keys;
        keys = keys2 = keys_read(1);
        t = &things[BAT2];
        bat_move();
        keys = k;
        bats_apart();
        change_swap();
    }
    things_move();
    shines_move();
    if (things[JETS].type)
        return PASS_LIFT;
    if (!balls_n || !now.left) {
        k = things[JETS].type;
        things_gone();
        things[JETS].type = k;
        pass_end();
        return now.left ? PASS_DEAD : PASS_CLEAR;
    }
    things_view(1);
    return PASS_ON;
}

void dead_start(void)
{
    uint8_t n, c, a = 0x1B, apart = things[BAT2].x - things[BAT1].x;

    sound_set(0, 8, 0x3D);
    life_given = 0;
    c = things[BAT1].x + (things[BAT1].w >> 1) - 12;
    for (n = 0, t = things; n != 10; ++n, ++t) {
        t->kind = t->part = 0x18;
        t->w = 8;
        t->h = 7;
        t->columns = 2;
        t->rows = 11;
        t->old_rows = 0;
        t->frame = 0;
        t->type = T_SPARK;
        t->x = c;
        t->y = 0xAE;
        t->angle = a;
        t->speed = 2;
        a = (a + 5) & 63;
        c += 3;
        if (n & 1 && mode == DOUBLE_PLAY)
            t->x += apart;
    }
}

uint8_t pass_dead(void)
{
    if (!things[1].type)
        return 0;
    random_next();
    things_move();
    shines_move();
    things_view(!(things[1].type & T_GONE));
    return 1;
}

void lift_start(void)
{
    things_gone();
    things[lift_bat].type = T_BAT;
    things[JETS].type = T_JETS;
    sounds[0].type = 5;
    clock_ &= 0xFF00;
}

void pass_lift(uint8_t first)
{
    if (!first) {
        ++*(uint8_t *)&clock_;          /* the low byte alone */
        random_next();
        things_move();
        shines_move();
    }
    things_view(1);
}

void bonus_start(void) { side = 0; }

void bonus_cell(uint8_t cell)
{
    if (cells[cell] & (CELL_GONE | CELL_SOLID))
        return;
    score_block(cell, cell / COLUMNS);
    side ^= 1;
}

void sounds_run(void)
{
    sound_t *s = sounds;
    uint8_t n, a;

    for (n = 0; n != SOUNDS; ++n, ++s) {
        a = s->a;
        switch (s->type) {
        case 1: beep(8, 0x44); s->a = a - 1; s->type = 0; break;
        case 2: beep(24, 0x30); s->type = 0; break;
        case 3: beep(4, 0x66); s->type = 0; break;
        case 4: noise(9, 0x14); s->type = 0; break;
        case 5: beep(1, s->b); s->b += 3; break;
        case 6:
            beep(1, (R_LOW & 63) + a);
            s->a = a += 8;
            if (a == 0xA1)
                s->type = 0;
            else if (a == 0x60)
                s->a = 0x21;
            break;
        case 7:
            if (!(a & 3))
                beep(3, a + 0x14);
            s->a = a -= 2;
            if (!a)
                s->type = 0;
            break;
        case 8: sweep(2, (a >> 2) + 0x20); ++s->a; break;
        case 9:
            if (change)
                break;
            beep(1, a);
            s->a = a -= 11;
            if (a < 16)
                s->type = 0;
            break;
        case 10:
            beep(1, a);
            s->a = a += 11;
            if (a >= 0xC1)
                s->type = 0;
            break;
        case 11: noise(4, 0x0F); s->type = 0; break;
        case 12: sweep(10, 0x30); s->type = 0; break;
        }
    }
}

/* ---- rounds and players ---- */

static void level_load(void)
{
    uint16_t p = orig16(O_LEVELS + now.level * 2);
    uint8_t n, v;

    now.left = 0;
    for (n = 0; n != CELLS; ++n) {
        v = orig8(p++);
        if (v != 0xC0 && !(v & CELL_SOLID)) {
            v &= 15;
            if (v < 6)
                v |= CELL_NEXT;
            ++now.left;
        }
        cells[n] = v;
    }
}

void game_new(void)
{
    memset(now.score, 0, 3);
    now.lives = 3;
    serve_x = 0xC0;
    now.level = now.round = 0;
    player_two = 0;
    level_load();
    memcpy(other_cells, cells, CELLS);
    memcpy(&other, &now, 7);
    if (mode == ONE_PLAYER)
        other.lives = 0;
}

void round_magnets(void)
{
    uint16_t p = orig16(O_MAGNETS + now.level * 2);
    uint8_t n;

    magnets_n = orig8(p++);
    for (n = 0; n != magnets_n; ++n) {
        magnets[n].x = orig8(p++) + 5;
        magnets[n].y = orig8(p++) + 5;
        random_next();
        magnets[n].frame = R_LOW & 1 ? 6 : 7;
    }
}

void round_start(void)
{
    uint8_t *p = (uint8_t *)things, n;

    serve_x ^= 0x88;
    jets_rows = 0x0C;
    for (n = 0; n != THINGS * 22; ++n)
        p[n] = orig8(O_THINGS + n);
    change = change2 = keys = keys2 = 0;
    balls_n = 1;
    if (mode == DOUBLE_PLAY) {
        things[BAT2].type = T_BAT;
        things[BAT1].x = 0x38;
        things[BAT2].x = 0xB0;
        things[0].x = serve_x;
        if (serve_x == 0xC0) {
            things[0].beat |= 0x80;
            things[BAT2].kind = 0x83;
        }
    }
    things[0].kind = 0xC0;
    things[0].part = 0x8C;
    things[0].angle = 8;
    things[0].speed = 3;
    things[BAT1].kind = 0x83;
    prizes = now.round >= 6 ? O_PRIZES_LATE : O_PRIZES_EARLY;
    memset(pulls, 0, sizeof(pulls));
    memset(sounds, 0, sizeof(sounds));
    memset(shines, 0, sizeof(shines));
}

void round_next(void)
{
    ++now.round;
    if (++now.level == 15)
        now.level = 0;
    level_load();
}

void players_turn(void)
{
    player_t p = now;

    now = other;
    other = p;
    player_two ^= 1;
}

void players_swap(void)
{
    uint8_t n, c;

    if (!other.lives)
        return;
    for (n = 0; n != CELLS; ++n) {
        c = cells[n];
        cells[n] = other_cells[n];
        other_cells[n] = c;
    }
    players_turn();
}
