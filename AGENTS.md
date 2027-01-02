# batty

A NEX program for the ZX Spectrum Next, written in C for z88dk with zsdcc. It uses
the framework at `lib/gitinit2gameshit` (the `sp_` functions).

## Where to read

- The framework's `README.md`, then `docs/tools.md` and `docs/getting-started.md`.
- One doc per library folder in the framework's `docs/`. Read a folder's doc
  before you call its functions: it gives each function's arguments, the MMU
  slots and registers it changes, the library functions it calls, and where it
  may be linked.

## How this project is built

- `Makefile` is the hand-written build. It includes `banks.mk`.
- `banks.mk` belongs to `sp.py`. Do not edit it; run `sp.py` to change it.
- `src/main.lst` lists the files compiled into main memory. Each bank has
  `src/<bank>/<bank>.lst`. Paths in a `.lst` are relative to the `.lst`.
  A line `@path.lst` takes in another list; `sp.py lib add` writes one for a
  library function with a list of its own (the framework's docs/tools.md).
- `make` builds `build/debug/batty.nex`. `make release` builds `build/release/batty.nex`,
  with zsdcc's slower, deeper register allocator search. Each type builds only
  what changed in its own folder: change type without `make clean`.

## Use sp.py, not hand edits

`sp.py` is `lib/gitinit2gameshit/tools/sp.py`. Run it from this directory.

- `sp.py bank add NAME NUMBER` makes a 16K bank and adds it to `banks.mk`.
  `sp.py bank add NAME PAGE --page` makes an 8K page instead.
- `sp.py bank list` shows main memory and the banks, with their files.
- `sp.py lib add FUNCTION BANK` adds a library function, and every library
  function it calls, to a list. `BANK` is a bank name, a bank number, a page
  name, or `main`. Read its warnings: they quote the doc rules about where the
  function may be linked.
- `sp.py core set VERSION` states the core version the project requires, for
  example 3.03.03. A framework folder that needs a newer core stops the build.
- `sp.py check` compiles every framework file.
- `sp.py size` lists the bytes that each bank and page uses and has free, after
  a build. With a bank or page name, or `main`, it lists what is in it.
- `sp.py trk compile SONG.spm --out FILE` compiles a song for the music player,
  the framework's `tracker` folder (`docs/tracker.md`).

Your own `.c` files go in the `.lst` of the bank, or of main memory, where they
belong. Code in a bank runs at 0xC000; call it from main memory with `sp_far16`
or `sp_far16_ptr`. Code in a page runs at 0xC000 too; call it with `sp_far8` or
`sp_far8_ptr` (see the framework's `docs/mem.md`).

## The original game

The program reads its graphics and data from the original files on the SD card.

**Nothing of the original goes into git, the NEX or a release zip**: no code, no
data, no picture made from it. `.gitignore` covers the original files and the
finished PNGs. Masks and palettes are tracked.

- `game.cfg` has the original files, their size and CRC32, the server, the
  start-up screen's text and colours, and the place of the loading screen.
  `tools/config.py` checks it and writes `src/config.h`.
- A `.z80` file is unpacked to RAM at start-up, from its `page` in `game.cfg` on.
  A place in it is a place in the unpacked memory, in every table, tool and call.
  `tools/originals.py` gives the tools those bytes.
- `src/spooge.h` has the memory plan, the results and the start-up.
- `src/disk/disk.h` is the interface for the game: load a group of pictures and
  its data, load a palette, find a picture, read any bytes of an original file.
- `gfx/pictures.json` has the tables of the pictures and the data.
  `tools/pack.py` writes `src/disk/pics.h` and `src/disk/regions.h` from it.
  `gfx/README.md` describes the tables, the masks and `tools/masks.py`.
- `gfx/own/` has data of our own, for `own_load`. `make` writes the numbers of its files in
  `src/disk/own.h`.
- `spooge.py lib add` of SPO/OGE adds library functions: the original's memory, `own_load`,
  file calls without the ROM, the original's time, a menu before the game and a text reader. SPO/OGE's `docs/library.md` describes
  them, and the tools `dis.py`, `z80.h` and `leaks.py`.
- `spooge.mk` has the build rules for all of these. The `Makefile` includes it.

Do not edit `src/config.h`, `src/disk/pics.h`, `src/disk/regions.h` or `src/disk/own.h`:
`make` writes them. A change to the tables can change the numbers in them.

The pages `boot` (40) and `disk` (41) run at 0xC000. Main memory calls them with
`sp_far8` and `sp_far8_ptr`, and a request or a file name for them is in main
memory. The start-up runs with interrupts off. `src/boot/net.lst` has the
network functions, and `make` leaves it out when no file has an `nbn_path`.

RAM from page 48 up is the game's. `gfx/pictures.json` gives out the pages that
the original's data and pictures use, and `game.cfg` those of a `.z80`.
`src/spooge.h` has the ones below.

## How this game works

Read `docs/map.md` first: it has the rules of the original, and the names in the code are those of the map.

| Path | What it is |
|---|---|
| `src/main.c` | the order of the scenes, and the time |
| `src/rules/` | the rules, bank `rules` (16). `state.c` has their state, in main memory. `pace.c` says how long the original takes for a pass |
| `src/view/` | bank `view` (17): `view.c` Layer 2, `sprites.c` the things that move, `menu.c` the menu, the high scores and the end of a game |
| `src/game/sys.c` | main memory: the interrupt, the sound, the keys, the bytes of the original |
| `src/game/game.h` | the pages above 23, and the calls between the parts |
| `src/game/ramps.h`, `shade.h` | the ramps of the letters, and the colours in shadow. `tools/art/headers.py` writes them |
| `tools/map/` | the map: `items.py` writes `map.json`, `check.py` decodes it, `pictures.py` writes `gfx/pictures.json`, `dis.py` lists the original's code to `build/map/` |
| `tools/art/` | the programs that paint. `all.sh` runs them all |

### The rules

`src/rules/` is portable C. It never draws and calls only what `rules.h` lists. The records of the things have the bytes of the original in the same order, so `test/rules/` can compare the two at every pass. Keep that order. Tables of the original come from `orig8`, never from a copy in the source.

Write no comparison with the result of an assignment, such as `if ((s->a = a + 11) >= 0xC1)`: zsdcc can take it as constant and leave out code.

### Time

`pace` gives the time of the pass that just ended, in 1/256 of a frame of the original. `picture` in `main.c` shows a picture in each video frame and lets that time go by. At 50 Hz a pass mostly takes one frame, and the things are shown at their places. In a longer pass, or at 60 Hz, a thing is shown between its last two places.

### The picture

- Layer 2 is 256 x 192. A new screen is drawn in the bank that is not shown (9 or 12). During play only the cells that changed are drawn, after the frame interrupt.
- `cell_draw` works out a cell of 8 x 8 from the blocks, light or shadow. It is the one source of how the play area looks.
- The indexes: 0 to 127 blocks (8 for each colour number of the original) or the menu, 128 to 175 common, 176 to 207 the background in light and in shadow, 208 the frame of the menu.
- `sprites_start` cuts all pictures in tiles of 16 x 16 at the start. Pattern memory is a cache of them. A tile goes in a place that this picture and the last one do not use. The interrupt sends the attributes, 4 bytes for each sprite, so no pattern may be uploaded while `sprites_ready` is set.
- All palettes are read from the card once, in `view_start`. Nothing is read from the card after that.

- `magnet/off` is the magnet that pulls, and `magnet/on` the one at rest. The second is drawn over the first.
- `block/shapes` picture 0 is a block that breaks at one hit. `block/twice` and `block/solid` are the same shape for the others. Pictures 1 to 6 are the light that runs over a block, and the block is drawn again after it.
- The original's sprite masks are 1 where the picture covers, so `tools/masks.py png` without a mask file shows the inside as transparent. With the mask files the PNGs are right. `menu/control_none` is all black and has no mask file.

### The sound

The original switches its speaker with counted loops. `beep`, `sweep` and `noise` add up the same times to a level for each video line, in a ring. The frame interrupt writes a frame of levels into the copper's list, and the copper writes one to the DAC at each line. A pass never waits for its sound.

### Memory windows

MMU2 and MMU3 are windows for Layer 2, pictures and the original's bytes. A function maps the window that it uses and does not put it back. `orig8` changes MMU3. The interrupt uses neither. For a file call, page 10 must be in MMU2 again.

### Arrays in the banks

An array in a 16K bank stands behind a pointer, with `BANK_ARRAY` or `BANK_TABLE` of `game.h`, which say why. Put them at file level: zsdcc does not give a local `static` pointer in a bank its first value.
