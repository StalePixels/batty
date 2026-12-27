"""The plan of the indexes, which the painters and the headers share."""
import os

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
CLEAR = 227
COMMON = 128
GROUND = 176

MENU_NAMES = ('WHITE', 'YELLOW', 'CYAN', 'GREEN', 'MAGENTA')
# The bright ramps start at 8, the dim ones at 48. 8 indexes for each, the first 6 for text.
TEXT = [('RAMP_WHITE', COMMON)]
TEXT += [('MENU_' + n, 8 + 8 * i) for i, n in enumerate(MENU_NAMES)]
TEXT += [('MENU_' + n + '_DIM', 48 + 8 * i) for i, n in enumerate(MENU_NAMES)]
