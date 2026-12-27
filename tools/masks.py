#!/usr/bin/env python3
"""Makes the masks from finished PNGs, and the PNGs back from the masks.

usage: masks.py list [NAME ...]    the pictures: size, format, PNG and mask
       masks.py png [NAME ...]     original + mask -> PNG; with no mask, the
                                   original in black and white to start from
       masks.py make [NAME ...]    PNG + original -> mask
       masks.py check [NAME ...]   checks that each mask is that of its PNG
       masks.py palette SET PNG    writes gfx/palettes/SET.nxp from a PNG

NAME is a group (player), a picture (player/car) or a pattern ("player/*"). With no NAME, every picture; make and check then
leave out those with no PNG. png does not write over a PNG without --force.

options: --original DIR  the original files, by the names in game.cfg (original)
         --tables FILE   the tables of the pictures (gfx/pictures.json)
         --config FILE   game.cfg
         --gfx DIR       the folder of masks/ and palettes/ (gfx)
         --art DIR       the PNGs (art)
         --force         png replaces PNGs

gfx/README.md describes the pictures, the indexes and the files.
"""
import argparse
import contextlib
import fnmatch
import io
import os
import sys
import tempfile

sys.dont_write_bytecode = True
import config  # noqa: E402
import pictures  # noqa: E402
from pictures import BLACK, CLEAR, TOP, WHITE  # noqa: E402

sys.path.insert(1, os.path.join(TOP, 'lib', 'gitinit2gameshit', 'tools'))
import sp_gfx  # noqa: E402


class Bad(Exception):
    pass


def read(path):
    with open(path, 'rb') as f:
        return f.read()


def write(path, data):
    os.makedirs(os.path.dirname(path) or '.', exist_ok=True)
    with open(path, 'wb') as f:
        f.write(data)


class Originals(dict):
    """The bytes of each original file, by its number in game.cfg."""

    def __init__(self, folder, cfg):
        super().__init__()
        self.paths = [os.path.join(folder, f.name) for f in cfg.files]

    def __missing__(self, n):
        try:
            self[n] = read(self.paths[n - 1])
        except OSError as e:
            sys.exit(f'{self.paths[n - 1]}: {e.strerror}')
        return self[n]


def framework(*args):
    """Runs a command of sp.py gfx."""
    said = io.StringIO()
    with contextlib.redirect_stdout(said), contextlib.redirect_stderr(said):
        status = sp_gfx.main(list(args))
    if status:
        raise Bad(said.getvalue().strip())


def convert(p, png):
    """The PNG's indexes, and its palette as the bytes of an .nxp file."""
    pic = sp_gfx.read_image(png)
    if (pic.width, pic.height) != (p.width, p.height):
        raise Bad(f'{pic.width}x{pic.height}, not {p.width}x{p.height}')
    if not pic.indexed:
        raise Bad('not a palette PNG')
    with tempfile.TemporaryDirectory() as tmp:
        out = os.path.join(tmp, 'picture.spr')
        framework('sprites', png, '--cell', f'{p.width}x{p.height}', '--out', out)
        return read(out), read(os.path.join(tmp, 'picture.nxp'))


def palette_of(gfx, name, indexes):
    """{index: (r, g, b) levels} of a palette file, which has its own indexes
    only, or all 256. None when there is no file."""
    path = os.path.join(gfx, 'palettes', name + '.nxp')
    if not os.path.exists(path):
        return None
    colours = sp_gfx.read_palette_file(path)
    if len(colours) == 256:
        return {i: colours[i] for i in indexes}
    if len(colours) != len(indexes):
        raise Bad(f'{path}: {len(colours)} colours, not {len(indexes)} or 256')
    return dict(zip(indexes, colours))


def check_indexes(p, pixels, nxp, gfx, sets):
    allowed = {CLEAR}
    for name in p.sets:
        allowed.update(sets[name])
    used = set(pixels)
    if used - allowed:
        raise Bad(f'uses indexes that are not its own: {sorted(used - allowed)}')
    for name in p.sets:
        shared = palette_of(gfx, name, sets[name])
        if shared is None:
            raise Bad(f'no gfx/palettes/{name}.nxp (masks.py palette {name} PNG)')
        wrong = [i for i in sorted(used - {CLEAR}) if i in shared
                 and sp_gfx.entry_bytes(shared[i])[:2] != nxp[2 * i:2 * i + 2]]
        if wrong:
            raise Bad(f'colours are not those of gfx/palettes/{name}.nxp at indexes {wrong}')


def xor(a, b):
    return bytes(x ^ y for x, y in zip(a, b))


def make_png(p, data, args, mask, sets):
    colours = [(0, 0, 0)] * 256
    for name in p.sets:
        for i, c in (palette_of(args.gfx, name, sets[name]) or {}).items():
            colours[i] = sp_gfx.c333_to_rgb(c)
    if os.path.exists(mask):
        pixels = xor(read(mask), p.expand(data))
        if len(pixels) != p.size:
            raise Bad(f'{mask} is not {p.size} bytes')
    else:
        pixels = p.plain(data)
        colours[BLACK], colours[WHITE] = (0, 0, 0), (255, 255, 255)
    colours[CLEAR] = (255, 0, 255)
    return sp_gfx.write_png_indexed(p.width, p.height, pixels, colours, CLEAR)


def write_palette(args, sets):
    if len(args.names) != 2 or args.names[0] not in sets:
        sys.exit(f"palette takes a set and a PNG. The sets: {' '.join(sets)}")
    name, png = args.names
    with tempfile.TemporaryDirectory() as tmp:
        out = os.path.join(tmp, 'all.nxp')
        framework('palette', png, '--out', out)
        data = read(out)
    path = os.path.join(args.gfx, 'palettes', name + '.nxp')
    write(path, data[sets[name].start * 2:sets[name].stop * 2])
    print(f'{path}: indexes {sets[name].start} to {sets[name].stop - 1}')


def choose(all_pictures, names):
    if not names:
        return all_pictures
    chosen = []
    for name in names:
        found = [p for p in all_pictures if p.group == name or fnmatch.fnmatchcase(p.id, name)]
        if not found:
            sys.exit(f'no picture is called {name}')
        chosen += [p for p in found if p not in chosen]
    return chosen


def main():
    parser = argparse.ArgumentParser(usage=__doc__, add_help=False)
    parser.add_argument('command', choices=('list', 'png', 'make', 'check', 'palette'))
    parser.add_argument('names', nargs='*')
    parser.add_argument('--original', default=os.path.join(TOP, 'original'))
    parser.add_argument('--tables', default=pictures.TABLES)
    parser.add_argument('--config', default=pictures.CONFIG)
    parser.add_argument('--gfx', default=os.path.join(TOP, 'gfx'))
    parser.add_argument('--art', default=os.path.join(TOP, 'art'))
    parser.add_argument('--force', action='store_true')
    args = parser.parse_args()
    try:
        cfg = config.load(args.config)
        tables = pictures.Tables(args.tables)
        tables.configure(cfg)
    except (config.ConfigError, pictures.TableError) as e:
        sys.exit(str(e))
    if args.command == 'palette':
        return write_palette(args, tables.sets)

    files = Originals(args.original, cfg)
    done, failed = {}, 0
    # with no place in game.cfg there is no loading screen
    for p in choose([p for p in tables.pictures if p.pieces], args.names):
        png = os.path.join(args.art, p.id + '.png')
        mask = os.path.join(args.gfx, 'masks', p.id + '.msk')
        what = None
        try:
            if args.command == 'list':
                print(f"{p.id}  {p.width}x{p.height}  {'masked' if p.masked else 'plain'}"
                      f"{'  PNG' if os.path.exists(png) else ''}{'  mask' if os.path.exists(mask) else ''}")
                continue
            data = p.original(files)
            if args.command == 'png':
                if os.path.exists(png) and not args.force:
                    what = 'kept'
                else:
                    write(png, make_png(p, data, args, mask, tables.sets))
                    what = 'from masks' if os.path.exists(mask) else 'black and white'
            elif not os.path.exists(png):
                if args.names:
                    raise Bad('no PNG')
                what = 'without a PNG'
            else:
                pixels, nxp = convert(p, png)
                if pixels == p.plain(data):
                    # as the NEX shows it with no mask
                    what = 'still black and white'
                    if os.path.exists(mask):
                        raise Bad('the PNG is the black and white original, but there is a mask')
                else:
                    check_indexes(p, pixels, nxp, args.gfx, tables.sets)
                    made = xor(pixels, p.expand(data))
                    if args.command == 'make':
                        write(mask, made)
                        what = 'made'
                    elif not os.path.exists(mask) or read(mask) != made:
                        raise Bad('the mask is not that of the PNG')
                    else:
                        what = 'the same'
        except (Bad, pictures.TableError, sp_gfx.GfxError) as e:
            print(f'{p.id}: {e}')
            failed += 1
            continue
        done[what] = done.get(what, 0) + 1
    if args.command != 'list':
        print(', '.join([f'{n} {what}' for what, n in done.items()] + ([f'{failed} FAILED'] if failed else [])))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
