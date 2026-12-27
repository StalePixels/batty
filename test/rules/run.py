#!/usr/bin/env python3
"""Compares the rules in src/rules/ with the original, pass by pass.

usage: run.py [-k] [NAME ...]    lists in test/rules/lists/; all with no name
       -k  uses the logs of the original that are there already

The original runs in MAME (original.sh, which needs BATTY_ROMS). Its keys go to
the same rules on this computer (host.c). Every value of the state must be
equal at the start of each pass.
"""
import concurrent.futures
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
WORK = os.path.join(ROOT, 'build', 'test')
TAPE = os.path.join(ROOT, 'original', 'batty.tap')
STARTS = [0x5CD8, 0x8D46, 0x8DB7, 0x8E70, 0x8ED9, 0x9653, 0x9AD0, 0xA160, 0xA270, 0xA557, 0xA591, 0xA65A, 0xA66B,
          0xA85F, 0xA899, 0xA8CF, 0xAA7B, 0xB6F4, 0xB7E5, 0xB972, 0xC0B8, 0]
keep = '-k' in sys.argv
names = [a for a in sys.argv[1:] if a != '-k'] or sorted(os.listdir(os.path.join(HERE, 'lists')))


def name_of(a):
    if a < 256:
        return 'cell %d' % a
    if 0x9AD0 <= a < 0x9BC2:
        return '%04X (thing %d byte %d)' % (a, (a - 0x9AD0) // 22, (a - 0x9AD0) % 22)
    return '%04X' % a


def passes_of(name):
    for line in open(os.path.join(HERE, 'lists', name)):
        if line.startswith('passes '):
            return line.split()[1]
    return '3000'


def run(name):
    listed, log = os.path.join(HERE, 'lists', name), os.path.join(WORK, name + '.log')
    if not keep or not os.path.exists(log):
        if os.path.exists(log):
            os.remove(log)
        subprocess.run([os.path.join(HERE, 'original.sh'), listed, log, passes_of(name)], stdout=subprocess.DEVNULL)
    ours = subprocess.run([os.path.join(WORK, 'host'), TAPE, listed, log, passes_of(name)], stdout=subprocess.PIPE, text=True)
    a = [x.split() for x in open(log) if x[0] == 'P']
    b = [x.split() for x in ours.stdout.splitlines()]
    seen, done = set(), 0
    for n, (x, y) in enumerate(zip(a, b)):
        bad = []
        for start, p, q in zip(STARTS, x[4:], y[4:]):
            for i in range(0, len(p), 2):
                if q[i:i + 2] != '..' and p[i:i + 2] != q[i:i + 2]:
                    bad.append('%s is %s, not %s' % (name_of(start + i // 2), q[i:i + 2], p[i:i + 2]))
        things = bytes.fromhex(x[10])
        seen |= {things[i] & 127 for i in range(0, 242, 22)}
        if bad:
            return False, '%s: pass %d: %s' % (name, n, '; '.join(bad[:12]))
        done = n + 1
    if done < int(passes_of(name)):
        return False, '%s: %d passes of the original, %d of ours' % (name, len(a), len(b))
    # The time of the passes of play in frames of the original, without what is
    # between rounds.
    theirs = mine = 0
    for x, y, p, q in zip(a, a[1:], b, b[1:]):
        f = (float(y[2]) - float(x[2])) / (69888 / 3.5e6)
        if f < 4:
            theirs += f
            mine += (int(q[3]) - int(p[3])) / 256
    kinds = sorted({bytes.fromhex(x[10])[8 * 22 + 1] for x in a if bytes.fromhex(x[10])[8 * 22] == 4})
    return abs(mine / theirs - 1) < 0.04, '%s: %d passes equal, in %.0f frames, and %.0f here. Types %s, prizes %s, last round %d' % (
        name, done, theirs, mine, sorted(seen - {0}), kinds, int(a[-1][22][12:14], 16) + 1)


if not keep and 'BATTY_ROMS' not in os.environ:
    sys.exit('BATTY_ROMS is not set: the folder that has the spectrum ROM set of MAME')
os.makedirs(WORK, exist_ok=True)
subprocess.run(['cc', '-std=c99', '-O1', '-Wall', '-Wextra', '-DRULES_TEST', '-I', os.path.join(ROOT, 'src'), '-o', os.path.join(WORK, 'host'),
                os.path.join(HERE, 'host.c'), *[os.path.join(ROOT, 'src', 'rules', n + '.c') for n in ('rules', 'state', 'pace')]], check=True)
with concurrent.futures.ThreadPoolExecutor(4) as pool:
    results = list(pool.map(run, names))
for ok, text in results:
    print(('ok    ' if ok else 'FAIL  ') + text)
sys.exit(not all(ok for ok, _ in results))
