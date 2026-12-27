/* The part of the disk page's interface that is in main memory. */
#include <stdint.h>
#include <string.h>

#include "mem/mem.h"
#include "spooge.h"
#include "disk/inside.h"

const orig_file_t orig_files[CFG_FILES] = { CFG_FILE_ROWS };

/* The card address maps, which sp_file_map_load needs in main memory. */
sp_file_map_t orig_maps[CFG_FILES];
const uint8_t orig_map_pages[1] = { SPO_PAGE_FILEMAP };
const uint8_t nex_map_pages[1] = { SPO_PAGE_NEXMAP };

uint8_t load_group(uint8_t group)
{
    return (uint8_t)(uint16_t)sp_far8_ptr(group_load, (void *)(uint16_t)group, SPO_PAGE_DISK);
}

uint8_t load_palette(uint8_t set, uint8_t select)
{
    return (uint8_t)(uint16_t)sp_far8_ptr(palette_load, (void *)(((uint16_t)select << 8) | set), SPO_PAGE_DISK);
}

void pic_get(uint16_t n, pic_t *out)
{
    uint8_t old = sp_mmu_slot_get(7);

    sp_mmu_slot_map(7, SPO_PAGE_PICS);
    memcpy(out, SP_PTR(0xE000) + n * sizeof(pic_t), sizeof(pic_t));
    sp_mmu_slot_map(7, old);
}
