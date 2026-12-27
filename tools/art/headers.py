#!/usr/bin/env python3
"""Writes src/game/ramps.h and src/game/shade.h from the plan of the indexes."""
import os

import plan

GAME = os.path.join(plan.ROOT, 'src', 'game')


def shade():
    t = list(range(256))
    for ramp in range(16):
        for k in range(8):
            t[ramp * 8 + k] = ramp * 8 + max(0, k - (2 if k > 3 else 1))
    for i in range(16):
        t[plan.GROUND + i] = plan.GROUND + 16 + i
    return t


def main():
    os.makedirs(GAME, exist_ok=True)
    with open(os.path.join(GAME, 'ramps.h'), 'w') as f:
        f.write('/* The first of the 6 indexes of each ramp of text, one for each row of a letter.\n'
                '   tools/art/headers.py writes this file. */\n'
                '#ifndef GAME_RAMPS_H\n#define GAME_RAMPS_H\n\n')
        for name, first in plan.TEXT:
            f.write('#define %-18s %d\n' % (name, first))
        f.write('\n#endif\n')
    t = shade()
    with open(os.path.join(GAME, 'shade.h'), 'w') as f:
        f.write('/* What an index of Layer 2 becomes in shadow.\n'
                '   One C file includes it. tools/art/headers.py writes this file. */\n'
                '#ifndef GAME_SHADE_H\n#define GAME_SHADE_H\n\n#include <stdint.h>\n\nconst uint8_t shade[256] = {\n')
        for y in range(0, 256, 16):
            f.write('    ' + ', '.join('%3d' % v for v in t[y:y + 16]) + ',\n')
        f.write('};\n\n#endif\n')


if __name__ == '__main__':
    main()
