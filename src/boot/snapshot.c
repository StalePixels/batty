/* A .z80 snapshot, from the card to its RAM pages, unpacked. tools/originals.py
 * does the same on the computer.
 *
 * The file has a header, then the memory of the machine. Version 1 has 48K in
 * one piece, with a mark at its end when it is packed. Versions 2 and 3 have a
 * second header, then each 16K page with its length and its number. In packed
 * data, ED ED n b is n times b, and every other byte is itself.
 * https://worldofspectrum.org/faq/reference/z80format.htm
 */
#include "spooge.h"

#ifdef CFG_SNAPSHOTS

#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>
#include <arch/zxn/esxdos.h>

#include "mem/mem.h"
#include "boot/boot.h"

#define BLOCK       4096
#define BUF         SP_PTR(SPO_BLOCK_BUF)
#define HEADER      30          /* version 1, and the start of the others */
#define PC          6           /* 0 in versions 2 and 3 */
#define FLAGS       12          /* bit 5: packed. 255 counts as 1 */
#define EXTRA       30          /* the length of the second header */
#define MACHINE     34
#define PLAIN       0xFFFF      /* the length of a page that is not packed */
#define PAGES_48    6           /* of 8K */
#define PAGES_128   16

static const uint8_t mark[4] = { 0x00, 0xED, 0xED, 0x00 };

/* The number in the file of each 16K of the memory, in versions 2 and 3. */
static const uint8_t numbers_48[] = { 8, 4, 5 };
static const uint8_t numbers_128[] = { 3, 4, 5, 6, 7, 8, 9, 10 };
static uint8_t seen[8];

/* The block buffer has the file from in_base on. The packed data goes to
 * in_end, and a 0 after it keeps a last ED from being the start of a run. */
static uint8_t file;
static uint32_t in_size;        /* the whole file */
static uint32_t in_base;
static uint32_t in_end;
static uint8_t in_error;        /* the card failed */
uint8_t *in_ptr;                /* the next byte, in the buffer */

uint8_t out_page;               /* at 0xE000 */
uint8_t out_left;               /* pages to fill, with this one */

static void in_mark(void)
{
    uint32_t at = in_end > in_base ? in_end - in_base : 0;

    if (at < BLOCK)
        BUF[(uint16_t)at] = 0;
}

static void in_fill(void)
{
    uint16_t n = 0;

    if (in_base < in_size)
        n = in_size - in_base > BLOCK ? BLOCK : (uint16_t)(in_size - in_base);
    errno = 0;
    if (n && (esx_f_read(file, BUF, n) != n || errno))
        in_error = 1;
    in_mark();
}

static void in_start(uint32_t at)
{
    in_base = at;
    in_ptr = BUF;
    errno = 0;
    esx_f_seek(file, at, ESX_SEEK_SET);
    if (errno)
        in_error = 1;
    in_fill();
}

/* expand calls it when it has taken the whole buffer. After in_end the bytes
 * mean nothing, but each token still fills some of the output, so expand ends,
 * and in_at is then after in_end. */
void in_next(void)
{
    in_base += BLOCK;
    in_fill();
}

/* Where in_ptr is in the file. */
static uint32_t in_at(void)
{
    return in_base + (uint16_t)(in_ptr - BUF);
}

/* Unpacks from in_ptr on, until out_left pages from out_page are full.
 * out_page is at 0xE000, in MMU7. Returns 0, or 1 when a run has no bytes or
 * goes past the last page. 58 T-states for a byte that is itself, 31 for a
 * byte of a run. It calls in_next, which is C, so it keeps only IX. */
static uint8_t expand(void) __naked
{
__asm
    ld hl,(_in_ptr)
    ld de,0xE000
expand_byte:
    ld a,(hl)
    inc l
    call z,expand_in
    cp a,0xED
    jr z,expand_ed
expand_put:
    ld (de),a
    inc e
    jr nz,expand_byte
    inc d
    jr nz,expand_byte
    call expand_page
    jr nz,expand_byte
expand_full:
    ld (_in_ptr),hl
    ld l,0
    ret

expand_ed:
    ld a,(hl)
    cp a,0xED
    ld a,0xED
    jr nz,expand_put            ; a single one is itself
    inc l
    call z,expand_in
    ld b,(hl)                   ; b = how many
    inc l
    call z,expand_in
    ld c,(hl)                   ; c = the byte
    inc l
    call z,expand_in
    ld a,b
    or a,a
    jr z,expand_bad
    ld a,c
expand_run:
    ld (de),a
    inc e
    jr z,expand_run_high
expand_run_on:
    djnz expand_run
    jr expand_byte
expand_run_high:
    inc d
    jr nz,expand_run_on
    call expand_page
    ld a,c
    jr nz,expand_run_on
    djnz expand_bad             ; the run has more, the output has no room
    jr expand_full
expand_bad:
    ld l,1
    ret

; The next page at 0xE000. Z when all are full.
expand_page:
    ld de,0xE000
    ld a,(_out_page)
    inc a
    ld (_out_page),a
    nextreg __REG_MMU7,a
    ld a,(_out_left)
    dec a
    ld (_out_left),a
    ret

; L is 0: the next 256 bytes of the buffer, or its next contents.
expand_in:
    push af
    inc h
    ld a,h
    cp a,+(SPO_BLOCK_BUF + 4096) / 256
    jr nz,expand_in_done
    push bc
    push de
    call _in_next
    pop de
    pop bc
    ld hl,SPO_BLOCK_BUF
expand_in_done:
    pop af
    ret
__endasm;
}

/*
static uint8_t in_get(void)
{
    uint8_t c = *in_ptr++;

    if (in_ptr == BUF + BLOCK) {
        in_next();
        in_ptr = BUF;
    }
    return c;
}

static uint8_t expand(void)
{
    uint8_t *out = SP_PTR(0xE000);
    uint8_t c, n;

    for (;;) {
        c = in_get();
        n = 1;
        if (c == 0xED && *in_ptr == 0xED) {
            in_get();
            n = in_get();
            c = in_get();
            if (!n)
                return 1;
        }
        do {
            *out++ = c;
            if (!out) {
                out = SP_PTR(0xE000);
                ++out_page;
                ZXN_WRITE_MMU7(out_page);
                if (!--out_left)
                    return n != 1;
            }
        } while (--n);
    }
}
*/

/* Fills pages from the bytes at `at`, which are as they are. */
static void plain(uint32_t at, uint8_t page, uint8_t pages)
{
    in_end = in_size;
    in_start(at);
    for (;;) {
        sp_mmu_slot_map(7, page);
        memcpy(SP_PTR(0xE000), BUF, BLOCK);
        in_next();
        memcpy(SP_PTR(0xF000), BUF, BLOCK);
        if (!--pages)
            break;
        in_next();
        ++page;
    }
}

/* Fills pages from the packed bytes at in_ptr. */
static uint8_t packed(uint8_t page, uint8_t pages)
{
    in_mark();
    out_page = page;
    out_left = pages;
    sp_mmu_slot_map(7, page);
    return expand();
}

static uint8_t version_1(uint8_t page)
{
    uint8_t flags = BUF[FLAGS];

    if (flags == 255 || !(flags & 0x20)) {
        if (in_size < HEADER + PAGES_48 * 8192UL)
            return SPO_SNAPSHOT;
        plain(HEADER, page, PAGES_48);
        return SPO_OK;
    }
    in_end = in_size;
    in_ptr = BUF + HEADER;
    if (packed(page, PAGES_48) || in_at() + sizeof(mark) > in_size)
        return SPO_SNAPSHOT;
    in_start(in_at());
    return memcmp(BUF, mark, sizeof(mark)) ? SPO_SNAPSHOT : SPO_OK;
}

static uint8_t version_2_3(uint8_t page, uint8_t pages)
{
    uint32_t at;
    uint16_t length = *(uint16_t *)(BUF + EXTRA);
    uint8_t machine = BUF[MACHINE], first_128, last, left, bank, number;
    uint8_t banks = pages >> 1;
    const uint8_t *numbers = pages == PAGES_48 ? numbers_48 : numbers_128;

    if (length == 23) {
        first_128 = 3;
        last = 4;
    } else if (length == 54 || length == 55) {
        first_128 = 4;
        last = 6;
    } else
        return SPO_SNAPSHOT;
    /* 2 is the SamRam */
    if (machine == 2 || machine > last || pages != (machine < first_128 ? PAGES_48 : PAGES_128))
        return SPO_SNAPSHOT;

    memset(seen, 0, sizeof(seen));
    at = HEADER + 2 + length;
    for (left = banks; left; --left) {
        in_end = in_size;
        in_start(at);
        if (at + 3 > in_size)
            return SPO_SNAPSHOT;
        length = *(uint16_t *)BUF;
        number = BUF[2];
        for (bank = 0; numbers[bank] != number; ) {
            ++bank;
            if (bank == banks)
                return SPO_SNAPSHOT;
        }
        if (seen[bank])
            return SPO_SNAPSHOT;
        seen[bank] = 1;
        bank = page + bank * 2;
        at += 3;
        in_end = at + (length == PLAIN ? 16384 : length);
        if (in_end > in_size)
            return SPO_SNAPSHOT;
        if (length == PLAIN) {
            plain(at, bank, 2);
            at += 16384;
            continue;
        }
        at = in_end;
        in_ptr = BUF + 3;
        if (packed(bank, 2) || in_at() != at)
            return SPO_SNAPSHOT;
    }
    return SPO_OK;
}

uint8_t snapshot_unpack(uint8_t n)
{
    uint8_t old7 = sp_mmu_slot_get(7);
    uint8_t page = orig_files[n].page, r = SPO_SNAPSHOT;

    errno = 0;
    file = esx_f_open(orig_files[n].name, ESX_MODE_R | ESX_MODE_OPEN_EXIST);
    if (errno)
        return SPO_READ;
    in_size = orig_maps[n].size;
    in_end = in_size;
    in_error = 0;
    in_start(0);
    if (in_size >= HEADER + 2) {
        if (*(uint16_t *)(BUF + PC))
            r = orig_files[n].pages == PAGES_48 ? version_1(page) : SPO_SNAPSHOT;
        else
            r = version_2_3(page, orig_files[n].pages);
    }
    esx_f_close(file);
    sp_mmu_slot_map(7, old7);
    return in_error ? SPO_READ : r;
}

#endif
