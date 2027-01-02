"""The tables of gfx/pictures.json, and the pictures as the importer sees them.

A picture is one byte per pixel, rows from the top, each row from the left,
at the size of the original. The NEX makes it from the 1-bit original
(src/disk/import.c); this file does the same on the computer.

gfx/README.md describes the tables.
"""
import json
import os
import re

TOP = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TABLES = os.path.join(TOP, 'gfx', 'pictures.json')
CONFIG = os.path.join(TOP, 'game.cfg')

PAGE = 8192
BLACK, WHITE, CLEAR = 0x00, 0xFF, 0xE3
LOADING = 'loading'             # the group, the set and the picture that game.cfg gives
LOADING_ID = 'loading/screen'
FIRST_PAGE, LAST_PAGE = 48, 223

FIELDS = {
    'regions': ({'name', 'page', 'first', 'pieces'}, set()),
    'groups': ({'name', 'region', 'page', 'pages', 'pictures'}, set()),
    'sets': ({'name', 'first', 'count'}, set()),
    'pictures': ({'id', 'region', 'address', 'kind'},
                 {'width_bytes', 'height', 'count', 'masked', 'rows', 'ink', 'sets'}),
    'data': ({'id', 'region', 'address', 'length'}, set()),
    'pieces': ({'file', 'offset', 'length'}, set()),
}


class TableError(Exception):
    pass


def cname(text):
    return re.sub(r'[^A-Z0-9]', '_', text.upper())


def fields(kind, row, where):
    """Checks that a row has the fields of its table, and no others."""
    need, may = FIELDS[kind]
    if not isinstance(row, dict):
        raise TableError(f'{where}: is not an object')
    for key in sorted(need - set(row)):
        raise TableError(f'{where}: {key} is missing')
    for key in sorted(set(row) - need - may):
        raise TableError(f'{where}: {key} is not a field of {kind}')


def number(row, key, where, low, high):
    """A number, or a string such as "0xC000"."""
    value = row[key]
    if isinstance(value, str):
        try:
            value = int(value, 0)
        except ValueError:
            pass
    if isinstance(value, bool) or not isinstance(value, int) or not low <= value <= high:
        raise TableError(f'{where}: {key} is {row[key]!r}, not a number from {low} to {high}')
    return value


class Region:
    def __init__(self, row, where):
        self.name = row['name']
        self.page = number(row, 'page', where, FIRST_PAGE, LAST_PAGE)
        self.first = number(row, 'first', where, 0, 0xFFFF)
        self.pieces = []            # file from 1, offset, length
        for i, piece in enumerate(row['pieces'], 1):
            at = f'{where}, piece {i}'
            fields('pieces', piece, at)
            self.pieces.append((number(piece, 'file', at, 1, 4), number(piece, 'offset', at, 0, 0xFFFFFFFF),
                                number(piece, 'length', at, 1, 0xFFFF)))
        if not self.pieces:
            raise TableError(f'{where}: pieces is empty')
        self.length = sum(length for *_, length in self.pieces)
        self.pages = -(-self.length // PAGE)
        if self.page + self.pages - 1 > LAST_PAGE:
            raise TableError(f'{where}: goes on after page {LAST_PAGE}')

    def offset(self, address, length, where):
        """The offset of an item from the start of the region."""
        if address < self.first or address - self.first + length > self.length:
            raise TableError(f'{where}: 0x{address:04X}, {length} bytes, is not inside region {self.name}')
        return address - self.first


class Picture:
    def __init__(self, row, where):
        self.id = row['id']
        self.group = self.id.split('/')[0]
        self.masked = row.get('masked', False)
        self.bottom_up = row.get('rows') == 'bottom-up'
        self.black_ink = row.get('ink') == 'black'
        self.screen = row['kind'] == 'screen'
        self.sets = row.get('sets', [])
        if self.screen:
            row = {'width_bytes': 32, 'height': 192, **row}
        for key in ('width_bytes', 'height'):
            if key not in row:
                raise TableError(f'{where}: {key} is missing')
        self.columns = number(row, 'width_bytes', where, 1, 32)
        self.height = number(row, 'height', where, 1, 192 if self.screen else 0xFFFF)
        if 'count' in row:
            # the images of a font, one under the other
            self.height *= number(row, 'count', where, 1, 0xFFFF)
        self.width = self.columns * 8
        self.pieces = []            # where the original is: file from 1, offset, length
        self.source = 0             # and the picture in it
        self.region = None

    @property
    def size(self):
        return self.width * self.height

    @property
    def blank(self):
        """The mask byte that stands in for a mask that is not there."""
        return 0xFF if self.black_ink else 0x00

    @property
    def stride(self):
        return self.columns * (2 if self.masked else 1)

    @property
    def source_size(self):
        """The bytes of the original, from the first one to the last one."""
        if self.screen:
            return max(self.row(y) for y in range(self.height)) + self.columns
        return self.stride * self.height

    def row(self, y):
        """Offset of row y, from the top, in the original."""
        if self.screen:
            return (y & 0xC0) << 5 | (y & 0x07) << 8 | (y & 0x38) << 2
        return (self.height - 1 - y if self.bottom_up else y) * self.stride

    def original(self, files):
        """The picture's bytes. files has the bytes of each original, as
        originals.py gives them, by its number from 1."""
        out = b''
        for file, offset, length in self.pieces:
            piece = files[file][offset:offset + length]
            if len(piece) != length:
                raise TableError(f'{self.id}: file {file} ends before {offset}:{length}')
            out += piece
        return out[self.source:self.source + self.source_size]

    def expand(self, data):
        """The original's pixels: 0x00 for a clear bit, 0xFF for a set one."""
        out = bytearray()
        for y in range(self.height):
            row = data[self.row(y):]
            bits = row[1:self.columns * 2:2] if self.masked else row[:self.columns]
            for b in bits:
                out += bytes(WHITE if b & 0x80 >> i else BLACK for i in range(8))
        return bytes(out)

    def plain(self, data):
        """The picture that the NEX makes with no mask: black and white, and
        CLEAR where the original's AND plane shows what is behind. A set bit is
        white, or black in a picture with black ink."""
        bits = self.expand(data)
        out = bytearray(b ^ self.blank for b in bits)
        if self.masked:
            for y in range(self.height):
                at = self.row(y)
                for x in range(self.width):
                    p = y * self.width + x
                    if not bits[p] and data[at + x // 8 * 2] & 0x80 >> (x & 7):
                        out[p] = CLEAR
        return bytes(out)


def check_picture_row(row, where):
    if not re.fullmatch(r'[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+', str(row['id'])):
        raise TableError(f'{where}: an id is "group/name"')
    if row['id'].split('/')[0] == LOADING:
        raise TableError(f'{where}: the group {LOADING} is that of game.cfg')
    for key, values in (('kind', ('bitmap', 'font', 'screen')), ('rows', ('bottom-up',)), ('ink', ('black',)),
                        ('masked', (True, False))):
        if key in row and row[key] not in values:
            raise TableError(f'{where}: {key} is {row[key]!r}')
    if row['kind'] == 'screen' and (row.get('masked') or 'rows' in row or 'count' in row):
        raise TableError(f'{where}: a screen has no masked, rows or count')


class Tables:
    """gfx/pictures.json, checked. The loading screen is the last group, the
    last set and the last picture."""

    def __init__(self, path=TABLES):
        self.name = os.path.basename(path)
        try:
            with open(path, encoding='utf-8') as f:
                tables = json.load(f)
        except (OSError, ValueError) as e:
            raise TableError(f'{path}: {e}')
        try:
            self.read(tables)
        except TableError as e:
            raise TableError(f'{self.name}: {e}')

    def read(self, tables):
        if not isinstance(tables, dict):
            raise TableError('is not an object')
        for key in tables:
            if key not in FIELDS or key == 'pieces':
                raise TableError(f'{key} is not a table')
        self.regions = {}
        for row, where in self.rows(tables, 'regions', 'name'):
            self.regions[row['name']] = Region(row, where)
        self.sets = {}                  # name: its indexes
        for row, where in self.rows(tables, 'sets', 'name'):
            first = number(row, 'first', where, 0, 255)
            self.sets[row['name']] = range(first, first + number(row, 'count', where, 1, 256 - first))
        self.sets[LOADING] = range(256)
        self.groups = []                # name, region, page, pages, names of picture groups
        for row, where in self.rows(tables, 'groups', 'name'):
            page = number(row, 'page', where, FIRST_PAGE, LAST_PAGE)
            pages = number(row, 'pages', where, 0, LAST_PAGE + 1 - page)
            region = self.region(row, where)
            if pages and page < region.page + region.pages and region.page < page + pages:
                raise TableError(f'{where}: its pages are also those of its region {region.name}')
            self.groups.append((row['name'], region, page, pages, tuple(row['pictures'])))
        self.pictures = []
        for row, where in self.rows(tables, 'pictures', 'id'):
            check_picture_row(row, where)
            self.pictures.append(self.picture(row, where))
        self.data = []                  # id, offset in the region, length
        for row, where in self.rows(tables, 'data', 'id'):
            length = number(row, 'length', where, 1, 0xFFFF)
            address = number(row, 'address', where, 0, 0xFFFFFFFF)
            self.data.append((row['id'], self.region(row, where).offset(address, length, where), length))
        self.check_groups()
        self.empty = not self.pictures and len(self.sets) == 1
        self.groups.append((LOADING, None, 18, 6, (LOADING,)))
        self.pictures.append(Picture({'id': LOADING_ID, 'kind': 'screen', 'sets': [LOADING]}, LOADING_ID))

    @staticmethod
    def rows(tables, kind, key):
        """The rows of a table, each with its name for a message. Two names must
        not be the same in C."""
        seen = {}
        for i, row in enumerate(tables.get(kind, []), 1):
            fields(kind, row, f'{kind} {i}')
            name = row[key]
            if not isinstance(name, str) or not re.search('[A-Za-z0-9]', name):
                raise TableError(f'{kind} {i}: {key} is {name!r}')
            if '/' in name and key == 'name' or kind == 'sets' and not re.fullmatch(r'[A-Za-z0-9_.-]+', name):
                raise TableError(f'{kind} {i}: {name!r} is not a name')
            if name == LOADING and kind in ('groups', 'sets'):
                raise TableError(f'{kind} {i}: {LOADING} is that of game.cfg')
            if cname(name) in seen:
                raise TableError(f'{kind}: {seen[cname(name)]} and {name} have the same name in C')
            seen[cname(name)] = name
            yield row, f'{kind} {name}'

    def region(self, row, where):
        if row['region'] not in self.regions:
            raise TableError(f"{where}: there is no region {row['region']!r}")
        return self.regions[row['region']]

    def picture(self, row, where):
        p = Picture(row, where)
        p.region = self.region(row, where)
        p.pieces = p.region.pieces
        p.source = p.region.offset(number(row, 'address', where, 0, 0xFFFFFFFF), p.source_size, where)
        for name in p.sets:
            if name not in self.sets:
                raise TableError(f'{where}: there is no set {name!r}')
        # what src/disk/import.c can do
        if p.source > 0xFFFF:
            raise TableError(f'{where}: is more than 65535 bytes from the start of its region')
        if p.source % PAGE + p.source_size > 2 * PAGE:
            raise TableError(f'{where}: the original is in more than two pages')
        if p.size > PAGE and p.width != 256:
            raise TableError(f'{where}: a picture of more than {PAGE} pixels is 32 bytes wide')
        return p

    def check_groups(self):
        owner = {}
        for name, region, _, _, prefixes in self.groups:
            for prefix in prefixes:
                if prefix in owner:
                    raise TableError(f'groups {name}: {prefix} is also in group {owner[prefix][0]}')
                owner[prefix] = (name, region)
        for p in self.pictures:
            if p.group not in owner:
                raise TableError(f'pictures {p.id}: {p.group} is in no group')
            if owner[p.group][1] is not p.region:
                raise TableError(f'pictures {p.id}: its region is not that of group {owner[p.group][0]}')
        for prefix in owner:
            if not any(p.group == prefix for p in self.pictures):
                raise TableError(f'groups {owner[prefix][0]}: there is no picture {prefix}/...')

    @property
    def loading(self):
        return self.pictures[-1]

    def configure(self, cfg):
        """Takes the place of the loading screen from game.cfg, and checks the
        file numbers."""
        self.loading.pieces = [(cfg.loading_file, *piece) for piece in cfg.loading]
        for r in self.regions.values():
            for file, offset, length in r.pieces:
                if file > len(cfg.files):
                    raise TableError(f'{self.name}: regions {r.name}: there is no file {file} in {cfg.where}')
                size = cfg.files[file - 1].length
                if size and offset + length > size:
                    raise TableError(f'{self.name}: regions {r.name}: {offset}:{length} is after the end of '
                                     f'{cfg.files[file - 1].name}')
