#!/usr/bin/env python3
"""Writes map.json: every part of the original, from the tables that lead to it.

Addresses and sizes are read from the original's own tables where it has one.
Code is an item for each run that the start, the tables and the patched jumps
reach (dis.py).
"""
import json
import os

import dis
from orig import BASE, DATA, MEM, OFFSET, SIZE, SRC

HERE = os.path.dirname(os.path.abspath(__file__))
items = []


def word(a):
    return MEM[a] | MEM[a + 1] << 8


def add(id_, kind, address, length, **more):
    items.append(dict({'id': id_, 'kind': kind, 'pieces': [{'file': 1, 'offset': SRC[address], 'length': length}],
                       'address': '0x%04X' % address}, **more))


def sprite(id_, address, used_by):
    w, h = MEM[address], MEM[address + 1]
    add(id_, 'sprite', address, 2 + 2 * w * h, width_bytes=w, height=h, masked=True, used_by=used_by)


def file_item(id_, offset, length, kind='tape'):
    items.append({'id': id_, 'kind': kind, 'pieces': [{'file': 1, 'offset': offset, 'length': length}]})


file_item('tape/header', 0, 21)
file_item('tape/loader_start', 21, 3)
file_item('tape/loader', 24, 41, 'basic')
file_item('tape/loader_end', 65, 1)
file_item('tape/screen_start', 66, 3)
add('loading/screen', 'screen', 0x4000, 6912, used_by='the loader')
file_item('tape/screen_end', 6981, 1)
file_item('tape/game_start', 6982, 3)
file_item('tape/game_end', OFFSET + SIZE, 1)

SPRITES = {
    0x7E38: 'bat/normal', 0x7EF2: 'bat/left', 0x7EA2: 'bat/right', 0x7F42: 'bat/wide',
    0x7FE0: 'bat/gun1', 0x804A: 'bat/gun2', 0x80B4: 'bat/gun3', 0x811E: 'bat/gun4', 0x8188: 'bat/gun5',
    0x7B16: 'ball/normal', 0x7A8C: 'ball/smash',
    0x8B6C: 'prize/p0', 0x8C0C: 'prize/p1', 0x8CEA: 'prize/p2', 0x8B22: 'prize/p3', 0x8BB0: 'prize/p4',
    0x8C44: 'prize/p5', 0x891C: 'prize/p6', 0x8A6A: 'prize/p7', 0x8C94: 'prize/p8', 0x8AC6: 'prize/p9',
    0x89C0: 'prize/p6b', 0x786A: 'bomb/bomb',
    0x7DD2: 'shot/s0', 0x7DE4: 'shot/s1', 0x7DF6: 'shot/s2', 0x7E04: 'shot/s3', 0x7E14: 'shot/s4', 0x7E26: 'shot/s5',
    0x8342: 'spark/s0', 0x8370: 'spark/s1', 0x8386: 'spark/s2', 0x8398: 'spark/s3', 0x83A6: 'spark/s4',
    0x83B0: 'alien/saucer0', 0x8406: 'alien/saucer1', 0x8462: 'alien/saucer2', 0x84C4: 'alien/saucer3',
    0x852C: 'alien/saucer4', 0x859A: 'alien/saucer5',
    0x860E: 'alien/bird0', 0x866A: 'alien/bird1', 0x86C6: 'alien/bird2', 0x8722: 'alien/bird3', 0x8778: 'alien/bird4',
    0x87E6: 'burst/b0', 0x881C: 'burst/b1', 0x8852: 'burst/b2', 0x888C: 'burst/b3', 0x88CE: 'burst/b4',
    0x7ABE: 'points/p400',
    0x7AFC: 'panel/life', 0x68ED: 'panel/1up', 0x691F: 'panel/2up', 0x6951: 'panel/hi',
    0x7A2A: 'panel/post', 0x7938: 'magnet/off', 0x78AC: 'magnet/on',
}
FRAMES = {1: ('bat', 20), 2: ('ball', 9), 3: ('panel', 8), 4: ('prize', 11), 5: ('shot', 6), 6: ('jet', 3), 7: ('spark', 5),
          8: ('saucer', 10), 9: ('bird', 14), 10: ('burst', 10), 11: ('points', 1)}
for a, id_ in SPRITES.items():
    sprite(id_, a, 'the frame tables')
add('panel/digits', 'sprite', 0x6973, 162, width_bytes=10, height=8, masked=True,
    used_by='print of the scores, 16 bytes for each digit from 0x6975')
for a, ids in ((0x7D4E, 'bat'), (0x828A, 'bat_wide'), (0x81F2, 'bat_gun')):
    n = dict(bat=4, bat_wide=6, bat_gun=4)[ids]
    add('room/' + ids + '_moved', 'room', a, 2 + 2 * (n + 1) * 13, used_by='the start-up puts a copy moved by 4 pixels here')
add('room/ball_moved', 'room', 0x7B48, 7 * 74, used_by='the start-up puts copies moved by 1 to 7 pixels here')

add('table/moved', 'table', 0x68D7, 22, used_by='start-up: picture, which moves, where to put the copies')
add('table/types', 'pointers', 0x7780, 22, used_by='the frame table of each type of thing')
add('table/frames', 'pointers', 0x7796, 0x786A - 0x7796, used_by='the frames of types 1, 2, 4, 5, 6, 7, 9, 3, 11, 10, 8')
add('font/letters', 'font', 0x6A15, 49 * 6, width_bytes=1, height=6, count=49, used_by='print of texts, by the number of the letter')
add('unused/after_letters', 'unused', 0x6B3B, 4)
a = 0x6B3F
border = []
for name in ('side_a', 'side_b', 'side_c', 'side_d', 'top_a', 'top_b', 'top_c', 'top_d', 'top_e', 'top_f'):
    w, h = MEM[a], MEM[a + 1]
    n = 2 + w * h
    cells = 2 + MEM[a + n] * MEM[a + n + 1]
    border.append((name, a))
    add('border/' + name, 'bitmap', a, n, width_bytes=w, height=h, rows='bottom-up', used_by='the frame of the screen')
    add('border/' + name + '_colours', 'colours', a + n, cells, used_by='the frame of the screen')
    a += n + cells
assert a == 0x6CBD, hex(a)
add('table/levels', 'pointers', 0x6CBD, 30, used_by='the address of each level')
for n in range(15):
    add('level/l%d' % n, 'level', word(0x6CBD + 2 * n), 180, used_by='15 x 12 blocks')

add('table/magnets', 'pointers', 0x8E06, 32, used_by='the magnets of each level')
seen = {}
for n in range(15):
    seen.setdefault(word(0x8E06 + 2 * n), n)
for a, n in sorted(seen.items()):
    add('magnets/l%d' % n, 'magnets', a, 1 + 2 * MEM[a], used_by='number, then x and y of each')
add('state/magnets', 'state', 0x8DB7, 0x8E06 - 0x8DB7)
add('state/clock', 'state', 0x8D46, 6, used_by='pass, random number, and where it reads')
add('state/magnet_shown', 'state', 0x8E70, 2)
add('state/keys', 'state', 0x8ED9, 1)
add('table/grounds', 'pointers', 0x8EE0, 8, used_by='the background of rounds 0 to 3 of each 4')
for n in range(4):
    a = word(0x8EE0 + 2 * n)
    add('ground/g%d' % n, 'bitmap', a, 34, width_bytes=2, height=16, rows='bottom-up')
    add('ground/g%d_colours' % n, 'colours', a + 34, 6)


def texts(name, address, count):
    start = address
    for _ in range(count):
        address += 4 + (MEM[address + 3] & 63)
    add('text/' + name, 'texts', start, address - start, count=count)


texts('round', 0x8FAD, 2)
texts('game_on', 0x8FC5, 1)
texts('scores', 0x8FD1, 22)
add('state/entry', 'state', 0x90E2, 6)
texts('enter_name', 0x90E8, 2)
add('state/entry_at', 'state', 0x9229, 2)
add('table/clear', 'table', 0x922B, 6)
add('table/menu', 'table', 0x92B7, 10)
for name, a in (('control1', 0x92C1), ('control2', 0x9303), ('control_none', 0x9345), ('player1', 0x938C), ('player2', 0x93C2)):
    add('menu/' + name, 'bitmap', a, 2 + MEM[a] * MEM[a + 1], width_bytes=MEM[a], height=MEM[a + 1], rows='bottom-up')
add('table/menu_clear', 'table', 0x9387, 3)
add('state/menu', 'state', 0x938A, 2)
texts('menu', 0x954D, 15)
add('state/menu_line', 'state', 0x9614, 8)
add('table/menu_flash', 'table', 0x9643, 16)
add('state/bat_side', 'state', 0x9653, 1)
add('table/extra_lives', 'table', 0x9654, 9, used_by='the scores, in units of 10000, that give a life')
add('unused/after_wide_bat', 'unused', 0x8276, 20)
add('code/draw_even', 'code', 0x9A27, 17, used_by='the copy loops, at a whole byte')
add('code/draw_moved', 'code', 0x9AC0, 1, used_by='the copy loops, between bytes')
add('code/draw_moved2', 'code', 0x9AC3, 13, used_by='the copy loops, between bytes')
for a, n in ((0xA94B, 36), (0xAC8C, 11), (0xAE49, 57), (0xC18C, 28)):
    add('unused/code%04x' % a, 'unused', a, n, used_by='code that nothing calls')
add('unused/after_players', 'unused', 0xBDCC, 3)
add('unused/end', 'unused', 0xC26E, 6)
add('state/level_at', 'state', 0x9789, 2)
add('state/draw', 'state', 0x97DC, 2)
add('state/draw2', 'state', 0x97FF, 2)
add('table/draw', 'pointers', 0x98DA, 0x9910 - 0x98DA, used_by='entries into the copy loops, and the cost of each type of thing')
add('state/draw3', 'state', 0x9AC1, 2)
add('state/things', 'things', 0x9AD0, 11 * 22, used_by='11 things of 22 bytes')
add('state/panel_things', 'things', 0x9BC2, 0x9C08 - 0x9BC2)
add('state/boxes', 'state', 0x9C08, 29)
add('state/smash', 'state', 0x9D59, 1)
add('table/prizes_now', 'table', 0x9E4A, 32, used_by='which prize a block gives; the start of a round copies one of the next two')
add('table/prizes_early', 'table', 0x9E6A, 32)
add('table/prizes_late', 'table', 0x9E8A, 32)
add('table/alien_start', 'table', 0x9F27, 16)
add('table/routines', 'pointers', 0x9F3E, 22, used_by='the routine of each type of thing')
add('state/gun_side', 'state', 0xA160, 1)
add('state/ball_magnets', 'state', 0xA270, 14)
add('state/fall', 'state', 0xA557, 3)
add('state/bounces', 'state', 0xA65A, 1)
add('state/bat_change2', 'state', 0xA66B, 1)
add('state/bat_change', 'state', 0xA85F, 1)
add('state/extra_given', 'state', 0xA899, 1)
add('state/lift', 'state', 0xA8CF, 3)
add('table/bird_turns', 'table', 0xA96F, 8)
add('state/alien_home', 'state', 0xAA7B, 2)
add('table/bat_zones', 'table', 0xABEE, 28)
add('table/bat_angles', 'table', 0xAC0A, 24)
add('table/sines', 'table', 0xAD58, 17)
add('block/colours', 'table', 0xAEEC, 15)
add('state/block_at', 'state', 0xAEFB, 4)
add('block/shapes', 'bitmap', 0xAEFF, 112, width_bytes=2, height=56, used_by='7 shapes of 16 x 8, in the order of the memory')
add('table/block_shine', 'pointers', 0xAF6F, 18, used_by='the shapes that a new block shows, one after the other')
add('table/row_scores', 'table', 0xAFE4, 24)
add('state/text', 'state', 0xB616, 3)
add('state/shines', 'state', 0xB6F4, 35, used_by='5 blocks that shine')
add('state/iy', 'state', 0xB793, 2)
add('state/players', 'state', 0xB79E, 54)
add('state/game', 'state', 0xB7E4, 20)
add('state/bat_line2', 'state', 0xB8D6, 1)
add('table/pixel_masks', 'table', 0xB969, 8)
add('state/bat_line', 'state', 0xB971, 3)
texts('hidden', 0xB989, 2)
texts('game_over', 0xBD99, 2)
texts('players', 0xBDB9, 1)
add('table/border_top', 'pointers', 0xBFE7, 16)
add('table/border_mask', 'table', 0xBFF7, 30)
add('state/sounds', 'state', 0xC0B8, 35, used_by='5 sounds that play')
add('table/sounds', 'pointers', 0xC0DB, 24, used_by='the routine of each sound')

# the code
code, _, _ = dis.trace(dis.entries())
taken = set()
for i in items:
    p = i['pieces'][0]
    if 'address' in i and int(i['address'], 16) >= BASE:
        taken.update(range(int(i['address'], 16), int(i['address'], 16) + p['length']))
run = None
for a in range(BASE, BASE + SIZE + 1):
    inside = a not in taken and any(a - k in code and k < code[a - k][0] for k in range(4))
    if inside and run is None:
        run = a
    elif not inside and run is not None:
        add('code/x%04x' % run, 'code', run, a - run)
        run = None

items.sort(key=lambda i: i['pieces'][0]['offset'])
if __name__ == '__main__':
    with open(os.path.join(HERE, 'map.json'), 'w') as f:
        f.write('[\n' + ',\n'.join('  ' + json.dumps(i) for i in items) + '\n]\n')
    end = 0
    for i in items:
        p = i['pieces'][0]
        # The last row of alien/bird3 is the start of alien/bird4, in the original too.
        if p['offset'] != end and i['id'] != 'alien/bird4':
            print('%s %04x-%04x %s' % ('GAP' if p['offset'] > end else 'OVERLAP', end - OFFSET + BASE, p['offset'] - OFFSET + BASE - 1, i['id']))
        end = max(end, p['offset'] + p['length'])
    print(len(items), 'items; the file ends at', len(DATA), 'and the items at', end)
