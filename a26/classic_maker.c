/*
 * classic_maker.c - complete games for plain cartridges, from a few choices.
 *
 * A game is the C program of templates/classic/<name>, the drawings, sounds
 * and playfields that the choices ask for, and src/options.h with the numbers.
 * The result is an ordinary project: every file of it can be edited.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "assets.h"
#include "classic_maker.h"
#include "library.h"

static const classic_game games[] = {
    { "blank", "Empty", "One thing to move and one to touch, in 40 lines of C", "smiley", NULL, "gem", "", 4, 0, 0 },
    { "catch", "Catch", "Catch what falls, let the bad ones go by", "basket", "bomb", "apple", "", 4, 0, 1 },
    { "shooter", "Shooter", "Three invaders at a time, shields, and wave after wave", "ship", "invader", NULL, "", 4, 0, 1 },
    { "duel", "Duel", "One ball and two players; SELECT: the computer or a friend", "paddle", "paddle", NULL, "", 4, 0, 1 },
    { "climber", "Climber", "Jump from ledge to ledge, take the treasure, mind the enemy", "runner", "bat", "coin", "adventure", 8, 0, 1 },
    { "maze", "Maze", "Four rooms, a treasure in each one and a ghost", "knight", "ghost", "gem", "tension", 8, 0, 1 },
    { "bricks", "Bricks", "Break the wall: the playfield lives in the Superchip", "bat-wide", NULL, NULL, "", 8, 1, 1 },
};

int classic_games(void) { return (int)(sizeof games / sizeof games[0]); }
const classic_game *classic_game_get(int i) { return i >= 0 && i < classic_games() ? &games[i] : NULL; }
int classic_game_find(const char *name)
{
    for (int i = 0; i < classic_games(); i++) if (!strcmp(games[i].name, name)) return i;
    return -1;
}

void classic_defaults(maker_options *o, int game)
{
    const classic_game *g = classic_game_get(game);
    memset(o, 0, sizeof *o);
    o->game = game;
    for (int i = 0; i < 6 && g->name[i]; i++) o->title[i] = (char)toupper((unsigned char)g->name[i]);
    if (strlen(g->name) > 6) strcpy(o->title, "CLIMB");
    if (!strcmp(g->name, "shooter")) strcpy(o->title, "SHOOT");
    snprintf(o->hero, sizeof o->hero, "%s", g->hero);
    snprintf(o->enemy, sizeof o->enemy, "%s", g->enemy ? g->enemy : "");
    snprintf(o->item, sizeof o->item, "%s", g->item ? g->item : "");
    snprintf(o->song, sizeof o->song, "%s", g->song);
    o->levels = 1;                                  /* here, the arena: 1, 2 or 3 */
    o->difficulty = 1;
    o->seed = 1;
}

/* ---- playfields: 22 rows of 16 columns, the right half is the mirror ------- */
#define ROWS CLASSIC_PF_ROWS
#define E "................"
#define F "XXXXXXXXXXXXXXXX"

static const char *const catch_pf[3][ROWS] = {
    { E, E, E, E, E, E, E, E, E, E, E, E, E, E, E, E, E, E, E, E, E, F },
    { "XXXXX...........", "XXXX............", "XXX.............", "XX..............", "X...............", E, E, E, E, E, E, E, E,
      E, E, E, "X...............", "XX..............", "XXX.............", "XX..............", "X...............", F },
    { ".......XX.......", ".....XXXXXX.....", "....XXXXXXXX....", E, E, E, E, E, E, E, E, E, E, E, E, E, E, E, E, E, E, F },
};
static const char *const shooter_pf[3][ROWS] = {
    { E, E, E, E, E, E, E, E, E, E, E, E, E, E, E, "..XXX.....XXX...", "..XXX.....XXX...", "..X.X.....X.X...", E, E, E, E },
    { E, E, E, E, E, E, E, E, E, E, E, E, E, E, E, "....XXXX........", "...XXXXXX.......", E, E, E, E, E },
    { E, E, E, E, E, E, E, E, E, E, E, E, E, E, E, "XX...XX....XX..X", "XX...XX....XX..X", E, E, E, E, E },
};
static const char *const duel_pf[3][ROWS] = {
    { F, "...............X", E, "...............X", E, "...............X", E, "...............X", E, "...............X", E,
      "...............X", E, "...............X", E, "...............X", E, "...............X", E, "...............X", E, F },
    { F, E, E, E, E, E, "...............X", "..............XX", ".............XX.", "............XX..", "............X...", "............X...",
      "............XX..", ".............XX.", "..............XX", "...............X", E, E, E, E, E, F },
    { F, "...............X", "...............X", "...............X", "...............X", "...............X", "...............X", "...............X",
      "...............X", "...............X", "...............X", "...............X", "...............X", "...............X", "...............X",
      "...............X", "...............X", "...............X", "...............X", "...............X", "...............X", F },
};
static const char *const bricks_pf[3][ROWS] = {
    { E, E, E, F, F, F, F, F, F, E, E, E, E, E, E, E, E, E, E, E, E, E },
    { E, E, E, "X.X.X.X.X.X.X.X.", ".X.X.X.X.X.X.X.X", "X.X.X.X.X.X.X.X.", ".X.X.X.X.X.X.X.X", "X.X.X.X.X.X.X.X.", ".X.X.X.X.X.X.X.X",
      "X.X.X.X.X.X.X.X.", ".X.X.X.X.X.X.X.X", E, E, E, E, E, E, E, E, E, E, E },
    { E, E, "...............X", ".............XXX", "...........XXXXX", ".........XXXXXXX", ".......XXXXXXXXX", ".....XXXXXXXXXXX",
      "...XXXXXXXXXXXXX", ".XXXXXXXXXXXXXXX", E, E, E, E, E, E, E, E, E, E, E, E },
};
static const char *const climber_pf[3][ROWS] = {
    { E, E, E, E, E, E, "XXXXXX.......XXX", E, E, E, E, "......XXXX......", E, E, E, E, "XXXX.......XXXXX", E, E, E, E, F },
    { E, E, E, E, E, E, "....XXXXXX......", E, E, E, E, "XXX.......XXXXXX", E, E, E, E, "....XXXXX.......", E, E, E, E, F },
    { E, E, E, E, E, E, "XXXX......XXXX..", E, E, E, E, "...XXXX.......XX", E, E, E, E, "XX.....XXXXX....", E, E, E, E, F },
};

/* Rooms: doors in the middle of the four sides, always in the same place. */
#define T "XXXXXXXXXXXXX..."
#define W "X..............."
static const char *const rooms[6][ROWS] = {
    { T, W, W, W, W, "X...XXXXXX......", "X...X...........", "X...X...........", "X...X...........",
      "....X...........", "....X...........", "....X...........", "....X...........",
      "X...X...........", "X...X...........", "X...X...........", "X...XXXXXX......", W, W, W, W, T },
    { T, W, W, W, W, "X......XXXXXXXXX", "X......X........", "X......X........", W, E, E, E, E,
      W, "X......X........", "X......X........", "X......XXXXXXXXX", W, W, W, W, T },
    { T, W, W, W, "X....XXXX.......", "X....XXXX.......", "X....XXXX.......", W, W, E, E, E, E,
      W, W, "X....XXXX.......", "X....XXXX.......", "X....XXXX.......", W, W, W, T },
    { T, W, W, W, W, W, "XXXXXXXXX.......", W, W, E, E, E, E, W, W, "XXXXXXXXX.......", W, W, W, W, W, T },
    { T, "X......X........", "X......X........", "X......X........", "X......X........", "X......X........", "X......X........", W, W, E, E, E, E,
      W, W, "X......X........", "X......X........", "X......X........", "X......X........", "X......X........", "X......X........", T },
    { T, W, W, W, "X...XX..........", "X...XXXX........", "X.....XXXX......", W, W, E, E, E, E,
      W, W, "X.....XXXX......", "X...XXXX........", "X...XX..........", W, W, W, T },
};
/* y of the treasure in each room, in the open column of the middle */
static const int room_item[6] = { 28, 40, 20, 60, 16, 60 };
static const int room_sets[3][4] = { { 0, 1, 2, 3 }, { 4, 2, 5, 1 }, { 3, 4, 0, 5 } };

static int write_pf(const char *dir, const char *name, const char *const rows[ROWS], int color, const char *margin, int rainbow)
{
    static const int bands[] = { 0x46, 0x36, 0x26, 0x1A, 0xC8, 0x98, 0x76, 0x56 };
    char path[1200];
    snprintf(path, sizeof path, "%s/assets/%s.json", dir, name);
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    fprintf(f, "{\n  \"type\": \"playfield\",\n  \"name\": \"%s\",\n  \"row_height\": %d,\n  \"margin\": \"%s\",\n  \"color\": \"0x%02X\",\n",
            name, CLASSIC_PF_LINES, margin, color);
    if (rainbow) {
        fprintf(f, "  \"row_colors\": [");
        for (int r = 0, k = 0; r < ROWS; r++) fprintf(f, "%s\"0x%02X\"", r ? ", " : "", strchr(rows[r], 'X') ? bands[k++ & 7] : color);
        fprintf(f, "],\n");
    }
    fprintf(f, "  \"rows\": [\n");
    for (int r = 0; r < ROWS; r++) fprintf(f, "    \"%s\"%s\n", rows[r], r + 1 < ROWS ? "," : "");
    fprintf(f, "  ]\n}\n");
    return fclose(f);
}

static int write_text(const char *dir, const char *name, const char *text)
{
    char path[1200];
    snprintf(path, sizeof path, "%s/assets/%s.json", dir, name);
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    fprintf(f, "{ \"type\": \"text\", \"name\": \"%s\", \"text\": \"%s\" }\n", name, text);
    return fclose(f);
}

int classic_make(const char *dir, const char *templates, const maker_options *o, a26_project *p, char *err, size_t errlen)
{
    const classic_game *g = classic_game_get(o->game);
    char path[2400], src[2400];
    int bg, pf, d = o->difficulty, a = o->levels >= 1 && o->levels <= 3 ? o->levels - 1 : 0, rc = 0, kb = project_classic(p);
    if (!g) { snprintf(err, errlen, "no such game"); return -1; }
    if (kb < g->min_kb) { snprintf(err, errlen, "%s needs a cartridge of %dk or more", g->name, g->min_kb); return -1; }
    if (g->superchip) p->superchip = 1;
    for (const char *t = o->title; *t; t++)
        if (!isalnum((unsigned char)*t) && !strchr(" !?-.:", *t)) { snprintf(err, errlen, "the title can have letters, digits and ! ? - . :"); return -1; }

    dir_make(dir);
    snprintf(path, sizeof path, "%s/assets", dir); dir_make(path);
    snprintf(path, sizeof path, "%s/src", dir); dir_make(path);
    snprintf(path, sizeof path, "%s/build", dir); dir_make(path);
    snprintf(src, sizeof src, "%s/classic/%s/src/game.c", templates, g->name);
    size_t n;
    char *code = file_read(src, &n);
    if (!code) { snprintf(err, errlen, "cannot read %s", src); return -1; }
    snprintf(path, sizeof path, "%s/src/game.c", dir);
    rc = file_write(path, code, n);
    free(code);
    if (rc) { snprintf(err, errlen, "cannot write in %s", dir); return -1; }

    /* the drawings: "hero", "enemy" and "item" in the code, whatever they are */
    if (g->hero && lib_write("sprite", o->hero, "hero", 0, dir)) { snprintf(err, errlen, "no sprite \"%s\" in the library (a26 library list)", o->hero); return -1; }
    if (g->enemy && lib_write("sprite", o->enemy, "enemy", 0, dir)) { snprintf(err, errlen, "no sprite \"%s\" in the library (a26 library list)", o->enemy); return -1; }
    if (g->item && lib_write("sprite", o->item, "item", 0, dir)) { snprintf(err, errlen, "no sprite \"%s\" in the library (a26 library list)", o->item); return -1; }
    if (g->makes && o->song[0] && lib_write("song", o->song, "theme", 0, dir)) { snprintf(err, errlen, "no song \"%s\" in the library (a26 library list)", o->song); return -1; }

    static const struct { const char *game, *sounds; } fx[] = {
        { "catch", "start pickup hit die" }, { "shooter", "start shoot explosion hit die" },
        { "duel", "start bounce coin win" }, { "climber", "start jump coin hit die" },
        { "maze", "start coin hit die win" }, { "bricks", "start bounce step hit die win" },
    };
    for (size_t i = 0; i < sizeof fx / sizeof fx[0]; i++) {
        char list[80];
        if (strcmp(fx[i].game, g->name)) continue;
        snprintf(list, sizeof list, "%s", fx[i].sounds);
        for (char *s = strtok(list, " "); s; s = strtok(NULL, " ")) rc |= lib_write("sfx", s, s, 0, dir);
    }

    maker_level_colors(o->colors, a, &bg, &pf);
    int bricks = 0;
    if (!strcmp(g->name, "catch")) rc |= write_pf(dir, "level", catch_pf[a], pf, "wall", 0);
    if (!strcmp(g->name, "shooter")) rc |= write_pf(dir, "level", shooter_pf[a], pf, "empty", 0);
    if (!strcmp(g->name, "duel")) rc |= write_pf(dir, "level", duel_pf[a], pf | 0x0A, "extend", 0);
    if (!strcmp(g->name, "climber")) rc |= write_pf(dir, "level", climber_pf[a], pf, "extend", 0);
    if (!strcmp(g->name, "bricks")) {
        rc |= write_pf(dir, "level", bricks_pf[a], pf | 0x0A, "wall", 1);
        for (int r = 0; r < ROWS; r++) for (int c = 0; c < 16; c++) bricks += bricks_pf[a][r][c] == 'X';
    }
    if (g->makes) {
        rc |= write_text(dir, "title", o->title[0] ? o->title : g->name);
        if (strcmp(g->name, "duel")) rc |= write_text(dir, "over", "OVER");
        else { rc |= write_text(dir, "one", "1 PLAY"); rc |= write_text(dir, "two", "2 PLAY"); }

        snprintf(path, sizeof path, "%s/src/options.h", dir);
        FILE *f = fopen(path, "w");
        if (!f) { snprintf(err, errlen, "cannot write in %s", dir); return -1; }
        int save = o->save && strcmp(g->name, "duel");
        fprintf(f, "/*\n * options.h - the numbers of this game. Change them and build again.\n *\n * %s\n */\n\n", A26_COPYRIGHT);
        if (strcmp(g->name, "duel")) fprintf(f, "#define LIVES       %d\n", 5 - d);
        if (strcmp(g->name, "maze")) fprintf(f, "#define BACKGROUND  0x%02X\n", bg);
        if (!strcmp(g->name, "catch")) fprintf(f, "#define FALL_SPEED  %d          /* sixteenths of a unit per frame, at the start */\n", 8 + d * 5);
        if (!strcmp(g->name, "shooter")) fprintf(f, "#define ENEMY_SPEED %d          /* sixteenths of a pixel per frame; each wave adds 3 */\n", 5 + d * 4);
        if (!strcmp(g->name, "duel"))
            fprintf(f, "#define WIN_POINTS  0x07       /* 0x10 is ten */\n#define BALL_SPEED  %d          /* 1: half a pixel more per frame */\n"
                       "#define CPU_SKILL   %d         /* 0 to 16: how often the computer moves */\n", d > 0, 7 + d * 3);
        if (!strcmp(g->name, "climber"))
            fprintf(f, "#define ENEMY_SPEED %d          /* sixteenths of a pixel every other frame */\n#define JUMP        18         /* frames going up */\n", 6 + d * 4);
        if (!strcmp(g->name, "maze")) {
            fprintf(f, "#define ENEMY_SPEED %d          /* sixteenths of a pixel every other frame */\n", 4 + d * 3);
            for (int r = 0; r < 4; r++) {
                char nm[8];
                int k = room_sets[a][r], rbg, rpf;
                snprintf(nm, sizeof nm, "room%d", r + 1);
                maker_level_colors(o->colors, r, &rbg, &rpf);
                rc |= write_pf(dir, nm, rooms[k], rpf, "extend", 0);
                fprintf(f, "#define ROOM_COLOR_%d 0x%02X\n#define ITEM_Y_%d     %d\n", r + 1, rbg, r + 1, room_item[k]);
            }
        }
        if (bricks) fprintf(f, "#define BRICKS      %d         /* in PF_LEVEL; a brick and its mirror image are one */\n", bricks);
        fprintf(f, "\n/* what happens besides the game: music and best score */\n#define GAME_INIT() do { %s%s } while (0)\n#define GAME_OVER() %s\n",
                o->song[0] ? "music_play(SONG_THEME);" : "", save ? (o->song[0] ? " best_load();" : "best_load();") : "",
                save ? "best_save()" : "do { } while (0)");
        if (strcmp(g->name, "duel"))
            fprintf(f, "#define SHOW_TITLE() %s\n", save ? "do { if (frame_count & 128) text_show(TEXT_TITLE); else { text_hide(); best_show(); } } while (0)" : "text_show(TEXT_TITLE)");
        fclose(f);
    }
    if (rc) { snprintf(err, errlen, "cannot write in %s", dir); return -1; }
    if (!strcmp(p->standard, "PAL")) maker_pal(dir);
    snprintf(path, sizeof path, "%s/project.toml", dir);
    return project_save(path, p);
}
