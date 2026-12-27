#!/bin/sh
# Paints every picture, then writes the headers, the palettes and the masks. Run it from the folder of the game.
set -e
python3 tools/art/headers.py
python3 tools/art/sprites.py
python3 tools/art/layer2.py
python3 tools/art/loading.py
tools/masks.py palette sprites art/bat/normal.png
tools/masks.py palette blocks art/block/shapes.png
tools/masks.py palette menu art/menu/control1.png
tools/masks.py palette common art/border/top_a.png
for n in 0 1 2 3; do tools/masks.py palette ground$n art/ground/g$n.png; done
tools/masks.py palette loading art/loading/screen.png
tools/masks.py make
tools/masks.py check
