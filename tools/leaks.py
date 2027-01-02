#!/usr/bin/env python3
"""Looks for the original in what other people get: the NEX, and each file that git
would take.

usage: leaks.py [--allow TEXT ...] [NEX ...]

It reads the files of game.cfg from original/, a .z80 also as its unpacked memory,
and looks for every run of 16 of their bytes. With no NEX it takes those of
build/release/. A run with little in it proves nothing and is left out: fewer than
7 different bytes, or numbers that go up or down in steps. So are the title and
the file names of game.cfg, and each TEXT, such as the name of a maker.

The exit status is 0 when nothing of the original is there. Data that is packed in
the NEX hides what is in it: give the unpacked file as a NEX too.
"""
import argparse
import glob
import os
import subprocess
import sys

sys.dont_write_bytecode = True
import config  # noqa: E402
import originals  # noqa: E402

TOP = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RUN = 16


def read(path):
    with open(path, 'rb') as f:
        return f.read()


def says_something(run):
    return len(set(run)) > 6 and len({(b - a) & 255 for a, b in zip(run, run[1:])}) > 2


def runs_of(files, allowed):
    """{run: (file, offset)} for (name, bytes)."""
    runs = {}
    for name, content in files:
        content = bytes(content)
        hidden = bytearray(len(content))
        upper = content.upper()
        for text in allowed:
            at = upper.find(text)
            while at >= 0:
                hidden[at:at + len(text)] = b'\1' * len(text)
                at = upper.find(text, at + 1)
        for i in range(len(content) - RUN + 1):
            run = content[i:i + RUN]
            if run not in runs and not any(hidden[i:i + RUN]) and says_something(run):
                runs[run] = (name, i)
    return runs


def main():
    parser = argparse.ArgumentParser(usage=__doc__, add_help=False)
    parser.add_argument('--allow', action='append', default=[])
    parser.add_argument('nex', nargs='*')
    args = parser.parse_args()
    try:
        cfg = config.load(os.path.join(TOP, 'game.cfg'))
        files = []
        for f in cfg.files:
            content = read(os.path.join(TOP, 'original', f.name))
            files.append((f.name, content))
            if originals.is_snapshot(f.name):
                files.append((f.name + ', unpacked', originals.unpack(content)))
        nexes = args.nex or glob.glob(os.path.join(TOP, 'build', 'release', '*.nex'))
        if not nexes:
            sys.exit('leaks.py: no NEX in build/release. Run make release, or name one')
        git = subprocess.run(['git', 'ls-files', '-coz', '--exclude-standard'], cwd=TOP, capture_output=True, text=True)
        if git.returncode:
            sys.exit(f'leaks.py: {git.stderr.strip()}')
        names = [os.path.join(TOP, n) for n in git.stdout.split('\0') if n]
        looked = [os.path.abspath(n) for n in nexes] + [n for n in names if os.path.isfile(n)]
        allowed = {t.encode().upper() for t in [cfg.title, *(f.name for f in cfg.files), *args.allow] if t}
        runs = runs_of(files, allowed)
        bad = 0
        for path in looked:
            data, hits = read(path), {}
            for i in range(len(data) - RUN + 1):
                hit = runs.get(data[i:i + RUN])
                if hit:
                    hits.setdefault(hit[0], []).append((i, hit[1]))
            for name, places in hits.items():
                shown = os.path.relpath(path, TOP) if path.startswith(TOP + os.sep) else path
                print(f'{shown}: {len(places)} times {RUN} bytes of {name}, the first at {places[0][0]} '
                      f'from {places[0][1]}')
            bad |= bool(hits)
    except (OSError, config.ConfigError, originals.SnapshotError) as e:
        sys.exit(f'leaks.py: {e}')
    print(f"{len(looked)} files: {'NOT CLEAN' if bad else 'nothing of the original'}")
    return bad


if __name__ == '__main__':
    sys.exit(main())
