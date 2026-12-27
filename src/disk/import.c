/* The import: original 1-bit pixels to 8-bit ones, in RAM pages.
 *
 * The source is at 0x4000 (MMU2 and MMU3) and the result at 0xE000 (MMU7)
 * while it is written, so an interrupt handler must not use the NextZXOS
 * system variables or the tilemap's memory meanwhile. The routines use the
 * second register set.
 */
#include <stdint.h>
#include <arch/zxn.h>

#include "mem/mem.h"
#include "spooge.h"
#include "disk/inside.h"

#define SRC_WIN   0x4000
#define DST_WIN   0xE000
#define IN_PAGE   0x1FFF

#define ATTRS     6144          /* where a Spectrum screen's colours start */

static uint8_t old2, old3, old7;

/* n * 8 pixels, in place over their mask: each is XORed with 0x00 for a clear
 * bit and 0xFF for a set one. step is the bytes from one source byte to the
 * next. dst is a multiple of 8, so only the last of each eight steps can carry
 * into the high byte. 30 T-states a pixel. Uses the second register set. */
static void run_xor(const uint8_t *src, uint8_t *dst, uint8_t n, uint8_t step) __naked __preserves_regs(iyl,iyh) __z88dk_callee
{
    (void)src;
    (void)dst;
    (void)n;
    (void)step;
__asm
    pop de                      ; the return address
    exx
    pop hl                      ; hl2 = src
    exx
    pop hl                      ; hl = dst
    exx
    pop bc                      ; c2 = n, b2 = step
    ld e,b
    ld d,0                      ; de2 = step
    ld b,c
    exx
    push de
    exx
run_xor_byte:
    ld a,(hl)
    add hl,de
    exx
    ld c,a
    REPT 7
    sla c
    sbc a,a                     ; 0x00 or 0xFF
    xor a,(hl)
    ld (hl),a
    inc l
    ENDR
    sla c
    sbc a,a
    xor a,(hl)
    ld (hl),a
    inc hl
    exx
    djnz run_xor_byte
    exx
    ret
__endasm;
}

/*
static void run_xor(const uint8_t *src, uint8_t *dst, uint8_t n, uint8_t step)
{
    uint8_t bits, i;

    do {
        bits = *src;
        src += step;
        for (i = 0; i < 8; ++i) {
            *dst++ ^= (uint8_t)(bits & 0x80 ? 0xFF : 0x00);
            bits <<= 1;
        }
    } while (--n);
}
*/

/* The same for a masked original with no mask of ours: src has an AND byte and
 * a pixel byte for each 8 pixels, and a pixel that is clear and shows what is
 * behind it becomes 0xE3. Uses the second register set. */
static void run_blank(const uint8_t *src, uint8_t *dst, uint8_t n) __naked __preserves_regs(iyl,iyh) __z88dk_callee
{
    (void)src;
    (void)dst;
    (void)n;
__asm
    pop de                      ; the return address
    exx
    pop hl                      ; hl2 = src
    exx
    pop hl                      ; hl = dst
    dec sp
    pop af                      ; a = n
    push de
    ld d,0xE3                   ; PIC_TRANSPARENT
    exx
    ld b,a
run_blank_byte:
    ld e,(hl)                   ; e2 = the AND byte
    inc hl
    ld a,(hl)                   ; the pixels
    inc hl
    exx
    ld c,a                      ; c = pixels
    cpl
    exx
    and a,e
    exx
    ld b,a                      ; b = the pixels to leave transparent
    REPT 7
    sla c
    sbc a,a
    xor a,(hl)
    sla b
    jr nc,ASMPC+3               ; over the next instruction
    ld a,d
    ld (hl),a
    inc l
    ENDR
    sla c
    sbc a,a
    xor a,(hl)
    sla b
    jr nc,ASMPC+3
    ld a,d
    ld (hl),a
    inc hl
    exx
    djnz run_blank_byte
    exx
    ret
__endasm;
}

/*
static void run_blank(const uint8_t *src, uint8_t *dst, uint8_t n)
{
    uint8_t bits, clear, i;

    do {
        clear = *src++;
        bits = *src++;
        clear &= ~bits;
        for (i = 0; i < 8; ++i) {
            *dst ^= (uint8_t)(bits & 0x80 ? 0xFF : 0x00);
            if (clear & 0x80)
                *dst = PIC_TRANSPARENT;
            ++dst;
            bits <<= 1;
            clear <<= 1;
        }
    } while (--n);
}
*/

/* Writes n * 8 pixels in two colours for each source byte. colours has two
 * bytes for each: the paper, and the paper XOR the ink. dst is a multiple of
 * 8. Uses the second register set. */
static void run_colour(const uint8_t *src, const uint8_t *colours, uint8_t *dst, uint8_t n) __naked __preserves_regs(iyl,iyh) __z88dk_callee
{
    (void)src;
    (void)colours;
    (void)dst;
    (void)n;
__asm
    pop bc                      ; the return address
    exx
    pop hl                      ; hl2 = src
    pop de                      ; de2 = colours
    exx
    pop de                      ; de = dst
    dec sp
    pop af                      ; a = n
    push bc
    exx
    ld b,a
run_colour_byte:
    ld a,(de)
    inc de
    exx
    ld c,a                      ; c = paper
    exx
    ld a,(de)
    inc de
    exx
    ld b,a                      ; b = paper XOR ink
    exx
    ld a,(hl)
    inc hl
    exx
    ld l,a
    REPT 7
    sla l
    sbc a,a
    and a,b
    xor a,c
    ld (de),a
    inc e
    ENDR
    sla l
    sbc a,a
    and a,b
    xor a,c
    ld (de),a
    inc de
    exx
    djnz run_colour_byte
    exx
    ret
__endasm;
}

/*
static void run_colour(const uint8_t *src, const uint8_t *colours, uint8_t *dst, uint8_t n)
{
    uint8_t bits, i;

    do {
        bits = *src++;
        for (i = 0; i < 8; ++i) {
            *dst++ = (uint8_t)((bits & 0x80 ? colours[1] : 0x00) ^ colours[0]);
            bits <<= 1;
        }
        colours += 2;
    } while (--n);
}
*/

static void windows_open(void)
{
    old2 = sp_mmu_slot_get(2);
    old3 = sp_mmu_slot_get(3);
    old7 = sp_mmu_slot_get(7);
}

static void windows_close(void)
{
    sp_mmu_slot_map(2, old2);
    sp_mmu_slot_map(3, old3);
    sp_mmu_slot_map(7, old7);
}

/* Offset of pixel row y in a Spectrum screen. */
static uint16_t screen_row(uint8_t y)
{
    return ((uint16_t)(y & 0xC0) << 5) | ((uint16_t)(y & 0x07) << 8) |
           ((uint16_t)(y & 0x38) << 2);
}

void imp_picture(const pic_t *pic, uint8_t src_page)
{
    const uint8_t *first, *src;
    uint8_t columns = (uint8_t)(pic->w >> 3);
    uint8_t step = pic->flags & PIC_MASKED ? 2 : 1;
    uint8_t stride = columns * step;
    uint8_t page = pic->page;
    uint16_t dst = DST_WIN + pic->off;
    uint16_t y;

    windows_open();
    /* The source is at most 8192 bytes, so two pages always hold it. */
    src_page += (uint8_t)(pic->src >> 13);
    sp_mmu_pair_map(2, src_page, src_page + 1);
    sp_mmu_slot_map(7, page);
    first = SP_PTR(SRC_WIN + (pic->src & IN_PAGE));
    src = first;
    if (pic->flags & PIC_BOTTOM_UP)
        src += (uint16_t)stride * (pic->h - 1);
    for (y = 0; y < pic->h; ++y) {
        if (pic->flags & PIC_SCREEN)
            src = first + screen_row((uint8_t)y);
        if (step == 1)
            run_xor(src, SP_PTR(dst), columns, 1);
        else if (pic->flags & PIC_BLANK)
            run_blank(src, SP_PTR(dst), columns);
        else
            run_xor(src + 1, SP_PTR(dst), columns, 2);
        if (pic->flags & PIC_BOTTOM_UP)
            src -= stride;
        else
            src += stride;
        dst += pic->w;
        if (!dst) {
            /* the end of the page, after a row of 256 */
            dst = DST_WIN;
            ++page;
            sp_mmu_slot_map(7, page);
        }
    }
    windows_close();
}

#ifdef CFG_LOADING_FILE

/* The Spectrum's colours as Layer 2 bytes, RRRGGGBB. Bright magenta is 0xE7:
 * 0xE3 is the transparent colour. */
static const uint8_t zx_colours[16] = {
    0x00, 0x02, 0xA0, 0xA2, 0x14, 0x16, 0xB4, 0xB6,
    0x00, 0x03, 0xE0, 0xE7, 0x1C, 0x1F, 0xFC, 0xFF
};

static uint8_t row_colours[64];

void imp_screen(uint8_t src_page, uint8_t dst_page)
{
    const uint8_t *attr = SP_PTR(SRC_WIN + ATTRS);
    uint8_t *p;
    uint8_t x, y, a, bright;

    windows_open();
    sp_mmu_slot_map(2, src_page);
    for (y = 0; y < 192; ++y) {
        if (!(y & 7)) {
            p = row_colours;
            for (x = 0; x < 32; ++x) {
                a = *attr++;
                bright = (a & 0x40) >> 3;
                p[0] = zx_colours[((a >> 3) & 7) | bright];
                p[1] = zx_colours[(a & 7) | bright] ^ p[0];
                p += 2;
            }
        }
        sp_mmu_slot_map(7, dst_page + (y >> 5));
        run_colour(SP_PTR(SRC_WIN + screen_row(y)), row_colours,
                   SP_PTR(DST_WIN + ((uint16_t)(y & 31) << 8)), 32);
    }
    windows_close();
}

#endif
