/* A 48K Spectrum for tests on your computer: it runs the original's own code, so
 * that a test can compare its state with the state of your rules.
 *
 * Include it in one C file, and write port_in and port_out there. Load the
 * original to mem, set pc and sp, and call step() for each instruction:
 *
 *     while (pc != 0x8F20)
 *         step();
 *
 * mem below 0x4000 is ROM: the program cannot write it, and it is empty until you
 * load one. now counts T-states, with the time that the ULA takes from code and
 * data at 0x4000 to 0x7FFF. It does not add what the ULA takes from a port or
 * from a cycle that has no memory access. With fast set, there is no such time,
 * and LDIR and LDDR are one step: use it when only the state matters.
 *
 * interrupt() is the frame interrupt: call it when `now` passes a multiple of
 * FRAME_T. HALT sets halted and the step ends; call interrupt() to go on.
 *
 * All instructions are here, with those that have no official name. Bits 3 and 5
 * of F are right but for BIT n,(HL) and the block instructions. */
#ifndef Z80_H
#define Z80_H

#include <stdint.h>
#include <string.h>

/* A test does not use all of it. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

static uint8_t mem[65536];
static uint8_t r8[8];                   /* B C D E H L F A, F in the place of (HL) */
static uint8_t alt[8];
static uint16_t pc, sp, ix, iy;
static uint8_t reg_i, reg_r, reg_im, iff1, iff2, halted;
static uint64_t now;                    /* T-states */
static uint8_t after_ei;                /* no interrupt comes right after EI */
static int fast;                        /* no contention, and block copies in one go: the times are wrong */

static uint8_t port_in(uint16_t port);
static void port_out(uint16_t port, uint8_t v);

enum { B, C, D, E, H, L, F, A };
enum { FC = 1, FN = 2, FP = 4, FH = 16, FZ = 64, FS = 128, FXY = 40 };

#define PAIR(a) (uint16_t)(r8[a] << 8 | r8[(a) + 1])
#define FRAME_T 69888

static void contend(uint16_t a)
{
    static const uint8_t wait[8] = { 6, 5, 4, 3, 2, 1, 0, 0 };
    uint32_t t;

    if (fast || (a & 0xC000) != 0x4000)
        return;
    t = (uint32_t)(now % FRAME_T);
    if (t < 14335 || t >= 14335 + 192 * 224)
        return;
    t -= 14335;
    if (t % 224 < 128)
        now += wait[t % 224 & 7];
}

static uint8_t rd(uint16_t a) { uint8_t v; contend(a); v = mem[a]; now += 3; return v; }
static void wr(uint16_t a, uint8_t v) { contend(a); if (a >= 0x4000) mem[a] = v; now += 3; }
static uint8_t op_fetch(void) { uint8_t v; contend(pc); v = mem[pc++]; now += 4; reg_r = (reg_r & 128) | ((reg_r + 1) & 127); return v; }
static uint8_t imm(void) { return rd(pc++); }
static uint16_t imm16(void) { uint8_t l = imm(); return (uint16_t)(l | imm() << 8); }
static uint16_t rd16(uint16_t a) { uint8_t l = rd(a); return (uint16_t)(l | rd(a + 1) << 8); }
static void wr16(uint16_t a, uint16_t v) { wr(a, (uint8_t)v); wr(a + 1, v >> 8); }
static void push(uint16_t v) { wr(--sp, v >> 8); wr(--sp, (uint8_t)v); }
static uint16_t pop(void) { uint16_t v = rd16(sp); sp += 2; return v; }
static void pair_set(int a, uint16_t v) { r8[a] = v >> 8; r8[a + 1] = (uint8_t)v; }

static uint8_t parity(uint8_t v) { v ^= v >> 4; v ^= v >> 2; v ^= v >> 1; return v & 1 ? 0 : FP; }
static uint8_t szxy(uint8_t v) { return (v & (FS | FXY)) | (v ? 0 : FZ); }

static void alu(int y, uint8_t v)
{
    uint8_t a = r8[A], c = r8[F] & FC;
    int n;

    switch (y) {
    case 0: case 1:
        n = a + v + (y ? c : 0);
        r8[F] = szxy((uint8_t)n) | (n >> 8) | ((a ^ v ^ n) & FH) | ((~(a ^ v) & (a ^ n) & 128) >> 5);
        r8[A] = (uint8_t)n;
        break;
    case 2: case 3: case 7:
        n = a - v - (y == 3 ? c : 0);
        r8[F] = szxy((uint8_t)n) | ((n >> 8) & 1) | FN | ((a ^ v ^ n) & FH) | (((a ^ v) & (a ^ n) & 128) >> 5);
        if (y == 7)
            r8[F] = (uint8_t)((r8[F] & ~FXY) | (v & FXY));
        else
            r8[A] = (uint8_t)n;
        break;
    case 4: r8[A] = a & v; r8[F] = szxy(r8[A]) | parity(r8[A]) | FH; break;
    case 5: r8[A] = a ^ v; r8[F] = szxy(r8[A]) | parity(r8[A]); break;
    default: r8[A] = a | v; r8[F] = szxy(r8[A]) | parity(r8[A]);
    }
}

static uint8_t incdec(uint8_t v, int down)
{
    uint8_t n = down ? v - 1 : v + 1;

    r8[F] = (r8[F] & FC) | szxy(n) | (down ? FN : 0) | (down ? ((v & 15) ? 0 : FH) : ((n & 15) ? 0 : FH))
        | (v == (down ? 0x80 : 0x7F) ? FP : 0);
    return n;
}

static uint8_t rotate(int y, uint8_t v)
{
    uint8_t c = r8[F] & FC, out = y & 1 ? v & 1 : v >> 7, n;

    switch (y) {
    case 0: n = v << 1 | out; break;
    case 1: n = v >> 1 | out << 7; break;
    case 2: n = v << 1 | c; break;
    case 3: n = v >> 1 | c << 7; break;
    case 4: n = v << 1; break;
    case 5: n = v >> 1 | (v & 128); break;
    case 6: n = v << 1 | 1; break;
    default: n = v >> 1;
    }
    r8[F] = szxy(n) | parity(n) | out;
    return n;
}

static int cond(int y)
{
    static const uint8_t bit[4] = { FZ, FC, FP, FS };
    return ((r8[F] & bit[y >> 1]) != 0) == (y & 1);
}

static void block(int y, int z)
{
    int step = y & 1 ? -1 : 1;
    uint16_t hl = PAIR(H), de = PAIR(D), bc = PAIR(B);
    uint8_t v;
    int n, again;

    if (fast && z == 0 && y >= 6) {
        do {
            if (de >= 0x4000)
                mem[de] = mem[hl];
            hl += step;
            de += step;
            now += 21;
        } while (--bc);
        pair_set(H, hl);
        pair_set(D, de);
        pair_set(B, 0);
        r8[F] &= FS | FZ | FC;
        return;
    }
    if (z == 0) {                       /* LDI, LDD, LDIR, LDDR */
        v = rd(hl);
        wr(de, v);
        now += 2;
        pair_set(D, de + step);
        pair_set(B, --bc);
        r8[F] = (r8[F] & (FS | FZ | FC)) | (bc ? FP : 0);
        again = bc != 0;
    } else if (z == 1) {                /* CPI, CPD, CPIR, CPDR */
        v = rd(hl);
        n = r8[A] - v;
        now += 5;
        pair_set(B, --bc);
        r8[F] = (r8[F] & FC) | FN | ((uint8_t)n ? n & FS : FZ) | ((r8[A] ^ v ^ n) & FH) | (bc ? FP : 0);
        again = bc && (uint8_t)n;
    } else if (z == 2) {                /* INI, IND, INIR, INDR */
        now += 1;
        v = port_in(bc);
        now += 4;
        wr(hl, v);
        --r8[B];
        n = v + (uint8_t)(r8[C] + step);
        r8[F] = szxy(r8[B]) | (v & 128 ? FN : 0) | (n > 255 ? FH | FC : 0) | parity((uint8_t)((n & 7) ^ r8[B]));
        again = r8[B] != 0;
    } else {                            /* OUTI, OUTD, OTIR, OTDR */
        now += 1;
        v = rd(hl);
        --r8[B];
        port_out(PAIR(B), v);
        now += 4;
        n = v + (uint8_t)(hl + step);
        r8[F] = szxy(r8[B]) | (v & 128 ? FN : 0) | (n > 255 ? FH | FC : 0) | parity((uint8_t)((n & 7) ^ r8[B]));
        again = r8[B] != 0;
    }
    if (y >= 6 && again) {
        pc -= 2;
        now += 5;
    }
    pair_set(H, hl + step);
}

static void step(void)
{
    uint16_t *xy = 0, v, addr = 0;
    uint8_t op, t;
    int x, y, z, p, n;

    after_ei = 0;
    op = op_fetch();

    while (op == 0xDD || op == 0xFD) {
        xy = op == 0xDD ? &ix : &iy;
        op = op_fetch();
    }
    x = op >> 6; y = op >> 3 & 7; z = op & 7; p = y >> 1;
#define HLX() (xy ? *xy : PAIR(H))
#define HLX_SET(v) do { if (xy) *xy = (v); else pair_set(H, (v)); } while (0)
#define ADDR() (xy ? (addr = (uint16_t)(*xy + (int8_t)imm()), now += 5, addr) : (addr = PAIR(H)))
#define GET(n) ((n) == 6 ? rd(ADDR()) : (n) == 7 ? r8[A] : xy && ((n) == 4 || (n) == 5) ? (uint8_t)((n) == 4 ? *xy >> 8 : *xy) : r8[n])
#define PUT(n, v) do { uint8_t v_ = (v); if ((n) == 7) r8[A] = v_; \
        else if (xy && (n) == 4) *xy = (*xy & 255) | v_ << 8; else if (xy && (n) == 5) *xy = (*xy & 0xFF00) | v_; \
        else r8[n] = v_; } while (0)
    if (op == 0xCB) {
        if (xy) { ADDR(); op = imm(); now -= 3; } else op = op_fetch();
        x = op >> 6; y = op >> 3 & 7; z = op & 7;
        if (xy || z == 6) { if (!xy) addr = PAIR(H); t = rd(addr); now += 1; } else t = z == 7 ? r8[A] : r8[z];
        if (x == 1) {
            r8[F] = (r8[F] & FC) | FH | (t & 1 << y ? (y == 7 ? FS : 0) : FZ | FP) | (t & FXY);
            return;
        }
        t = x == 0 ? rotate(y, t) : x == 2 ? t & ~(1 << y) : t | 1 << y;
        if (xy || z == 6) wr(addr, t);
        if (z == 7) r8[A] = t; else if (z != 6) r8[z] = t;     /* with IX or IY, a copy too */
        return;
    }
    if (op == 0xED) {
        op = op_fetch();
        x = op >> 6; y = op >> 3 & 7; z = op & 7; p = y >> 1;
        if (x == 2 && z < 4 && y >= 4) { block(y, z); return; }
        if (x != 1)                     /* it does nothing */
            return;
        switch (z) {
        case 0:
            t = port_in(PAIR(B)); now += 4;
            if (y != 6) { if (y == 7) r8[A] = t; else r8[y] = t; }
            r8[F] = (r8[F] & FC) | szxy(t) | parity(t);
            break;
        case 1: port_out(PAIR(B), y == 6 ? 0 : y == 7 ? r8[A] : r8[y]); now += 4; break;
        case 2: {
            uint16_t hl = PAIR(H);
            v = p == 3 ? sp : PAIR(p * 2);
            now += 7;
            n = y & 1 ? hl + v + (r8[F] & FC) : hl - v - (r8[F] & FC);
            r8[F] = ((n >> 8) & (FS | FXY)) | ((uint16_t)n ? 0 : FZ) | (n & 0x10000 ? FC : 0) | (((hl ^ v ^ n) >> 8) & FH)
                | (y & 1 ? 0 : FN) | (((y & 1 ? ~(hl ^ v) : hl ^ v) & (hl ^ n) & 0x8000) ? FP : 0);
            pair_set(H, (uint16_t)n);
            break; }
        case 3:
            addr = imm16();
            if (y & 1) { v = rd16(addr); if (p == 3) sp = v; else pair_set(p * 2, v); }
            else wr16(addr, p == 3 ? sp : PAIR(p * 2));
            break;
        case 4: t = r8[A]; r8[A] = 0; alu(2, t); break;
        case 5: pc = pop(); iff1 = iff2; break;
        case 6: reg_im = (y & 3) ? (y & 3) - 1 : 0; break;
        default:
            if (y == 2 || y == 3) {
                r8[A] = y == 2 ? reg_i : reg_r;
                r8[F] = (r8[F] & FC) | szxy(r8[A]) | (iff2 ? FP : 0);
            } else if (y == 0) reg_i = r8[A];
            else if (y == 1) reg_r = r8[A];
            else if (y < 6) {           /* RRD, RLD */
                addr = PAIR(H); t = rd(addr); now += 4;
                if (y == 4) { wr(addr, (uint8_t)(r8[A] << 4 | t >> 4)); r8[A] = (r8[A] & 0xF0) | (t & 15); }
                else if (y == 5) { wr(addr, (uint8_t)(t << 4 | (r8[A] & 15))); r8[A] = (r8[A] & 0xF0) | t >> 4; }
                r8[F] = (r8[F] & FC) | szxy(r8[A]) | parity(r8[A]);
                break;
            } else
                break;
            now += 1;
        }
        return;
    }
    if (x == 1) {
        if (op == 0x76) { halted = 1; return; }
        if (y == 6) { t = z == 7 ? r8[A] : r8[z]; wr(ADDR(), t); }
        else if (z == 6) { t = rd(ADDR()); if (y == 7) r8[A] = t; else r8[y] = t; }
        else PUT(y, GET(z));
        return;
    }
    if (x == 2) { alu(y, GET(z)); return; }
    if (x == 0) {
        switch (z) {
        case 0:
            if (y == 0) break;
            if (y == 1) { t = r8[A]; r8[A] = alt[A]; alt[A] = t; t = r8[F]; r8[F] = alt[F]; alt[F] = t; break; }
            if (y == 2) now += 1;
            t = imm();
            if (y == 2 ? --r8[B] != 0 : y == 3 || cond(y - 4)) { pc += (int8_t)t; now += 5; }
            break;
        case 1:
            if (y & 1) {
                uint16_t hl = HLX();
                v = p == 2 ? hl : p == 3 ? sp : PAIR(p * 2);
                now += 7;
                r8[F] = (r8[F] & (FS | FZ | FP)) | (hl + v > 65535 ? FC : 0) | (((hl ^ v ^ (hl + v)) >> 8) & FH) | (((hl + v) >> 8) & FXY);
                HLX_SET((uint16_t)(hl + v));
            } else {
                v = imm16();
                if (p == 2) HLX_SET(v); else if (p == 3) sp = v; else pair_set(p * 2, v);
            }
            break;
        case 2:
            switch (y) {
            case 0: case 2: wr(PAIR(p * 2), r8[A]); break;
            case 1: case 3: r8[A] = rd(PAIR(p * 2)); break;
            case 4: addr = imm16(); wr16(addr, HLX()); break;
            case 5: addr = imm16(); HLX_SET(rd16(addr)); break;
            case 6: addr = imm16(); wr(addr, r8[A]); break;
            default: addr = imm16(); r8[A] = rd(addr);
            }
            break;
        case 3:
            now += 2;
            v = y & 1 ? 0xFFFF : 1;
            if (p == 2) HLX_SET(HLX() + v); else if (p == 3) sp += v; else pair_set(p * 2, PAIR(p * 2) + v);
            break;
        case 4: case 5:
            if (y == 6) { t = rd(ADDR()); now += 1; wr(addr, incdec(t, z & 1)); }
            else PUT(y, incdec(GET(y), z & 1));
            break;
        case 6:
            if (y == 6 && xy) { ADDR(); now -= 3; wr(addr, imm()); }
            else if (y == 6) { t = imm(); wr(PAIR(H), t); }
            else PUT(y, imm());
            break;
        default:
            t = r8[F];
            if (y < 4) { r8[A] = rotate(y, r8[A]); r8[F] = (t & (FS | FZ | FP)) | (r8[F] & (FC | FXY)); }
            else if (y == 4) {
                uint8_t add = 0, c = t & FC, a = r8[A];
                if ((t & FH) || (a & 15) > 9) add = 6;
                if (c || a > 0x99) { add |= 0x60; c = FC; }
                r8[A] = t & FN ? a - add : a + add;
                r8[F] = szxy(r8[A]) | parity(r8[A]) | c | (t & FN) | ((a ^ r8[A]) & FH);
            } else if (y == 5) { r8[A] = ~r8[A]; r8[F] = (t & (FS | FZ | FP | FC)) | FH | FN | (r8[A] & FXY); }
            else r8[F] = (t & (FS | FZ | FP)) | (y == 6 ? FC : t & FC ? FH : FC) | (r8[A] & FXY);
        }
        return;
    }
    switch (z) {
    case 0: now += 1; if (cond(y)) pc = pop(); break;
    case 1:
        if (!(y & 1)) { v = pop(); if (p == 2) HLX_SET(v); else if (p == 3) { r8[A] = v >> 8; r8[F] = (uint8_t)v; } else pair_set(p * 2, v); }
        else if (p == 0) pc = pop();
        else if (p == 1) for (n = 0; n != 6; ++n) { t = r8[n]; r8[n] = alt[n]; alt[n] = t; }
        else if (p == 2) pc = HLX();
        else { sp = HLX(); now += 2; }
        break;
    case 2: v = imm16(); if (cond(y)) pc = v; break;
    case 3:
        switch (y) {
        case 0: pc = imm16(); break;
        case 2: t = imm(); port_out((uint16_t)(r8[A] << 8 | t), r8[A]); now += 4; break;
        case 3: t = imm(); r8[A] = port_in((uint16_t)(r8[A] << 8 | t)); now += 4; break;
        case 4: v = rd16(sp); now += 1; wr16(sp, HLX()); now += 2; HLX_SET(v); break;
        case 5: v = PAIR(D); pair_set(D, PAIR(H)); pair_set(H, v); break;
        case 6: iff1 = iff2 = 0; break;
        default: iff1 = iff2 = 1; after_ei = 1;
        }
        break;
    case 4: v = imm16(); if (cond(y)) { now += 1; push(pc); pc = v; } break;
    case 5:
        if (y & 1) { v = imm16(); now += 1; push(pc); pc = v; }
        else { now += 1; push(p == 2 ? HLX() : p == 3 ? (uint16_t)(r8[A] << 8 | r8[F]) : PAIR(p * 2)); }
        break;
    case 6: alu(y, imm()); break;
    default: now += 1; push(pc); pc = y * 8;
    }
}

/* The interrupt of a frame. Returns 0 when it does not come: after DI, or right
 * after EI. The bus has 0xFF. */
static int interrupt(void)
{
    if (!iff1 || after_ei)
        return 0;
    iff1 = iff2 = halted = 0;
    reg_r = (reg_r & 128) | ((reg_r + 1) & 127);
    now += 7;
    push(pc);
    pc = reg_im == 2 ? rd16((uint16_t)(reg_i << 8 | 255)) : 0x38;
    return 1;
}

#pragma GCC diagnostic pop

#endif
