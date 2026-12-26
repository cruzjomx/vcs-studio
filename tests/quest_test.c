/*
 * quest_test.c - plays the quest game of Classic: finds the shortest way to
 * the next key, gate or treasure on the map of the project and moves the
 * joystick along it. Fails if the treasure is never taken.
 *
 *   quest_test project-dir [frames]     (the enemy should not move: ENEMY_SPEED 0)
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "a26emu.h"

#define STATES (9 * 160 * 88)
#define STATE(r, x, y) (((r) * 160 + (x)) * 88 + (y))
enum { THINGS, THING_X, THING_Y, GATES, GATE_X };

static char rows[9][22][33];
static int map[5][9], height = 10;
static signed char wall[STATES];                /* 0: not looked at yet */
static int prev[STATES], queue[STATES], path[STATES], steps;
static unsigned char dir_to[STATES];

/* address of a variable, from the symbols of the build */
static int var(const char *sym, const char *name)
{
    char line[300], n[100];
    unsigned a;
    FILE *f = fopen(sym, "r");
    while (f && fgets(line, sizeof line, f))
        if (sscanf(line, "%99s %x", n, &a) == 2 && !strcmp(n, name)) { fclose(f); return (int)a - 0x80; }
    printf("no variable %s in %s\n", name, sym);
    exit(1);
}

static int block(int r, int x, int y)
{
    const char *row = rows[r][y / 4];
    if (x < 16 || x > 143) return row[0] == 'X' && row[31] == 'X';     /* the margin */
    return row[(x - 16) / 4] == 'X';
}

static int blocked(int r, int x, int y)
{
    signed char *w = &wall[STATE(r, x, y)];
    if (!*w) {
        *w = -1;
        for (int j = 0; j < height; j++) for (int i = 0; i < 8; i++) if (block(r, x + i, y + j)) *w = 1;
    }
    return *w > 0;
}

/* Fills path[], last step first. */
static void plan(int room, int x0, int y0, int keys, int taken, int opened)
{
    int a = 0, b = 0, goal = -1;
    memset(prev, -1, sizeof prev);
    prev[STATE(room, x0, y0)] = STATE(room, x0, y0);
    queue[b++] = STATE(room, x0, y0);
    while (a < b && goal < 0) {
        int s = queue[a++], y = s % 88, x = s / 88 % 160, r = s / 88 / 160;
        if (map[THINGS][r] && !(taken & map[THINGS][r]) && abs(x - map[THING_X][r]) < 4 && abs(y - map[THING_Y][r]) < 4) goal = s;
        if (keys && map[GATES][r] && !(opened & map[GATES][r]) && abs(x - map[GATE_X][r]) < 9 && y >= 36 && y + height <= 52) goal = s;
        for (int d = 0; d < 4 && goal < 0; d++) {               /* right, left, down, up */
            int nx = x + (d == 0) - (d == 1), ny = y + (d == 2) - (d == 3), nr = r, g, t;
            if (nx < 9) { nx = 150; nr--; } else if (nx > 151) { nx = 10; nr++; }
            if (ny == 0) { ny = 87 - height; nr -= 3; } else if (ny > 87 - height) { ny = 1; nr += 3; }
            if (nr < 0 || nr > 8 || blocked(nr, nx, ny)) continue;
            g = map[GATES][nr];
            if (g && !(opened & g) && !keys && nx + 7 >= map[GATE_X][nr] && nx < map[GATE_X][nr] + 8 && ny + height > 36 && ny < 52) continue;
            t = STATE(nr, nx, ny);
            if (prev[t] >= 0) continue;
            prev[t] = s;
            dir_to[t] = (unsigned char)d;
            queue[b++] = t;
        }
    }
    steps = 0;
    for (int s = goal; s >= 0 && prev[s] != s; s = prev[s]) path[steps++] = s;
}

int main(int argc, char **argv)
{
    static const char *const names[5] = { "THINGS", "THING_X", "THING_Y", "GATES", "GATE_X" };
    static unsigned char rom[32768];
    char name[600], sym[600], line[400];
    const char *base;
    int frames = argc > 2 ? atoi(argv[2]) : 4000;
    if (argc < 2) return 2;
    base = strrchr(argv[1], '/') ? strrchr(argv[1], '/') + 1 : argv[1];
    for (int r = 0; r < 9; r++) {
        int y = 0;
        snprintf(name, sizeof name, "%s/assets/room%d.json", argv[1], r + 1);
        FILE *f = fopen(name, "r");
        while (f && fgets(line, sizeof line, f)) {
            char *q = strchr(line, '"');
            if (q && strspn(q + 1, "X.") == 32 && y < 22) memcpy(rows[r][y++], q + 1, 32);
        }
        if (!f || y != 22) { printf("%s: not a room\n", name); return 1; }
        fclose(f);
    }
    snprintf(name, sizeof name, "%s/src/options.h", argv[1]);
    FILE *f = fopen(name, "r");
    while (f && fgets(line, sizeof line, f))
        for (int k = 0; k < 5; k++) {
            char def[40], *q = strchr(line, '{');
            snprintf(def, sizeof def, "#define %s ", names[k]);
            if (q && !strncmp(line, def, strlen(def))) for (int r = 0; r < 9; r++) map[k][r] = (int)strtol(q + 1, &q, 0);
        }
    if (f) fclose(f);
    snprintf(name, sizeof name, "%s/build/%s.bin", argv[1], base);
    snprintf(sym, sizeof sym, "%s/build/%s.sym", argv[1], base);
    if (!(f = fopen(name, "rb"))) return 1;
    size_t n = fread(rom, 1, sizeof rom, f);
    fclose(f);
    if (a26emu_load(rom, n)) return 1;

    const uint8_t *ram = a26emu_ram();
    int room = var(sym, "room"), x = var(sym, "x"), y = var(sym, "y"), keys = var(sym, "keys"), taken = var(sym, "taken"),
        opened = var(sym, "opened"), mode = var(sym, "mode"), had = 0;
    for (int i = 0; i < frames; i++) {
        int swcha = 0xFF, play = ram[mode] == 1;
        if (play) {
            int here = STATE(ram[room], ram[x], ram[y]);
            if (steps && path[steps - 1] == here) steps--;
            if (!steps || prev[path[steps - 1]] != here) plan(ram[room], ram[x], ram[y], ram[keys], ram[taken], ram[opened]);
            if (steps) swcha &= ~(0x80 >> dir_to[path[steps - 1]]);
            else if (ram[keys]) swcha &= map[GATE_X][ram[room]] > 76 ? 0x7F : 0xBF;     /* against the gate */
        }
        a26emu_input((uint8_t)swcha, !play && i % 60 < 4, 0, 0x0B);
        a26emu_frame();
        if (had == 3 && ram[taken] == 0) { printf("%s: the treasure, in %d frames\n", argv[1], i); return 0; }
        had = ram[taken];
    }
    printf("%s: no treasure in %d frames; things %d, gates %d\n", argv[1], frames, had, ram[opened]);
    return 1;
}
