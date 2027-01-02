# Pictures and masks

The original's pictures have one bit for each pixel. The program makes them into 256-colour pictures: it reads the original bytes from the file on the SD card and XORs a mask over them. The mask is in the NEX.

`pictures.json` says where each picture is. `tools/masks.py` makes the mask from a finished PNG, `art/<id>.png`, and writes `gfx/masks/<id>.msk`. The PNGs hold the shapes of the original, so git ignores them. Git has the masks and the palettes, and with the original files they give every PNG back.

## pictures.json

A number is a JSON number, or a string such as `"0xC000"`. Pages are 8K pages, from 48 to 223. A Next with 1 MB has pages up to 95.

```json
{
 "regions": [
  {"name": "main", "page": 48, "first": "0x8000",
   "pieces": [{"file": 1, "offset": 7000, "length": 16384}]}
 ],
 "groups": [
  {"name": "main", "region": "main", "page": 50, "pages": 2, "pictures": ["player", "fonts"]}
 ],
 "sets": [
  {"name": "common", "first": 0, "count": 128}
 ],
 "pictures": [
  {"id": "player/car", "region": "main", "address": "0x9000", "kind": "bitmap",
   "width_bytes": 4, "height": 24, "masked": true, "rows": "bottom-up", "ink": "black", "sets": ["common"]},
  {"id": "fonts/main", "region": "main", "address": "0xA000", "kind": "font",
   "width_bytes": 1, "height": 8, "count": 96, "sets": ["common"]}
 ],
 "data": [
  {"id": "map", "region": "main", "address": "0xB000", "length": 512}
 ]
}
```

**regions** are blocks of the original's memory. `first` is the address that the original has at the start of the block. `pieces` say where its bytes are: `file` is the number in `game.cfg`, from 1. A disk image has the bytes of a file in many pieces, because each track has a header. In a .z80, `offset` is a place in the unpacked memory: the address less 0x4000 at 48K, bank n at n * 16384 at 128K. The pages of that memory are in `game.cfg`, and `make` does not compare them with the pages here.

**groups** are what one call of `load_group` loads: a region, and the pictures in it. `page` and `pages` are the RAM for the finished pictures, one byte for each pixel. `pictures` names the first parts of the picture ids. Two groups can have the same pages, and then replace each other. A group with no pictures has `"pages": 0` and `"pictures": []`.

**sets** are the palette files, `gfx/palettes/<name>.nxp`, each with the indexes it has.

**pictures** have an id in two parts, `group/name`. `address` is an address of the original.

| Field | What it is |
|---|---|
| `kind` | `bitmap`; `font`, for images one under the other; `screen`, with its rows in the order of the Spectrum's screen, 32 bytes by 192 unless you give a size |
| `width_bytes`, `height` | the size, 8 pixels a byte, 32 bytes at most |
| `count` | how many images a font has |
| `masked` | the original has an AND byte before each pixel byte |
| `rows` | `"bottom-up"` when the original has the bottom row first |
| `ink` | `"black"` when a set bit is black. Without it, a set bit is white |
| `sets` | the palette sets that the picture's indexes come from |

A picture of more than 8192 pixels is 32 bytes wide.

**data** names other parts of a region, such as maps and texts.

Files in `own/` are data of your own, for `own_load`. SPO/OGE's `docs/library.md` describes it.

`make` writes the numbers for the program in `src/disk/pics.h`: `GROUP_*`, `PIC_*`, `SET_*`, `DATA_*` with the first page of a region, and `DAT_*` and `LEN_*` with the offset and the length of each item of data. `src/disk/disk.h` says how to use them.

## The loading screen

It is not in the tables. `place` in `game.cfg` says where it is. Its picture is `loading/screen`, with all 256 indexes of the set `loading`. With no mask, the program shows it in the Spectrum's colours.

## The PNGs

- 8-bit palette PNGs, at the size of the original. `masks.py list` gives the sizes.
- Rows are from the top and pixels from the left, whatever the order in the original.
- Index 227 (0xE3) is transparent, in every picture.

An `.nxp` file has 2 bytes for each colour, as [the framework](../lib/gitinit2gameshit/docs/gfx.md#palette-entries) writes them. It holds only the indexes of its set, or all 256.

## Commands

The original files are in `original/`, with the names in `game.cfg`. Run from the folder of the game:

```
tools/masks.py list player                  the pictures of a group
tools/masks.py png player "fonts/*"         PNGs to work on
tools/masks.py palette common FILE.png      a palette file from a PNG's palette
tools/masks.py make player                  the masks of the PNGs of a group
tools/masks.py check                        compares every PNG with its mask
```

A name is a group, a picture or a pattern. No name means every picture.

`png` makes the picture from its mask. With no mask yet, it writes the original in black and white: index 0 is black, 255 is white, and 227 is where a masked picture shows what is behind it. The program shows the same picture until there is a mask, except for the loading screen. `make` leaves such a PNG alone. `png` keeps a PNG that is there, unless you add `--force`.

`make` stops at a PNG that uses indexes outside its sets, or has other colours than the palette files.

## The mask

`<id>.msk` has one byte for each pixel, in the order of the picture: the PNG's index XOR the original pixel, where a clear bit counts as 0x00 and a set bit as 0xFF. The AND bytes of a masked original are not used.
