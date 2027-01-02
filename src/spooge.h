/* What the pages of the start-up share: the memory plan, the results, and the
 * interfaces. disk/disk.h is the part that the game uses. */
#ifndef SPOOGE_H
#define SPOOGE_H

#include <stdint.h>

/* Written from game.cfg by tools/config.py. */
#include "config.h"

/* --- memory plan: physical 8K pages ----------------------------------------
 *
 * 10, 11      main memory at 0x4000: the block buffer and the CRC table of the
 *             start-up, the NextZXOS system variables, the tilemap and its tiles
 * 18 to 23    Layer 2, 256 x 192
 * 28, 29      the card address maps of the original files and of the NEX file
 * 30          the original loading screen before the import
 * 40, 41      code pages boot and disk (banks.mk)
 * 42          the index of the pictures
 * 48 and up   the game's, as gfx/pictures.json says, and the unpacked .z80 files,
 *             as game.cfg says
 */
#define SPO_L2_BANK       9
#define SPO_PAGE_L2       18
#define SPO_PAGE_FILEMAP  28
#define SPO_PAGE_NEXMAP   29
#define SPO_PAGE_STAGING  30
#define SPO_PAGE_BOOT     40
#define SPO_PAGE_DISK     41
#define SPO_PAGE_PICS     42

/* In page 10. The start-up turns the ULA screen off, so its 6K is free. */
#define SPO_BLOCK_BUF     0x4000    /* 4096 bytes */
#define SPO_CRC_TABLE     0x5000    /* 1024 bytes, on a 256-byte boundary */
/* In page 11, as the CPU sees them. */
#define SPO_TMAP_MAP      0x6000
#define SPO_TMAP_DEFS     0x6C00

/* --- results ---------------------------------------------------------------*/

#define SPO_OK        0
#define SPO_MODULE    1     /* the WiFi module does not answer */
#define SPO_CONNECT   2     /* no connection to the server */
#define SPO_REFUSED   3     /* the server does not send the file */
#define SPO_LOST      4     /* the data stopped */
#define SPO_DAMAGED   5     /* a block failed its checksum on every try */
#define SPO_WRITE     6     /* the card did not take the data */
#define SPO_FULL      7     /* the card is full */
#define SPO_PROGRAM   8     /* the NEX file did not give its own data */
#define SPO_READ      9     /* the card did not give the data of a file */
#define SPO_MISSING   10    /* the file is not on the card */
#define SPO_SIZE      11    /* the file does not have the size in game.cfg */
#define SPO_CRC       12    /* the file does not have the CRC32 in game.cfg */
#define SPO_NONE      13    /* no such palette file */
#define SPO_SNAPSHOT  15    /* a .z80 is damaged, or not of the machine in game.cfg.
                               boot.h has 14 */

/* --- page boot -------------------------------------------------------------
 *
 * Call it once, with sp_far8 and SPO_PAGE_BOOT. It returns when every original
 * file is open and right, and each .z80 is unpacked. Only an
 * optional file can be missing. Layer 2 then shows the original loading screen, if
 * game.cfg has one. The ULA screen and the tilemap are off. */
void *boot_run(void);

/* --- page disk -------------------------------------------------------------*/

#include "disk/disk.h"

#endif
