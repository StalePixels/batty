/* Inside page boot. */
#ifndef BOOT_H
#define BOOT_H

#include <stdint.h>

/* A result of fetch: the file came onto the card during the download. */
#define SPO_THERE     14

#define UI_PLAIN      0
#define UI_CREDITS    1         /* with the rows at the bottom */

void ui_init(void);
/* The status, and the file that it is about. */
void ui_status(const char *s, const char *name, uint8_t credits);
void ui_bar_start(uint32_t total);      /* bytes in the whole file */
void ui_bar_at(uint32_t done);          /* good bytes, from the start; it can go back */
/* Shows an SPO_* result, about the file `name`, or 0 for no file. Returns when
 * the user tries again. */
void ui_error(uint8_t error, const char *name);
void ui_off(void);

/* Downloads file n of orig_files. Returns SPO_OK, SPO_THERE, or the reason
 * that there is no new file. For an optional file, SPO_MODULE is also the
 * result with no WiFi network. */
uint8_t fetch(uint8_t n);

/* Compares the CRC32 of the file called `name` with the one of file n. Returns
 * SPO_OK, SPO_CRC or SPO_READ. */
uint8_t crc_check(uint8_t n, const char *name, uint32_t size);

#ifdef CFG_SNAPSHOTS
/* Unpacks file n, an open .z80, into its pages. Returns SPO_OK, SPO_SNAPSHOT or
 * SPO_READ. */
uint8_t snapshot_unpack(uint8_t n);
#endif

#endif
