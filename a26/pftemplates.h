/*
 * pftemplates.h - ready-made playfields and generators (a26 playfield,
 * VCS Studio playfield editor).
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef A26_PFTEMPLATES_H
#define A26_PFTEMPLATES_H
#include <stdint.h>

typedef struct {
    const char *name, *desc;
    int row_height;            /* lines per row */
    int rows;
} pft_info;

int pft_count(void);
const pft_info *pft_get(int i);
int pft_find(const char *name);
/* Draws template t into rows (bit width-1 = column 0). wide: 0 is 16 columns,
 * 1 is 40; for Classic, 16, or the 32 of a wide playfield.
 * Returns the number of rows; seed changes maze, cave and city. */
int pft_make(int t, int wide, unsigned seed, uint64_t *rows, int *row_height);
int pft_write_json(const char *path, const char *name, int wide, const uint64_t *rows, int nrows, int row_height);
/* Full-screen preview, 160 pixels wide, img_h lines, RGB. */
void pft_render(const uint64_t *rows, int nrows, int row_height, int wide, int reflect,
                unsigned char *rgb, int img_h, const unsigned char bg[3], const unsigned char fg[3]);

#endif
