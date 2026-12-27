/* Runs src/rules/ on this computer with a list for test/rules/original.lua and
 * the keys of the original's log, and writes the state at each pass at the
 * original's addresses. run.py compares the two.
 *
 * host TAPE LIST LOG PASSES
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rules/rules.h"

static uint8_t tape[65536], image[65536], known[65536], *log_keys;
static long keys_n, keys_at, passes, pass;
static int round_first;
static struct { long pass; int address, value; } pokes[1024];
static int pokes_n;
static long t_all;

uint8_t orig8(uint16_t a) { return tape[(uint16_t)(a - 0x6800) + 6985]; }
uint8_t keys_read(uint8_t player) { (void)player; return keys_at < keys_n ? log_keys[keys_at++] : 0; }
void beep(uint8_t d, uint8_t e) { sound_time += (uint16_t)(d * (e * 26L + 61) >> 8); }
void sweep(uint8_t d, uint8_t e) { for (; d; --d, e -= 8) sound_time += (uint16_t)(((e ? e : 256) * 26L + 80) >> 8); }
void noise(uint8_t c, uint8_t e)
{
    for (; c; --c) {
        uint8_t a = (uint8_t)((c ^ e) << 1), d = a & 15, b = (a & 12) + 8;
        sound_time += (uint16_t)(((b + (d ? d : 256)) * 13L + 120) >> 8);
    }
}
void magnet_beep(void) {}

static int writing;
static void v8(int a, uint8_t *p) { known[a] = 1; if (writing) *p = image[a]; else image[a] = *p; }
static void v16(int a, uint16_t *p)
{
    uint8_t l = (uint8_t)*p, h = *p >> 8;
    v8(a, &l); v8(a + 1, &h);
    *p = (uint16_t)(l | h << 8);
}

/* Every value goes both ways: out for the log, in for a poke. */
static void state(int in)
{
    int i, j;
    writing = in;
    v8(0x5cd9, &balls_n); v8(0x5cdb, &hit);
    v16(0x8d46, &clock_); v16(0x8d48, &random_); v16(0x8d4a, &random_at);
    v8(0x8db7, &magnets_n);
    for (i = 0; i < magnets_n; ++i) {
        v8(0x8db9 + 16 * i, &magnets[i].frame); v8(0x8dba + 16 * i, &magnets[i].x); v8(0x8dbc + 16 * i, &magnets[i].y);
    }
    v8(0x8ed9, &keys); v8(0x9653, &side); v8(0xa160, &gun_side); v8(0xb972, &keys2);
    for (i = 0; i < THINGS; ++i) {
        uint8_t *p = (uint8_t *)&things[i];
        for (j = 0; j < 22; ++j)
            if (j != 10 && j != 11) v8(0x9ad0 + 22 * i + j, p + j);
        /* what the original has left over from an earlier thing here means nothing */
        if (!things[i].type) for (j = 1; j < 22; ++j) known[0x9ad0 + 22 * i + j] = 0;
        if ((things[i].type & T_KIND) == T_SHOT) known[0x9ad0 + 22 * i + 6] = 0;
    }
    for (i = 0; i < 3; ++i) {
        uint8_t m = pulls[i].magnet * 16;
        v8(0xa270 + 4 * i, &pulls[i].wait); v8(0xa271 + 4 * i, &pulls[i].turn); v8(0xa272 + 4 * i, &pulls[i].to); v8(0xa273 + 4 * i, &m);
        pulls[i].magnet = m / 16;
    }
    v16(0xa557, &fall); v8(0xa559, &fall_f); v8(0xa65a, &bounces); v8(0xa66b, &change2); v8(0xa85f, &change);
    v8(0xa899, &life_given); v16(0xa8cf, &lift); v8(0xa8d1, &lift_f); v16(0xaa7b, &home);
    for (i = 0; i < SHINES; ++i) v8(0xb6f4 + 7 * i, &shines[i].stage);
    v8(0xb7e5, &mode); v8(0xb7e6, &player_two);
    for (i = 0; i < 7; ++i) { v8(0xb7e8 + i, (uint8_t *)&now + i); v8(0xb7f0 + i, (uint8_t *)&other + i); }
    for (i = 0; i < SOUNDS; ++i) {
        v8(0xc0b8 + 7 * i, &sounds[i].type); v8(0xc0b9 + 7 * i, &sounds[i].a); v8(0xc0ba + 7 * i, &sounds[i].b);
        if (!sounds[i].type) known[0xc0b9 + 7 * i] = known[0xc0ba + 7 * i] = 0;
        if (sounds[i].type != 5) known[0xc0ba + 7 * i] = 0;
    }
}

void test_pass(void)
{
    static const int ranges[][2] = { { 0x5cd8, 0x5cdd }, { 0x8d46, 0x8d4b }, { 0x8db7, 0x8df7 }, { 0x8e70, 0x8e71 }, { 0x8ed9, 0x8ed9 },
        { 0x9653, 0x9653 }, { 0x9ad0, 0x9bc1 }, { 0xa160, 0xa160 }, { 0xa270, 0xa27b }, { 0xa557, 0xa559 }, { 0xa591, 0xa591 },
        { 0xa65a, 0xa65a }, { 0xa66b, 0xa66b }, { 0xa85f, 0xa85f }, { 0xa899, 0xa899 }, { 0xa8cf, 0xa8d1 }, { 0xaa7b, 0xaa7c },
        { 0xb6f4, 0xb716 }, { 0xb7e5, 0xb7f7 }, { 0xb972, 0xb972 }, { 0xc0b8, 0xc0da } };
    unsigned i;
    int a, poked = 0;

    memset(known, 0, sizeof(known));
    state(0);
    printf("P %ld %ld %ld ", pass, keys_at, t_all);
    for (i = 0; i < sizeof(ranges) / sizeof(ranges[0]); ++i, putchar(' '))
        for (a = ranges[i][0]; a <= ranges[i][1]; ++a)
            if (known[a]) printf("%02x", image[a]); else printf("..");
    for (a = 0; a < CELLS; ++a) printf("%02x", cells[a]);
    putchar('\n');
    /* The same state as it is in the memory of the Next, for test/next/ */
    if (getenv("HOST_RAW")) {
        static FILE *raw;
        const struct { const void *p; int n; } parts[] = { { things, 242 }, { cells, 180 }, { &now, 8 }, { &other, 8 }, { magnets, 12 },
            { sounds, 15 }, { shines, 10 }, { pulls, 12 }, { &clock_, 2 }, { &random_, 2 }, { &random_at, 2 }, { &balls_n, 1 }, { &change, 1 }, { &gun_side, 1 } };
        unsigned j;
        if (!raw) raw = fopen(getenv("HOST_RAW"), "w");
        fprintf(raw, "N %ld ", pass);
        for (i = 0; i < sizeof(parts) / sizeof(parts[0]); ++i)
            for (j = 0; j < (unsigned)parts[i].n; ++j) fprintf(raw, "%02x", ((const uint8_t *)parts[i].p)[j]);
        fputc(10, raw);
    }
    for (a = 0; a < pokes_n; ++a)
        if (pokes[a].pass == pass) { image[pokes[a].address] = (uint8_t)pokes[a].value; poked = 1; }
    if (poked) state(1);
    if (pass++ >= passes) exit(0);
}

int main(int argc, char **argv)
{
    FILE *f;
    char *line = malloc(1 << 20);
    int m = 0, r, first;
    uint8_t i;

    if (argc != 5) return 2;
    f = fopen(argv[1], "rb"); if (fread(tape, 1, sizeof(tape), f) != 30142) return 2; fclose(f);
    f = fopen(argv[2], "r");
    while (fgets(line, 1 << 20, f)) {
        long a, b, c;
        if (sscanf(line, "mode %d", &m) == 1 || sscanf(line, "round %d", &round_first) == 1) continue;
        if (sscanf(line, "poke %ld %ld %ld", &a, &b, &c) == 3) {
            pokes[pokes_n].pass = a; pokes[pokes_n].address = (int)b; pokes[pokes_n++].value = (int)c;
        }
    }
    fclose(f);
    f = fopen(argv[3], "r"); log_keys = malloc(1 << 20);
    while (fgets(line, 1 << 20, f)) if (sscanf(line, "K %d", &r) == 1) log_keys[keys_n++] = (uint8_t)r;
    fclose(f);
    passes = atol(argv[4]);
    for (;;) {
        mode = (uint8_t)m;
        game_new();
        if (round_first) {
            now.level = now.round = (uint8_t)(round_first - 1);
            now.level %= 15; now.round = now.level;
            round_next();
            memcpy(other_cells, cells, CELLS);
            other.level = now.level; other.round = now.round; other.left = now.left;
        }
        for (;;) {
            round_magnets();
            round_start();
            do {
                r = pass_play();
                if (r != PASS_ON) break;
                sound_time = 0;
                sounds_run();
                t_all += pace(PACE_PLAY);
                score_new = 0;
                pass_end();
            } while (1);
            if (r == PASS_LIFT) {
                lift_start();
                for (first = 1; ; first = 0) {
                    pass_lift((uint8_t)first);
                    sounds_run();
                    pass_end();
                    if (lift_done()) break;
                }
                bonus_start();
                for (i = 0; i < CELLS; ++i) { bonus_cell(i); sounds_run(); }
                if (!now.left) sounds_run();
                round_next();
            } else if (r == PASS_CLEAR) {
                sounds_run();
                round_next();
            } else {
                dead_start();
                while (pass_dead()) { sounds_run(); pass_end(); }
                if (!--now.lives) {
                    if (mode == TWO_PLAYERS && other.lives) { players_swap(); continue; }
                    break;
                }
                if (mode == TWO_PLAYERS) players_swap();
            }
        }
        if (keys_at >= keys_n) break;
    }
    return 0;
}
