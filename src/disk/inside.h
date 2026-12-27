/* Inside page disk. */
#ifndef INSIDE_H
#define INSIDE_H

#include <stdint.h>
#include "file/file.h"
#include "spooge.h"

#define RESULT(r)       ((void *)(uint16_t)(r))

/* src/disk/far.c, in main memory */
extern const uint8_t orig_map_pages[1];
extern const uint8_t nex_map_pages[1];

/* 512 bytes for one call at a time: a palette. */
extern uint8_t disk_buf[512];

/* Is there data after the program in the NEX file? */
extern uint8_t nex_data;

/* The masks of a GROUP_* into its picture pages, then the original over them.
 * src_page is where the original's data starts. */
uint8_t pictures_load(uint8_t group, uint8_t src_page);

/* One picture, in place over its mask. */
void imp_picture(const pic_t *pic, uint8_t src_page);

/* 6912 bytes of Spectrum screen in the Spectrum's colours, to Layer 2. Each
 * pixel is its colour, RRRGGGBB. */
void imp_screen(uint8_t src_page, uint8_t dst_page);

#endif
