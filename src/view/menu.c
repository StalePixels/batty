/* The menu, the high scores, and the end of a game. */
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>

#include "view/view.h"
#include "game/ramps.h"

#define NAMES       10
#define NAME        5
#define COLOUR_BOX  208             /* an index of the program's own */
/* 0xE3 is transparent on Layer 2. This is the colour next to it. */
#define MAGENTA     0xE2
#define RED         0xE0

/* Times of the original in frames of 1/50 second */
#define MENU_TIME   301             /* until the high scores, */
#define SCORES_TIME 533             /* and back */
#define KEY_AGAIN   5               /* A and B, while they are down */
#define BLINK       47              /* in tenths of a frame */

uint8_t best[3];

typedef struct { uint8_t digits[6], name[NAME]; } entry_t;
BANK_ARRAY(entry_t, table, NAMES);
static uint8_t box_colour;

/* Address of line n of the table, and of the score in it. */
static uint16_t line_at(uint8_t n)
{
    return O_TEXT_SCORES + 9 * 6 + 7 + n * 18;
}

void scores_start(void)
{
    uint8_t n, i;
    uint16_t a;

    for (n = 0; n != NAMES; ++n) {
        a = line_at(n) + 4;
        for (i = 0; i != 6; ++i)
            table[n].digits[i] = orig8(a + i);
        for (i = 0; i != NAME; ++i)
            table[n].name[i] = orig8(a + 9 + i);
    }
    best[0] = best[1] = 0;
    best[2] = 0x10;
}

void best_update(const uint8_t *score)
{
    uint8_t n = 3;

    while (n--)
        if (score[n] != best[n]) {
            if (score[n] > best[n])
                memcpy(best, score, 3);
            return;
        }
}

/* A new black screen with a frame around it. */
static void frame_start(uint8_t colour)
{
    screen_hidden();
    box_fill(0, 0, 256, 192, 0);
    box_fill(0, 0, 256, 2, COLOUR_BOX);
    box_fill(0, 190, 256, 2, COLOUR_BOX);
    box_fill(0, 2, 2, 188, COLOUR_BOX);
    box_fill(254, 2, 2, 188, COLOUR_BOX);
    sprites_hide();
    box_colour = colour;
}

/* Shows the screen of frame_start, with its colours. */
static void frame_show(void)
{
    screen_show();
    palette_use(PAL_MENU);
    palette_use(PAL_COMMON);
    colour_set(COLOUR_BOX, box_colour);
}

static void digits_line(uint8_t x, uint8_t y, const uint8_t *score, uint8_t ramp)
{
    uint8_t i, d;

    for (i = 0; i != 6; ++i, x += 8) {
        d = score[2 - (i >> 1)];
        letter_draw(x, y, i & 1 ? d & 15 : d >> 4, ramp);
    }
}

static uint8_t control_y(uint8_t c) { return 0x6C - 15 + (c << 4); }

static void control_draw(uint8_t player, uint8_t on)
{
    uint8_t x = player ? 0xB8 : 0x28, y = control_y(player ? other.control : now.control);

    if (on)
        pic_draw(player ? PIC_MENU_CONTROL2 : PIC_MENU_CONTROL1, x, y);
    else
        box_fill(x, y, 32, 16, 0);
}

/* The words of the kind of game that is chosen are white and go on and off. */
static void mode_draw(uint8_t n, uint8_t ramp)
{
    uint16_t a = O_TEXT_MENU + 36;
    uint8_t x, y, i, len, k;

    for (k = n; k; --k)
        a += 4 + (orig8(a + 3) & 63);
    x = orig8(a) + 32;
    y = orig8(a + 1);
    len = (orig8(a + 3) & 63) - 4;
    if (!ramp) {
        box_fill(x, y - 5, 88, 6, 0);
        return;
    }
    for (i = 0; i != len; ++i, x += 8)
        letter_draw(x, y, orig8(a + 8 + i), ramp);
}

static void menu_screen(void)
{
    uint16_t a = O_TEXT_MENU;
    uint8_t n;

    frame_start(MAGENTA);
    for (n = 0; n != 15; ++n)
        if (n == 2 || n == 3) {
            digits_line(orig8(a), orig8(a + 1), n == 2 ? now.score : other.score, MENU_WHITE_DIM);
            a += 10;
        } else
            a = text_draw(a, RAMP_OWN);
    pic_draw(PIC_MENU_PLAYER1, 0x18, 0x47 - 12);
    pic_draw(PIC_MENU_PLAYER2, 0xC8, 0x47 - 12);
    control_draw(0, 1);
    control_draw(1, 1);
    frame_show();
}

static void scores_draw(void)
{
    uint16_t a = O_TEXT_SCORES;
    uint8_t n, i, x, y, ramp;

    for (n = 0; n != 10; ++n)
        a = text_draw(a, RAMP_OWN);
    for (n = 0; n != NAMES; ++n) {
        a = line_at(n);
        x = orig8(a);
        y = orig8(a + 1);
        ramp = menu_ramp(orig8(a + 2));
        for (i = 0; i != 6; ++i)
            letter_draw(x + i * 8, y, table[n].digits[i], ramp);
        for (i = 0; i != NAME; ++i)
            letter_draw(x + 72 + i * 8, y, table[n].name[i], ramp);
    }
}

static void scores_screen(void)
{
    uint16_t a = line_at(NAMES);

    frame_start(RED);
    scores_draw();
    a = text_draw(a, RAMP_OWN);
    text_draw(a, RAMP_OWN);
    frame_show();
}

/* The high scores, until a key or the end of their time. Key 0 starts a game,
 * and the result is then 1. */
static uint8_t scores_show(void)
{
    uint16_t n;

    scores_screen();
    for (n = SCORES_TIME; n; --n) {
        frames_wait(1);
        if (row_read(0xEF) & 1)
            return 1;
        if (row_read(0x00))
            return 0;
    }
    return 0;
}

void *menu_run(void)
{
    uint16_t time;
    uint8_t wait1, wait2, k, blink, on, n;

    for (;;) {
        menu_screen();
        wait1 = wait2 = 0;
        blink = 0;
        on = 1;
        mode_draw(mode, MENU_WHITE);
        for (time = MENU_TIME; time; --time) {
            frames_wait(1);
            random_step();
            blink += 10;
            if (blink >= BLINK) {
                blink -= BLINK;
                on ^= 1;
                mode_draw(mode, on ? MENU_WHITE : 0);
            }
            k = row_read(0xF7);
            n = k & 1 ? ONE_PLAYER : k & 4 ? DOUBLE_PLAY : k & 2 ? TWO_PLAYERS : mode;
            if (n != mode) {
                mode_draw(mode, 0);
                mode_draw(mode, MENU_GREEN);
                mode = n;
                mode_draw(mode, 0);
                mode_draw(mode, MENU_WHITE);
            }
            if (wait1)
                --wait1;
            else if (row_read(0xFD) & 1) {
                control_draw(0, 0);
                now.control = (now.control + 1) & 3;
                control_draw(0, 1);
                wait1 = KEY_AGAIN;
                rise_beep(0x40, 0, 0x80);
            }
            if (wait2)
                --wait2;
            else if (row_read(0x7F) & 0x10) {
                control_draw(1, 0);
                other.control = (other.control + 1) & 3;
                control_draw(1, 1);
                wait2 = KEY_AGAIN;
                rise_beep(0x40, 0, 0x80);
            }
            if (row_read(0xEF) & 1)
                return 0;
        }
        if (scores_show())
            return 0;
    }
}

/* ---- the end of a game ---- */

void *view_over(void)
{
    uint16_t a;
    uint8_t x, y;

    screen_hidden();
    box_fill(0, 0, 256, 192, 0);
    sprites_hide();
    box_colour = 0;
    a = text_draw(O_TEXT_OVER, RAMP_OWN);
    if (mode == DOUBLE_PLAY)
        text_draw(O_TEXT_BOTH, RAMP_OWN);
    else {
        text_draw(a, RAMP_OWN);
        x = orig8(a) + 64;
        y = orig8(a + 1);
        box_fill(x, y - 5, 8, 6, 0);
        letter_draw(x, y, player_two + 1, MENU_WHITE);
    }
    frame_show();
    return 0;
}

static void name_letter(uint8_t x, uint8_t y, uint8_t letter)
{
    box_fill(x, y - 5, 8, 6, 0);
    letter_draw(x, y, letter, MENU_WHITE);
}

/* A player with a high score gives five letters: left and right change one,
 * fire goes on to the next. */
void *menu_name(void)
{
    uint8_t digits[6], n, i, at, letter, x, y, high, low, k;
    uint16_t a;

    best_update(now.score);
    for (i = 0; i != 6; ++i) {
        k = now.score[2 - (i >> 1)];
        digits[i] = i & 1 ? k & 15 : k >> 4;
    }
    for (at = NAMES; at; --at)
        if (memcmp(digits, table[at - 1].digits, 6) <= 0)
            break;
    if (at == NAMES)
        return 0;
    for (n = NAMES - 1; n != at; --n)
        table[n] = table[n - 1];
    memcpy(table[at].digits, digits, 6);
    memset(table[at].name, LETTER_SPACE, NAME);
    table[at].name[0] = 10;

    frame_start(RED);
    scores_draw();
    a = text_draw(O_TEXT_ENTER, RAMP_OWN);
    text_draw(a, RAMP_OWN);
    name_letter(orig8(O_TEXT_ENTER) + 72, orig8(O_TEXT_ENTER + 1), player_two + 1);
    a = line_at(at);
    x = orig8(a) + 72;
    y = orig8(a + 1);
    name_letter(x, y, 10);
    frame_show();

    letter = 10;
    for (i = 0;;) {
        frames_wait(1);
        k = control_read(now.control);
        if (k & KEY_FIRE) {
            noise_beep(0xFF, 0x3F);
            if (++i == NAME)
                break;
            x += 8;
            table[at].name[i] = 10;
            name_letter(x, y, 10);
            while (control_read(now.control) & KEY_FIRE)
                frames_wait(1);
            letter = 10;
            continue;
        }
        k &= KEY_LEFT | KEY_RIGHT;
        if (!k || k == (KEY_LEFT | KEY_RIGHT))
            continue;
        if (k == KEY_RIGHT)
            letter = letter == 0x27 ? 0 : letter + 1;
        else
            letter = letter ? letter - 1 : 0x27;
        table[at].name[i] = letter;
        name_letter(x, y, letter);
        high = 0xE0;
        low = 0x60;
        for (n = 7; n; --n) {
            fall_beep(32, high, low);
            high += 32;
            low -= 32;
            wave_room();
        }
        wave_drain();
        frames_wait(2);
    }
    scores_screen();
    wave_drain();
    frames_wait(150);
    return 0;
}
