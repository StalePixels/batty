/* The rules of the game: what happens in each pass of the original's loop.
 *
 * Portable C that knows nothing of the screen. The drawing reads this state and
 * never changes it. docs/map.md has the rules in words. test/rules/ compares
 * this code with the original, pass by pass.
 */
#ifndef RULES_H
#define RULES_H

#include <stdint.h>

/* A thing that moves, with the fields in the order of the original. */
typedef struct {
    uint8_t type;           /* T_*, and T_GONE in its last pass; 0: not there */
    uint8_t frame;
    uint8_t x, xf, y, yf;   /* place in pixels, and 256ths */
    uint8_t angle;          /* 0 to 63, clockwise: 0 right, 16 down, 32 left, 48 up */
    uint8_t speed;
    uint8_t columns, rows;  /* the size of its picture */
    uint8_t at[2];          /* not used here */
    uint8_t w, h;           /* the size that hits things */
    uint8_t old_x, old_y, old_columns, old_rows;
    uint8_t beat, rate;     /* a ball: passes since it hit something, and to its next speed */
    uint8_t kind;           /* a bat: its prize. A ball: how long the bat still holds it */
    uint8_t part;           /* a bat: how far it has grown. A ball: where the bat holds it */
} thing_t;

enum { T_BAT = 1, T_BALL, T_PANEL, T_PRIZE, T_SHOT, T_JETS, T_SPARK, T_SAUCER, T_BIRD, T_BURST, T_POINTS };
#define T_GONE  0x80
#define T_KIND  0x7F

enum { THINGS = 11, BALL = 0, SHOT = 3, BAT2 = 5, BAT1 = 6, HALF = 7, PRIZE = 8, ALIEN = 9, JETS = 10 };
#define PRIZE_BOMB 10       /* the frame of a prize that is a bomb */
#define BALL_SMASH 8        /* the frame of a ball that breaks everything */

typedef struct { uint8_t frame, x, y; } magnet_t;   /* it pulls when bit 0 of frame is 0 */
typedef struct { uint8_t type, a, b; } sound_t;
typedef struct { uint8_t stage, cell; } shine_t;    /* stage 0: none, else 1 to 15 */
typedef struct { uint8_t wait, turn, to, magnet; } pull_t;

/* What belongs to a player. score has two digits in a byte, the lowest first. */
typedef struct { uint8_t lives, left, level, round, score[3], control; } player_t;     /* control: 0 to 3, the menu's order */

/* Cells are 15 x 12 blocks. Bits 0 to 3 the colour, 4 breaks at the next hit,
 * 5 never breaks, 7 is not there. */
enum { COLUMNS = 15, ROWS = 12, CELLS = 180, MAGNETS = 4, SOUNDS = 5, SHINES = 5 };
#define CELL_NEXT  0x10
#define CELL_SOLID 0x20
#define CELL_GONE  0x80

enum { ONE_PLAYER, TWO_PLAYERS, DOUBLE_PLAY };
enum { KEY_RIGHT = 1, KEY_LEFT = 2, KEY_FIRE = 16 };

extern thing_t things[THINGS];
extern uint8_t cells[CELLS], other_cells[CELLS];
extern player_t now, other;
extern magnet_t magnets[MAGNETS];
extern sound_t sounds[SOUNDS];
extern shine_t shines[SHINES];
extern pull_t pulls[3];
extern uint8_t magnets_n, mode, player_two;
extern uint8_t keys, keys2;
extern uint16_t clock_, random_, random_at;
extern uint8_t balls_n, balls_seen, hit, score_new;
extern uint8_t side, gun_side, bounces, change, change2, life_given, serve_x;
extern uint16_t fall, lift, home;
extern uint8_t fall_f, lift_f, points_x, jets_rows;
extern uint16_t sound_time;         /* of the sounds of this pass, in 256 T-states */

/* The program gives these. */
uint8_t orig8(uint16_t a);          /* a byte of the original's memory at its start */
#define orig16(a) (orig8(a) | (uint16_t)orig8((a) + 1) << 8)
uint8_t keys_read(uint8_t player);  /* 0 or 1 */
void beep(uint8_t cycles, uint8_t half);        /* a tone: half periods of 13T x half */
void sweep(uint8_t cycles, uint8_t half);       /* half is 8 less in each cycle */
void noise(uint8_t c, uint8_t e);
void magnet_beep(void);
#ifdef RULES_TEST
void test_pass(void);
#else
#define test_pass()
#endif

void random_next(void);
void game_new(void);                /* both players, the first round */
void round_magnets(void);           /* places the magnets of the level */
void round_start(void);
void round_next(void);
void players_swap(void);            /* the turn of the other player, who has lives left */
void players_turn(void);            /* the two change places, without their blocks */

/* How long the original takes for the pass that just ended, in 1/256 of its
 * frame. Call it after sounds_run. */
enum { PACE_PLAY, PACE_DEAD, PACE_LIFT };
uint16_t pace(uint8_t what);
#define PACE_FRAME 256

/* What a pass left to do. */
enum { PASS_ON, PASS_CLEAR, PASS_DEAD, PASS_LIFT };
uint8_t pass_play(void);            /* a pass of play: moves, then what is in view */
void pass_end(void);                /* after the picture of a pass */
void sounds_run(void);              /* the sounds of a pass */
void dead_start(void);              /* the bat breaks */
uint8_t pass_dead(void);            /* 0 at the end */
void lift_start(void);              /* the bat flies away */
void pass_lift(uint8_t first);
#define lift_done() (!things[JETS].type)
void bonus_start(void);             /* points for the blocks that are left, */
void bonus_cell(uint8_t cell);      /* cell by cell */

#endif
