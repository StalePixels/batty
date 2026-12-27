#!/usr/bin/env python3
"""Compares the sound of the Next with the speaker of the original.

usage: sound.py [-r] [NAME ...]    lists of test/rules/lists/; one and double with none

Both play the same game. For each pass with a sound, the original's times of on
and off give a level for each video line, and the program made its own. Length
and level must agree. Needs BATTY_ROMS and BATTY_HARNESS.
"""
import collections
import concurrent.futures
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
WORK = os.path.join(ROOT, 'build', 'test')
LINE, REST = 224 / 3.5e6, 0x40
names = [a for a in sys.argv[1:] if a != '-r'] or ['one', 'double']
BUILD = os.path.join(ROOT, 'build', 'release' if '-r' in sys.argv else 'debug')
LISTS = os.path.join(ROOT, 'test', 'rules', 'lists')


def original(name):
    log = os.path.join(WORK, name + '.speaker')
    subprocess.run([os.path.join(ROOT, 'test', 'rules', 'original.sh'), os.path.join(LISTS, name), log, '1600'],
                   env=dict(os.environ, BATTY_SOUND='1'), stdout=subprocess.DEVNULL)
    n, edges, starts = -1, collections.defaultdict(list), {}
    for line in open(log):
        w = line.split()
        if w[0] == 'P':
            n = int(w[1])
            starts[n] = float(w[2])
        elif w[0] == 'O':
            edges[n].append((int(w[1]), float(w[2])))
    return log, edges, starts


def next_one(name, log):
    out = os.path.join(WORK, name + '.waves')
    scn = os.path.join(WORK, name + '-sound.scn')
    with open(scn, 'w') as f:
        f.write('put %s/batty.nex /batty/batty.nex\nput %s/original/batty.tap /batty/batty.tap\nautostart .cd "/batty"\n'
                'autostart .nexload batty.nex\nno-network\nkeytiming 0.1 0.1 0.1\nkey 14 0\nseconds 48\n' % (BUILD, ROOT))
    env = dict(os.environ, BATTY_MAP=os.path.join(BUILD, 'tmp', 'batty.map'), BATTY_KEYS=log, BATTY_OUT=out, BATTY_SOUND='1',
               BATTY_LIST=os.path.join(LISTS, name), PINESY_HARNESS_PROBE=os.path.join(HERE, 'probe.lua'))
    subprocess.run([os.path.join(os.environ['BATTY_HARNESS'], 'run.py'), scn], env=env, stdout=subprocess.DEVNULL)
    return {int(w[1]): bytes.fromhex(w[2]) for w in (x.split() for x in open(out)) if w[0] == 'W'}, sum(x[0] == 'N' for x in open(out))


def run(name):
    log, edges, starts = original(name)
    waves, passes = next_one(name, log)
    bad, count, worst = [], 0, 0
    for n in range(passes - 1):
        e, w = edges.get(n, []), waves.get(n, b'')
        # The last pass of a round has the sounds between two rounds too.
        if not e and not w or starts[n + 1] - starts[n] > 0.1:
            continue
        count += 1
        if not e or not w:
            bad.append('pass %d: %s' % (n, 'no sound here' if e else 'the original has no sound'))
            continue
        on = sum(b[1] - a[1] for a, b in zip(e, e[1:]) if a[0] == 1) / LINE
        # After the last "off" comes a silence as long as the last "on".
        length = (e[-1][1] - e[0][1] + e[-1][1] - e[-2][1]) / LINE
        ours = sum(v - REST for v in w) * 2 / 224
        turns = sum(1 for a, b in zip(e, e[1:]) if a[0] != b[0])
        far = max(abs(len(w) - length) - 6, abs(ours - on) - 2) / max(length, 1)
        worst = max(worst, far)
        if far > 0.05:
            bad.append('pass %d: %.0f lines, on for %.1f, not %.0f and %.1f (%d turns)' % (n, len(w), ours, length, on, turns))
    return not bad and count > 50, '%s: %d passes with a sound of %d. %d differ. %s' % (name, count, passes, len(bad), '; '.join(bad[:6]))


with concurrent.futures.ThreadPoolExecutor(4) as pool:
    results = list(pool.map(run, names))
for ok, text in results:
    print(('ok    ' if ok else 'FAIL  ') + text)
sys.exit(not all(ok for ok, _ in results))
