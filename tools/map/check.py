#!/usr/bin/env python3
"""Decodes every item of map.json and writes it to build/map/.

Stops when an item is outside the file, when two items share bytes that they
should not, when a pointer of a table leads to no item, or when a text or a
level has a value that cannot be. Then it lists the bytes that no item has.
"""
import json
import os
import sys

from PIL import Image

from orig import BASE, DATA, MEM, OFFSET, OUT, SCREEN_OFFSET

HERE = os.path.dirname(os.path.abspath(__file__))
LETTERS = '0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ??' + ' ' * 5
with open(os.path.join(HERE, 'map.json')) as f:
    items = json.load(f)
errors = []
starts = {int(i['address'], 16): i for i in items if 'address' in i}


def bytes_of(i):
    return b''.join(DATA[p['offset']:p['offset'] + p['length']] for p in i['pieces'])


def save(id_, image):
    path = os.path.join(OUT, id_ + '.png')
    os.makedirs(os.path.dirname(path), exist_ok=True)
    image.save(path)


def bits(raw, w, h, masked):
    im = Image.new('P', (w * 8, h), 1)
    im.putpalette([0, 0, 0, 90, 90, 160, 255, 255, 255, 255, 0, 0] + [0] * 756)
    step = 2 if masked else 1
    for y in range(h):
        for x in range(w * 8):
            at, bit = (y * w + (x >> 3)) * step, 7 - (x & 7)
            if masked:
                m, v = raw[at] >> bit & 1, raw[at + 1] >> bit & 1
                im.putpixel((x, y), (0, 2)[v] if m else (1, 3)[v])
            else:
                im.putpixel((x, y), (0, 2)[raw[at] >> bit & 1])
    return im


ids, end, missing, texts = set(), 0, [], []
for i in items:
    p, raw = i['pieces'][0], bytes_of(i)
    if i['id'] in ids:
        errors.append(i['id'] + ': twice')
    ids.add(i['id'])
    if len(raw) != p['length']:
        errors.append(i['id'] + ': outside the file')
    if 'address' in i and i['id'] != 'loading/screen' and p['offset'] != OFFSET + int(i['address'], 16) - BASE:
        errors.append(i['id'] + ': the address and the offset differ')
    if p['offset'] < end and i['id'] != 'alien/bird4':
        errors.append(i['id'] + ': shares bytes with the item before it')
    if p['offset'] > end:
        missing.append((end, p['offset']))
    end = max(end, p['offset'] + p['length'])
    kind = i['kind']
    if kind == 'sprite':
        if (raw[0], raw[1]) != (i['width_bytes'], i['height']) and i['id'] != 'panel/digits':
            errors.append(i['id'] + ': the size differs')
        if len(raw) != 2 + 2 * raw[0] * raw[1]:
            errors.append(i['id'] + ': the length differs')
        save(i['id'], bits(raw[2:], raw[0], raw[1], True))
    elif kind in ('bitmap', 'font'):
        w, h, skip = i['width_bytes'], i['height'] * i.get('count', 1), 2 if i['id'] != 'block/shapes' and kind != 'font' else 0
        if len(raw) != skip + w * h:
            errors.append(i['id'] + ': the length differs')
        rows = raw[skip:]
        if i.get('rows') == 'bottom-up':
            rows = b''.join(rows[y * w:y * w + w] for y in range(h - 1, -1, -1))
        save(i['id'], bits(rows, w, h, False))
    elif kind == 'screen':
        im = Image.new('L', (256, 192))
        for y in range(192):
            for x in range(256):
                im.putpixel((x, y), 255 * (raw[(y & 0xC0) << 5 | (y & 7) << 8 | (y & 0x38) << 2 | x >> 3] >> (7 - (x & 7)) & 1))
        save(i['id'], im)
    elif kind == 'pointers':
        for n in range(0, len(raw), 2):
            a = raw[n] | raw[n + 1] << 8
            if a and a not in starts and i['id'] not in ('table/types', 'table/draw', 'table/block_shine', 'table/routines', 'table/sounds') \
                    and not any(s <= a < s + j['pieces'][0]['length'] and j['kind'] in ('room',) for s, j in starts.items()):
                errors.append('%s: %04X is no item' % (i['id'], a))
            if i['id'] == 'table/types' and not 0x7796 <= a < 0x786A:
                errors.append('%s: %04X is not in the frame table' % (i['id'], a))
            if i['id'] in ('table/routines', 'table/sounds') and not any(
                    s <= a < s + j['pieces'][0]['length'] and j['kind'] == 'code' for s, j in starts.items()):
                errors.append('%s: %04X is not code' % (i['id'], a))
    elif kind == 'level':
        for v in raw:
            if v != 0xC0 and not (1 <= v & 15 <= 14 and v & 0xD0 in (0, 0x10)):
                errors.append('%s: a block %02x' % (i['id'], v))
        with open(os.path.join(OUT, 'levels.txt'), 'a' if i['id'] != 'level/l0' else 'w') as f:
            f.write(i['id'] + '\n' + '\n'.join(' '.join('..' if v == 0xC0 else '%02x' % v for v in raw[r:r + 15])
                                              for r in range(0, 180, 15)) + '\n')
    elif kind == 'texts':
        at = 0
        for _ in range(i['count']):
            x, y, colour, n = raw[at:at + 4]
            letters = raw[at + 4:at + 4 + (n & 63)]
            if any(c > 0x2A for c in letters) or x + 8 * len(letters) > 256 or y > 191:
                errors.append('%s: not a text at %d' % (i['id'], at))
            texts.append('%s: x %d y %d colour %02x "%s"' % (i['id'], x, y, colour, ''.join(LETTERS[c] for c in letters)))
            at += 4 + (n & 63)
        if at != len(raw):
            errors.append(i['id'] + ': a text goes past the end')
if end != len(DATA):
    missing.append((end, len(DATA)))
with open(os.path.join(OUT, 'texts.txt'), 'w') as f:
    f.write('\n'.join(texts) + '\n')
for a, b in missing:
    print('no item: offset %d to %d' % (a, b - 1))
print('%d items, %d errors, %d bytes in no item' % (len(items), len(errors), sum(b - a for a, b in missing)))
if errors:
    sys.exit('\n'.join(errors))
