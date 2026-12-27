"""The colours of each palette set. A colour is 3 digits, 0 to 7: red, green, blue."""
import os
import sys

import plan

sys.path.insert(0, os.path.join(plan.ROOT, 'lib', 'gitinit2gameshit', 'tools'))
from sp_gfx import c333_to_rgb  # noqa: E402

LAYER2 = ('blocks', 'menu', 'common', 'ground0', 'ground1', 'ground2', 'ground3')


def ramps(first, table):
    """{index: colour} for ramps one after the other, and {name: its indexes}."""
    colours, names = {}, {}
    for name, text in table:
        steps = text.split()
        names[name] = list(range(first, first + len(steps)))
        colours.update(zip(names[name], steps))
        first += len(steps)
    return colours, names


SETS, R = {}, {}


def define(name, first, table):
    SETS[name], R[name] = ramps(first, table)


# Blocks: the ramp of colour n is n x 8. 1 to 5 break at one hit, 6 to 9 take
# two, 11 to 14 are metal.
define('blocks', 0, [
    ('black', '000 111 222 333 444 555 666 777'),
    ('red1', '100 300 400 500 610 720 743 766'),
    ('blue1', '001 003 004 015 026 137 357 577'),
    ('magenta1', '101 303 404 505 615 626 746 767'),
    ('green1', '010 020 030 040 151 262 464 676'),
    ('yellow1', '210 430 540 650 760 771 774 776'),
    ('black2', '000 001 111 112 222 223 445 667'),
    ('red2', '100 200 300 400 500 610 732 755'),
    ('magenta2', '101 202 303 403 504 605 726 757'),
    ('blue2', '000 002 003 013 014 025 246 467'),
    ('free10', '000 111 222 333 444 555 666 777'),
    ('metal', '000 111 222 333 444 555 667 777'),
    ('copper', '100 200 311 411 622 733 755 777'),
    ('cobalt', '001 012 123 134 245 356 467 677'),
    ('pinkmetal', '101 212 313 413 524 635 746 767'),
    ('free15', '000 111 222 333 444 555 666 777'),
])

define('menu', 0, [
    ('grey', '000 111 222 333 444 555 666 777'),
    ('white', '777 777 677 667 556 445 334 223'),
    ('yellow', '775 773 771 760 650 540 430 320'),
    ('cyan', '577 377 177 067 056 045 034 023'),
    ('green', '575 373 272 161 050 040 030 020'),
    ('magenta', '757 747 737 727 616 505 404 303'),
    ('white_dim', '666 556 555 445 444 334 223 112'),
    ('yellow_dim', '652 641 540 530 430 420 320 210'),
    ('cyan_dim', '256 156 045 045 034 034 023 012'),
    ('green_dim', '252 151 040 040 030 030 020 010'),
    ('magenta_dim', '535 525 515 505 404 404 303 202'),
    ('gold', '210 320 430 540 650 761 773 776'),
    ('blue', '001 002 003 014 025 136 357 577'),
    ('steel', '111 222 333 444 555 556 667 777'),
    ('red', '100 200 400 500 600 721 743 766'),
    ('free', '000 000 000 000 000 000 000 000'),
])

define('common', plan.COMMON, [
    ('white', '777 777 667 667 556 445'),
    ('black', '000'),
    ('cyan', '011 012 023 034 045 156 267 577'),
    ('steel', '111 222 333 444 555 666 777'),
    ('red', '100 300 500 610 732 765'),
    ('gold', '210 420 530 650 761 775'),
    ('sky', '177 167 067 056 045 034'),
    ('blue', '002 013 025 137 467 677'),
    ('spare', '000 000'),
])

# Grounds: 8 colours in the light, dark to bright, then the same in shadow.
GROUNDS = [
    ('320 420 430 431 540 541 551 552', '100 100 210 211 210 321 331 331'),
    ('020 021 031 131 141 142 242 252', '010 010 010 020 021 021 121 131'),
    ('012 023 034 034 134 145 145 155', '001 001 012 012 013 023 023 033'),
    ('333 334 334 444 445 555 555 666', '111 112 112 222 223 333 333 333'),
]
for n, (light, dark) in enumerate(GROUNDS):
    define('ground%d' % n, plan.GROUND, [('light', light), ('light_free', light), ('dark', dark), ('dark_free', dark)])

define('sprites', 0, [
    ('black', '000 000 111 222 333 444 666 777'),
    ('steel', '001 112 223 334 445 556 667 777'),
    ('red', '100 300 400 500 600 711 743 766'),
    ('gold', '210 320 430 540 650 760 773 776'),
    ('blue', '001 002 013 014 025 136 357 577'),
    ('green', '010 020 030 040 150 261 473 676'),
    ('fire', '200 400 500 620 740 760 773 777'),
    ('violet', '102 203 304 415 526 637 747 767'),
    ('skin', '210 310 421 532 642 753 764 776'),
    ('cyan', '012 013 024 035 046 157 367 677'),
    ('white', '111 223 334 445 556 667 777 777'),
])
SETS['sprites'].update({i: '000' for i in range(len(SETS['sprites']), 256)})
SHADOW = 0


def rgb(colour):
    return c333_to_rgb(tuple(int(c) for c in colour))


for name in LAYER2:
    for index, colour in SETS[name].items():
        if colour in ('706', '707') and index != plan.CLEAR:
            raise SystemExit('%s %d is the colour that Layer 2 hides' % (name, index))


def full(*sets):
    """The 256 colours of a PNG that uses these sets."""
    out = [(0, 0, 0)] * 256
    for name in sets:
        for index, colour in SETS[name].items():
            out[index] = rgb(colour)
    out[plan.CLEAR] = (255, 0, 255)
    return out
