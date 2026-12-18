/*
 * game.c - kernel test: 40-column asymmetric playfield and the keyboard
 * controller. Key 5 turns the background red, key # draws column 39.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "assets.h"

void on_init(void)
{
    set_pf_color(0x1E);
    pf_load40(pf_wide, PF_WIDE_ROWS, PF_WIDE_HEIGHT, 40);
}

void on_vblank(void)
{
    text48_draw(150, "KEYPAD", 0x0E, 1);
    set_background(keypad(4) ? 0x44 : 0x00);
    if (keypad(11)) pf_set(39, 120); else pf_reset(39, 120);
    if (keypad(11)) pf_set(39, 121); else pf_reset(39, 121);
}
