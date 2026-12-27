/* Main memory: the interrupt, the sound, the keys, and what the rules need. */
#include <stdint.h>
#include <arch/zxn.h>
#include <intrinsic.h>
#include <z80.h>

#include "irq/irq.h"
#include "copper/copper.h"
#include "sprite/sprite.h"
#include "input/input.h"
#include "game/game.h"

volatile uint8_t ticks;
uint8_t hz60;
uint8_t sprite_bytes[SPRITES_MAX * 4];
volatile uint8_t sprite_n, sprites_ready;

static uint8_t vectors[64];

/* ---- the original's bytes ---- */

uint8_t orig8(uint16_t a)
{
    a -= ORIG_FIRST;
    ZXN_WRITE_MMU3(PAGE_ORIG + (uint8_t)(a >> 13));
    return *SP_PTR(WIN_FROM + (a & 0x1FFF));
}

void random_step(void) { sp_far16((sp_far16_fn_t)random_next, SP_BANK16(BANK_RULES)); }

/* ---- keys ---- */

uint8_t row_read(uint8_t high) { return (uint8_t)~z80_inp((uint16_t)high << 8 | 0xFE) & 0x1F; }

/* The bits are those of a Kempston joystick, as the original has them. */
uint8_t control_read(uint8_t control)
{
    uint8_t k = 0, a, b;

    switch (control) {
    case 0:                             /* keyboard: every second key of two rows */
        a = row_read(0xFD);
        b = row_read(0xBF);
        if (a & 0x0A || b & 0x15)
            k |= KEY_RIGHT;
        if (a & 0x15 || b & 0x0A)
            k |= KEY_LEFT;
        if (row_read(0x5A))
            k |= KEY_FIRE;
        return k;
    case 1:
        return sp_joy1_read() & 0x1F;
    case 2:                             /* cursor: 5 6 7 8, 0 */
        a = row_read(0xEF);
        k = 0xE0 | (a & 8) | (a >> 2 & 1) | (a >> 2 & 4) | (a << 4 & 16);
        return k | (row_read(0xF7) >> 3 & 2);
    }
    a = row_read(0xEF);                 /* Interface II: 6 7 8 9 0 */
    return (a << 4 & 16) | (a << 2 & 8) | (a & 4) | (a >> 3 & 2) | (a >> 3 & 1);
}

uint8_t keys_read(uint8_t player)
{
    uint8_t k = 0;

    if (mode != DOUBLE_PLAY || now.control || other.control)
        return control_read(player ? other.control : now.control);
    /* Two players at one keyboard: each has a half of it. */
    if (!player) {
        if (row_read(0xFD) & 0x0A)
            k |= KEY_RIGHT;
        if (row_read(0xFD) & 0x05)
            k |= KEY_LEFT;
        if (row_read(0xFA))
            k |= KEY_FIRE;
        return k;
    }
    if (row_read(0xBF) & 0x05)
        k |= KEY_RIGHT;
    if (row_read(0xBF) & 0x0A)
        k |= KEY_LEFT;
    if (row_read(0x5F))
        k |= KEY_FIRE;
    return k;
}

/* ---- sound ----
 *
 * The original switches its speaker on and off for exact times. Here those
 * times add up to levels, one for each video line, and the copper writes one to
 * the DAC at each line. wave is a ring: the rules write at wave_in, the
 * interrupt reads at wave_out.
 */
#define LINE_T     224                  /* T-states of the original in a line */
#define LINES      312                  /* of the copper's list */
#define REST       0x40
#define WAVE       1024

uint8_t wave[WAVE];
volatile uint16_t wave_in, wave_out;
static uint8_t line_left = LINE_T, line_on;
static uint16_t frame_lines;
static uint8_t quiet;

static void line_put(void)
{
    uint16_t next = (wave_in + 1) & (WAVE - 1);

    if (next != wave_out) {
        wave[wave_in] = REST + (line_on >> 1);
        wave_in = next;
    }
    line_left = LINE_T;
    line_on = 0;
}

static void level(uint8_t on, uint16_t t)
{
    while (t >= line_left) {
        if (on)
            line_on += line_left;
        t -= line_left;
        line_put();
    }
    line_left -= (uint8_t)t;
    if (on)
        line_on += (uint8_t)t;
}

static uint16_t loop_t(uint8_t n) { return n ? (uint16_t)n * 13 : 256 * 13; }

void wave_end(void)
{
    if (line_left != LINE_T)
        line_put();
}

void wave_stop(void)
{
    intrinsic_di();
    wave_in = wave_out = 0;
    intrinsic_ei();
    line_left = LINE_T;
    line_on = 0;
}

void wave_room(void)
{
    while (((wave_in - wave_out) & (WAVE - 1)) >= WAVE / 2)
        tick_wait();
}

void wave_drain(void)
{
    while (wave_in != wave_out)
        tick_wait();
}

static void cycle(uint16_t high, uint16_t low)
{
    level(1, high);
    level(0, low);
    sound_time += (high + low) >> 8;
}

void beep(uint8_t cycles, uint8_t half)
{
    uint16_t t = loop_t(half);

    for (; cycles; --cycles)
        cycle(t + 14, t + 64);
}

void sweep(uint8_t cycles, uint8_t half)
{
    for (; cycles; --cycles, half -= 8)
        beep(1, half);
}

void noise(uint8_t c, uint8_t e)
{
    uint8_t a;

    for (; c; --c) {
        a = (uint8_t)(c ^ e) << 1;
        cycle(loop_t((a & 12) + 8) + 10, loop_t(a & 15) + 109);
    }
}

void noise_beep(uint8_t n, uint8_t e)
{
    noise(n, e);
    wave_end();
}

void rise_beep(uint8_t n, uint8_t high, uint8_t low)
{
    for (; n; --n)
        cycle(loop_t(high++) + 10, loop_t(low++) + 72);
    wave_end();
}

void fall_beep(uint8_t n, uint8_t high, uint8_t low)
{
    for (; n; --n)
        cycle(loop_t(high++) + 10, loop_t(low--) + 72);
    wave_end();
}

void magnet_beep(void) { rise_beep(0x18, 0x18, 0x40); }

/* Writes n samples from `from` to the copper's list, from the low byte of the
 * address in its memory. A sample is the low byte of a MOVE, 4 bytes from the
 * next one. When send_still is not 0, all of them are the first. */
static const uint8_t *send_from;
static uint8_t send_n, send_at, send_still;
static const uint8_t rest = REST;

static void samples_send(void) __naked __preserves_regs(d,e,iyl,iyh)
{
__asm
    ld a,(_send_still)
    or a,a
    ld a,0x23                   ; inc hl
    jr z,samples_step
    xor a,a                     ; nop
samples_step:
    ld (samples_inc),a
    ld hl,(_send_from)
    ld a,(_send_n)
    ld b,a
    ld a,(_send_at)
    ld c,a
samples_loop:
    ld a,c
    nextreg 0x61,a
    add a,4
    ld c,a
    ld a,(hl)
samples_inc:
    inc hl
    nextreg 0x60,a
    djnz samples_loop
    ret
__endasm;
}
/* The same in C:
static void samples_send(void)
{
    const uint8_t *p = send_from;
    uint8_t n = send_n, at = send_at;

    do {
        ZXN_NEXTREGA(REG_COPPER_CONTROL_L, at);
        ZXN_NEXTREGA(REG_COPPER_DATA, *p);
        at += 4;
        if (!send_still)
            ++p;
    } while (--n);
}
 */

/* A frame of samples, from the line that the beam comes to next. */
static void wave_frame(void)
{
    uint16_t have = (wave_in - wave_out) & (WAVE - 1), todo = frame_lines, line, n;

    if (!have) {
        if (quiet)
            return;
        quiet = 1;
    } else
        quiet = 0;
    line = ((uint16_t)(ZXN_READ_REG(REG_ACTIVE_VIDEO_LINE_H) & 1) << 8 | ZXN_READ_REG(REG_ACTIVE_VIDEO_LINE_L)) + 3;
    if (line >= frame_lines)
        line -= frame_lines;
    while (todo) {
        n = 64 - (line & 63);           /* to the end of 256 bytes */
        if (n > frame_lines - line)
            n = frame_lines - line;
        if (n > todo)
            n = todo;
        if (have) {
            if (n > have)
                n = have;
            if (n > WAVE - wave_out)
                n = WAVE - wave_out;
            send_still = 0;
            send_from = wave + wave_out;
            wave_out = (wave_out + n) & (WAVE - 1);
            have -= n;
        } else {
            send_still = 1;
            send_from = &rest;
        }
        ZXN_NEXTREGA(REG_COPPER_CONTROL_H, 0xC0 | (uint8_t)(line >> 6));
        send_at = (uint8_t)(line << 2) + 3;
        send_n = (uint8_t)n;
        samples_send();
        todo -= n;
        line += n;
        if (line == frame_lines)
            line = 0;
    }
}

/* ---- the frame interrupt ---- */

static void sprites_send(void) __naked __preserves_regs(iyl,iyh)
{
__asm
    ld bc,0x303B
    xor a,a
    out (c),a
    ld a,(_sprite_n)
    add a,a
    add a,a
    ret z
    ld hl,_sprite_bytes
    ld b,a
    ld c,0x57
    otir
    ret
__endasm;
}
/* The same in C:
static void sprites_send(void)
{
    uint8_t n = sprite_n * 4;
    const uint8_t *p = sprite_bytes;

    IO_SPRITE_SLOT = 0;
    for (; n; --n)
        IO_SPRITE_ATTRIBUTE = *p++;
}
 */

static void frame(void)
{
    if (sprites_ready) {
        sprites_send();
        sprites_ready = 0;
    }
    wave_frame();
    ++ticks;
}

void tick_wait(void)
{
    uint8_t t = ticks;

    while (t == ticks)
        intrinsic_halt();
}

void frames_wait(uint8_t n)
{
    uint8_t sixth = 5;

    for (; n; --n) {
        tick_wait();
        if (hz60 && !--sixth) {
            sixth = 5;
            tick_wait();
        }
    }
}

void sprites_hide(void)
{
    uint8_t n;

    for (n = 0; n != SPRITES_MAX * 4; ++n)
        sprite_bytes[n] = 0;
    sprite_n = SPRITES_MAX;
    sprites_ready = 1;
    tick_wait();
}

/* A line of the copper's list: wait, then write the DAC. */
static uint16_t line_code[2];

void sys_start(void)
{
    uint16_t n;
    uint8_t *table = vectors + (0x20 - ((uint8_t)(uint16_t)vectors & 0x1F));

    hz60 = sp_video_is_60hz();
    frame_lines = hz60 ? 262 : LINES;
    ZXN_WRITE_REG(REG_PERIPHERAL_3, ZXN_READ_REG(REG_PERIPHERAL_3) | 0x08);     /* the DACs on */
    sp_copper_mode(SP_COPPER_STOP);
    line_code[1] = SP_COPPER_MOVE(0x2D, REST);
    for (n = 0; n != LINES; ++n) {
        line_code[0] = SP_COPPER_WAIT(n, 0);
        sp_copper_load(n * 2, line_code, 2);
    }
    line_code[0] = SP_COPPER_HALT;
    sp_copper_load(LINES * 2, line_code, 1);
    sp_copper_mode(SP_COPPER_FRAME);
    sp_spr_transparency_set(PIC_TRANSPARENT);
    sp_spr_clip_set(0, 255, 0, 191);
    /* The sprite with the lowest number is on top. */
    sp_spr_layers_set(RSLS_SPRITES_VISIBLE | RSLS_LAYER_PRIORITY_SLU | 0x40);
    sp_irq_im2_on(table, frame);
}
