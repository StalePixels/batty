#!/usr/bin/env python3
"""Checks game.cfg and writes what the build takes from it.

usage: config.py header CFG FILE    the C header src/config.h
       config.py make CFG FILE      the settings for spooge.mk

The build runs it (spooge.mk). The other tools use load().
"""
import configparser
import os
import re
import sys

sys.dont_write_bytecode = True
import originals  # noqa: E402
from pictures import FIRST_PAGE, LAST_PAGE, PAGE  # noqa: E402

COLOURS = {'background': 0x00, 'text': 0xB6, 'title': 0xFF, 'bar': 0xF8,
           'bar_background': 0x24, 'error': 0xF0, 'key': 0xB6}
HOST, PORT = 'cdn.nextbestnetwork.com', 48128
KEYS = {'game': ('title',), 'colours': tuple(COLOURS), 'server': ('host', 'port'),
        'loading': ('file', 'place')}
FILE_KEYS = ('name', 'size', 'crc32', 'unpacked', 'page', 'nbn_path', 'optional')
FILES_MAX = 4
SCREEN_BYTES = 6912             # a Spectrum screen: pixels, then colours
COLUMNS = 40                    # the text screen
NOT_FAT = '"*/:<>?\\|'


class ConfigError(Exception):
    pass


class File:
    def __init__(self, name, size, crc32, nbn_path, unpacked=0, page=0, optional=False):
        self.name = name
        self.tmp = os.path.splitext(name)[0] + '.TMP'
        self.size = size            # 0: not checked
        self.crc32 = crc32          # None: not checked
        self.nbn_path = nbn_path    # the folder on the server. '': no download
        self.unpacked = unpacked    # a snapshot: the bytes of its memory. 0: another file
        self.page = page            # and the first page that they go to
        self.optional = optional    # with no WiFi, the game starts without it
        self.request = nbn_path.rstrip('/') + '/' + name

    @property
    def length(self):
        """The bytes that the game sees. 0: not known."""
        return self.unpacked or self.size

    @property
    def pages(self):
        return self.unpacked // PAGE


class Config:
    """The values of game.cfg, checked."""

    def __init__(self, text, where='game.cfg'):
        self.where = where
        self.ini = configparser.ConfigParser(interpolation=None, delimiters=('=',))
        try:
            self.ini.read_string(text, where)
        except configparser.Error as e:
            raise ConfigError(' '.join(str(e).split()))
        self.check_names()
        self.title = self.text('game', 'title')
        if len(self.title) > COLUMNS:
            self.bad('game', 'title', f'has {len(self.title)} characters, the screen has room for {COLUMNS}')
        self.colours = {key: self.number('colours', key, 0, 0xFF, default) for key, default in COLOURS.items()}
        self.host = self.text('server', 'host') or HOST
        if re.search(r'[\s"\\,]', self.host):
            self.bad('server', 'host', f'{self.host!r} is not a host name')
        self.port = self.number('server', 'port', 1, 65535, PORT)
        self.files = [self.file(f'file{n}') for n in range(1, self.count + 1)]
        self.check_files()
        self.loading_file = self.number('loading', 'file', 1, self.count, 1)
        self.loading = self.place()
        self.check_optional()

    def bad(self, section, key, why):
        raise ConfigError(f'{self.where}: [{section}] {key}: {why}')

    def check_names(self):
        files = [s for s in self.ini.sections() if re.fullmatch(r'file\d+', s)]
        self.count = len(files)
        for section in self.ini.sections():
            if section not in KEYS and section not in files:
                raise ConfigError(f'{self.where}: [{section}] is not a section of this file')
            for key in self.ini[section]:
                if key not in KEYS.get(section, FILE_KEYS):
                    self.bad(section, key, 'is not a key of this section')
        if not files:
            raise ConfigError(f'{self.where}: [file1] is missing')
        if self.count > FILES_MAX:
            raise ConfigError(f'{self.where}: [{files[FILES_MAX]}]: a game has at most {FILES_MAX} files')
        for n in range(1, self.count + 1):
            if f'file{n}' not in files:
                raise ConfigError(f'{self.where}: [file{n}] is missing')

    def text(self, section, key):
        value = self.ini.get(section, key, fallback='')
        if not all(' ' <= c <= '~' for c in value):
            self.bad(section, key, 'only the printable ASCII characters, on one line')
        return value

    def number(self, section, key, low, high, empty):
        value = self.text(section, key)
        if not value:
            return empty
        n = self.integer(value)
        if n is None or not low <= n <= high:
            limits = '0x00 to 0xFF' if section == 'colours' else f'{low} to {high}'
            self.bad(section, key, f'{value!r} is not a number from {limits}')
        return n

    @staticmethod
    def integer(value):
        try:
            return int(value, 16 if value[:2].lower() == '0x' else 10)
        except ValueError:
            return None

    def file(self, section):
        name = self.text(section, 'name')
        if not name:
            self.bad(section, 'name', 'is empty')
        why = name_problem(name)
        if why:
            self.bad(section, 'name', why)
        crc = self.text(section, 'crc32')
        if crc and not re.fullmatch(r'(0[xX])?[0-9A-Fa-f]{8}', crc):
            self.bad(section, 'crc32', f'{crc!r} is not 8 hexadecimal digits')
        return File(name, self.number(section, 'size', 1, 0xFFFFFFFF, 0),
                    int(crc, 16) if crc else None, self.text(section, 'nbn_path'), *self.snapshot(section, name),
                    self.yes(section, 'optional'))

    def yes(self, section, key):
        value = self.text(section, key)
        if value.lower() not in ('', 'yes', 'no'):
            self.bad(section, key, f'{value!r} is not yes or no')
        return value.lower() == 'yes'

    def snapshot(self, section, name):
        """The size and the first page of an unpacked snapshot."""
        if not originals.is_snapshot(name):
            for key in ('unpacked', 'page'):
                if self.text(section, key):
                    self.bad(section, key, f'is for a .z80 only, and {name} is another file')
            return 0, 0
        unpacked = self.number(section, 'unpacked', 1, 0xFFFFFFFF, 0)
        if unpacked not in originals.SIZES:
            self.bad(section, 'unpacked', f"is {unpacked or 'empty'}, not {' or '.join(map(str, originals.SIZES))}")
        page = self.number(section, 'page', FIRST_PAGE, LAST_PAGE + 1 - unpacked // PAGE, 0)
        if not page:
            self.bad(section, 'page', 'is empty')
        return unpacked, page

    def check_files(self):
        names = {}
        for n, f in enumerate(self.files, 1):
            if f.name.lower() in names:
                self.bad(f'file{n}', 'name', f'{f.name} is also the name of [file{names[f.name.lower()]}]')
            names[f.name.lower()] = n
        for n, f in enumerate(self.files, 1):
            if f.tmp.lower() in names:
                self.bad(f'file{names[f.tmp.lower()]}', 'name',
                         f'{f.tmp} is the name that the download of [file{n}] has until it is complete')
        used = {}
        for n, f in enumerate(self.files, 1):
            for page in range(f.page, f.page + f.pages):
                if page in used:
                    self.bad(f'file{n}', 'page', f'page {page} is also one of [file{used[page]}]')
                used[page] = n

    def check_optional(self):
        if all(f.optional for f in self.files):
            self.bad('file1', 'optional', 'a game needs at least one file that is not optional')
        if self.loading and self.files[self.loading_file - 1].optional:
            self.bad(f'file{self.loading_file}', 'optional', 'this file has the loading screen')

    def place(self):
        """The pieces of the loading screen: (offset, length)."""
        pieces, value = [], self.ini.get('loading', 'place', fallback='')
        size = self.files[self.loading_file - 1].length
        for piece in value.replace(',', ' ').split():
            numbers = [self.integer(x) for x in piece.split(':')]
            if len(numbers) != 2 or None in numbers or numbers[0] < 0 or not 0 < numbers[1] <= SCREEN_BYTES:
                self.bad('loading', 'place', f'{piece!r} is not offset:length')
            if sum(numbers) > (size or 1 << 32):
                self.bad('loading', 'place', f'{piece} is after the end of {self.files[self.loading_file - 1].name}')
            pieces.append(tuple(numbers))
        total = sum(length for _, length in pieces)
        if pieces and total != SCREEN_BYTES:
            self.bad('loading', 'place', f'the lengths add up to {total}, not {SCREEN_BYTES}')
        return pieces

    @property
    def downloads(self):
        return any(f.nbn_path for f in self.files)

    @property
    def optional(self):
        return any(f.optional for f in self.files)

    @property
    def snapshots(self):
        return any(f.page for f in self.files)


def name_problem(name):
    """Why a FAT card cannot hold a file with this name, or None."""
    wrong = sorted({c for c in name if c in NOT_FAT or not ' ' <= c <= '~'})
    if wrong:
        return f"{name!r} has {' '.join(wrong)}, which cannot be in a file name on the SD card"
    if name != name.strip(' ') or name.endswith('.'):
        return f'{name!r} starts or ends with a space, or ends with a full stop'
    if len(name) > 251:
        return f'{name!r} is too long'
    return None


def load(path):
    try:
        with open(path, encoding='utf-8') as f:
            return Config(f.read(), os.path.basename(path))
    except (OSError, UnicodeDecodeError) as e:
        raise ConfigError(f'{path}: {e}')


def c_string(text):
    # \? keeps two question marks from starting a trigraph
    return '"' + re.sub(r'(["\\?])', r'\\\1', text) + '"'


def rows(items):
    return ' \\\n    ' + ', \\\n    '.join(items) + '\n'


def header(cfg):
    out = ['/* Written by tools/config.py from game.cfg. Do not edit. */\n#ifndef CONFIG_H\n#define CONFIG_H\n\n',
           f'#define CFG_TITLE {c_string(cfg.title)}\n\n']
    out += [f'#define CFG_COL_{key.upper()} 0x{value:02X}\n' for key, value in cfg.colours.items()]
    if cfg.downloads:
        out.append('\n/* A file has a path on the server. */\n#define CFG_DOWNLOADS\n')
    if cfg.snapshots:
        out.append('\n/* A file is a .z80. Each row of CFG_FILE_ROWS then ends with the first page of\n'
                   ' * its unpacked memory, or 0, and how many pages that has. */\n#define CFG_SNAPSHOTS\n')
    if cfg.optional:
        out.append('\n/* With no WiFi, the game starts without a file. Each row of CFG_FILE_ROWS then ends\n'
                   ' * with 1 for such a file, and 0 for another one. */\n#define CFG_OPTIONAL\n')
    out.append(f'\n#define CFG_HOST {c_string(cfg.host)}\n#define CFG_PORT {cfg.port}\n')
    out.append('\n/* name, name during the download, path on the server or 0, size (0: not checked),\n'
               f' * CRC32, is there a CRC32 */\n#define CFG_FILES {len(cfg.files)}\n#define CFG_FILE_ROWS')
    out.append(rows('{ %s, %s, %s, %dUL, 0x%08XUL, %d%s%s }' % (
        c_string(f.name), c_string(f.tmp), c_string(f.request) if f.nbn_path else '0',
        f.size, f.crc32 or 0, f.crc32 is not None,
        f', {f.page}, {f.pages}' if cfg.snapshots else '', f', {f.optional:d}' if cfg.optional else '') for f in cfg.files))
    if cfg.loading:
        out.append('\n/* The loading screen: the file, and its pieces as offset and length. */\n'
                   f'#define CFG_LOADING_FILE {cfg.loading_file - 1}\n#define CFG_LOADING_PIECES')
        out.append(rows('{ %dUL, %d }' % piece for piece in cfg.loading))
    out.append('\n#endif\n')
    return ''.join(out)


def make_settings(cfg):
    return ('# Written by tools/config.py from game.cfg. Do not edit.\n'
            f"SPOOGE_DOWNLOADS := {'yes' if cfg.downloads else ''}\n")


def main():
    if len(sys.argv) != 4 or sys.argv[1] not in ('header', 'make'):
        sys.exit(__doc__)
    try:
        cfg = load(sys.argv[2])
    except ConfigError as e:
        sys.exit(str(e))
    os.makedirs(os.path.dirname(sys.argv[3]) or '.', exist_ok=True)
    with open(sys.argv[3], 'w', encoding='ascii') as f:
        f.write(header(cfg) if sys.argv[1] == 'header' else make_settings(cfg))


if __name__ == '__main__':
    main()
