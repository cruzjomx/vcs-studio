/*
 * game.c - kernel test: per-line colors, a logo and two paddles. Paddle 0
 * moves a sprite down the screen, paddle 1 colors the row it points at.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "assets.h"

void on_init(void)
{
    for (int r = 0; r < A26_ROWS; r++) line_colors_fill(r, 1, (uint8_t)(0x80 + ((r >> 3) & 7) * 2), 0x0E);
    pf_rows(100, 20, 0x8001);
}

void on_vblank(void)
{
    static int last = -1;
    logo_draw(a26_logos[LOGO_BANNER], 10);
    sprite_draw(SPR_DOT, 30, paddle(0), 0);
    if (last >= 0) line_bg(last, (uint8_t)(0x80 + ((last >> 3) & 7) * 2));
    last = paddle(1);
    line_bg(last, 0x36);
}
