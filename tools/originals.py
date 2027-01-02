"""The bytes of the original files, as the game sees them.

A .z80 snapshot is its unpacked memory: at 48K the RAM from 0x4000 on, at 128K
bank n at n * 16384. Every other file is as it is. The program does the same on
the Next (src/boot/snapshot.c).

The layout: https://worldofspectrum.org/faq/reference/z80format.htm
"""
import os

BANK = 16384
SIZES = (3 * BANK, 8 * BANK)    # a 48K and a 128K machine
HEADER = 30                     # version 1, and the start of the later ones
EXTRA = (23, 54, 55)            # the length of the header after it. The first is version 2
MARK = b'\x00\xED\xED\x00'      # the end of version 1, packed
PLAIN = 0xFFFF                  # the length of a page that is not packed
# The machine byte of version 2 and of version 3, for each size. The rest are
# the SamRam and machines with other memory.
MACHINES = ({0: SIZES[0], 1: SIZES[0], 3: SIZES[1], 4: SIZES[1]},
            {0: SIZES[0], 1: SIZES[0], 3: SIZES[0], 4: SIZES[1], 5: SIZES[1], 6: SIZES[1]})
# Page number: its place in the memory, in banks.
PAGES = {SIZES[0]: {8: 0, 4: 1, 5: 2}, SIZES[1]: {n + 3: n for n in range(8)}}


class SnapshotError(Exception):
    pass


def is_snapshot(name):
    return name.lower().endswith('.z80')


def expand(data, at, end, length):
    """Unpacks `length` bytes. ED ED n b is n times b, and all else is itself.
    Returns the bytes, and where the packed ones end."""
    out = bytearray()
    while len(out) < length:
        if data[at:min(at + 2, end)] == b'\xED\xED':
            if at + 4 > end:
                raise SnapshotError('the data ends too soon')
            if not data[at + 2]:
                raise SnapshotError('a run has no bytes')
            out += data[at + 3:at + 4] * data[at + 2]
            at += 4
        elif at < end:
            out.append(data[at])
            at += 1
        else:
            raise SnapshotError('the data ends too soon')
    if len(out) != length:
        raise SnapshotError('a run goes past the end of its memory')
    return bytes(out), at


def unpack(data):
    """The memory of a snapshot, 49152 or 131072 bytes."""
    if len(data) < HEADER + 2:
        raise SnapshotError('the file is too short')
    if data[6] or data[7]:
        flags = 1 if data[12] == 255 else data[12]
        if flags & 0x20:
            memory, at = expand(data, HEADER, len(data), SIZES[0])
            if data[at:at + 4] != MARK:
                raise SnapshotError('the mark at the end is missing')
            return memory
        memory = data[HEADER:HEADER + SIZES[0]]
        if len(memory) != SIZES[0]:
            raise SnapshotError('the data ends too soon')
        return memory
    # version 2 or 3: PC is 0
    extra = data[30] + 256 * data[31]
    if extra not in EXTRA:
        raise SnapshotError(f'the second header has {extra} bytes, which no version has')
    at = HEADER + 2 + extra
    if at > len(data):
        raise SnapshotError('the file is too short')
    size = MACHINES[extra != EXTRA[0]].get(data[34])
    if not size:
        raise SnapshotError(f'machine {data[34]} is not a 48K or a 128K Spectrum')
    banks = {}
    while len(banks) < len(PAGES[size]):
        if at + 3 > len(data):
            raise SnapshotError('a page of the memory is missing')
        length, page = data[at] + 256 * data[at + 1], data[at + 2]
        at += 3
        bank = PAGES[size].get(page)
        if bank is None or bank in banks:
            raise SnapshotError(f'page {page} is not memory of this machine, or is there twice')
        end = at + (BANK if length == PLAIN else length)
        if end > len(data):
            raise SnapshotError('the data ends too soon')
        if length == PLAIN:
            banks[bank] = data[at:end]
        else:
            banks[bank], used = expand(data, at, end, BANK)
            if used != end:
                raise SnapshotError(f'page {page} is longer than its memory')
        at = end
    return b''.join(banks[n] for n in sorted(banks))


def seen(name, data):
    """The bytes that the game sees, of a file with this name."""
    return unpack(data) if is_snapshot(name) else data


class Originals(dict):
    """The bytes that the game sees of each file, by its number in game.cfg."""

    def __init__(self, folder, cfg):
        super().__init__()
        self.paths = [os.path.join(folder, f.name) for f in cfg.files]

    def __missing__(self, n):
        path = self.paths[n - 1]
        with open(path, 'rb') as f:
            try:
                self[n] = seen(path, f.read())
            except SnapshotError as e:
                raise SnapshotError(f'{path}: {e}')
        return self[n]
