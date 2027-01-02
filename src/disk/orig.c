/* The original files, read as data straight from the card. */
#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <arch/zxn/esxdos.h>

#include "file/file.h"
#include "mem/mem.h"
#include "spooge.h"
#include "disk/inside.h"

void *orig_open(void *n)
{
    uint8_t file = (uint8_t)(uint16_t)n, i, h, r;
    sp_file_map_t *map = &orig_maps[file];
    uint16_t first = 0;

    /* This map starts where the one before ends, and can grow over the maps
     * after it. */
    for (i = file; i < CFG_FILES; ++i)
        orig_maps[i].n = 0;
    if (file)
        first = orig_maps[file - 1].first + orig_maps[file - 1].n;

    errno = 0;
    h = esx_f_open(orig_files[file].name, ESX_MODE_R | ESX_MODE_OPEN_EXIST);
    if (errno)
        return RESULT(errno == ESX_ENOENT ? SPO_MISSING : SPO_READ);
    map->progress = 0;
    r = sp_file_map_load(map, h, orig_map_pages, 1, first);
    /* The reads use card addresses, not the handle. */
    esx_f_close(h);
    /* An empty file has nothing to map. */
    if (r)
        return RESULT(r == SP_FILE_MAP_END ? SPO_SIZE : SPO_READ);
    if (orig_files[file].size && map->size != orig_files[file].size) {
        map->n = 0;
        return RESULT(SPO_SIZE);
    }
    return RESULT(SPO_OK);
}

#ifdef CFG_SNAPSHOTS
/* orig_read from the pages of a .z80. The source is at 0x4000 (MMU2) and the
 * result at 0xE000 (MMU7). */
static uint8_t snapshot_read(const orig_read_t *q)
{
    const orig_file_t *f = &orig_files[q->file];
    uint8_t old2 = sp_mmu_slot_get(2), old7 = sp_mmu_slot_get(7);
    uint32_t pos = q->pos, size = (uint32_t)f->pages << 13;
    uint16_t left = q->len, to = q->off & 8191, from, n;
    uint8_t page = q->page + (uint8_t)(q->off >> 13), src;

    if (pos > size || left > size - pos)
        return SPO_READ;
    src = f->page + (uint8_t)(pos >> 13);
    from = (uint16_t)pos & 8191;
    while (left) {
        n = 8192 - (from > to ? from : to);
        if (n > left)
            n = left;
        sp_mmu_slot_map(2, src);
        sp_mmu_slot_map(7, page);
        memcpy(SP_PTR(0xE000 + to), SP_PTR(0x4000 + from), n);
        left -= n;
        from += n;
        to += n;
        if (from == 8192) {
            from = 0;
            ++src;
        }
        if (to == 8192) {
            to = 0;
            ++page;
        }
    }
    sp_mmu_slot_map(2, old2);
    sp_mmu_slot_map(7, old7);
    return SPO_OK;
}
#endif

void *orig_read(void *req)
{
    const orig_read_t *q = req;
    const sp_file_map_t *map = &orig_maps[q->file];
    uint32_t pos = q->pos;
    uint16_t left = q->len, off = q->off, n;
    uint8_t page = q->page;

#if defined(CFG_SNAPSHOTS) && defined(CFG_OPTIONAL)
    if (!map->size)
        return RESULT(SPO_READ);
#endif
#ifdef CFG_SNAPSHOTS
    if (orig_files[q->file].page)
        return RESULT(snapshot_read(q));
#endif
    page += (uint8_t)(off >> 13);
    off &= 8191;
    while (left) {
        n = 8192 - off;
        if (n > left)
            n = left;
        if (sp_file_map_read_page(map, pos, page, off, n))
            return RESULT(SPO_READ);
        pos += n;
        left -= n;
        off = 0;
        ++page;
    }
    return RESULT(SPO_OK);
}
