#!/usr/bin/env python3
"""Paints the hardware sprites."""
import math

import palette
from paint import INK, OPEN, PAPER, TABLE, Canvas, bounds

R = palette.R['sprites']
STEEL, RED, GOLD, BLUE, GREEN = R['steel'], R['red'], R['gold'], R['blue'], R['green']
FIRE, VIOLET, SKIN, CYAN, WHITE = R['fire'], R['violet'], R['skin'], R['cyan'], R['white']
SHADOW = palette.SHADOW

# The steps of a polished tube from its top edge down: light, the dark horizon, light again.
TUBE = (5, 7, 3, 2, 7, 6, 5, 4, 3, 2, 1)
CAP = (4, 5, 6, 5, 4, 4, 3, 3, 2, 2, 1)


def between(c, y, x):
    """Is this paper inside the body, with ink on both sides in its row or its column?"""
    row, col = c.o[y], [r[x] for r in c.o]
    return (INK in row[:x] and INK in row[x + 1:]) and (INK in col[:y] and INK in col[y + 1:])


def inner(c, x, y):
    """Is this paper away from the outline?"""
    return between(c, y, x) or not c.near(x, y, OPEN)


def seams(c, y):
    """The x of each seam in a row: single paper pixels with ink at both sides."""
    row = c.o[y]
    return [x for x in range(1, c.w - 1) if row[x] == PAPER and row[x - 1] == INK and row[x + 1] == INK]


def bat_body(c, top, bottom, open_left=False, open_right=False, gun=False):
    """The bat between two rows: red caps, a steel tube, blue rings, and a gold gun."""
    level = top + 4
    middle = (c.w - 4) / 2
    for y in range(top, bottom + 1):
        found = seams(c, max(y, level))
        if open_left:
            left, right = [-1, -1], found[-2:]
        elif open_right:
            left, right = found[:2], [c.w, c.w]
        else:
            left, right = [x for x in found if x < middle], [x for x in found if x > middle]
        if c.id.startswith('bat/gun'):
            left, right = left[:1], right[-1:]
            if y > level + 1 and len(found) > 2:
                right = [x for x in found if x > middle][:1]
        for x in range(c.w):
            step = y - top
            if c.o[y][x] == OPEN:
                continue
            if gun and abs(x - gun) <= 4 and c.o[y][x] == PAPER and 0 < step <= 4:
                c.p[y][x] = GOLD[1 if step > 1 else 0]
                continue
            if c.o[y][x] == PAPER and not between(c, y, x):
                if not ((open_left or open_right) and 0 < step < 9 and not c.near(x, y, OPEN) or
                        (step in (2, 3) and INK in c.o[y][:x] + c.o[y][x + 1:] and (x < 6 if open_left else open_right and x > c.w - 6))):
                    continue
            cap = (left and x < left[0]) or (right and x > right[-1])
            ring = (left and left[0] < x < left[-1]) or (right and right[0] < x < right[-1])
            if x in left or x in right:
                index = STEEL[1] if y > top + 3 or y == top + 1 else STEEL[5]
            elif cap:
                index = RED[CAP[min(step, 10)] if c.o[y][x] == INK else 7 if step < 5 else 0]
            elif ring:
                index = BLUE[TUBE[min(step, 10)]]
            else:
                index = STEEL[TUBE[min(step, 10)]]
            if gun and not cap and abs(x - gun) <= 3 and y <= top + 3:
                index = GOLD[7 - step]
            c.p[y][x] = index


def finish(c, edge):
    c.put([q for q in c.shadows() if c.p[q[1]][q[0]] is None], SHADOW)
    c.rest(edge)
    c.save()


def bats():
    for name in ('normal', 'left', 'right', 'wide', 'gun1', 'gun2', 'gun3', 'gun4', 'gun5'):
        c = Canvas('bat/' + name)
        gun = name.startswith('gun')
        top = 1 if name == 'gun5' else 0
        # the gun is at the middle of the body, which is where its lowest paper line is
        centre = sum(bounds(c.points(INK))[::2]) / 2
        bat_body(c, top, top + 9, name == 'right', name == 'left', centre if gun and name != 'gun1' else False)
        finish(c, palette.R['sprites']['black'][0])


def balls():
    for name, ramp in (('normal', WHITE), ('smash', FIRE)):
        c = Canvas('ball/' + name)
        body = max(c.regions(INK), key=len)
        x0, y0, x1, y1 = bounds(body)
        shine = [q for q in c.points(PAPER) if x0 < q[0] < x1 and y0 < q[1] < y1 and between(c, q[1], q[0])]
        c.ball(c.points(INK) + shine, ramp, 2 if name == 'normal' else 1, 6)
        c.put(shine, ramp[7])
        finish(c, 0)


def letters(c, points, ramp, top, bottom, first=7, last=4):
    """Ink that is text: the colour goes by the row."""
    for x, y in points:
        t = min(1, max(0, (y - top) / max(1, bottom - top)))
        c.p[y][x] = ramp[int(round(first + (last - first) * t))]


def plate(c, ramp, ink):
    """A sign: a plate with a light edge, and dark text on it."""
    inside = max(c.regions(INK), key=len)
    y0, y1 = bounds(inside)[1::2]
    for q in c.points(INK):
        c.p[q[1]][q[0]] = ramp[6 - (q[1] - y0) * 3 // (y1 - y0 + 1)]
    for x, y in c.points(INK):
        if c.at(x, y - 1) != INK and y < y0 + 2:
            c.p[y][x] = ramp[7]
        if y == y1:
            c.p[y][x] = ramp[2]
    c.put([q for q in c.points(PAPER) if between(c, q[1], q[0])], ink)
    c.rest(0)
    c.save()


def small_ball(c, points, ramp):
    x0, y0, x1, y1 = bounds(points)
    shine = [(x, y) for x, y in c.points(PAPER) if x0 < x < x1 and y0 < y < y1]
    c.ball(list(points) + shine, ramp, 2, 6, (x0, y0, x1, y1))
    c.put(shine, ramp[7])


def small_bat(c, points):
    """The bat of a prize: the same tube, smaller."""
    x0, y0, x1, y1 = bounds(points)
    steps = (7, 3, 6, 5, 4, 3, 2, 2, 2, 2)
    for x, y in points:
        cap = x < x0 + 3 or x > x1 - 3
        c.p[y][x] = (RED if cap else STEEL)[steps[min(9, y - y0)]]


def prizes():
    # p0: arrows that stretch the bat
    c = Canvas('prize/p0')
    x0, y0, x1, y1 = bounds(c.points(INK))
    row = (y0 + y1) // 2 + 1
    c.put([q for q in c.points(INK) + c.points(PAPER) if c.o[q[1]][q[0]] == INK or between(c, q[1], q[0])],
          lambda x, y: STEEL[TUBE[min(10, y - y0 + 1)]])
    for x, y in c.points(INK):
        away, high = min(x - x0, x1 - x), abs(y - row)
        if high <= 2 and high <= away <= 4 or not high and away <= 8 and c.o[y - 1][x] == PAPER:
            c.p[y][x] = GREEN[6 if y < row else 5 if y == row else 4]
    for x, y in c.points(PAPER):
        if between(c, y, x) and abs(y - row) == 1:
            c.p[y][x] = GREEN[0]
    for x, y in c.points(INK):
        if y < row - 2 and min(x - x0, x1 - x) < 3:
            c.p[y][x] = RED[6 - (y - y0) // 2]
    c.rest(0)
    c.save()

    # p1: the bat with the gun
    c = Canvas('prize/p1')
    x0, y0, x1, y1 = bounds(c.points(INK))
    centre = (x0 + x1) / 2
    for x, y in c.points():
        if c.o[y][x] == OPEN or (c.o[y][x] == PAPER and not between(c, y, x)):
            continue
        row = [i for i in range(c.w) if c.o[y][i] != OPEN]
        cap = min(x - row[0], row[-1] - x) < 4
        c.p[y][x] = (RED if cap else STEEL)[TUBE[min(10, y - y0 + 1)]]
        if abs(x - centre) <= 3 and y <= y0 + 2:
            c.p[y][x] = GOLD[6 if c.o[y][x] == INK else 2]
    c.rest(0)
    c.save()

    # p2: one ball becomes three
    c = Canvas('prize/p2')
    parts = sorted(c.regions(INK), key=lambda r: bounds(r)[1])
    for part in parts:
        c.bevel(part, GOLD, 5, 2, 1)
    low = max(y for _, y in c.points(INK))
    ball = [q for q in c.points(INK) if q[1] > low - 5]
    small_ball(c, ball, WHITE)
    c.rest(0)
    c.save()

    # p3: a hand that holds the ball
    c = Canvas('prize/p3')
    x0, y0, x1, y1 = bounds(c.points(INK))
    for x, y in c.points(INK):
        step = 6 - (y - y0) * 4 // (y1 - y0 + 1)
        if c.at(x, y - 1) == PAPER or c.at(x - 1, y) == PAPER:
            step += 1
        c.p[y][x] = SKIN[step]
        if x < x0 + 3:                          # the cuff
            c.p[y][x] = BLUE[step]
    c.put([q for q in c.points(PAPER) if between(c, q[1], q[0]) and q[0] > x0 + 4], SKIN[1])
    c.rest(0)
    c.save()

    # p4: the slow ball
    c = Canvas('prize/p4')
    parts = c.regions(INK)
    ball = max([r for r in parts if bounds(r)[1] < 4], key=len)
    for part in parts:
        x0, y0, x1, y1 = bounds(part)
        if y0 >= c.h - 6:
            letters(c, part, GREEN, c.h - 6, c.h - 2)
        elif part is not ball and x0 > bounds(ball)[0] + 5:
            c.bevel(part, CYAN, 5, 1, 1)
    for x, y in c.points(INK):
        if y >= c.h - 6 and c.p[y][x] is None:
            letters(c, [(x, y)], GREEN, c.h - 6, c.h - 2)
    small_ball(c, [q for q in c.points(INK) if q[0] <= bounds(ball)[2] and q[1] < c.h - 6], WHITE)
    c.rest(0)
    c.save()

    # p5: one more bat
    c = Canvas('prize/p5')
    ink = c.points(INK)
    body = [q for q in ink if q[1] < 6]
    small_bat(c, body)
    for x, y in [q for q in ink if q[1] >= 6]:
        c.p[y][x] = GREEN[7 - (y - 6) * 3 // 6]
    c.rest(0)
    c.save()

    # p6 and p6b: two rocket packs, with the flames in two positions
    for name in ('p6', 'p6b'):
        c = Canvas('prize/' + name)
        ink = c.points(INK)
        for x, y in ink:
            half = x % 11 if x < 11 else x - 11
            if y < 11:
                strap = 9 <= x <= 11 or (y < 5 and 8 <= x <= 12)
                c.p[y][x] = STEEL[max(3, 7 - half // 3)] if y > 7 or strap else RED[max(3, 7 - half // 2)]
        flames = [q for q in ink + c.points(PAPER) if q[1] >= 13]
        for side in (0, 1):
            part = [q for q in flames if (q[0] > 10) == bool(side)]
            x0, y0, x1, y1 = bounds(part)
            for x, y in part:
                away = abs(x - (x0 + x1) / 2) / ((x1 - x0) / 2 + .5)
                t = max(away, (y - y0) / (y1 - y0 + 1) * .9)
                step = int(round(6 - 4.5 * t))
                c.p[y][x] = FIRE[min(7, step + 1) if c.o[y][x] == INK else max(0, step - 1)]
        for x, y in c.points(PAPER):
            if y < 11 and between(c, y, x) and c.p[y][x] is None:
                if c.near(x, y, OPEN):
                    continue
                c.p[y][x] = (STEEL if y > 7 else RED)[1]
        c.rest(0)
        c.save()

    # p7: the heavy ball
    c = Canvas('prize/p7')
    parts = c.regions(INK)
    upper = sorted([r for r in parts if bounds(r)[1] < 8], key=lambda r: bounds(r)[0])
    letters(c, [q for q in c.points(INK) if q[1] >= 8], FIRE, 9, 13, 6, 3)
    for part in upper:
        c.bevel(part, GOLD, 5, 1, 1)
    small_ball(c, [q for q in c.points(INK) if q[1] < 8 and q[0] <= 5], WHITE)
    small_ball(c, [q for q in c.points(INK) if q[1] < 8 and q[0] >= bounds(upper[-1])[0] - 3], FIRE)
    c.rest(0)
    c.save()

    plate(Canvas('prize/p8'), GOLD, RED[1])
    plate(Canvas('prize/p9'), GREEN, 0)


def small_things():
    c = Canvas('bomb/bomb')
    for part in c.regions(INK):
        c.ball(part, STEEL if bounds(part)[1] < 3 else RED, 2, 6)
    ink = c.points(INK)
    x0, y0, x1, y1 = bounds(ink)
    c.put([q for q in c.points(PAPER) if between(c, q[1], q[0]) and q[1] > y0 + 3], RED[7])
    finish(c, 0)

    for n in range(6):
        c = Canvas('shot/s%d' % n)
        for x, y in c.points(INK):
            if n < 2:                           # two bolts, with fire behind
                c.p[y][x] = CYAN[7] if y < 5 else FIRE[7 - (y - 5) * 2]
            else:                               # the ring where one hits
                c.p[y][x] = FIRE[(7, 6, 5, 4)[n - 2]]
        for x, y in c.points(PAPER):
            if n < 2:
                c.p[y][x] = BLUE[2] if y < 5 else FIRE[1]
            else:
                c.p[y][x] = FIRE[(1, 1, 0, 0)[n - 2]] if n < 5 else FIRE[2]
        c.save()

    for n in range(5):
        c = Canvas('spark/s%d' % n)
        x0, y0, x1, y1 = bounds(c.points(INK))
        cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
        c.put(c.points(INK), lambda x, y: FIRE[7 if abs(x - cx) + abs(y - cy) < 2 else 5])
        c.put([q for q in c.points(PAPER) if c.near(q[0], q[1], INK)], FIRE[0])
        finish(c, 0)

    c = Canvas('points/p400')
    letters(c, c.points(INK), GOLD, 1, 8, 7, 3)
    c.rest(0)
    c.save()

    for n in range(5):
        c = Canvas('burst/b%d' % n)
        star = max(c.regions(INK, ((0, -1), (-1, 0), (1, 0), (0, 1), (1, 1), (-1, -1), (1, -1), (-1, 1))), key=len)
        x0, y0, x1, y1 = bounds(star)
        cx, cy, size = (x0 + x1) / 2, (y0 + y1) / 2 + .5, max(x1 - x0, y1 - y0) / 2
        far = lambda x, y: math.hypot(x - cx, y - cy) / size    # noqa: E731
        c.put(c.points(INK), lambda x, y: FIRE[7 if far(x, y) < .38 else 5 if far(x, y) < .75 else 4])
        for x, y in c.points(PAPER):
            if not c.near(x, y, INK):
                c.p[y][x] = FIRE[2]             # what flies away
            else:
                c.p[y][x] = FIRE[3] if far(x, y) < .4 else FIRE[0]
        c.save()


def saucers():
    for n in range(6):
        c = Canvas('alien/saucer%d' % n)
        # the row of windows: the ink between two whole lines of paper
        full = [y for y in range(1, c.h - 1) if c.o[y].count(PAPER) >= 20 and c.near(12, y, INK)]
        window_top = min(y for y in full if y + 4 in full)
        window_low = window_top + 4
        for x, y in c.points():
            if c.o[y][x] == OPEN:
                continue
            inside = c.o[y][x] == INK or inner(c, x, y)
            if not inside:
                continue
            if window_top < y < window_low:
                if c.o[y][x] == INK:
                    c.p[y][x] = GOLD[8 - (y - window_top)] if x < 23 else GOLD[4]
                else:
                    c.p[y][x] = VIOLET[1]
            elif y in (window_top, window_low):
                c.p[y][x] = VIOLET[0]
            else:
                if y < window_top:
                    v = (window_top - y) / max(1, window_top)
                    step = 3 + 3 * v - (x - 10) / 9
                    step = max(3, min(6, step))
                else:
                    v = (y - window_low) / max(1, c.h - window_low)
                    step = max(2, min(5, 5 - 2.6 * v - (x - 12) / 14))
                step = int(round(step))
                c.p[y][x] = VIOLET[step if c.o[y][x] == INK else 1]
        # a line of light beside the dark reflection
        for x, y in c.points(INK):
            if not window_top <= y <= window_low and c.at(x + 1, y) == PAPER and y < window_top and inner(c, x + 1, y):
                c.p[y][x] = VIOLET[7]
        c.rest(0)
        c.save()


def birds():
    for n in range(5):
        c = Canvas('alien/bird%d' % n)
        ink = c.points(INK)
        body = [q for q in ink if q[1] < c.h - 1 or n == 4]
        top = min(y for x, y in body if 9 <= x <= 14)
        for x, y in ink:
            away = abs(x - (12 if n == 4 else 11.5))
            if away <= 2.5 and y <= top + 4:
                index = GOLD[7 if x < 12 else 6]        # the head
            elif away <= 1.5:
                index = RED[6 if x < 12 else 4]         # the breast
            elif away <= 4 and y > top + 5:
                index = GOLD[5]                         # the feet
            else:                                       # the wings, light at the front edge
                index = FIRE[5 if c.at(x, y - 1) != INK else 4 if away < 8 else 3]
                if c.at(x, y + 1) != INK and c.at(x, y - 1) == INK:
                    index = FIRE[1]
            c.p[y][x] = index
        if n == 3:
            # its last row is the first of bird4: a pixel of another picture
            c.put([q for q in ink if q[1] == c.h - 1], SHADOW)
        finish(c, 0)


if __name__ == '__main__':
    bats()
    balls()
    prizes()
    small_things()
    saucers()
    birds()
    assert TABLE
