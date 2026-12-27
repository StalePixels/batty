/* The original loading screen, from its file to Layer 2. */
#include "spooge.h"

#ifdef CFG_LOADING_FILE

#include <stdint.h>
#include <arch/zxn.h>

#include "palette/palette.h"
#include "disk/inside.h"

/* 6912 bytes in the order of the Spectrum screen: pixels, then colours. */
typedef struct {
    uint32_t pos;
    uint16_t len;               /* 0 ends the table */
} place_t;

static const place_t place[] = { CFG_LOADING_PIECES, { 0, 0 } };

static orig_read_t req;

/* The palette in which each index is its own colour, RRRGGGBB. */
static void palette_plain(void)
{
    uint8_t *p = disk_buf;
    uint8_t i = 0;

    do {
        *p++ = i;
        *p++ = i & 3 ? 1 : 0;       /* the low blue bit */
    } while (++i);
    sp_pal_9bit_load(RPC_SELECT_LAYER_2_PALETTE_0, 0, disk_buf, 0);
}

void *loading_load(void)
{
    const place_t *p;
    pic_t pic;
    uint8_t r;

    req.file = CFG_LOADING_FILE;
    req.page = SPO_PAGE_STAGING;
    req.off = 0;
    for (p = place; p->len; ++p) {
        req.pos = p->pos;
        req.len = p->len;
        if (orig_read(&req))
            return RESULT(SPO_READ);
        req.off += p->len;
    }

    pic.flags = PIC_BLANK;
    if (nex_data)
        pic_get(PIC_LOADING_SCREEN, &pic);
    if (pic.flags & PIC_BLANK) {
        /* No picture of ours: as the Spectrum shows it. */
        imp_screen(SPO_PAGE_STAGING, SPO_PAGE_L2);
        palette_plain();
        return RESULT(SPO_OK);
    }
    r = pictures_load(GROUP_LOADING, SPO_PAGE_STAGING);
    if (r == SPO_OK) {
        r = (uint8_t)(uint16_t)palette_load((void *)(((uint16_t)RPC_SELECT_LAYER_2_PALETTE_0 << 8) | SET_LOADING));
        if (r == SPO_NONE) {
            palette_plain();
            r = SPO_OK;
        }
    }
    return RESULT(r);
}

#endif
