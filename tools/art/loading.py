#!/usr/bin/env python3
"""Paints the loading screen, with 256 colours of its own."""
import palette
import plan
from paint import INK, MEM, PAPER, Canvas, bounds

W, H = 256, 192
USED = {'000': 0}


def ix(colour):
    """The index of a colour. A new colour takes the next index."""
    assert colour not in ('706', '707')         # Layer 2 hides these
    if colour not in USED:
        n = len(USED)
        USED[colour] = n if n < plan.CLEAR else n + 1
    return USED[colour]


def ramp(text):
    return [ix(c) for c in text.split()]


def of(steps, t):
    return steps[max(0, min(len(steps) - 1, int(t * len(steps))))]


def bits(y, x):
    return MEM[0x4000 + ((y & 0xC0) << 5 | (y & 7) << 8 | (y & 0x38) << 2) + x // 8] >> (7 - x % 8) & 1


def attribute(x, y, value):
    """The original's colour of a pixel, 0 to 7."""
    a = MEM[0x5800 + (y // 8) * 32 + x // 8]
    return a & 7 if value == INK else a >> 3 & 7


# From the top of the title down.
FACE = '777 777 677 577 477 377 277 177 367 457 547 646 636 626 616 615 614 613 612 701 700 700 700 710 720 720 730 730 740 740 750 750 760 760 761 762'
LIT = '777 777 777 777 777 677 577 577 677 667 757 757 757 747 747 746 735 734 733 732 722 722 722 732 742 742 752 752 763 763 773 773 775 775 776 776'
DARK = '556 456 456 356 256 156 056 045 146 236 325 424 414 404 404 403 402 402 401 500 400 400 400 400 410 410 420 420 430 430 430 440 540 540 540 540'
SKY = '000 000 001 001 001 002 002 102 102 103'
FLOOR = '001 001 001 112 112 112 223 223 223'
METAL = '223 334 445 667 777 667 556 445 334 334 223 334'
GLASS = '001 013 025 147 377 147 026 025 014 013 002 013'
CYAN = '011 023 045 167 577 167 056 045 034 023 012 023'
GOLD = '430 540 762 776 773 760 760 750 640 530 430 420'
BLUE = '002 014 137 467 137 026 015 014 004 003 002 002'
WHITE = '444 556 777 777 777 667 667 556 445 445 334 334'


def title(c):
    face, lit, dark, sky = ramp(FACE), ramp(LIT), ramp(DARK), ramp(SKY)
    for y in range(74):
        for x in range(W):
            if c.o[y][x] == PAPER:
                c.p[y][x] = of(sky, y / 74)
            else:
                t = y / 72
                up = c.at(x, y - 1, PAPER) == PAPER or c.at(x - 1, y, PAPER) == PAPER
                down = c.at(x, y + 1, PAPER) == PAPER or c.at(x + 1, y, PAPER) == PAPER
                c.p[y][x] = of(lit if up else dark if down else face, t)
    inside = ramp('013 014 024 025 035 046 056 146')
    for part in c.regions(PAPER):               # the letters are of glass at the top
        x0, y0, x1, y1 = bounds(part)
        if y1 <= 32 and len(part) > 12:
            for x, y in part:
                c.p[y][x] = of(inside, (y - y0) / (y1 - y0 + 1))
                if c.o[y - 1][x] == INK:
                    c.p[y][x] = ix('002')
    for x, y in c.points(INK):
        if 174 <= x < 192 and 38 <= y < 67:     # the ball and the line behind it
            if y < 46 and x > 181:
                c.p[y][x] = of(ramp('777 777 667 556 445'), (x - 183 + y - 39) / 13)
            else:
                c.p[y][x] = of(ramp('776 773 760 740 620 500 400'), (y - 44) / 22)
        elif x > 224 and 56 <= y < 72:
            c.p[y][x] = ix('667')


def floor(c):
    steps = ramp(FLOOR)
    for y in range(74, H):
        for x in range(W):
            c.p[y][x] = of(steps, (y - 74) / 106) if y < 181 else 0


def walls(c):
    metal, glass, cyan = ramp(METAL), ramp(GLASS), ramp(CYAN)
    for x in range(W):
        low = 97 + max(0, 36 - x, x - 220)
        ink = [y for y in range(74, min(135, low + 1)) if c.o[y][x] == INK]
        if not ink:
            continue
        top, bottom = (75, 95) if 36 <= x <= 220 else (min(ink), max(ink))
        for y in range(top, bottom + 1):
            t = (y - top) / (bottom - top + 1)
            if c.o[y][x] == INK:
                c.p[y][x] = of(cyan if attribute(x, y, INK) == 5 and x < 230 else metal, t)
            else:
                c.p[y][x] = ix('112')
    for y in range(75, 96):                     # the windows are wide runs of paper
        x = 37
        while x < 220:
            end = x
            while end < 221 and c.o[y][end] == PAPER:
                end += 1
            if 8 <= end - x < 20:
                for i in range(x, end):
                    c.p[y][i] = of(glass, (y - 75) / 21)
            x = end + 1


def tiles(c):
    rows = ((105, 111, '430 640 760 772 776'), (113, 119, '300 500 700 722 755'), (121, 127, '020 040 150 262 575'))
    for y in range(104, 137):
        ink = [x for x in range(20, 236) if c.o[y][x] == INK and 26 <= x <= 229]
        ink = [x for x in ink if not (x < 36 and y < 118 or x > 220 and y < 118)]
        if y > 128 or not ink:
            continue
        for x in range(min(ink), max(ink) + 1):
            c.p[y][x] = ix('001')
        for top, bottom, colours in rows:
            if not top <= y <= bottom:
                continue
            steps = ramp(colours)
            for x in ink:
                step = 2
                if y == top or c.o[y][x - 1] == PAPER:
                    step = 4 if y == top and c.o[y][x - 1] == PAPER else 3
                elif y == bottom or c.o[y][x + 1] == PAPER:
                    step = 1
                c.p[y][x] = steps[step]
    front = ramp('151 040 040 030 030 030 020')
    for x in range(26, 230):
        ink = any(c.o[y][x] == INK for y in range(129, 136))
        for y in range(129, 136):
            c.p[y][x] = front[y - 129] if ink else ix('001')


def dotted(c, x, y):
    """Is this pixel in an area of alternate dots?"""
    around = sum(c.at(x + dx, y + dy, PAPER) == INK for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)))
    return c.o[y][x] == INK or around >= 2


def shadows(c):
    for y in list(range(137, 145)) + list(range(149, 180)):
        for x in range(25, 242):
            if dotted(c, x, y) or y < 145 and any(dotted(c, x - i, y) for i in (1, 2)) and any(dotted(c, x + i, y) for i in (1, 2)):
                c.p[y][x] = 0


def bats(c):
    colours = {6: ramp(GOLD), 1: ramp(BLUE), 7: ramp(WHITE)}
    for x0, x1 in ((30, 83), (166, 219)):
        for y in range(149, 171):
            ink = [x for x in range(x0, x1 - (3 if y > 168 else 0)) if c.o[y][x] == INK]
            for x in range(min(ink), max(ink) + 1) if ink else ():
                hue = attribute(x, y, c.o[y][x])
                if y >= 159 and hue in (0, 1):
                    # dots of shade on the yellow part are part of it
                    gold = sum(c.at(x + i, y + j) == INK and attribute(x + i, y + j, INK) == 6
                               for i in (-2, -1, 1, 2) for j in (-1, 0, 1) if y + j < 170)
                    if gold >= 4 and y < 169:
                        hue = 6
                if hue == 0:
                    c.p[y][x] = ix('001')
                else:
                    c.p[y][x] = of(colours[hue], (y - 149) / 21)
    for y in range(149, 174):                   # the post between them
        ink = [x for x in range(119, 131) if c.o[y][x] == INK]
        for x in range(min(ink), max(ink) + 1) if ink else ():
            c.p[y][x] = of(ramp('556 777 777 667 556 445 334'), (x - 120) / 11) if c.o[y][x] == INK else ix('112')


def text(c):
    ramps = {6: ramp('776 773 761 750 640 530 420'), 3: ramp('757 747 737 626 515 404 303')}
    for x, y in c.points(INK):
        if y >= 184:
            c.p[y][x] = ramps[3 if attribute(x, y, INK) == 3 else 6][min(6, y - 184)]


def main():
    c = Canvas('loading/screen', ['loading'], [[bits(y, x) for x in range(W)] for y in range(H)])
    title(c)
    floor(c)
    walls(c)
    tiles(c)
    shadows(c)
    bats(c)
    text(c)
    palette.SETS['loading'] = {i: '000' for i in range(256)}
    palette.SETS['loading'].update({i: colour for colour, i in USED.items()})
    c.save()


if __name__ == '__main__':
    main()
