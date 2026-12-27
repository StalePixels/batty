#!/usr/bin/env python3
"""Writes gfx/pictures.json from map.json. Change the tables here, not there."""
import json
import os
import sys

from orig import BASE, MEM, OFFSET, ROOT, SIZE

HERE = os.path.dirname(os.path.abspath(__file__))
with open(os.path.join(HERE, 'map.json')) as f:
    ITEMS = {i['id']: i for i in json.load(f)}
pictures, data = [], []


def place(id_, skip):
    """The address of an item. The map and the region must agree on its bytes."""
    i = ITEMS[id_]
    a = int(i['address'], 16)
    if i['pieces'][0]['offset'] != OFFSET + a - BASE:
        sys.exit(id_ + ': the map and the region differ')
    return a + skip


def picture(id_, item, palette, skip=2, **more):
    i = ITEMS[item]
    count = more.pop('count', i.get('count', 1))
    p = {'id': id_, 'region': 'game', 'address': '0x%04X' % place(item, skip), 'kind': 'font' if count > 1 else 'bitmap',
         'width_bytes': more.pop('width', i.get('width_bytes')), 'height': more.pop('height', i.get('height'))}
    if count > 1:
        p['count'] = count
    if i.get('masked'):
        p['masked'] = True
    if i.get('rows'):
        p['rows'] = i['rows']
    pictures.append(dict(p, sets=[palette], **more))


for i in ITEMS.values():                # the hardware sprites
    if i['kind'] == 'sprite' and i['id'].split('/')[0] not in ('panel', 'magnet'):
        picture(i['id'], i['id'], 'sprites')
for i in ITEMS.values():                # what is on Layer 2
    if i['kind'] == 'sprite' and i['id'].split('/')[0] in ('panel', 'magnet') and i['id'] != 'panel/digits':
        picture(i['id'], i['id'], 'common')
picture('panel/digits', 'panel/digits', 'common', width=1, count=10)
for i in ITEMS.values():
    if i['kind'] == 'bitmap' and i['id'].split('/')[0] in ('border', 'menu'):
        picture(i['id'], i['id'], 'menu' if i['id'].startswith('menu') else 'common')
picture('font/letters', 'font/letters', 'common', 0)
for n in range(4):
    picture('ground/g%d' % n, 'ground/g%d' % n, 'ground%d' % n)
# The shapes of a block: 0 is the whole block, 1 to 6 are for the shine. The
# last two are the same shape again, for blocks that take two hits and for
# blocks that never break.
picture('block/shapes', 'block/shapes', 'blocks', 0, height=8, count=7)
picture('block/twice', 'block/shapes', 'blocks', 0, height=8, count=1)
picture('block/solid', 'block/shapes', 'blocks', 0, height=8, count=1)

data.append({'id': 'all', 'region': 'game', 'address': '0x%04X' % BASE, 'length': SIZE})
tables = {
    'regions': [{'name': 'game', 'page': 48, 'first': '0x%04X' % BASE, 'pieces': [{'file': 1, 'offset': OFFSET, 'length': SIZE}]}],
    'groups': [{'name': 'game', 'region': 'game', 'page': 51, 'pages': 5,
                'pictures': list(dict.fromkeys(p['id'].split('/')[0] for p in pictures))}],
    'sets': [{'name': 'blocks', 'first': 0, 'count': 128}, {'name': 'menu', 'first': 0, 'count': 128},
             {'name': 'common', 'first': 128, 'count': 48}]
    + [{'name': 'ground%d' % n, 'first': 176, 'count': 32} for n in range(4)]
    + [{'name': 'sprites', 'first': 0, 'count': 256}],
    'pictures': pictures, 'data': data}
with open(os.path.join(ROOT, 'gfx', 'pictures.json'), 'w') as f:
    f.write('{\n' + ',\n'.join(' "%s": [\n%s\n ]' % (k, ',\n'.join('  ' + json.dumps(x) for x in v))
                              for k, v in tables.items()) + '\n}\n')
