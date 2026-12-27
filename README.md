# Batty

The bat and ball game from Hit Pak, 1987, as a program of its own for the ZX Spectrum Next. It is the same game, with the same rules, speed and controls. The pictures have 256 colours, everything that moves is a hardware sprite, and each video frame shows a new picture.

Its start-up is that of [SPO/OGE](https://github.com/StalePixels/SPOOGE).

<img src="docs/screenshots/smash.png" width="256" height="192" alt="A wide bat, and the prize that makes the ball smash blocks"> <img src="docs/screenshots/jets.png" width="256" height="192" alt="The bat flies away on a pair of jets"> <img src="docs/screenshots/round2.png" width="256" height="192" alt="Round 2, with a magnet between the blocks">

You need the original game as `batty.tap`. The program reads its levels, texts and pictures from that file, and has none of them itself. You must own the original or be allowed to use it.

## Get the game

The game is on SPUN, the Next's package manager: [Batty Enhancer](https://spun.nextbestnetwork.com/catalogue/bl9pgi). On a Next with SPUN:

```
.spun get bl9pgi
```

Or download the [zip](https://spun.nextbestnetwork.com/catalogue/bl9pgi/download) and copy its files to a folder on the SD card. The game's page is [www.stalepixels.com/dev/spooge/batty](https://www.stalepixels.com/dev/spooge/batty/).

## Play

Put `batty.nex` in a folder on the SD card and start it from the NextZXOS Browser. If `batty.tap` is not in the same folder, the program downloads it once, over WiFi.

Break all the blocks. Prizes fall from some of them, and your bat takes them. Do not take the bombs.

The menu:

| Key | |
|---|---|
| 1, 2, 3 | one player, two players in turn, or double play: two bats at the same time |
| A, B | the controls of player 1 and of player 2 |
| 0 | start |

The controls:

| | Left | Right | Fire |
|---|---|---|---|
| Keyboard | A | S | SPACE |
| | L | K | SPACE |
| Kempston | joystick | joystick | button |
| Cursor | 5 | 8 | 0 |
| Interface II | 6 | 7 | 0 |

In double play with the keyboard for both, player 1 has A, S and Q, and player 2 has L, K and P. Fire lets the ball go and shoots. Any of the keys 1 to 4 stops the game, and the same keys start it again.

## Build

You need Docker, git, make and Python 3.9 or later. After a clone, get the framework:

```
git submodule update --init
```

```
make            build/debug/batty.nex
make release    build/release/batty.nex
```

The build does not need the original. The tools for the pictures and the tests do: put `batty.tap` in `original/`.

- [AGENTS.md](AGENTS.md): how the program works.
- [docs/map.md](docs/map.md): where everything is in the original, and its rules.
- [gfx/README.md](gfx/README.md): the pictures and their masks.
- [test/README.md](test/README.md): the tests.

## Licence

The framework in the program, Git Init to Games Hit, is Copyright (c) 2026 Xalior/Stale Pixels, under the [MIT licence](https://github.com/StalePixels/gitinit2gameshit/blob/main/LICENSE).
