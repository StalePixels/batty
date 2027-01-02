#!/usr/bin/env python3
"""Lays out the original's data and pictures in RAM, for the program.

usage: pack.py headers DIR       writes pics.h and regions.h, from the tables only
       pack.py own FILE          writes own.h, the places of the files in gfx/own/.
                                 It leaves a file that is right as it is
       pack.py data FILE         writes the palettes, the index of the pictures,
                                 the masks and the files of gfx/own/, which the
                                 build appends to the NEX. The file is empty when
                                 there are none

options: --tables FILE           gfx/pictures.json
         --config FILE           game.cfg
         --gfx DIR               the folder of masks/, palettes/ and own/ (gfx)

No command needs the original files.
"""
import argparse
import os
import re
import struct
import sys

sys.dont_write_bytecode = True
import config  # noqa: E402
import pictures  # noqa: E402
from pictures import PAGE, TableError, cname  # noqa: E402

SET_BYTES = 512
RECORD = '<BHHHBH'              # page, offset, width, height, flags, source
# flags of a record, as in disk.h
MASKED, BOTTOM_UP, SCREEN, BLANK = 1, 2, 4, 8


class Layout:
    def __init__(self, tables):
        self.tables = tables
        self.pictures = []          # (picture, page, offset), in the order of the groups
        self.groups = []            # (name, first page of masks, page, pages, first picture, pictures, region)
        numbers = {id(r): n for n, r in enumerate(tables.regions.values())}
        masks = 2
        for name, region, page, pages, prefixes in tables.groups:
            mine = [p for p in tables.pictures if p.group in prefixes]
            self.groups.append((name, masks, page, pages, len(self.pictures), len(mine), numbers.get(id(region), 0)))
            places = self.place(mine, name, pages)
            self.pictures += [(p, page + places[p.id][0], places[p.id][1]) for p in mine]
            masks += pages
        if masks > 256:
            raise TableError(f'the groups have {masks - 2} pages of pictures, more than 254')
        if len(tables.sets) * SET_BYTES > PAGE:
            raise TableError(f'more than {PAGE // SET_BYTES - 1} sets')
        if len(self.pictures) * struct.calcsize(RECORD) + len(tables.sets) > PAGE:
            raise TableError('too many pictures: the index does not fit in its page')
        self.length = masks * PAGE

    @staticmethod
    def place(mine, name, pages):
        """A place for each picture. None crosses the end of a page, except
        those of more than a page, which are 256 pixels wide and start one."""
        used, places = [0] * pages, {}
        for p in sorted(mine, key=lambda p: -p.size):
            size = p.size
            need = -(-size // PAGE)
            for i in range(pages - need + 1):
                if used[i] + size <= PAGE or (need > 1 and not any(used[i:i + need])):
                    places[p.id] = (i, used[i])
                    for k in range(need):
                        used[i + k] += min(size, PAGE)
                        size -= PAGE
                    break
            else:
                raise TableError(f'groups {name}: {p.id} does not fit in {pages} pages')
        return places


def write(path, data):
    os.makedirs(os.path.dirname(path) or '.', exist_ok=True)
    with open(path, 'wb') as f:
        f.write(data)


def define_rows(name, note, rows):
    return f'\n/* {note} */\n#define {name} \\\n    ' + ', \\\n    '.join(rows) + '\n'


def headers(lay, folder):
    tables = lay.tables
    top = '/* Written by tools/pack.py from gfx/pictures.json. Do not edit. */\n'
    out = [top, '/* disk.h says how to use these numbers. */\n#ifndef PICS_H\n#define PICS_H\n',
           '\n/* The pictures: numbers for pic_get. */\n']
    out += [f'#define PIC_{cname(p.id)} {i}\n' for i, (p, *_) in enumerate(lay.pictures)]
    out.append(f'#define PIC_COUNT {len(lay.pictures)}\n\n/* The groups: numbers for load_group. */\n')
    out += [f'#define GROUP_{cname(name)} {i}\n' for i, (name, *_) in enumerate(lay.groups)]
    out.append('\n/* The first picture of a group, and how many it has. */\n')
    out += [f'#define PICS_{cname(name)} {first}\n#define PICS_{cname(name)}_COUNT {count}\n'
            for name, _, _, _, first, count, _ in lay.groups if count]
    out.append('\n/* The palette files: numbers for load_palette. */\n')
    out += [f'#define SET_{cname(name)} {i}\n' for i, name in enumerate(tables.sets)]
    if tables.regions:
        out.append('\n/* The first page of each region. */\n')
        out += [f'#define DATA_{cname(r.name)} {r.page}\n' for r in tables.regions.values()]
    if tables.data:
        out.append('\n/* The rest of the data: offset in its region, and length. */\n')
        out += [f'#define DAT_{cname(name)} 0x{offset:04X}\n#define LEN_{cname(name)} {length}\n'
                for name, offset, length in tables.data]
    out.append('\n#endif\n')
    write(os.path.join(folder, 'pics.h'), ''.join(out).encode())

    pieces, regions = [], []
    for r in tables.regions.values():
        regions.append('{ %d, %d }' % (len(pieces), r.page))
        pieces += ['{ %d, %dUL, %d }' % (file - 1, offset, length) for file, offset, length in r.pieces]
        pieces.append('{ 0, 0UL, 0 }')
    out = [top, '/* For src/disk/group.c. */\n#ifndef REGIONS_H\n#define REGIONS_H\n',
           define_rows('PIECE_ROWS', 'The pieces of the regions: file from 0, offset, length. A length of 0 ends a\n'
                       ' * region.', pieces or ['{ 0, 0UL, 0 }']),
           define_rows('REGION_ROWS', 'A row for each region: its first piece, its first page.',
                       regions or ['{ 0, 0 }']),
           define_rows('GROUP_ROWS', 'A row for each GROUP_*: first page of masks in the appended data, first page of\n'
                       ' * pictures, how many pages, first picture, pictures, region.',
                       ['{ %d, %d, %d, %d, %d, %d }' % group[1:] for group in lay.groups]),
           define_rows('SET_ROWS', 'First index and count of each SET_*. A count of 0 is 256.',
                       ['{ %d, %d }' % (s.start, len(s) & 255) for s in tables.sets.values()]),
           '\n#endif\n']
    write(os.path.join(folder, 'regions.h'), ''.join(out).encode())


def mask_path(gfx, p):
    return os.path.join(gfx, 'masks', p.id + '.msk')


def own_files(gfx):
    """(name in C, bytes) of each file in gfx/own/, in the order of their names."""
    folder, out = os.path.join(gfx, 'own'), {}
    for name in sorted(os.listdir(folder)) if os.path.isdir(folder) else ():
        path = os.path.join(folder, name)
        if name.startswith('.') or not os.path.isfile(path):
            continue
        c = cname(os.path.splitext(name)[0])
        if not re.fullmatch('[A-Z0-9_]+', c):
            raise TableError(f'{path}: a name has letters, digits, _ and -')
        if c in out:
            raise TableError(f'{path}: another file is OWN_{c} too')
        with open(path, 'rb') as f:
            out[c] = f.read()
    if len(out) > 255:
        raise TableError(f'{folder}: more than 255 files')
    return list(out.items())


def own_header(lay, path, gfx):
    files, rows, at = own_files(gfx), [], lay.length
    out = ['/* Written by tools/pack.py from the files in gfx/own/. Do not edit. */\n#ifndef DISK_OWN_H\n#define DISK_OWN_H\n\n']
    for n, (name, content) in enumerate(files):
        out.append(f'#define OWN_{name} {n}\n#define OWN_LEN_{name} {len(content)}UL\n')
        rows.append('{ %dUL, %dUL }' % (at, len(content)))
        at += len(content)
    out += [f'#define OWN_COUNT {len(files)}\n',
            define_rows('OWN_ROWS', 'For own_read.c: the place of each file in the appended data, and its length.',
                        rows or ['{ 0UL, 0UL }']), '\n#endif\n']
    text = ''.join(out).encode()
    if os.path.exists(path):
        with open(path, 'rb') as f:
            if f.read() == text:
                return
    write(path, text)


def data(lay, path_out, gfx):
    tables, own = lay.tables, own_files(gfx)
    if not own and tables.empty and not (tables.loading.pieces and os.path.exists(mask_path(gfx, tables.loading))):
        write(path_out, b'')
        return
    # page 0 the palettes, 512 bytes for each set; page 1 the index
    index, blob, shift = bytearray(), bytearray(lay.length), []
    for _, masks, page, _, _, count, _ in lay.groups:
        shift += [(masks - page) * PAGE] * count
    for (p, page, ofs), move in zip(lay.pictures, shift):
        flags = MASKED * p.masked | BOTTOM_UP * p.bottom_up | SCREEN * p.screen
        path = mask_path(gfx, p)
        if os.path.exists(path):
            with open(path, 'rb') as f:
                mask = f.read()
            if len(mask) != p.size:
                raise TableError(f'{path}: {len(mask)} bytes, not {p.size}')
        else:
            flags |= BLANK
            mask = bytes([p.blank]) * p.size
        at = page * PAGE + ofs + move
        blob[at:at + p.size] = mask
        index += struct.pack(RECORD, page, ofs, p.width, p.height, flags, p.source)
    for n, (name, indexes) in enumerate(tables.sets.items()):
        path = os.path.join(gfx, 'palettes', name + '.nxp')
        there = os.path.exists(path)
        if there:
            with open(path, 'rb') as f:
                colours = f.read()
            if len(colours) == SET_BYTES:
                colours = colours[indexes.start * 2:indexes.stop * 2]
            if len(colours) != len(indexes) * 2:
                raise TableError(f'{path}: {len(colours)} bytes, not {len(indexes) * 2} or {SET_BYTES}')
            blob[n * SET_BYTES:n * SET_BYTES + len(colours)] = colours
        index.append(there)
    blob[PAGE:PAGE + len(index)] = index
    write(path_out, bytes(blob) + b''.join(content for _, content in own))


def main():
    parser = argparse.ArgumentParser(usage=__doc__, add_help=False)
    parser.add_argument('command', choices=('headers', 'own', 'data'))
    parser.add_argument('output')
    parser.add_argument('--tables', default=pictures.TABLES)
    parser.add_argument('--config', default=pictures.CONFIG)
    parser.add_argument('--gfx', default=os.path.join(pictures.TOP, 'gfx'))
    args = parser.parse_args()
    try:
        tables = pictures.Tables(args.tables)
        lay = Layout(tables)
        if args.command == 'headers':
            headers(lay, args.output)
        elif args.command == 'own':
            own_header(lay, args.output, args.gfx)
        else:
            tables.configure(config.load(args.config))
            data(lay, args.output, args.gfx)
    except (TableError, config.ConfigError) as e:
        sys.exit(str(e))


if __name__ == '__main__':
    main()
