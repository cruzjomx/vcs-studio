/*
 * classic_maker.h - complete games for plain cartridges, from a few choices
 * (a26 make --cart, a26 new --cart, the Classic page of VCS Studio).
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef A26_CLASSIC_MAKER_H
#define A26_CLASSIC_MAKER_H
#include "classic.h"
#include "maker.h"

typedef struct {
    const char *name, *label, *desc;
    const char *hero, *enemy, *item;    /* suggested sprites; NULL: not used */
    const char *song;
    int min_kb;                         /* smallest cartridge */
    int superchip;                      /* it needs one */
    int makes;                          /* 1: a complete game; 0: a start for code */
    int paddles;                        /* 1: it can be played with paddles too */
    int max_rows;                       /* height of its sprites; 0: any */
} classic_game;

int classic_games(void);
const classic_game *classic_game_get(int i);
int classic_game_find(const char *name);
/* Fills o with the suggested choices. o->levels is the arena: 1, 2 or 3. */
void classic_defaults(maker_options *o, int game);
/* Writes a project into dir. p has the name, the TV standard and the cartridge. */
int classic_make(const char *dir, const char *templates, const maker_options *o, a26_project *p, char *err, size_t errlen);
#endif
