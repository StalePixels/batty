#!/usr/bin/env python3
"""Plays scenes on the Next and makes a sheet of pictures of each.

usage: scenes.py [-r] [NAME ...]    -r the release build. All scenes with no name

start checks by itself that Layer 2 has the loading screen. In download the
original is not on the card, and the program gets it from the server, so this
one needs a network. All scenes but start are to look at, in build/test/scene-NAME.png. BATTY_HARNESS is the
folder of pinesy-harness.
"""
import concurrent.futures
import os
import subprocess
import sys

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
WORK = os.path.join(ROOT, 'build', 'test')
HARNESS = os.environ.get('BATTY_HARNESS') or sys.exit('BATTY_HARNESS is not set: the folder of pinesy-harness')
BUILD = os.path.join(ROOT, 'build', 'release' if '-r' in sys.argv else 'debug')


def prize(t, kind):
    """Pokes that put a prize over the bat."""
    record = {0: 4, 1: kind, 20: kind, 2: 116, 4: 145, 8: 3, 9: 15, 12: 16, 13: 8}
    return ['%s things %d %d' % (t, 176 + k, v) for k, v in record.items()]


# keys (time, key), seconds, times of pictures, pokes
SCENES = {
    'start': ([], 12, [8.5, 9, 9.5], []),
    'download': ([], 24, [9, 10, 12, 23], []),
    'menu': ([(13, '2'), (14, 'a'), (14.5, 'b')], 29, [12.5, 13.5, 13.6, 14.4, 15, 20, 28], []),
    'two': ([(13, '2'), (14, '0')], 95, [17, 35, 44, 53, 62, 66, 70, 74, 78, 82, 86, 94], []),
    'jets': ([(13, '0')], 25, [16.4, 16.9, 17.1, 17.5, 18, 18.4, 18.8, 19.2, 19.6, 20, 21, 24], prize(16.2, 6)),
    'gun': ([(13, '0'), (18.3, '{SPACE}')], 20, [16.4, 17, 17.2, 17.4, 17.6, 17.8, 18.35, 18.4, 18.5, 18.6, 18.8, 19], prize(16.2, 1)),
    'prizes': ([(13, '0')], 23, [16.4, 16.8, 17, 17.4, 17.6, 18.4, 18.8, 19.1, 19.6, 20, 21, 22],
               prize(16.2, 0) + prize(17.2, 7) + prize(18.2, 2)),
    'name': ([(13, '0'), (28, 'k'), (28.5, 'l'), (29, 'l'), (30, '{SPACE}'), (30.5, 'k'), (31, '{SPACE}'), (31.5, '{SPACE}'),
              (32, '{SPACE}'), (32.5, '{SPACE}')], 44, [20, 27, 28.4, 28.9, 29.4, 30.4, 30.9, 33, 34, 36, 38, 43],
             ['16 now 0 1', '16 now 6 5', '16 now 5 82', '16 score_new 0 1']),
}
names = [a for a in sys.argv[1:] if a != '-r'] or list(SCENES)


def run(name):
    keys, seconds, times, pokes = SCENES[name]
    scn = os.path.join(WORK, 'scene-%s.scn' % name)
    lines = ['put %s/batty.nex /batty/batty.nex' % BUILD]
    if name != 'download':
        lines.append('put %s/original/batty.tap /batty/batty.tap' % ROOT)
    lines += ['autostart .cd "/batty"', 'autostart .nexload batty.nex', 'keytiming 0.1 0.1 0.1']
    if name != 'download':
        lines.append('no-network')
    lines += ['key %s %s' % k for k in keys] + ['seconds %s' % seconds, 'snap ' + ' '.join(map(str, times))]
    with open(scn, 'w') as f:
        f.write('\n'.join(lines) + '\n')
    env = dict(os.environ, BATTY_MAP=os.path.join(BUILD, 'tmp', 'batty.map'), BATTY_POKES=';'.join(pokes),
               BATTY_LOADING=os.path.join(WORK, 'loading.bin') if name == 'start' else '',
               PINESY_HARNESS_PROBE=os.path.join(HERE, 'poke.lua'))
    if name == 'start' and os.path.exists(env['BATTY_LOADING']):
        os.remove(env['BATTY_LOADING'])
    r = subprocess.run([os.path.join(HARNESS, 'run.py'), scn], env=env, stdout=subprocess.PIPE, text=True)
    folder = [x.split()[-1] for x in r.stdout.splitlines() if x.startswith('run dir')][0]
    shots = sorted(x for x in os.listdir(os.path.join(folder, 'snap')) if x.endswith('.png'))
    sheet = Image.new('RGB', (4 * 516, (len(shots) + 3) // 4 * 400))
    for n, shot in enumerate(shots):
        im = Image.open(os.path.join(folder, 'snap', shot)).convert('RGB').crop((90, 40, 620, 246))
        sheet.paste(im.resize((512, 396), Image.NEAREST), (n % 4 * 516, n // 4 * 400))
    out = os.path.join(WORK, 'scene-%s.png' % name)
    sheet.save(out)
    if name == 'start':
        want = Image.open(os.path.join(ROOT, 'art', 'loading', 'screen.png')).tobytes()
        got = open(env['BATTY_LOADING'], 'rb').read() if os.path.exists(env['BATTY_LOADING']) else b''
        return got == want, 'start: Layer 2 %s the loading screen' % ('is' if got == want else 'is not')
    return r.returncode == 0, '%s: %s' % (name, out)


os.makedirs(WORK, exist_ok=True)
with concurrent.futures.ThreadPoolExecutor(4) as pool:
    results = list(pool.map(run, names))
for ok, text in results:
    print(('ok    ' if ok else 'FAIL  ') + text)
sys.exit(not all(ok for ok, _ in results))
