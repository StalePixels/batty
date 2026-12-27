#!/usr/bin/env python3
"""Lists the original's code by following it from its entry points.

usage: dis.py [ADDRESS ...]    more entry points, in hexadecimal
Writes build/map/code.lst: code with the callers of each label, and the ranges
that no code reaches.
"""
import os
import sys

from orig import MEM, OUT, SRC

R = ['b', 'c', 'd', 'e', 'h', 'l', '(hl)', 'a']
RP = ['bc', 'de', 'hl', 'sp']
RP2 = ['bc', 'de', 'hl', 'af']
CC = ['nz', 'z', 'nc', 'c', 'po', 'pe', 'p', 'm']
ALU = ['add a,', 'adc a,', 'sub ', 'sbc a,', 'and ', 'xor ', 'or ', 'cp ']
ROT = ['rlc', 'rrc', 'rl', 'rr', 'sla', 'sra', 'sll', 'srl']


def decode(pc):
    """(length, text, target, kind, data address). kind: '', 'call', 'jump', 'cond', 'stop'."""
    start, prefix = pc, ''

    def byte():
        nonlocal pc
        pc += 1
        return MEM[(pc - 1) & 65535]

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
    elif op == 0xED:
        op = byte()
        x, y, z = op >> 6, op >> 3 & 7, op & 7
        text = 'db ed,%02x' % op
        if x == 1:
            if z == 0:
                text = 'in %s,(c)' % R[y]
            elif z == 1:
                text = 'out (c),%s' % R[y]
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
            text = ['ld', 'cp', 'in', 'out' if y > 5 else 'ot'][z] + ['i', 'd', 'ir', 'dr'][y - 4]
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


def trace(entries):
    code, callers, refs, todo = {}, {}, {}, list(entries)
    while todo:
        pc = todo.pop()
        while pc not in code and SRC[pc & 65535] >= 0:
            n, text, target, kind, ref = decode(pc)
            code[pc] = (n, text)
            if ref is not None:
                refs.setdefault(ref, []).append(pc)
            if target is not None:
                callers.setdefault(target, []).append(pc)
                todo.append(target)
            if kind in ('jump', 'stop'):
                break
            pc += n
    return code, callers, refs


def entries():
    # The start; what the loop calls through the patched call at 0xB678; what the
    # patched jump at 0xBAEB runs; the routines of the object types (0x9F3E) and
    # of the sounds (0xC0DB); the unrolled copy loops, entered by patched jumps.
    found = [0x6800, 0x9F54, 0xBAED, 0xBB6A, 0xBBFB, 0xB551, 0xB55D, 0x985A, 0x98B9, 0x9D1E]
    found += [MEM[a] | MEM[a + 1] << 8 for a in [*range(0x9F3E, 0x9F54, 2), *range(0xC0DB, 0xC0F3, 2)]]
    found += [MEM[a] | MEM[a + 1] << 8 for a in range(0x98DA, 0x98FA, 2)]
    return found


if __name__ == '__main__':
    code, callers, refs = trace(entries() + [int(a, 16) for a in sys.argv[1:]])
    end = None
    with open(os.path.join(OUT, 'code.lst'), 'w') as f:
        for pc in sorted(code):
            n, text = code[pc]
            if end is not None and pc != end:
                f.write('\n; %s %04x-%04x (%d)\n\n' % ('data' if pc > end else 'OVERLAP', end, pc - 1, pc - end))
            if pc in callers:
                f.write('L%04x:  ; from %s\n' % (pc, ' '.join('%04x' % c for c in sorted(callers[pc]))))
            f.write('  %04x  %-12s %s\n' % (pc, MEM[pc:pc + n].hex(), text))
            end = pc + n
        f.write('\n; references\n')
        for a in sorted(refs):
            f.write('; %04x: %s\n' % (a, ' '.join('%04x' % p for p in sorted(refs[a]))))
    print(len(code), 'instructions,', sum(n for n, _ in code.values()), 'bytes')
