/* The original files for the game: their bytes, and the pictures and data that
 * gfx/pictures.json describes.
 *
 * Call these from main memory, or from a CODE page with sp_far8 as the
 * functions in "Page disk" say:
 *
 *     load_group(GROUP_COMMON);               after boot_run
 *     load_palette(SET_COMMON, RPC_SELECT_LAYER_2_PALETTE_0);
 *     pic_get(PIC_PLAYER_CAR, &pic);          where a picture is
 *
 * The names after GROUP_, SET_, PIC_, DATA_, DAT_ and LEN_ are those of
 * gfx/pictures.json. tools/pack.py writes them in pics.h.
 */
#ifndef DISK_H
#define DISK_H

#include <stdint.h>
#include "file/file.h"
#include "disk/pics.h"

/* --- the original files ----------------------------------------------------
 *
 * Both are in main memory, with an entry for each [file] of game.cfg, in its
 * order from 0. boot_run opens every file, except an optional one that is not there.
 *
 * The bytes of a .z80 are its unpacked memory: at 48K the RAM from 0x4000 on,
 * at 128K bank n at n * 16384. boot_run puts them in the pages that game.cfg
 * gives, and every read of the file copies from there. */
typedef struct {
    const char *name;           /* in the folder of the NEX */
    const char *tmp;            /* the name during a download */
    const char *path;           /* folder and name on the server, or 0: no download */
    uint32_t size;              /* 0 for any size */
    uint32_t crc;               /* the CRC32, as zlib.crc32 */
    uint8_t has_crc;            /* 0: the CRC32 is not checked */
#ifdef CFG_SNAPSHOTS
    uint8_t page;               /* a .z80: the first page of its memory. 0: another file */
    uint8_t pages;              /* 6 or 16 */
#endif
#ifdef CFG_OPTIONAL
    uint8_t optional;           /* 1: with no WiFi, the game starts without it */
#endif
} orig_file_t;

extern const orig_file_t orig_files[CFG_FILES];

/* orig_maps[n].size is the size of open file n, a .z80 as it is on the card. It is 0
 * when an optional file is not there; every read of it is then SPO_READ. */
extern sp_file_map_t orig_maps[CFG_FILES];

/* --- data ------------------------------------------------------------------
 *
 * A region holds a block of the original's memory. DATA_* is its first
 * physical 8K page. DAT_* is the offset of an item from the start of its
 * region, and LEN_* its length:
 *
 *     page   = DAT_PAGE(DATA_COMMON, DAT_ROAD_EDGES)
 *     offset = DAT_OFS(DAT_ROAD_EDGES)
 *
 * An item can run on into the next page. An address inside the data is an
 * address of the original. Less the region's `first`, it is an offset like
 * DAT_*.
 *
 * A region can also hold the original's code, which nothing may run.
 */
#define DAT_PAGE(region, offset)  ((uint8_t)((region) + ((offset) >> 13)))
#define DAT_OFS(offset)           ((offset) & 0x1FFF)

/* --- pictures --------------------------------------------------------------
 *
 * One byte for each pixel, w bytes a row, rows from the top, with no gaps.
 * PIC_TRANSPARENT is transparent, in every picture. A picture is inside one
 * page, except one of more than 8K, which is 256 pixels wide, starts a page
 * and goes on in the next one. The start is a multiple of 8.
 *
 * A picture with no mask file is black and white: 0 black, 255 white.
 *
 * boot_run loads the index, and it stays. For speed, map SPO_PAGE_PICS and
 * read record n at n * sizeof(pic_t).
 */
#define PIC_TRANSPARENT 0xE3

#define PIC_MASKED      0x01    /* the original draws it with an AND mask */
#define PIC_BOTTOM_UP   0x02    /* the original has the bottom row first */
#define PIC_SCREEN      0x04    /* the original has rows in screen order */
#define PIC_BLANK       0x08    /* there is no mask file */

typedef struct {
    uint8_t page;
    uint16_t off;               /* 0 to 8191, in that page */
    uint16_t w;                 /* pixels, a multiple of 8, to 256 */
    uint16_t h;                 /* rows */
    uint8_t flags;              /* PIC_* above; the picture itself is the same
                                   for all of them */
    uint16_t src;               /* the original: offset in the data region */
} pic_t;

/* Copies the record of a picture. It maps MMU7 and puts it back, so `out`
 * must be below 0xE000. */
void pic_get(uint16_t n, pic_t *out);

/* --- loads -----------------------------------------------------------------
 *
 * These are in main memory. They read the SD card, so the 48K BASIC ROM and
 * the NextZXOS system variables must be in place (MMU0 to MMU2 as a NEX finds
 * them), as for any file call. During a load, MMU2, MMU3, MMU6 and MMU7 hold
 * other pages and are put back; the stack must be in main memory. The second
 * register set changes. An interrupt handler that runs during a load must keep
 * away from those slots, from the second set, and from the SD card.
 */

/* Loads the region of a GROUP_*, then its pictures. Two groups with the same
 * pages replace each other. The pages are the game's to change; the next load
 * fills them again. Returns SPO_OK, SPO_READ (an original file) or SPO_PROGRAM
 * (the NEX file). */
uint8_t load_group(uint8_t group);

/* Writes a SET_* into a hardware palette, an RPC_SELECT_* value. Only the
 * indexes of the set change. Returns SPO_OK, SPO_PROGRAM, or SPO_NONE when
 * there is no such file; the palette then stays as it is. */
uint8_t load_palette(uint8_t set, uint8_t select);

/* --- page disk -------------------------------------------------------------
 *
 * Call these with sp_far8 or sp_far8_ptr and SPO_PAGE_DISK. A request must be
 * in main memory. Results are SPO_* values.
 */

/* Opens the NEX file's own data and loads the index. boot_run calls it. A NEX
 * file with no data of its own is SPO_OK too: the index is then not loaded. */
void *nex_open(void);

/* Opens an original file, by its number in orig_files, and checks its size.
 * Returns SPO_OK, SPO_MISSING, SPO_READ or SPO_SIZE. boot_run calls it for
 * each file in order. It closes the files after this one, because the maps
 * share a page, one after the other. */
void *orig_open(void *n);

/* Reads bytes of an open original file straight from the card, or those of a
 * .z80 from its pages. */
typedef struct {
    uint8_t file;           /* number in orig_files */
    uint32_t pos;           /* offset in the file, or in the memory of a .z80 */
    uint16_t len;           /* bytes */
    uint8_t page;           /* physical 8K page */
    uint16_t off;           /* offset from the start of that page */
} orig_read_t;              /* the data runs on into the pages after it */

/* Takes an orig_read_t. Returns SPO_OK or SPO_READ. For a .z80 it maps MMU2 and
 * MMU7, and puts them back. */
void *orig_read(void *req);

/* load_group and load_palette, with their arguments as numbers: the group;
 * the set, plus 256 times the select value. */
void *group_load(void *group);
void *palette_load(void *set);

/* The pictures of a group again, when its data is still in its region. The
 * data does not change. */
void *pictures_again(void *group);

#ifdef CFG_LOADING_FILE
/* The original loading screen, in Layer 2. boot_run calls it. */
void *loading_load(void);
#endif

#endif
