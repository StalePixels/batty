/* What the files of bank view share. */
#ifndef VIEW_H
#define VIEW_H

#include "game/game.h"

/* Original addresses of texts and pointers. */
#define O_TYPES       0x777E
#define O_TEXT_ROUND  0x8FAD
#define O_TEXT_ON     0x8FC5
#define O_TEXT_SCORES 0x8FD1
#define O_TEXT_ENTER  0x90E8
#define O_TEXT_MENU   0x954D
#define O_TEXT_OVER   0xBD99
#define O_TEXT_BOTH   0xBDB9

#define LETTER_SPACE  0x26

extern uint8_t to_bank;             /* 16K bank of the screen to draw on */

/* Palettes in RAM, 2 bytes for each colour. */
enum { PAL_BLOCKS, PAL_MENU, PAL_COMMON, PAL_GROUND, PALS = PAL_GROUND + 4 };
void palette_use(uint8_t n);
void colour_set(uint8_t index, uint8_t colour);

/* The address of a pixel of the screen to draw on, in WIN_TO. A row is 256
 * bytes, and 32 rows are in the window. */
uint8_t *pixel_at(uint8_t x, uint8_t y);
void screen_hidden(void);           /* draw on the screen that is not shown */
void screen_show(void);             /* show the screen that was drawn on */
void box_fill(uint8_t x, uint8_t y, uint16_t w, uint8_t h, uint8_t colour);
void letter_draw(uint8_t x, uint8_t y, uint8_t letter, uint8_t ramp);

/* Texts of the original. A text has its place, colour and length, then its
 * letters. The place is the bottom row of its first letter. */
uint16_t text_draw(uint16_t a, uint8_t ramp);   /* returns the address after it */
#define RAMP_OWN 0xFF               /* the menu's ramp for the text's own colour */
uint8_t menu_ramp(uint8_t colour);

void pic_draw(uint16_t n, uint8_t x, uint8_t y);

void sprites_start(void);           /* cuts the pictures in tiles */
void sprites_new(void);             /* a new round: no thing was there before */
void sprites_pass(void);
void sprites_make(uint16_t part);

void scores_start(void);
void best_update(const uint8_t *score);

#endif
