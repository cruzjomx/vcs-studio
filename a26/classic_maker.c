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
    { "blank", "Empty", "One thing to move and one to touch, in 40 lines of C", "smiley", NULL, "gem", "", 4, 0, 0, 0, 0 },
    { "catch", "Catch", "Catch what falls, let the bad ones go by", "basket", "bomb", "apple", "", 4, 0, 1, 0, 0 },
    { "shooter", "Shooter", "Three invaders at a time, shields, and wave after wave", "ship", "invader", NULL, "", 4, 0, 1, 0, 0 },
    { "duel", "Duel", "One ball and two players; SELECT: the computer or a friend", "paddle", "paddle", NULL, "", 4, 0, 1, 1, 0 },
    { "climber", "Climber", "Jump from ledge to ledge, take the treasure, mind the enemy", "runner", "bat", "coin", "adventure", 8, 0, 1, 0, 0 },
    { "maze", "Maze", "Four rooms, a treasure in each one and a ghost", "knight", "ghost", "gem", "tension", 8, 0, 1, 0, 0 },
    { "bricks", "Bricks", "Break the wall: the playfield lives in the Superchip", "bat-wide", NULL, NULL, "", 8, 1, 1, 1, 0 },
    { "race", "Race", "Five lanes of traffic: overtake, faster and faster", "racer", "sedan", "tree", "", 4, 0, 1, 0, 10 },
    { "dots", "Dots", "Seven corridors, 42 dots and the ghosts", "smiley", "ghost", "cherry", "", 8, 1, 1, 0, 8 },
    { "quest", "Quest", "Nine rooms, two gates and their keys, and a treasure", "knight", "skull", "chest", "adventure", 8, 0, 1, 0, 0 },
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
    if (!strcmp(g->name, "dots")) o->colors = 1;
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

/* Race: the grass, the road and the grass. The line of the road is the ball. */
static const char *const race_pf[3][ROWS] = {
    { F, F, F, E, E, E, E, E, E, E, E, E, E, E, E, E, E, E, F, F, F, F },
    { F, F, "XX..XX..XX..XX..", E, E, E, E, E, E, E, E, E, E, E, E, E, E, E, "XX..XX..XX..XX..", F, F, F },
    { "X.XXX.XXXX.XX.XX", "XXXXXXXXXXXXXXXX", F, E, E, E, E, E, E, E, E, E, E, E, E, E, E, E, F, "XXX...XXX...XXX.", "XX.....X.....X..", "X..............." },
};

/* Dots: seven corridors of two rows with a wall between them. The one of the
 * middle is open: who leaves by one side comes back by the other. */
#define B1 "XX...XXXXX...XXX"
#define B2 "XXXXXX...XXXXXXX"
#define B3 "XX...XXXXXXXX..."
#define B4 "XXXX...XXXXXX..."
#define B5 "X...XXXXX...XXXX"
#define V  "X......X........"
static const char *const dots_pf[3][ROWS] = {
    { F, W, W, B1, W, W, B2, W, W, B3, E, E, B3, W, W, B2, W, W, B1, W, W, F },
    { F, W, W, B1, V, V, B1, W, W, B3, E, E, B3, W, W, B1, V, V, B1, W, W, F },
    { F, W, W, B4, W, W, B5, W, W, B4, E, E, B5, W, W, B4, W, W, B5, W, W, F },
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
    fprintf(f, "{\n  \"type\": \"playfield\",\n  \"name\": \"%s\",\n%s  \"row_height\": %d,\n  \"margin\": \"%s\",\n  \"color\": \"0x%02X\",\n",
            name, strlen(rows[0]) == 32 ? "  \"width\": 32,\n" : "", CLASSIC_PF_LINES, margin, color);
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

/* ---- quest: a map of 3 x 3 rooms ------------------------------------------- */
#define QROOMS 9
typedef struct {
    char open[QROOMS][4];               /* doors: left, right, up, down */
    int first, gate_room[2], gate_side[2], key_room[2], last;
} quest_map;

static unsigned roll(unsigned *s) { *s = *s * 1103515245u + 12345u; return *s >> 16 & 0x7FFF; }
static int next_room(int r, int side)
{
    static const int step[4] = { -1, 1, -3, 3 };
    if ((side == 0 && r % 3 == 0) || (side == 1 && r % 3 == 2) || (side == 2 && r < 3) || (side == 3 && r > 5)) return -1;
    return r + step[side];
}

/* How far each room is from r without going through the closed gates */
static void distances(const quest_map *m, int r, int gates, int *d)
{
    int queue[QROOMS], a = 0, b = 0;
    for (int i = 0; i < QROOMS; i++) d[i] = -1;
    d[r] = 0;
    queue[b++] = r;
    while (a < b) {
        int q = queue[a++];
        for (int s = 0; s < 4; s++) {
            int n = next_room(q, s), closed = 0;
            for (int g = 0; g < gates; g++) closed |= (m->gate_room[g] == q && m->gate_side[g] == s) || (m->gate_room[g] == n && m->gate_side[g] == (s ^ 1));
            if (n < 0 || closed || !m->open[q][s] || d[n] >= 0) continue;
            d[n] = d[q] + 1;
            queue[b++] = n;
        }
    }
}

/* A tree of doors; the treasure is in the farthest room, the second gate in
 * its door and the first one on the way there. Each key is as far as it can be
 * on the near side of its gate, so the game can always be finished. */
static int quest_try(quest_map *m, unsigned *seed)
{
    int seen[QROOMS] = { 0 }, n = 1, d[QROOMS], path[QROOMS], len = 0;
    memset(m, 0, sizeof *m);
    m->first = (int)(roll(seed) % QROOMS);
    seen[m->first] = 1;
    while (n < QROOMS) {
        int r = (int)(roll(seed) % QROOMS), s = (int)(roll(seed) & 3), to = next_room(r, s);
        if (!seen[r] || to < 0 || seen[to]) continue;
        m->open[r][s] = m->open[to][s ^ 1] = 1;
        seen[to] = 1;
        n++;
    }
    distances(m, m->first, 0, d);
    for (int i = 0; i < QROOMS; i++) if (d[i] > d[m->last]) m->last = i;
    if (d[m->last] < 4) return -1;
    for (int r = m->last; ; ) {
        path[len++] = r;
        if (r == m->first) break;
        for (int s = 0; s < 4; s++) { int to = next_room(r, s); if (to >= 0 && m->open[r][s] && d[to] == d[r] - 1) { r = to; break; } }
    }
    /* gates are in the doors of the sides, which the ball can close */
    int k = 1;
    for (int i = 1; i < len && k >= 0; i++) {
        int s = path[i - 1] - path[i];
        if (s != 1 && s != -1) { if (i == 1) return -1; continue; }
        if (k == 0 && i < 3) continue;                  /* a room at least between them */
        m->gate_room[k] = path[i];
        m->gate_side[k--] = s > 0;
    }
    if (k >= 0) return -1;
    distances(m, m->first, 2, d);
    int far = m->first;
    for (int i = 0; i < QROOMS; i++) if (d[i] > d[far]) far = i;
    if (far == m->first) return -1;
    m->key_room[0] = far;
    distances(m, m->gate_room[0] + (m->gate_side[0] ? 1 : -1), 2, d);
    far = -1;
    for (int i = 0; i < QROOMS; i++) if (d[i] >= 0 && (far < 0 || d[i] > d[far])) far = i;
    m->key_room[1] = far;
    return 0;
}

/* What fills the corners of a room; the third and fourth column of the second
 * and third rows are always free: things are there. */
static const char *const corner[6][5] = {
    { "XXXXXX..", "X.......", "X.......", "X.......", "........" },
    { "XXXXXXXX", ".......X", ".......X", ".......X", "........" },
    { ".XX..XX.", ".XX..XX.", "........", ".XX..XX.", ".XX..XX." },
    { "XXXXXXXX", "........", "........", "........", "XX....XX" },
    { "........", "........", "........", "........", "........" },
    { "X......X", "X......X", "X......X", "X......X", "XX....XX" },
};

static int write_quest(const char *dir, const maker_options *o, int arena, FILE *f)
{
    static const int cx[4] = { 3, 21, 3, 21 }, cy[4] = { 3, 3, 14, 14 };
    static const char *const what[] = { "THINGS", "THING_X", "THING_Y", "GATES", "GATE_X", "ROOM_COLORS" };
    int table[6][QROOMS] = { { 0 } }, rc = 0;
    unsigned seed = o->seed * 7919u + (unsigned)arena * 104729u;
    quest_map m;
    while (quest_try(&m, &seed)) ;
    for (int r = 0; r < QROOMS; r++) {
        char rows[ROWS][33], name[8];
        const char *p[ROWS];
        int bg, pf, at = (int)(roll(&seed) & 3), any = (int)(roll(&seed) % 6);
        for (int y = 0; y < ROWS; y++) {
            for (int x = 0; x < 32; x++) rows[y][x] = y == 0 || y == ROWS - 1 || x == 0 || x == 31 ? 'X' : '.';
            rows[y][32] = 0;
            p[y] = rows[y];
            if (y >= 9 && y < 13) { if (m.open[r][0]) rows[y][0] = '.'; if (m.open[r][1]) rows[y][31] = '.'; }
        }
        for (int x = 13; x < 19; x++) { if (m.open[r][2]) rows[0][x] = '.'; if (m.open[r][3]) rows[ROWS - 1][x] = '.'; }
        for (int q = 0; q < 4; q++) {
            const char *const *c = corner[(any + q * (1 + arena)) % 6];
            for (int y = 0; y < 5; y++) memcpy(&rows[cy[q] + y][cx[q]], c[y], 8);
        }
        maker_level_colors(o->colors, r, &bg, &pf);
        snprintf(name, sizeof name, "room%d", r + 1);
        rc |= write_pf(dir, name, p, pf, "extend", 0);
        table[0][r] = r == m.key_room[0] ? 1 : r == m.key_room[1] ? 2 : r == m.last ? 4 : 0;
        table[1][r] = 16 + (cx[at] + 3) * 4;
        table[2][r] = (cy[at] + 1) * 4;
        for (int g = 0; g < 2; g++) if (m.gate_room[g] == r) { table[3][r] = g + 1; table[4][r] = m.gate_side[g] ? 136 : 16; }
        table[5][r] = bg;
    }
    fprintf(f, "\n/* the map: a number per room */\n#define FIRST_ROOM  %d\n", m.first);
    for (int t = 0; t < 6; t++) {
        fprintf(f, "#define %-11s { ", what[t]);
        for (int r = 0; r < QROOMS; r++) fprintf(f, t == 5 ? "%s0x%02X" : "%s%d", r ? ", " : "", table[t][r]);
        fprintf(f, " }\n");
    }
    return rc;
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
    const char *who[3] = { o->hero, g->enemy ? o->enemy : "", g->item ? o->item : "" };
    for (int i = 0; i < 3; i++) {
        int k = lib_sprite_find(who[i]);
        if (k >= 0 && g->max_rows && lib_sprite_get(k)->height > g->max_rows) {
            snprintf(err, errlen, "\"%s\" is %d rows high, and in %s things have up to %d", who[i], lib_sprite_get(k)->height, g->name, g->max_rows);
            return -1;
        }
    }
    if (o->paddles && !g->paddles) { snprintf(err, errlen, "paddles are for duel and bricks"); return -1; }
    if (o->paddles) strcpy(p->controllers, "paddles");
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
        { "race", "start coin explosion die" }, { "dots", "start step coin hit die win" }, { "quest", "start coin alarm hit die win" },
    };
    for (size_t i = 0; i < sizeof fx / sizeof fx[0]; i++) {
        char list[80];
        if (strcmp(fx[i].game, g->name)) continue;
        snprintf(list, sizeof list, "%s", fx[i].sounds);
        for (char *s = strtok(list, " "); s; s = strtok(NULL, " ")) rc |= lib_write("sfx", s, s, 0, dir);
    }

    /* two drawings that are always the same: the other car, and the keys */
    if (!strcmp(g->name, "race")) rc |= lib_write("sprite", "truck", "truck", 0, dir);
    if (!strcmp(g->name, "quest")) rc |= lib_write("sprite", "key", "key", 0, dir);
    if (!strcmp(g->name, "dots")) {
        snprintf(path, sizeof path, "%s/assets/dot.json", dir);
        FILE *f = fopen(path, "w");
        if (!f) rc = -1;
        else {
            fprintf(f, "{\n  \"type\": \"sprite\",\n  \"name\": \"dot\",\n  \"color\": \"0x1E\",\n  \"frames\": [[ \"...XX...\", \"...XX...\", \"........\", \"........\", \"........\" ]]\n}\n");
            fclose(f);
        }
    }

    maker_level_colors(o->colors, a, &bg, &pf);
    int bricks = 0;
    if (!strcmp(g->name, "catch")) rc |= write_pf(dir, "level", catch_pf[a], pf, "wall", 0);
    if (!strcmp(g->name, "shooter")) rc |= write_pf(dir, "level", shooter_pf[a], pf, "empty", 0);
    if (!strcmp(g->name, "duel")) rc |= write_pf(dir, "level", duel_pf[a], pf | 0x0A, "extend", 0);
    if (!strcmp(g->name, "climber")) rc |= write_pf(dir, "level", climber_pf[a], pf, "extend", 0);
    if (!strcmp(g->name, "race")) rc |= write_pf(dir, "level", race_pf[a], (pf & 0xF0) | 6, "extend", 0);
    if (!strcmp(g->name, "dots")) rc |= write_pf(dir, "level", dots_pf[a], pf, "extend", 0);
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
        if (strcmp(g->name, "maze") && strcmp(g->name, "quest")) fprintf(f, "#define BACKGROUND  0x%02X\n", bg);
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
        if (!strcmp(g->name, "race"))
            fprintf(f, "#define TOP_SPEED   %d         /* sixteenths of a pixel per frame; every 16 cars it adds 4 */\n"
                       "#define TRAFFIC     %d          /* 0 to 8: how many places have a car */\n", 36 + d * 6, 4 + d);
        if (!strcmp(g->name, "dots"))
            fprintf(f, "#define ENEMIES     %d          /* 1 to 3 */\n#define ENEMY_SPEED %d          /* sixteenths of a pixel per frame; each screen adds 3 */\n", d ? 3 : 2, 6 + d * 3);
        if (!strcmp(g->name, "quest")) {
            int h = lib_sprite_find(o->hero), e = lib_sprite_find(o->enemy);
            fprintf(f, "#define ENEMY_SPEED %d          /* sixteenths of a pixel per frame; each treasure adds 3 */\n"
                       "#define HERO_COLOR  0x%02X       /* with 32 columns, players have one color */\n#define ENEMY_COLOR 0x%02X\n",
                    4 + d * 2, lib_sprite_get(h)->color[0], lib_sprite_get(e)->color[0]);
            rc |= write_quest(dir, o, a, f);
        }
        if (!strcmp(g->name, "bricks"))
            fprintf(f, o->paddles ? "\n/* the bat follows the paddle */\n#define MOVE_BAT() do { if (paddle(0) < 33) obj_x[0] = 17; else if (paddle(0) > 142) obj_x[0] = 127; \\\n"
                                    "                        else obj_x[0] = paddle(0) - 16; } while (0)\n\n"
                                  : "\n/* the bat follows the joystick */\n#define MOVE_BAT() do { if (joy_left(0) && obj_x[0] > 17) obj_x[0] = obj_x[0] - 2; \\\n"
                                    "                        if (joy_right(0) && obj_x[0] < 127) obj_x[0] = obj_x[0] + 2; } while (0)\n\n");
        if (!strcmp(g->name, "duel"))
            fprintf(f, o->paddles ? "\n/* bat p follows paddle p: both are in the left port */\n#define MOVE_BAT(p) do { obj_y[p] = TOP; if (paddle(p) > 40) obj_y[p] = (paddle(p) >> 1) - 16; \\\n"
                                    "                         if (obj_y[p] > BOTTOM - BAT) obj_y[p] = BOTTOM - BAT; } while (0)\n"
                                  : "\n/* bat p follows joystick p */\n#define MOVE_BAT(p) do { if (joy_up(p) && obj_y[p] > TOP) obj_y[p]--; \\\n"
                                    "                         if (joy_down(p) && obj_y[p] < BOTTOM - BAT) obj_y[p]++; } while (0)\n");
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
