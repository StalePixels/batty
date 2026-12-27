#!/usr/bin/env python3
"""Compares the rules on the Next with the same rules on this computer.

usage: lockstep.py [-r] [-60] [NAME ...]    lists of test/rules/lists/, all with no name
       -r  the release build, not the debug build
       -60 with the video at 60 Hz

Run test/rules/run.py first: it compares the rules on this computer with the
original, and leaves the logs whose keys this test uses. BATTY_HARNESS is the
folder of pinesy-harness. The state must be equal at each pass, and the time of
the passes must be that of the original.
"""
import concurrent.futures
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
WORK = os.path.join(ROOT, 'build', 'test')
HARNESS = os.environ.get('BATTY_HARNESS') or sys.exit('BATTY_HARNESS is not set: the folder of pinesy-harness')
if '-60' in sys.argv:
    os.environ['BATTY_60'] = '1'
BUILD = os.path.join(ROOT, 'build', 'release' if '-r' in sys.argv else 'debug')
LISTS = os.path.join(ROOT, 'test', 'rules', 'lists')
names = [a for a in sys.argv[1:] if a not in ('-r', '-60')] or sorted(os.listdir(LISTS))
SECONDS = 58


def run(name):
    ours, theirs = os.path.join(WORK, name + '.next'), os.path.join(WORK, name + '.raw')
    log = os.path.join(WORK, name + '.log')
    with open(os.path.join(WORK, name + '.scn'), 'w') as f:
        f.write('put %s/batty.nex /batty/batty.nex\nput %s/original/batty.tap /batty/batty.tap\nautostart .cd "/batty"\n'
                'autostart .nexload batty.nex\nno-network\nkeytiming 0.1 0.1 0.1\nkey 14 0\nseconds %d\n' % (BUILD, ROOT, SECONDS))
    env = dict(os.environ, BATTY_MAP=os.path.join(BUILD, 'tmp', 'batty.map'), BATTY_KEYS=log, BATTY_OUT=ours,
               BATTY_LIST=os.path.join(LISTS, name), PINESY_HARNESS_PROBE=os.path.join(HERE, 'probe.lua'))
    subprocess.run([os.path.join(HARNESS, 'run.py'), os.path.join(WORK, name + '.scn')], env=env, stdout=subprocess.DEVNULL)
    subprocess.run([os.path.join(WORK, 'host'), os.path.join(ROOT, 'original', 'batty.tap'), os.path.join(LISTS, name), log, '6000'],
                   env=dict(os.environ, HOST_RAW=theirs), stdout=subprocess.DEVNULL)
    a, b = [x.split() for x in open(ours)], [x.split() for x in open(theirs)]
    a = [x for x in a if len(x) == 4]
    for x, y in zip(a, b):
        if x[2] != y[2]:
            bad = ['byte %d is %s, not %s' % (i // 2, x[2][i:i + 2], y[2][i:i + 2]) for i in range(0, len(y[2]), 2) if x[2][i:i + 2] != y[2][i:i + 2]]
            return False, '%s: pass %s: %s' % (name, x[1], '; '.join(bad[:10]))
    if len(a) < 1000:
        return False, '%s: only %d passes' % (name, len(a))
    times = [float(x.split()[2]) for x in open(log) if x[0] == 'P'][:len(a)]
    here = [float(x[3]) for x in a]
    # without what is between rounds
    mine = sum(q - p for p, q in zip(here, here[1:]) if q - p < 0.08)
    orig = sum(q - p for p, q in zip(times, times[1:]) if q - p < 0.08)
    ok = abs(mine / orig - 1) < 0.04
    return ok, '%s: %d passes equal, in %.2f seconds. The original takes %.2f' % (name, len(a), mine, orig)


with concurrent.futures.ThreadPoolExecutor(4) as pool:
    results = list(pool.map(run, names))
for ok, text in results:
    print(('ok    ' if ok else 'FAIL  ') + text)
sys.exit(not all(ok for ok, _ in results))
