/* The download of an original file, with the NBN protocol, as .nbnget does it.
 *
 * The client sends GET and the path. The server answers with a header: the
 * version, the size (4 bytes), the number of whole blocks (4), the bytes
 * after them (2) and the file name, which ends with a 0. Then "!" asks for
 * the next block and "<" for the same one again. A checksum byte, the sum of
 * the block's bytes, follows each block. The last block has the rest of the
 * file, which can be no bytes.
 */
#include "spooge.h"

#ifdef CFG_DOWNLOADS

#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>
#include <arch/zxn/esxdos.h>
#include <z80.h>

#include "mem/mem.h"
#include "zxn/zxn.h"
#include "uart/uart.h"
#include "esp/esp.h"
#include "text/text.h"
#include "boot/boot.h"

#define NBN_VERSION  2
#define BLOCK        4096
#define CHUNK        512        /* the bar moves once for each chunk */
#define TRIES        4          /* the server ends the session after them */

/* Timeouts in video frames. */
#define T_COMMAND    50
#define T_CONNECT    1000
#define T_DATA       250

static uint8_t header[10];

/* How long a command waits for its answer. The module answers in less than 40 ms, so
 * the wait is short for an optional file: a Next with no module has it at every start. */
#ifdef CFG_OPTIONAL
#define T_SHORT      12
static uint8_t answer;
#else
#define answer       T_COMMAND
#endif

static uint8_t module_ready(void)
{
    /* UART 0 is the ESP. */
    z80_outp(SP_IO_UART_SELECT, 0x00);
    sp_uart_baud_set(115200UL);
    if (sp_esp_alive(answer) != SP_ESP_OK) {
        /* An earlier program can leave the module sending everything to a
         * link that is still open. */
        sp_esp_close(answer);
        if (sp_esp_alive(answer) != SP_ESP_OK)
            return 0;
    }
    /* ERROR means there was no link to close. */
    sp_esp_at_send("+CIPCLOSE");
    sp_esp_at_wait_ok(answer);
    sp_esp_at_send("+CIPMUX=0");
    return sp_esp_at_wait_ok(answer) == SP_ESP_OK;
}

#ifdef CFG_OPTIONAL
/* Is the module on a WiFi network? Only then does the answer have a line
 * "+CWJAP:" before its last line, which is OK or ERROR. */
static uint8_t wifi_joined(void)
{
    uint8_t joined = 0, last = 0;
    int c;

    sp_esp_at_send("+CWJAP?");
    while ((c = sp_uart_getc(answer)) >= 0) {
        if (c == '\r')
            continue;
        if (c == ':' && last == 'P')
            joined = 1;
        if (c == '\n' && (last == 'K' || last == 'R'))
            break;
        last = (uint8_t)c;
    }
    return joined;
}
#endif

static uint8_t card_error(void)
{
    return errno == ESX_ENOSPC ? SPO_FULL : SPO_WRITE;
}

/* Reads n bytes and their checksum into the block buffer, and asks for the
 * block again when it is short or wrong. pos is where the block starts in the
 * file, for the bar. */
static uint8_t block_get(uint32_t pos, uint16_t n)
{
    uint8_t *buf = SP_PTR(SPO_BLOCK_BUF);
    uint16_t got, want, r;
    uint8_t tries, last;
    int sum;

    last = SPO_LOST;
    sp_uart_write("!\r\n", 3);
    for (tries = TRIES; tries; --tries) {
        if (tries != TRIES) {
            ui_bar_at(pos);
            sp_uart_drain();
            sp_uart_write("<\r\n", 3);
        }
        got = 0;
        while (got != n) {
            want = n - got;
            if (want > CHUNK)
                want = CHUNK;
            r = sp_uart_read(buf + got, want, T_DATA);
            got += r;
            if (r != want)
                break;
            ui_bar_at(pos + got);
        }
        if (got == n) {
            sum = sp_uart_getc(T_DATA);
            if (sum >= 0) {
                if ((uint8_t)sum == sp_sum8(buf, n))
                    return SPO_OK;
                last = SPO_DAMAGED;
                continue;
            }
        }
        /* Not a byte: the link is gone, and a new try waits for nothing. */
        if (!got)
            return SPO_LOST;
        last = SPO_LOST;
    }
    return last;
}

/* With the link open: GET, the header, and every block into the TMP file. The
 * size goes to *size. */
static uint8_t transfer(uint8_t f, uint32_t *size)
{
    const char *path = orig_files[f].path;
    uint32_t pos;
    uint16_t blocks, rest, n;
    uint8_t file, r;
    int c;

    sp_uart_write("GET ", 4);
    sp_uart_write(path, strlen(path));
    sp_uart_write("\n", 1);
    c = sp_uart_getc(T_CONNECT);
    if (c < 0)
        return SPO_LOST;
    if (c != NBN_VERSION)               /* or the text of an error */
        return SPO_REFUSED;
    if (sp_uart_read(header, sizeof(header), T_DATA) != sizeof(header))
        return SPO_LOST;
    do {
        c = sp_uart_getc(T_DATA);
        if (c < 0)
            return SPO_LOST;
    } while (c);

    *size = *(uint32_t *)header;
    blocks = *(uint16_t *)(header + 4);
    rest = *(uint16_t *)(header + 8);
    if (header[6] || header[7] || rest >= BLOCK || !*size ||
        *size != ((uint32_t)blocks << 12) + rest)
        return SPO_REFUSED;
    if (orig_files[f].size && *size != orig_files[f].size)
        return SPO_SIZE;

    errno = 0;
    file = esx_f_open(orig_files[f].tmp, ESX_MODE_W | ESX_MODE_OPEN_CREAT_TRUNC);
    if (errno)
        return card_error();

    ui_status("Downloading", orig_files[f].name, UI_CREDITS);
    ui_bar_start(*size);
    pos = 0;
    do {
        n = *size - pos >= BLOCK ? BLOCK : rest;
        r = block_get(pos, n);
        if (r != SPO_OK)
            break;
        errno = 0;
        if (n && (esx_f_write(file, SP_PTR(SPO_BLOCK_BUF), n) != n || errno)) {
            r = card_error();
            break;
        }
        pos += n;
    } while (n == BLOCK);
    if (r == SPO_OK)
        sp_uart_write("!\r\n", 3);
    errno = 0;
    esx_f_close(file);
    if (r == SPO_OK && errno)
        r = card_error();
    return r;
}

/* The TMP file gets its name. A rename does not replace a file. */
static uint8_t name_give(uint8_t n)
{
    uint8_t h, r;

    errno = 0;
    esx_f_rename(orig_files[n].tmp, orig_files[n].name);
    if (!errno)
        return SPO_OK;
    r = card_error();
    errno = 0;
    h = esx_f_open(orig_files[n].name, ESX_MODE_R | ESX_MODE_OPEN_EXIST);
    if (errno)
        return r;
    esx_f_close(h);
    return SPO_THERE;
}

uint8_t fetch(uint8_t n)
{
    uint32_t size = 0;
    uint8_t r;

#ifdef CFG_OPTIONAL
    answer = orig_files[n].optional ? T_SHORT : T_COMMAND;
#endif
    ui_status("Connecting", orig_files[n].name, UI_CREDITS);
    if (!module_ready())
        return SPO_MODULE;
#ifdef CFG_OPTIONAL
    if (orig_files[n].optional && !wifi_joined())
        return SPO_MODULE;
#endif
    if (sp_esp_tcp_open(CFG_HOST, CFG_PORT, T_CONNECT) != SP_ESP_OK)
        return SPO_CONNECT;
    r = SPO_CONNECT;
    if (sp_esp_passthrough_start(T_DATA) == SP_ESP_OK)
        r = transfer(n, &size);
    sp_esp_close(T_COMMAND);

    if (r == SPO_OK && orig_files[n].has_crc)
        r = crc_check(n, orig_files[n].tmp, size);
    if (r == SPO_OK)
        r = name_give(n);
    if (r != SPO_OK)
        esx_f_unlink(orig_files[n].tmp);
    return r;
}

#endif
