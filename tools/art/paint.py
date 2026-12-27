"""Reads the original's pixels, and what the painters have in common.

A pixel of the original is INK (a set bit), PAPER (a clear bit) or OPEN (its
mask shows what is behind). A Canvas has those in `o` and the finished indexes
in `p`. x goes right and y down.
"""
import json
import math
import os
import sys

from PIL import Image

import palette
import plan

sys.path.insert(1, os.path.join(plan.ROOT, 'tools', 'map'))
from orig import MEM  # noqa: E402

PAPER, INK, OPEN = 0, 1, 2
AROUND4 = ((0, -1), (-1, 0), (1, 0), (0, 1))
AROUND8 = AROUND4 + ((-1, -1), (1, -1), (-1, 1), (1, 1))

with open(os.path.join(plan.ROOT, 'gfx', 'pictures.json')) as f:
    TABLE = {p['id']: p for p in json.load(f)['pictures']}


def rows_of(p):
    """The original's pixels, from the top."""
    at, rows = int(p['address'], 16), []
    masked = p.get('masked')
    for _ in range(p['height'] * p.get('count', 1)):
        row = []
        for _ in range(p['width_bytes']):
            cover = MEM[at] if masked else 255
            at += 1 if masked else 0
            bits = MEM[at]
            at += 1
            row += [(INK if bits & bit else PAPER) if cover & bit else OPEN
                    for bit in (128, 64, 32, 16, 8, 4, 2, 1)]
        rows.append(row)
    return rows[::-1] if p.get('rows') == 'bottom-up' else rows


class Canvas:
    def __init__(self, id_, sets=None, rows=None):
        self.id = id_
        self.sets = sets or TABLE[id_]['sets']
        self.o = rows or rows_of(TABLE[id_])
        self.h, self.w = len(self.o), len(self.o[0])
        self.p = [[plan.CLEAR if v == OPEN else None for v in row] for row in self.o]

    def at(self, x, y, outside=OPEN):
        return self.o[y][x] if 0 <= x < self.w and 0 <= y < self.h else outside

    def points(self, kind=None):
        return [(x, y) for y in range(self.h) for x in range(self.w) if kind is None or self.o[y][x] == kind]

    def near(self, x, y, kind, around=AROUND8):
        return any(self.at(x + dx, y + dy) == kind for dx, dy in around)

    def flood(self, starts, around=AROUND4, wrap=False):
        """The points of one kind that join with the starts."""
        todo, seen = list(starts), set(starts)
        while todo:
            x, y = todo.pop()
            for dx, dy in around:
                q = (x + dx, y + dy)
                if wrap:
                    q = (q[0] % self.w, q[1] % self.h)
                if q not in seen and 0 <= q[0] < self.w and 0 <= q[1] < self.h and self.o[q[1]][q[0]] == self.o[y][x]:
                    seen.add(q)
                    todo.append(q)
        return seen

    def regions(self, kind, around=AROUND4, wrap=False):
        left, out = self.points(kind), []
        seen = set()
        for q in left:
            if q not in seen:
                r = self.flood([q], around, wrap)
                seen |= r
                out.append(r)
        return out

    def put(self, points, index):
        for x, y in points:
            self.p[y][x] = index(x, y) if callable(index) else index

    def bevel(self, points, ramp, base, up=1, down=1):
        """A flat piece with a light edge at the upper left and a dark one at the lower right."""
        inside = set(points)
        for x, y in inside:
            step = base
            if (x, y - 1) not in inside or (x - 1, y) not in inside:
                step += up
            elif (x, y + 1) not in inside or (x + 1, y) not in inside:
                step -= down
            self.p[y][x] = ramp[max(0, min(len(ramp) - 1, step))]

    def ball(self, points, ramp, low=2, high=6, box=None):
        """A ball: the light is where its side faces the upper left."""
        x0, y0, x1, y1 = box or bounds(points)
        cx, cy, rx, ry = (x0 + x1) / 2, (y0 + y1) / 2, (x1 - x0) / 2 + .7, (y1 - y0) / 2 + .7
        for x, y in points:
            u, v = (x - cx) / rx, (y - cy) / ry
            w = math.sqrt(max(0, 1 - u * u - v * v))
            light = -.5 * u - .6 * v + .62 * w
            self.p[y][x] = ramp[max(low, min(high, int(round(low + (high - low) * (light + .25) / 1.2))))]

    def shadows(self):
        """The paper that touches no ink: the shadow of the thing."""
        return [q for q in self.points(PAPER) if not self.near(q[0], q[1], INK)]

    def rest(self, index):
        self.put([(x, y) for x, y in self.points() if self.p[y][x] is None], index)

    def save(self):
        path = os.path.join(plan.ROOT, 'art', self.id + '.png')
        left = [(x, y) for x, y in self.points() if self.p[y][x] is None]
        if left:
            raise SystemExit('%s: not painted: %s' % (self.id, left[:8]))
        for x, y in self.points(OPEN):
            if self.p[y][x] != plan.CLEAR:
                raise SystemExit('%s: paint outside the outline at %d, %d' % (self.id, x, y))
        im = Image.new('P', (self.w, self.h))
        im.putpalette([v for c in palette.full(*self.sets) for v in c])
        im.putdata([v for row in self.p for v in row])
        os.makedirs(os.path.dirname(path), exist_ok=True)
        im.save(path, transparency=plan.CLEAR)


def bounds(points):
    xs, ys = [x for x, _ in points], [y for _, y in points]
    return min(xs), min(ys), max(xs), max(ys)
