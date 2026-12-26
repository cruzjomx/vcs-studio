/*
 * maker.h - the game maker: a complete game from a few choices, without
 * code (a26 make, the first page of VCS Studio).
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef A26_MAKER_H
#define A26_MAKER_H
#include "util.h"

typedef struct {
    const char *name, *label, *desc;
    const char *hero, *enemy, *item;    /* suggested sprites; enemy, item NULL: not used */
    const char *song;
    int bats, paddles;                  /* 1: the hero can be a bat; it can be played with paddles */
} maker_game;

typedef struct {
    int game;                  /* index of maker_game_get() */
    char title[8];             /* title screen, up to 6 characters */
    char hero[24], enemy[24], item[24], song[24];     /* library names; song "" = none */
    int levels;                /* 1..5 */
    int difficulty;            /* 0 easy, 1 normal, 2 hard */
    int colors;                /* index of maker_colors[] */
    int two;                   /* one or two players together */
    int paddles;               /* paddles in place of the joystick, in games with a ball */
    int save;                  /* best scores in an AtariVox or SaveKey */
    unsigned seed;             /* mazes, ledges and positions */
} maker_options;

int maker_games(void);
const maker_game *maker_game_get(int i);
int maker_game_find(const char *name);
extern const char *const maker_difficulties[];         /* NULL at the end */
extern const char *const maker_colors[];               /* NULL at the end */
/* background and playfield color of level n in a color set */
void maker_level_colors(int colors, int level, int *bg, int *pf);
/* Fills o with the suggested choices of a game. */
void maker_defaults(maker_options *o, int game);
/* Writes project.toml and assets/ into dir (created if needed). p carries
 * the name and the TV standard. */
int maker_create(const char *dir, const maker_options *o, a26_project *p, char *err, size_t errlen);
/* NTSC colors to PAL ones, in the assets and the code of a new project. */
void maker_pal(const char *dir);

#endif
