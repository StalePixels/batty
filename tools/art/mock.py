#!/usr/bin/env python3
"""Makes a whole play screen in build/art/ from the finished pictures.

usage: mock.py LEVEL [LEVEL ...]     the first level is 0; the ground is LEVEL mod 4
"""
import os
import sys

from PIL import Image

import headers
import palette
import plan
from paint import MEM

ART = os.path.join(plan.ROOT, 'art')
SHADE = headers.shade()


def picture(id_):
    im = Image.open(os.path.join(ART, id_ + '.png'))
    return im.width, im.height, list(im.getdata())


def word(a):
    return MEM[a] | MEM[a + 1] << 8


class Screen:
    def __init__(self, ground):
        self.s = [[0] * 256 for _ in range(192)]
        self.colours = palette.full('blocks', 'common', 'ground%d' % ground)
        self.over = {}

    def draw(self, id_, x, y, add=0, part=None):
        w, h, data = picture(id_)
        first, rows = (part[0] * part[1], part[1]) if part else (0, h)
        for j in range(rows):
            for i in range(w):
                v = data[(first + j) * w + i]
                if v != plan.CLEAR and 0 <= x + i < 256 and 0 <= y + j < 192:
                    self.s[y + j][x + i] = v + add
                    self.over.pop((x + i, y + j), None)

    def sprite(self, id_, x, y):
        w, h, data = picture(id_)
        for n, v in enumerate(data):
            q = (x + n % w, y + n // w)
            if v != plan.CLEAR and 8 <= q[0] < 248 and q[1] < 192:
                self.over[q] = palette.rgb(palette.SETS['sprites'][v])

    def shadow(self, x, y, w, h):
        for j in range(y, min(192, y + h)):
            for i in range(x, min(248, x + w)):
                self.s[j][i] = SHADE[self.s[j][i]]

    def save(self, name):
        im = Image.new('RGB', (256, 192))
        im.putdata([self.over.get((x, y)) or self.colours[self.s[y][x]] for y in range(192) for x in range(256)])
        im.resize((1024, 768), Image.NEAREST).save(os.path.join(plan.ROOT, 'build', 'art', name + '.png'))


def main():
    for level in map(int, sys.argv[1:]):
        g = level % 4
        s = Screen(g)
        for y in range(8, 192, 16):
            for x in range(8, 248, 16):
                s.draw('ground/g%d' % g, x, y)
        at = word(0x6CBD + 2 * level)
        cells = {(n % 15, n // 15): MEM[at + n] & 15 for n in range(180) if MEM[at + n] & 15}
        shaded = set()
        for bx, by in cells:
            for ox in range(0, 24, 8):
                for oy in (0, 8):
                    q = (8 + bx * 16 + 8 + ox - 8, 32 + by * 8 + oy)
                    shaded.add(q)
        for x, y in shaded:
            if x < 248:
                s.shadow(x, y, 8, 8)
        s.shadow(8, 8, 240, 8)
        s.shadow(8, 16, 8, 176)
        at = word(0x8E06 + 2 * level)
        for n in range(MEM[at]):
            s.draw('magnet/' + ('off' if n % 2 == 0 else 'on'), MEM[at + 1 + 2 * n], MEM[at + 2 + 2 * n])
        for (bx, by), k in cells.items():
            s.draw('block/' + ('shapes' if k < 6 else 'twice' if k < 10 else 'solid'), 8 + bx * 16, 32 + by * 8, 8 * k, (0, 8))
        for x, name in enumerate(('a', 'b', 'c', 'b', 'd', 'e', 'd', 'f')):
            s.draw('border/top_' + name, x * 32, 0)
        for x, tube, pipe in ((0, 'side_a', 'side_c'), (248, 'side_b', 'side_d')):
            for y in (8 + 0, 48, 104, 160):
                s.draw('border/' + tube, x, y if y > 8 else -8 + 0)
            for y in (24, 80, 136):
                s.draw('border/' + pipe, x, y)
        for x, name in ((28, '1up'), (124, 'hi'), (204, '2up')):
            s.draw('panel/' + name, x, 12)
        for x in (16, 104, 192):
            for n, digit in enumerate('012345' if x == 16 else '100000' if x == 104 else '006789'):
                s.draw('panel/digits', x + 8 * n, 21, 0, (int(digit), 8))
        for x in (8, 24):
            s.draw('panel/life', x, 185)
        s.sprite('bat/' + ('normal', 'gun5', 'wide', 'normal')[g], 112, 173)
        s.sprite('ball/' + ('normal', 'smash')[g & 1], 150, 140)
        s.sprite('ball/normal', 60, 150)
        s.sprite('alien/saucer%d' % g, 40, 130)
        s.sprite('alien/bird%d' % g, 190, 135)
        s.sprite('prize/p%d' % (g * 2), 80, 125)
        s.sprite('prize/p%d' % (g * 2 + 1), 216, 155)
        s.sprite('bomb/bomb', 175, 160)
        s.sprite('burst/b%d' % (g + 1), 120, 135)
        s.sprite('points/p400', 30, 160)
        s.save('play%d' % level)


if __name__ == '__main__':
    main()
