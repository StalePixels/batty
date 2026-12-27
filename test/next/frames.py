#!/usr/bin/env python3
"""Measures how long each picture takes on the Next.

usage: frames.py [-r] [-60]    -r the release build, -60 with the video at 60 Hz

Two runs: a game with no keys, and the busiest scene, held by writing the state:
double play with three balls, two shots, a prize and an alien. Every frame of
play must have a new picture. BATTY_HARNESS is the folder of pinesy-harness.
"""
import concurrent.futures
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
WORK = os.path.join(ROOT, 'build', 'test')
HARNESS = os.environ.get('BATTY_HARNESS') or sys.exit('BATTY_HARNESS is not set: the folder of pinesy-harness')
if '-60' in sys.argv:
    os.environ['BATTY_60'] = '1'
BUILD = os.path.join(ROOT, 'build', 'release' if '-r' in sys.argv else 'debug')


def run(worst):
    name = 'frames%d' % worst
    out = os.path.join(WORK, name + '.txt')
    with open(os.path.join(WORK, name + '.scn'), 'w') as f:
        f.write('put %s/batty.nex /batty/batty.nex\nput %s/original/batty.tap /batty/batty.tap\nautostart .cd "/batty"\n'
                'autostart .nexload batty.nex\nno-network\nkeytiming 0.1 0.1 0.1\n%skey 14 0\nseconds 32\nsnap 24 28 31\n'
                % (BUILD, ROOT, 'key 13 3\n' if worst else ''))
    env = dict(os.environ, BATTY_MAP=os.path.join(BUILD, 'tmp', 'batty.map'), BATTY_OUT=out, BATTY_WORST=str(worst),
               PINESY_HARNESS_PROBE=os.path.join(HERE, 'time.lua'))
    r = subprocess.run([os.path.join(HARNESS, 'run.py'), os.path.join(WORK, name + '.scn')], env=env, stdout=subprocess.PIPE, text=True)
    shot = [x.split()[-1] for x in r.stdout.splitlines() if x.startswith('montage')]
    lines = open(out).read().splitlines()
    t = sorted(float(x.split()[1]) / 64e-6 for x in lines if x.startswith('F'))
    return '%s: %s. Ready after %.0f video lines of 312 (262 at 60 Hz) (half), %.0f (99 of 100), %.0f (most). %s' % (
        'busiest' if worst else 'quiet', lines[-1], t[len(t) // 2], t[len(t) * 99 // 100], t[-1], shot[0])


with concurrent.futures.ThreadPoolExecutor(2) as pool:
    print('\n'.join(pool.map(run, (0, 1))))
