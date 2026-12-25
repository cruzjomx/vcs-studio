/*
 * game.c - driver test: the background tells which driver the ROM holds.
 * 0x84 original, 0x44 Open CDFJ 1.0.2 with its free RAM (written at both
 * ends), 0x0E Open CDFJ without the RAM (a ROM built for the original).
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "assets.h"

void on_vblank(void)
{
    int n, v = a26_driver_version();
    uint8_t *x = a26_extra_ram(&n);
    if (x) { x[0] = 0x5A; x[n - 1] = 0xA5; }
    set_background(v == 0 ? 0x84 : x && n == 524 && x[0] == 0x5A && x[n - 1] == 0xA5 ? 0x44 : 0x0E);
    sprite_draw(SPR_PLAYER, 76, 90, 0);
}
