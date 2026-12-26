/*
 * scene_test.c - plays games of the CDFJ maker that need somebody who knows
 * how to play: it reads the actors from the display data of the cartridge.
 *
 *   scene_test run project level      runs and jumps to the end of the level
 *                                     (build it with a26 build --scene levelN)
 *   scene_test ball project frames    follows the ball with the bat; the ball
 *                                     has to stay in play and break bricks
 *   scene_test turns project          the three sprites of pong are at the same
 *                                     height: each one has to be seen in more
 *                                     than half of the frames
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "a26emu.h"

/* a26_actor of sdk/arm/a26.h, 18 bytes */
typedef struct {
    int16_t x, y;
    int8_t dx, dy;
    uint8_t def, alive, frame, timer, w, h, sprite, behavior, role, speed, hits, touching;
} actor;

static char map[64][361];
static int columns;

static int ground(int x, int y)
{
    int c = x / 4, r = (y - 14) / 8;
    return x >= 0 && c < columns && y >= 14 && r < 20 && map[r][c] == 'X';
}

static const actor *load(const char *dir)
{
    char path[600], line[300], name[100];
    const char *base = strrchr(dir, '/') ? strrchr(dir, '/') + 1 : dir;
    static unsigned char rom[65536];
    int at = -1, v;
    snprintf(path, sizeof path, "%s/build/cart_cdfj_layout.h", dir);
    FILE *f = fopen(path, "r");
    while (f && fgets(line, sizeof line, f))
        if (sscanf(line, "#define %99s %i", name, &v) == 2 && !strcmp(name, "DD_a26_actors")) at = (v + 1) & ~1;
    if (f) fclose(f);
    snprintf(path, sizeof path, "%s/build/%s.bin", dir, base);
    if (at < 0 || !(f = fopen(path, "rb"))) { printf("cannot open %s\n", path); exit(1); }
    size_t n = fread(rom, 1, sizeof rom, f);
    fclose(f);
    if (a26emu_load(rom, n)) exit(1);
    return (const actor *)(const void *)(a26emu_display_data() + at);
}

static int run(const char *dir, int level)
{
    const actor *a = load(dir);
    int last = 0, still = 0, lost = 0;
    for (int s = 1; s <= 8; s++) {
        char path[600], line[300];
        int r = 0;
        snprintf(path, sizeof path, "%s/assets/land%d_%d.json", dir, level, s);
        FILE *f = fopen(path, "r");
        if (!f) break;
        while (fgets(line, sizeof line, f)) {
            char *q = strchr(line, '"');
            if (q && strspn(q + 1, "X.") == 40 && r < 20) memcpy(map[r++] + columns, q + 1, 40);
        }
        fclose(f);
        columns += 40;
    }
    for (int i = 0; i < 6000; i++) {
        int keys = 0xFF;
        if (i > 130) {
            int x = a->x, feet = a->y + a->h, danger = 0;
            for (int k = 1; k < 24; k++)
                danger |= a[k].alive && a[k].role == 1 && a[k].x > x && a[k].x < x + 18 && abs(a[k].y + a[k].h - feet) < 10;
            if (x < last - 60) {
                if (last > columns * 4 - 60) { printf("%s level %d: the end, in %d frames, %d lives lost\n", dir, level, i, lost); return 0; }
                lost++;
            }
            still = x == last ? still + 1 : 0;
            last = x;
            keys &= 0x7F;
            if ((ground(x + 1, feet) || ground(x + 6, feet)) && (!ground(x + 9, feet) || ground(x + 9, feet - 2) || danger || still > 30)) keys &= 0xEF;
        }
        a26emu_input((uint8_t)keys, i < 120 && i % 50 < 3, 0, 0x0B);
        a26emu_frame();
    }
    printf("%s level %d: stopped at %d of %d\n", dir, level, last, columns * 4);
    return 1;
}

static int ball(const char *dir, int frames)
{
    const actor *a = load(dir), *b = NULL;
    int turns = 0, up = 0, left = 0;
    for (int i = 0; i < frames; i++) {
        int keys = 0xFF;
        for (int k = 0; k < 4 && !b && i > 60; k++) if (a[k].alive && a[k].behavior == 13) b = &a[k];
        if (b) {
            /* never with the middle of the bat: it would always go the same way */
            int side = a->behavior == 2, off = side ? b->x + 2 - a->x - a->w / 2 : b->y + 2 - a->y - a->h / 2;
            off -= (i / 90 % 5 - 2) * (side ? 3 : 2);
            if (off < -1) keys &= side ? 0xBF : 0xEF;
            if (off > 1) keys &= side ? 0x7F : 0xDF;
            turns += side ? up != (b->dy < 0) : left != (b->dx < 0);
            up = b->dy < 0;
            left = b->dx < 0;
        }
        a26emu_input((uint8_t)keys, i % 700 > 30 && i % 700 < 34, 0, 0x0B);
        int lines = a26emu_frame();
        if (i > 3 && lines != 262) { printf("%s: %d lines in frame %d\n", dir, lines, i); return 1; }
    }
    printf("%s: the ball turned %d times\n", dir, turns);
    return turns < frames / 200;
}

static int turns(const char *dir)
{
    static const int left[2] = { 14, 138 };
    int seen[2] = { 0, 0 };
    load(dir);
    for (int i = 0; i < 230; i++) {
        a26emu_input(0xFF, i > 30 && i < 34, 0, 0x0B);
        a26emu_frame();
        for (int k = 0; k < 2 && i >= 110; k++) {
            int on = 0;
            for (int y = 60; y < 230; y++) for (int x = left[k]; x < left[k] + 8; x++) on |= a26emu_framebuffer()[y * 160 + x] == 0x0E;
            seen[k] += on;
        }
    }
    printf("%s: the bats are in %d and %d of 120 pictures\n", dir, seen[0], seen[1]);
    return seen[0] < 60 || seen[1] < 60;
}

int main(int argc, char **argv)
{
    if (argc == 4 && !strcmp(argv[1], "run")) return run(argv[2], atoi(argv[3]));
    if (argc == 4 && !strcmp(argv[1], "ball")) return ball(argv[2], atoi(argv[3]));
    if (argc == 3 && !strcmp(argv[1], "turns")) return turns(argv[2]);
    return 2;
}
