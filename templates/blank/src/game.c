/*
 * game.c - blank template: a ship you can move and fire.
 * Start here: on_init() runs once, on_vblank() every frame.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "assets.h"

static int x = 76, y = 150;
static int shot_y = -1, shot_x;

void on_init(void)
{
    set_background(COLOR(9, 0));
    set_pf_color(COLOR(2, 4));
    missile_color(0, COLOR(1, 7));
    pf_rows(0, 2, 0xFFFF);
    text_print(2, 12, "VCS", 3);
}

void on_vblank(void)
{
    if (joy_left(0) && x > 8) x--;
    if (joy_right(0) && x < 152) x++;
    if (joy_up(0) && y > 40) y--;
    if (joy_down(0) && y < 180) y++;

    if (fire_pressed(0) && shot_y < 0) {
        shot_x = x + 4;
        shot_y = y - 4;
        sfx_play(SFX_BEEP);
        if (avox_present() && !avox_busy()) avox_say(PHRASE_HELLO);
    }
    if (shot_y >= 0) {
        missile_draw(0, shot_x, shot_y, 4);
        shot_y -= 3;
    }

    sprite_draw(SPR_SHIP, x, y, 0);
}
