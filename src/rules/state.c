/* The state of the rules, in main memory: the rules, the drawing and the tests
 * use it. */
#include <stdint.h>

#include "rules/rules.h"

thing_t things[THINGS];
uint8_t cells[CELLS], other_cells[CELLS];
player_t now, other;
magnet_t magnets[MAGNETS];
sound_t sounds[SOUNDS];
shine_t shines[SHINES];
pull_t pulls[3];
uint8_t magnets_n, mode, player_two;
uint8_t keys = 6, keys2;         /* the first random numbers take this 6 in */
uint16_t clock_, random_ = 0x8E17, random_at = 0x8000;
uint8_t balls_n, balls_seen, hit, score_new;
uint8_t side, gun_side, bounces, change, change2, life_given, serve_x;
uint16_t fall, lift, home;
uint8_t fall_f, lift_f, points_x, jets_rows = 0x0C;

uint16_t sound_time;
