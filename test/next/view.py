#!/usr/bin/env python3
"""Compares the screen of the Next with what should be on it, pixel by pixel.

usage: view.py [-r] [ROUND ...]     -r the release build; rounds 0, 1, 2 and 6 with none

For 16 pictures of the busiest scene in each round, the state of the rules says
what is there. Sprite memory and Layer 2 must then have the pictures of art/ at
those places, in the right order. BATTY_HARNESS is the folder of pinesy-harness.
"""
import concurrent.futures
import os
import shutil
import subprocess
import sys

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
WORK = os.path.join(ROOT, 'build', 'test')
sys.path.insert(0, os.path.join(ROOT, 'tools', 'map'))
from items import SPRITES, word  # noqa: E402
HARNESS = os.environ.get('BATTY_HARNESS') or sys.exit('BATTY_HARNESS is not set: the folder of pinesy-harness')
BUILD = os.path.join(ROOT, 'build', 'release' if '-r' in sys.argv else 'debug')
MOVED = {0x7D4E: 0x7E38, 0x828A: 0x7F42, 0x81F2: 0x8188}
CLEAR = 227
pictures = {}


def picture(name):
    if name not in pictures:
        im = Image.open(os.path.join(ROOT, 'art', name + '.png'))
        pictures[name] = (im.width, im.height, list(im.getdata()))
    return pictures[name]


def shade():
    text = open(os.path.join(ROOT, 'src', 'game', 'shade.h')).read()
    return [int(x) for x in text[text.index('= {') + 3:text.index('}')].split(',') if x.strip()]


SHADE = shade()


def put(screen, name, x, y, rows=99, first=0):
    w, h, p = picture(name)
    for r in range(first, min(h, rows)):
        for c in range(w):
            v = p[r * w + c]
            if v != CLEAR and 0 <= y + r < 192 and 0 <= x + c < 256:
                screen[(y + r) * 256 + x + c] = v


def sprites_expected(things):
    out = [CLEAR] * 49152
    for n in range(11):
        t = things[n * 22:n * 22 + 22]
        if not t[0] or t[0] & 128 or t[0] == 3:
            continue
        a = word(word(0x777E + 2 * t[0]) + 2 * t[1])
        a = 0x7B16 if 0x7B48 <= a < 0x7D4E else MOVED.get(a, a)
        put(out, SPRITES[a], t[2], t[4], 12 if t[0] == 4 and t[1] == 6 else 17 if a == 0x8778 else 99)
    return out


def sprites_shown(attributes, patterns):
    out, size = [CLEAR] * 49152, len(attributes) // 128
    count = 0
    for n in range(127, -1, -1):
        a = attributes[n * size:n * size + size]
        if not a[3] & 128:
            continue
        count += 1
        x, y, p = a[0] | (a[2] & 1) << 8, a[1], (a[3] & 63) * 256
        for r in range(16):
            for c in range(16):
                v = patterns[p + r * 16 + c]
                if v != CLEAR and 0 <= y - 32 + r < 192 and 0 <= x - 32 + c < 256:
                    out[(y - 32 + r) * 256 + x - 32 + c] = v
    return out, count


def ground_expected(cells, now, other, magnets, magnets_n, shines, mode, best):
    out = [0] * 49152
    _, _, ground = picture('ground/g%d' % (now[2] & 3))
    there = lambda cx, cy: 1 <= cx <= 30 and 4 <= cy < 16 and not cells[(cy - 4) * 15 + (cx - 1) // 2] & 128
    for cy in range(24):
        for cx in range(32):
            dark = cx == 1 or cy == 1 or there(cx - 1, cy - 1)
            for i in range(64):
                x, y = cx * 8 + i % 8, cy * 8 + i // 8
                out[y * 256 + x] = ground[(y & 15) * 16 + (x & 15)] + (16 if dark else 0)
    for n in range(4):
        y = 160 - 56 * n
        put(out, 'border/side_a', 0, y)
        put(out, 'border/side_b', 248, y)
        if n < 3:
            put(out, 'border/side_c', 0, y - 24)
            put(out, 'border/side_d', 248, y - 24)
    for n, c in enumerate('abcbdedf'):
        put(out, 'border/top_' + c, n * 32, 0)
    for name, x in (('panel/1up', 0x1C), ('panel/2up', 0xCC), ('panel/hi', 0x78)):
        put(out, name, x, 12)
    if mode == 2:
        put(out, 'panel/post', 0x7D, 0xA9)
    w, _, digits = picture('panel/digits')
    for score, x0 in ((now[4:7], 16), (other[4:7], 192), (best, 104)):
        for i in range(6):
            d = score[2 - i // 2] >> (0 if i & 1 else 4) & 15
            for k in range(64):
                v = digits[(d * 8 + k // 8) * w + k % 8]
                if v != CLEAR:
                    out[(21 + k // 8) * 256 + x0 + i * 8 + k % 8] = v
    for n in range(1, now[0]):
        put(out, 'panel/life', 8 + (n - 1) * 16, 185)
    for n in range(magnets_n):
        frame, x, y = magnets[n * 3:n * 3 + 3]
        put(out, 'magnet/off', x - 5, y - 5)
        if frame & 1:
            put(out, 'magnet/on', x - 5, y - 5)
    shining = {shines[i + 1] for i in range(0, 10, 2) if shines[i]}
    skip = set()
    for n in range(180):
        if cells[n] & 128:
            continue
        colour, cx, cy = cells[n] & 15, 1 + n % 15 * 2, 4 + n // 15
        w, _, p = picture('block/shapes' if colour < 6 else 'block/twice' if colour < 11 else 'block/solid')
        for i in range(128):
            x, y = cx * 8 + i % 16, cy * 8 + i // 16
            if n in shining:
                skip.add(y * 256 + x)
            v = p[(i // 16) * w + i % 16]
            if v != CLEAR:
                v += colour * 8
                out[y * 256 + x] = SHADE[v] if x < 16 else v
    return out, skip


def run(n):
    folder = os.path.join(WORK, 'view%d' % n)
    shutil.rmtree(folder, ignore_errors=True)
    os.makedirs(folder)
    with open(folder + '.scn', 'w') as f:
        f.write('put %s/batty.nex /batty/batty.nex\nput %s/original/batty.tap /batty/batty.tap\nautostart .cd "/batty"\n'
                'autostart .nexload batty.nex\nno-network\nkeytiming 0.1 0.1 0.1\nkey 13 3\nkey 14 0\nseconds 29\nsnap 28\n' % (BUILD, ROOT))
    env = dict(os.environ, BATTY_MAP=os.path.join(BUILD, 'tmp', 'batty.map'), BATTY_OUT=folder + '.txt', BATTY_WORST='1', BATTY_VIEW=folder,
               BATTY_ROUND=str(n), PINESY_HARNESS_PROBE=os.path.join(HERE, 'time.lua'))
    subprocess.run([os.path.join(HARNESS, 'run.py'), folder + '.scn'], env=env, stdout=subprocess.DEVNULL)
    bad, most, total = [], 0, 0
    for name in sorted(x for x in os.listdir(folder) if x.endswith('.txt')):
        state, sprites = open(os.path.join(folder, name)).read().splitlines()
        things, cells, now, other, magnets, magnets_n, shines, mode, best = [bytes.fromhex(x) for x in state.split()]
        attributes, patterns = [bytes.fromhex(x) for x in sprites.split()]
        total += 1
        got, count = sprites_shown(attributes, patterns)
        most = max(most, count)
        want = sprites_expected(things)
        d = sum(p != q for p, q in zip(got, want))
        if d:
            bad.append('%s: %d pixels of the sprites differ' % (name, d))
        raw = open(os.path.join(folder, name[:-4] + '.bin'), 'rb').read()
        want, skip = ground_expected(cells, now, other, magnets, magnets_n[0], shines, mode[0], best)
        ds = []
        for bank in (0, 49152):
            ds.append([i for i in range(49152) if raw[bank + i] != want[i] and i not in skip])
        d = min(ds, key=len)
        if d:
            bad.append('%s: %d pixels of Layer 2 differ, the first at %d, %d' % (name, len(d), d[0] % 256, d[0] // 256))
    ok = not bad and total >= 8
    return ok, 'round %d: %d pictures, at most %d sprites, all of the level %d. %s' % (n + 1, total, most, now[2] + 1, '; '.join(bad[:6]))


rounds = [int(a) for a in sys.argv[1:] if a != '-r'] or [0, 1, 2, 6]
with concurrent.futures.ThreadPoolExecutor(4) as pool:
    results = list(pool.map(run, rounds))
for ok, text in results:
    print(('ok    ' if ok else 'FAIL  ') + text)
sys.exit(not all(ok for ok, _ in results))
