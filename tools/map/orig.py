"""The original's memory as the game starts, with the file offset of every byte.

MEM is the 64K, SRC has the offset in the file for each address, or -1. The
tape's BASIC program loads the screen to 0x4000 and the game to 0x6800, and
jumps to 0x6800. Nothing is packed or scrambled in the file.
"""
import os

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, 'build', 'map')
FILE = os.path.join(ROOT, 'original', 'batty.tap')
BASE, SIZE, OFFSET = 0x6800, 23156, 6985
SCREEN_OFFSET = 69

with open(FILE, 'rb') as f:
    DATA = f.read()
MEM = bytearray(65536)
SRC = [-1] * 65536
for start, size, offset in ((0x4000, 6912, SCREEN_OFFSET), (BASE, SIZE, OFFSET)):
    MEM[start:start + size] = DATA[offset:offset + size]
    SRC[start:start + size] = range(offset, offset + size)
os.makedirs(OUT, exist_ok=True)
