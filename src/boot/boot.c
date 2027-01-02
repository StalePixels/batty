/* The way to the open original files, from the card or from the network first,
 * and the original loading screen, which stays in Layer 2 for the game. */
#include <errno.h>
#include <stdint.h>
#include <arch/zxn/esxdos.h>

#include "mem/mem.h"
#include "layer2/layer2.h"
#include "spooge.h"
#include "boot/boot.h"

#define FAR_RESULT(call) ((uint8_t)(uint16_t)(call))

#define BLOCK       4096
#define CRC_POLY    0xEDB88320UL
#define CRC_START   0xFFFFFFFFUL

/* --- CRC32, as zlib.crc32 --------------------------------------------------*/

static uint32_t crc;

/* The table has four parts of 256 bytes: byte 0 of each entry, then byte 1,
 * byte 2 and byte 3. */
static void crc_table_make(void)
{
    uint8_t *t = SP_PTR(SPO_CRC_TABLE);
    uint32_t c;
    uint8_t i = 0, bit;

    do {
        c = i;
        for (bit = 8; bit; --bit) {
            if ((uint8_t)c & 1)
                c = (c >> 1) ^ CRC_POLY;
            else
                c >>= 1;
        }
        t[0] = (uint8_t)c;
        t[256] = (uint8_t)(c >> 8);
        t[512] = (uint8_t)(c >> 16);
        t[768] = (uint8_t)(c >> 24);
        ++t;
    } while (++i);
}

/* Takes n bytes, 1 or more, into crc. 113 T-states a byte. Uses the second
 * register set. */
static void crc_run(const uint8_t *p, uint16_t n) __naked __preserves_regs(iyl,iyh) __z88dk_callee
{
    (void)p;
    (void)n;
__asm
    pop de                      ; the return address
    pop hl                      ; hl = p
    pop bc                      ; bc = n
    push de
    ld a,c                      ; b = n mod 256, c = the runs of 256
    dec bc
    inc b
    ld c,b
    ld b,a
    exx
    ld bc,(_crc)                ; c2 = byte 0 of the CRC, b2 = byte 1
    ld de,(_crc + 2)            ; e2 = byte 2, d2 = byte 3
    ld h,SPO_CRC_TABLE / 256
    exx
crc_run_byte:
    ld a,(hl)
    inc hl
    exx
    xor a,c
    ld l,a                      ; the entry
    ld a,(hl)
    xor a,b
    ld c,a
    inc h
    ld a,(hl)
    xor a,e
    ld b,a
    inc h
    ld a,(hl)
    xor a,d
    ld e,a
    inc h
    ld d,(hl)
    ld h,SPO_CRC_TABLE / 256
    exx
    djnz crc_run_byte
    dec c
    jr nz,crc_run_byte
    exx
    ld (_crc),bc
    ld (_crc + 2),de
    exx
    ret
__endasm;
}

/*
static void crc_run(const uint8_t *p, uint16_t n)
{
    const uint8_t *t;

    do {
        t = SP_PTR(SPO_CRC_TABLE) + (uint8_t)((uint8_t)crc ^ *p++);
        crc = (crc >> 8) ^ (t[0] | (uint32_t)t[256] << 8 |
                            (uint32_t)t[512] << 16 | (uint32_t)t[768] << 24);
    } while (--n);
}
*/

uint8_t crc_check(uint8_t n, const char *name, uint32_t size)
{
    uint32_t done = 0;
    uint16_t want;
    uint8_t file, r;

    ui_status("Checking", orig_files[n].name, UI_PLAIN);
    ui_bar_start(size);
    crc_table_make();
    crc = CRC_START;
    errno = 0;
    file = esx_f_open(name, ESX_MODE_R | ESX_MODE_OPEN_EXIST);
    if (errno)
        return SPO_READ;
    r = SPO_OK;
    while (done != size) {
        want = size - done > BLOCK ? BLOCK : (uint16_t)(size - done);
        errno = 0;
        if (esx_f_read(file, SP_PTR(SPO_BLOCK_BUF), want) != want || errno) {
            r = SPO_READ;
            break;
        }
        crc_run(SP_PTR(SPO_BLOCK_BUF), want);
        done += want;
        ui_bar_at(done);
    }
    esx_f_close(file);
    if (r == SPO_OK && (crc ^ CRC_START) != orig_files[n].crc)
        r = SPO_CRC;
    return r;
}

/* --- the start-up ----------------------------------------------------------*/

/* File n, on the card, right and open. A file that is on the card is never
 * changed, whatever is in it. */
static uint8_t file_ready(uint8_t n)
{
    void *file = (void *)(uint16_t)n;
    uint8_t r;
#ifdef CFG_DOWNLOADS
    uint8_t got;
#endif

    r = FAR_RESULT(sp_far8_ptr(orig_open, file, SPO_PAGE_DISK));
#ifdef CFG_DOWNLOADS
    if (r == SPO_MISSING && orig_files[n].path) {
        got = fetch(n);
        if (got != SPO_OK && got != SPO_THERE)
            return got;
        r = FAR_RESULT(sp_far8_ptr(orig_open, file, SPO_PAGE_DISK));
        /* fetch checks the CRC32 of its own file */
        if (got == SPO_OK)
            return r;
    }
#endif
    if (r == SPO_OK && orig_files[n].has_crc)
        r = crc_check(n, orig_files[n].name, orig_maps[n].size);
    return r;
}

#ifdef CFG_OPTIONAL
/* Optional file n is not there: size 0, and no place on the card. The map of the
 * next file starts where this one does. */
static void file_absent(uint8_t n)
{
    sp_file_map_t *map = &orig_maps[n];

    map->n = 0;
    map->size = 0;
    map->first = n ? map[-1].first + map[-1].n : 0;
}
#endif

void *boot_run(void)
{
    const char *name;
    uint8_t n, r;

    ui_init();
    sp_l2_mode_set(SP_L2_MODE_256, 0);
    sp_l2_bank_set(SPO_L2_BANK);
    for (;;) {
        name = 0;
        r = FAR_RESULT(sp_far8(nex_open, SPO_PAGE_DISK));
        for (n = 0; r == SPO_OK && n < CFG_FILES; ++n) {
            name = orig_files[n].name;
            r = file_ready(n);
#ifdef CFG_SNAPSHOTS
            if (r == SPO_OK && orig_files[n].page)
                r = snapshot_unpack(n);
#endif
#ifdef CFG_OPTIONAL
            /* not on the card, and no download or no WiFi */
            if ((r == SPO_MISSING || r == SPO_MODULE) && orig_files[n].optional) {
                file_absent(n);
                r = SPO_OK;
            }
#endif
        }
#ifdef CFG_LOADING_FILE
        if (r == SPO_OK) {
            name = orig_files[CFG_LOADING_FILE].name;
            r = FAR_RESULT(sp_far8(loading_load, SPO_PAGE_DISK));
        }
#endif
        if (r == SPO_OK)
            break;
        ui_error(r, r == SPO_PROGRAM ? 0 : name);
    }

    ui_off();
#ifdef CFG_LOADING_FILE
    sp_l2_show();
#endif
    return 0;
}
