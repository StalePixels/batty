#!/usr/bin/env python3
"""Paints what is on Layer 2: blocks, grounds, border, panel, magnets, menu and letters."""
import math
import os

from PIL import Image

import palette
import plan
from paint import AROUND8, INK, MEM, OPEN, PAPER, TABLE, Canvas, bounds

C, M = palette.R['common'], palette.R['menu']
BLACK = C['black'][0]


# ---------------------------------------------------------------- the blocks

def block_step(x, y, kind):
    """The step of the ramp, 0 to 7, of a block of 16 x 8."""
    if x == 15 or y == 7:
        return 0
    if x == 14 or y == 6:
        step = 2
    elif x == 0 or y == 0:
        step = 6
    else:
        step = 4
    if (x, y) == (0, 0):
        step = 7
    if (x, y) in ((14, 0), (0, 6)):
        step = 4
    if kind == 'twice':
        # a second plate on the first
        if 2 <= x <= 12 and 2 <= y <= 4:
            step = 5
            if y == 2 or x == 2:
                step = 7
            if y == 4 or x == 12:
                step = 3
            if (x, y) in ((12, 2), (2, 4)):
                step = 5
        elif 1 <= x <= 13 and 1 <= y <= 5:
            step = 3 if x == 13 or y == 5 else 2 if y == 1 or x == 1 else 3
    if kind == 'solid':
        # polished metal: bands of light, and a rivet at each side
        if 1 <= x <= 13 and 1 <= y <= 5:
            step = (5, 6, 3, 4, 5)[y - 1]
        if x in (2, 3, 11, 12) and 2 <= y <= 4:
            step = 2
        if (x, y) in ((2, 2), (11, 2)):
            step = 7
        if (x, y) in ((3, 2), (2, 3), (12, 2), (11, 3)):
            step = 6
        if (x, y) in ((3, 3), (12, 3)):
            step = 1
    return step


def blocks():
    for name in ('shapes', 'twice', 'solid'):
        c = Canvas('block/' + name)
        for x, y in c.points():
            step = block_step(x, y % 8, name)
            if y >= 8:                          # the light that runs over it
                if c.o[y][x] == INK:
                    step = 7
                elif step and any(c.at(x + dx, y + dy, PAPER) == INK and (y + dy) // 8 == y // 8
                                  for dx, dy in ((1, 0), (0, 1), (1, 1))):
                    step = 6
            c.p[y][x] = step
        c.save()


# --------------------------------------------------------------- the grounds

def grounds():
    G = plan.GROUND
    # g0: pillars. A top that takes the light, a left face, and a right face in the dark.
    c = Canvas('ground/g0')
    lines = c.points(PAPER)
    top = min(c.regions(INK, wrap=True), key=len)
    middle = [x for x, y in lines if y == 14][0]
    for x, y in c.points(INK):
        c.p[y][x] = G + (5 if (x, y) in top else 3 if x < middle else 2)
    for x, y in lines:
        c.p[y][x] = G + 1
    for x, y in top:
        if c.at(x, y - 1) == PAPER:
            c.p[y][x] = G + 6
    c.save()

    # g1: plates with a groove around, small holes and a mark
    c = Canvas('ground/g1')
    parts = c.regions(PAPER)
    seam = max(parts, key=len)
    for x, y in c.points(INK):
        c.p[y][x] = G + (5 if x == 0 or y == 0 else 2 if x == 14 or y == 14 else 3)
    for part in parts:
        for x, y in part:
            c.p[y][x] = G + (0 if part is seam else 1)
            if part is not seam and c.at(x + 1, y + 1) == INK and len(part) > 1:
                c.p[y + 1][x + 1] = G + 5
    c.save()

    # g2: six-sided plates, one in two of them raised
    c = Canvas('ground/g2')
    parts = c.regions(INK, wrap=True)
    raised = [r for r in parts if (c.w // 2, c.h // 2) in r][0]
    for x, y in c.points(INK):
        c.p[y][x] = G + (4 if (x, y) in raised else 3)
    for x, y in c.points(PAPER):
        c.p[y][x] = G + 1
    for x, y in raised:
        if ((x - 1) % c.w, y) not in raised and x < c.w // 2 or (x, (y - 1) % c.h) not in raised:
            c.p[y][x] = G + 6
        elif ((x + 1) % c.w, y) not in raised and x > c.w // 2:
            c.p[y][x] = G + 2
    c.save()

    # g3: crosses that lie on small plates
    c = Canvas('ground/g3')
    parts = c.regions(INK, wrap=True)
    cross = max(parts, key=len)
    for x, y in c.points(INK):
        c.p[y][x] = G + (5 if (x, y) in cross else 3)
    for x, y in c.points(PAPER):
        c.p[y][x] = G + 1
    for x, y in cross:
        if c.o[(y - 1) % c.h][x] == PAPER:
            c.p[y][x] = G + 7
        elif c.o[(y + 1) % c.h][x] == PAPER:
            c.p[y][x] = G + 4
    c.save()


# ----------------------------------------------------------------- the border

def border():
    # The steps across a tube, from the side of the light.
    ink, paper = (5, 7, 7, 6, 5, 4, 3, 3), (1, 3, 2, 1, 1, 1, 1, 1)
    pipe = (1, 3, 5, 6, 4, 2, 1, 1)
    for id_ in [i for i in TABLE if i.startswith('border/')]:
        c = Canvas(id_)
        at = int(TABLE[id_]['address'], 16) + c.w // 8 * c.h
        cells = [MEM[at + 2 + n] & 7 for n in range(c.w * c.h // 64)]
        if c.h == 8:
            glass = lambda x, y: cells[x // 8] == 5     # noqa: E731
        else:
            glass = lambda x, y: cells[c.h // 8 - 1 - y // 8] == 5      # noqa: E731
        corners = [q for q in ((0, 0), (c.w - 1, 0), (0, c.h - 1), (c.w - 1, c.h - 1)) if c.o[q[1]][q[0]] == PAPER]
        # the black corner is only the small piece at the end of a tube
        behind = [q for k in corners for q in c.flood([k]) if abs(q[0] - k[0]) + abs(q[1] - k[1]) < 3]
        for x, y in c.points():
            across = y if c.h == 8 else x
            if glass(x, y):
                c.p[y][x] = C['cyan'][(ink if c.o[y][x] == INK else paper)[across]]
            else:
                c.p[y][x] = C['steel'][pipe[across]] if c.o[y][x] == INK else BLACK
        # the seams of a tube
        for x, y in c.points(PAPER):
            along = (c.o[y][:x + 1], c.o[y][x:]) if c.h != 8 else None
            if glass(x, y) and (along and c.o[y].count(PAPER) >= 5 or
                                c.h == 8 and [r[x] for r in c.o].count(PAPER) >= 5):
                c.p[y][x] = C['cyan'][0]
        if c.h == 8:                            # and where a tube ends beside a pipe
            pipes = [q for q in c.points(PAPER) if not glass(*q)]
            behind += [q for q in (c.flood(pipes) if pipes else ()) if glass(*q)
                       and any(0 <= q[0] + d < c.w and not glass(q[0] + d, q[1]) for d in (-2, -1, 1, 2)) and q[1] in (0, 1, 6, 7)]
        c.put([q for q in behind if glass(*q)], BLACK)
        c.save()


# ------------------------------------------------------ the panel and magnets

def panel():
    for name, ramp in (('1up', C['sky']), ('2up', C['sky']), ('hi', [C['gold'][k] for k in (5, 5, 4, 4, 3, 2)])):
        c = Canvas('panel/' + name)
        c.put(c.points(INK), lambda x, y: ramp[max(0, min(5, y - 1))])
        c.rest(BLACK)
        c.save()
    c = Canvas('panel/digits')
    c.put(c.points(INK), lambda x, y: C['white'][max(0, min(5, y % 8 - 1))])
    c.rest(BLACK)
    c.save()

    c = Canvas('panel/life')                    # the bat, smaller
    x0, y0, x1, y1 = bounds(c.points(INK))
    for x, y in c.points(INK):
        cap = x < x0 + 2 or x > x1 - 2
        c.p[y][x] = (C['red'][(4, 3, 2, 1)[y - y0]] if cap else C['steel'][(6, 5, 4, 2)[y - y0]])
    c.rest(BLACK)
    c.save()

    c = Canvas('panel/post')                    # the post between two players
    body = c.points(INK)
    x0, y0, x1, y1 = bounds(body)
    for x, y in body:
        c.p[y][x] = C['steel'][(4, 6, 5, 4, 3, 2)[min(5, x - x0)]]
        if y < y0 + 4 or y > y1 - 4:
            c.p[y][x] = C['red'][(3, 5, 3, 2, 2, 1)[min(5, x - x0)]]
    c.rest(BLACK)
    c.save()


def magnets():
    """`magnet/off`, with the arrows, is the one that pulls. `magnet/on` is at rest."""
    for name in ('off', 'on'):
        c = Canvas('magnet/' + name)
        x0, y0, x1, y1 = bounds(max(c.regions(INK, AROUND8), key=len))
        cx, cy, rx, ry = (x0 + x1) / 2, (y0 + y1) / 2, (x1 - x0) / 2 + .5, (y1 - y0) / 2 + .5
        shade = set(c.shadows())
        for x, y in c.points():
            if c.o[y][x] == OPEN:
                continue
            f = math.hypot((x - cx) / rx, (y - cy) / ry)
            v = -((x - cx) / rx + (y - cy) / ry)
            ink = c.o[y][x] == INK
            if name == 'off':
                if ink and f > .84:
                    c.p[y][x] = C['steel'][6 if v > .4 else 5 if v > -.4 else 3]
                elif ink:                       # it shines from the middle
                    c.p[y][x] = (C['gold'][5] if f < .2 else C['gold'][4] if f < .42 else
                                 C['red'][3] if f < .66 else C['red'][2])
                elif f < .88 and (x, y) not in shade:
                    c.p[y][x] = C['gold'][5] if f > .5 else C['red'][0]
            elif ink:
                if f > .8:
                    c.p[y][x] = C['steel'][4 if v > .5 else 3 if v > -.5 else 2]
                elif f < .4:
                    c.p[y][x] = C['steel'][max(1, min(4, int(2.6 + 3 * v)))]
                else:
                    c.p[y][x] = C['steel'][3 if v > 0 else 2]
            elif f < .4:
                c.p[y][x] = C['steel'][5]
            elif f < .84:
                c.p[y][x] = C['steel'][0]
        c.rest(BLACK)
        c.save()


# -------------------------------------------------------------------- the menu

def menu():
    for n in (1, 2):
        c = Canvas('menu/control%d' % n)
        # The cap of a bat with a number, and a plug. The number is ink between paper lines.
        outside = c.flood([q for q in ((0, 0), (31, 0), (0, 15), (31, 15)) if c.o[q[1]][q[0]] == PAPER])
        parts = sorted(c.regions(INK), key=len, reverse=True)
        middle = 11 if n == 1 else 20
        number = [r for r in parts if bounds(r)[0] > 4 and bounds(r)[2] < 27 and len(r) > 12
                  and abs(sum(x for x, _ in r) / len(r) - middle) < 4]
        plug = lambda x: x > 17 if n == 1 else x < 14       # noqa: E731
        tube = (6, 7, 6, 5, 5, 4, 4, 4, 3, 3, 3, 2, 2, 2, 1, 1)
        for x, y in c.points():
            step = tube[y]
            if c.o[y][x] == INK:
                c.p[y][x] = M['steel'][step] if plug(x) else M['gold'][step]
            else:
                c.p[y][x] = 0 if (x, y) in outside else M['steel'][0] if plug(x) else M['blue'][1]
        for r in number:
            c.put(r, lambda x, y: M['blue'][7 - y // 4])
        c.save()

    c = Canvas('menu/control_none')             # empty, in the original too
    c.put(c.points(), 0)
    c.save()

    for n in (1, 2):
        c = Canvas('menu/player%d' % n)
        for x, y in c.points(INK):
            c.p[y][x] = M['white'][min(5, y)] if y < 6 else M['gold'][7 - (y - 6) // 2]
        c.rest(0)
        c.save()


def letters():
    c = Canvas('font/letters')
    c.put(c.points(INK), lambda x, y: C['white'][y % 6])
    c.put(c.points(PAPER), plan.CLEAR)
    c.save()


if __name__ == '__main__':
    os.makedirs(os.path.join(plan.ROOT, 'build', 'art'), exist_ok=True)
    blocks()
    grounds()
    border()
    panel()
    magnets()
    menu()
    letters()
