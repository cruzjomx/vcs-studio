/*
 * library.c - ready-made sprites, sound effects and songs.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <string.h>
#include "library.h"

static const lib_sprite sprites[] = {
    { "smiley", LIB_HERO, 8, 1,
      "..XXXX.." ".XXXXXX." "XX.XX.XX" "XXXXXXXX" "XX.XX.XX" "XXX..XXX" ".XXXXXX." "..XXXX..", { 0x1E, 0x1C } },
    { "runner", LIB_HERO, 10, 2,
      "...XXX.." "...XXX.." "....X..." "..XXXX.." ".X.XX.X." "...XX..." "...XX..." "..X..X.." ".X....X." ".X.....X"
      "...XXX.." "...XXX.." "....X..." "..XXXX.." "..XXXX.." "...XX..." "...XX..." "...XX..." "...X.X.." "..X..X..", { 0x3E, 0x86 } },
    { "knight", LIB_HERO, 10, 2,
      "..XXX..." ".XXXXX.." ".X.X.X.." ".XXXXX.." "..XXX..X" ".XXXXX.X" "XXXXXXXX" "X.XXX..X" "..X.X..." ".XX.XX.."
      "..XXX..." ".XXXXX.." ".X.X.X.." ".XXXXX.." "..XXX..X" ".XXXXX.X" "XXXXXXXX" "X.XXX..X" "..XXX..." "..X.XX..", { 0x0C, 0x86 } },
    { "robot", LIB_HERO, 10, 2,
      "...X...." "..XXXXX." "..X.X.X." "..XXXXX." "....X..." ".XXXXXXX" ".X.XXX.X" "...XXX.." "..X...X." "..X...X."
      "...X...." "..XXXXX." "..XX.XX." "..XXXXX." "....X..." ".XXXXXXX" ".X.XXX.X" "...XXX.." "...X.X.." "...X.X..", { 0x9C, 0x0A } },
    { "cat", LIB_HERO, 9, 2,
      ".....X.X" "X....XXX" "X....X.X" "X....XXX" ".XXXXXX." ".XXXXXX." ".XXXXXX." ".X.X.X.X" ".X.X.X.X"
      "X....X.X" "X....XXX" "X....X.X" ".X...XXX" ".XXXXXX." ".XXXXXX." ".XXXXXX." "..XX.XX." "..X..X..", { 0x2C, 0x28 } },
    { "astronaut", LIB_HERO, 10, 1,
      "..XXXX.." ".XXXXXX." ".X....X." ".X....X." ".XXXXXX." "XXXXXXXX" "X.XXXX.X" "..XXXX.." "..X..X.." ".XX..XX.", { 0x0E, 0x9A } },
    { "wizard", LIB_HERO, 10, 1,
      "...X...." "..XXX..." ".XXXXX.." "..X.X..X" "..XXX..X" ".XXXXX.X" "XXXXXXXX" ".XXXXX.X" ".XXXXX.X" "XXXXXXXX", { 0x6A, 0x66 } },
    { "princess", LIB_HERO, 10, 1,
      ".X.X.X.." ".XXXXX.." ".X.X.X.." ".XXXXX.." "..XXX..." ".XXXXX.." "X.XXX.X." "..XXX..." ".XXXXX.." "XXXXXXX.", { 0x1E, 0x5A } },
    { "ship", LIB_HERO, 8, 1,
      "...XX..." "...XX..." "..XXXX.." ".XX..XX." "XXXXXXXX" "XX.XX.XX" "X..XX..X" "...XX...", { 0x0E, 0x86 } },
    { "jet", LIB_HERO, 9, 1,
      "...X...." "...X...." "..XXX..." "..XXX..." ".XXXXX.." "XXXXXXX." "...X...." "..XXX..." ".XX.XX..", { 0x0E, 0x44 } },
    { "tank", LIB_HERO, 8, 1,
      "...XX..." "...XX..." "..XXXX.." "XXXXXXXX" "X.XXXX.X" "X.XXXX.X" "X.XXXX.X" "XXXXXXXX", { 0xC8, 0xC4 } },
    { "car", LIB_HERO, 10, 1,
      ".XXXXXX." "XX.XX.XX" ".XXXXXX." "..XXXX.." "..X..X.." ".XXXXXX." "XXXXXXXX" "XX....XX" ".XXXXXX." "XX.XX.XX", { 0x1E, 0x1A } },
    { "frog", LIB_HERO, 8, 2,
      ".X....X." "XXX..XXX" ".XXXXXX." ".XXXXXX." "XXXXXXXX" "X.XXXX.X" "X.X..X.X" "XX....XX"
      ".X....X." "XXX..XXX" ".XXXXXX." "XXXXXXXX" "X.XXXX.X" "X.XXXX.X" ".XX..XX." "X......X", { 0xCC, 0xC8 } },
    { "bird", LIB_HERO, 7, 2,
      "X......." "XX..XX.." ".XXXX.X." "..XXXXXX" "..XXXX.." "...XX..." "........"
      "........" "....XX.." "..XXX.X." ".XXXXXXX" "XXXXXX.." "XX.XX..." "X.......", { 0x9C, 0x98 } },
    { "basket", LIB_HERO, 7, 1,
      "X......X" "XXXXXXXX" "X.X.X.XX" "XX.X.X.X" "X.X.X.XX" ".XXXXXX." ".XXXXXX.", { 0x2A, 0x24 } },

    { "racer", LIB_HERO, 8, 1,
      "XX..XX.." "X...XX.." "XXXXXXX." "XX..XXXX" "XX..XXXX" "XXXXXXX." "X...XX.." "XX..XX..", { 0x46, 0x42 } },

    { "sedan", LIB_ENEMY, 8, 1,
      ".X....X." "XXXXXXXX" "XX..X.XX" "XX.XX.XX" "XX.XX.XX" "XX..X.XX" "XXXXXXXX" ".X....X.", { 0x9A, 0x96 } },
    { "taxi", LIB_ENEMY, 8, 1,
      "..XXXX.." "X.XXXX.X" "XXXXXXXX" "X.X..X.X" "..XXXX.." "X.X..X.X" "XXXXXXXX" "X.XXXX.X", { 0x1A, 0x16 } },
    { "ghost", LIB_ENEMY, 8, 2,
      "..XXXX.." ".XXXXXX." "XX.XX.XX" "XXXXXXXX" "XXXXXXXX" "XXXXXXXX" "XX.XX.XX" "X..X..X."
      "..XXXX.." ".XXXXXX." "X.XX.XXX" "XXXXXXXX" "XXXXXXXX" "XXXXXXXX" "XX.XX.XX" ".X..X..X", { 0x48, 0x46 } },
    { "alien", LIB_ENEMY, 8, 2,
      "..X..X.." "...XX..." "..XXXX.." ".X.XX.X." "XXXXXXXX" "X.XXXX.X" "X.X..X.X" "...XX..."
      "X.X..X.X" "X..XX..X" "X.XXXX.X" "XX.XX.XX" "XXXXXXXX" "..XXXX.." "..X..X.." ".X....X.", { 0xCA, 0xC8 } },
    { "invader", LIB_ENEMY, 8, 2,
      "...XX..." "..XXXX.." ".XXXXXX." "XX.XX.XX" "XXXXXXXX" "..X..X.." ".X.XX.X." "X.X..X.X"
      "...XX..." "..XXXX.." ".XXXXXX." "XX.XX.XX" "XXXXXXXX" ".X.XX.X." "X......X" ".X....X.", { 0x5A, 0x58 } },
    { "bat", LIB_ENEMY, 7, 2,
      "X......X" "XX....XX" "XXX..XXX" "XXXXXXXX" ".X.XX.X." "...XX..." "........"
      "........" "...XX..." "..XXXX.." ".XXXXXX." "XXXXXXXX" "XX.XX.XX" "X......X", { 0x68, 0x64 } },
    { "spider", LIB_ENEMY, 8, 2,
      "X..XX..X" ".X.XX.X." "..XXXX.." "XXXXXXXX" "..XXXX.." ".XXXXXX." "X..XX..X" "X......X"
      ".X.XX.X." "X..XX..X" ".XXXXXX." "..XXXX.." "XXXXXXXX" "..XXXX.." ".X.XX.X." ".X....X.", { 0x06, 0x44 } },
    { "skull", LIB_ENEMY, 8, 1,
      ".XXXXXX." "XXXXXXXX" "X..XX..X" "X..XX..X" "XXXXXXXX" ".XX..XX." "..XXXX.." "..X.X...", { 0x0E, 0x0A } },
    { "slime", LIB_ENEMY, 7, 2,
      "........" "..XXXX.." ".XXXXXX." ".X.XX.X." "XXXXXXXX" "XXXXXXXX" "XX.XX.XX"
      "..XXXX.." ".XXXXXX." ".X.XX.X." ".XXXXXX." ".XXXXXX." "XXXXXXXX" "X.XXXX.X", { 0xDC, 0xD8 } },
    { "saucer", LIB_ENEMY, 7, 2,
      "..XXXX.." ".X....X." ".XXXXXX." "XXXXXXXX" "X.XX.XX." ".XXXXXX." "..X..X.."
      "..XXXX.." ".X....X." ".XXXXXX." "XXXXXXXX" ".XX.XX.X" ".XXXXXX." "...XX...", { 0x9C, 0x46 } },
    { "snake", LIB_ENEMY, 7, 2,
      ".....XXX" ".....X.X" ".....XXX" "XX..XX.." "XXXXXX.X" ".XXXXXXX" "..XX.XX."
      ".....XXX" ".....X.X" ".....XXX" ".XX.XX.." "XXXXXXX." "XX.XXXXX" "X...XX..", { 0xD8, 0xC6 } },
    { "bomb", LIB_ENEMY, 9, 2,
      ".....X.X" "....X.X." "....X..." "..XXXX.." ".XXXXXX." ".X.XXXX." ".XXXXXX." ".XXXXXX." "..XXXX.."
      "......X." "....XX.X" "....X..." "..XXXX.." ".XXXXXX." ".X.XXXX." ".XXXXXX." ".XXXXXX." "..XXXX..", { 0x3E, 0x04 } },
    { "rock", LIB_ENEMY, 8, 1,
      "..XXX..." ".XXXXXX." "XXX.XXXX" "XXXXXXXX" "XXXXX.XX" ".XXXXXXX" ".XXXXXX." "..XXX...", { 0x0A, 0x06 } },
    { "truck", LIB_ENEMY, 8, 1,
      "XXXXX..." "XXXXX..." "XXXXXXX." "XXXXXX.X" "XXXXXXXX" "XXXXXXXX" ".XX..XX." ".XX..XX.", { 0x86, 0x82 } },

    { "gem", LIB_ITEM, 6, 2,
      "...XX..." "..XXXX.." ".XXXXXX." ".XXXXXX." "..XXXX.." "...XX..."
      "...XX..." "..X..X.." ".X.XX.X." ".X.XX.X." "..X..X.." "...XX...", { 0x9E, 0x98 } },
    { "coin", LIB_ITEM, 8, 2,
      "..XXXX.." ".XX..XX." ".X.XX.X." ".X.XX.X." ".X.XX.X." ".X.XX.X." ".XX..XX." "..XXXX.."
      "...XX..." "...XX..." "...XX..." "...XX..." "...XX..." "...XX..." "...XX..." "...XX...", { 0x1E, 0x18 } },
    { "heart", LIB_ITEM, 7, 1,
      ".XX.XX.." "XXXXXXX." "XXXXXXX." "XXXXXXX." ".XXXXX.." "..XXX..." "...X....", { 0x46, 0x44 } },
    { "star", LIB_ITEM, 8, 1,
      "...X...." "...X...." "..XXX..." "XXXXXXX." ".XXXXX.." "..XXX..." ".XX.XX.." ".X...X..", { 0x1E, 0x1C } },
    { "key", LIB_ITEM, 7, 1,
      ".XXX...." "X...X..." "X...XXXX" "X...X.X." "X...X.X." ".XXX...." "........", { 0x1C, 0x1A } },
    { "cherry", LIB_ITEM, 8, 1,
      ".....XX." "....X..." "...XX..." "..X..X.." ".XX..XX." "XXXXXXXX" "XX.XXX.X" ".XX..XX.", { 0xC6, 0x44 } },
    { "apple", LIB_ITEM, 8, 1,
      "....X..." "...X.X.." ".XX.XXX." "XXXXXXXX" "XXXXXX.X" "XXXXXXXX" ".XXXXXX." "..XX.X..", { 0xC8, 0x44 } },
    { "potion", LIB_ITEM, 8, 1,
      "..XXXX.." "...XX..." "...XX..." "..X..X.." ".X....X." ".XXXXXX." ".XXXXXX." "..XXXX..", { 0x0E, 0x58 } },

    { "door", LIB_OTHER, 12, 1,
      ".XXXXXX." "XXXXXXXX" "XX....XX" "X......X" "X......X" "X......X" "X....X.X" "X......X" "X......X" "X......X" "X......X" "XXXXXXXX", { 0x26, 0x24 } },
    { "flag", LIB_OTHER, 10, 1,
      "XXXXXX.." "XXXXXXX." "XXXXXXXX" "XXXXXXX." "XXXXXX.." "X......." "X......." "X......." "X......." "XXX.....", { 0x46, 0x0C } },
    { "chest", LIB_OTHER, 8, 1,
      ".XXXXXX." "XXXXXXXX" "X......X" "XXX..XXX" "XXX..XXX" "XXXXXXXX" "XXXXXXXX" "XXXXXXXX", { 0x28, 0x24 } },
    { "house", LIB_OTHER, 9, 1,
      "...XX..." "..XXXX.." ".XXXXXX." "XXXXXXXX" ".XXXXXX." ".X.XX.X." ".XXXXXX." ".XX..XX." ".XX..XX.", { 0x46, 0x2C } },
    { "tree", LIB_OTHER, 10, 1,
      "...XX..." "..XXXX.." ".XXXXXX." "..XXXX.." ".XXXXXX." "XXXXXXXX" "...XX..." "...XX..." "...XX..." "..XXXX..", { 0xC8, 0x24 } },
    { "cloud", LIB_OTHER, 5, 1,
      "...XX..." "..XXXXX." ".XXXXXXX" "XXXXXXXX" ".XXXXXX.", { 0x0E, 0x0C } },
    { "paddle", LIB_BAT, 14, 1,
      "...XX..." "..XXXX.." "..XXXX.." "..XXXX.." "..XXXX.." "..XXXX.." "..XXXX.." "..XXXX.." "..XXXX.." "..XXXX.." "..XXXX.." "..XXXX.." "..XXXX.." "...XX...",
      { 0x0E, 0x9A } },
    { "bat-wide", LIB_BAT, 3, 1, ".XXXXXX." "XXXXXXXX" ".XXXXXX.", { 0x0E, 0x0A } },
};

static const lib_sound sounds[] = {
    { "shoot", "4,6,12 4,8,11 4,11,10 4,14,8 4,18,6 4,22,4", "laser" },
    { "pickup", "4,12,12 4,9,12 4,6,10 4,4,8 4,3,4", "rising blip" },
    { "coin", "4,7,12 4,7,12 4,5,12 4,5,11 4,5,10 4,5,8 4,5,6 4,5,4 4,5,2", "two notes" },
    { "hit", "8,3,15 8,6,13 8,10,10 8,14,7 8,18,4", "small explosion" },
    { "explosion", "8,2,15 8,4,15 8,6,14 8,8,13 8,10,12 8,12,11 8,14,10 8,16,9 8,18,8 8,20,7 8,22,6 8,24,5 8,26,4 8,28,3 8,30,2", "big explosion" },
    { "die", "4,8,14 4,9,14 4,10,13 4,12,13 4,14,12 4,16,12 4,18,11 4,20,10 4,22,9 4,24,8 4,26,7 4,28,6 4,30,4 4,31,2", "falling tone" },
    { "win", "12,15,10 12,15,10 12,15,10 12,12,10 12,12,10 12,12,10 12,10,10 12,10,10 12,10,10 12,7,12 12,7,12 12,7,12 12,7,10 12,7,8 12,7,6 12,7,4", "fanfare" },
    { "jump", "4,24,8 4,21,9 4,18,10 4,15,10 4,13,8 4,11,6 4,10,4", "jump" },
    { "start", "12,10,10 12,10,8 12,0,0 12,10,10 12,10,8 12,0,0 12,5,12 12,5,12 12,5,10 12,5,8 12,5,5 12,5,2", "ready" },
    { "alarm", "4,10,10 4,10,10 4,10,10 4,14,10 4,14,10 4,14,10 4,10,10 4,10,10 4,10,10 4,14,10 4,14,10 4,14,8", "two-tone alarm" },
    { "step", "6,24,5 6,28,3", "footstep" },
    { "bounce", "12,14,8 12,14,4", "ball bounce" },
};

static const lib_song songs[] = {
    { "happy", "  \"volume\": 5,\n  \"loop\": true,\n  \"envelope\": [12, 10, 9, 8],\n"
      "  \"melody\": [[\"C5\", 8], [\"E5\", 8], [\"G5\", 8], [\"E5\", 8], [\"F5\", 8], [\"A5\", 8], [\"G5\", 16], [\"E5\", 8], [\"D5\", 8], [\"C5\", 16], [\"-\", 32]],\n"
      "  \"bass\": [[\"C3\", 32], [\"F2\", 32], [\"G2\", 32], [\"C3\", 32]]\n", "light and bright" },
    { "adventure", "  \"volume\": 6,\n  \"loop\": true,\n  \"envelope\": [15, 13, 11, 10, 9, 8],\n"
      "  \"melody\": [[\"E5\", 8], [\"G5\", 8], [\"A5\", 8], [\"G5\", 8], [\"E5\", 8], [\"D5\", 8], [\"C5\", 16], [\"D5\", 8], [\"E5\", 8], [\"G5\", 8], [\"E5\", 8], [\"D5\", 16], [\"-\", 16]],\n"
      "  \"bass\": [[\"C3\", 32], [\"A2\", 32], [\"F2\", 32], [\"G2\", 32]]\n", "marching theme" },
    { "tension", "  \"volume\": 5,\n  \"loop\": true,\n  \"envelope\": [14, 12, 9, 6, 3, 0],\n"
      "  \"melody\": [[\"-\", 16], [\"A4\", 8], [\"A4\", 8], [\"C5\", 16], [\"B4\", 16], [\"-\", 16], [\"A4\", 8], [\"A4\", 8], [\"E5\", 16], [\"D5\", 16]],\n"
      "  \"bass\": [[\"A2\", 16], [\"A2\", 16], [\"F2\", 16], [\"G2\", 16], [\"A2\", 16], [\"A2\", 16], [\"F2\", 16], [\"E2\", 16]]\n", "danger" },
    { "space", "  \"volume\": 5,\n  \"loop\": true,\n  \"envelope\": [12, 11, 9, 7, 5, 4],\n"
      "  \"melody\": [[\"A4\", 12], [\"E5\", 12], [\"D5\", 24], [\"C5\", 12], [\"E5\", 12], [\"B4\", 24]],\n"
      "  \"bass\": [[\"A2\", 24], [\"F2\", 24], [\"C3\", 24], [\"G2\", 24]]\n", "floating" },
};

#define COUNT(a) ((int)(sizeof(a) / sizeof(a)[0]))
int lib_sprites(void) { return COUNT(sprites); }
const lib_sprite *lib_sprite_get(int i) { return i >= 0 && i < COUNT(sprites) ? &sprites[i] : NULL; }
int lib_sounds(void) { return COUNT(sounds); }
const lib_sound *lib_sound_get(int i) { return i >= 0 && i < COUNT(sounds) ? &sounds[i] : NULL; }
int lib_songs(void) { return COUNT(songs); }
const lib_song *lib_song_get(int i) { return i >= 0 && i < COUNT(songs) ? &songs[i] : NULL; }

int lib_sprite_find(const char *name)
{
    for (int i = 0; i < COUNT(sprites); i++) if (!strcmp(sprites[i].name, name)) return i;
    return -1;
}

int lib_sprite_bit(const lib_sprite *s, int frame, int x, int y)
{
    return s->art[(frame * s->height + y) * 8 + x] == 'X';
}

int lib_write(const char *kind, const char *name, const char *as, int color, const char *dir)
{
    char path[1200];
    FILE *f;
    int i;
    snprintf(path, sizeof path, "%s/assets/%s.json", dir, as);
    if (!strcmp(kind, "sprite")) {
        const lib_sprite *s = lib_sprite_get(lib_sprite_find(name));
        if (!s || !(f = fopen(path, "w"))) return -1;
        fprintf(f, "{\n  \"type\": \"sprite\",\n  \"name\": \"%s\",\n  \"frames\": [\n", as);
        for (int fr = 0; fr < s->frames; fr++) {
            fprintf(f, "    [");
            for (int y = 0; y < s->height; y++) fprintf(f, "%s\"%.8s\"", y ? ", " : "", s->art + (fr * s->height + y) * 8);
            fprintf(f, "]%s\n", fr + 1 < s->frames ? "," : "");
        }
        fprintf(f, "  ],\n  \"colors\": [");
        for (int y = 0; y < s->height; y++) fprintf(f, "%s\"0x%02X\"", y ? ", " : "", color ? color : s->color[y >= s->height / 2]);
        fprintf(f, "]\n}\n");
        return fclose(f);
    }
    if (!strcmp(kind, "sfx")) {
        for (i = 0; i < COUNT(sounds) && strcmp(sounds[i].name, name); i++) {}
        if (i == COUNT(sounds) || !(f = fopen(path, "w"))) return -1;
        fprintf(f, "{\n  \"type\": \"sfx\",\n  \"name\": \"%s\",\n  \"frames\": [", as);
        int c, fr, v, n, k = 0;
        for (const char *p = sounds[i].data; sscanf(p, "%d,%d,%d%n", &c, &fr, &v, &n) == 3; p += n)
            fprintf(f, "%s[%d, %d, %d]", k++ ? ", " : "", c, fr, v);
        fprintf(f, "]\n}\n");
        return fclose(f);
    }
    if (!strcmp(kind, "song")) {
        for (i = 0; i < COUNT(songs) && strcmp(songs[i].name, name); i++) {}
        if (i == COUNT(songs) || !(f = fopen(path, "w"))) return -1;
        fprintf(f, "{\n  \"type\": \"song\",\n  \"name\": \"%s\",\n%s}\n", as, songs[i].json);
        return fclose(f);
    }
    return -1;
}
