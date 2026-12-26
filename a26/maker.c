/*
 * maker.c - the game maker.
 *
 * Every kind of game is a function that writes one scene per level from the
 * same few choices (hero, enemy, item, difficulty, colors). The result is an
 * ordinary project made only of assets: it opens in VCS Studio, where the
 * scene editor changes anything the maker decided.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <ctype.h>
#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "library.h"
#include "maker.h"
#include "pftemplates.h"

static const maker_game games[] = {
    { "maze", "Maze", "Collect everything in the maze, keep away from the guards", "smiley", "ghost", "gem", "happy" },
    { "invaders", "Invaders", "Shoot the formation before it lands", "ship", "invader", NULL, "tension" },
    { "platform", "Platform", "Run and jump from ledge to ledge to get everything", "runner", "slime", "coin", "adventure" },
    { "catch", "Catch", "Catch what falls, let the bad ones go by", "basket", "bomb", "apple", "happy" },
    { "hunt", "Hunt", "Shoot the enemies that come after you", "wizard", "bat", NULL, "tension" },
    { "survive", "Survive", "Stay alive among bouncing rocks until time runs out", "astronaut", "rock", NULL, "space" },
    { "river", "River", "Fly up the river, shoot what comes and mind the banks (scrolls)", "jet", "saucer", "star", "tension" },
    { "climb", "Climb", "Jump from ledge to ledge up a tower three screens high (scrolls)", "cat", "spider", "coin", "adventure" },
    { "duel", "Duel", "Two players, one arena: the first to five hits wins", "tank", NULL, NULL, "tension" },
    { "crossing", "Crossing", "Cross the traffic and get home", "frog", "truck", "house", "adventure" },
};

const char *const maker_difficulties[] = { "easy", "normal", "hard", NULL };
const char *const maker_colors[] = { "night", "ocean", "forest", "lava", "dusk", NULL };
static const unsigned char palette[5][5][2] = {        /* {background, playfield} per level */
    { { 0x00, 0x84 }, { 0x00, 0xC4 }, { 0x00, 0x54 }, { 0x00, 0x26 }, { 0x00, 0x44 } },
    { { 0x90, 0x98 }, { 0x90, 0xA8 }, { 0x80, 0x88 }, { 0xA0, 0x9A }, { 0x90, 0x78 } },
    { { 0xD0, 0xC6 }, { 0xD0, 0xD8 }, { 0xC0, 0x28 }, { 0xD0, 0xB6 }, { 0xD0, 0x16 } },
    { { 0x40, 0x34 }, { 0x40, 0x26 }, { 0x30, 0x46 }, { 0x40, 0x16 }, { 0x20, 0x38 } },
    { { 0x60, 0x68 }, { 0x50, 0x58 }, { 0x70, 0x76 }, { 0x60, 0x48 }, { 0x50, 0x66 } },
};

/* ---- PAL: the same names of colors have other numbers ------------------------ */
static int pal_hue(int h)
{
    static const unsigned char hue[16] = { 0, 2, 4, 4, 6, 8, 10, 12, 13, 11, 9, 7, 5, 3, 3, 2 };
    return hue[h & 15];
}

/* Rewrites the colors of a text: "0x1E" in the assets, COLOR(1, 7) in the
 * code, and 0x1E in the lines of options.h that name a color. */
static void pal_file(const char *path, int code)
{
    char *t = file_read(path, NULL);
    FILE *f = t ? fopen(path, "w") : NULL;
    int line_color = 0;
    if (!f) { free(t); return; }
    for (char *p = t; *p;) {
        unsigned v;
        int h, n = 0;
        if (p == t || p[-1] == '\n') {
            char l[200];
            snprintf(l, sizeof l, "%.*s", (int)strcspn(p, "\n"), p);
            line_color = strstr(l, "#define") && (strstr(l, "COLOR") || strstr(l, "BACKGROUND"));
        }
        if (!code && sscanf(p, "\"0x%2x\"%n", &v, &n) == 1 && n == 6) { fprintf(f, "\"0x%02X\"", pal_hue((int)v >> 4) << 4 | (v & 15)); p += n; continue; }
        if (code && line_color && sscanf(p, "0x%2x%n", &v, &n) == 1 && n == 4) { fprintf(f, "0x%02X", pal_hue((int)v >> 4) << 4 | (v & 15)); p += n; continue; }
        if (code && sscanf(p, "COLOR(%d,%n", &h, &n) == 1 && n) { fprintf(f, "COLOR(%d,", pal_hue(h)); p += n; continue; }
        fputc(*p++, f);
    }
    fclose(f);
    free(t);
}

void maker_pal(const char *dir)
{
    static const char *const sub[] = { "assets", "src" };
    for (int k = 0; k < 2; k++) {
        char path[1300];
        snprintf(path, sizeof path, "%s/%s", dir, sub[k]);
        DIR *d = opendir(path);
        struct dirent *e;
        while (d && (e = readdir(d))) {
            if (e->d_name[0] == '.') continue;
            snprintf(path, sizeof path, "%s/%s/%s", dir, sub[k], e->d_name);
            pal_file(path, k);
        }
        if (d) closedir(d);
    }
}

int maker_games(void) { return (int)(sizeof games / sizeof games[0]); }
const maker_game *maker_game_get(int i) { return i >= 0 && i < maker_games() ? &games[i] : NULL; }
int maker_game_find(const char *name)
{
    for (int i = 0; i < maker_games(); i++) if (!strcmp(games[i].name, name)) return i;
    return -1;
}

void maker_level_colors(int colors, int level, int *bg, int *pf)
{
    *bg = palette[colors % 5][level % 5][0];
    *pf = palette[colors % 5][level % 5][1];
}

void maker_defaults(maker_options *o, int game)
{
    const maker_game *g = maker_game_get(game);
    memset(o, 0, sizeof *o);
    o->game = game;
    for (int i = 0; i < 6 && g->name[i]; i++) o->title[i] = (char)toupper((unsigned char)g->name[i]);
    snprintf(o->hero, sizeof o->hero, "%s", g->hero);
    snprintf(o->enemy, sizeof o->enemy, "%s", g->enemy ? g->enemy : "");
    snprintf(o->item, sizeof o->item, "%s", g->item ? g->item : "");
    snprintf(o->song, sizeof o->song, "%s", g->song);
    o->levels = 3;
    o->difficulty = 1;
    o->seed = 1;
}

/* ---- one level --------------------------------------------------------------- */
static unsigned rng;
static int rnd(int n) { rng = rng * 1103515245u + 12345u; return (int)((rng >> 16) & 0x7FFF) % n; }

typedef struct {
    FILE *f;
    const maker_options *o;
    int level;                 /* 0.. */
    int hard;                  /* difficulty + level: grows along the game */
    int rows;                  /* visible lines */
    int hh, eh, ih;            /* sprite heights */
    int nact, nrule;
    int beside;                /* where the second player starts */
    char dir[1100];
} ctx;

static int sprite_height(const char *name)
{
    const lib_sprite *s = lib_sprite_get(lib_sprite_find(name));
    return s ? s->height : 8;
}

static void scene_head(ctx *c, const char *win, int top, int bottom, int left, int right, const char *playfield, int pf_y)
{
    int bg, pf;
    maker_level_colors(c->o->colors, c->level, &bg, &pf);
    fprintf(c->f, "{\n  \"type\": \"scene\",\n  \"name\": \"level%d\",\n  \"title\": \"%s\",\n", c->level + 1, c->o->title);
    if (!c->level) fprintf(c->f, "  \"start\": true,\n");
    if (c->level + 1 < c->o->levels) fprintf(c->f, "  \"next\": \"level%d\",\n", c->level + 2);
    fprintf(c->f, "  \"background\": \"0x%02X\",\n  \"pf_color\": \"0x%02X\",\n", bg, pf);
    if (playfield) fprintf(c->f, "  \"playfield\": \"%s\",\n  \"pf_y\": %d,\n", playfield, pf_y);
    fprintf(c->f, "  \"top\": %d,\n  \"bottom\": %d,\n  \"left\": %d,\n  \"right\": %d,\n  \"lives\": %d,\n  \"win\": \"%s\",\n",
            top, bottom, left, right, 5 - c->o->difficulty, win);
    if (!strcmp(games[c->o->game].name, "duel")) fprintf(c->f, "  \"players\": \"versus\",\n");
    else if (c->o->two) fprintf(c->f, "  \"players\": \"coop\",\n");
    if (c->o->save && !c->level) fprintf(c->f, "  \"save_scores\": true,\n");
    if (c->o->song[0]) fprintf(c->f, "  \"music\": \"song\",\n");
    fprintf(c->f, "  \"sfx\": { \"shoot\": \"shoot\", \"pickup\": \"pickup\", \"hit\": \"hit\", \"die\": \"die\", \"win\": \"win\", \"start\": \"start\" },\n");
}

/* extra: more members, starting with a comma, or "" */
static void actor(ctx *c, const char *name, const char *sprite, const char *behavior, const char *role, int x, int y, int speed, const char *extra)
{
    fprintf(c->f, "%s    { \"name\": \"%s\", \"sprite\": \"%s\", \"behavior\": \"%s\", \"role\": \"%s\", \"x\": %d, \"y\": %d, \"speed\": %d, \"animate\": true%s }",
            c->nact++ ? ",\n" : "  \"actors\": [\n", name, sprite, behavior, role, x, y, speed, extra);
    if (c->o->two && !strcmp(role, "hero")) {
        /* the second player starts beside the first one, in another color */
        char ex[200];
        snprintf(ex, sizeof ex, "%s, \"color\": \"0x9E\"", extra);
        actor(c, "hero2", sprite, behavior, "hero2", x + c->beside, y, speed, ex);
    }
}

static void rule(ctx *c, const char *body)
{
    fprintf(c->f, "%s    { %s }", c->nrule++ ? ",\n" : "\n  ],\n  \"rules\": [\n", body);
}

static int playfield(ctx *c, const char *tpl, const char *name, uint64_t *rows, int *rh)
{
    char path[1400];
    int n = pft_make(pft_find(tpl), 0, c->o->seed * 7 + (unsigned)c->level * 31 + 1, rows, rh);
    snprintf(path, sizeof path, "%s/assets/%s.json", c->dir, name);
    return n < 0 ? -1 : pft_write_json(path, name, 0, rows, n, *rh);
}

/* ---- kinds of games ---------------------------------------------------------- */
static int make_maze(ctx *c)
{
    uint64_t rows[64];
    int rh, used[7][10] = { { 0 } }, n = 0;
    static const int cx[7] = { 22, 38, 54, 76, 98, 114, 130 };    /* corridor centers, mirrored */
    char pf[24];
    snprintf(pf, sizeof pf, "maze%d", c->level + 1);
    if (playfield(c, "maze", pf, rows, &rh)) return -1;
    scene_head(c, "collect_all", 20, 176, 20, 140, pf, 16);
#define CELL_Y(r, h) (20 + 16 * (r) + (12 - (h)) / 2)
    actor(c, "hero", "hero", "player", "hero", cx[0], CELL_Y(0, c->hh), 1, "");
    used[0][0] = 1;
    int items = 6 + c->level * 2, guards = 2 + c->hard;
    if (items > 10) items = 10;
    if (guards > 4) guards = 4;
    while (n < items) {
        int x = rnd(7), y = rnd(10);
        if (used[x][y]) continue;
        used[x][y] = 1;
        char nm[24];
        snprintf(nm, sizeof nm, "item%d", ++n);
        actor(c, nm, "item", "static", "item", cx[x], CELL_Y(y, c->ih), 1, "");
    }
    for (n = 0; n < guards;) {
        int x = rnd(7), y = 3 + rnd(7);
        if (used[x][y]) continue;
        used[x][y] = 2;
        char nm[24];
        snprintf(nm, sizeof nm, "guard%d", ++n);
        /* from the second level on, or on hard, one of them hunts */
        actor(c, nm, "enemy", n == 1 && c->hard > 1 ? "chase" : "random", "enemy", cx[x], CELL_Y(y, c->eh), 1,
              n == 1 && c->hard > 1 ? ", \"color\": \"0x3A\"" : "");
    }
    return 0;
}

static int make_invaders(ctx *c)
{
    int lines = 2 + (c->hard + 1) / 2, per = 6;
    if (lines > 3 - c->o->two) lines = 3 - c->o->two;      /* the ARM draws two ships and their shots too */
    scene_head(c, "destroy_all", 14, c->rows - 14, 8, 152, NULL, 0);
    actor(c, "hero", "hero", "player_h", "hero", 76, c->rows - 16 - c->hh, 2, ", \"shoot\": \"up\"");
    static const int tint[3] = { 0x5A, 0xCA, 0x3A };
    for (int r = 0; r < lines; r++) {
        char nm[24], ex[160];
        snprintf(nm, sizeof nm, "row%d", r + 1);
        snprintf(ex, sizeof ex, ", \"count\": %d, \"sx\": 16, \"sy\": 0, \"points\": %d, \"shoot\": \"down\", \"fire_rate\": %d%s",
                 per, 10 * (lines - r), 1 + (c->hard > 2) + c->o->two, "");
        if (r) snprintf(ex + strlen(ex), sizeof ex - strlen(ex), ", \"color\": \"0x%02X\"", tint[r]);
        actor(c, nm, "enemy", "march", "enemy", 12, 22 + c->level * 6 + r * (c->eh + 8), 1 + c->hard / 2, ex);
    }
    rule(c, "\"when\": \"score\", \"n\": 500, \"do\": \"add_lives\", \"value\": 1");
    return 0;
}

static int make_platform(ctx *c)
{
    uint64_t rows[64];
    int rh, guards = 0, items = 0;
    char pf[24];
    snprintf(pf, sizeof pf, "ledges%d", c->level + 1);
    if (playfield(c, "ledges", pf, rows, &rh)) return -1;
    scene_head(c, "collect_all", 14, 176, 16, 144, pf, 16);
    actor(c, "hero", "hero", "platform", "hero", 18, 176 - c->hh, 1 + (c->o->difficulty < 2), "");
    int want = 1 + c->hard;
    if (want > 4) want = 4;
    for (int r = 17; r > 3; r -= 3) {
        int from = 0;
        while (from < 16 && !((rows[r] >> (15 - from)) & 1)) from++;
        int x = 16 + from * 4 + 10, y = 16 + r * 8;       /* middle of the ledge */
        char nm[24];
        for (int side = 0; side < 2 && items < 10 - 2 * c->o->two; side++) {
            snprintf(nm, sizeof nm, "item%d", ++items);
            actor(c, nm, "item", "static", "item", side ? 152 - x : x, y - c->ih, 1, "");
        }
        if (guards < want && r < 17) {
            snprintf(nm, sizeof nm, "guard%d", ++guards);
            actor(c, nm, "enemy", "patrol_h", "enemy", (guards & 1) ? 152 - x : x, y - c->eh, 1, "");
        }
    }
    return 0;
}

static int make_catch(ctx *c)
{
    char body[160];
    int goal = 100 * (c->level + 1) * (c->level + 2) / 2, speed = 1 + c->hard / 2;
    if (speed > 4) speed = 4;
    scene_head(c, "score", 14, c->rows - 12, 8, 152, NULL, 0);
    fprintf(c->f, "  \"win_score\": %d,\n", goal);
    actor(c, "hero", "hero", "player_h", "hero", 76, c->rows - 14 - c->hh, 3, "");
    actor(c, "goods", "item", "fall", "item", 40, 16, speed, ", \"count\": 3, \"sx\": 34, \"sy\": 44, \"points\": 10, \"respawn\": true");
    snprintf(body, sizeof body, ", \"count\": %d, \"sx\": 50, \"sy\": 30, \"respawn\": true", 1 + (c->hard > 1) + (c->hard > 3));
    actor(c, "bads", "enemy", "fall", "enemy", 24, 34, speed, body);
    snprintf(body, sizeof body, "\"when\": \"score\", \"n\": %d, \"do\": \"faster\", \"target\": \"goods\", \"value\": 1", goal - 50);
    rule(c, body);
    snprintf(body, sizeof body, "\"when\": \"score\", \"n\": %d, \"do\": \"message\", \"text\": \"FASTER\"", goal - 50);
    rule(c, body);
    return 0;
}

static int make_hunt(ctx *c)
{
    static const char *const kinds[5] = { "arena", "rooms", "border", "arena", "rooms" };
    uint64_t rows[64];
    int rh, n = 3 + c->hard;
    char pf[24];
    if (n > 8) n = 8;
    snprintf(pf, sizeof pf, "place%d", c->level + 1);
    if (playfield(c, kinds[c->level % 5], pf, rows, &rh)) return -1;
    scene_head(c, "destroy_all", 24, 176, 20, 140, pf, 16);
    actor(c, "hero", "hero", "player", "hero", 60, 118, 1 + (c->o->difficulty < 2), ", \"shoot\": \"facing\"");
    static const int px[8] = { 24, 126, 24, 126, 56, 94, 24, 126 }, py[8] = { 32, 32, 160, 160, 32, 32, 60, 60 };
    for (int i = 0; i < n; i++) {
        char nm[24], ex[96];
        snprintf(nm, sizeof nm, "enemy%d", i + 1);
        snprintf(ex, sizeof ex, ", \"points\": 25%s", c->hard > 2 && i == 0 ? ", \"hits\": 3, \"color\": \"0x3A\"" : "");
        actor(c, nm, "enemy", i & 1 ? "random" : "chase", "enemy", px[i], py[i], 1, ex);
    }
    return 0;
}

static int make_survive(ctx *c)
{
    int n = 3 + c->hard;
    if (n > 8) n = 8;
    scene_head(c, "time", 14, c->rows - 14, 8, 152, NULL, 0);
    fprintf(c->f, "  \"time\": %d,\n", 20 + 5 * c->level);
    actor(c, "hero", "hero", "player", "hero", 76, 90, 2, ", \"shoot\": \"facing\"");
    for (int i = 0; i < n; i++) {
        char nm[24], ex[96];
        static const int px[8] = { 12, 136, 20, 128, 70, 90, 12, 136 }, py[8] = { 20, 30, 150, 140, 18, 156, 80, 100 };
        snprintf(nm, sizeof nm, "rock%d", i + 1);
        snprintf(ex, sizeof ex, ", \"points\": 25, \"respawn\": true%s", i & 1 ? ", \"sx\": -16" : "");
        actor(c, nm, "enemy", "bounce", "enemy", px[i], py[i], 1 + (c->hard > 3 && i < 3), ex);
    }
    rule(c, "\"when\": \"time_left\", \"n\": 5, \"do\": \"message\", \"text\": \"HOLD ON\"");
    return 0;
}

static int make_crossing(ctx *c)
{
    int bottom = c->rows - 14, lanes = 5, gap = (bottom - 14 - c->ih - 8 - c->hh - 8) / lanes;
    scene_head(c, "goal", 14, bottom, 8, 152, NULL, 0);
    actor(c, "hero", "hero", "player", "hero", 76, bottom - c->hh, 1, "");
    actor(c, "home", "item", "static", "goal", 76, 14, 1, "");
    for (int i = 0; i < lanes; i++) {
        char nm[24], ex[128];
        int speed = 1 + ((i + c->level) % 3 == 0) + (c->hard > 2 && i == 2);
        snprintf(nm, sizeof nm, "lane%d", i + 1);
        snprintf(ex, sizeof ex, ", \"count\": %d, \"sx\": %d, \"sy\": 0, \"color\": \"0x%02X\"",
                 2 + (c->hard > 1 && (i & 1)), i & 1 ? -40 : 40, (0x18 + i * 0x20) & 0xFE);
        actor(c, nm, "enemy", "patrol_h", "enemy", i & 1 ? 130 : 20, 14 + c->ih + 8 + i * gap + (gap - c->eh) / 2, speed, ex);
    }
    return 0;
}

/* A map drawn here: rows of 16 columns, mirrored on the right half */
static int map(ctx *c, const char *name, const uint64_t *rows, int n, int row_height)
{
    char path[1400];
    snprintf(path, sizeof path, "%s/assets/%s.json", c->dir, name);
    return pft_write_json(path, name, 0, rows, n, row_height);
}

static int make_river(ctx *c)
{
    uint64_t rows[64];
    int n = 48 + 4 * c->level, bank = 2, enemies = 0, items = 0;       /* rows of 16 lines: four to six screens */
    char pf[24], nm[24], ex[128];
    snprintf(pf, sizeof pf, "river%d", c->level + 1);
    /* the banks move in and out; now and then an island in the middle */
    for (int r = n - 1; r >= 0; r--) {
        if (r > n - 12) bank = 2;
        else if (r & 1) { bank += rnd(3) - 1; if (bank < 1) bank = 1; if (bank > 5) bank = 5; }
        rows[r] = 0xFFFF & ~(0xFFFFu >> bank);
        if (r < n - 14 && r % 9 == 0 && bank < 5) rows[r] |= 0x3;
    }
    if (map(c, pf, rows, n, 16)) return -1;
    scene_head(c, "reach_end", 14, c->rows - 14, 16, 144, pf, 0);
    fprintf(c->f, "  \"pf0\": \"0xC0\",\n  \"scroll\": \"up\",\n  \"scroll_speed\": %d,\n", 6 + 2 * c->hard);
    actor(c, "hero", "hero", "player", "hero", 72, n * 16 - 30, 1 + (c->o->difficulty < 2), ", \"shoot\": \"up\"");
    int start = n * 16 - 210, step = start / (21 - c->o->two);
    if (step < 46) step = 46;           /* the ARM has about four of them per screen */
    for (int y = start; y > 16 && c->nact < 24; y -= step) {
        int r = y / 16, free = 0;       /* columns of land at this height */
        while (free < 14 && ((rows[r] | rows[r + 1]) >> (15 - free) & 1)) free++;
        int left = 16 + free * 4 + 4, x = rnd(2) ? left : 152 - left;
        if (++enemies % 4 == 0) {
            snprintf(nm, sizeof nm, "item%d", ++items);
            actor(c, nm, "item", "static", "item", x, y, 1, ", \"points\": 50");
            continue;
        }
        snprintf(nm, sizeof nm, "enemy%d", enemies - items);
        snprintf(ex, sizeof ex, ", \"points\": 25%s", c->hard > 1 && enemies % 3 == 0 ? ", \"shoot\": \"down\", \"fire_rate\": 3" : "");
        actor(c, nm, "enemy", "patrol_h", "enemy", x, y, 1, ex);
    }
    return 0;
}

static int make_climb(ctx *c)
{
    uint64_t rows[64] = { 0 };
    int n = 40 + 4 * c->level, guards = 0, items = 0, k = 0;
    if (n > 58) n = 58;
    char pf[24], nm[24];
    snprintf(pf, sizeof pf, "tower%d", c->level + 1);
    /* ledges three rows apart, at the sides and in the middle by turns */
    for (int r = n - 4; r > 3; r -= 3, k++) rows[r] = k & 1 ? 0x07FFu >> rnd(2) : 0xFFFF & ~(0xFFFFu >> (8 + rnd(2)));
    rows[n - 1] = 0xFFFF;               /* the ground */
    if (map(c, pf, rows, n, 8)) return -1;
    scene_head(c, "goal", 14, c->rows - 14, 16, 144, pf, 0);
    fprintf(c->f, "  \"scroll\": \"follow\",\n");
    actor(c, "hero", "hero", "platform", "hero", 24, (n - 1) * 8 - c->hh, 1 + (c->o->difficulty < 2), "");
    int last = 0;
    k = 0;
    for (int r = n - 4; r > 3; r -= 3, k++) {
        int middle = k & 1, side = rnd(2);
        last = r;
        if (k && k % 2 == 0 && items < 8) {
            snprintf(nm, sizeof nm, "item%d", ++items);
            actor(c, nm, "item", "static", "item", side ? 128 : 24, r * 8 - c->ih, 1, "");
        } else if (middle && k > 1 && (c->hard > 1 || k % 4 == 3) && guards < 6) {
            snprintf(nm, sizeof nm, "guard%d", ++guards);
            actor(c, nm, "enemy", "patrol_h", "enemy", side ? 92 : 60, r * 8 - c->eh, 1, "");
        }
    }
    int middle = rows[last] & 1;
    actor(c, "home", "item", "static", "goal", middle ? 76 : 24, last * 8 - c->ih, 1, ", \"color\": \"0x1E\"");
    return 0;
}

static int make_duel(ctx *c)
{
    static const char *const kinds[5] = { "arena", "rooms", "border", "arena", "rooms" };
    uint64_t rows[64];
    int rh, slow = c->o->difficulty == 2;
    char pf[24];
    snprintf(pf, sizeof pf, "place%d", c->level + 1);
    if (playfield(c, kinds[c->level % 5], pf, rows, &rh)) return -1;
    scene_head(c, "score", 24, 176, 20, 140, pf, 16);
    /* the score goes on from level to level */
    fprintf(c->f, "  \"win_score\": %d,\n", 5 * (c->level + 1));
    actor(c, "hero", "hero", "player", "hero", 24, 32, 2 - slow, ", \"shoot\": \"facing\", \"points\": 1");
    actor(c, "hero2", "hero", "player", "hero2", 126, 158, 2 - slow, ", \"shoot\": \"facing\", \"points\": 1, \"color\": \"0x9E\"");
    return 0;
}

/* ---- the project ------------------------------------------------------------- */
int maker_create(const char *dir, const maker_options *o, a26_project *p, char *err, size_t errlen)
{
    static int (*const make[])(ctx *) = { make_maze, make_invaders, make_platform, make_catch, make_hunt, make_survive, make_river, make_climb, make_duel, make_crossing };
    const maker_game *g = maker_game_get(o->game);
    char path[1200];
    if (!g) { snprintf(err, errlen, "no such game"); return -1; }
    if (o->levels < 1 || o->levels > 5 || o->difficulty < 0 || o->difficulty > 2) { snprintf(err, errlen, "levels 1..5, difficulty easy, normal or hard"); return -1; }
    snprintf(path, sizeof path, "%s/assets", dir);
    if (dir_make(path)) { snprintf(err, errlen, "cannot create %s", path); return -1; }
    snprintf(path, sizeof path, "%s/build", dir);
    dir_make(path);
    snprintf(path, sizeof path, "%s/src", dir);
    dir_make(path);

    const char *want[3][2] = { { "hero", o->hero }, { "enemy", g->enemy ? o->enemy : NULL }, { "item", g->item ? o->item : NULL } };
    for (int i = 0; i < 3; i++)
        if (want[i][1] && lib_write("sprite", want[i][1], want[i][0], 0, dir)) {
            snprintf(err, errlen, "no sprite named \"%s\" in the library (a26 library list)", want[i][1]);
            return -1;
        }
    static const char *const snd[] = { "shoot", "pickup", "hit", "die", "win", "start" };
    for (int i = 0; i < 6; i++) if (lib_write("sfx", snd[i], snd[i], 0, dir)) { snprintf(err, errlen, "cannot write the sounds"); return -1; }
    if (o->song[0] && lib_write("song", o->song, "song", 0, dir)) { snprintf(err, errlen, "no song named \"%s\" in the library", o->song); return -1; }

    ctx c;
    memset(&c, 0, sizeof c);
    maker_options own = *o;
    int duel = !strcmp(g->name, "duel");
    if (duel) own.two = own.save = 0;           /* always two; nothing to keep */
    o = &own;
    c.o = o;
    c.beside = 16;
    c.rows = p->lines - 1;
    c.hh = sprite_height(o->hero);
    c.eh = g->enemy ? sprite_height(o->enemy) : 8;
    c.ih = g->item ? sprite_height(o->item) : 8;
    snprintf(c.dir, sizeof c.dir, "%s", dir);
    for (c.level = 0; c.level < o->levels; c.level++) {
        rng = o->seed * 2654435761u + (unsigned)c.level;
        c.hard = o->difficulty + c.level;
        c.nact = c.nrule = 0;
        snprintf(path, sizeof path, "%s/assets/level%d.json", dir, c.level + 1);
        if (!(c.f = fopen(path, "w"))) { snprintf(err, errlen, "cannot write %s", path); return -1; }
        int r = make[o->game](&c);
        fprintf(c.f, "\n  ]\n}\n");
        if (fclose(c.f) || r) { snprintf(err, errlen, "cannot write the levels in %s", dir); return -1; }
    }
    if (!strcmp(p->standard, "PAL")) maker_pal(dir);
    p->avox = 0;
    p->user_display = 0;
    p->missiles = 1;
    p->asym = p->line_colors = 0;
    p->max_sprites = 18;
    snprintf(path, sizeof path, "%s/project.toml", dir);
    if (project_save(path, p)) { snprintf(err, errlen, "cannot write %s", path); return -1; }
    return 0;
}
