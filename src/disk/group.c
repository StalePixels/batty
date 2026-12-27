/* The groups: a block of the original's memory, and the pictures in it.
 *
 * tools/pack.py lays them out. The data that the build appends to the NEX has
 * the palettes in its first 8K and the index in its second. Then each group
 * has as many pages as its pictures, with each mask where its picture goes.
 * So a load reads a group's masks into the picture pages, and XORs the
 * original over them.
 */
#include <stdint.h>
#include <arch/zxn.h>

#include "mem/mem.h"
#include "file/file.h"
#include "palette/palette.h"
#include "spooge.h"
#include "disk/inside.h"
#include "disk/regions.h"

#define SET_BYTES   512

/* The pieces of every region, one region after the other. */
static const struct {
    uint8_t file;
    uint32_t pos;
    uint16_t len;               /* 0 ends a region */
} pieces[] = {
PIECE_ROWS
};

static const struct {
    uint16_t piece;             /* the region's first, in pieces */
    uint8_t page;
} regions[] = {
REGION_ROWS
};

static const struct {
    uint8_t masks;
    uint8_t page;
    uint8_t pages;
    uint16_t first;
    uint16_t count;
    uint8_t region;
} groups[] = {
GROUP_ROWS
};

static const struct {
    uint8_t first;
    uint8_t count;
} sets[] = {
SET_ROWS
};

uint8_t disk_buf[SET_BYTES];
uint8_t nex_data;

static orig_read_t req;

void *nex_open(void)
{
    uint8_t r = sp_nex_data_open();

    nex_data = 0;
    if (r == SP_NEX_NO_DATA)
        return RESULT(SPO_OK);
    if (r || sp_nex_map_load(nex_map_pages, 1) ||
        sp_nex_map_read_page(8192, SPO_PAGE_PICS, 0, 8192))
        return RESULT(SPO_PROGRAM);
    nex_data = 1;
    return RESULT(SPO_OK);
}

static uint8_t region_load(uint8_t region)
{
    uint16_t i;

    req.page = regions[region].page;
    req.off = 0;
    for (i = regions[region].piece; pieces[i].len; ++i) {
        req.file = pieces[i].file;
        req.pos = pieces[i].pos;
        req.len = pieces[i].len;
        if (orig_read(&req))
            return SPO_READ;
        req.off += pieces[i].len;
    }
    return SPO_OK;
}

uint8_t pictures_load(uint8_t group, uint8_t src_page)
{
    pic_t pic;
    uint16_t n, left;
    uint8_t i;

    for (i = 0; i < groups[group].pages; ++i) {
        if (sp_nex_map_read_page((uint32_t)(groups[group].masks + i) << 13,
                                 groups[group].page + i, 0, 8192))
            return SPO_PROGRAM;
    }
    n = groups[group].first;
    for (left = groups[group].count; left; --left) {
        pic_get(n, &pic);
        imp_picture(&pic, src_page);
        ++n;
    }
    return SPO_OK;
}

void *group_load(void *group)
{
    uint8_t g = (uint8_t)(uint16_t)group;
    uint8_t r;

    r = region_load(groups[g].region);
    if (r == SPO_OK)
        r = pictures_load(g, regions[groups[g].region].page);
    return RESULT(r);
}

void *pictures_again(void *group)
{
    uint8_t g = (uint8_t)(uint16_t)group;

    return RESULT(pictures_load(g, regions[groups[g].region].page));
}

void *palette_load(void *set)
{
    uint8_t s = (uint8_t)(uint16_t)set;
    uint8_t select = (uint8_t)((uint16_t)set >> 8);

    /* The index ends with a byte for each set: is there a file? */
    if (!nex_data || !sp_peek(PIC_COUNT * sizeof(pic_t) + s, SPO_PAGE_PICS))
        return RESULT(SPO_NONE);
    if (sp_nex_map_read((uint32_t)s * SET_BYTES, disk_buf, SET_BYTES))
        return RESULT(SPO_PROGRAM);
    sp_pal_9bit_load(select, sets[s].first, disk_buf, sets[s].count);
    return RESULT(SPO_OK);
}
