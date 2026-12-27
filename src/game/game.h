/* What the parts of the program share: the pages, main memory, and the calls
 * into the banks. The rules are in rules/rules.h. */
#ifndef GAME_H
#define GAME_H

#include <stdint.h>
#include <arch/zxn.h>

#include "mem/mem.h"
#include "spooge.h"
#include "rules/rules.h"

/* --- pages above 23 --------------------------------------------------------
 *
 * 18 to 23    Layer 2: 18 to 20 is one screen (bank 9). 21 to 23 free
 * 24 to 26    the other screen (bank 12). A new screen is drawn on the one that
 *             is not shown
 * 28, 29      SPO/OGE: where the files are on the card
 * 32, 33      bank rules (16)
 * 34, 35      bank view (17)
 * 40 to 42    SPO/OGE: pages boot and disk, and the index of the pictures
 * 48 to 50    the original from 0x6800, group game
 * 51 to 55    the finished pictures of group game
 * 56 to 59    the sprites, cut in tiles of 16 x 16
 */
#define BANK_RULES    16
#define BANK_VIEW     17
#define PAGE_ORIG     DATA_GAME
#define ORIG_FIRST    0x6800
#define PAGE_TILES    56
#define TILES_MAX     128
#define L2_A          9             /* 16K banks */
#define L2_B          12

/* MMU2 and MMU3 are windows. A function that uses one maps it first, and
 * nothing expects to find it as it was. */
#define WIN_TO        0x4000        /* MMU2: what is written */
#define WIN_FROM      0x6000        /* MMU3: what is read */

/* WORKAROUND(z88dk #3217): the plain form is  static type name[size];
 * An array in a 16K bank makes z80asm warn "integer range" where the code takes
 * the high byte of its address. Through a pointer it does not. */
#define BANK_ARRAY(type, name, size) \
    static type name##_room[size]; \
    static type *name = name##_room
#define BANK_TABLE(type, name) static const type *name = name##_room

/* --- main memory: sys.c ----------------------------------------------------*/

void sys_start(void);
extern volatile uint8_t ticks;      /* frame interrupts */
extern uint8_t hz60;
void tick_wait(void);               /* for the next frame interrupt */
void frames_wait(uint8_t n);        /* n frames of 1/50 second, at 60 Hz too */

/* Sprites for the next interrupt: 4 bytes each, sprite_n of them. Fill them,
 * then set sprites_ready. */
#define SPRITES_MAX   63
extern uint8_t sprite_bytes[SPRITES_MAX * 4];
extern volatile uint8_t sprite_n, sprites_ready;
void sprites_hide(void);

uint8_t control_read(uint8_t control);  /* KEY_* of a menu line, 0 to 3 */
void random_step(void);             /* random_next, for bank view */
uint8_t row_read(uint8_t high);         /* the keys that are down in rows of port 0xFE */

/* Sound: the speaker of the original as samples, one for each video line. */
void wave_end(void);                /* after the sounds of a pass */
void wave_stop(void);
void wave_room(void);               /* waits until the ring is half free */
void wave_drain(void);              /* waits for silence */
void rise_beep(uint8_t n, uint8_t high, uint8_t low);   /* both get longer */
void fall_beep(uint8_t n, uint8_t high, uint8_t low);   /* low gets shorter */
void noise_beep(uint8_t n, uint8_t e);

/* --- bank view -------------------------------------------------------------*/

void *view_start(void);             /* after the pictures are in RAM */
void *view_round(void);             /* the whole screen of a round, with its number */
void *view_shine(uint8_t n);        /* step n, 0 to 7, of the light on new blocks */
void *view_begin(void);             /* the number goes, and play begins */
void *view_pass(void);              /* the state after a pass is what to show */
void *view_make(void *part);        /* sprites, `part` of 256 of the way to that state */
void *view_draw(void);              /* what changed on Layer 2 */
void *view_over(void);              /* the end of a game */
void *menu_run(void);               /* returns when a game starts */
void *menu_name(void);              /* the name of a player with a high score */

extern uint8_t best[3];             /* the high score, like player_t.score */

#endif
