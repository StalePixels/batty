# Tests

They read the memory of the running program and compare it. `BATTY_HARNESS` is the folder of pinesy-harness, which starts NextZXOS from a copy of an SD card image in MAME. `BATTY_ROMS` is a folder with MAME's ROM set `spectrum`. `PINESY` is the emulator for the original, when it is not in its usual place. The original must be in `original/`. Python needs Pillow.

Build first. `-r` tests the release build. Without it, the tests take the debug build.

| Test | Needs | What it compares |
|---|---|---|
| `test/rules/run.py` | ROMS | `src/rules/`, compiled for this computer, with the original in a 48K Spectrum: the whole state at each pass of seven games, and the time of the passes. `-k` uses the logs of the original that are there |
| `test/next/lockstep.py` | HARNESS, and the logs of `run.py` | the same rules on the Next with those on this computer, and the time with the original's |
| `test/next/view.py` | HARNESS | sprite memory and Layer 2 with the pictures of `art/`, pixel by pixel, in the busiest scene. Numbers choose rounds, from 0 |
| `test/next/frames.py` | HARNESS | how long each picture takes, in a quiet game and in the busiest scene. `missed` counts the frames with no new picture. Those between two rounds are in it |
| `test/next/sound.py` | both | the levels of the sound with the times of the original's speaker |
| `test/play/scenes.py` | HARNESS | Layer 2 at the start with the loading screen. The other scenes are sheets of pictures to look at: the download, the menu, a game for two, and what chance gives rarely |

`-60` runs `lockstep.py` and `frames.py` with the video at 60 Hz.

A list in `test/rules/lists/` is a game: `mode` 0 one player, 1 two, 2 double play; `round` from 0; `auto` the seed of a player that follows the ball; `passes`; and `poke PASS ADDRESS VALUE` with an address of the original.

`tools/masks.py png` makes `art/` again from the masks and the original, for `view.py` and `scenes.py`.

After a change, run the tests of what changed: the rules need `run.py` and `lockstep.py`, the drawing `view.py` and `frames.py`, the sound `sound.py`.
