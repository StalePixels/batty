#!/usr/bin/env python3
"""Lists the original's code: follows it from its entry points.

usage: dis.py [options] [ADDRESS ...]

ADDRESS is an entry point, in hexadecimal: the start of the game, and each place
that only a table or a pointer leads to. For a .z80 the PC of the snapshot is one
by itself.

--file N                     the number of the file in game.cfg (1)
--block OFFSET:LENGTH:ADDRESS
                             a block of the file, or of the unpacked memory of a
                             .z80, and its address when the game runs. Repeat it
                             for each block. A .z80 needs none for what was mapped.
                             A number with 0x is hexadecimal
--out FILE                   the listing (build/map/code.lst)

The listing has the code with the callers of each label, the ranges between that no
code reaches, and the places that read or write each address. It is a part of the
original: keep it in build/. Code that changes itself is listed as it is in the file.

Another tool can import memory(), decode() and trace().
"""
import argparse
import os
import sys

sys.dont_write_bytecode = True
import config  # noqa: E402
import originals  # noqa: E402

TOP = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

R = ['b', 'c', 'd', 'e', 'h', 'l', '(hl)', 'a']
RP = ['bc', 'de', 'hl', 'sp']
RP2 = ['bc', 'de', 'hl', 'af']
CC = ['nz', 'z', 'nc', 'c', 'po', 'pe', 'p', 'm']
ALU = ['add a,', 'adc a,', 'sub ', 'sbc a,', 'and ', 'xor ', 'or ', 'cp ']
ROT = ['rlc', 'rrc', 'rl', 'rr', 'sla', 'sra', 'sll', 'srl']


def decode(mem, pc):
    """The instruction at pc: (length, text, target, kind, data address).
    kind is '', 'call', 'jump', 'cond' or 'stop'."""
    start, prefix = pc, ''

    def byte():
        nonlocal pc
        pc += 1
        return mem[(pc - 1) & 65535]

    def word():
        low = byte()
        return low | byte() << 8

    op = byte()
    while op in (0xDD, 0xFD):
        prefix = 'ix' if op == 0xDD else 'iy'
        op = byte()
    text, target, kind, ref = '', None, '', None
    disp = None

    def r(n, pair=None):
        nonlocal disp
        if prefix and n == 6:
            if disp is None:
                disp = byte()
            return '(%s%+d)' % (prefix, disp - 256 if disp > 127 else disp)
        if prefix and n in (4, 5) and pair != 6:
            return prefix + 'hl'[n - 4]
        return R[n]

    def rp(n, table=RP):
        return prefix if prefix and n == 2 else table[n]

    x, y, z = op >> 6, op >> 3 & 7, op & 7
    if op == 0xCB:
        if prefix:
            disp = byte()
        op = byte()
        x, y, z = op >> 6, op >> 3 & 7, op & 7
        arg = r(6) if prefix else R[z]
        text = '%s %s' % (ROT[y], arg) if x == 0 else '%s %d,%s' % (['', 'bit', 'res', 'set'][x], y, arg)
        if prefix and x != 1 and z != 6:        # it copies the result to a register too
            text = 'ld %s,%s' % (R[z], text)
    elif op == 0xED:
        op = byte()
        x, y, z = op >> 6, op >> 3 & 7, op & 7
        text = 'db ed,%02x' % op
        if x == 1:
            if z == 0:
                text = 'in %s(c)' % ('' if y == 6 else R[y] + ',')
            elif z == 1:
                text = 'out (c),%s' % ('0' if y == 6 else R[y])
            elif z == 2:
                text = '%s hl,%s' % ('adc' if y & 1 else 'sbc', RP[y >> 1])
            elif z == 3:
                ref = word()
                text = 'ld %s,($%04x)' % (RP[y >> 1], ref) if y & 1 else 'ld ($%04x),%s' % (ref, RP[y >> 1])
            elif z == 4:
                text = 'neg'
            elif z == 5:
                text, kind = 'reti' if y == 1 else 'retn', 'stop'
            elif z == 6:
                text = 'im %d' % [0, 0, 1, 2][y & 3]
            else:
                text = ['ld i,a', 'ld r,a', 'ld a,i', 'ld a,r', 'rrd', 'rld', 'nop', 'nop'][y]
        elif x == 2 and z < 4 and y > 3:
            text = ['ld', 'cp', 'in', 'ot' if y > 5 else 'out'][z] + ['i', 'd', 'ir', 'dr'][y - 4]
    elif x == 0:
        if z == 0:
            if y < 2:
                text = ['nop', "ex af,af'"][y]
            else:
                d = byte()
                target = (pc + (d - 256 if d > 127 else d)) & 65535
                kind = 'jump' if y == 3 else 'cond'
                text = ['djnz ', 'jr ', 'jr nz,', 'jr z,', 'jr nc,', 'jr c,'][y - 2] + '$%04x' % target
        elif z == 1:
            if y & 1:
                text = 'add %s,%s' % (rp(2), rp(y >> 1))
            else:
                ref = word()
                text = 'ld %s,$%04x' % (rp(y >> 1), ref)
        elif z == 2:
            if y < 4:
                text = ['ld (bc),a', 'ld a,(bc)', 'ld (de),a', 'ld a,(de)'][y]
            else:
                ref = word()
                text = ['ld ($%04x),{0}', 'ld {0},($%04x)', 'ld ($%04x),a', 'ld a,($%04x)'][y - 4] % ref
                text = text.format(rp(2))
        elif z == 3:
            text = '%s %s' % ('dec' if y & 1 else 'inc', rp(y >> 1))
        elif z in (4, 5):
            text = '%s %s' % ('inc' if z == 4 else 'dec', r(y))
        elif z == 6:
            a = r(y)
            text = 'ld %s,$%02x' % (a, byte())
        else:
            text = ['rlca', 'rrca', 'rla', 'rra', 'daa', 'cpl', 'scf', 'ccf'][y]
    elif x == 1:
        text = 'halt' if op == 0x76 else 'ld %s,%s' % (r(y, z), r(z, y))
    elif x == 2:
        text = ALU[y] + r(z)
    elif z == 0:
        text = 'ret ' + CC[y]
    elif z == 1:
        if y & 1:
            text = ['ret', 'exx', 'jp (%s)' % rp(2), 'ld sp,%s' % rp(2)][y >> 1]
            kind = 'stop' if y in (1, 5) else ''
        else:
            text = 'pop ' + rp(y >> 1, RP2)
    elif z == 2:
        target, kind = word(), 'cond'
        text = 'jp %s,$%04x' % (CC[y], target)
    elif z == 3:
        if y == 0:
            target, kind = word(), 'jump'
            text = 'jp $%04x' % target
        elif y == 2:
            text = 'out ($%02x),a' % byte()
        elif y == 3:
            text = 'in a,($%02x)' % byte()
        else:
            text = {4: 'ex (sp),' + rp(2), 5: 'ex de,hl', 6: 'di', 7: 'ei'}[y]
    elif z == 4:
        target, kind = word(), 'call'
        text = 'call %s,$%04x' % (CC[y], target)
    elif z == 5:
        if y & 1:
            target, kind = word(), 'call'
            text = 'call $%04x' % target
        else:
            text = 'push ' + rp(y >> 1, RP2)
    elif z == 6:
        text = ALU[y] + '$%02x' % byte()
    else:
        text = 'rst $%02x' % (y * 8)
    return pc - start, text, target, kind, ref


def trace(mem, known, entries):
    """Follows the code. known has a byte for each address, 0 where the original
    has nothing. Returns {address: (length, text)}, {target: callers} and
    {data address: readers and writers}."""
    code, callers, refs, todo = {}, {}, {}, list(entries)
    while todo:
        pc = todo.pop() & 65535
        while pc not in code and known[pc]:
            n, text, target, kind, ref = decode(mem, pc)
            code[pc] = (n, text)
            if ref is not None:
                refs.setdefault(ref, []).append(pc)
            if target is not None:
                callers.setdefault(target, []).append(pc)
                todo.append(target)
            if kind in ('jump', 'stop'):
                break
            pc = (pc + n) & 65535
    return code, callers, refs


def snapshot(data):
    """The blocks that a .z80 has mapped, and its PC."""
    pc = data[6] | data[7] << 8
    if pc:
        return [(0, 49152, 0x4000)], pc
    if len(originals.unpack(data)) == 49152:
        return [(0, 49152, 0x4000)], data[32] | data[33] << 8
    top = data[35] & 7
    return [(5 * 16384, 16384, 0x4000), (2 * 16384, 16384, 0x8000), (top * 16384, 16384, 0xC000)], \
        data[32] | data[33] << 8


def memory(data, blocks):
    """64K of memory with the blocks in it, and a byte for each address that is
    not 0 where a block is."""
    mem, known = bytearray(65536), bytearray(65536)
    for offset, length, address in blocks:
        if offset + length > len(data):
            raise ValueError(f'the block {offset}:{length} ends after the file, which has {len(data)} bytes')
        if address + length > 65536:
            raise ValueError(f'the block at {address:04x} ends after ffff')
        mem[address:address + length] = data[offset:offset + length]
        known[address:address + length] = b'\1' * length
    return mem, known


def listing(mem, code, callers, refs):
    out, end = [], None
    for pc in sorted(code):
        n, text = code[pc]
        if end is not None and pc != end:
            what = f'no code {end:04x}-{pc - 1:04x} ({pc - end})' if pc > end else f'inside the instruction before {end:04x}'
            out.append(f'\n; {what}\n')
        if pc in callers:
            out.append(f"L{pc:04x}:  ; from {' '.join(f'{c:04x}' for c in sorted(callers[pc]))}")
        out.append(f'  {pc:04x}  {bytes(mem[(pc + i) & 65535] for i in range(n)).hex():12} {text}')
        end = pc + n
    out.append('\n; the code that uses each address')
    out += [f"; {a:04x}: {' '.join(f'{p:04x}' for p in sorted(refs[a]))}" for a in sorted(refs)]
    return '\n'.join(out) + '\n'


def block(text):
    try:
        offset, length, address = (int(x, 0) for x in text.split(':'))
    except ValueError:
        raise argparse.ArgumentTypeError(f'{text!r} is not OFFSET:LENGTH:ADDRESS')
    return offset, length, address


def main():
    parser = argparse.ArgumentParser(usage=__doc__, add_help=False)
    parser.add_argument('--file', type=int, default=1)
    parser.add_argument('--block', type=block, action='append', default=[])
    parser.add_argument('--out', default=os.path.join(TOP, 'build', 'map', 'code.lst'))
    parser.add_argument('entries', nargs='*', type=lambda x: int(x, 16))
    args = parser.parse_args()
    try:
        cfg = config.load(os.path.join(TOP, 'game.cfg'))
        if not 1 <= args.file <= cfg.count:
            sys.exit(f'dis.py: game.cfg has no [file{args.file}]')
        name = cfg.files[args.file - 1].name
        with open(os.path.join(TOP, 'original', name), 'rb') as f:
            data = f.read()
        blocks, entries = args.block, args.entries
        if originals.is_snapshot(name):
            mapped, pc = snapshot(data)
            data = originals.unpack(data)
            if not blocks:
                blocks, entries = mapped, [*entries, pc]
        if not blocks or not entries:
            sys.exit('dis.py: give a --block and an ADDRESS. tools/dis.py has more at its top')
        mem, known = memory(data, blocks)
        for a in entries:
            if not 0 <= a < 65536 or not known[a]:
                sys.exit(f'dis.py: no block has the address {a:04x}')
        code, callers, refs = trace(mem, known, entries)
        os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
        with open(args.out, 'w') as f:
            f.write(listing(mem, code, callers, refs))
    except (OSError, ValueError, config.ConfigError, originals.SnapshotError) as e:
        sys.exit(f'dis.py: {e}')
    print(f'{args.out}: {len(code)} instructions, {sum(n for n, _ in code.values())} bytes')


if __name__ == '__main__':
    main()
