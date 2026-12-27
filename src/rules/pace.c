/* The speed of the original. It waits for the frame interrupt in most passes,
 * and a pass then takes one frame. With many things to move and draw it does not
 * wait, or it needs more than a frame, and the game slows down.
 *
 * The times here come from measuring the original. docs/map.md has the rule.
 */
#include <stdint.h>

#include "rules/rules.h"

/* What the original counts for a thing, by its type: at a whole byte, then between. */
#define O_LOAD 0x98F8

static uint8_t phase;           /* where in a frame the pass starts */

uint16_t pace(uint8_t what)
{
    const thing_t *t = things;
    uint16_t at = phase + 16, area = 0, end;
    uint8_t n, seen = 0, sum = 5, balls = 0, wait = 0;

    for (n = 0; n != THINGS; ++n, ++t) {
        if (!t->type || t->type & T_GONE)
            continue;
        ++seen;
        if (t->type == T_BALL)
            ++balls;
        area += t->columns * t->rows;
        sum += orig8(O_LOAD + t->type * 2 + (t->x & 7 ? 1 : 0));
    }
    at += balls * 9 + seen * 17 + area / 5;
    if (what == PACE_LIFT)
        at = (at | 0xFF) + 1;           /* it waits before the sounds */
    end = at + sound_time - (sound_time >> 4) + 1;
    if (what == PACE_PLAY && at >> 8 == end >> 8 && sounds[4].type != 2) {
        if (seen < 4)
            wait = 1;
        else if (seen == 4)
            wait = (things[BAT1].w == 0x1C && things[PRIZE].type) || balls_seen >= 3;
        else
            wait = sum < 0x23;
    }
    if (wait)
        end = (end | 0xFF) + 1;
    end += 5 + seen * 18;
    if (score_new)
        end += 80;                      /* it prints the score, and a block goes */
    at = end - phase;
    phase = (uint8_t)end;
    return at;
}
