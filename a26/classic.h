/*
 * classic.h - VCS Studio Classic: cartridges without an ARM (4K to 32K).
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef A26_CLASSIC_H
#define A26_CLASSIC_H
#include "util.h"

#define CLASSIC_PF_ROWS 22       /* playfield rows on the screen */
#define CLASSIC_PF_LINES 8       /* TV lines per row */
#define CLASSIC_ROWS 88          /* rows of the arena, two TV lines each */
#define CLASSIC_LANE_ROWS 10     /* rows of a drawing in a lane */
#define CLASSIC_LANE_X1 8        /* first x that takes two turns in cl_postab */

/* Writes build/assets.h, classic_config.h, classic_data.asm and main.c. sets:
 * banks with drawings, 1 to begin with; classic_compile() asks for more. */
int classic_assets(const char *dir, const a26_project *p, int sets, char *err, size_t errlen);
/* Does the game talk to the AtariVox or SaveKey? */
int classic_avox(const char *dir, const a26_project *p);
/* Compiles build/<name>.bin; the messages of cc2600 go to build/make.log. */
int classic_compile(const a26_project *p, char *err, size_t errlen);
/* The 7 rows of a letter of the texts, NULL if there is none for it. */
const unsigned char *classic_letter(char ch);
/* Hints about build/make.log, for people who read their first error. */
void classic_explain(const a26_project *p, const char *log);

/* What `a26 check` prints, also used by Studio and by the tests. */
typedef struct {
    int lines_min, lines_max, lines_want, bad;  /* scanlines per frame */
    int vb_used, vb_total;                      /* cycles of on_vblank(), worst frame */
    int os_used, os_total;                      /* cycles of on_overscan() */
    int ram, sc_ram;                            /* bytes of variables */
    int stack;                                  /* deepest stack, bytes */
    int free_rom[8], banks;                     /* bytes free in each bank */
    int art_banks;                              /* besides the last one, with drawings */
    int sc_faults;
} classic_report;
/* Plays the cartridge loaded in the emulator; input() presses the buttons. */
int classic_measure(const a26_project *p, int frames, void (*input)(int frame), classic_report *r);
int classic_check(const a26_project *p, int frames, void (*input)(int frame));
#endif
