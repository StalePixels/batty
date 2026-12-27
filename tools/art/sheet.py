#!/usr/bin/env python3
"""Makes a sheet of a group in build/art/: the original above the finished picture.

usage: sheet.py SCALE NAME PATTERN [PATTERN ...]
"""
import fnmatch
import os
import sys

from PIL import Image

import palette
import plan
from paint import INK, OPEN, TABLE, rows_of

BEHIND = [palette.rgb(palette.SETS['ground%d' % n][plan.GROUND + 4]) for n in range(4)]
OLD = [(214, 214, 0), (0, 214, 0), (0, 214, 214), (214, 214, 214)]


def main():
    scale, name = int(sys.argv[1]), sys.argv[2]
    ids = [i for i in TABLE if any(fnmatch.fnmatch(i, p) for p in sys.argv[3:])]
    sheet = Image.new('RGB', (1500, 3000), (24, 24, 32))
    x = y = 6
    tall = 0
    for n, id_ in enumerate(ids):
        art = Image.open(os.path.join(plan.ROOT, 'art', id_ + '.png'))
        w, h = art.size
        old, new = Image.new('RGB', (w, h)), Image.new('RGB', (w, h))
        back = n % 4
        old.putdata([OLD[back] if v == OPEN else (255,) * 3 if v == INK else (0,) * 3 for r in rows_of(TABLE[id_]) for v in r])
        colours = art.getpalette()
        new.putdata([BEHIND[back] if v == plan.CLEAR else tuple(colours[3 * v:3 * v + 3]) for v in art.getdata()])
        if x + w * scale > sheet.width - 6:
            x, y, tall = 6, y + tall + 10, 0
        sheet.paste(old.resize((w * scale, h * scale), Image.NEAREST), (x, y))
        sheet.paste(new.resize((w * scale, h * scale), Image.NEAREST), (x, y + h * scale + 4))
        x += w * scale + 8
        tall = max(tall, 2 * h * scale + 4)
    sheet.crop((0, 0, sheet.width, y + tall + 6)).save(os.path.join(plan.ROOT, 'build', 'art', name + '.png'))


if __name__ == '__main__':
    main()
