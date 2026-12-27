/* Start-up, then the game: the order of its scenes, and the time. */
#include <stdint.h>
#include <arch/zxn.h>
#include <intrinsic.h>

#include "mem/mem.h"
#include "game/game.h"

#define VIEW    SP_BANK16(BANK_VIEW)
#define RULES   SP_BANK16(BANK_RULES)
/* The rules have results of 8 or 16 bits. They come back in the same registers
 * as a pointer. */
#define FN      (sp_far16_fn_t)
#define FN_N    (sp_far16_u8_fn_t)

/* The time since the last pass, and how long that pass takes, in 1/256 of a
 * frame of the original. */
static uint16_t elapsed;
uint16_t pass_time;
static uint8_t third;

static void time_start(void)
{
    elapsed = 0;
    pass_time = PACE_FRAME;
}

/* The next picture of a scene. The place of a thing goes from the last pass to
 * this one as the time goes. At 50 Hz with a pass in each frame that is the
 * place of the pass itself. */
static void picture(void)
{
    uint16_t part = elapsed + (hz60 ? 43 : 256);

    part = part >= pass_time ? 256 : (uint16_t)(((uint32_t)part << 8) / pass_time);
    sp_far16_ptr(view_make, (void *)part, VIEW);
    tick_wait();
    sp_far16(view_draw, VIEW);
    if (!hz60)
        elapsed += 256;
    else {
        elapsed += 213;
        if (++third == 3) {
            third = 0;
            ++elapsed;
        }
    }
}

/* What a pass ends with: its sounds, and its time. */
static void pass_done(uint8_t what)
{
    sound_time = 0;
    sp_far16(FN sounds_run, RULES);
    wave_end();
    pass_time = (uint16_t)sp_far16_u8(FN_N pace, what, RULES);
    sp_far16(view_pass, VIEW);
    sp_far16(FN pass_end, RULES);
}

/* Any of the keys 1 to 4 stops the game, and starts it again. */
static void pause(void)
{
    if (!(row_read(0xF7) & 15))
        return;
    wave_stop();
    while (row_read(0xF7) & 15)
        tick_wait();
    while (!(row_read(0xF7) & 15))
        tick_wait();
    while (row_read(0xF7) & 15)
        tick_wait();
}

/* A round, to its end. Returns what ended it. */
static uint8_t play(void)
{
    uint8_t r;

    sp_far16(FN round_magnets, RULES);
    sp_far16(view_round, VIEW);
    sp_far16(FN round_start, RULES);
    frames_wait(60);
    for (r = 0; r != 8; ++r) {
        sp_far16_u8(view_shine, r, VIEW);
        if (r == 5 && now.left) {
            beep(24, 0x30);
            wave_end();
        }
        frames_wait(2);
    }
    sp_far16(view_begin, VIEW);
    time_start();
    for (;;) {
        r = (uint8_t)(uint16_t)sp_far16(FN pass_play, RULES);
        if (r != PASS_ON)
            return r;
        pass_done(PACE_PLAY);
        do
            picture();
        while (elapsed < pass_time);
        elapsed -= pass_time;
        pause();
    }
}

static void fly(void)
{
    uint8_t n;

    sp_far16(FN lift_start, RULES);
    time_start();
    for (n = 1;; n = 0) {
        sp_far16_u8(FN_N pass_lift, n, RULES);
        pass_done(PACE_LIFT);
        if (lift_done())
            break;
        do
            picture();
        while (elapsed < pass_time);
        elapsed -= pass_time;
        pause();
    }
    /* Points for each block that is left. The original looks at five or six
     * cells in a frame. */
    sp_far16(FN bonus_start, RULES);
    for (n = 0; n != CELLS; ++n) {
        sp_far16_u8(FN_N bonus_cell, n, RULES);
        sp_far16(FN sounds_run, RULES);
        wave_end();
        if (n % 5 == 4)
            picture();
    }
}

static void dead(void)
{
    sp_far16(FN dead_start, RULES);
    sp_far16(view_pass, VIEW);
    time_start();
    while ((uint8_t)(uint16_t)sp_far16(FN pass_dead, RULES)) {
        pass_done(PACE_DEAD);
        do
            picture();
        while (elapsed < pass_time);
        elapsed -= pass_time;
        pause();
    }
    sprites_hide();
    frames_wait(45);
}

/* A game, to the end of its last player. */
static void game(void)
{
    uint8_t r;

    sp_far16(FN game_new, RULES);
    for (;;) {
        r = play();
        if (r != PASS_DEAD) {
            if (r == PASS_LIFT)
                fly();
            if (!now.left) {
                sp_far16(FN sounds_run, RULES);
                wave_end();
            }
            sp_far16(FN round_next, RULES);
            frames_wait(30);
            continue;
        }
        dead();
        if (--now.lives) {
            if (mode == TWO_PLAYERS)
                sp_far16(FN players_swap, RULES);
            continue;
        }
        frames_wait(30);
        sp_far16(view_over, VIEW);
        frames_wait(180);
        sp_far16(menu_name, VIEW);
        if (mode == DOUBLE_PLAY) {
            /* The second player's score, with the second player's keys. */
            sp_far16(FN players_turn, RULES);
            sp_far16(menu_name, VIEW);
            sp_far16(FN players_turn, RULES);
        }
        if (mode != TWO_PLAYERS || !other.lives)
            return;
        sp_far16(FN players_swap, RULES);
    }
}

int main(void)
{
    intrinsic_di();
    ZXN_NEXTREG(REG_TURBO_MODE, 0x03);      /* 28 MHz */
    sp_far8(boot_run, SPO_PAGE_BOOT);
    load_group(GROUP_GAME);
    sp_far16(view_start, VIEW);
    sys_start();
    for (;;) {
        sp_far16(menu_run, VIEW);
        game();
        if (player_two)
            sp_far16(FN players_turn, RULES);
    }
}
